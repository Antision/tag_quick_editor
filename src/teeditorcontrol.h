#ifndef TEEDITORCONTROL_H
#define TEEDITORCONTROL_H
#include"tetag.h"
#include"tereftaglistwidget.h"
#include"tesignalwidget.h"

#include <QPointer>
#include <QRegularExpression>

class TagListView;
struct teEditor;
struct anytype{
    template<typename...Args>
    anytype(Args...args){}
    template<typename T>
    operator T&&(){}
};

/**
 * @brief Count the total number of "people" tag in tag list.
 *
 * Pure function, calculated every time it is asked. Recognize three writing methods: "1girl"/"2girls" (counting),
 * "6+girls"/"10+others" (the number is the integer before "+"), "multiple girls"
 * (If the user clearly writes down multiple people, it will be counted as 2). breasts group uses it to judge girls>1;
 * mouth/hair length Group uses isMultiPeople().
 */
inline int countNounTags(teTagList* list,const QString& noun)
{
    if(!list)
        return 0;
    const QRegularExpression counted(QStringLiteral(R"(^(\d+)\+?%1s?$)").arg(noun));
    const QRegularExpression multiple(QStringLiteral(R"(^multiple\s?%1s?$)").arg(noun));
    int total=0;
    for(const std::shared_ptr<teTag>& tag:list->getTags()){
        if(!tag||tag->retired)
            continue;
        const QString text=static_cast<QString>(*tag);
        const auto count=counted.match(text);
        if(count.hasMatch())
            total+=qMax(0,count.captured(1).toInt());
        else if(multiple.match(text).hasMatch())
            total+=2;
    }
    return total;
}

/**
 * @brief Is this picture a "multiplayer" picture (girl+boy+other total > 1).
 *
 * Multiplayer relaxation for mouth and hair length. "multiple girls" etc. tag has already put 2
 * Counted into the corresponding noun, there is no need to judge the "multiple peoples" box separately.
 */
inline bool isMultiPeople(teTagList* list)
{
    if(!list)
        return false;
    // "multiple views" and "duo" are explicit multi-person/multi-pose markers
    // even without a counted noun tag: a multiple-views picture may show one
    // person in several outfits/expressions, and duo always means two people.
    // The multiplayer relaxations must treat them like two counted people.
    for(const std::shared_ptr<teTag>& tag:list->getTags()){
        if(!tag||tag->retired)
            continue;
        const QString text=static_cast<QString>(*tag);
        if(text==qsl("multiple views")||text==qsl("duo"))
            return true;
    }
    return countNounTags(list,QStringLiteral("girl"))
          +countNounTags(list,QStringLiteral("boy"))
          +countNounTags(list,QStringLiteral("other"))>1;
}

/**
 * @brief True when the numbered count tags describe exactly two people.
 *
 * Only the three forms the "duo" rule names: `1girl` + `1boy`, `2girls` or
 * `2boys` (with no other noun counted). The `multiple <noun>` tags the
 * "multiple people" box writes are ignored here - they are a consequence of
 * the counts, not a second person.
 */
inline bool isTwoPersonCountTags(teTagList* list)
{
    if(!list)
        return false;
    static const QRegularExpression counted(QStringLiteral(R"(^(\d+)\+?(girl|boy|other)s?$)"));
    int girls=0,boys=0,others=0;
    for(const std::shared_ptr<teTag>& tag:list->getTags()){
        if(!tag||tag->retired)
            continue;
        const auto match=counted.match(static_cast<QString>(*tag));
        if(!match.hasMatch())
            continue;
        const int n=match.captured(1).toInt();
        const QString noun=match.captured(2);
        if(noun==QStringLiteral("girl"))
            girls+=n;
        else if(noun==QStringLiteral("boy"))
            boys+=n;
        else
            others+=n;
    }
    return others==0&&((girls==2&&boys==0)||(girls==0&&boys==2)||(girls==1&&boys==1));
}

/**
 * @brief The noun a "how many" or a "multiple <noun>" tag is about.
 *
 * "2girls" / "10+others" / "multiple girls" / "1girl" -> "girl" / "other" /
 * "girl" / "girl"; anything else gives an empty string. Singular, because the
 * question the caller asks is "does *this thing* still have more than one?" -
 * the count and the "multiple <noun>" line the box wrote from it are two
 * spellings of one fact, and they disagree about plurality exactly when the
 * count has just been edited down to one.
 */
