#include "tereftaglistwidget.h"

#include <QGraphicsOpacityEffect>
#include "tagmarks.h"
#include "teeditorcontrol.h"
#include "mainwindow.h"
#include "func.h"

#include <QTimer>
#include <QScrollArea>
#include <algorithm>
namespace {
/// The numbers applyAdaptiveRows() needs for one ref list.
struct RefListMetrics {
    int widgets = 0;
    int rowHeight = 0;
    int chrome = 0;
};

/// Measure without changing geometry (sizeHint, not height(): a stretched or
/// not-yet-laid-out widget would report the wrong row height).
RefListMetrics measureRefList(const teRefTagListWidget* list)
{
    RefListMetrics metrics;
    if (!list || !list->layout)
        return metrics;
    for (int i = 0; i < list->layout->count(); ++i) {
        QWidget* widget = list->layout->itemAt(i)->widget();
        if (!widget)
            continue;                   // the bottom spacer
        ++metrics.widgets;
        if (metrics.rowHeight <= 0)
            metrics.rowHeight = qMax(widget->sizeHint().height(),
                                     widget->minimumSizeHint().height());
    }
    if (metrics.rowHeight <= 0)
        metrics.rowHeight = list->fontMetrics().height() + 10;
    // The control also carries the title + "+/-" row above the scroll area; a
    // fixed height of just `wanted` would take those pixels away from the tags.
    if (list->wlayout) {
        for (int i = 0; i < list->wlayout->count(); ++i) {
            QLayoutItem* item = list->wlayout->itemAt(i);
            if (!item || item->widget() == list->sc)
                continue;
            QWidget* widget = item->widget();
            if (widget && widget->isHidden())
                continue;
            metrics.chrome += item->sizeHint().height();
        }
        const QMargins margins = list->wlayout->contentsMargins();
        metrics.chrome += margins.top() + margins.bottom();
    }
    return metrics;
}

int refListWantedHeight(const RefListMetrics& metrics, int rows)
{
    // Leave one line for 0 entries: 6px's empty entries read like a squashed
    // border, and the list must always be able to catch the dragged in tag.
    // Non-empty lists add 10px on the outside of the rows.
    return rows * metrics.rowHeight + (metrics.widgets == 0 ? 0 : 10);
}

void applyRefListRows(teRefTagListWidget* list, const RefListMetrics& metrics, int rows)
{
    if (!list || !list->sc)
        return;
    const int wanted = refListWantedHeight(metrics, rows);
    list->sc->setFixedHeight(wanted);
    list->setFixedHeight(wanted + metrics.chrome);
    list->updateGeometry();
}

int baselineRefRows(int widgets)
{
    // Current behaviour: at most four rows + 10px.
    return qMin(qMax(widgets, 1), 4);
}

QScrollArea* editorPageFor(const teRefTagListWidget* list)
{
    for (QWidget* parent = list ? list->parentWidget() : nullptr; parent; parent = parent->parentWidget()) {
        if (auto* area = qobject_cast<QScrollArea*>(parent))
            return area;
    }
    return nullptr;
}

/// Changing a ref list's fixed height must be propagated through every layout
/// between the list and the page container before the page layout is measured.
/// Activating only the page layout reads stale cached minimum heights from the
/// editor layouts (their old expanded/baseline value), which both over- and
/// under-estimated the available space and made the lists alternate between
/// the 4-row baseline and an expanded height after each tag deletion.
void propagateGeometryUp(QWidget* widget, QWidget* stopAt)
{
    for (QWidget* parent = widget ? widget->parentWidget() : nullptr; parent; parent = parent->parentWidget()) {
        parent->updateGeometry();
        if (QLayout* layout = parent->layout()) {
            layout->invalidate();
            layout->activate();
        }
        if (parent == stopAt)
            break;
    }
}

void activateContainerLayout(QWidget* container)
{
    if (!container)
        return;
    if (QLayout* layout = container->layout()) {
        layout->invalidate();
        layout->activate();
    }
    container->updateGeometry();
}
}

void teRefTagListWidget::schedulePageRebalance(QScrollArea* page)
{
    if (!page || page->property("tqRefRebalancePending").toBool())
        return;
    page->setProperty("tqRefRebalancePending", true);
    QTimer::singleShot(0, page, [page] {
        page->setProperty("tqRefRebalancePending", false);
        rebalancePage(page);
    });
}

