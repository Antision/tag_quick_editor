/*
 * tehaircontrols.h - controls moved out of teeditor_derive.cpp, where they used
 * to be declared inside the editor constructors.
 */
#pragma once
#include "teeditorhelpers.h"

    /// Which kind of hair tag a tag is (see classifyHairTag()).
enum class HairKind { None, BaseHair, StreakHair, GradientHair, RawStreakHair, RawGradientHair };

/**
 * @brief Classifies a hair tag. Pure: it reads the tag and nothing else.
 *
 * A *base* tag is a plain colour ("yellow hair"); a *raw* streak or gradient tag
 * is one the user just built by pressing [s] / [g] ("blue streaked hair"); the
 * merged forms are "X hair with Y streaks" and "gradient from X to Y".
 */
inline HairKind classifyHairTag(const teTag& tag)
{
    if(is_color(tag).second==0||tag.words.isEmpty())
        return HairKind::None;
    // Inner hair ("pink inner hair", "colored inner hair") is a category of
    // its own: it must never merge with the plain hair tags around it, so it
    // is not a mergeable hair kind at all.
    if(tag.contains(qsl("inner")))
        return HairKind::None;
    // Every form has to name what it colours. Requiring "hair" or "eyes" keeps
    // garment tags with multi-colour patterns ("white to blue gradient gloves")
    // out of this editor while accepting both gradient spellings below.
    const bool hairOrEyes = tag.contains(qsl("hair"))||tag.contains(qsl("eyes"));
    if(tag.contains(qsl("with")))
        return hairOrEyes ? HairKind::StreakHair : HairKind::None;
    // "gradient" is a noun ("a white-to-blue gradient"): the merged form is
    // "white to blue gradient hair". "from" is also accepted for older
    // spellings ("hair gradient from white to blue").
    if(tag.contains(qsl("gradient"))&&(tag.contains(qsl("to"))||tag.contains(qsl("from"))))
        return hairOrEyes ? HairKind::GradientHair : HairKind::None;
    // Danbooru's raw streak tag is "[colour] streaks" - no "hair", no "streaked".
    if(*tag.words.back()==qsl("streaks"))
        return HairKind::RawStreakHair;
    if(tag.contains(qsl("streaked"))||tag.contains(qsl("gradient")))
        return hairOrEyes ? (tag.contains(qsl("gradient"))?HairKind::RawGradientHair
                                                    :HairKind::RawStreakHair)
                          : HairKind::None;
    // A plain colour is only hair when the tag says so. Without this, "red skirt"
    // (two words, a colour) was a base hair tag.
    return hairOrEyes ? HairKind::BaseHair : HairKind::None;
}

/// True when the tag is about eyes rather than hair.
inline bool isEyesTag(const teTag& tag)
{
    return tag.contains(qsl("eyes"));
}

/// The raw streak tag for a set of colours: "blue streaks" (danbooru wording),
/// or "blue and green streaks".
inline QString rawStreakText(const QStringList& colors)
{
    return colors.join(qsl(" and "))+qsl(" streaks");
}

/**
 * @brief The tag the "add tag" window produces for hair/eyes.
 *
 * The window keeps offering "streaked" and "hair" as buttons, but the tag it
 * writes is danbooru's: "[colour] streaks" rather than "[colour] streaked hair".
 * Eyes have no streak form at all, so the word is dropped there.
 */
inline QString composeHairTagText(QString text)
{
    const QString streakedHair=qsl(" streaked hair");
    const QString streakedEyes=qsl(" streaked eyes");
    if(text.endsWith(streakedHair)&&text.size()>streakedHair.size()){
        text.chop(streakedHair.size());
        return text+qsl(" streaks");
    }
    if(text.endsWith(streakedEyes)&&text.size()>streakedEyes.size()){
        text.chop(streakedEyes.size());
        return text+qsl(" eyes");
    }
    return text;
}

/**
 * @brief What the add widget writes for a pupils tag.
 *
 * Selecting a colour while editing `bright pupils` must replace the
 * colour-less spelling with the concrete one: "white pupils", never
 * "white bright pupils". `bright` is only the placeholder for "some colour"
 * and drops out as soon as a colour is chosen.
 */
inline QString composePupilsTagText(const QString& text)
{
    if(!text.endsWith(qsl(" pupils")))
        return text;
    const teTag parsed(text);
    if(parsed.words.isEmpty()||!parsed.contains(qsl("bright")))
        return text;
    if(is_color(parsed).second<=0)
        return text;
    QStringList words;
    for(const teWord* word : parsed.words)
        if(word&&word->text!=qsl("bright"))
            words.append(word->text);
    return words.join(QLatin1Char(' '));
}

/**
 * @brief True when `source` may be merged into `target`.
 *
 * A plain hair tag absorbs a raw streak tag, a merged streak tag absorbs another
 * raw streak tag, and the gradient pair does the same - nothing else merges. In
 * particular two merged tags never merge with each other. Pure, and the bounds
 * check keeps HairKind::None (which the table has no row for) out.
 */
inline bool hairTagsCanMerge(HairKind target,HairKind source)
{
    static const bool matrix[5][5]{
        //basic    s      g      rs     rg
        {false,false,false, true,false},    // basic hair
        {false,false,false, true,false},    // "x hair with y streaks"
        {false,false,false,false, true},    // "gradient from x to y"
        { true, true,false,false,false},    // raw streak ("y streaked hair")
        // A raw gradient absorbs a plain base hair as well: "red gradient hair"
        // next to "white hair" is one gradient (white to red), the same way a raw
        // streak absorbs a base ("yellow hair with blue streaks"). The user's
        // manual-merge example needs exactly this pair.
        { true,false, true,false, true},    // raw gradient ("gradient hair")
    };
    // HairKind::None (0) has no row: the table covers the five real kinds, whose
    // enumerators start at BaseHair = 1.
    const int t=int(target)-1, src=int(source)-1;
    if(t<0||t>4||src<0||src>4)
        return false;
    return matrix[t][src];
}

/// Hair and eyes never merge into each other (plain "hair"/"eyes" word).
inline bool sameHairCategory(const teTag& first,const teTag& second)
{
    return first.contains(qsl("eyes"))==second.contains(qsl("eyes"));
}

/// The words of a merged streak tag: "yellow hair with blue streaks", or with
/// several streak colours "yellow hair with blue and green streaks".
inline QStringList streakedHairWords(const QStringList& colors)
{
    if(colors.isEmpty())
        return {};
    QStringList words{colors.first(),qsl("hair"),qsl("with")};
    for(int i=1;i<int(colors.size());++i){
        words.append(colors[i]);
        if(i+1<int(colors.size()))
            words.append(qsl("and"));
    }
    words.append(qsl("streaks"));
    return words;
}

/// The text of a merged gradient tag: "yellow to blue gradient hair" /
/// "yellow to blue gradient eyes". The colours come first because "gradient" is
/// the noun the phrase modifies; "hair gradient from ..." puts the category
/// word in the middle of the tag.
inline QString gradientHairText(const QStringList& colors,bool eyes=false)
{
    return colors.join(qsl(" to "))+qsl(" gradient ")+(eyes?qsl("eyes"):qsl("hair"));
}

/// The buttons of the ponytail control (index 6 is the "tail" label).
enum PonytailButton {
    PonytailShort=0, PonytailLow=1, PonytailBraided=2, PonytailSide=3,
    PonytailPony=4, PonytailTwin=5, PonytailTail=6, PonytailButtonCount=6
};

/// The word the tail button writes into the tag.
inline QString tailWord(bool twintails)
{
    return twintails?qsl("tails"):qsl("tail");
}

