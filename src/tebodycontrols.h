/*
 * tebodycontrols.h - controls moved out of teeditor_derive.cpp, where they used
 * to be declared inside the editor constructors.
 */
#pragma once
#include "teeditorhelpers.h"

struct Mature_Buttongroup : public teTagButtonGroup {
    Mature_Buttongroup(QWidget* parent = nullptr, QString* styleSheet_button = nullptr, QString* styleSheet_label = nullptr)
        :teTagButtonGroup({
              {qsl("mature"),qsl("mature"),false,true,false},
              {qsl("male"),qsl("male"),true,true,false},
              {qsl("female"),qsl("female"),true,true,false},
        })
        {layout->setSpacing(1);}
void onClicked(int id)override{
    if(!taglistwidget->showing_list)return;
    ifrefreshState=false;
    enum{male,female};
    static QString Str[2]={qsl("male"),qsl("female")};
    QString FinalStr=qsl("mature ")+Str[id];

    if(buttons[id]->isChecked()){
        std::shared_ptr<teTag>newtagcore =std::make_shared<teTag>(FinalStr);
        link(newtagcore);
        taglistwidget->tagInsertAbove(false, newtagcore);
    }else{
        for(std::shared_ptr<teTag>tc:linked_tags)
            if((QString)*tc==FinalStr){
                taglistwidget->tagErase(tc);
                break;
            }
    }
    ifrefreshState=true;
    refreshState();
    edited();
}
};

struct Breast_Buttongroup : public teTagButtonGroup {
    Breast_Buttongroup(QWidget* parent = nullptr, QString* styleSheet_button = nullptr, QString* styleSheet_label = nullptr)
        :teTagButtonGroup({
              {qsl("small"),qsl("small"),true,true,false},
              {qsl("medium"),qsl("medium"),true,true,false},
              {qsl("large"),qsl("large"),true,true,false},
              // flat chest is an alternative breast size to Danbooru, not related to
              // small/medium/large's overlapping spaces: mutually exclusive with them in single player mode.
              {qsl("flat"),qsl("flat"),true,true,false},
              // "breasts" is now a real button: lit alone = capture naked "breasts"
              // (without a more specific description); when it lights up with the size word, the combined
              // "<size> breasts" lights up exactly two buttons.
              {qsl("breasts"),qsl("breasts"),true,true,false},
        })
        {
            layout->setSpacing(1);
            // Sizes are mutually exclusive. rules/reform: is executed manually by onClicked() when a single person
            // (Mutual exclusion is relaxed when multi-player girls>1, each size button writes its own tag).
        }
        enum { b_small=0, b_medium=1, b_large=2, b_flat=3, b_breasts=4 };

    std::shared_ptr<teTag>breasts_ptr=nullptr;
    /// When girls > 1 (only girl, excluding boy/other), the size mutual exclusion is relaxed. Pure query, current calculation.
    bool multiTagMode() const override {
        return countNounTags(taglistwidget?taglistwidget->showing_list:nullptr,
                             QStringLiteral("girl"))>1;
    }
    /// One button is responsible for the tag text ("small breasts" / "flat chest" / "breasts").
    QString tagTextForButton(int buttonId) const override {
        switch(buttonId){
        case b_small:   return qsl("small breasts");
        case b_medium:  return qsl("medium breasts");
        case b_large:   return qsl("large breasts");
        case b_flat:    return qsl("flat chest");
        case b_breasts: return qsl("breasts");
        }
        return QString();
    }

    /// Is this one of the tags this control writes? Pure.
    ///
    /// Handwriting judgment, do not go defaultFiltStrings:"breasts" After becoming a button, the combination there
    /// The bare size word ("small") will also be regarded as tag in the group.
    bool filter(std::shared_ptr<teTag> tag) const override
    {
        if(!tag)
            return false;
        const QString text=*tag;
        if(text==qsl("breasts")||text==qsl("flat chest"))
            return true;
        for(const QString& size:{qsl("small"),qsl("medium"),qsl("large")})
            if(text==size+qsl(" breasts"))
                return true;
        return false;
    }