void teRefTagListWidget::rebalancePage(QScrollArea* page)
{
    if (!page || !page->widget() || !page->widget()->layout())
        return;
    QWidget* container = page->widget();
    QLayout* pageLayout = container->layout();
    QVector<teRefTagListWidget*> lists;
    // teRefTagListWidget has no Q_OBJECT, so dynamic_cast over plain widgets
    // instead of findChildren<teRefTagListWidget*>() (Qt 6 rejects that).
    for (QWidget* widget : container->findChildren<QWidget*>()) {
        auto* list = dynamic_cast<teRefTagListWidget*>(widget);
        if (!list || !list->sc || !list->layout)
            continue;
        if (!list->isVisibleTo(container))
            continue;
        lists.append(list);
    }
    if (lists.isEmpty())
        return;

    struct Entry {
        teRefTagListWidget* list = nullptr;
        RefListMetrics metrics;
        int rows = 1;
    };
    QVector<Entry> entries;
    entries.reserve(lists.size());
    // Start from the baseline for every list so the available space is measured
    // against what the page really needs in its "no room" state.
    for (teRefTagListWidget* list : lists) {
        Entry entry;
        entry.list = list;
        entry.metrics = measureRefList(list);
        entry.rows = baselineRefRows(entry.metrics.widgets);
        applyRefListRows(list, entry.metrics, entry.rows);
        entries.append(entry);
    }
    // Flush the new heights through the nested editor layouts before asking the
    // page layout for its minimum height: an activated page layout still reads
    // the cached minimum size of its children otherwise.
    for (const Entry& entry : entries)
        propagateGeometryUp(entry.list, container);
    activateContainerLayout(container);
    const int viewportHeight = page->viewport() ? page->viewport()->height() : 0;
    const int baselineNeed = pageLayout->minimumSize().height();
    if (viewportHeight <= 0 || baselineNeed > viewportHeight)
        return;                       // no room: keep the baseline cap

    // Grow one row at a time, round-robin, while the spare height allows it and
    // the list still has tags left to show. Never spend the room that makes the
    // page ask for a vertical scrollbar.
    const QVector<int> baselines = [&entries] {
        QVector<int> result;
        result.reserve(entries.size());
        for (const Entry& entry : entries)
            result.append(entry.rows);
        return result;
    }();
    QVector<int> grownOrder;
    int spare = viewportHeight - baselineNeed;
    bool progressed = true;
    while (progressed) {
        progressed = false;
        for (int i = 0; i < entries.size(); ++i) {
            Entry& entry = entries[i];
            const int maxRows = qMax(entry.metrics.widgets, 1);
            if (entry.rows >= maxRows)
                continue;
            if (entry.metrics.rowHeight > spare)
                continue;
            ++entry.rows;
            grownOrder.append(i);
            spare -= entry.metrics.rowHeight;
            progressed = true;
        }
    }
    auto applyAll = [&] {
        for (const Entry& entry : entries)
            applyRefListRows(entry.list, entry.metrics, entry.rows);
        for (const Entry& entry : entries)
            propagateGeometryUp(entry.list, container);
        activateContainerLayout(container);
    };
    applyAll();
    // Computed spare should be exact once every layout is activated; keep a
    // hard guarantee anyway: if the page still asks for more than the viewport,
    // roll back the newest rows until it fits.
    int guard = 0;
    while (!grownOrder.isEmpty()
           && pageLayout->minimumSize().height() > viewportHeight
           && ++guard <= grownOrder.size() + 4) {
        const int index = grownOrder.takeLast();
        if (entries[index].rows <= baselines.value(index, 1))
            continue;
        --entries[index].rows;
        applyAll();
    }
    // Same per-row propagation for the frames above the page container.
    for (const Entry& entry : entries) {
        for (QWidget* parent = entry.list->parentWidget(); parent; parent = parent->parentWidget()) {
            parent->updateGeometry();
            if (QLayout* layout = parent->layout())
                layout->activate();
            if (qobject_cast<QScrollArea*>(parent))
                break;
        }
    }
}

void teRefTagListWidget::updateAdaptiveHeight()
{
    // The widgets inserted in this turn are not shown yet, and an unshown tag
    // reports its pre-stylesheet size hint (25px vs 30px once it is laid out).
    // Measure on the next turn, and coalesce: inserting ten tags is one update.
    if (m_heightUpdatePending)
        return;
    m_heightUpdatePending = true;
    QTimer::singleShot(0, this, [this] {
        m_heightUpdatePending = false;
        // Inside an editor page every ref list shares the same viewport: one
        // page-wide pass decides how many rows each may show.
        if (QScrollArea* page = editorPageFor(this)) {
            schedulePageRebalance(page);
            return;
        }
        applyAdaptiveHeight();
    });
}