/// Category words, order = PonytailShort..PonytailSide (onClicked write them into tag in this order).
inline const QStringList& ponytailKindWords()
{
    static const QStringList words{qsl("short"),qsl("low"),qsl("braided"),qsl("side")};
    return words;
}

/// A tail tag is parsed: is it pony or twin, and which category words are in front of it.
struct TailTag {
    bool ponytail=false;
    bool twintails=false;
    bool kinds[4]={false,false,false,false};
};

/**
 * @brief Read out which tail `tag` is talking about and what kind of words it contains.
 *
 * The last one is "ponytail" / "twintails" (compatible with "twintail"), each word in front of
 * It must be a category word, otherwise it does not belong to this group.
 *
 * Word-by-word parsing is more reliable than searching by pre-assembled string collection: when the constructor generates the collection, label or
 * "tail", there is only "twintail" in the collection but not "twintails", the real tag cannot be claimed.
 * Pure。
 */
inline TailTag readTailTag(const teTag& tag)
{
    TailTag out;
    if(tag.words.isEmpty())
        return out;
    const QString& last=tag.words.back()->text;
    if(last==qsl("ponytail"))
        out.ponytail=true;
    else if(last==qsl("twintails")||last==qsl("twintail"))
        out.twintails=true;
    else
        return out;
    for(int i=0;i+1<tag.words.size();++i){
        const int kind=ponytailKindWords().indexOf(tag.words[i]->text);
        if(kind<0)
            return TailTag();           // There is something else: a tail that is not represented by this group
        out.kinds[kind]=true;
    }
    return out;
}

/**
 * @brief When only one category button is pressed (no tail yet), what kind of tail will be added?
 *
 * "low twintails" is much more common than "low ponytail", so low is configured with twin by default;
 * The remaining categories remain ponytail. Pure.
 */
inline int defaultTailForKind(int clicked)
{
    return clicked==PonytailLow?PonytailTwin:PonytailPony;
}

/// What the ponytail control has to look like after a click.
struct PonytailAfterClick {
    QVector<bool> checkedIn;
    bool twintails=false;
};

/**
 * @brief The button states after the one at `clicked` was toggled.
 *
 * Pure: "twin" excludes pony and side, "pony" excludes twin, and a kind button
 * (short/low/braided/side) turns pony on when no tail is chosen yet.
 * `checkedIn` is the state as Qt delivered it - the clicked button already
 * carries its new state.
 */
inline PonytailAfterClick ponytailAfterClick(int clicked,const QVector<bool>& checkedIn)
{
    PonytailAfterClick out;
    out.checkedIn=checkedIn;
    if(out.checkedIn.size()<=PonytailButtonCount)
        return out;
    if(clicked==PonytailTwin&&out.checkedIn[PonytailTwin]){
        out.checkedIn[PonytailPony]=false;
        out.checkedIn[PonytailSide]=false;
    }else if(clicked==PonytailPony&&out.checkedIn[PonytailPony]){
        out.checkedIn[PonytailTwin]=false;
    }else if(clicked>PonytailSide&&!(out.checkedIn[PonytailPony]||out.checkedIn[PonytailTwin])){
        for(int i=0;i<PonytailPony;++i)
            out.checkedIn[i]=false;
    }else if(clicked<PonytailPony&&out.checkedIn[clicked]&&
             !(out.checkedIn[PonytailPony]||out.checkedIn[PonytailTwin])){
        // The type button adds a tail; which type is determined by defaultTailForKind() (low -> twintails).
        out.checkedIn[defaultTailForKind(clicked)]=true;
    }
    out.twintails=out.checkedIn[PonytailTwin];
    return out;
}

/// The five buttons of the hair length control (index 4 is the "hair" label).
enum HairLengthButton {
    HairVeryLong=0, HairLong=1, HairShort=2, HairMedium=3, HairLabel=4, HairLengthButtonCount=4
};

/**
 * @brief The button states after the one at `clicked` was toggled.
 *
 * Pure. In single player mode, one length button occupies one row. tag:[very] corresponds to "very long hair",
 * Not implicit [long]; lights up one length and turns off all other lengths. Extinguishing only extinguishes itself.
 * The semantics of the entire tag are uniformly maintained by onClicked/refreshState.
 */
inline QVector<bool> hairLengthAfterClick(int clicked,const QVector<bool>& checkedIn)
{
    QVector<bool> checked=checkedIn;
    if(clicked<0||clicked>HairMedium||checked.size()<=HairLabel)
        return checked;
    if(checked[clicked]){
        for(int i=0;i<HairLabel;++i)
            if(i!=clicked)
                checked[i]=false;
    }
    return checked;
}

struct hair_and_eyes_color_list : public teTagListControl{
        hair_and_eyes_color_list(colorsWidget*in_onEdit_widget,TagListView*parentlist,QWidget*parent = nullptr,QString*styleSheet=nullptr)
            :teTagListControl(in_onEdit_widget,parentlist,parent,styleSheet,"color"){
            QPushButton*yellow_button=nullptr;
            auto&&color_buttons = ((colorsWidget*)onEdit_widget)->colors_buttongroup->buttons();
            for(QAbstractButton*btn:color_buttons)
                if(btn->text()==qsl("yellow")){
                    yellow_button=(QPushButton*)btn;
                    break;
                }
            // "yellow" is the hair colour "blonde" in this dialog. It keeps that
            // name for every hair form ("hair", "streaked", "gradient") so the
            // colour word is written as part of the tag.
            // Eyes stay yellow: "blonde eyes" is not a tag.
            QPushButton*hair_button=nullptr;
            QPushButton*streaked_button=nullptr;
            QPushButton*gradient_button=nullptr;
            QPushButton*eyes_button=nullptr;
            for(QAbstractButton*btn:onEdit_widget->findChildren<QAbstractButton*>()){
                if(btn->text()==qsl("hair"))
                    hair_button=qobject_cast<QPushButton*>(btn);
                else if(btn->text()==qsl("streaked"))
                    streaked_button=qobject_cast<QPushButton*>(btn);
                else if(btn->text()==qsl("gradient"))
                    gradient_button=qobject_cast<QPushButton*>(btn);
                else if(btn->text()==qsl("eyes"))
                    eyes_button=qobject_cast<QPushButton*>(btn);
            }
            if(yellow_button){
                colorsWidget* palette=in_onEdit_widget;
                palette->setColorValue(qsl("blonde"),QColor(255,255,0));
                auto rename=[palette,yellow_button,hair_button,streaked_button,gradient_button,eyes_button]{
                    const bool hairForm=(hair_button&&hair_button->isChecked())
                                      ||(streaked_button&&streaked_button->isChecked())
                                      ||(gradient_button&&gradient_button->isChecked());
                    const bool eyesForm=eyes_button&&eyes_button->isChecked();
                    const QString wanted=hairForm&&!eyesForm?qsl("blonde"):qsl("yellow");
                    if(yellow_button->text()!=wanted)
                        yellow_button->setText(wanted);
                    // The colour queue stores words, so the same "yellow" ->
                    // "blonde" spelling has to travel through it as well.
                    QStringList queue=palette->colorQueue();
                    bool changed=false;
                    for(QString& color:queue){
                        const int space=int(color.lastIndexOf(QLatin1Char(' ')));
                        const QString base=space>=0?color.mid(space+1):color;
                        if(base==qsl("yellow")||base==qsl("blonde")){
                            const QString next=(space>=0?color.left(space+1):QString())+wanted;
                            if(next!=color){
                                color=next;
                                changed=true;
                            }
                        }
                    }
                    if(changed)
                        palette->setColorQueue(queue);
                };
                for(QAbstractButton*btn:{hair_button,streaked_button,gradient_button,eyes_button})
                    if(btn)
                        connect(btn,&QAbstractButton::toggled,yellow_button,[rename](bool){rename();});
                connect(onEdit_widget,&colorsWidget::colorQueueChanged,
                        yellow_button,rename);
                rename();
            }
            // The dialog writes "blonde streaks" / "blonde hair"; when opened on
            // one of those tags, the colour word must light the renamed yellow
            // button and "streaks" must light the "streaked" button.
            onEdit_widget->setWordAliases({
                {qsl("blonde"),{qsl("yellow")}},
                {qsl("yellow"),{qsl("blonde")}},
                {qsl("streaks"),{qsl("streaked")}},
            });


        }