inline QString countedNoun(const QString& text)
{
    static const QRegularExpression counted(QStringLiteral(R"(^\d+\+?(.+)$)"));
    static const QRegularExpression multiple(QStringLiteral(R"(^multiple\s?(.+)$)"));
    QRegularExpressionMatch match=counted.match(text);
    if(!match.hasMatch())
        match=multiple.match(text);
    if(!match.hasMatch())
        return QString();
    QString noun=match.captured(1);
    if(noun.endsWith(QLatin1Char('s')))
        noun.chop(1);
    return noun;
}

/// Depth of a tag list being read in (teEditorList::readList).
///
/// Merges done while a picture is read are normalisation, not a step the user
/// can undo, so they must not leave `mergeSuppressed` on the surviving tags:
/// that mark belongs to automatic merges of a user gesture (undo has to stick).
/// A loaded tag that stays marked would refuse to auto-merge with another
/// loaded tag later, even after the picture was edited into a mergeable state.
extern int loadedListNormalisationDepth;
struct LoadedListNormalisationGuard{
    LoadedListNormalisationGuard(){ ++loadedListNormalisationDepth; }
    ~LoadedListNormalisationGuard(){ --loadedListNormalisationDepth; }
    LoadedListNormalisationGuard(const LoadedListNormalisationGuard&)=delete;
    LoadedListNormalisationGuard& operator=(const LoadedListNormalisationGuard&)=delete;
};

/**
 * @brief What every editor control has in common: tags it claimed, and nothing
 *        else.
 *
 * A teObject because a tag is not a QObject and cannot connect to one: a tag
 * announces "I was edited" / "I am going away" through teObject, so whoever wants
 * to hear it has to be one. Nothing else about this class needs the base - it
 * owns no signal of its own (edited() relays teCallbackType::edit).
 *
 * Concrete controls add this to a widget (a `QPushButton`, a `QComboBox`, ...) or
 * to `teRefTagListWidget`, which is a teObject itself. The virtual base is what
 * makes the two halves of a tag list control share one teObject, so a tag sees a
 * single receiver whether the list half or the control half subscribed. That is
 * also why teDisconnect(tag) on such a control drops both sets.
 */