void teRefTagListWidget::applyAdaptiveHeight()
{
    if (!sc || !layout)
        return;
    const RefListMetrics metrics = measureRefList(this);
    // Leave one line for 0 entries; non-empty lists show at most four rows + 10
    // outside of them when they stand alone or their editor page has no room.
    const int rows = baselineRefRows(metrics.widgets);
    applyRefListRows(this, metrics, rows);
    // Ask the editor page to lay out again. The control is one widget in a row;
    // a row inside a page built while this list was empty would otherwise keep
    // its old geometry until the page is rebuilt.
    for (QWidget* parent = parentWidget(); parent; parent = parent->parentWidget()) {
        parent->updateGeometry();
        if (QLayout* layout = parent->layout())
            layout->activate();
        if (qobject_cast<QScrollArea*>(parent))
            break;
    }
}
bool teRefTagCmp(teRefTagWidget *a, teRefTagWidget *b){
    return a->core<b->core;
}

void teRefTagWidget::readCore(std::shared_ptr<teTag>in_core){
    if(core)
        teDisconnect(core.get());
    core = in_core;
    if(!core)
        return;
    // Deliberately no `core->widget=this` here: `core->widget` means "the widget
    // of the single image tag list", and the editors must not take it over (the
    // word plumbing of teTagBase installs the words of *that* list). The editors
    // resolve their own tag widget through teTagListWidgetBase::widgetForCore(),
    // which finds this widget in their layout.
    core->teConnect(teCallbackType::edit,this,&teRefTagWidget::load);
    core->teConnect(teCallbackType::edit_with_layout,this,&teRefTagWidget::load);
    load();
    // A recycled widget may carry the previous tag's look (strike/opacity).
    applyMergeAppearance();
}

void teRefTagWidget::load(){
    clearWordWidgets();
    int wordscount = core->words.count();
    for(int i=0;i<wordscount;++i){
        teRefWordWidget* newword = widgetpool_ref.getWord(core->words[i]);
        layout->insertWidget(i,newword);
        wordWidgets.insert(newword);
        connectWord(newword);
    }
    // The pool hands out empty widgets first and readCore() assigns the core
    // later, so the constructor's setStyle() may have run before the tag was
    // known. Re-apply it here: this is also what keeps the colour in step with
    // edits/merges (the survivor's text changes without a new widget).
    //
    // The decoration is recomputed first: it is a function of the tag text, and
    // the tag's own edit callbacks (this one included) run *before* the list
    // announces tagEdited, so waiting for the editor would draw the old colours.
    // A widget built during read() gets its core after the control asked for it.
    if(core)
        refreshTagDecoration(core);
    setStyle(teTagStyle(currentStyle<0?normal:currentStyle));
    applyMergeAppearance();
}

void teRefTagWidget::applyMergeAppearance()
{
    // Inert = this row will not be written. That is *not* "mergeActive is
    // false": `-` starts inactive and survives until the user turns it on.
    const bool inactive = core && !tagSurvivesMerge(core->mergeState,
                                                    core->mergeActive);
    // Disabled = the ref list cannot capture it: no press, no drag, no context
    // menu, no keyboard. The row is still painted (that is how the user sees
    // what will be dropped).
    setEnabled(!inactive);
    // The words are this tag's children (teRefTagWidget::load() builds them);
    // the widget itself only paints the frame, so the strike has to go on the
    // word labels.
    for (teRefWordWidget* word : wordWidgets) {
        if (!word)
            continue;
        QFont font = word->font();
        if (font.strikeOut() != inactive) {
            font.setStrikeOut(inactive);
            word->setFont(font);
            word->update();
        }
    }
    if (inactive) {
        auto* effect = qobject_cast<QGraphicsOpacityEffect*>(graphicsEffect());
        if (!effect) {
            effect = new QGraphicsOpacityEffect(this);
            setGraphicsEffect(effect);
        }
        effect->setOpacity(0.9);
    } else if (graphicsEffect()) {
        setGraphicsEffect(nullptr);      // deletes the old effect
    }
}

void teRefTagWidget::clearWordWidgets(){
    for(teRefWordWidget*w:wordWidgets){
        widgetpool_ref.give_back(w);
    }
    wordWidgets.clear();
}

void teRefTagWidget::self_giveback(){
    clearWordWidgets();
    widgetpool_ref.give_back(this);
}