        /// Is this a hair (or eyes) tag? Pure.
        bool filter(std::shared_ptr<teTag> in_tag) const override{
            if(!in_tag)
                return false;
            if(in_tag->retired)
                return false;
            if(in_tag->words.empty())return false;
            QString&&lastword=*in_tag->words.back();
            QString tagstring = *in_tag;
            // These are global hair attributes, not colour words; the hair
            // list still has to capture them so they get their own row here.
            if(tagstring==qsl("multicolored hair")
               ||tagstring==qsl("multicolored eyes")
               ||tagstring==qsl("two-tone hair")){
                return true;
            }
            // Pupils colours are captured here but never merged: they only
            // need a place to live ("white pupils", "pink pupils", and the
            // colour-less "bright pupils").
            if(lastword==qsl("pupils")
               &&(is_color(*in_tag).second>0||tagstring==qsl("bright pupils"))){
                return true;
            }
            if(tagstring==qsl("colored inner hair")||tagstring==qsl("inner hair")){
                return true;
            }
            if(lastword==qsl("hair")&&in_tag->contains(qsl("inner"))
               &&is_color(*in_tag).second>0){
                return true;        // "<colour> inner hair"
            }
            if((lastword==qsl("hair")||lastword==qsl("eyes"))
                 &&
                 ((is_color(*in_tag).second>0)||tagstring==qsl("streaked hair")||tagstring==qsl("gradient hair"))){
                return true;
            }else if(tagstring.endsWith(qsl("streaks"))){
                return true;        // danbooru's "[colour] streaks"
            }else if(tagstring.contains(qsl("gradient"))
                     &&(tagstring.contains(qsl(" to "))||tagstring.contains(qsl(" from ")))
                     &&(tagstring.contains(qsl("hair"))||tagstring.contains(qsl("eyes")))){
                // "white to blue gradient hair" (old: "hair gradient from ...").
                // The hair/eyes word is required: without it every garment with a
                // gradient pattern was captured here, and the clothes palette's
                // own output vanished from the clothes editor.
                return true;
            }
            return false;
        }
        /// The classification lives in classifyHairTag() (pure, testable) and is
        /// computed from the tag whenever needed; no cached copy can drift out
        /// of sync with edits or keep tags alive.
        /// True while absorb() is editing the surviving tag (see its guard).
        bool m_merging=false;
        struct MergeGuard{
            bool& flag;
            explicit MergeGuard(bool& in_flag):flag(in_flag){ flag=true; }
            ~MergeGuard(){ flag=false; }
            MergeGuard(const MergeGuard&)=delete;
            MergeGuard& operator=(const MergeGuard&)=delete;
        };
        HairKind classify_tag(std::shared_ptr<teTag> tag) const {
            return tag?classifyHairTag(*tag):HairKind::None;
        }
        /// The merge matrix lives in hairTagsCanMerge() (pure, testable).
        bool can_merge(std::shared_ptr<teTag>,HairKind target_type, std::shared_ptr<teTag>,HairKind source_type) {
            return hairTagsCanMerge(target_type,source_type);
        }
        std::shared_ptr<teTag> find_merge_target(std::shared_ptr<teTag> new_tag,HairKind type) {
            // Walk every layout item, including the last one (the list need
            // not end in a trailing button).
            for(int i = layout->count()-1; i >=0; --i) {
                teRefTagWidget* widget = dynamic_cast<teRefTagWidget*>(layout->itemAt(i)->widget());
                std::shared_ptr<teTag> candidate;
                if(widget&&widget->core)
                    candidate = widget->core;
                else
                    continue;
                if(candidate==new_tag)continue;
                if(candidate->retired)continue;
                // Hair and eyes never merge into each other ("blonde streaked
                // hair" must not absorb into "yellow eyes").
                if(!sameHairCategory(*candidate,*new_tag))
                    continue;
                const HairKind candidateType = classify_tag(candidate);
                if(candidateType==HairKind::None) continue;

                if(can_merge(candidate,candidateType, new_tag,type)){
                    return candidate;
                }
            }
            return nullptr;
        }
        void perform_merge(std::shared_ptr<teTag> target, std::shared_ptr<teTag> source,HairKind source_type) {
            const HairKind target_type = classify_tag(target);
            if(source_type == HairKind::RawStreakHair||target_type==HairKind::RawStreakHair) {
                merge_streaks(target, source,source_type==HairKind::RawStreakHair);
            } else if(source_type == HairKind::RawGradientHair||target_type==HairKind::RawGradientHair) {
                merge_gradient(target, source,source_type==HairKind::RawGradientHair);
            }else
                telog("[perform_merge]:couldn't merge tag");
        }
        void merge_streaks(std::shared_ptr<teTag> target, std::shared_ptr<teTag> source,bool source_to_target) {
            // The wording itself is streakedHairWords() (pure, testable); the
            // words are joined with single spaces.
            const QStringList all_colors = source_to_target
                    ? extract_colors(target)+extract_colors(source)
                    : extract_colors(source)+extract_colors(target);
            taglistwidget->tagEdit(target,streakedHairWords(all_colors).join(qsl(" ")));
        }
        void merge_gradient(std::shared_ptr<teTag> target, std::shared_ptr<teTag> source,bool source_to_target) {
            const QStringList all_colors = source_to_target
                    ? extract_colors(target)+extract_colors(source)
                    : extract_colors(source)+extract_colors(target);
            // "white to blue gradient hair" / "... eyes": the survivor decides
            // which category word closes the tag.
            taglistwidget->tagEdit(target,gradientHairText(all_colors,isEyesTag(*target)));
        }
        /**
         * @brief A linked tag changed: see whether it can now be merged.
         *
         * Connected for every linked tag, not only for the ones that were a hair
         * tag when they were linked - the classification is taken from the tag on
         * every call, so a tag that *became* a streak ("blue streaked hair") is
         * picked up here just the same.
         */
        /// Mirrors the [n]/[s]/[g] helper buttons to the tag's current text.
        /// A tag edited in the tag list ("blue hair" -> "blue streaks" and back)
        /// changes its kind without the reference list being re-read, so the
        /// buttons have to follow the edit.
        void refreshExtraButtons(const std::shared_ptr<teTag>& tag){
            if(!tag)
                return;
            teTagWidgetBase* widget=tagWidgetFor(tag);
            if(!widget)
                return;
            const HairKind kind=classify_tag(tag);
            for(auto& entry:widget->extra_widgets){
                if(entry.first!=this)
                    continue;
                auto* button=qobject_cast<QPushButton*>(entry.second);
                if(!button)
                    continue;
                const QString label=button->text();
                if(label==qsl("n"))
                    button->setChecked(tag->contains(qsl("inner")));
                else if(label==qsl("s"))
                    button->setChecked(kind==HairKind::RawStreakHair);
                else if(label==qsl("g"))
                    button->setChecked(tag->contains(qsl("gradient")));
            }
        }
        void onHairTagEdited(std::shared_ptr<teTag> edited_tag) {
            refreshExtraButtons(edited_tag);
            if(!edited_tag||edited_tag->retired||m_merging)
                return;
            // Hair and eyes merge freely in single-person mode from level 2;
            // level 3 lifts the multi-person restriction as well.
            if(!MergeSwitch||mergeLevel<2)
                return;
            if(mergeLevel<3&&isMultiPeople(taglistwidget?taglistwidget->showing_list:nullptr))
                return;
            const HairKind still_valid = classify_tag(edited_tag);
            if(!mergeKindAllowed(edited_tag,still_valid))
                return;                     // not a mergeable hair tag any more
            std::shared_ptr<teTag> new_target = find_merge_target(edited_tag,still_valid);
            if(new_target&&mergeAllowed(*new_target,*edited_tag)) {
                MergeGuard guard(m_merging);
                markMerged(*new_target,*edited_tag);
                edited_tag->retired=true;
                perform_merge(new_target, edited_tag,still_valid);
                foldRawSiblings(new_target);
            }
        }
        /**
         * @brief Merges `just_edited` now, without waiting for the signal.
         *
         * The word edit above announces itself (edit_with_layout) and
         * onHairTagEdited() normally merges from that. Doing it here as well is
         * what makes [s]/[g] behave exactly like typing the same tag in the
         * colour list: both end in absorb().
         */
        void mergeNow(std::shared_ptr<teTag> just_edited){
            if(!just_edited||just_edited->retired)
                return;
            absorb(just_edited);
        }
        virtual void tagEdit(teTagWidgetBase*tag,teWordWidgetBase*word)override{
            if(!tag||!tag->core)
                return;
            // A merged streak ("yellow hair with blue streaks") has no palette
            // form (a base colour plus several streak colours in one queue),
            // so it is edited in place. A gradient phrase ("green to aqua
            // gradient hair") is exactly the palette's colour queue and opens
            // the add widget like a plain hair colour; only the old
            // "hair gradient from ..." wording has no queue form.
            if(std::shared_ptr<teTag>core =tag->core; core&&(classify_tag(core)==HairKind::StreakHair
                ||(classify_tag(core)==HairKind::GradientHair&&core->contains(qsl("from"))))){
                int maxsize=0;
                editingTag=tag;
                QString tagtext="";
                for(teWord*&word:core->words){
                    maxsize+=word->text.size()+1;
                }
                tagtext.reserve(maxsize);
                for(teWord*&word:core->words){
                    // Hide the words this editor shows for the tag; the widget a
                    // word core may carry belongs to the single image tag list.
                    for(teWordWidgetBase* shown : tag->findChildren<teWordWidgetBase*>())
                        shown->hide();
                    tagtext.append(word->text);
                    tagtext.append(' ');
                }
                lineedit->start(tagtext);
                tag->layout->insertWidget(0,lineedit);
                tag->clearWordWidgets();
                connect(lineedit,&SuggestionEdit::editingFinished,this,&teRefTagListWidget::onLineEditStop,Qt::DirectConnection);
                lineedit->containerParent=this;
                lineedit->show();
                lineedit->moveSuggestionBox();
                lineedit->setFocus();
                lineedit->selectAll();
            }else{
                // Remember *which* tag the popup edits. Without m_editingCore,
                // reciveWidgetSignal() falls back to `select_current`, which a
                // double click that never selected the tag does not set, so the
                // popup would rewrite nothing.
                ifedit=true;
                m_insertBelow=false;
                m_editingCore=tag->core;
                onEdit_widget->input_and_show(tag->core);
            }
        }
        void link(std::shared_ptr<teTag>in_tag)override{
            if(absorb(in_tag))
                return;
            linked_tags.insert(in_tag);
            in_tag->teConnect(teCallbackType::destroy,this,&EditorControl::unlink,in_tag);
            in_tag->teConnect(teCallbackType::edit_with_layout,this,&hair_and_eyes_color_list::onHairTagEdited,in_tag);
            // Some edits only announce `edit`; subscribing to both keeps the
            // merge from depending on which one the caller emitted.
            in_tag->teConnect(teCallbackType::edit,this,&hair_and_eyes_color_list::onHairTagEdited,in_tag);
            teTagWidgetBase*widget =taginsert(-1,in_tag,taglistwidget->showing_list);
            extraWidgetPushBack(in_tag,widget);
        }

