#ifndef TEREFTAGLISTWIDGET_H
#define TEREFTAGLISTWIDGET_H
#include"tetag.h"
#include"tetaglistwidget.h"
#include <QPointer>

class teRefTagWidget: public teTagWidgetBase
{
    Q_OBJECT
public:
    std::set<teRefWordWidget*>wordWidgets;
    teRefTagWidget(QWidget*parent=nullptr):teTagWidgetBase(parent){setStyle(teTagWidget::normal);}
    teRefTagWidget(std::shared_ptr<teTag>incore,QWidget*parent=nullptr):teTagWidgetBase(incore,parent){load();setStyle(teTagWidget::normal);}
    ~teRefTagWidget(){
    }
    virtual void readCore(std::shared_ptr<teTag>in_core)override;

    /// The editor's tag list builds its words from the tag core.
    bool ownsWordWidgets() const override { return false; }

    virtual void load()override;
    /**
     * @brief Merge review: an inactive row is inert, struck through, 90% opaque.
     *
     * `mergeActive == false` means the row will be dropped on save; letting the
     * ref list capture it (click/drag/context menu) would let the user edit a tag
     * that is on its way out. The main list still shows it (with a strike-through
     * too) so the decision stays visible.
     */
    void applyMergeAppearance();
    void clearWordWidgets()override;
    void self_giveback();
    void eraseCore(teTagList*list){
        list->erase(core);
    }
    void worddroped(teWordWidgetBase*in_word,int xpos)override;
    /// Tag order in a ref list always mirrors the main tag list: no dragging.
    void mouseMoveEvent(QMouseEvent*) override {}
};

bool teRefTagCmp(teRefTagWidget*a,teRefTagWidget*b);
class teRefTagListWidget:public teTagListWidgetBase{
public:
    std::map<teRefTagWidget*,teTagList*,bool(*)(teRefTagWidget*,teRefTagWidget*)>tags{teRefTagCmp};
    TagListView*parentTagListWidget=nullptr;
    teRefTagListWidget(QWidget*parent):teTagListWidgetBase(12,parent){updateAdaptiveHeight();}
    teRefTagListWidget(TagListView*parentlist,QWidget*parent):teTagListWidgetBase(12,parent),parentTagListWidget(parentlist){updateAdaptiveHeight();}
    ~teRefTagListWidget(){}
    void keyPressEvent(QKeyEvent *event) override;
    /**
     * @brief ↑/↓ Move the selection in the list (keyboard mode of ref panel).
     *
     * Normal press: single selection movement; Shift: selects all from the main selection point to the target (only increases, not decreases);
     * Ctrl: Move the cursor over, and the items selected before moving will remain selected. Disable line (merge underlined) skipping.
     */
    void moveSelectionRow(int delta,Qt::KeyboardModifiers modifiers);
    /**
     * @brief Tab cannot be eaten by the focus chain first.
     *
     * QWidget::event() First adjust focusNextPrevChild() on Tab, then return to true and change the focus directly.
     * There is no way to get to keyPressEvent - so "Tab manual merge" never responds, and Shift+M
     * (Does not participate in focus navigation) but is normal. Lists that support manual merging leave Tab to their own keyPressEvent.
     */
    bool focusNextPrevChild(bool next) override;
    /**
     * @brief What the "+" button of this list does.
     *
     * Ctrl+W is the keyboard form of the same gesture (the user asked for it):
     * the list that owns an add-widget control overrides this to open it, and a
     * list without a "+" does nothing.
     */
    virtual void addButtonClicked(){}
    /**
     * @brief "insert above / below": Open the new window and insert the new tag above/below the current position.
     *
     * The base class does not add a new window and does nothing; the list in the editor (teTagListControl) overwrites it.
     */
    virtual void insertRequested(bool below){ Q_UNUSED(below); }
    virtual int setSelectRange(teTagWidgetBase*in,bool ifclear=true)override;
    void setSelectAll();
    /**
     * @brief Re-applies the merge look to every row that is already on screen.
     *
     * Turning a merge chip into "do not write this" changes `mergeActive` on a
     * core the ref widget already shows; without this the row kept looking
     * active (and stayed clickable) until the picture was reloaded.
     */
    void refreshMergeAppearance();
    void clear(teTagList *in=nullptr)override;
    int findindex(std::shared_ptr<teTag>in_tag);
    int findindex(teTagWidgetBase*in_tag);