void teRefTagWidget::worddroped(teWordWidgetBase *in_word, int xpos){
    int wordcount = core->words.count();
    int in_id=-1;
    int i=0;
    for(;i<wordcount;++i){
        teWordWidgetBase*wordptr = dynamic_cast<teWordWidgetBase*>(layout->itemAt(i)->widget());
        if(wordptr->core!=in_word->core){
            if(xpos < wordptr->x()+wordptr->width()){
                break;
            }
        }else{
            in_id=i;
            for(i=wordcount-1;i>in_id;--i){
                wordptr = dynamic_cast<teWordWidgetBase*>(layout->itemAt(i)->widget());
                if(xpos > wordptr->x()){
                    ++i;
                    goto words_loop_end;
                }
            }
            layout->update();
            return;
        }
    }
words_loop_end:
    if(in_id==-1){
        in_id = i+1;
        while(in_word->core!=core->words[in_id]){
            ++in_id;
        }
    }else --i;
    core->words.insert(i,core->words.takeAt(in_id));
    // The main tag list draws its rows itself (no widget per tag), and it mirrors
    // the word order through edited_with_layout() below; a widget based main list
    // would be asked through its own API rather than through the tag.
    core->edited_with_layout();
}



bool teRefTagListWidget::focusNextPrevChild(bool next)
{
    // A list that merges on Tab keeps it: letting the focus chain have it first is
    // why Tab did nothing while Shift+M worked.
    if(manualMergeSupported())
        return false;
    return teTagListWidgetBase::focusNextPrevChild(next);
}

void teRefTagListWidget::moveSelectionRow(int delta,Qt::KeyboardModifiers modifiers)
{
    const int count=layout?layout->count():0;
    if(count<=0)
        return;
    const auto widgetAt=[this](int index)->teTagWidgetBase*{
        return dynamic_cast<teTagWidgetBase*>(layout->itemAt(index)?layout->itemAt(index)->widget():nullptr);
    };
    int from=select_current?findindex(select_current):-1;
    if(from<0){
        // Unchecked: The first drop is on the endpoint (down -> first row, up -> last row).
        int row=delta>0?0:count-1;
        const int step=delta>0?1:-1;
        while(row>=0&&row<count){
            teTagWidgetBase* widget=widgetAt(row);
            if(widget&&widget->isEnabled()){
                setSelectCurrent(widget,true);
                if(sc)
                    sc->ensureWidgetVisible(widget);
                return;
            }
            row+=step;
        }
        return;                             // The entire column is unavailable
    }
    int to=from+delta;
    const int step=delta>0?1:-1;
    // The crossed out lines merge (setEnabled (false)) are not connected to the keyboard, skip them.
    while(to>=0&&to<count){
        teTagWidgetBase* widget=widgetAt(to);
        if(widget&&widget->isEnabled())
            break;
        to+=step;
    }
    if(to<0||to>=count)
        return;                             // Already at this end
    teTagWidgetBase* target=widgetAt(to);
    if(!target)
        return;
    if(modifiers&Qt::ControlModifier){
        // Ctrl: Only the cursor moves, none of the selected lines move, and the previous line does not become selected.
        // anchor Follow the cursor: Ctrl jumps to the position, and the next Shift will expand from here.
        setCursorOnly(target);
        select_anchor=target;
    }else if(modifiers&Qt::ShiftModifier){
        // Shift: Select every line between anchor and the target (only increase, not decrease); anchor
        // Keep the main selection style and do not follow the mobile version.
        teTagWidgetBase* anchor=select_anchor?select_anchor:select_current;
        const int anchorIndex=anchor?findindex(anchor):-1;
        if(anchorIndex<0){
            setSelectCurrent(target,true);
            select_anchor=target;
        }else{
            const int a=std::min(anchorIndex,to),b=std::max(anchorIndex,to);
            for(int i=a;i<=b;++i){
                teTagWidgetBase* widget=widgetAt(i);
                if(widget&&widget->isEnabled()&&widget!=anchor&&widget!=select_current)
                    setSelect(widget);
            }
            setCursorOnly(target);
        }
    }else{
        setSelectCurrent(target,true);
        select_anchor=target;
    }
    if(sc)
        sc->ensureWidgetVisible(target);
}

