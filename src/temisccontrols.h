/*
 * temisccontrols.h - controls moved out of teeditor_derive.cpp, where they used
 * to be declared inside the editor constructors.
 */
#pragma once
#include "teeditorhelpers.h"
#include "numberpad.h"

    struct teTagLineedit_people : public teTagLineedit {
        QString objtext = "";
        /**
         * @brief The little keyboard that appears under the box while editing.
         *
         * Typing "3" for something with six possible answers is two keystrokes
         * too many; the pad writes the number, commits the edit and closes.
         */
        NumberPad* pad = nullptr;
        /**
         * @brief This control's pattern, compiled once.
         *
         * Building (and therefore compiling) the QRegularExpression inside
         * filter() meant a fresh compile for every tag, for every control, on
         * every image switch - that alone was most of the per-image cost of the
         * pretreat editor.
         */
        QRegularExpression regex;
        teTagLineedit_people(QString&& objtext, QString&& text) :teTagLineedit(std::move(text)), objtext(std::move(objtext)),
            regex(QStringLiteral(R"(^(\d+)\+?%1s?$)").arg(this->objtext)) {
            lineedit->setValidator(new QRegularExpressionValidator(QRegularExpression(QStringLiteral(R"(^\d+\+?$)"))));
            lineedit->installEventFilter(this);      // opens the number pad
            // The count is the input and the word follows it: `2 girls`, not
            // `girl(s) [2]`. The label starts singular and inactive.
            layout->removeWidget(label);
            layout->addWidget(label);
            updatePeopleLabel();
        }
        ~teTagLineedit_people() override {
            delete pad;                              // it is a top-level window
        }
        bool eventFilter(QObject* watched, QEvent* event) override {
            if (watched == lineedit) {
                if (event->type() == QEvent::FocusIn) {
                    if (!pad)
                        pad = new NumberPad(nullptr);
                    pad->openFor(lineedit, [this] { onEditingFinished(); });
                } else if (event->type() == QEvent::FocusOut) {
                    // Not immediately: clicking a pad button may briefly move the
                    // focus, and the click that is already on its way has to
                    // arrive. dismiss() is idempotent.
                    QTimer::singleShot(250, this, [this] {
                        if (pad && !lineedit->hasFocus())
                            pad->dismiss();
                    });
                }
            }
            return teTagLineedit::eventFilter(watched, event);
        }
        QString getText() {
            if (linked_tags.empty()) { return QString{}; }
            else { return (QString)(*(*linked_tags.begin())); }
        }
        /// Pure: the number it matches is put into the line edit by refreshState()
        /// (which runs when the tag is linked), not from inside the predicate.
        bool filter(std::shared_ptr<teTag> tag) const override {
            if (!tag) return false;
            return regex.match(static_cast<QString>(*tag)).hasMatch();
        }
        /// The number a counted spelling states ("6+girls" -> 6, else 0).
        static int numberIn(const QString& text) {
            static const QRegularExpression reg(QStringLiteral(R"(^(\d+))"));
            const QRegularExpressionMatch match=reg.match(text);
            return match.hasMatch()?match.captured(1).toInt():0;
        }
        /**
         * @brief Mirrors the typed count onto the word after the input.
         *
         * Empty / 0 / 1 -> `girl` (not active); 2, 5, 6+ -> `girls`; every
         * non-zero count makes the word active (green), like the tag it writes.
         * Called on every keystroke (textEdited -> onEditingFinished) and when
         * the linked tag changes (refreshState()).
         */
        void updatePeopleLabel() {
            if (!label)
                return;
            const int number=numberIn(lineedit->text());
            label->setText(objtext + (number>1 ? QStringLiteral("s") : QString()));
            setStyleSheetOnce(label, number>0 ? QStringLiteral("color:#07f680;")
                                              : QStringLiteral("color:white;"));
        }
        /**
         * @brief One count per noun, and the larger number is the one that stays.
         *
         * Two counted spellings of the same noun in one list come from merging two
         * captions ("2girls" + "3girls"). This control *is* the number, so the
         * larger number is the survivor: keeping whichever tag happened to be read
         * first loses people, and the box then shows a count the picture does not
         * have. The loser is retired and erased like every other automatic merge
         * (markMerged), so one undo puts both spellings back.
         *
         * @return true when `tag` itself lost and must not be linked.
         */
        bool mergeSameNoun(const std::shared_ptr<teTag>& tag) {
            if (!tag || !taglistwidget || !taglistwidget->showing_list)
                return false;
            std::shared_ptr<teTag> rival;
            int rivalNumber=-1;
            for (const std::shared_ptr<teTag>& other : linked_tags) {
                if (!other || other.get()==tag.get())
                    continue;
                const int number=numberIn(static_cast<QString>(*other));
                if (number>rivalNumber) {
                    rivalNumber=number;
                    rival=other;
                }
            }
            if (!rival)
                return false;
            const int mine=numberIn(static_cast<QString>(*tag));
            if (mine>rivalNumber) {
                // This one states more people: it survives and the lower count is removed.
                if (!mergeAllowed(*tag,*rival))
                    return false;
                markMerged(*tag,*rival);
                rival->retired=true;
                taglistwidget->tagErase(rival);
                return false;
            }
            // Equal numbers keep the one already in the list: the new spelling adds
            // nothing, and a re-read must not reshuffle the row for it.
            if (!mergeAllowed(*rival,*tag))
                return false;
            markMerged(*rival,*tag);
            tag->retired=true;
            return true;
        }
        TagHandling read(std::shared_ptr<teTag> tag) override {
            if (!tag)
                return TagHandling::NotMine;
            if (tag->retired) {
                if (taglistwidget)
                    taglistwidget->retire(tag);
                return TagHandling::Consumed;
            }
            if (!filter(tag))
                return TagHandling::NotMine;
            // Level 1 correction: two counted spellings of one noun are one
            // fact that this box cannot show twice. MergeSwitch still guards
            // nested rewrites (the merge retires a tag).
            if (MergeSwitch && mergeLevel >= 1 && mergeSameNoun(tag)) {
                if (taglistwidget)
                    taglistwidget->retire(tag);
                return TagHandling::Consumed;
            }
            return EditorControl::read(tag);
        }
        virtual void refreshState()override{
            if(linked_tags.empty()) {
                lineedit->clear();
                setStyleSheetOnce(this,"color:white;");
            }
            else{
                lineedit->setText(regex.match(((QString)*(*linked_tags.begin()))).captured(1));
                setStyleSheetOnce(this,"color:#07f680;");
            }
            updatePeopleLabel();
            edited();
        }
        void reset()override {
            teTagLineedit::reset();
            updatePeopleLabel();
        }
        void onEditingFinished()override {
            updatePeopleLabel();
            if(!taglistwidget->showing_list)return;
            QString text = lineedit->text();
            QString newTagText;
            int num=0;
            if(text.size()>0&&text.back()==QChar('+'))
                newTagText=text+ objtext + 's';
            else{
                bool ok;
                if(text.size()>0)
                    num=text.toInt(&ok);
                if (num == 0 || lineedit->text().isEmpty()||!ok) {
                    while (!linked_tags.empty())
                        taglistwidget->tagErase(*linked_tags.begin());
                    return;
                }
                if (num == 1) {
                    newTagText = QChar('1') + objtext;
                }
                else if (num >= 6) {
                    newTagText = "6+" + objtext + 's';
                }else {
                    newTagText = QString::number(num) + objtext + 's';
                }
            }
            if (linked_tags.empty()) {
                std::shared_ptr<teTag>newtagcore = std::make_shared<teTag>(newTagText);
                    link(newtagcore);
                taglistwidget->tagInsertAbove(false, newtagcore);
            }else{
                while(linked_tags.size()>1)
                    taglistwidget->tagErase(*(++linked_tags.begin()));
                taglistwidget->tagEdit(*linked_tags.begin(),newTagText);
            }
            updatePeopleLabel();
            edited();
        }
    };

    /**
     * @brief "multiple people": one box that stands for `multiple girls` and is
     *        informed by the counted spellings (`2girls`, `5boys`).
     */
    struct multipeople_CheckBox : public teTagCheckBoxPlus {
        multipeople_CheckBox(QString key_string1,QWidget* parent=nullptr,QString* stylesheet=nullptr)
            :teTagCheckBoxPlus({key_string1},parent,stylesheet){}

        /// "multiple girls" / "multiple boy" / "multiple others", spaced or not.
        bool filter(std::shared_ptr<teTag> tag) const override {
            static const QRegularExpression reg(QStringLiteral(R"(^multiple\s?(girl(s)?|boy(s)?|other(s)?)$)"));
            return reg.match(*tag).hasMatch();
        }
        /// "2girls", "5boys", "10+others" - what the count is written as.
        bool filter2(std::shared_ptr<teTag> tag) const override {
            static const QRegularExpression reg(QStringLiteral(R"(^(2|[3-9]|\d{2,}|\d+\+)(girls|boys|others)$)"));
            return reg.match(*tag).hasMatch();
        }

        void onStateChanged(bool state)override {
            if(excute>0){
                if(!state)
                    eraseOwnedTags();           // unticking removes what ticking wrote
                else{
                    // One "multiple <nouns>" per counted tag: "2girls" becomes
                    // "multiple girls". The count itself is not written - the
                    // counted tag stays in the list and still says how many.
                    static const QRegularExpression reg(QStringLiteral(R"(^\d+\+?([a-zA-Z]+)$)"));
                    for(const std::shared_ptr<teTag>& tag : counted_tags)
                        taglistwidget->tagInsertAbove(false,
                            std::make_shared<teTag>(QStringLiteral("multiple ")+reg.match(*tag).captured(1)),1);
                }
                syncDuoTag();
            }
            // The group above shows what this box stands for and listens to this
            // signal; without it the label kept saying "(nobody)" until something
            // else happened to refresh it.
            edited();
        }

        void onListChanged()override { syncDuoTag(); }
        void unlinkCounted(std::shared_ptr<teTag> tag)override {
            teTagCheckBoxPlus::unlinkCounted(tag);
            syncDuoTag();
        }
        void clear()override {
            teTagCheckBoxPlus::clear();
            m_autoDuo.reset();
            m_prevDuoWanted=false;
            m_syncingDuo=false;
        }

    private:
        /// The `duo` tag this box added (nullptr when it did not add one, or
        /// when it was removed again). A pre-existing duo is left alone.
        std::shared_ptr<teTag> m_autoDuo;
        /// Whether the last sync wanted duo (box selected + exactly two people).
        bool m_prevDuoWanted=false;
        bool m_syncingDuo=false;

        static std::shared_ptr<teTag> activeTag(teTagList* list,const QString& text){
            if(!list)
                return nullptr;
            for(const std::shared_ptr<teTag>& tag:list->getTags())
                if(tag&&!tag->retired&&static_cast<QString>(*tag)==text)
                    return tag;
            return nullptr;
        }

        /**
         * @brief Keeps `duo` in step with the box and the people counts.
         *
         * While the box is selected and the counts are exactly two people
         * (`1girl`+`1boy`, `2girls`, `2boys`) a missing `duo` is added. When the
         * counts later stop saying two people, `duo` is removed again. Unticking
         * the box removes the `duo` it added, but never one the caption already
         * had. The add is edge-triggered (selected becomes true, or counts become
         * two): deleting an auto-added duo by hand does not make it pop straight
         * back.
         */
        void syncDuoTag(){
            if(m_syncingDuo)
                return;
            if(!taglistwidget||!taglistwidget->showing_list)
                return;
            m_syncingDuo=true;
            teTagList* list=taglistwidget->showing_list;
            const bool active=isChecked();
            const bool two=isTwoPersonCountTags(list);
            const bool wanted=active&&two;
            if(wanted){
                if(!m_prevDuoWanted&&!activeTag(list,QStringLiteral("duo"))){
                    const std::shared_ptr<teTag> duo=std::make_shared<teTag>(QStringLiteral("duo"));
                    m_autoDuo=duo;
                    taglistwidget->tagInsertAbove(false,duo);
                }
            }else{
                if(m_autoDuo){
                    if(list->find(m_autoDuo)>=0)
                        taglistwidget->tagErase(m_autoDuo);
                    m_autoDuo.reset();
                }
                if(active&&!two){
                    if(const std::shared_ptr<teTag> duo=activeTag(list,QStringLiteral("duo")))
                        taglistwidget->tagErase(duo);
                }
            }
            m_prevDuoWanted=wanted;
            m_syncingDuo=false;
        }
    };

    struct Object_list : public teTagListControl{
        std::shared_ptr<teTag>editcore=nullptr;

        Object_list(colorsWidget*in_onEdit_widget,TagListView*parentlist,QWidget*parent = nullptr,QString*styleSheet=nullptr)
            :teTagListControl(in_onEdit_widget,parentlist,parent,styleSheet,"object"){

        }
        bool filter(std::shared_ptr<teTag> in_tag) const override{
            if(in_tag->words.count()!=3)return false;
            if(object1.contains(in_tag->words[0]->text)&&
                preposwords.contains(in_tag->words[1]->text)&&
                bodyparts.contains(in_tag->words[2]->text))
                return true;
            else return false;
        }
    };