class EditorControl:virtual public teObject{
public:
    std::set<std::shared_ptr<teTag>>linked_tags;
    teEditor* editor=nullptr;
    TagListView* taglistwidget=nullptr;
    std::set<QString>captureList;
    /// "Is this my tag?" - deliberately still a plain question, not a TagHandling:
    /// it changes nothing and only the control itself decides what to do with the
    /// answer (that is read()).
    virtual bool filter(std::shared_ptr<teTag> tag) const =0;
    /// Calls filter() from outside. Only the regression check uses it, to
    /// attribute the cost of reading a tag list to the control causing it.
    bool filterForTiming(std::shared_ptr<teTag> tag) const { return filter(tag); }
    /// Same for refreshState().
    void refreshStateForTiming(){ refreshState(); }
    /// Re-checks a tag this control already linked (it was edited).
    virtual TagHandling re_read(std::shared_ptr<teTag>tag);
    /// Offers a tag to this control; see TagHandling.
    virtual TagHandling read(std::shared_ptr<teTag>tag);
    virtual void reset()=0;
    virtual void clear()=0;
    /**
     * @brief Drops control-specific state when the control is cleared.
     *
     * The clear() of every control kind calls this *first*, so a subclass never
     * has to override clear() just to forget a pointer or a remembered sub-state
     * (several controls in teeditor_derive.cpp did). What is left in the subclass
     * is its actual policy.
     */
    virtual void resetPolicy(){}
    virtual void link(std::shared_ptr<teTag>in_tag);
    virtual void unlink(std::shared_ptr<teTag> in_tag);
    bool ifrefreshState=true;
    /**
     * @brief Brings the control's own display in line with its linked tags.
     *
     * Not pure: several controls have nothing to show beyond what the base does.
     */
    virtual void refreshState(){}
    /**
     * @brief The shown tag list changed (a tag was inserted, edited or erased).
     *
     * Controls whose derived state depends on tags they do not claim (the
     * "multiple people" box watching the people counts for `duo`) override
     * this; the default does nothing.
     */
    virtual void onListChanged(){}
    /// Called once after the editors finished reading a newly loaded tag list
    /// (the auto convert/delete page applies its rules here).
    virtual void listReadFinished(teTagList*){}
    virtual bool linked(std::shared_ptr<teTag>tag);
    virtual void setTaglistwidget(TagListView* in_taglistwidget);
    /**
     * @brief The widget that displays `core` in this editor's tag list.
     *
     * The main image tag list draws tags through a delegate and owns no widget
     * per tag, so editors resolve the widget they created themselves (returns
     * nullptr when the tag is not shown here).
     */
    teTagWidgetBase* tagWidgetFor(std::shared_ptr<teTag> core) const;
    /**
     * @brief Drops the claim on one tag: disconnect it, forget it, refresh.
     *
     * This is what unlink() is, and it is what a control with a second set of
     * claimed tags needs as well (see teTagCheckBoxPlus), so it takes the set to
     * drop it from instead of assuming linked_tags.
     */
    void dropClaim(std::shared_ptr<teTag> tag,std::set<std::shared_ptr<teTag>>& tags);
    /**
     * @brief Drops every subscription this control holds on `tags`, then empties it.
     *
     * Every control's clear() spelled this loop out (four copies, in four
     * slightly different orders), and the second set a check box plus claims
     * needed a fifth. Doing it in one place is what makes "a cleared control is
     * never called again" a property of the base class instead of a habit that
     * has to be remembered.
     */
    static void dropAll(std::set<std::shared_ptr<teTag>>& tags,teObject* owner);
    void clearLinks();
    /**
     * @brief May these two tags still be merged automatically?
     *
     * No when both were merged together once already: that is what makes undoing a
     * merge stick (see teTag::mergeSuppressed). One unmarked side is enough to
     * allow it again, which is what editing either tag produces.
     */
    static bool mergeAllowed(const teTag& first,const teTag& second){
        return !(first.mergeSuppressed&&second.mergeSuppressed);
    }
    /**
     * @brief Marks both sides of a merge that is happening now.
     *
     * The mark has to reach the state undo will restore, not only the live tags:
     * the step was opened before this merge, so its copies are marked as well.
     */
    void markMerged(teTag& survivor,teTag& absorbed);
    /**
     * @brief While this is alive the control ignores its own state changes.
     *
     * Several controls guard their own updates with an `excute` counter and a
     * hand-written --excute/++excute pair around the block. A return or an
     * exception in the middle of such a block left the counter off by one, and
     * the control then swallowed every later click. The guard cannot be
     * unbalanced.
     */
    struct UpdateGuard {
        int& depth;
        explicit UpdateGuard(int& d):depth(d){ --depth; }
        ~UpdateGuard(){ ++depth; }
        UpdateGuard(const UpdateGuard&)=delete;
        UpdateGuard& operator=(const UpdateGuard&)=delete;
    };
    /**
     * @brief Announces that this control changed one of its tags.
     *
     * teCallbackType::edit - the same thing a tag says when its text changed, so
     * the group around a control (the label above the "multiple people" row)
     * listens to the control exactly the way it listens to a tag.
     */
    void edited();

