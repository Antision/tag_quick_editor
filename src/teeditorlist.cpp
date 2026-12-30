#include "teeditorlist.h"
#include "tagmarks.h"
#include "teeditor.h"

#include <QApplication>
#include <QDrag>
#include <QDropEvent>
#include <QMimeData>
#include <QMouseEvent>
#include <QTimer>

#include <algorithm>
#include "teeditorcontrol.h"
#include "tetaglistwidget.h"
#include "tereftaglistwidget.h"
#include "teeditorhelpers.h"
#include "testyle.h"
#include "pch.h"

namespace {
/**
 * @brief The widget a page's editors live in.
 *
 * QScrollArea never shrinks its widget below the widget's `minimumSizeHint()`,
 * and an editor reports a text driven one: a row of three line edits (pretreat)
 * or one long custom tag is enough to make the page demand more width than the
 * column has. The column is a column - its content follows its width, not the
 * other way round - so the width demand is dropped and the layout squeezes its
 * rows instead (which is what a narrow column should look like). Without this a
 * two pixel overflow was enough to put a horizontal scrollbar under a page that
 * had room to spare.
 */
class EditorPageContainer : public QWidget {
public:
    using QWidget::QWidget;
    QSize minimumSizeHint() const override
    {
        return QSize(0, QWidget::minimumSizeHint().height());
    }
};
}

teEditorList::~teEditorList()
{
    // The view keeps a raw TagEditorHost pointer and calls clearAll() from its
    // own destructor. The editor list may be destroyed before the tag list, so
    // detach the host first to avoid calling into a destroyed editor list.
    if(tagListWidget)
        tagListWidget->setEditorHost(nullptr);
    // The title buttons and the page containers carry our event filter; remove
    // it before the widgets go away so destruction-time events do not reach
    // eventFilter() with a page list already being torn down.
    for(teEditor* editor:editorlist){
        if(auto* standard=dynamic_cast<teEditor_standard*>(editor))
            standard->editor_switch->removeEventFilter(this);
    }
    if(editorLayout){
        for(QScrollArea* page:editorLayout->pages){
            if(!page)
                continue;
            page->removeEventFilter(this);
            if(page->viewport())
                page->viewport()->removeEventFilter(this);
            if(page->widget())
                page->widget()->removeEventFilter(this);
        }
        // The page list lives in the layout struct, which outlives this widget;
        // clear it so no dangling QScrollArea* survives for the next window.
        editorLayout->pages.clear();
    }
    for(teEditor* editor:editorlist)
        delete editor;
    editorlist.clear();
}

void teEditorList::loadEditors(const QVector<teEditor*>& input_vector_ptr,editorListLayout*in_listpage){
    editorLayout = in_listpage;
    // The pages belong to *this* editor list (they are children of pageSplitter).
    // Anything still in the struct is left over from a previous window and its
    // widgets are gone; appending to it would hand a dangling pointer to every
    // reader of the page list.
    editorLayout->pages.clear();
    setContentsMargins(0,0,0,0);
    int pagecount = editorLayout->editors.size();
    if(pagecount==0)
        ++pagecount;
    layout->setContentsMargins(0,0,0,0);
    layout->setSpacing(0);
    setLayout(layout);

    for(int i =0;i<pagecount;++i){
        QScrollArea* newscrollarea = new QScrollArea;
        editorLayout->pages.push_back(newscrollarea);
        pageSplitter->addWidget(newscrollarea);
        QWidget* container = new EditorPageContainer;
        newscrollarea->setWidget(container);
        newscrollarea->setWidgetResizable(true);
        newscrollarea->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Expanding);
        newscrollarea->setStyleSheet(editorListScrollAreaStyle);
        QVBoxLayout* containerLayout=new QVBoxLayout;
        container->setStyleSheet(teStyle::controls());
        container->setLayout(containerLayout);
        containerLayout->setContentsMargins(0,0,0,0);
        containerLayout->setSpacing(0);
    }
    layout->addWidget(pageSplitter);

    QList<int> pageWidth;
    int totalWidth = this->width();
    for(int i =0;i<pagecount;++i){
        pageWidth.push_back(totalWidth/pagecount);
    }
    pageSplitter->setSizes(pageWidth);

    if(!input_vector_ptr.empty()){
        editorlist=std::move(input_vector_ptr);
        QVector<teEditor*> tmpeditorlist = editorlist;
        for(int i=0;i<editorLayout->editors.size();++i){
            int pageEditorCount = editorLayout->editors[i].size();
            for(int j =0;j<pageEditorCount;++j){
                for(auto it = tmpeditorlist.begin();it!=tmpeditorlist.end();++it)
                    if(editorLayout->editors[i][j]==((*it)->name)){
                        editorLayout->pages[i]->widget()->layout()->addWidget(*it);
                        tmpeditorlist.erase(it);
                        break;
                    }
            }
        }
        for(teEditor*e:tmpeditorlist){
            editorLayout->pages[0]->widget()->layout()->addWidget(e);
        }
        for(QScrollArea*page:editorLayout->pages){
            ((QVBoxLayout*)(page->widget()->layout()))->addItem(new QSpacerItem(0,0,QSizePolicy::Fixed,QSizePolicy::Expanding));
        }
    }
    installEditorDrag();
}