    virtual void tagDestroy(int index);
    virtual void tagDestroy(std::shared_ptr<teTag>tag=nullptr);
    virtual void tagErase(int index)override;
    virtual void tagErase(std::shared_ptr<teTag>tag=nullptr)override;
    std::map<teRefTagWidget*,teTagList*,bool(*)(teRefTagWidget*,teRefTagWidget*)>::iterator findIterator(std::shared_ptr<teTag>tag);
    void findAndErase(std::shared_ptr<teTag>in_core);
    /**
     * @brief Adaptive height: recompute the list height on the next event-loop turn.
     *
     * Inside an editor page this delegates to rebalancePage() for the whole
     * page; a standalone list keeps the baseline cap (up to 4 rows + 10px).
     */
    void updateAdaptiveHeight();
    /**
     * @brief Recompute the heights of every ref list on one editor page.
     *
     * With room to spare (the page's layout does not overflow its viewport)
     * the lists grow past the old 4-row cap, sharing the spare height a row at
     * a time and never pushing the page into a vertical scrollbar. When even
     * the baseline (at most 4 rows + 10px) overflows, the baseline is kept.
     * Called when tags change and whenever the page viewport is resized.
     */
    static void schedulePageRebalance(QScrollArea* page);
    static void rebalancePage(QScrollArea* page);
    /// Measure again when redisplaying: tag added before page reconstruction did not have the real height at that time.
    void showEvent(QShowEvent* event) override;
    /**
     * @brief Reorders the rows to the order of `order` (the main tag list).
     *
     * Only tags this list shows are moved; the relative order of the rest is
     * untouched. Called after inserts/edits/reorders/undo in the main list so
     * a ref list can never disagree with it.
     */
    void syncToOrder(const QVector<std::shared_ptr<teTag>>& order);
    /// The step that actually measures the height (standalone list fallback; inside an editor page the whole page is rebalanced).
    void applyAdaptiveHeight();
    bool m_heightUpdatePending=false;
    /// The newest row that still has to be scrolled into view next turn.
    QPointer<teRefTagWidget> m_pendingReveal;
    bool m_revealPending=false;
    void Destroy(teRefTagWidget*tag);
    virtual void connectTag(teTagWidgetBase* tag)override{
        teTagListWidgetBase::connectTag(tag);
        tag->core->teConnect(teCallbackType::destroy,this,(void (teRefTagListWidget::*)(std::shared_ptr<teTag>))&teRefTagListWidget::tagErase,tag->core);
    }
    void tagdroped(teTagWidgetBase *in_tag,int modifiers)override;
    virtual void tagInsertAbove(bool edit=true,std::shared_ptr<teTag>newtag=nullptr,int removeDuplicate=1)override;
    virtual void tagInsertBelow(bool edit=true,std::shared_ptr<teTag>newtag=nullptr,int removeDuplicate=1)override;
    void tagInsertAbove(bool edit,std::shared_ptr<teTag>newtag,teTagList*list,int removeDuplicate=1);
    void tagEdit(std::shared_ptr<teTag>tag, QString text,int removeDuplicate=1,bool ifemit=true)override;
    virtual void paste() override;
    /**
     * @brief Cut = copy + delete from ownership list.
     *
     * The base class cut() replaces tagErase() - that just takes ref widget back into the pool, tag body
     * Still in tag list (bug repaired this time). tagDestroy() go Destroy(): from
     * taglistwidget->showing_list delete core, destroy callback and then discard widget,
     * This applies to both single selection and multiple selection.
     */
    void cut()override{
        QApplication::clipboard()->setText(getSelectText());
        tagDestroy();
    }
    /// delete: in the right-click menu is the same as Ctrl+D, and is deleted from the belonging list (not just widget).
    void deleteSelection()override{ tagDestroy(); }
    virtual teTagWidgetBase* taginsert(int index,std::shared_ptr<teTag>in_tag,int removeDuplicate=-1,bool select=false)override;
    virtual teTagWidgetBase* taginsert(int index,std::shared_ptr<teTag>in_tag,teTagList*in_list,int removeDuplicate=-1,bool select=false);
};

#endif // TEREFTAGLISTWIDGET_H