    /**
     * @brief A stable name for this control.
     *
     * The secondary button menus name their .ui file after it (SC-10) and the
     * mark rules address controls by it, so it has to come from the control, not
     * from an index in a page. Defaults to the widget's object name.
     */
    virtual QString controlId() const;
    /**
     * @brief Where this control is on screen, in global coordinates.
     *
     * The secondary menus anchor themselves with this, and a menu is a top-level
     * window: screen coordinates are exactly what it needs.
     */
    virtual QRect visualRect() const;
    /**
     * @brief Where this control is, in `space`'s coordinates.
     *
     * The connection lines (S7) are painted inside one window, so they have to be
     * measured in that window. Screen coordinates made them depend on the window's
     * position, and the window position is what was not the same for every widget
     * (see ConnectivityOverlay::collectSegments).
     */
    QRect visualRectIn(QWidget* space) const;
    /**
     * @brief Extension point: repaint the marks this control puts on its tags.
     *
     * MARK-02 A: a control that gives its tags a look declares the mark here
     * (`mark` = a colour name, an emoji or a PNG path) and the base class stamps
     * it on every linked tag as `tag->setMark(controlId(), mark)`. The delegate
     * then draws it through TagMarkRegistry::resolve(), exactly like the marks
     * the annotation rules produce.
     *
     * The mark lives as long as the claim does: unlink()/clearLinks() drop it,
     * which is what makes "unticking the box removes what ticking it wrote" hold
     * for the look as well. Called from link() and after a claim is dropped.
     * An empty `mark` means "this control paints nothing" and costs one branch.
     */
    virtual void applyMarks();
    /// The mark this control stamps on its linked tags; empty means none.
    QString mark;
    /**
     * @brief The owner id the current marks were written with.
     *
     * Remembered instead of asking controlId() again: clear() runs from
     * destructors, where a virtual call would no longer reach the subclass, and
     * a mark has to be dropped under the same key it was set with.
     */
    QString markOwner;
    virtual ~EditorControl(){}
};

/**
 * @brief The "which buttons may be on together" rules of a button group, as data.
 *
 * Every group expresses the same three ideas: "only one of these may be on",
 * "this one implies that one", and "that one is meaningless on its own". Kept
 * as data, the rules can be read as a whole and applied by one function
 * (applyButtonRules), and they can be tested without clicking anything.
 *
 * A group fills `rules` in its constructor and needs no reform() at all; the two
 * groups whose rules are order dependent (ponytail, hair length) keep their own
 * pure functions and are pinned by the regression harness.
 *
 * -- General rules for mutually exclusive buttons (observed by all teTagButtonGroup) ---------------------------
 *
 * 1. **tag list When mutual exclusion is violated, tag list shall prevail. ** More than two items of this group exist in the list at the same time
 * When tag (caused by multi-player images and automatic merging being revoked/prohibited), the control does not rewrite them into a word string:
 * Each tag lights up its own button. If the user clicks off one of them, only its own tag will be deleted. Other buttons will be deleted.
 * The activation state has no effect; when the user lights an extinguished button, the mutually exclusive semantics are restored - other buttons
 * (and tag) will be destroyed together.
 * 2. **Multiplayer relaxation that relies on controls. ** A group can declare dependence on other controls/number of people status
 * (multiTagMode()): When the conditions are met, the mutual exclusion is temporarily invalid. Each lit button maintains a
 * tag, do not delete each other; the automatic merge that is still valid in the group (such as breasts) will proceed as usual.
 * - When breasts:girls > 1 (only girl, excluding boy/other) large/medium/small
 * They are not mutually exclusive; "breasts" is the common name of the whole group. Clicking it deletes the entire family of tag.
 * - open/closed mouth:girl+boy+other > 1, or multiple peoples activated.
 * - very long/short/medium hair: is the same as mouth condition; multiTagMode() is under very
 * long Unbundling - very only writes "very long hair", long only writes "long hair".
 * Keep the original logic when there are not multiple people: mutual exclusion, very implies long, automatic merge very long hair
 * and long hair, prohibit "long short hair".
 * 3. The number of people is calculated by countNounTags() ("1girl"/"2girls"/"6+girls"/"multiple girls"),
 * Recalculate each time you click and do not cache - it will take effect on the next click after the number of people changes.
 */
struct ButtonRuleSet {
    /// At most one member of each group may be on. The one that was clicked wins.
    QVector<QVector<int>> exclusive;
    /// One button implies another.
    struct Implication {
        int first;
        int second;
        /// Buttons that cancel the implication when one of them is on: "very long
        /// hair" implies "long hair" only when the hair is not short.
        QVector<int> unless;
    };
    QVector<Implication> implies;
    /// A button that is meaningless while none of `others` is on.
    struct Requirement {
        int button;
        QVector<int> others;
    };
    QVector<Requirement> needsOneOf;
};