void teRefTagListWidget::keyPressEvent(QKeyEvent *event) {
    if (event->matches(QKeySequence::SelectAll)) {
        setSelectAll();
    } else if (((event->key() == Qt::Key_D && (event->modifiers() == Qt::ControlModifier
                                              || event->modifiers() == Qt::ShiftModifier))
                ||event->key() == Qt::Key_Delete)) {
        tagDestroy();
    } else if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter
               || event->key() == Qt::Key_F3) {
        // Enter / F3 open the *widget* editor (the add widget becomes this tag's
        // temporary editor control); F2 and the context menu keep the inline
        // lineedit, so "change the words" and "change the tag" stay two things.
        if (select_current)
            (this->*static_cast<void(teTagListWidgetBase::*)(teTagWidgetBase*,teWordWidgetBase*)>(
                &teTagListWidgetBase::tagEdit))(select_current, nullptr);
    } else if ((event->key() == Qt::Key_E && event->modifiers() == Qt::ControlModifier)||event->key() == Qt::Key_F2) {
        teTagListWidgetBase::tagEdit();
    } else if (event->key() == Qt::Key_X && event->modifiers() == Qt::ControlModifier) {
        cut();
    } else if (event->key() == Qt::Key_C && event->modifiers() == Qt::ControlModifier) {
        copy();
    } else if (event->key() == Qt::Key_V && event->modifiers() == Qt::ControlModifier) {
        paste();
    } else if (event->key() == Qt::Key_W && (event->modifiers() == Qt::ControlModifier
                                             || event->modifiers() == Qt::ShiftModifier)) {
        // The same thing the "+" of this list does: the add widget for a new tag.
        addButtonClicked();
    } else if (event->key() == Qt::Key_F
               && (event->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier))) {
        // Ctrl/Shift+F: query the wiki for the selected tag(s), just like the
        // main tag list. Reftag rows intentionally keep no alias pill here.
        requestWikiForSelection();
        event->accept();
    } else if (event->key() == Qt::Key_Up || event->key() == Qt::Key_Down) {
        // ↑/↓ Switch the selected item; see moveSelectionRow() for the behavior of Shift/Ctrl.
        moveSelectionRow(event->key()==Qt::Key_Up?-1:1,event->modifiers());
        event->accept();
    } else if ((event->key() == Qt::Key_Tab
                || (event->key() == Qt::Key_M && event->modifiers() == Qt::ShiftModifier))
               && manualMergeSupported()) {
        // Manual merge (H&E / clothes): Multiple selections are chained and merged in list order, single selections are cascaded.
        // Only the list that has been merged will use these two keys. Tab in other lists will switch focus as usual.
        manualMerge();
    } else {
        QWidget::keyPressEvent(event);
    }
}

int teRefTagListWidget::setSelectRange(teTagWidgetBase *in, bool ifclear){
    if(select_current==nullptr||in==nullptr||select_current==in) return -1;
    if(!in->isEnabled()||!select_current->isEnabled()) return -1;
    if(ifclear||!select.empty()){
        for(teTagWidgetBase*tp:select){
            tp->setStyle(normal_style_enum);
        }
        select.clear();
    }
    // Both indexes must be initialised: the anchor or clicked row is not always
    // a direct layout child (recycled widgets).
    int in_index=-1,select_current_index=-1;
    for(int i =0;i<tags.size();++i){
        QWidget*w = layout->itemAt(i)->widget();
        if(w==in)in_index=i;
        else if(w==select_current)select_current_index=i;
    }
    if(in_index<0||select_current_index<0)
        return -1;
    const int direction =(in_index<select_current_index?1:-1);
    for(int i = in_index;i!=select_current_index;i+=direction){
        auto* widget=dynamic_cast<teTagWidgetBase*>(layout->itemAt(i)?layout->itemAt(i)->widget():nullptr);
        // A merge-inactive row cannot be part of a range a Tab merge would use.
        if(widget&&widget->isEnabled())
            setSelect(widget);
    }
    return 0;
}

void teRefTagListWidget::refreshMergeAppearance()
{
    if(!layout)
        return;
    for(int i=0;i<layout->count();++i){
        auto* widget=dynamic_cast<teRefTagWidget*>(layout->itemAt(i)?layout->itemAt(i)->widget():nullptr);
        if(widget)
            widget->applyMergeAppearance();
    }
    // A row that just became inactive may be in the current selection; it must
    // not stay there (Tab would otherwise merge a tag that is leaving).
    for(auto it=select.begin();it!=select.end();){
        teTagWidgetBase* widget=*it;
        if(!widget||!widget->isEnabled()){
            if(widget)
                widget->setStyle(normal_style_enum);
            it=select.erase(it);
        }else{
            ++it;
        }
    }
    if(select_current&&!select_current->isEnabled()){
        select_current->setStyle(normal_style_enum);
        select_current=nullptr;
    }
    if(select_anchor&&!select_anchor->isEnabled()){
        // The anchor row is on its way out (merge review): a range starting
        // there can no longer be extended.
        if(select_anchor!=select_current)
            select_anchor->setStyle(normal_style_enum);
        select_anchor=nullptr;
    }
}