void teEditorList::setEditorsToPages(){
    int pagecount = editorLayout->pages.size();
    int newPageCount = editorLayout->editors.size();
    for(int i = 0;i<newPageCount;++i){
        if(editorLayout->editors[i].empty()){
            editorLayout->editors.removeAt(i);
            --i;
            --newPageCount;
        }
    }
    for(int i = 0;i<pagecount;++i){
        int layoutItemCount = editorLayout->pages[i]->widget()->layout()->count();
        for(int j =0;j<layoutItemCount;++j){
            QLayoutItem*item = editorLayout->pages[i]->widget()->layout()->takeAt(0);
            if(item->spacerItem())
                delete item->spacerItem();
            else if(item->widget()){
                item->widget()->setParent(nullptr);
            }
        }
    }
    for(int i = pagecount;i>newPageCount;--i){
        delete editorLayout->pages.back();
        editorLayout->pages.pop_back();
    }
    for(int i = pagecount;i<newPageCount;++i){
        QScrollArea*newscrollarea = new QScrollArea;
        QWidget* container = new EditorPageContainer;
        newscrollarea->setWidget(container);
        newscrollarea->setWidgetResizable(true);
        newscrollarea->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Expanding);
        newscrollarea->setStyleSheet(editorListScrollAreaStyle);

        QVBoxLayout* containerLayout=new QVBoxLayout;
        container->setStyleSheet(teStyle::controls());
        container->setLayout(containerLayout);
        containerLayout->setContentsMargins(0,0,0,0);
        containerLayout->setSpacing(0);

        editorLayout->pages.push_back(newscrollarea);
    }
    if(pagecount!=newPageCount){
        QList<int>tmpsizes;
        for(int i =0;i<editorLayout->pages.size();++i){
            pageSplitter->addWidget(editorLayout->pages[i]);
            tmpsizes.push_back(1);
        }
        pageSplitter->setSizes(tmpsizes);
    }
    QVector<teEditor*> tmpeditorlist = editorlist;
    for(int i=0;i<editorLayout->editors.size();++i){
        int pageEditorCount = editorLayout->editors[i].size();
        for(int j =0;j<pageEditorCount;++j){
            for(auto it = tmpeditorlist.begin();it!=tmpeditorlist.end();++it)
                if(editorLayout->editors[i][j]==(*it)->name){
                    editorLayout->pages[i]->widget()->layout()->addWidget(*it);
                    tmpeditorlist.erase(it);
                    break;
                }
        }
    }
    for(teEditor*e:tmpeditorlist){
        editorLayout->pages[0]->widget()->layout()->addWidget(e);
    }
    for(QScrollArea*page:editorLayout->pages){
        ((QVBoxLayout*)(page->widget()->layout()))->addItem(new QSpacerItem(0,0,QSizePolicy::Fixed,QSizePolicy::Expanding));
    }
    installEditorDrag();
}