        /**
         * @brief Merges `in_tag` into a hair tag that is already linked.
         *
         * Returns true when it did: `in_tag` is marked as retired and the caller
         * has to retire it from the list.
         */
        /// Eyes only take part in the gradient merge: danbooru has no
        /// "[colour] streaks" for eyes, and the [s] button is not offered there.
        bool mergeKindAllowed(std::shared_ptr<teTag> tag,HairKind kind) const {
            if(!tag||kind==HairKind::None)
                return false;
            if(isEyesTag(*tag))
                return kind==HairKind::RawGradientHair||kind==HairKind::GradientHair;
            return true;
        }
        /// The first candidate of `wanted` kind in this list (same category).
        std::shared_ptr<teTag> findRawSibling(std::shared_ptr<teTag> anchor,HairKind wanted) const {
            if(!layout||!anchor)
                return nullptr;
            for(int i=layout->count()-1;i>=0;--i){
                auto* widget=dynamic_cast<teRefTagWidget*>(layout->itemAt(i)->widget());
                if(!widget||!widget->core)
                    continue;
                std::shared_ptr<teTag> candidate=widget->core;
                if(candidate==anchor||candidate->retired)
                    continue;
                if(!sameHairCategory(*candidate,*anchor))
                    continue;
                if(classify_tag(candidate)==wanted)
                    return candidate;
            }
            return nullptr;
        }
        /**
         * @brief Folds any remaining raw tag into a survivor that just merged.
         *
         * Adding "brown hair" next to "blue streaks" and "blonde streaks" must
         * fold all remaining raw tags: the merge edits the survivor, and that
         * edit re-enters this control under the merge guard, so other raw tags
         * are not revisited by the normal path. This runs the remaining rounds
         * explicitly.
         */
        void foldRawSiblings(std::shared_ptr<teTag> survivor) {
            for(int round=0;round<8;++round){
                if(!survivor||survivor->retired)
                    return;
                const HairKind kind=classify_tag(survivor);
                const HairKind wanted=kind==HairKind::StreakHair?HairKind::RawStreakHair
                                    :kind==HairKind::GradientHair?HairKind::RawGradientHair
                                    :HairKind::None;
                if(wanted==HairKind::None)
                    return;
                std::shared_ptr<teTag> extra=findRawSibling(survivor,wanted);
                if(!extra||!mergeAllowed(*survivor,*extra))
                    return;
                markMerged(*survivor,*extra);
                extra->retired=true;
                // Nothing edits the absorbed tag, so no re_read() will retire it
                // for us: drop it from the list here (readList() does the same for
                // the tags it reads itself).
                if(taglistwidget)
                    taglistwidget->retire(extra);
                const QStringList colors=extract_colors(survivor)+extract_colors(extra);
                if(kind==HairKind::StreakHair)
                    taglistwidget->tagEdit(survivor,streakedHairWords(colors).join(qsl(" ")));
                else
                    taglistwidget->tagEdit(survivor,
                        gradientHairText(colors,isEyesTag(*survivor)));
            }
        }
        /// `bright pupils` is the colour-less pupils spelling: with a concrete
        /// colour pupils captured, the two are one fact and the colour tag
        /// survives. Level 1 (and above); the reverse order retires the
        /// already-linked `bright pupils` and lets the colour tag link normally.
        bool absorbBrightPupils(const std::shared_ptr<teTag>& in_tag){
            if(!MergeSwitch||mergeLevel<1||!in_tag||in_tag->retired||m_merging)
                return false;
            const QString text=static_cast<QString>(*in_tag);
            if(text==qsl("bright pupils")){
                for(const std::shared_ptr<teTag>& target : linked_tags){
                    if(!target||target->retired)
                        continue;
                    if(static_cast<QString>(*target).endsWith(qsl(" pupils"))
                       &&is_color(*target).second>0
                       &&mergeAllowed(*target,*in_tag)){
                        markMerged(*target,*in_tag);
                        in_tag->retired=true;
                        return true;
                    }
                }
                return false;
            }
            if(!text.endsWith(qsl(" pupils"))||is_color(*in_tag).second<=0)
                return false;
            std::shared_ptr<teTag> bright;
            for(const std::shared_ptr<teTag>& target : linked_tags)
                if(target&&!target->retired
                   &&static_cast<QString>(*target)==qsl("bright pupils")){
                    bright=target;
                    break;
                }
            if(bright&&mergeAllowed(*in_tag,*bright)){
                markMerged(*in_tag,*bright);
                if(taglistwidget)
                    taglistwidget->retire(bright);
            }
            return false;
        }
        bool absorb(std::shared_ptr<teTag> in_tag){
            if(absorbBrightPupils(in_tag))
                return true;
            if(mergeLevel<2||!MergeSwitch)
                return false;
            // Multi-person pictures (girl+boy+other > 1) do not automatically merge gradients/highlights until
            // level 3: two gradients or two highlights may belong to different people. Manual merge (Tab /
            // Shift+M) stays available at every level.
            if(mergeLevel<3&&isMultiPeople(taglistwidget?taglistwidget->showing_list:nullptr))
                return false;
            // A merge edits the surviving tag, which re-enters this control
            // through its edit signals. Without this guard the nested call can
            // start a second merge on the tag that is being merged right now.
            if(m_merging)
                return false;
            if(!in_tag||in_tag->retired)
                return false;
            if(is_color(*in_tag).second<=0)
                return false;
            const HairKind new_type = classify_tag(in_tag);
            if(new_type==HairKind::None){
                telog("[hair_and_eyes]:unable to distinguish hair tag's type");
                return false;
            }
            if(!mergeKindAllowed(in_tag,new_type))
                return false;
            MergeGuard guard(m_merging);
            std::shared_ptr<teTag> target_tag = find_merge_target(in_tag,new_type);
            if(!target_tag)
                return false;
            if(!mergeAllowed(*target_tag,*in_tag))
                return false;
            markMerged(*target_tag,*in_tag);
            in_tag->retired=true;
            perform_merge(target_tag,in_tag,new_type);
            foldRawSiblings(target_tag);
            return true;
        }