/**
 * @brief The button states after `clicked` was toggled, with `rules` applied.
 *
 * Pure: `checkedIn` is the state Qt delivered (the clicked button already has its
 * new state) and the result is what the buttons have to be set to. The order is
 * what a user expects from a click: the button just turned off takes the ones
 * that imply it with it, the exclusivity of the button just turned on wins, and
 * only then are implications followed - so a rule can never re-check a button the
 * user just unchecked.
 */
inline QVector<bool> applyButtonRules(int clicked,const QVector<bool>& checkedIn,
                                      const ButtonRuleSet& rules)
{
    QVector<bool> checked = checkedIn;
    auto on=[&](int i){ return i>=0&&i<checked.size()&&checked[i]; };
    auto set=[&](int i,bool state){ if(i>=0&&i<checked.size()) checked[i]=state; };

    // 1. The clicked button was turned off: nothing that implies it may stay on.
    if(!on(clicked))
        for(const ButtonRuleSet::Implication& rule:rules.implies)
            if(rule.second==clicked)
                set(rule.first,false);

    // 2. Exclusivity: the clicked button wins its groups.
    if(on(clicked))
        for(const QVector<int>& group:rules.exclusive)
            if(group.contains(clicked))
                for(int other:group)
                    if(other!=clicked)
                        set(other,false);

    // 3. What the clicked button implies.
    if(on(clicked))
        for(const ButtonRuleSet::Implication& rule:rules.implies){
            if(rule.first!=clicked)
                continue;
            bool blocked=false;
            for(int unless:rule.unless)
                blocked = blocked||on(unless);
            if(!blocked)
                set(rule.second,true);
        }

    // 4. A button that needs company.
    for(const ButtonRuleSet::Requirement& rule:rules.needsOneOf){
        if(!on(rule.button))
            continue;
        bool has=false;
        for(int other:rule.others)
            has = has||on(other);
        if(!has)
            set(rule.button,false);
    }
    return checked;
}

class teTagButtonGroup:public QWidget,public EditorControl{
    Q_OBJECT
public:
    struct item{
        QWidget*widget;
        QString data;
        bool ifbutton;
        bool ifspace=true;
        bool ifvariablePos=false;
    };
    struct in_item{
        QString text;
        QString data;
        bool ifbutton;
        bool ifspace=true;
        bool ifvariablePos=false;
    };
    QHBoxLayout*layout;
    QButtonGroup* group;
    QVector<QPushButton*>buttons;
    QVector<item>allwidgets;
    teTagButtonGroup(const QVector<in_item>&in_buttons,QWidget*parent=nullptr,QString* styleSheet_button=nullptr,QString* styleSheet_label=nullptr);
    virtual void reset()override;
    virtual void onClicked(int id);
    virtual void clear()override;
    virtual bool filter(std::shared_ptr<teTag> tag) const override;
    virtual void refreshState()override;
    /// The group's rules; a subclass fills this in and gets reform() for free.
    ButtonRuleSet rules;
    /**
     * @brief Sets the buttons to the states the group's rules ask for.
     *
     * This is the whole of "reforming" a group: read the states, apply the rules,
     * write back the ones that differ. Groups whose rules are order dependent
     * (ponytail, hair length) override reform() with their own pure function.
     */
    void applyRules(int id){
        QVector<bool> checked(buttons.size());
        for(int i=0;i<buttons.size();++i)
            checked[i]=buttons[i]->isChecked();
        const QVector<bool> after = applyButtonRules(id,checked,rules);
        for(int i=0;i<buttons.size();++i)
            if(buttons[i]->isChecked()!=after[i])
                buttons[i]->setChecked(after[i]);
    }
    virtual void reform(int id){ applyRules(id); }
    std::unordered_set<QString> defaultFiltStrings;
    virtual void getDefaultFiltStrings();