void teEditorList::connectTaglistWidget(TagListView *in_listWidget){
    if(tagListWidget){
        tagListWidget->setEditorHost(nullptr);
        disconnect(tagListWidget,0,this,0);
    }
    if(!in_listWidget){
        telog("input taglist is nullptr");
        tagListWidget=nullptr;      // do not keep a pointer we just detached from
        return;
    }
    tagListWidget=in_listWidget;
    for(teEditor*e:editorlist){
        e->setTagListWidget(in_listWidget);
    }
    // Undo/redo reorders the rows through layoutChanged (reorderTo() has no
    // signal of its own): keep the ref lists in the main list's order then too.
    if(m_modelLayoutConn)
        disconnect(m_modelLayoutConn);
    if(m_modelRemovedConn)
        disconnect(m_modelRemovedConn);
    if(m_modelInsertedConn)
        disconnect(m_modelInsertedConn);
    if(tagListWidget&&tagListWidget->tagModel()){
        QAbstractItemModel* model=tagListWidget->tagModel();
        m_modelLayoutConn=connect(model,&QAbstractItemModel::layoutChanged,
                                  this,[this]{ syncRefTagOrder(); });
        // Model row signals also arrive for lists whose tagErased predicate
        // signal is suppressed (test lists have isTagsLoaded false and normal
        // undos can detach): keep the derived state and ref order in step.
        m_modelRemovedConn=connect(model,&QAbstractItemModel::rowsRemoved,
                                   this,[this](const QModelIndex&,int,int){
            // Deferred: a derived tag (duo) may be erased, and erasing inside
            // the model's own rowsRemoved emission would nest another removal.
            QTimer::singleShot(0,this,[this]{
                if(!m_readingList){
                    notifyListChanged();
                    syncRefTagOrder();
                }
            });
        });
        m_modelInsertedConn=connect(model,&QAbstractItemModel::rowsInserted,
                                    this,[this](const QModelIndex&,int,int){
            QTimer::singleShot(0,this,[this]{
                if(!m_readingList){
                    notifyListChanged();
                    syncRefTagOrder();
                }
            });
        });
    }
    // The view tells its host directly (TV-03); it must not know this class,
    // because the view also lives in the shared library.
    in_listWidget->setEditorHost(this);
}

void teEditorList::readAll(teTagList *list){
    readList(list);
}

bool teEditorList::mergeEnabled() const
{
    return MergeSwitch;
}

void teEditorList::refreshDecorations()
{
    for(teEditor* editor:editorlist){
        if(!editor)
            continue;
        for(EditorControl* control:editor->controls){
            if(!control)
                continue;
            for(const std::shared_ptr<teTag>& tag:control->linked_tags){
                refreshTagDecoration(tag);
                if(auto* widget=control->tagWidgetFor(tag))
                    widget->refreshStyle();
            }
        }
    }
}

void teEditorList::setMergeEnabled(bool enabled)
{
    MergeSwitch=enabled;
}

void teEditorList::clearAll(){
    unloadList();
}

void teEditorList::onNewTaglistLoaded(){
    for(teEditor*e:editorlist)
        e->clear();
    if(tagListWidget->showing_list){
        disconnect(tagListWidget->showing_list,0,this,0);
    }
}