        /**
         * @brief Manual merge (right click on list merge / Tab / Shift+M).
         *
         * The rules are consistent with the clothes list: multiple selections are merged in a chain from top to bottom; single selections are cascaded (first up, then
         * back downward). Manual merge without viewing autoMerge / mergeSuppressed——Multiplayer mode
         * After the automatic merging is tightened, here is the user’s explicit supplementary entry; markMerged as usual, cancel
         * Still restore in full step.
         */
        bool manualMergeSupported() const override { return true; }
        void manualMerge()override{
            if(!taglistwidget||!taglistwidget->showing_list)
                return;
            const QVector<std::shared_ptr<teTag>> chosen=selectedCoresInVisualOrder();
            if(chosen.isEmpty())
                return;
            if(chosen.size()>=2){
                for(int i=1;i<int(chosen.size());++i){
                    const std::shared_ptr<teTag>& tag=chosen[i];
                    // The survivor is always the one on top; the direction is determined by the merge matrix in color order.
                    if(!tag||tag->retired||chosen[i-1]->retired)
                        continue;
                    if(manualMergePair(chosen[i-1],tag))
                        taglistwidget->retire(tag);
                }
                return;
            }
            // Single choice: cascade. anchor is the currently alive tag; it becomes a neighbor after merging into the upper neighbor.
            // Try "neighbor survival" in each direction (survival above, consistent from top to bottom), and then try again
            // "anchor survived" (when the matrix only allows this direction).
            std::shared_ptr<teTag> anchor=chosen.first();
            for(int round=0;round<64&&anchor&&!anchor->retired;++round){
                std::shared_ptr<teTag> neighbour=findManualMergeNeighbour(anchor,true);
                if(neighbour&&manualMergePair(neighbour,anchor)){
                    taglistwidget->retire(anchor);
                    anchor=neighbour;
                    continue;
                }
                if(neighbour&&manualMergePair(anchor,neighbour)){
                    taglistwidget->retire(neighbour);
                    continue;
                }
                neighbour=findManualMergeNeighbour(anchor,false);
                if(neighbour&&manualMergePair(anchor,neighbour)){
                    taglistwidget->retire(neighbour);
                    continue;
                }
                if(neighbour&&manualMergePair(neighbour,anchor)){
                    taglistwidget->retire(anchor);
                    anchor=neighbour;
                    continue;
                }
                break;
            }
        }
        /// Merge `source` into `target` (the direction is determined by the type matrix), and return true successfully.
        bool manualMergePair(std::shared_ptr<teTag> target,std::shared_ptr<teTag> source){
            if(!target||!source||target==source||target->retired||source->retired)
                return false;
            if(!sameHairCategory(*target,*source))
                return false;
            const HairKind sourceType=classify_tag(source);
            const HairKind targetType=classify_tag(target);
            if(sourceType==HairKind::None||targetType==HairKind::None)
                return false;
            if(!can_merge(target,targetType,source,sourceType))
                return false;
            MergeGuard guard(m_merging);
            markMerged(*target,*source);
            source->retired=true;
            perform_merge(target,source,sourceType);
            return true;
        }
        /// `anchor` The nearest neighbor with which it can be merged (up or down), nullptr if there is none.
        /// Pure search, nothing is changed; the merge direction is determined by the matrix at the cascade.
        std::shared_ptr<teTag> findManualMergeNeighbour(
            const std::shared_ptr<teTag>& anchor,bool up)
        {
            if(!layout||!anchor)
                return {};
            const int anchorIndex=findindex(anchor);
            const int count=layout->count();
            if(anchorIndex<0)
                return {};
            for(int step=1;step<count;++step){
                const int index=up?anchorIndex-step:anchorIndex+step;
                if(index<0||index>=count)
                    break;
                auto* widget=dynamic_cast<teRefTagWidget*>(layout->itemAt(index)->widget());
                if(!widget||!widget->core||widget->core->retired)
                    continue;
                const std::shared_ptr<teTag> candidate=widget->core;
                if(candidate==anchor)
                    continue;
                if(!sameHairCategory(*candidate,*anchor))
                    continue;
                const HairKind candidateType=classify_tag(candidate);
                const HairKind anchorType=classify_tag(anchor);
                if(candidateType==HairKind::None||anchorType==HairKind::None)
                    continue;
                // A merger is considered as long as it can be merged in any direction; who survives is determined by the cascade matrix.
                if(can_merge(candidate,candidateType,anchor,anchorType)
                    ||can_merge(anchor,anchorType,candidate,candidateType))
                    return candidate;
            }
            return {};
        }