void teRefTagListWidget::setSelectAll(){
    int tagcount=tags.size();
    if(tagcount==0)return;
    // Merge-inactive rows are disabled (they are on their way out): Ctrl+A must
    // not put them in the set a Tab merge would then act on.
    bool haveCurrent=false;
    for(int i=0;i<tagcount;++i){
        auto* widget=dynamic_cast<teTagWidgetBase*>(layout->itemAt(i)?layout->itemAt(i)->widget():nullptr);
        if(!widget||!widget->isEnabled())
            continue;
        if(!haveCurrent){
            setSelectCurrent(widget);
            haveCurrent=true;
        }else{
            setSelect(widget);
        }
    }
    return;
}

void teRefTagListWidget::clear(teTagList *in){
    if(lineedit->lineeditfocusflag){
        lineedit->stop();
    }
    lineedit->setParent(this);
    if(in==nullptr){
        setUnselect();
        for(auto&[reftag,list]:tags){
            // The widget is about to be recycled: it must not stay in the
            // selection (see forgetSelection()).
            forgetSelection(reftag);
            reftag->clearWordWidgets();
            widgetpool_ref.give_back(reftag);
        }
        tags.clear();
    }else{
        telog("TagRefList currently does not support clearing specified tags");
    }
    updateAdaptiveHeight();
}

int teRefTagListWidget::findindex(std::shared_ptr<teTag> in_tag){
    // Walk the layout, not `tags.size()`: the map and the layout can disagree
    // while widgets are being recycled, and itemAt(i) is then a spacer or null.
    // Dereferencing it blind was one of the ways this list crashed on a switch.
    if(!layout||!in_tag)
        return -1;
    for(int i=0;i<layout->count();++i){
        auto* widget=dynamic_cast<teTagWidgetBase*>(layout->itemAt(i)->widget());
        if(widget&&widget->core==in_tag)
            return i;
    }
    telog("couldn't find in_tag in tags");
    return -1;
}

int teRefTagListWidget::findindex(teTagWidgetBase *in_tag){
    if(!layout||!in_tag)
        return -1;
    for(int i=0;i<layout->count();++i)
        if(layout->itemAt(i)->widget()==in_tag)
            return i;
    telog("couldn't find in_tag in tags");
    return -1;
}

void teRefTagListWidget::tagErase(int index){
    if(!layout||index<0||index>=layout->count()){
        telog("erase out of range");
        return;
    }
    auto* tag=dynamic_cast<teRefTagWidget*>(layout->itemAt(index)->widget());
    if(!tag)
        return;
    if(isSelected(tag))
        setUnselect(tag);
    // findAndErase() already hands the widget back to the pool and drops the map
    // entry; the extra give_back() here only looked harmless.
    findAndErase(tag->core);
}

void teRefTagListWidget::tagErase(std::shared_ptr<teTag> tag){
    if(tag==nullptr&&select_current==nullptr)
        return;
    else if(tag==nullptr&&select_current!=nullptr&&!select.empty()){
        select_current->setStyle(teTagWidgetBase::normal);
        findAndErase(select_current->core);
        select_current=nullptr;
        for(auto t:select){
            t->setStyle(teTagWidgetBase::normal);
            findAndErase(t->core);
        }
        select.clear();
    }else{
        if(tag==nullptr)tag=select_current->core;
        int pos = findindex(tag);
        if(select_current&&tag==select_current->core){
            if(pos<tags.size()-1)
                setSelectCurrent((teTagWidgetBase*)layout->itemAt(pos+1)->widget());
            else if(pos>0)
                setSelectCurrent((teTagWidgetBase*)layout->itemAt(pos-1)->widget());
            else
                setUnselect(select_current);
        }
        if(pos>-1){
            findAndErase(tag);
        }else
            telog("[teRefTagListWidget::tagErase]:tag not exist");
    }
}

std::map<teRefTagWidget*,teTagList*,bool(*)(teRefTagWidget*,teRefTagWidget*)>::iterator teRefTagListWidget::findIterator(std::shared_ptr<teTag> tag){
    uint8_t tmpcmp[sizeof(teRefTagWidget)];
    teRefTagWidget*tmpcmp_p = reinterpret_cast<teRefTagWidget*>(tmpcmp);
    memcpy(&tmpcmp_p->core,&tag,sizeof(std::shared_ptr<teTag>));
    auto it = tags.lower_bound(tmpcmp_p);
    if(it==tags.end()||it->first->core!=tag){
        telog("[teRefTagListWidget::findAndErase]:Couldn't find tag in reftaglistwidget");
        return tags.end();
    }else
        return it;
}