void teEditorList::readList(teTagList *input_taglist){
    unloadList();
    if(input_taglist)
        connectedList = input_taglist;
    if(!connectedList)
        return;                     // nothing to read (a picture without a caption)
    m_readingList=true;
    {
        // Merges that happen while the list is read are normalisation: they
        // must not leave mergeSuppressed on the survivors (see markMerged).
        LoadedListNormalisationGuard normalising;
        // Reading a list is not editing it. The controls normalise what they read
        // (two mergeable clothes tags become one), and those merges must neither land
        // on the undo stack nor count as "the user changed something" - they were
        // undo steps before, so the first Ctrl+Z after opening a picture undid a merge
        // nobody had asked for.
        teTagList::ChangeSuppressor suppressor(connectedList);
        {
            // Tags absorbed below are erased when this goes out of scope, not while
            // the editors are still reading the list.
            teTagList::RetireDeferrer retireDeferrer(connectedList);
            connect(connectedList,&teTagList::tagInserted,this,&teEditorList::onNewTagInserted,Qt::DirectConnection);
            connect(connectedList,&teTagList::tagEdited,this,&teEditorList::onTagEdited,Qt::DirectConnection);
            connect(connectedList,&teTagList::tagErased,this,&teEditorList::onTagErased,Qt::DirectConnection);
            connect(connectedList,&teTagList::tagMoved,this,[this](std::shared_ptr<teTag>){ syncRefTagOrder(); },Qt::DirectConnection);
            int tagsize=connectedList->size();
            QVector<std::shared_ptr<teTag>>temtaglist = connectedList->getTags();
            for(int i=0;i<tagsize;++i){
                std::shared_ptr<teTag> co=temtaglist[i];
                if(co->type!=teTag::tag)
                    continue;
                for(teEditor*e:editorlist){
                    // TagHandling::Consumed means "a control absorbed this tag" (it was
                    // merged into another one). Removing it is the list's job, and this
                    // is the single place that decides it.
                    if(e->read(co)==TagHandling::Consumed&&connectedList){
                        connectedList->retire(co);
                        break;
                    }
                }
            }
            // A control may also have marked a tag while reading without reporting it
            // (a merge marks the tag it absorbed from inside filter()), so hand every
            // marked tag over as well. Both paths end in teTagList::retire().
            for(const std::shared_ptr<teTag>& co : connectedList->getTags()){
                if(co->retired)
                    connectedList->retire(co);
            }
        }
        // The deferred erases finished above. Only now is the list the state the
        // user sees; snapshotting before the purge kept the absorbed tags in the
        // baseline - a merge rewrote the survivor to the absorbed spelling, so the
        // stale baseline held two identical spellings (or two still-unmerged ones)
        // and the next undo restored that corrupted state.
        if(connectedList)
            connectedList->syncUndoBaseline();
    }
    m_readingList=false;
    // Let the tag list driven editor pages apply their automatic rules (auto
    // convert/delete) now that every control is linked and the undo baseline is
    // set. Then controls that watch tags they do not claim react (duo), and
    // every ref list follows the main list order.
    if(connectedList){
        for(teEditor* e:editorlist)
            if(e)
                for(EditorControl* control:e->controls)
                    if(control)
                        control->listReadFinished(connectedList);
    }
    notifyListChanged();
    syncRefTagOrder();
}

void teEditorList::notifyListChanged()
{
    if(m_notifyingList||m_readingList)
        return;
    m_notifyingList=true;
    for(teEditor* e:editorlist)
        if(e)
            for(EditorControl* control:e->controls)
                if(control)
                    control->onListChanged();
    m_notifyingList=false;
}

void teEditorList::syncRefTagOrder()
{
    if(!tagListWidget||!tagListWidget->showing_list)
        return;
    const QVector<std::shared_ptr<teTag>> order=tagListWidget->showing_list->getTags();
    for(teEditor* e:editorlist)
        if(e)
            for(EditorControl* control:e->controls)
                if(auto* list=dynamic_cast<teRefTagListWidget*>(control))
                    list->syncToOrder(order);
}

void teEditorList::onTagErased(std::shared_ptr<teTag> in_tag)
{
    Q_UNUSED(in_tag);
    notifyListChanged();
}

void teEditorList::unloadList(){
    m_readingList=false;
    m_notifyingList=false;
    for(teEditor*e:editorlist){
        e->clear();
    }
    if(connectedList){
        disconnect(connectedList,0,this,0);
        connectedList=nullptr;
    }
}

void teEditorList::onNewTagInserted(std::shared_ptr<teTag> in_tag){
    if(in_tag->type!=teTag::tag)
        return;
    for(teEditor*e:editorlist)
        if(e->read(in_tag)==TagHandling::Consumed){
            notifyListChanged();
            syncRefTagOrder();
            return;
        }
    notifyListChanged();
    syncRefTagOrder();
}