        void unlink(std::shared_ptr<teTag>in_tag)override{
            teDisconnect(in_tag.get());
            linked_tags.erase(in_tag);
            tagErase(in_tag);
        }
        void extraWidgetPushBack(std::shared_ptr<teTag>in_tag,teTagWidgetBase*widget){
            const HairKind kind = classify_tag(in_tag);
            // Inner hair classifies as None (it is a category of its own and must
            // not merge), but it still gets the [n] toggle.
            const bool innerHair = in_tag->contains(qsl("inner"));
            if(kind!=HairKind::BaseHair&&kind!=HairKind::RawStreakHair
                &&kind!=HairKind::RawGradientHair&&!innerHair)
                return;
            const bool eyes=isEyesTag(*in_tag);
            const int wordcount = in_tag->words.size();

            // [n]: "inner" in front of the hair word ("pink inner hair").
            if(!eyes){
                QPushButton*inner_btn = new QPushButton("n",widget);
                inner_btn->setStyleSheet(qsl(R"(font:8pt "Sonsolas")"));
                inner_btn->setCheckable(true);
                inner_btn->setFixedSize(15,15);
                inner_btn->setChecked(in_tag->contains(qsl("inner")));
                connect(inner_btn,&QPushButton::clicked,widget,[in_tag, this](bool ifchecked){
                    in_tag->mergeSuppressed=false;
                    if(ifchecked){
                        if(in_tag->contains(qsl("inner")))
                            return;
                        QStringList words;
                        for(teWord* word:in_tag->words)
                            words << word->text;
                        int at=words.indexOf(qsl("hair"));
                        if(at<0)
                            at=std::max(0,int(words.size())-1);
                        words.insert(at,qsl("inner"));
                        taglistwidget->tagEdit(in_tag,words.join(QLatin1Char(' ')));
                    }else{
                        if(!in_tag->contains(qsl("inner")))
                            return;
                        QStringList words;
                        for(teWord* word:in_tag->words)
                            if(word->text!=qsl("inner"))
                                words << word->text;
                        taglistwidget->tagEdit(in_tag,words.join(QLatin1Char(' ')));
                    }
                    if(in_tag->retired)
                        taglistwidget->tagErase(in_tag);
                },Qt::DirectConnection);
                widget->insertExtraWidgets(this,inner_btn);
            }

            // No [s] for eyes: danbooru has no "[colour] streaks" for them.
            if(!eyes){
                QPushButton*streaked_btn = new QPushButton("s",widget);
                streaked_btn->setStyleSheet(qsl(R"(font:8pt "Sonsolas")"));
                streaked_btn->setCheckable(true);
                streaked_btn->setFixedSize(15,15);
                streaked_btn->setChecked(kind==HairKind::RawStreakHair);
                connect(streaked_btn,&QPushButton::clicked,widget,[in_tag, this](bool ifchecked){
                    // An explicit s/g click is a user edit and clears the
                    // "already merged" mark.
                    in_tag->mergeSuppressed=false;
                    if(ifchecked){
                        if(in_tag->contains(qsl("streaks")))
                            return;                 // already a streak tag
                        // Danbooru wording: "[colour] streaks", not
                        // "[colour] streaked hair".
                        taglistwidget->tagEdit(in_tag,rawStreakText(extract_colors(in_tag)));
                        mergeNow(in_tag);
                    }else{
                        if(!in_tag->contains(qsl("streaks")))
                            return;
                        // Back to the plain base tag.
                        taglistwidget->tagEdit(in_tag,
                            extract_colors(in_tag).join(qsl(" "))+qsl(" hair"));
                    }
                    if(in_tag->retired)
                        taglistwidget->tagErase(in_tag);
                },Qt::DirectConnection);
                widget->insertExtraWidgets(this,streaked_btn);
            }

            QPushButton*gradient_btn = new QPushButton("g",widget);
            gradient_btn->setStyleSheet(qsl(R"(font:8pt "Sonsolas")"));
            gradient_btn->setCheckable(true);
            gradient_btn->setFixedSize(15,15);
            for(int i =0;i<wordcount;++i)
                if(*in_tag->words[i]==qsl("gradient"))
                    gradient_btn->setChecked(true);
            connect(gradient_btn,&QPushButton::clicked,widget,[in_tag, this, gradient_btn](bool ifchecked){
                in_tag->mergeSuppressed=false;
                auto* editorTag=tagWidgetFor(in_tag);
                if(ifchecked){
                    if(in_tag->contains(qsl("gradient")))
                        return;                 // already there: never a second one
                    if(editorTag)
                        editorTag->insertWord(-2,qsl("gradient"));
                    mergeNow(in_tag);
                }else{
                    // See the "streaked" button above: no signalling between the
                    // removals, one announcement at the end.
                    bool removed=false;
                    for(int i=in_tag->words.size()-1;i>=0;--i)
                        if(*in_tag->words[i]==qsl("gradient")){
                            if(editorTag)
                                editorTag->destroyWord(i,false);
                            else{
                                delete in_tag->words[i];
                                in_tag->words.erase(in_tag->words.begin()+i);
                            }
                            removed=true;
                        }
                    if(removed)
                        in_tag->edited_with_layout();
                }
                if(in_tag->retired)
                    taglistwidget->tagErase(in_tag);
            },Qt::DirectConnection);
            widget->insertExtraWidgets(this,gradient_btn);
        }

        /// The add-tag window keeps its buttons; only the tag it writes changes
        /// ("blue streaked hair" -> "blue streaks", see composeHairTagText()).
        void reciveWidgetSignal(QString data,bool ifadd)override{
            data=composePupilsTagText(composeHairTagText(data));
            teTagListControl::reciveWidgetSignal(data,ifadd);
        }
    };