    /**
     * @brief "breasts" gives way to a concrete size ("small breasts").
     *
     * Same rule as the ears group: the generic tag is dropped when a specific one
     * exists, and a specific one removes the generic tag. Multiplayer relaxation only works on size mutual exclusion;
     * Commonly known as automatic merge hold.
     */
    bool absorb(std::shared_ptr<teTag> tag)
    {
        // The mutual merging of general names/dimensions is an "inclusion" relationship (large breasts ⊇ breasts), not
        // Speculative merging, Auto Merge has to be done even if it is closed - otherwise click [large] will appear
        // "large breasts" and "breasts" coexist, so you need to write a bare breasts when publishing the picture.
        if (!MergeSwitch)
            return false;

        if (static_cast<QString>(*tag) == qsl("breasts")) {
            // Find a specific size tag (including flat chest) and merge the general name into it; it cannot be taken
            // Even if you call yourself the target, you cannot rely on the order of the pointers of the first element in set.
            for (const std::shared_ptr<teTag>& linked : linked_tags) {
                if (!linked || linked == tag || linked->words.empty())
                    continue;
                if ((*linked->words.begin())->text == qsl("breasts"))
                    continue;
                // "breasts" gives way to the size already there - unless the two
                // were merged once and undo brought both back.
                if(!mergeAllowed(*linked,*tag)){
                    breasts_ptr = tag;
                    return false;
                }
                markMerged(*linked,*tag);
                tag->retired=true;
                breasts_ptr.reset();
                return true;
            }
            breasts_ptr = tag;
            return false;
        }

        // Not breasts, but if it happens to be the object that the current controller is editing,
        // You cannot erase yourself, otherwise the object will be torn down in the callback chain.
        if (breasts_ptr && breasts_ptr != tag) {
            std::shared_ptr<teTag> generic = breasts_ptr;
            breasts_ptr.reset();
            if(mergeAllowed(*tag,*generic)){
                markMerged(*tag,*generic);
                if(taglistwidget)
                    taglistwidget->retire(generic);
            }else
                breasts_ptr = generic;          // both stay: see above
        }
        return false;
    }

    /**
     * @brief breasts Set your own click logic.
     *
     * The "combine into a word string" of the base class does not hold here: breasts is now a button, and the word string combination will
     * The common name and size are repeatedly spliced ("small breasts breasts"). Write a complete line for each button tag:
     * - Size light = write "<size> breasts"; when single player, first clear other sizes tag (mutually exclusive),
     * The common name tag is not fixed (absorb will merge it into the new tag); multiple people (girls>1) are unclear,
     * Three sizes can coexist.
     * - Size point off = only delete own tag (when the list violates mutual exclusion, only delete itself, obey the list).
     * - Commonly known as lit = write "breasts", existing dimensions will be merged into it.
     * - Commonly known as point out = every size tag contains the word "breasts", the whole group is deleted together
     * (Quick clear: a single person deletes the only "<size> breasts", and multiple people delete all sizes).
     */
    void onClicked(int id)override{
        if(!taglistwidget->showing_list)return;
        if(id<0||id>=buttons.size())return;
        ifrefreshState=false;
        if(!buttons[id]->isChecked()){
            // Each button only deletes its own tag: and clears the entire linked_tags. "large breasts"
            // Also delete it together, and that tag belongs to the [large] button.
            eraseTagsForButton(id);
        }else{
            if(id!=b_breasts&&!multiTagMode()){
                for(int other=0;other<buttons.size();++other)
                    if(other!=id&&other!=b_breasts)
                        eraseTagsForButton(other);
            }
            insertTagForButton(id);
            // [large] Light up and produce only one "large breasts": the bare "breasts" already in the list
            // Enter immediately (insertTagForButton→link does not go read(), absorb does not know how to do it by itself
            // trigger). The merging of the generic ⊇ dimensions is by definition and not subject to the Auto Merge switch.
            if(id!=b_breasts){
                const std::set<std::shared_ptr<teTag>> claimed=linked_tags;
                for(const std::shared_ptr<teTag>& tag:claimed)
                    if(tag&&static_cast<QString>(*tag)==qsl("breasts"))
                        absorb(tag);
            }
        }
        ifrefreshState=true;
        refreshState();
        edited();
    }

    TagHandling read(std::shared_ptr<teTag> tag)override{
        if(!tag)
            return TagHandling::NotMine;
        if(tag->retired){
            if(taglistwidget)
                taglistwidget->retire(tag);
            return TagHandling::Consumed;
        }
        if(!filter(tag))
            return TagHandling::NotMine;
        if(absorb(tag)){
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
        if(tag==breasts_ptr)breasts_ptr.reset();
        teTagButtonGroup::unlink(tag);
    }
    void resetPolicy()override{
        breasts_ptr.reset();
    }
    void getDefaultFiltStrings()override{};
};