void teRefTagListWidget::showEvent(QShowEvent* event)
{
    teTagListWidgetBase::showEvent(event);
    // Widgets added while the page was hidden reported their pre-stylesheet size;
    // measure again now that they are on screen.
    updateAdaptiveHeight();
}

void teRefTagListWidget::findAndErase(std::shared_ptr<teTag> in_core){
    auto it=findIterator(in_core);
    if(it!=tags.end()){
        // Before the widget is parked/deleted: a stale selection entry is what
        // crashed the next clear() (the widget may already be a recycled or a
        // deleted object by then).
        forgetSelection(it->first);
        widgetpool_ref.give_back(it->first);
        tags.erase(it);
        updateAdaptiveHeight();
    }else{
        telog("[teRefTagListWidget::findAndErase]:Couldn't find tag in reftaglistwidget");
    }
}

void teRefTagListWidget::Destroy(teRefTagWidget *tag){
    if(!tag)
        return;
    auto it=tags.find(tag);
    if(it==tags.end())
        return;                 // No longer there: its destroy callback has collected it
    teTagList* parentlist = it->second;
    if(!parentTagListWidget||parentlist!=parentTagListWidget->showing_list){
        parentlist->erase(tag->core);
        tagErase(tag->core);
    }
    else
        parentTagListWidget->tagErase(tag->core);
}

void teRefTagListWidget::tagdroped(teTagWidgetBase *in_tag, int modifiers){
    Q_UNUSED(in_tag);
    Q_UNUSED(modifiers);
    // Dragging no longer reorders a ref list: its order is always the main tag
    // list's order (see syncToOrder()).
    layout->update();
}

void teRefTagListWidget::syncToOrder(const QVector<std::shared_ptr<teTag>>& order)
{
    if(!layout||!layout->count())
        return;
    QHash<teTag*,int> rank;
    for(int i=0;i<order.size();++i)
        if(order[i])
            rank.insert(order[i].get(),i);
    struct Row { int rank; QWidget* widget; };
    QVector<Row> rows;
    for(int i=0;i<layout->count();++i){
        QLayoutItem* item=layout->itemAt(i);
        QWidget* widget=item?item->widget():nullptr;
        auto* tag=dynamic_cast<teTagWidgetBase*>(widget);
        if(!tag)
            continue;                           // the bottom spacer
        rows.append({rank.value(tag->core.get(),INT_MAX),widget});
    }
    if(rows.size()<2)
        return;
    QVector<Row> sorted=rows;
    std::stable_sort(sorted.begin(),sorted.end(),[](const Row& a,const Row& b){
        return a.rank<b.rank;
    });
    bool changed=false;
    for(int i=0;i<rows.size();++i)
        if(rows[i].widget!=sorted[i].widget){
            changed=true;
            break;
        }
    if(!changed)
        return;
    for(const Row& row:rows)
        layout->removeWidget(row.widget);
    for(int i=0;i<sorted.size();++i)
        layout->insertWidget(i,sorted[i].widget);
    layout->activate();
    layout->update();
}


void teRefTagListWidget::tagDestroy(int index){
    if(index>tags.size()-1)telog("[teRefTagListWidget::tagDestroy]erase index is out of range");
    teRefTagWidget* tag = (teRefTagWidget*)layout->itemAt(index)->widget();
    Destroy(tag);
}

void teRefTagListWidget::tagDestroy(std::shared_ptr<teTag> tag){
    teRefTagWidget* tagwidget=nullptr;
    if(std::map<teRefTagWidget*,teTagList*,bool(*)(teRefTagWidget*,teRefTagWidget*)>::iterator it=findIterator(tag);it!=tags.end()){
        tagwidget = findIterator(tag)->first;
    }
    if(tag==nullptr&&select_current==nullptr)
        return;
    else if(tag==nullptr&&select_current!=nullptr&&!select.empty()){
        // Snapshot: destroying the current one runs the destroy callback, which
        // forgets widgets (and selection entries) synchronously - walking the
        // live set while it mutates was undefined behaviour.
        const std::set<teTagWidgetBase*> chosen=select;
        Destroy((teRefTagWidget*)(select_current));
        for(auto t:chosen){
            Destroy((teRefTagWidget*)(t));
        }
    }else{
        if(tag==nullptr){
            tag=select_current->core;
            tagwidget=(teRefTagWidget*)(select_current);
        }
        Destroy((teRefTagWidget*)(tagwidget));
    }
}