struct ponytail_buttongroup : public teTagButtonGroup {
    ponytail_buttongroup(QWidget* parent = nullptr, QString* styleSheet_button = nullptr, QString* styleSheet_label = nullptr)
        :teTagButtonGroup({
            {qsl("ʃot"),qsl("short"),true,true,false},
            {qsl("low"),qsl("low"),true,true,false},
            {qsl("brd"),qsl("braided"),true,true,true},
            {qsl("side"),qsl("side"),true,true,true},
            {qsl("po"),qsl("pony"),true,false,false},
            {qsl("tw"),qsl("twin"),true,false,false},
            {qsl("tail"),qsl("tail"),false,true,false}
        })
    {layout->setSpacing(1);memset(kindOfPonytail,0,4);memset(kindOfTwintails,0,4);}
        enum {
            teshort,low,braided,side,pony,twin,tail
        };
        bool kindOfPonytail[4];
        std::shared_ptr<teTag>ponytailTag=nullptr;
        bool kindOfTwintails[4];
        std::shared_ptr<teTag>twintailsTag=nullptr;
    virtual void reform(int id)override {
        // The rules live in ponytailAfterClick() (pure, testable): twin excludes
        // pony and side, pony excludes twin, and a kind button implies pony when
        // no tail is chosen yet.
        QVector<bool> checked(buttons.size());
        for(int i=0;i<buttons.size();++i)
            checked[i]=buttons[i]->isChecked();
        const PonytailAfterClick after=ponytailAfterClick(id,checked);
        for(int i=0;i<buttons.size();++i)
            if(buttons[i]->isChecked()!=after.checkedIn[i])
                buttons[i]->setChecked(after.checkedIn[i]);
        allwidgets[tail].data=tailWord(after.twintails);

        // What is remembered per tail (kindOfPonytail / kindOfTwintails) stays
        // UI state: it is what the buttons should look like when the user comes
        // back to a tail they used before.
        bool*thearray=nullptr;
        if(buttons[twin]->isChecked()){
            thearray=kindOfTwintails;
            clearTailMemeory(twin);
        }
        else if(buttons[pony]->isChecked()){
            thearray=kindOfPonytail;
            clearTailMemeory(pony);
        }
        if(thearray)
            for(int i=0;i<4;++i){
                thearray[i] = buttons[i]->isChecked();
            }
    }
    void onClicked(int id)override{
        reform(id);

        if(!buttons[twin]->isChecked()&&twintailsTag)
            taglistwidget->tagErase(twintailsTag);
        if(!buttons[pony]->isChecked()&&ponytailTag)
            taglistwidget->tagErase(ponytailTag);

        QString twintailsFinalString;
        for(int i=0;i<4;++i){
            if(kindOfTwintails[i])
                twintailsFinalString.append(ponytailKindWords().at(i)+' ');
        }
        if(!(twintailsFinalString.isEmpty()&&!buttons[twin]->isChecked())){
            twintailsFinalString+=qsl("twintails");
            if(twintailsTag)
                taglistwidget->tagEdit(twintailsTag,twintailsFinalString,1);
            else{
                std::shared_ptr<teTag> newtagcore = std::make_shared<teTag>(twintailsFinalString);
                twintailsTag=newtagcore;
                taglistwidget->tagInsertAbove(false,newtagcore,2);
            }
        } else if(!twintailsTag&&buttons[twin]->isChecked()){
            std::shared_ptr<teTag> newtagcore = std::make_shared<teTag>(qsl("twintails"));
            twintailsTag=newtagcore;
            taglistwidget->tagInsertAbove(false,newtagcore,2);
        }
        QString ponytailFinalString;
        for(int i=0;i<4;++i){
            if(kindOfPonytail[i])
                ponytailFinalString.append(ponytailKindWords().at(i)+' ');
        }
        if(!(ponytailFinalString.isEmpty()&&!buttons[pony]->isChecked())){
            ponytailFinalString+="ponytail";
            if(ponytailTag)
                taglistwidget->tagEdit(ponytailTag,ponytailFinalString,1,true);
            else{
                std::shared_ptr<teTag> newtagcore = std::make_shared<teTag>(ponytailFinalString);
                ponytailTag=newtagcore;
                taglistwidget->tagInsertAbove(false,newtagcore,2);
            }
        } else if(!ponytailTag&&buttons[pony]->isChecked()){
            std::shared_ptr<teTag> newtagcore = std::make_shared<teTag>("ponytail");
            ponytailTag=newtagcore;
            taglistwidget->tagInsertAbove(false,newtagcore,2);
        }

    }
    void unlink(std::shared_ptr<teTag>in_tag)override{
        if(in_tag==ponytailTag){
            clearTailMemeory(pony);
            ponytailTag.reset();
        }else if(in_tag==twintailsTag){
            clearTailMemeory(twin);
            twintailsTag.reset();
        }
        teTagButtonGroup::unlink(in_tag);
    }
    void clearTailMemeory(int tailEnum){
        if(tailEnum==pony){
            memset(kindOfPonytail,0,4);
        }else if(tailEnum==twin){
            memset(kindOfTwintails,0,4);
        }
    }
    void setTagTextFromBoolArray(std::shared_ptr<teTag>in_tag,bool boolarray[4]){
        teWord*backword = in_tag->words.takeAt(in_tag->words.size()-1);
        in_tag->clear();
        for(int i =0;i<4;++i){
            if(boolarray[i]){
                teWord* newword =new teWord(ponytailKindWords().at(i));
                in_tag->words.push_back(newword);
            }
        }
        in_tag->words.push_back(backword);
        // Only a tag list that owns a widget per word needs the widgets moved by
        // hand; the editors' tag lists rebuild their words from the core, which
        // is what edited_with_layout() below makes them do.
        if(teTagWidgetBase* editorTag = tagWidgetFor(in_tag)){
            if(editorTag->ownsWordWidgets()){
                // The tag widget owns its word widgets, so ask it for them instead
                // of reaching into the core (a word has no widget table any more).
                for(teWord* wc : in_tag->words){
                    if(teWordWidgetBase* wordWidget = editorTag->ensureWordWidgetFor(wc))
                        editorTag->layout->insertWidget(editorTag->layout->count()-2,wordWidget);
                }
            }
        }
        in_tag->edited_with_layout();
    }
    /**
     * @brief Claim `tag`: Write down whether it is pony or twin, what kind of words it contains, and light the button.
     *
     * Claiming and merging are two independent steps: claim() is responsible for recording and lighting the button, absorb()
     * Responsible for merging; Auto Merge will still be claimed when tag is closed.
     */
    void claim(std::shared_ptr<teTag> tag){
        const TailTag tail=readTailTag(*tag);
        const bool twin=tail.twintails;
        std::shared_ptr<teTag>& slot=twin?twintailsTag:ponytailTag;
        if(slot&&slot!=tag)
            return;                     // There is already a similar one: merge it into absorb()
        slot=tag;
        clearTailMemeory(twin?twin:pony);
        bool (&kinds)[4]=twin?kindOfTwintails:kindOfPonytail;
        for(int i=0;i<4;++i)
            kinds[i]=tail.kinds[i];
        refreshState();
    }

    /**
     * @brief Merge the second tail of the same type into the one that has been claimed (the caller is responsible for retire `tag`).
     *
     * The result is the union of the two category words + the tail itself: "twintails" + "low twintails" gets
     * "low twintails","braided twintails" + "low twintails" get
     * "low braided twintails". The short one is already included by the long one, and the merge is just deleted.
     * Repeated line. When true is returned, `tag` has been marked retired.
     */
    bool absorb(std::shared_ptr<teTag> tag){
        const TailTag tail=readTailTag(*tag);
        const bool twin=tail.twintails;
        std::shared_ptr<teTag>& slot=twin?twintailsTag:ponytailTag;
        if(!slot||slot==tag)
            return false;
        if(!mergeAllowed(*slot,*tag))
            return false;
        bool (&kinds)[4]=twin?kindOfTwintails:kindOfPonytail;
        // Level 1 only removes a redundant spelling: the merged kind set must
        // be one of the two inputs. "twintails" + "low twintails" survives as
        // the latter, while "low twintails" + "short twintails" would invent
        // the non-Danbooru "short low twintails" and must stay apart.
        if(mergeLevel==1){
            bool incomingContained=true,existingContained=true;
            for(int i=0;i<4;++i){
                if(tail.kinds[i]&&!kinds[i])
                    incomingContained=false;
                if(kinds[i]&&!tail.kinds[i])
                    existingContained=false;
            }
            if(!incomingContained&&!existingContained)
                return false;
        }
        markMerged(*slot,*tag);
        for(int i=0;i<4;++i)
            if(tail.kinds[i])
                kinds[i]=true;
        tag->retired=true;
        taglistwidget->tagErase(tag);
        setTagTextFromBoolArray(slot,kinds);
        refreshState();
        return true;
    }
    void resetPolicy()override{
        clearTailMemeory(pony);
        clearTailMemeory(twin);
        ponytailTag=nullptr;
        twintailsTag=nullptr;
    }
    /// A tail tag: a tail word with only kind words in front of it.
    ///
    /// Pure (see readTailTag).
    bool filter(std::shared_ptr<teTag> tag) const override{
        if(!tag)
            return false;
        const TailTag tail=readTailTag(*tag);
        return tail.ponytail||tail.twintails;
    }

    TagHandling read(std::shared_ptr<teTag> tag) override {
        if(!tag)
            return TagHandling::NotMine;
        if(tag->retired){
            if(taglistwidget)
                taglistwidget->retire(tag);
            return TagHandling::Consumed;
        }
        if(!filter(tag))
            return TagHandling::NotMine;
        // A second "ponytail"/"twintails" tag is merged into the one already
        // there instead of being linked twice (level 1 implicit merge).
        if(mergeLevel>=1&&MergeSwitch&&absorb(tag)){
            if(taglistwidget)
                taglistwidget->retire(tag);
            return TagHandling::Consumed;
        }
        // A tail must be claimed in time, otherwise there will be twintails in the list when Auto Merge is closed.
        // The button won't light up.
        claim(tag);
        if(taglistwidget)
            taglistwidget->ensureWidgetFor(tag);
        link(tag);
        if(tag->retired){
            if(taglistwidget)
                taglistwidget->retire(tag);
            return TagHandling::Consumed;
        }
        return TagHandling::Linked;
    }
    /// This group does not pre-spell strings: filter() word-by-word analysis (readTailTag), spelled out set
    /// Originally, it was just a mixture of the two suffixes "tail"/"twintails".
    void getDefaultFiltStrings()override{}
    /// The button state is entirely determined by the claimed tag (rather than "which word is in linked_tags" of base).
    void refreshState()override{
        buttons[twin]->setChecked((bool)twintailsTag);
        buttons[pony]->setChecked((bool)ponytailTag);
        for(int i=0;i<4;++i){
            buttons[i]->setChecked((bool)kindOfPonytail[i]||kindOfTwintails[i]);
        }
    }
};