void teEditorList::onTagEdited(std::shared_ptr<teTag> in_tag){
    bool consumed=false;
    for(teEditor*e:editorlist){
        if(e->re_read(in_tag)==TagHandling::Consumed){
            consumed=true;
            break;
        }
    }
    if(consumed){
        notifyListChanged();
        syncRefTagOrder();
        return;
    }
    // The text changed, and the decoration is a function of it. Doing it here
    // covers every control, including the ones that handle their own edits and
    // never go through EditorControl::re_read().
    refreshTagDecoration(in_tag);
    notifyListChanged();
    syncRefTagOrder();
}
const QString editorListScrollAreaStyle = qsl(R"(QScrollArea{border:1px solid #4c399e;}
QScrollArea:hover{
    border-color: #6045d6;
}
QScrollArea:!hover{
    border-color: #4c399e;
}
QScrollBar{background:#5421ff;}
QScrollBar::vertical{margin: 12px 0px 12px 0px;border:0px solid #5421ff;width:10px;}
QScrollBar::horizontal{margin: 0px 12px 0px 12px;border:0px solid #5421ff;height:10px;}
QScrollBar::handle:!pressed{background:#7751f3;border:1px solid #c5a9f7;}
QScrollBar::handle:pressed{background:#c5a9f7;}

QScrollBar::handle:vertical{min-height:20px;}
QScrollBar::handle:vertical{min-width:20px;}
QScrollBar::up-arrow:vertical{
    border-image: url(":/icons/scroll-chevron-up.svg");
    width:10px;height:10px;
}
QScrollBar::down-arrow:vertical{
    border-image: url(":/icons/scroll-chevron-down.svg");
    width:10px;height:10px;
}

QScrollBar::left-arrow:horizontal {
    border-image: url(":/icons/scroll-chevron-left.svg");
    width:10px;height:10px;
}
QScrollBar::right-arrow:horizontal {
    border-image: url(":/icons/scroll-chevron-right.svg");
    width:10px;height:10px;
}
QScrollBar::sub-page,QScrollBar::add-page {
    background-color: #6d6292;
}
QScrollBar::sub-line:vertical {
    subcontrol-position: top;
    subcontrol-origin: margin;
    background-color: #6644d6;
    border: 0px solid #e7dfff;
    height:12px;
    width:10px;
}
QScrollBar::add-line:vertical {
    subcontrol-position: bottom;
    subcontrol-origin: margin;
    background-color: #6644d6;
    border: 0px solid #e7dfff;
    height: 12px;
    width:10px;
}

QScrollBar::sub-line:horizontal {
    subcontrol-position: left;
    subcontrol-origin: margin;
    background-color: #6644d6;
    border: 0px solid #e7dfff;
    height:10px;
    width:12px;
}
QScrollBar::add-line:horizontal {
    subcontrol-position: right;
    subcontrol-origin: margin;
    background-color: #6644d6;
    border: 0px solid #e7dfff;
    height: 10px;
    width:12px;
})");

namespace {
constexpr auto kEditorDragMime = "application/x-tq-editor-name";
}

void teEditorList::installEditorDrag()
{
    for(teEditor* editor:editorlist){
        auto* standard=dynamic_cast<teEditor_standard*>(editor);
        if(!standard)
            continue;
        if(standard->editor_switch->property("tqEditorDrag").toBool())
            continue;
        standard->editor_switch->setProperty("tqEditorDrag",true);
        standard->editor_switch->installEventFilter(this);
    }
    for(QScrollArea* page:editorLayout->pages){
        page->setAcceptDrops(true);
        page->viewport()->setAcceptDrops(true);
        page->widget()->setAcceptDrops(true);
        for(QWidget* widget:{static_cast<QWidget*>(page),page->viewport(),page->widget()}){
            if(widget->property("tqEditorDrop").toBool())
                continue;
            widget->setProperty("tqEditorDrop",true);
            widget->installEventFilter(this);
        }
    }
}

bool teEditorList::eventFilter(QObject* watched,QEvent* event)
{
    // Source: the title button of a page.
    for(teEditor* editor:editorlist){
        auto* standard=dynamic_cast<teEditor_standard*>(editor);
        if(!standard||standard->editor_switch!=watched)
            continue;
        if(event->type()==QEvent::MouseButtonPress){
            auto* mouse=static_cast<QMouseEvent*>(event);
            if(mouse->button()==Qt::LeftButton){
                m_editorDragStart=mouse->globalPosition().toPoint();
                m_editorDragName=editor->name;
            }
        }else if(event->type()==QEvent::MouseMove&&!m_editorDragName.isEmpty()){
            auto* mouse=static_cast<QMouseEvent*>(event);
            if(!(mouse->buttons()&Qt::LeftButton))
                return false;
            if((mouse->globalPosition().toPoint()-m_editorDragStart).manhattanLength()
                <QApplication::startDragDistance())
                return false;
            auto* drag=new QDrag(this);
            drag->setPixmap(editor->grab());
            auto* mime=new QMimeData;
            mime->setData(kEditorDragMime,m_editorDragName.toUtf8());
            drag->setMimeData(mime);
            drag->exec(Qt::MoveAction);
            m_editorDragName.clear();
            return true;
        }
        return false;
    }

    // Target: a page column (scroll area, its viewport or its container).
    int pageIndex=-1;
    for(int i=0;i<editorLayout->pages.size();++i){
        QScrollArea* page=editorLayout->pages[i];
        if(watched==page||watched==page->viewport()||watched==page->widget()){
            pageIndex=i;
            break;
        }
    }
    if(pageIndex<0)
        return false;
    QScrollArea* page=editorLayout->pages[pageIndex];

    // A drag of the window/splitter changes how tall a page viewport is: the
    // ref lists on it must re-decide how many rows fit without a scrollbar.
    if(event->type()==QEvent::Resize){
        const int viewportHeight=page->viewport()?page->viewport()->height():0;
        if(viewportHeight>0
           &&page->property("tqRefViewportHeight").toInt()!=viewportHeight){
            page->setProperty("tqRefViewportHeight",viewportHeight);
            teRefTagListWidget::schedulePageRebalance(page);
        }
        return false;
    }
    if(event->type()==QEvent::Show){
        teRefTagListWidget::schedulePageRebalance(page);
        return false;
    }

    const auto hasEditor=[&](const QMimeData* mime){
        return mime&&mime->hasFormat(kEditorDragMime);
    };
    if(event->type()==QEvent::DragEnter||event->type()==QEvent::DragMove){
        auto* drop=static_cast<QDropEvent*>(event);
        if(hasEditor(drop->mimeData())){
            drop->setDropAction(Qt::MoveAction);
            drop->accept();
            return true;
        }
        return false;
    }
    if(event->type()==QEvent::Drop){
        auto* drop=static_cast<QDropEvent*>(event);
        if(!hasEditor(drop->mimeData()))
            return false;
        const QString name=QString::fromUtf8(drop->mimeData()->data(kEditorDragMime));
        if(name.isEmpty())
            return false;
        QWidget* container=editorLayout->pages[pageIndex]->widget();
        // The drop event may be delivered to the viewport or to the scroll area,
        // neither of which shares the container's origin. Using the raw event
        // position compared that against widget geometry in another coordinate
        // system, which shifted the row by one: A dropped on B's lower half used
        // to land after C. Map from the receiving widget into the container.
        QPoint pos=drop->position().toPoint();
        if(auto* receiver=qobject_cast<QWidget*>(watched))
            pos=container->mapFrom(receiver,pos);
        QVector<QPair<QString,QRect>> anchors;
        if(QLayout* layout=container->layout()){
            for(int i=0;i<layout->count();++i){
                auto* editorWidget=dynamic_cast<teEditor*>(layout->itemAt(i)->widget());
                if(editorWidget)
                    anchors.append({editorWidget->name,editorWidget->geometry()});
            }
        }
        // See editorDropRow(): the dragged editor is not an anchor, so the row
        // is already the index to insert at after it has been removed.
        int row=editorDropRow(anchors,name,pos.y());
        for(QStringList& page:editorLayout->editors)
            page.removeAll(name);
        if(pageIndex>=editorLayout->editors.size())
            return false;
        row=std::max(0,std::min(row,int(editorLayout->editors[pageIndex].size())));
        editorLayout->editors[pageIndex].insert(row,name);
        drop->setDropAction(Qt::MoveAction);
        drop->accept();
        // Rebuild after the drop event returns: setEditorsToPages() reparents and
        // may delete empty pages.
        QTimer::singleShot(0,this,[this]{ setEditorsToPages(); });
        return true;
    }
    return false;
}