extern QWidget*global_window;
void teRefTagListWidget::tagInsertAbove(bool edit, std::shared_ptr<teTag>newtag,int removeDuplicate){
    if(!newtag){
        // "insert above" in the right-click menu: Open a new window, which writes tag above the current tag.
        // The old code passed edit(bool) as index to taginsert(), with an empty tag - it crashed directly.
        if(edit)
            insertRequested(false);
        return;
    }
    taginsert(-1,newtag,removeDuplicate);
}

void teRefTagListWidget::tagInsertBelow(bool edit, std::shared_ptr<teTag>newtag,int removeDuplicate){
    if(newtag==nullptr){
        if(edit)
            insertRequested(true);
        else
            telog("can't insert a reftag with nullptr tagcore");
        return;
    }
    MainWindow* mwptr = (MainWindow*)global_window;
    // ui->taglist is the view now; the controller behind it owns the tag list.
    TagListView* mainTagList = mwptr->ui->taglist;
    if(select_current==nullptr){
        taginsert(mainTagList->showing_list->size(),newtag,mainTagList->showing_list,removeDuplicate);
    }else{
        taginsert(findindex(select_current->core)+1,newtag,mainTagList->showing_list,removeDuplicate);
    }
    if(edit)
        teTagListWidgetBase::tagEdit();
}

void teRefTagListWidget::tagInsertAbove(bool edit, std::shared_ptr<teTag>newtag, teTagList *list,int removeDuplicate){
    if(newtag==nullptr){
        telog("can't insert a reftag with nullptr tagcore");
        return;
    }
    if(select_current==nullptr){
        taginsert(0,newtag,list,removeDuplicate);
    }else{
        taginsert(findindex(select_current->core),newtag,list,removeDuplicate);
    }
    if(edit)
        teTagListWidgetBase::tagEdit();
}

void teRefTagListWidget::tagEdit(std::shared_ptr<teTag> tag, QString text, int removeDuplicate, bool ifemit){
    if(parentTagListWidget)
        parentTagListWidget->tagEdit(tag,text,removeDuplicate,ifemit);
    else{
        telog("[teRefTagListWidget::tagEdit]:edit tag without parentTagListWidget set");
        tag->read(text,true);
    }
}
teTagWidgetBase* teRefTagListWidget::taginsert(int index,std::shared_ptr<teTag>in_tag,int removeDuplicate,bool select){
    if(parentTagListWidget)
        return taginsert(index,in_tag,parentTagListWidget->showing_list,select);
    else{
        telog("[teRefTagListWidget::taginsert]:No taglistwidget specified");
        MainWindow* mwptr = (MainWindow*)global_window;
        return taginsert(index,in_tag,mwptr->ui->taglist->showing_list,select);
    }
}


void teRefTagListWidget::paste()
{
    QString clipboardText = QApplication::clipboard()->text();
    const auto pieces = splitTextToPieces(clipboardText);

    if (parentTagListWidget) {
        for (const auto& piece : pieces)
            parentTagListWidget->tagInsertAbove(false, std::make_shared<teTag>(piece.text, piece.sentence), 2);
    } else {
        telog("[teRefTagListWidget::taginsert]:No taglistwidget specified");
        MainWindow* mwptr = (MainWindow*)global_window;
        for (const auto& piece : pieces)
            mwptr->ui->taglist->tagInsertAbove(false, std::make_shared<teTag>(piece.text, piece.sentence), 2);
    }
}

teTagWidgetBase *teRefTagListWidget::taginsert(int index,std::shared_ptr<teTag>in_tag,teTagList*in_list,int removeDuplicate,bool select){
    while(index<0)
        index+=tags.size()+1;
    teRefTagWidget*widget =(teRefTagWidget*)widgetpool_ref.getTag(in_tag);
    tags.insert({widget,in_list});
    layout->insertWidget(index,widget);
    connectTag(widget);
    // Same as the main tag list: the context object plus a QPointer, so a
    // recycled tag or a destroyed list cannot be touched from the callback.
    // One timer per batch, not per inserted tag: reading a picture inserts
    // dozens of rows across the editors, and scrolling each into view in its
    // own event was most of the event-loop cost of switching pictures.
    m_pendingReveal = widget;
    if (!m_revealPending) {
        m_revealPending = true;
        QTimer::singleShot(0,this,[this]{
            m_revealPending = false;
            if(!sc)
                return;
            if(m_pendingReveal)
                sc->ensureWidgetVisible(m_pendingReveal);
            m_pendingReveal.clear();
            sc->horizontalScrollBar()->setValue(0);
        });
    }
    if(select){
        setSelectCurrent(widget);
    }
    updateAdaptiveHeight();
    return widget;
}