struct HairLength_Buttongroup : public teTagButtonGroup {
    HairLength_Buttongroup(QWidget* parent = nullptr, QString* styleSheet_button = nullptr, QString* styleSheet_label = nullptr)
        :teTagButtonGroup({
            {qsl("very"),qsl("very"),true,true,false},
            {qsl("long"),qsl("long"),true,true,false},
            {qsl("short"),qsl("short"),true,true,false},
            {qsl("medium"),qsl("medium"),true,true,false},
            {qsl("hair"),qsl("hair"),false,true,false},
        })
        {
        layout->setSpacing(1);
        }
    /**
     * @brief Multiplayer relaxation: When girl+boy+other > 1 (or multiple peoples activated),
     * The four lengths are not mutually exclusive and no longer control the same tag, and very and long are unbound——
     * very only writes "very long hair", long only writes "long hair", no more automatic in the group
     * Merge the two (absorbLongHair skipped). Keep the original logic when single player: mutual exclusion, very
     * Implies long, automatically merges very long hair and long hair, prohibited
     *        "long short hair"。
     */
    bool multiTagMode() const override {
        return isMultiPeople(taglistwidget?taglistwidget->showing_list:nullptr);
    }
    /// One length button is responsible for the entire tag ("very long hair", not "very hair").
    QString tagTextForButton(int buttonId) const override {
        switch(buttonId){
        case HairVeryLong: return qsl("very long hair");
        case HairLong:     return qsl("long hair");
        case HairShort:    return qsl("short hair");
        case HairMedium:   return qsl("medium hair");
        }
        return QString();
    }
    /// Whether this group has linked `text` to tag. Pure.
    bool linkedTextIs(const QString& text) const {
        for(const std::shared_ptr<teTag>& tag:linked_tags)
            if(tag&&static_cast<QString>(*tag)==text)
                return true;
        return false;
    }
    virtual void reform(int id)override {
        // The rules live in hairLengthAfterClick() (pure, testable), including the
        // long/short/medium exclusivity arithmetic.
        QVector<bool> checked(buttons.size());
        for(int i=0;i<buttons.size();++i)
            checked[i]=buttons[i]->isChecked();
        const QVector<bool> after=hairLengthAfterClick(id,checked);
        for(int i=0;i<buttons.size();++i)
            if(buttons[i]->isChecked()!=after[i])
                buttons[i]->setChecked(after[i]);
    }
    /**
     * @brief Single-player mode click: Each length button has a complete tag, mutually exclusive.
     *
     * [very] individually controls "very long hair" (no longer goes through the word combination of very+long, so
     * Clicking [long] will not appear "very hair"), [long]/[short]/[medium] write each
     * Own tag; light one and turn it off and delete the remaining length of tag. Multiplayer mode inherits the base class
     * onClickedMulti (not mutually exclusive, multiple lengths of multiple people coexist).
     */
    void onClicked(int id)override {
        if(multiTagMode()||id<0||id>=HairLengthButtonCount){
            teTagButtonGroup::onClicked(id);
            return;
        }
        if(!taglistwidget||!taglistwidget->showing_list)
            return;
        ifrefreshState=false;
        if(buttons[id]->isChecked()){
            for(int other=0;other<HairLengthButtonCount;++other)
                if(other!=id)
                    eraseTagsForButton(other);
            insertTagForButton(id);
        }else{
            eraseTagsForButton(id);
        }
        ifrefreshState=true;
        refreshState();
        edited();
    }
    void refreshState()override{
        // Single person and multi-person are the same: press the whole button tag to check the number ("very long hair" only lights up
        // very, long will no longer light up - [very] controls this line tag alone).
        for(int i=0;i<HairLengthButtonCount;++i)
            buttons[i]->setChecked(linkedTextIs(tagTextForButton(i)));
    }

    std::shared_ptr<teTag>long_hair_ptr=nullptr;
    std::shared_ptr<teTag>very_long_hair_ptr=nullptr;

    /// Is this one of the two tags this control writes? Pure.
    ///
    /// Both iterators compare against defaultFiltStrings directly; its stored
    /// strings stay valid across later inserts into the set.
    bool filter(std::shared_ptr<teTag> tag) const override{
        if(!tag)
            return false;
        return defaultFiltStrings.find(*tag)!=defaultFiltStrings.end();
    }

    /**
     * @brief "very long hair" wins over "long hair": only one of them survives.
     *
     * The control only reads tags; when a tag came back as "long hair" while
     * "very long hair" is already linked, it is dropped instead of shown twice.
     */
    void absorbLongHair(std::shared_ptr<teTag> tag){
        const QString text = *tag;
        if(text==qsl("long hair")){
            if(very_long_hair_ptr==tag)
                very_long_hair_ptr=nullptr;
            if(very_long_hair_ptr){
                if(!mergeAllowed(*very_long_hair_ptr,*tag)){
                    long_hair_ptr=tag;          // both kept, both marked: no merge
                    return;
                }
                markMerged(*very_long_hair_ptr,*tag);
                tag->retired=true;
                long_hair_ptr=nullptr;
                return;
            }
            long_hair_ptr=tag;
        }else if(text==qsl("very long hair")){
            if(long_hair_ptr==tag)
                long_hair_ptr=nullptr;
            very_long_hair_ptr=tag;
            if(long_hair_ptr){
                std::shared_ptr<teTag> superseded = long_hair_ptr;
                long_hair_ptr=nullptr;
                if(tag!=superseded&&mergeAllowed(*tag,*superseded)){
                    markMerged(*tag,*superseded);
                    if(taglistwidget)
                        taglistwidget->retire(superseded);
                }
            }
        }
    }

    TagHandling read(std::shared_ptr<teTag>tag)override{
        if(!tag)
            return TagHandling::NotMine;
        if(tag->retired){
            if(taglistwidget)
                taglistwidget->retire(tag);
            return TagHandling::Consumed;
        }
        if(!filter(tag))
            return TagHandling::NotMine;
        // very long hair / long hair merges at level 1; in multi-person mode
        // the buttons still stay independent until level 3.
        if(mergeLevel>=1&&MergeSwitch&&(mergeLevel>=3||!multiTagMode()))
            absorbLongHair(tag);
        if(tag->retired){
            if(taglistwidget)
                taglistwidget->retire(tag);
            return TagHandling::Consumed;
        }
        if(taglistwidget)
            taglistwidget->ensureWidgetFor(tag);
        link(tag);
        if(tag->retired){
            if(taglistwidget)
                taglistwidget->retire(tag);
            return TagHandling::Consumed;
        }
        return TagHandling::Linked;
    }
    void unlink(std::shared_ptr<teTag>tag)override{
        if(tag==long_hair_ptr)long_hair_ptr=nullptr;
        else if(tag==very_long_hair_ptr)very_long_hair_ptr=nullptr;
        teTagButtonGroup::unlink(tag);
    }
    void resetPolicy()override{
        long_hair_ptr=nullptr;
        very_long_hair_ptr=nullptr;
    }
};