    /**
     * @brief Multiplayer relaxation: Whether the group should "write one tag for each button" at the moment.
     *
     * See ButtonRuleSet above for general rules. Off by default; groups that depend on the number of people (breasts,
     * mouth, hair length) press countNounTags()/isMultiPeople() to calculate now and not cache.
     */
    virtual bool multiTagMode() const;
    /**
     * @brief multiTagMode() tag text corresponding to the next button.
     *
     * By default, press the "only light this one button" combination (onClicked()'s same set of word order, shared label
     * The words are still attached at the end, resulting in "open mouth" / "cat ears"); a group with special combination rules
     * ("very long hair" of hair length) overwrites it.
     */
    virtual QString tagTextForButton(int buttonId) const;
    /// Click of multiTagMode(): on = write tag to the button, off = only delete it.
    void onClickedMulti(int buttonId);
    /// Write `tagTextForButton(buttonId)` (do not write when the same text tag already exists).
    void insertTagForButton(int buttonId);
    /// Delete the tag responsible for this button (linked tag in the same text as tagTextForButton (buttonId)).
    void eraseTagsForButton(int buttonId);
};
class teTagCheckBox : public QPushButton, public EditorControl{
    Q_OBJECT
public:
    int excute=1;
    QList<QString> strings;
    teTagCheckBox(QList<QString>&& in_strings,QWidget*parent=nullptr,QString*stylesheet=nullptr);
    virtual void reset()override;
    virtual void clear()override;
    virtual void addString(QList<QString> in_strings);
    virtual void clearString();
    /**
     * @brief Deletes every tag this control owns from the tag list.
     *
     * "Unticking the box removes what ticking it wrote." The erased tags announce
     * their destruction and unlink() drops each one from linked_tags as it goes,
     * which is why this loops on a copy instead of the live set.
     */
    void eraseOwnedTags();
    /// The same for one owned tag (the per-noun case; see unlinkCounted()).
    void eraseOwnedTag(std::shared_ptr<teTag> tag);
    virtual void select();
    virtual void unselect();
    virtual bool filter(std::shared_ptr<teTag> tag) const override;
    virtual void onStateChanged(bool state);
    virtual void refreshState()override;
};

/**
 * @brief A check box that claims two kinds of tag.
 *
 * "Multiple people" is the only user: the box stands for `multiple girls` (the
 * tags it *is*, filter()) and is informed by `2girls` / `5boys` (the tags it
 * *counts*, filter2()). Ticking it writes one `multiple <nouns>` per counted tag;
 * unticking it deletes the tags it owns.
 *
 * Both sets are claims - a tag in either one is not another control's business -
 * so linked() covers both. What is *not* shared is what they mean, which is why
 * the two sets stay separate rather than being merged into one with a flag: the
 * owned set drives the check state, the counted set never does.
 */
class teTagCheckBoxPlus:public teTagCheckBox{
    Q_OBJECT
public:
    using teTagCheckBox::teTagCheckBox;
    /// Tags that say how many rather than what (the counterpart of linked_tags).
    std::set<std::shared_ptr<teTag>>counted_tags;
    /// The second claim rule: is this a "how many" tag? Pure.
    virtual bool filter2(std::shared_ptr<teTag>tag) const =0;
    /// Claims `tag` as counted - the counterpart of link(), for what it means.
    virtual void linkCounted(std::shared_ptr<teTag> tag);
    /// Drops a counted claim - the counterpart of unlink().
    virtual void unlinkCounted(std::shared_ptr<teTag> tag);
    TagHandling read(std::shared_ptr<teTag>tag)override;
    /// An owned tag was edited: drop it if it is no longer one of ours.
    virtual void re_readOwned(std::shared_ptr<teTag>tag);
    /// A counted tag was edited: same, against filter2().
    virtual void re_readCounted(std::shared_ptr<teTag>tag);
    virtual void clear()override;
    bool linked(std::shared_ptr<teTag>tag)override{
        return EditorControl::linked(tag)||counted_tags.find(tag)!=counted_tags.end();
    }
};

class teTagLineedit:public QWidget,public EditorControl{
    Q_OBJECT
public:
    QHBoxLayout* layout = new QHBoxLayout(this);
    struct autoSelectLineedit:QLineEdit{
        virtual void focusInEvent(QFocusEvent*e)override{
            setFocus();
            QTimer::singleShot(0, this, &QLineEdit::selectAll);
            QLineEdit::focusInEvent(e);
        }
    };
    autoSelectLineedit* lineedit = new autoSelectLineedit{};
    QLabel* label=nullptr;
    teTagLineedit(QString &&text);
    virtual void onEditingFinished();
    virtual void clear()override;
    virtual void reset()override;
    virtual void refreshState()override{}
};

class teTagControlGroup:public QObject,public teObject{
    Q_OBJECT
public:
    QWidget*linked_widget=nullptr;
    QVector<EditorControl*>children;
    teTagControlGroup(QWidget*in_widget,QVector<EditorControl*>&&in_children,QWidget* parent=nullptr):QObject(parent),linked_widget(in_widget),children(std::move(in_children)){
        for(EditorControl*control:children)
            control->teConnect(teCallbackType::edit,this,&teTagControlGroup::onChildControlEdited,control);
    }
    virtual void onChildControlEdited(EditorControl*)=0;
    virtual ~teTagControlGroup(){}
};

class teTagListControl:public teRefTagListWidget,public EditorControl {
    Q_OBJECT
public:
    bool ifedit=false;
    /// "insert above/below" opened the add widget: the confirmed tag goes below
    /// the current one instead of above it.
    bool m_insertBelow=false;
    /// The tag the add widget is editing. `select_current` is not reliable here:
    /// the selection can move while the popup is open, and a deletion must hit the
    /// tag the user opened, not whatever is selected by then.
    std::shared_ptr<teTag> m_editingCore;
    /**
     * @brief Words (or whole tags) this control claims.
     *
     * A control whose filter is "these words are mine" only has to fill this in
     * its constructor: the shared filter() below tests both the tag's last word
     * and the whole tag text against it. Controls with a real pattern (the
     * object list's three-word shape, the clothes merge, the hair colours) still
     * override filter() - their rule is not a word list.
     */
    QSet<QString> vocabulary;
    /// Optional extra test, used together with `vocabulary`.
    std::function<bool(const teTag&)> accept;
    /// teEditorControl: the shared word-list filter (override for real patterns).
    bool filter(std::shared_ptr<teTag> tag) const override;
    colorsWidget*onEdit_widget;
    QHBoxLayout* buttonLayout= new QHBoxLayout();
    /// The widget that had focus when the add widget opened (Ctrl+W path: this
    /// list). The popup takes focus while it is up, and once it wrote a tag -
    /// or was cancelled - focus has to come back here, or the next Ctrl+W
    /// landed nowhere and continuous keyboard adding stopped.
    QPointer<QWidget> m_focusBeforePopup;
    teTagListControl(colorsWidget*in_onEdit_widget,TagListView*parentlist,QWidget*parent = nullptr,QString*styleSheet=nullptr,QString title = QString{});
    ~teTagListControl(){
        delete onEdit_widget;
    }
    void link(std::shared_ptr<teTag>in_tag)override;
    void unlink(std::shared_ptr<teTag>in_tag)override;
    virtual void onAddButtonClicked();
    /// Ctrl+W in the list is the keyboard form of the "+" button.
    void addButtonClicked()override{ onAddButtonClicked(); }
    /// Right-click insert above / below: to open the new window, remember the insertion direction.
    void insertRequested(bool below)override;
    /// The add-tag window produced `data`. Virtual: a control may normalise the
    /// wording before it becomes a tag (the hair list writes "[colour] streaks").
    virtual void reciveWidgetSignal(QString data,bool ifadd);
    void reciveDestroySignal();
    void reciveCancelSignal(){
        ifedit=false;
        m_editingCore.reset();
        restoreFocusAfterPopup();
    }
    /// Hands focus back to whoever opened the add widget (see
    /// m_focusBeforePopup).
    void restoreFocusAfterPopup(){
        if(m_focusBeforePopup){
            m_focusBeforePopup->setFocus(Qt::OtherFocusReason);
            m_focusBeforePopup.clear();
        }
    }
    virtual void onSubButtonClicked(){
        tagDestroy();
    }
    virtual void reset()override{
        teRefTagListWidget::clear();
    };
    virtual void tagEdit(teTagWidgetBase*tag,teWordWidgetBase*word)override;
    virtual void setSelectCurrent(teTagWidgetBase*in=nullptr,bool ifclear=true)override;
    virtual void setSelect(teTagWidgetBase* in)override;
    virtual int setUnselect(teTagWidgetBase*in=nullptr)override;;
    virtual void clear()override;;
};
#endif // TEEDITORCONTROL_H
