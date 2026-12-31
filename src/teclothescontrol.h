/*
 * teclothescontrol.h - the clothes tag list control and its helpers.
 *
 * The clothes editor implementation, kept in its own header so it can be
 * included by teeditor_derive.cpp.
 */
#pragma once
#include "teeditorhelpers.h"
#include <algorithm>

// Clothes types, grouped by the body area they belong to. The groups are only a
// visual aid: every type button shares one exclusive group (built in
// teEditor_clothes), so a clothes tag still has exactly one type word.
//
// The vocabulary is docs/clothes_add_widget_v2.md §2, one list per area. It holds
// three kinds of word, all of them here for the same reason - filter() only ever
// asks "is the last word a type?":
//   * the word of a plain type button (B),
//   * the word of a button that also opens a menu (T) and every entry of that
//     menu (M), because a tag read back from a picture has to be recognised,
//   * capture-only words (C), which have no button at all.
// A multi-word type ("school uniform", "high tops", "mary janes") is one entry
// here and is written into a tag as one word - see clothesTagFromText().
//
// `clothes` and `top` are deliberately absent: they are the two pure menu
// buttons and are not tags themselves (§1.6). Registering `top` would also make
// "tank top" look like a derivation of a base word, which is exactly what §1.2
// and §1.6 rule out.
//
// `sleeves` is a type of its own (T button): a bare "sleeves" tag is a real
// thing the user wants to write, and "long sleeves" / "detached sleeves" /
// "purple sleeves" capture as its family (§2.11).
inline QStringList headClothesTypes{
    // Capture-only generic word: "asymmetrical headwear" merges like the other
    // generic garment words (level 3, or manually).
    qsl("headwear"),
    // `cap` is the ambiguous base word (Danbooru: "do not use"): it is capture-only,
    // the cap button is a pure launcher. Every "<word> cap" resolves to this suffix
    // or to a longer registered cap type; `nightcap` is one word, so it is listed on
    // its own.
    qsl("cap"),
    qsl("visor cap"),qsl("flat cap"),qsl("garrison cap"),qsl("jester cap"),
    qsl("shako cap"),qsl("swim cap"),qsl("phrygian cap"),qsl("aviator cap"),
    qsl("female service cap"),qsl("field cap"),qsl("nightcap"),
    qsl("hat"),qsl("beret"),qsl("witch hat"),qsl("mob cap"),qsl("baseball cap"),
    qsl("peaked cap"),qsl("top hat"),qsl("santa hat"),qsl("tokin hat"),qsl("sun hat"),
    qsl("beanie"),qsl("nurse cap"),qsl("straw hat"),qsl("newsboy cap"),qsl("sailor hat"),
    qsl("bonnet"),qsl("cowboy hat"),qsl("fedora"),qsl("jingasa"),qsl("deerstalker"),
    qsl("bucket hat"),qsl("ushanka"),qsl("mortarboard"),
    qsl("mini hat"),qsl("animal hat"),
    qsl("turban"),qsl("tricorne"),qsl("bicorne"),qsl("kepi"),
    qsl("tam o' shanter"),qsl("tate eboshi"),qsl("qingdai guanmao"),qsl("chinstrap"),
    qsl("helmet"),qsl("hood"),qsl("animal hood"),
    qsl("crown"),qsl("tiara"),qsl("circlet"),qsl("headpiece"),qsl("head wreath"),
    qsl("laurel crown"),qsl("mini crown"),qsl("triangular headpiece"),
    qsl("hairband"),
    qsl("animal ear hairband"),qsl("rabbit ear hairband"),qsl("bow hairband"),
    qsl("headband"),qsl("forehead protector"),qsl("hachimaki"),qsl("sweatband"),
    qsl("veil"),qsl("bridal veil"),
    qsl("headdress"),qsl("ornament"),qsl("headscarf"),qsl("bandana"),qsl("balaclava"),
    qsl("coif"),qsl("ear covers"),qsl("wig"),qsl("earmuffs"),
    qsl("hat flower"),qsl("hat feather"),
    // bows and ribbons (§2.2): both are base words of their own family
    qsl("bow"),qsl("hair bow"),qsl("back bow"),qsl("ear bow"),qsl("bow choker"),
    qsl("bow legwear"),qsl("chest bow"),qsl("wrist bow"),qsl("hat bow"),
    qsl("ribbon"),qsl("hair ribbon"),qsl("neck ribbon"),qsl("tress ribbon"),
    qsl("leg ribbon"),qsl("arm ribbon"),qsl("thigh ribbon"),qsl("footwear ribbon"),
    qsl("hat ribbon"),
    // hair ornaments (§2.3)
    qsl("hair ornament"),qsl("hairclip"),qsl("hair flower"),qsl("hair tubes"),
    qsl("hair bobbles"),qsl("hair scrunchie"),qsl("hair tie"),qsl("hair stick"),
    qsl("kanzashi"),qsl("hair beads"),
    // eyes, face, neck, shoulders (§2.4)
    qsl("glasses"),qsl("sunglasses"),qsl("goggles"),qsl("monocle"),qsl("pince-nez"),
    qsl("mask"),qsl("surgical mask"),qsl("mouth mask"),qsl("fox mask"),
    qsl("eyepatch"),qsl("medical eyepatch"),
    qsl("headphones"),qsl("headset"),qsl("earphones"),qsl("earpiece"),
    qsl("earrings"),qsl("hoop earrings"),qsl("stud earrings"),qsl("earclip"),
    qsl("star earrings"),qsl("heart earrings"),
    qsl("ear chain"),
    qsl("collar"),qsl("sailor collar"),qsl("detached collar"),qsl("wing collar"),
    qsl("high collar"),qsl("fur collar"),qsl("mandarin collar"),qsl("neck ruff"),
    qsl("usekh collar"),qsl("belt collar"),
    qsl("choker"),qsl("neck bell"),qsl("spiked collar"),qsl("ribbon choker"),
    qsl("o-ring choker"),qsl("pendant choker"),
    qsl("necktie"),qsl("ascot"),qsl("cross tie"),qsl("bolo tie"),
    qsl("bowtie"),qsl("neckerchief"),qsl("scarf"),
    qsl("necklace"),qsl("brooch"),qsl("pendant"),
    qsl("cross necklace"),qsl("bead necklace"),
    qsl("tie clip"),qsl("badge"),
    qsl("cape"),qsl("capelet"),qsl("cloak"),qsl("hooded cloak"),qsl("waist cape"),
    qsl("side cape"),
    qsl("shawl"),qsl("stole"),qsl("epaulettes"),qsl("lapels"),qsl("aiguillette"),
    qsl("feather boa")
};
inline QStringList upperBodyClothesTypes{
    qsl("shirt"),qsl("collared shirt"),qsl("sleeveless shirt"),qsl("dress shirt"),
    qsl("t-shirt"),qsl("blouse"),qsl("frilled shirt"),
    qsl("sailor shirt"),
    qsl("crop top"),qsl("halterneck"),qsl("tank top"),qsl("camisole"),qsl("bandeau"),
    qsl("tube top"),qsl("underbust"),qsl("bustier"),
    qsl("turtleneck"),
    qsl("sweater"),qsl("cardigan"),qsl("sweater vest"),qsl("turtleneck sweater"),
    qsl("ribbed sweater"),qsl("virgin killer sweater"),qsl("aran sweater"),
    qsl("jacket"),qsl("blazer"),qsl("suit jacket"),
    qsl("leather jacket"),qsl("letterman jacket"),qsl("bomber jacket"),
    qsl("denim jacket"),qsl("sukajan"),qsl("hooded jacket"),qsl("track jacket"),
    qsl("collared jacket"),
    qsl("coat"),qsl("tailcoat"),qsl("long coat"),qsl("winter coat"),qsl("trench coat"),
    qsl("raincoat"),qsl("fur coat"),qsl("duffel coat"),qsl("overcoat"),qsl("lab coat"),
    qsl("hoodie"),
    qsl("vest"),qsl("waistcoat"),
    qsl("apron"),qsl("maid apron"),qsl("waist apron"),
    qsl("robe"),qsl("open robe"),qsl("bathrobe"),
    qsl("poncho"),qsl("tabard"),qsl("surcoat"),qsl("tunic"),qsl("shrug (clothing)"),
    qsl("corset"),qsl("muneate")
};
inline QStringList lowerBodyClothesTypes{
    qsl("pants"),qsl("jeans"),qsl("yoga pants"),qsl("capri pants"),qsl("sweatpants"),
    qsl("lowleg pants"),qsl("bell-bottoms"),qsl("detached pants"),
    qsl("shorts"),qsl("short shorts"),qsl("bike shorts"),qsl("denim shorts"),
    qsl("micro shorts"),qsl("dolphin shorts"),qsl("shorts under skirt"),
    qsl("gym shorts"),qsl("pleated shorts"),
    qsl("bloomers"),qsl("buruma"),
    qsl("pelvic curtain"),qsl("petticoat"),qsl("sarong"),qsl("chaps"),
    qsl("skirt"),qsl("pleated skirt"),qsl("miniskirt"),qsl("plaid skirt"),
    qsl("long skirt"),qsl("high-waist skirt"),qsl("suspender skirt"),
    qsl("microskirt"),qsl("showgirl skirt"),qsl("bubble skirt"),qsl("overskirt"),
    qsl("tutu"),qsl("overall skirt"),qsl("pencil skirt"),qsl("hakama skirt"),
    qsl("bikini skirt"),
    qsl("overalls")
};
inline QStringList legwearClothesTypes{
    qsl("thighhighs"),qsl("over-kneehighs"),qsl("kneehighs"),
    qsl("socks"),qsl("tabi"),qsl("loose socks"),qsl("bobby socks"),qsl("ankle socks"),
    qsl("pantyhose"),qsl("fishnet pantyhose"),qsl("thighband pantyhose"),
    qsl("pantyhose under shorts"),
    qsl("hiphighs"),
    qsl("legwear"),qsl("leggings"),qsl("leg warmers")
};
inline QStringList feetClothesTypes{
    qsl("shoes"),qsl("sneakers"),qsl("loafers"),qsl("mary janes"),
    qsl("platform shoes"),qsl("flats"),qsl("dress shoes"),qsl("ballet slippers"),
    qsl("high tops"),qsl("converse"),
    qsl("boots"),qsl("thigh boots"),qsl("knee boots"),qsl("high heel boots"),
    qsl("lace-up boots"),qsl("ankle boots"),qsl("armored boots"),
    qsl("platform boots"),qsl("rubber boots"),qsl("cowboy boots"),
    qsl("high heels"),qsl("pumps"),qsl("stiletto heels"),qsl("platform heels"),
    qsl("wedge heels"),
    qsl("sandals"),qsl("geta"),qsl("platform sandals"),qsl("zouri"),
    qsl("flip-flops"),qsl("okobo"),qsl("gladiator sandals"),
    qsl("slippers"),qsl("uwabaki"),qsl("crocs"),qsl("animal slippers"),
    qsl("heels"),
    // Older pictures say "footwear", and genericClothesTypes below still has to be
    // able to absorb it into shoes/boots: a capture-only word, no button (§2.14).
    qsl("footwear")
};
inline QStringList fullBodyClothesTypes{
    qsl("dress"),qsl("sailor dress"),qsl("pinafore dress"),qsl("wedding dress"),
    qsl("sundress"),qsl("halter dress"),qsl("sweater dress"),qsl("nightgown"),
    qsl("pleated dress"),qsl("short dress"),qsl("strapless dress"),qsl("long dress"),
    qsl("collared dress"),
    qsl("evening gown"),qsl("gown"),
    qsl("skirt set"),
    qsl("serafuku"),
    qsl("school uniform"),qsl("gakuran"),qsl("gym uniform"),
    qsl("meiji schoolgirl uniform"),
    qsl("suit"),qsl("business suit"),qsl("skirt suit"),qsl("tuxedo"),qsl("pant suit"),
    qsl("armor"),qsl("bikini armor"),qsl("armored dress"),
    qsl("military uniform"),qsl("cheerleader"),
    qsl("uniform"),qsl("costume"),
    qsl("bodysuit"),qsl("mecha pilot suit"),qsl("bodystocking"),qsl("plugsuit"),
    qsl("plugsuit (evangelion)"),qsl("diving suit"),qsl("bikesuit"),qsl("wetsuit"),
    qsl("leotard"),qsl("playboy bunny"),qsl("strapless leotard"),
    qsl("see-through leotard"),qsl("highleg leotard"),
    qsl("swimsuit"),qsl("bikini"),qsl("one-piece swimsuit"),qsl("school swimsuit"),
    qsl("competition swimsuit"),qsl("slingshot swimsuit"),qsl("tankini"),
    qsl("rash guard"),qsl("swim briefs"),
    qsl("highleg one-piece swimsuit"),
    qsl("side-tie bikini bottom"),qsl("string bikini"),qsl("micro bikini"),
    qsl("criss-cross halter"),qsl("thong bikini"),qsl("lowleg bikini"),
    qsl("sports bikini"),qsl("highleg bikini"),qsl("front-tie bikini top"),
    qsl("jumpsuit"),qsl("romper"),qsl("unitard"),qsl("harem outfit"),qsl("babydoll"),
    qsl("kigurumi"),qsl("loincloth"),qsl("kesa"),qsl("cassock"),qsl("pajamas")
};
inline QStringList traditionalClothesTypes{
    qsl("japanese clothes"),qsl("chinese clothes"),qsl("greco-roman clothes"),
    qsl("korean clothes"),qsl("arabian clothes"),qsl("ancient egyptian clothes"),
    qsl("hakama"),qsl("sarashi"),qsl("haori"),qsl("tabi"),qsl("fundoshi"),
    qsl("tasuki"),qsl("happi"),qsl("kimono skirt"),
    qsl("kimono"),qsl("yukata"),qsl("short kimono"),qsl("furisode"),
    qsl("layered kimono"),qsl("uchikake"),
    qsl("qipao"),qsl("hanfu"),qsl("tangzhuang"),qsl("changpao"),
    qsl("hanbok"),qsl("ao dai"),qsl("dirndl")
};
inline QStringList accessoryClothesTypes{
    // sleeves (§2.11) - `sleeves` itself is a type (T button): a bare
    // "sleeves" tag is written by the button and captured like any garment;
    // "long sleeves" and friends stay its registered spellings.
    qsl("sleeves"),
    qsl("long sleeves"),qsl("short sleeves"),qsl("puffy sleeves"),qsl("wide sleeves"),
    qsl("frilled sleeves"),qsl("juliet sleeves"),qsl("sleeves rolled up"),
    qsl("layered sleeves"),qsl("sleeve cuffs"),
    qsl("puffy short sleeves"),qsl("puffy long sleeves"),qsl("three-quarter sleeves"),
    // a spelling of its own (not a "sleeves" variant): the tag ends with its
    // own name, so the clothes list has to know it as a type to capture it
    qsl("sleeves past wrists"),qsl("sleeves past fingers"),
    // accessories added with their menus
    qsl("bell"),qsl("jingle bell"),qsl("cowbell"),
    qsl("tassel"),qsl("tassel hair ornament"),qsl("neck tassel"),qsl("hat tassel"),
    qsl("fringe trim"),qsl("pom pom (clothes)"),
    qsl("detached sleeves"),qsl("arm warmers"),qsl("single detached sleeve"),
    qsl("raglan sleeves"),
    // hands and arms (§2.12)
    qsl("gloves"),qsl("elbow gloves"),qsl("fingerless gloves"),qsl("bridal gauntlets"),
    qsl("mittens"),qsl("boxing gloves"),qsl("yugake"),
    qsl("partially fingerless gloves"),qsl("half gloves"),qsl("paw gloves"),
    qsl("bracelet"),qsl("bangle"),qsl("spiked bracelet"),
    qsl("ring"),qsl("wedding ring"),
    qsl("wrist cuffs"),qsl("wrist scrunchie"),qsl("wristband"),qsl("armband"),
    // scrunchies are accessories of their own now (hair / wrist are subtypes)
    qsl("scrunchie"),
    qsl("armlet"),qsl("bracer"),qsl("arm guards"),qsl("knee pads"),qsl("anklet"),
    qsl("thighlet"),
    // waist and torso (§2.13)
    qsl("belt"),
    qsl("sash"),qsl("obi"),qsl("waist sash"),qsl("shoulder sash"),
    qsl("suspenders"),
    qsl("garter"),qsl("garter straps"),qsl("garter belt"),
    qsl("thigh strap"),qsl("frilled thigh strap"),qsl("multiple thigh straps"),
    qsl("strap"),qsl("spaghetti strap"),qsl("panty straps"),
    qsl("criss-cross straps"),qsl("arm strap"),
    qsl("harness"),qsl("pauldrons"),qsl("belt buckle"),qsl("pouch"),qsl("gauntlets"),
    // underwear (§2.14)
    qsl("panties"),qsl("bra"),qsl("lingerie"),qsl("sports bra"),qsl("pasties"),
    qsl("boxer briefs"),qsl("bow bra"),qsl("bow panties"),qsl("side-tie panties"),
    qsl("highleg panties"),qsl("thong panties"),qsl("thong"),qsl("boxers"),
    qsl("chemise"),qsl("g-string"),qsl("briefs"),
    qsl("dress flower"),
    // "underwear" is the word the panties button deliberately does *not* use, but
    // genericClothesTypes still absorbs it into panties - old tags keep working
    // and stay editable (§2.14). Capture only, no button.
    qsl("underwear"),
    // non-garment types older pictures still rely on (§2.16.1); `bag` and
    // `animal ears` moved to the accessory list below when they became buttons
    qsl("wings"),qsl("horns"),
    // bags, halos, tails and animal ears (§2.16.2). They are worn, so they are
    // accessories with their own menu - and every menu entry is a type of its
    // own, which is what makes "red cat tail" keep `cat tail` in one piece.
    qsl("bag"),qsl("randoseru"),qsl("school bag"),qsl("school briefcase"),
    qsl("shoulder bag"),
    qsl("halo"),
    qsl("tail"),qsl("cat tail"),qsl("fox tail"),qsl("wolf tail"),qsl("dog tail"),
    qsl("horse tail"),qsl("devil tail"),qsl("dragon tail"),qsl("fish tail"),
    qsl("bird tail"),qsl("demon tail"),qsl("rabbit tail"),qsl("fake tail"),
    qsl("mouse tail"),qsl("shark tail"),
    qsl("ears"),qsl("animal ears"),qsl("cat ears"),qsl("rabbit ears"),
    qsl("fox ears"),qsl("dog ears"),qsl("wolf ears"),qsl("horse ears"),
    qsl("pointy ears"),qsl("mouse ears"),qsl("cow ears"),
    qsl("tiger ears"),qsl("raccoon ears"),
    qsl("drawstring"),
    // a cut-out is a state of a garment, but it is captured like a type (§2.15)
    qsl("clothing cutout")
};

/// Standalone tags the modifier buttons compose to when no garment type is
/// selected: "torn" -> "torn clothes", "ribbon-trimmed" -> "ribbon trim".
/// `naked` and `pleated` have no Danbooru tag of their own, so they keep
/// their word (an odd tag is still what the user asked to add); `side slit` /
/// `sleeveless` / `crotchless` / `double-breasted` already are their own tag.
inline const QHash<QString,QString>& clothesStandaloneModifierForms()
{
    static const QHash<QString,QString> forms{
        {qsl("torn"),qsl("torn clothes")},
        {qsl("frilled"),qsl("frills")},
        {qsl("fishnet"),qsl("fishnets")},
        {qsl("plaid"),qsl("plaid clothes")},
        {qsl("striped"),qsl("striped clothes")},
        {qsl("gradient"),qsl("gradient clothes")},
        {qsl("open"),qsl("open clothes")},
        {qsl("unworn"),qsl("unworn clothes")},
        {qsl("see-through"),qsl("see-through clothes")},
        {qsl("wet"),qsl("wet clothes")},
        {qsl("backless"),qsl("backless outfit")},
        {qsl("fur-trimmed"),qsl("fur trim")},
        {qsl("lace-trimmed"),qsl("lace trim")},
        {qsl("ribbon-trimmed"),qsl("ribbon trim")},
        {qsl("gold-trimmed"),qsl("gold trim")},
        {qsl("naked"),qsl("naked")},
        {qsl("off-shoulder"),qsl("off shoulder")},
        {qsl("pleated"),qsl("pleated")},
        {qsl("sleeveless"),qsl("sleeveless")},
        {qsl("crotchless"),qsl("crotchless")},
        {qsl("double-breasted"),qsl("double-breasted")},
        {qsl("side slit"),qsl("side slit")},
        {qsl("polka dot"),qsl("polka dot")},
    };
    return forms;
}

/// Standalone modifier tags registered as garment types. The `clothes` and
/// `outfit` forms ("plaid clothes", "torn clothes", "backless outfit") already
/// fall under the generic `clothes` capture and keep that merge behaviour;
/// these are the ones whose last word was no known type before. `striped` /
/// `gradient` are the coloured queue's own head words ("blue and white
/// striped", "black gradient"), which otherwise ended in no known type.
inline QStringList standaloneClothesTypes{
    qsl("frills"),qsl("fishnets"),qsl("backless outfit"),
    qsl("fur trim"),qsl("lace trim"),qsl("ribbon trim"),qsl("gold trim"),
    qsl("sleeveless"),qsl("crotchless"),qsl("double-breasted"),qsl("side slit"),
    qsl("off shoulder"),qsl("polka dot"),qsl("striped"),qsl("gradient")
};

/// Every word the clothes editor recognises as a garment type.
inline QStringList allClothesTypes = []{
    QStringList types;
    for(const QStringList* group : {&headClothesTypes,&upperBodyClothesTypes,
                                    &lowerBodyClothesTypes,&legwearClothesTypes,
                                    &feetClothesTypes,&fullBodyClothesTypes,
                                    &traditionalClothesTypes,&accessoryClothesTypes,
                                    &standaloneClothesTypes})
        types.append(*group);
    // A word may sit in two areas (tabi, swim briefs): one type is enough.
    types.removeDuplicates();
    return types;
}();

/// Generic garment words that name a whole family instead of one piece:
/// "plaid clothes", "asymmetrical legwear". Merging one into a concrete
/// garment carries its modifiers along ("plaid clothes" + "plaid skirt" ->
/// "plaid skirt", "asymmetrical legwear" + "white thighhighs" -> "white
/// asymmetrical thighhighs"). Auto merge only enables this at level 3;
/// everywhere else the user merges them manually (Tab / right-click).
inline const QStringList& genericGarmentWords()
{
    static const QStringList words{qsl("clothes"),qsl("headwear"),qsl("footwear"),qsl("legwear"),
                                   qsl("eyewear")};
    return words;
}

inline bool isGenericGarmentWord(const QString& type)
{
    return genericGarmentWords().contains(type);
}

/// Set form of allClothesTypes: the read path asks "is this known?" once per
/// control and tag, so a linear scan of the whole vocabulary would dominate.
inline const QSet<QString>& allClothesTypeSet()
{
    static const QSet<QString> set=[]{
        QSet<QString> out;
        for(const QString& type:allClothesTypes)
            out.insert(type);
        return out;
    }();
    return set;
}

/// Every registered type (and generic family word) bucketed by its last
/// space-delimited token, longest first. clothesTypeSuffix() only has to look
/// at the bucket for the tag's own last token instead of scanning the whole
/// vocabulary - this is the read path of every picture switch.
inline const QHash<QString,QStringList>& clothesTypeSuffixIndex()
{
    static const QHash<QString,QStringList> index=[]{
        QStringList all=allClothesTypes;
        for(const QString& word:genericGarmentWords())
            if(!all.contains(word))
                all.append(word);
        std::sort(all.begin(),all.end(),[](const QString& a,const QString& b){
            return a.size()>b.size();
        });
        QHash<QString,QStringList> out;
        for(const QString& type:all)
            out[type.section(QLatin1Char(' '),-1)].append(type);
        return out;
    }();
    return index;
}

/// `strap` is the base garment type: concrete variants may spell it singular
/// (`thigh strap`) or plural (`garter straps`), and unregistered types ending
/// in either word (`ankle strap(s)`) belong to the same strap family rather
/// than forming a separate `straps` category.
inline bool clothesTypeIsStrapFamily(const QString& type)
{
    return type==qsl("strap")||type==qsl("straps")
           ||type.endsWith(qsl(" strap"))||type.endsWith(qsl(" straps"));
}

/// `thighhighs` is the add-widget type, but tags may use the singular
/// `thighhigh` ("single thighhigh", "white single thighhigh"). Both spellings
/// belong to the same capture/palette button; the singular is deliberately not
/// a registered add-widget type, so editing can preserve it without offering it
/// as a type to create or switch to.
inline bool clothesTypeIsThighhighFamily(const QString& type)
{
    return type==qsl("thighhigh")||type==qsl("thighhighs");
}

/// Every word the clothes editor accepts as a garment (or generic garment family).
inline bool isKnownClothesType(const QString& type)
{
    return allClothesTypeSet().contains(type)||isGenericGarmentWord(type)
           ||clothesTypeIsStrapFamily(type)||clothesTypeIsThighhighFamily(type);
}

/// The concrete garment family a generic word stands for, or nullptr.
inline const QStringList* genericGarmentFamily(const QString& generic)
{
    if(generic==qsl("clothes"))
        return &allClothesTypes;
    if(generic==qsl("headwear"))
        return &headClothesTypes;
    if(generic==qsl("footwear"))
        return &feetClothesTypes;
    if(generic==qsl("legwear"))
        return &legwearClothesTypes;
    if(generic==qsl("eyewear")){
        static const QStringList eyewear{qsl("glasses"),qsl("sunglasses"),qsl("goggles"),
                                          qsl("monocle"),qsl("pince-nez")};
        return &eyewear;
    }
    return nullptr;
}

/// True when `generic` is a generic family word and `specific` names a
/// concrete garment of that family (another generic word does not count).
inline bool genericGarmentAccepts(const QString& generic,const QString& specific)
{
    const QStringList* family=genericGarmentFamily(generic);
    if(!family)
        return false;
    if(specific==generic)
        return true;
    return family->contains(specific)&&!isGenericGarmentWord(specific);
}

/**
 * @brief How a type is spelled inside a tag: one word, or one word per part.
 *
 * A type whose *last* word is a type of its own (`sailor collar`: `collar` is a
 * type) is a modifier in front of that type, so its words stay separate.
 * Welding them together would hide each modifier as its own word: `pink glowing
 * halo` could not return to `pink halo`, because `glowing` no longer looks like
 * a modifier and the next pick would add a second `glowing`.
 *
 * A type whose last word is not a type (`crop top`, `long sleeves`: `top` and
 * `sleeves` alone are not garment types) is a compound and stays ONE word - split
 * it and the tag reads as an adjective plus a word that means nothing.
 */
inline QStringList clothesTypeWords(const QString& type)
{
    const QStringList words = type.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    if (words.size() < 2)
        return words;
    if (allClothesTypeSet().contains(words.back())||clothesTypeIsStrapFamily(words.back())
        ||clothesTypeIsThighhighFamily(words.back()))
        return words;
    return QStringList{type};
}

/// Generic garment words the user does not want, and the specific words they are
/// absorbed by. A tag that says "underwear" or "footwear" is merged into an
/// existing tag of the same family, and the *specific* spelling survives.
inline QHash<QString,QSet<QString>> genericClothesTypes{
    {qsl("underwear"),{qsl("panties")}},
    {qsl("footwear"),{qsl("shoes"),qsl("boots")}},
    {qsl("animal ears"),{qsl("cat ears"),qsl("rabbit ears"),qsl("fox ears"),
                         qsl("dog ears"),qsl("wolf ears"),qsl("horse ears"),
                         qsl("mouse ears"),qsl("cow ears"),qsl("tiger ears"),
                         qsl("raccoon ears")}},
};

/**
 * @brief The tag `text` describes, with the type spelled the way a tag spells it.
 *
 * The type keeps the spelling it was written with (`clothesTypeWords`): "crop
 * top" stays one word because `top` alone is not a garment type, while "sailor
 * collar" is `sailor` + `collar` because `collar` is one - welding it would take
 * the modifier away from the word list, and nothing could remove it again.
 * "red crop top" therefore becomes "red" + "crop top", and "red sailor collar"
 * becomes "red" + "sailor" + "collar".
 *
 * Everything else goes through teTag(text), exactly like a hand-typed tag.
 */
inline std::shared_ptr<teTag> clothesTagFromText(const QString& text)
{
    QString type;
    const QString lastToken = text.section(QLatin1Char(' '), -1);
    const auto& index = clothesTypeSuffixIndex();
    const auto it = index.constFind(lastToken);
    if (it != index.constEnd()) {
        for (const QString& candidate : it.value()) {
            if (!candidate.contains(QLatin1Char(' ')))
                continue;
            if (candidate.size() > text.size())
                continue;
            if (candidate.size() == text.size()) {
                if (text == candidate) {
                    type = candidate;
                    break;
                }
                continue;
            }
            const int start = int(text.size() - candidate.size());
            if (start > 0 && text.at(start - 1) == QLatin1Char(' ')
                && text.endsWith(candidate)) {
                type = candidate;
                break;
            }
        }
    }
    if (type.isEmpty())
        return std::make_shared<teTag>(text);
    auto tag = std::make_shared<teTag>();
    const QString head = text.left(text.size() - type.size()).trimmed();
    for (const QString& word : head.split(QLatin1Char(' '), Qt::SkipEmptyParts))
        tag->words.append(new teWord{word});
    for (const QString& word : clothesTypeWords(type))
        tag->words.append(new teWord{word});
    return tag;
}

/**
 * @brief True when `specific` names the same garment as `general`, only made more
 *        precise: "suit jacket" IS a jacket, "padded suit jacket" is a suit jacket.
 *
 * The type list spells the hierarchy by putting words in front of the base name,
 * so the relation is simply "one spelling ends with the other, on a word
 * boundary" - the base is a suffix, the subtype the longer spelling.
 *
 * Siblings are *not* related: "bomber jacket" and "suit jacket" are two different
 * garments, even though both end with the word "jacket". That is why this compares
 * spellings instead of head nouns - comparing head nouns ("jacket" == "jacket")
 * would merge a bomber into a suit jacket.
 */
inline bool clothesTypeIsA(const QString& specific,const QString& general){
    if(specific.isEmpty()||general.isEmpty()||specific==general)
        return false;
    // Singular/plural of the *base* word name the same strap type. Concrete
    // variants (thigh strap, garter straps, ...) remain their own menu types.
    if(general==qsl("strap")&&specific==qsl("straps"))
        return true;
    if(general==qsl("thighhighs")&&specific==qsl("thighhigh"))
        return true;
    return specific.endsWith(QLatin1Char(' ')+general);
}

/// True when the two type words mean the same garment, i.e. may not both exist in
/// one tag list. A generic word matches every specific word of its family.
inline bool sameClothesType(const QString& a,const QString& b){
    if(a==b)
        return true;
    if(clothesTypeIsA(a,b)||clothesTypeIsA(b,a))
        return true;
    if(isGenericGarmentWord(a)&&genericGarmentAccepts(a,b))
        return true;
    if(isGenericGarmentWord(b)&&genericGarmentAccepts(b,a))
        return true;
    for(auto it=genericClothesTypes.constBegin();it!=genericClothesTypes.constEnd();++it){
        if(it.key()==a&&it.value().contains(b))
            return true;
        if(it.key()==b&&it.value().contains(a))
            return true;
    }
    return false;
}

/// True when `type` is one of the generic words (which never survive a merge).
inline bool isGenericClothesType(const QString& type){
    return genericClothesTypes.contains(type)||isGenericGarmentWord(type);
}
inline std::multimap<QString, QString> prefix_back{
    {qsl("dress"),qsl("wedding")},
    {qsl("waist"),qsl("apron")},
    {qsl("bikini"),qsl("one-piece")},
    {qsl("swimsuit"),qsl("one-piece")},
    {qsl(""),qsl("fishnet")},
    {qsl(""),qsl("sleeveless")},
    { qsl("dress"),qsl("china") },
    // trims that read as "<type> with <trim>", i.e. they follow the type in the
    // canonical order (§2.15)
    {qsl(""),qsl("fur trim")},
    {qsl(""),qsl("ribbon trim")},
    {qsl(""),qsl("gold trim")},
    {qsl(""),qsl("lace trim")},
    {qsl(""),qsl("white trim")},
    {qsl(""),qsl("silver trim")},
    {qsl(""),qsl("flower trim")}
};
inline std::multimap<QString, QString> prefix_front{
    {qsl(""),qsl("torn")},
    {qsl(""),qsl("plaid")},
    {qsl(""),qsl("polka dot")},
    {qsl(""),qsl("detached")},
    {qsl(""),qsl("unworn")},
    {qsl(""),qsl("short")},
    {qsl(""),qsl("long")},
    {qsl(""),qsl("frilled")},
    // "cropped jacket" is a jacket with a modifier: `cropped` never was a garment
    // type of its own (a cropped jacket still IS a jacket, and a tag list may hold
    // only one of each garment).
    {qsl(""),qsl("cropped")},
    {qsl(""),qsl("layered")},
    // garment details that stand in front of the type (§2.15)
    // "off-shoulder dress" is hyphenated as a modifier; on its own the tag is
    // the two words "off shoulder" (see clothesStandaloneModifierForms).
    {qsl(""),qsl("off-shoulder")},
    {qsl(""),qsl("naked")},
    {qsl(""),qsl("open")},
    {qsl(""),qsl("wet")},
    {qsl(""),qsl("see-through")},
    {qsl(""),qsl("backless")},
    {qsl(""),qsl("crotchless")},
    {qsl(""),qsl("revealing")},
    {qsl(""),qsl("fur-trimmed")},
    {qsl(""),qsl("lace-trimmed")},
    {qsl(""),qsl("ribbon-trimmed")},
    {qsl(""),qsl("gold-trimmed")},
    {qsl(""),qsl("double-breasted")},
    {qsl(""),qsl("criss-cross straps")},
    {qsl(""),qsl("frills")},
    {qsl(""),qsl("gathers")},
    {qsl(""),qsl("buttons")},
    {qsl(""),qsl("tassel")},
    {qsl(""),qsl("o-ring")},
    {qsl(""),qsl("buckle")},
    {qsl(""),qsl("zipper")},
    {qsl(""),qsl("dress flower")},
    {qsl(""),qsl("chinese knot")},
    {qsl(""),qsl("pentacle")},
    {qsl(""),qsl("medallion")}
};
/// Groups of words that may not appear together in one clothes tag.
inline QVector<QSet<QString>> exclusiveModifierGroups{

};

/// Prepositions that turn a tag into an interaction ("reaching through
/// panties", "hand in panties") instead of a piece of clothing.
///
/// This is deliberately a *small* list: it is the exclusion dictionary asked
/// for, and a word such as "with" is missing on purpose so that legitimate
/// garment tags ("dress with bow") keep working.

/// True when a word before the trailing type word is a preposition, i.e. the
/// tag describes what someone does with a garment rather than the garment.
inline bool looksLikeActionPhrase(const teTag& tag){
    const int last = tag.words.size()-1;
    for(int i=0;i<last;++i)
        if(preposwords.contains(tag.words[i]->text))
            return true;
    return false;
}

/**
 * @brief Which part of a clothes tag a word is.
 *
 * The clothes editor spends most of its logic on this classification: a tag is
 * "colours + front adjectives + adjectives + type", and the canonical order of
 * those parts is what the editor rewrites a tag into.
 */
enum class ClothesRole { Colour, FrontAdjective, Adjective, BackAdjective, Type };

/**
 * @brief True when `adj` is listed for `type` (or for every type) in `map`.
 *
 * Pure lookup; the maps are prefix_front / prefix_back below.
 */
inline bool findInPrefixMap(const std::multimap<QString,QString>& map,
                            const QString& type,const QString& adj){
    auto range = map.equal_range(type);
    for(auto it=range.first;it!=range.second;++it)
        if(adj==it->second)
            return true;
    auto general = map.equal_range(qsl(""));
    for(auto it=general.first;it!=general.second;++it)
        if(adj==it->second)
            return true;
    return false;
}

/**
 * @brief The role of word `index` of a clothes tag.
 *
 * This is the per word form: readCore() walks a tag word by word and calls this,
 * so nothing is allocated on that path. classifyClothesWords() is the whole tag
 * form used by the regression harness.
 *
 * Both prefix_front and prefix_back are honoured, so back adjectives such as
 * "wedding" or "one-piece" are recognised and a tag like "wedding lace dress"
 * is sorted to "lace wedding dress".
 */
inline ClothesRole clothesRoleAt(const teTag& tag,int index,const QString& type,
                                 const QPair<int,int>& colorSlot){
    if(index>=colorSlot.first&&index<colorSlot.first+colorSlot.second)
        return ClothesRole::Colour;
    if(index>=0&&index<tag.words.size()){
        const QString& text = tag.words[index]->text;
        if(findInPrefixMap(prefix_front,type,text))
            return ClothesRole::FrontAdjective;
        if(findInPrefixMap(prefix_back,type,text))
            return ClothesRole::BackAdjective;
    }
    return ClothesRole::Adjective;
}

/**
 * @brief The role of every word of `tag`, in tag order (last one is the type).
 *
 * Pure: it reads the tag and the prefix tables and nothing else, so every
 * clothes rule can be checked directly by the regression harness.
 */
inline QVector<ClothesRole> classifyClothesWords(const teTag& tag){
    QVector<ClothesRole> roles;
    if(tag.words.isEmpty())
        return roles;
    roles.reserve(tag.words.size());
    const QString type = tag.words.back()->text;
    const auto colorSlot = is_color(tag);
    const int count = tag.words.size()-1;
    for(int i=0;i<count;++i)
        roles.push_back(clothesRoleAt(tag,i,type,colorSlot));
    roles.push_back(ClothesRole::Type);
    return roles;
}

/**
 * @brief A clothes tag split into the parts the editor reasons about.
 *
 * "colours + front adjectives + adjectives + back adjectives + type" is the
 * canonical order a clothes tag is rewritten into, and every question the editor
 * asks about a tag (may these two merge, what would the merged text be) is
 * answered from this - computed on demand instead of kept in a per-tag object
 * that had to be deleted at exactly the right moment.
 */
struct ClothesParts {
    QStringList colors;
    QStringList front;
    QStringList adjectives;
    QStringList back;
    QString type;
};

/**
 * @brief The garment type a tag ends with, as one unit.
 *
 * A type may be more than one word ("fingerless gloves", "school uniform",
 * "pleated skirt"). The add widget stores it as a single word, but a hand-typed
 * or hand-merged tag can spell it as two - and then the *longest* registered
 * suffix is the type. Reading only the last word made `fingerless` an adjective,
 * so adding a modifier put it between the two words ("fingerless fishnet
 * gloves") and the tag degraded to a plain `gloves`: the button that wrote it no
 * longer claimed it and the type could not be edited as one thing any more.
 */
inline QString clothesTypeSuffix(const teTag& tag)
{
    if (tag.words.isEmpty())
        return QString();
    const QString text = static_cast<QString>(tag);
    // A suffix match on a space boundary always ends with the candidate's own
    // last token, so only the bucket for the tag's last token can match. The
    // bucket is sorted longest first: the first hit is the longest suffix.
    const QString lastToken = text.section(QLatin1Char(' '), -1);
    const auto& index = clothesTypeSuffixIndex();
    const auto it = index.constFind(lastToken);
    if (it != index.constEnd()) {
        for (const QString& candidate : it.value()) {
            if (candidate.size() > text.size())
                continue;
            if (candidate.size() == text.size()) {
                if (text == candidate)
                    return candidate;
                continue;
            }
            const int start = int(text.size() - candidate.size());
            if (start > 0 && text.at(start - 1) == QLatin1Char(' ')
                && text.endsWith(candidate))
                return candidate;
        }
    }
    return tag.words.back()->text;
}

/**
 * @brief Splits `tag` into its parts. Pure: it reads the tag and the tables.
 *
 * The per-word rule is clothesRoleAt(), so this is the whole-tag form of the
 * classification the control makes while it walks the words.
 */
/** @brief Word sequences that are one token of a clothes tag.
 *
 * "pom pom" is the pom-pom and "side slit" is one cut; read as two words the
 * canonical rewrite (which drops a word already present) turns "pom pom hair
 * ornament" into "pom hair ornament". */
inline QStringList clothesFusedWords(const QStringList& words)
{
    // Each token is the *word sequence* it is made of; the fused word is built
    // with teTag's spacing rule (no space inside parentheses).
    static const QVector<QStringList> tokens{
        {qsl("pom"), qsl("pom"), qsl("("), qsl("clothes"), qsl(")")},
        {qsl("pom"), qsl("pom")},
        {qsl("side"), qsl("slit")},
        {qsl("polka"), qsl("dot")}
    };
    QStringList out;
    out.reserve(words.size());
    for (int i = 0; i < words.size(); ) {
        bool merged = false;
        for (const QStringList& token : tokens) {
            if (i + token.size() > words.size())
                continue;
            bool match = true;
            for (int k = 0; k < token.size(); ++k) {
                if (words[i + k].compare(token[k], Qt::CaseInsensitive) != 0) {
                    match = false;
                    break;
                }
            }
            if (!match)
                continue;
            QString fused;
            for (int k = 0; k < token.size(); ++k) {
                if (k > 0 && token[k] != qsl(")") && token[k - 1] != qsl("("))
                    fused += QLatin1Char(' ');
                fused += words[i + k];
            }
            out.append(fused);
            i += token.size();
            merged = true;
            break;
        }
        if (!merged) {
            out.append(words[i]);
            ++i;
        }
    }
    return out;
}

inline ClothesParts clothesParse(const teTag& tag)
{
    // Fusing only matters for "pom pom", "side slit" and "polka dot". Most tags
    // contain none of those stems, and this runs many times per clothes tag
    // while a picture is read; scan for the stems instead of copying every
    // word list.
    bool needsFuse=false;
    for(teWord* word : tag.words){
        if(!word)
            continue;
        const QString& text=word->text;
        if(text.compare(qsl("pom"),Qt::CaseInsensitive)==0
           ||text.compare(qsl("side"),Qt::CaseInsensitive)==0
           ||text.compare(qsl("polka"),Qt::CaseInsensitive)==0){
            needsFuse=true;
            break;
        }
    }
    if(needsFuse){
        QStringList raw;
        raw.reserve(tag.words.size());
        for (teWord* word : tag.words)
            raw.append(word->text);
        const QStringList fused = clothesFusedWords(raw);
        if (fused != raw) {
            teTag copy = tag;
            for (teWord* word : copy.words)
                delete word;
            copy.words.clear();
            for (const QString& text : fused)
                copy.words.append(new teWord{text});
            return clothesParse(copy);
        }
    }
    ClothesParts parts;
    if (tag.words.isEmpty())
        return parts;
    parts.type = clothesTypeSuffix(tag);
    // How many *words* of this tag spell the type. Both spellings exist - one
    // word (`crop top`, see clothesTypeWords) or one word per part (`sailor
    // collar`, and every hand-typed tag) - and counting the parts of the spelling
    // instead of the words of the tag made the adjective count 2-2 = 0 for
    // `red crop top`, which dropped the colour from the canonical words.
    int typeWordCount = 0;
    if (!parts.type.contains(QLatin1Char(' '))) {
        // The type is a single word, so it is exactly the tag's last word.
        typeWordCount = 1;
    }else{
        QString joined;
        for (int i = tag.words.size() - 1; i >= 0; --i) {
            joined = joined.isEmpty() ? tag.words[i]->text
                                      : tag.words[i]->text + QLatin1Char(' ') + joined;
            ++typeWordCount;
            if (joined == parts.type)
                break;
            if (!parts.type.endsWith(joined)) {
                typeWordCount = 0;          // the type is not a suffix of this tag
                break;
            }
        }
        if (typeWordCount <= 0)
            typeWordCount = qMin(parts.type.split(QLatin1Char(' '), Qt::SkipEmptyParts).size(),
                                 int(tag.words.size()));
    }
    const int adjectiveCount = qMax(0, tag.words.size() - typeWordCount);
    const auto colorSlot = is_color(tag);
    for (int i = 0; i < adjectiveCount; ++i) {
        const QString& text = tag.words[i]->text;
        QStringList* bucket = nullptr;
        switch (clothesRoleAt(tag, i, parts.type, colorSlot)) {
        case ClothesRole::Colour:         bucket = &parts.colors;     break;
        case ClothesRole::FrontAdjective: bucket = &parts.front;      break;
        case ClothesRole::BackAdjective:  bucket = &parts.back;       break;
        case ClothesRole::Adjective:
        case ClothesRole::Type:           bucket = &parts.adjectives; break;
        }
        // The colour bucket is one phrase: repeated colours and their
        // connectors ("pink to aqua to pink gradient") are significant and must
        // not be deduplicated like the modifier buckets.
        if (bucket && (bucket == &parts.colors || !bucket->contains(text)))
            bucket->append(text);
    }
    return parts;
}

/// The words of `parts` in canonical order, each word only once.
inline QStringList clothesCanonicalWords(const ClothesParts& parts)
{
    QStringList words;
    words.reserve(parts.colors.size()+parts.front.size()
                  +parts.adjectives.size()+parts.back.size()+1);
    // The colour phrase is one run: repeated colours and connectors belong to
    // it ("pink to aqua to pink gradient"), so it is appended verbatim instead
    // of being deduplicated like the modifiers.
    for (const QString& text : parts.colors)
        words.append(text);
    for (const QStringList* bucket : {&parts.front,&parts.adjectives,&parts.back})
        for (const QString& text : *bucket)
            if (!words.contains(text))
                words.append(text);
    // The type words are part of the same tag: a merged type whose words
    // overlap the modifier buckets ("puffy sleeves" type + a "puffy" front
    // adjective) must not come out as "puffy puffy sleeves".
    for (const QString& text : clothesTypeWords(parts.type))
        if (!words.contains(text))
            words.append(text);
    return words;
}

inline bool clothesStandaloneModifierMatch(const ClothesParts& target,const teTag& incoming);

/**
 * @brief True when `incoming` may be merged into a tag that looks like `target`.
 *
 * The garment has to be the same (sameClothesType handles the generic words) and
 * the colours have to agree: "red dress" and "blue dress" stay apart, "red
 * dress" and "red torn dress" merge. Pure, so the merge rules can be checked
 * directly by tests.
 */
inline bool clothesMergeable(const ClothesParts& target,const teTag& incoming)
{
    if(target.type.isEmpty()||incoming.words.isEmpty())
        return false;
    if(!sameClothesType(clothesTypeSuffix(incoming),target.type)
       && !clothesStandaloneModifierMatch(target,incoming))
        return false;
    const auto [colorpos,colorcount] = is_color(incoming);
    if(colorcount>0&&!target.colors.isEmpty()){
        if(colorcount!=target.colors.size())
            return false;
        for(int i=0;i<colorcount;++i)
            if(incoming.words[i+colorpos]->text!=target.colors[i])
                return false;
    }
    return true;
}

inline bool clothesTagContains(const teTag& container,const teTag& contained);

/**
 * @brief May `incoming` be written into `target` (type/colour part only)?
 *
 * Complete inclusion precedes type determination: when every word in one tag is in another, merging only deletes the duplicates
 * One line. "white one-piece school swimsuit" (parsed out school swimsuit) and
 * "one-piece swimsuit" is a sibling type. If you look at the type alone, you will reject it, but the former completely includes the latter, so merge
 * The next word is no more and no less. This way you don’t need to ask how many colors/modifiers there are. Pure.
 */
inline bool clothesTypesCompatible(const teTag& target,const teTag& incoming)
{
    if(clothesTagContains(target,incoming)||clothesTagContains(incoming,target))
        return true;
    return clothesMergeable(clothesParse(target),incoming);
}

/// Convenience for a target known only by its garment word and its colours.
inline bool clothesMergeable(const QString& type,const QStringList& colors,const teTag& incoming)
{
    ClothesParts target;
    target.type = type;
    target.colors = colors;
    return clothesMergeable(target,incoming);
}

/**
 * @brief Standalone modifier tags and the word they spell on a garment.
 *
 * The add widget's modifier column writes `fishnets` / `frills` / `ribbon trim`
 * when no type is chosen and `fishnet ...` / `frilled ...` / `ribbon-trimmed ...`
 * once one is. They are the same fact about the garment, so a tag list carrying
 * both should keep the concrete garment spelling and drop the standalone one.
 * Level 2 auto-merge uses this bridge; being implied by the surviving tag also
 * makes it safe in a multi-person picture.
 */
inline const QHash<QString,QString>& clothesStandaloneModifierWords()
{
    static const QHash<QString,QString> forms{
        {qsl("fishnets"),qsl("fishnet")},
        {qsl("frills"),qsl("frilled")},
        {qsl("fur trim"),qsl("fur-trimmed")},
        {qsl("lace trim"),qsl("lace-trimmed")},
        {qsl("ribbon trim"),qsl("ribbon-trimmed")},
        {qsl("gold trim"),qsl("gold-trimmed")},
        {qsl("off shoulder"),qsl("off-shoulder")},
        {qsl("polka dot"),qsl("polka dot")},
    };
    return forms;
}

inline bool clothesModifierColorsCompatible(const QStringList& a,const QStringList& b)
{
    return a.isEmpty()||b.isEmpty()||a==b;
}

/// The modifier word a standalone modifier tag contributes to a garment, or an
/// empty string when the tag is not a standalone modifier.
///
/// Every value of clothesStandaloneModifierForms() is what the modifier column
/// writes when no garment is chosen: `sleeveless`, `frills`, `fur trim`,
/// `side slit`, `fishnets`, `torn clothes`, `off shoulder`, `polka dot`, ...
/// The matching key is the word the same modifier has on a garment:
/// `white dress` + `frills` -> `white frilled dress`, `white dress` +
/// `fur trim` -> `white fur-trimmed dress`. Colours written in front of the
/// standalone tag ("black frills") are ignored here; the composition checks
/// them separately against the garment's colours.
inline QString clothesStandaloneModifierSpelling(const ClothesParts& parts)
{
    if(parts.type.isEmpty())
        return QString();
    QStringList words;
    for(const QStringList* bucket : {&parts.front,&parts.adjectives,&parts.back})
        for(const QString& text : *bucket)
            words.append(text);
    for(const QString& text : clothesTypeWords(parts.type))
        words.append(text);
    const QString form=words.join(QLatin1Char(' '));
    if(form.isEmpty())
        return QString();
    const auto& forms=clothesStandaloneModifierForms();
    for(auto it=forms.constBegin();it!=forms.constEnd();++it)
        if(it.value()==form)
            return it.key();
    // `striped` / `gradient` are also tags of their own (the colour-queue head
    // words), while their free-standing form is "striped clothes" / "gradient
    // clothes". On a garment their modifier word is the bare word.
    const QString clothesForm=form+qsl(" clothes");
    const QString outfitForm=form+qsl(" outfit");
    for(auto it=forms.constBegin();it!=forms.constEnd();++it)
        if(it.key()==form&&(it.value()==clothesForm||it.value()==outfitForm))
            return it.key();
    return QString();
}

inline QString clothesStandaloneModifierSpelling(const QString& type)
{
    if(type.isEmpty())
        return QString();
    return clothesStandaloneModifierSpelling(clothesParse(teTag(type)));
}

/// Puts `word` in the bucket prefix_front / prefix_back assigns it to (the
/// general adjective bucket when neither map knows it), so the canonical order
/// of the composed tag stays `colours front adjectives back type`.
inline void clothesComposeModifierWord(ClothesParts& parts,const QString& word)
{
    if(word.isEmpty())
        return;
    if(findInPrefixMap(prefix_front,parts.type,word))
        parts.front.append(word);
    else if(findInPrefixMap(prefix_back,parts.type,word))
        parts.back.append(word);
    else
        parts.adjectives.append(word);
}

/**
 * @brief True when a manual merge composes a standalone modifier tag into a
 *        garment ("black dress" + "sleeveless" -> "black sleeveless dress").
 *
 * Exactly one side has to be the modifier tag and the other side a garment
 * (not a generic garment word and not another modifier). Colours written on
 * the modifier tag, when any, must agree with the garment's.
 */
inline bool clothesStandaloneModifierCompose(const ClothesParts& target,const teTag& incoming)
{
    if(target.type.isEmpty()||incoming.words.isEmpty())
        return false;
    const ClothesParts in=clothesParse(incoming);
    const QString targetModifier=clothesStandaloneModifierSpelling(target);
    const QString incomingModifier=clothesStandaloneModifierSpelling(in);
    if(targetModifier.isEmpty()==incomingModifier.isEmpty())
        return false;
    const ClothesParts& garment=targetModifier.isEmpty()?target:in;
    if(garment.type.isEmpty()||isGenericClothesType(garment.type))
        return false;
    const QStringList& modifierColors=targetModifier.isEmpty()?in.colors:target.colors;
    return clothesModifierColorsCompatible(garment.colors,modifierColors);
}

/** One side is the standalone tag, the other spells its modifier on a garment. */
inline bool clothesStandaloneModifierMatch(const ClothesParts& target,const teTag& incoming)
{
    if(target.type.isEmpty()||incoming.words.isEmpty())
        return false;
    const auto& forms=clothesStandaloneModifierWords();
    const QString incomingType=clothesTypeSuffix(incoming);
    const ClothesParts in=clothesParse(incoming);
    if(forms.contains(target.type)){
        if(forms.contains(incomingType))
            return false;
        const QString modifier=forms.value(target.type);
        bool usesModifier=in.type.startsWith(modifier+QLatin1Char(' '))
                          ||in.front.contains(modifier)
                          ||in.adjectives.contains(modifier)
                          ||in.back.contains(modifier);
        if(!usesModifier){
            for(const teWord* word:incoming.words)
                if(word&&word->text==modifier){
                    usesModifier=true;
                    break;
                }
        }
        return usesModifier&&clothesModifierColorsCompatible(target.colors,in.colors);
    }
    if(forms.contains(incomingType)){
        if(forms.contains(target.type))
            return false;
        const QString modifier=forms.value(incomingType);
        const QStringList targetWords=clothesCanonicalWords(target);
        return targetWords.contains(modifier)
               &&clothesModifierColorsCompatible(target.colors,in.colors);
    }
    return false;
}

inline bool clothesStandaloneModifierBridge(const teTag& a,const teTag& b)
{
    return clothesStandaloneModifierMatch(clothesParse(a),b)
           ||clothesStandaloneModifierMatch(clothesParse(b),a);
}

/**
 * @brief The words of a tag that has absorbed `incoming`.
 *
 * The absorbing tag keeps its garment and its colours; the incoming tag
 * contributes its adjectives, and a generic garment word ("underwear",
 * "footwear") gives way to the specific spelling the incoming tag has
 * ("panties", "boots"). Pure, so what a merge produces can be checked without
 * opening the window.
 */
inline QStringList clothesMergedWords(const ClothesParts& target,const teTag& incoming)
{
    // `fishnets` + `fishnet pantyhose` / `fishnet dress` (and `frills` +
    // `frilled ...`): when the standalone tag was linked first it must not
    // survive as the type. The concrete garment is the surviving spelling, so
    // start from its parts and only carry over the standalone tag's descriptors.
    const auto& standaloneForms=clothesStandaloneModifierWords();
    const QString incomingType=incoming.words.isEmpty()?QString():clothesTypeSuffix(incoming);
    const ClothesParts in=clothesParse(incoming);
    // A standalone modifier tag composes into the garment it is merged with:
    // `black dress` + `sleeveless` -> `black sleeveless dress`, whichever side
    // the user picked first.
    const QString incomingModifier=clothesStandaloneModifierSpelling(in);
    const QString targetModifier=clothesStandaloneModifierSpelling(target);
    if(!incomingModifier.isEmpty()&&targetModifier.isEmpty()&&!target.type.isEmpty()){
        ClothesParts composed=target;
        if(composed.colors.isEmpty())
            composed.colors=in.colors;
        clothesComposeModifierWord(composed,incomingModifier);
        return clothesCanonicalWords(composed);
    }
    if(!targetModifier.isEmpty()&&incomingModifier.isEmpty()&&!incoming.words.isEmpty()){
        ClothesParts composed=in;
        if(composed.colors.isEmpty())
            composed.colors=target.colors;
        clothesComposeModifierWord(composed,targetModifier);
        return clothesCanonicalWords(composed);
    }
    if(standaloneForms.contains(target.type)&&!standaloneForms.contains(incomingType)
       &&clothesStandaloneModifierMatch(target,incoming)){
        ClothesParts modified=clothesParse(incoming);
        if(modified.colors.isEmpty())
            modified.colors=target.colors;
        modified.front+=target.front;
        modified.adjectives+=target.adjectives;
        modified.back+=target.back;
        return clothesCanonicalWords(modified);
    }
    ClothesParts merged = target;
    if(!incoming.words.isEmpty()){
        const QString incomingType = clothesTypeSuffix(incoming);
        if(isGenericClothesType(merged.type)&&!isGenericClothesType(incomingType))
            merged.type = incomingType;
    }
    if(merged.colors.isEmpty())
        merged.colors = in.colors;
    // "animal ears" is a generic name for various "<animal> ears": which side of the specific animal wins, regardless of
    // The common name is written in target or incoming - "fake animal ears" + "bear ears" should
    // Got "fake bear ears", not "fake bear animal ears".
    // Unregistered animals (bear) will be parsed into adjectives `bear` + basic type `ears`; the adjective
    // It is actually part of the type and needs to be incorporated into the type (remove the duplicate bear in the canonical stage).
    auto earsAnimal=[](const ClothesParts& parts)->QString{
        if(parts.type==qsl("ears")&&!parts.adjectives.isEmpty())
            return parts.adjectives.last();
        return QString();
    };
    if(merged.type==qsl("animal ears")&&in.type!=qsl("animal ears")){
        const QString animal=in.type==qsl("ears")?earsAnimal(in):QString();
        if(!animal.isEmpty())
            merged.type=animal+qsl(" ears");
        else if(!in.type.isEmpty()&&in.type.endsWith(qsl(" ears")))
            merged.type=in.type;                 // registered type: cat ears, ...
    }else if(in.type==qsl("animal ears")&&merged.type!=qsl("animal ears")){
        if(merged.type==qsl("ears")){
            const QString animal=earsAnimal(merged);
            if(!animal.isEmpty()){
                merged.type=animal+qsl(" ears");
                merged.adjectives.removeAll(animal);
            }
        }
        // Registered specific types (cat ears, etc.) are already exact spellings and remain unchanged.
    }else if(!in.type.isEmpty()&&in.type.endsWith(QLatin1Char(' ')+merged.type)){
        // The more specific spelling wins ("cropped jacket" over "jacket"), or
        // the modifier only existed as part of the type and would be dropped by
        // the merge ("white jacket" + "cropped jacket" must give "white cropped
        // jacket").
        merged.type=in.type;
    }
    merged.front += in.front;
    merged.adjectives += in.adjectives;
    merged.back += in.back;
    return clothesCanonicalWords(merged);
}


/**
 * @brief Writes `words` into `tag`, reusing the word objects that survive.
 *
 * Words are matched by text and moved, so a widget showing one keeps its
 * connection; a word that is no longer part of the tag is deleted (after the
 * widgets have let go of it) and a new text gets a new word object. `widget` is
 * the tag's widget, or nullptr when the control does not show one. The change is
 * announced once - edited_with_layout() - which is what makes every list showing
 * the tag reload its text.
 */
inline void clothesApplyWords(std::shared_ptr<teTag> tag,const QStringList& words,
                              teTagWidgetBase* widget)
{
    if(!tag)
        return;
    QMultiHash<QString,teWord*> available;
    for(teWord* word : tag->words)
        if(word)
            available.insert(word->text,word);
    QVector<teWord*> next;
    next.reserve(words.size());
    for(const QString& text : words){
        auto it = available.find(text);
        if(it==available.end())
            next.append(new teWord{text});
        else{
            next.append(*it);
            available.erase(it);
        }
    }
    const bool hasWidget = widget!=nullptr;
    if(hasWidget)
        widget->disconnectWord();
    tag->words.clear();
    for(teWord* leftover : available){      // duplicates the canonical list dropped
        if(hasWidget)
            widget->forgetWord(leftover);
        delete leftover;
    }
    int pos = -1;
    for(teWord* word : next){
        if(hasWidget)
            widget->insertWord(++pos,word,true,false);
        else
            tag->words.append(word);
    }
    tag->edited_with_layout();
}

/**
 * @brief Words for "not wearing": no / without / unworn.
 *
 * Only such words are prohibited from merging: "no shoes" + "white shoes" will result in self-contradiction
 * "white no shoes"。
 *
 * **Words that describe how to wear this piece of clothing** (torn, naked, open, see-through, backless,
 * crotchless, wet, revealing) do not belong to this category: they are a description of the garment,
 * Like colors and vocabulary modifiers, they can be combined - "naked apron" + "white frilled apron"
 * Get "white frilled naked apron".
 */
inline const QSet<QString>& clothesNegationWords(){
    static const QSet<QString> words{qsl("no"),qsl("without"),qsl("unworn")};
    return words;
}

/**
 * @brief tag ends with a clothing type but is not controlled by clothing controls at all.
 *
 * `anal tail` is the thing in the menu of Objects (a tail-shaped toy), but the end of it happens to be
 * Accessory type `tail`, just press the suffix to determine it will be claimed by the clothing control, and the Objects button will never light up.
 * Listing these "name collisions" one by one is safer than asking `tail` to guess the part of speech.
 */
inline bool clothesIsFalseFriend(const teTag& tag)
{
    static const QSet<QString> set{qsl("anal tail")};
    return set.contains(static_cast<QString>(tag));
}

/// Is there any word "not wearing" in this tag (see clothesNegationWords). Pure.
inline bool clothesHasNegation(const teTag& tag){
    for(const teWord* word : tag.words)
        if(word&&clothesNegationWords().contains(word->text))
            return true;
    return false;
}

/**
 * @brief A piece of clothing tag What can it provide to the question "Is this the same piece of clothing?"
 *
 * bare only said the type of clothing ("jacket") - it didn't say which one, so whoever brought the description will follow.
 * descriptive only has the color and the modifiers listed for this type of clothing in the vocabulary (prefix_front/prefix_back,
 * For example "cropped", "frilled", "long")
 * hasModifier has such modifiers
 * hasColour with color ("white jacket", including "jacket white" written after the type)
 *
 * "white abc jacket" of descriptive is false:`abc` not in the vocabulary, it may be in the naming
 * **Another** dress, not a description of this dress. Pure.
 */
struct ClothesDescription {
    bool bare = false;
    bool descriptive = false;
    bool hasModifier = false;
    bool hasColour = false;
};

inline ClothesDescription clothesDescribe(const teTag& tag)
{
    ClothesDescription description;
    if(tag.words.isEmpty())
        return description;
    const ClothesParts parts=clothesParse(tag);
    if(parts.type.isEmpty())
        return description;
    description.hasModifier=!parts.front.isEmpty()||!parts.back.isEmpty();
    description.hasColour=!parts.colors.isEmpty();
    bool unknownWord=false;
    for(const QString& word:parts.adjectives){
        if(is_color(word))              // The color written in the adjectives bucket ("jacket white")
            description.hasColour=true;
        else
            unknownWord=true;
    }
    description.descriptive=!unknownWord;
    description.bare=!unknownWord&&!description.hasModifier&&!description.hasColour;
    return description;
}

/// This tag has nothing but clothing type ("jacket"). Pure.
inline bool clothesTagIsBare(const teTag& tag)
{
    return clothesDescribe(tag).bare;
}

/**
 * @brief A generic garment word carrying modifiers ("plaid clothes",
 *        "asymmetrical legwear").
 */
inline bool clothesIsModifiedGeneric(const teTag& tag)
{
    const QString type=clothesTypeSuffix(tag);
    if(!isGenericGarmentWord(type))
        return false;
    const ClothesParts parts=clothesParse(tag);
    return !(parts.colors.isEmpty()&&parts.front.isEmpty()
             &&parts.adjectives.isEmpty()&&parts.back.isEmpty());
}

/**
 * @brief A modified generic of the families only auto-merged at level 3.
 *
 * "asymmetrical legwear" + "white thighhighs" invents "white asymmetrical
 * thighhighs", which is only allowed at level 3 (or manually). "plaid clothes"
 * is different: it merges from level 1 on, and only with a garment that
 * already carries the modifier (see clothesGenericClothesAccepts()).
 */
inline bool clothesIsLevel3Generic(const teTag& tag)
{
    const QString type=clothesTypeSuffix(tag);
    if(type!=qsl("headwear")&&type!=qsl("footwear")&&type!=qsl("legwear"))
        return false;
    return clothesIsModifiedGeneric(tag);
}

/// Modifier words of a "<modifier> clothes" tag (everything except the type).
inline QStringList clothesGenericClothesModifiers(const teTag& tag)
{
    const ClothesParts parts=clothesParse(tag);
    QStringList words;
    for(const QStringList* bucket : {&parts.colors,&parts.front,&parts.adjectives,&parts.back})
        for(const QString& word : *bucket)
            if(!words.contains(word))
                words.append(word);
    return words;
}

/**
 * @brief May `genericClothes` ("plaid clothes") merge into `garment`?
 *
 * Level 1 rule: only a garment that already contains the modifier ("plaid
 * clothes" + "plaid skirt" -> "plaid skirt"). A plain "white skirt" does not
 * carry `plaid`, so the two stay apart at every level.
 */
inline bool clothesGenericClothesAccepts(const teTag& genericClothes,const teTag& garment)
{
    if(clothesTypeSuffix(genericClothes)!=qsl("clothes")
       ||clothesTypeSuffix(garment)==qsl("clothes"))
        return false;
    const QStringList modifiers=clothesGenericClothesModifiers(genericClothes);
    if(modifiers.isEmpty())
        return false;
    const QStringList garmentWords=clothesCanonicalWords(clothesParse(garment));
    for(const QString& word : modifiers)
        if(!garmentWords.contains(word))
            return false;
    return true;
}

/// True when the pair is a "<modifier> clothes" tag and a garment carrying
/// the same modifier. Such a merge only drops the generic word, so it is safe
/// in multi-person pictures too (like complete inclusion).
inline bool clothesGenericClothesMatch(const teTag& a,const teTag& b)
{
    return clothesGenericClothesAccepts(a,b)||clothesGenericClothesAccepts(b,a);
}

/**
 * @brief Level 1 rule: the merged tag must be one of the two existing tags.
 *
 * Level 1 only lets Danbooru-inferable merges through: "skirt" gives way to
 * "pleated skirt", "white skirt" absorbs "skirt", but "white skirt" and
 * "pleated skirt" stay apart because "white pleated skirt" is not a Danbooru
 * standard tag. That is exactly "the merge result spells one of the inputs",
 * so the surviving tag is a real tag and the absorbed one is implied by it.
 * Pure, so the rule can be asserted without opening a window.
 */
inline bool clothesLevel1MergeSafe(const teTag& target,const teTag& incoming,
                                   const QStringList& mergedWords)
{
    const QString merged=mergedWords.join(QLatin1Char(' '));
    const QString targetText=clothesCanonicalWords(clothesParse(target)).join(QLatin1Char(' '));
    const QString incomingText=clothesCanonicalWords(clothesParse(incoming)).join(QLatin1Char(' '));
    return merged==targetText||merged==incomingText;
}

/**
 * @brief True when `tag` names a hair ornament ("hair ornament", "<kind> hair
 *        ornament", including the registered "tassel hair ornament").
 */
inline bool clothesIsHairOrnamentTag(const teTag& tag)
{
    if(tag.words.isEmpty())
        return false;
    const QString type=clothesTypeSuffix(tag);
    return type==qsl("hair ornament")||type.endsWith(qsl(" hair ornament"));
}

/// The words that name which hair ornament a tag is: every non-colour
/// modifier, plus the leading word of a compound type ("tassel" in
/// "tassel hair ornament"). A bare "hair ornament" (or a colour-only
/// "red hair ornament") has no kind.
inline QStringList clothesHairOrnamentKinds(const ClothesParts& parts)
{
    QStringList kinds;
    for(const QStringList* bucket : {&parts.front,&parts.adjectives,&parts.back})
        for(const QString& word : *bucket)
            if(!kinds.contains(word))
                kinds.append(word);
    if(parts.type.endsWith(qsl(" hair ornament"))){
        const QString head=parts.type.left(int(parts.type.size())-int(qsl(" hair ornament").size()));
        for(const QString& word : head.split(QLatin1Char(' '),Qt::SkipEmptyParts))
            if(!kinds.contains(word))
                kinds.append(word);
    }
    return kinds;
}

/**
 * @brief Level 1/2 rule: two different hair ornament kinds must not combine.
 *
 * "heart hair ornament" + "wing hair ornament" would invent the combined
 * "heart wing hair ornament", which names neither kind. What stays allowed:
 *   - a bare "hair ornament" with any kind ("hair ornament" + "heart hair
 *     ornament" is just the shorter tag repeating part of the longer one);
 *   - two spellings of the same kind, i.e. one kind set contains the other
 *     ("a hair ornament" + "a b hair ornament" -> "a b hair ornament").
 * Only when both sides carry a kind and neither is a subset of the other is
 * the pair blocked. Level 3 and manual merges are not subject to this rule.
 */
inline bool clothesHairOrnamentConflict(const teTag& a,const teTag& b)
{
    if(!clothesIsHairOrnamentTag(a)||!clothesIsHairOrnamentTag(b))
        return false;
    const QStringList aKinds=clothesHairOrnamentKinds(clothesParse(a));
    const QStringList bKinds=clothesHairOrnamentKinds(clothesParse(b));
    if(aKinds.isEmpty()||bKinds.isEmpty())
        return false;
    auto subset=[](const QStringList& part,const QStringList& whole){
        for(const QString& word:part)
            if(!whole.contains(word))
                return false;
        return true;
    };
    return !subset(aKinds,bKinds)&&!subset(bKinds,aKinds);
}

/// This tag only has type + color/vocabulary modifiers, no unclear words. Pure.
inline bool clothesTagIsDescriptive(const teTag& tag)
{
    return clothesDescribe(tag).descriptive;
}

/**
 * @brief Every word of `contained` is in `container` (calculated by weight).
 *
 * When one tag is completely included by another, the result of the merger is the longer one itself - the shorter one is originally
 * It only repeats part of it, and no words will be added or lost by removing this line. So this
 * Merging does not require asking how many colors/modifiers there are: ("white dress" was replaced by "white frilled dress"
 * Contains, "jacket" is contained by "white jacket").
 * Pure。
 */
inline bool clothesTagContains(const teTag& container,const teTag& contained)
{
    if(container.words.isEmpty()||contained.words.isEmpty())
        return false;
    if(contained.words.size()>container.words.size())
        return false;
    // Match each contained word to one distinct container word (multiplicity
    // matters for repeated adjectives). No QStringList copy per call.
    QVector<bool> used(container.words.size(),false);
    for(const teWord* word:contained.words){
        if(!word)
            return false;
        bool found=false;
        for(int i=0;i<container.words.size();++i){
            const teWord* candidate=container.words[i];
            if(!used[i]&&candidate&&candidate->text==word->text){
                used[i]=true;
                found=true;
                break;
            }
        }
        if(!found)
            return false;
    }
    return true;
}

/**
 * @brief In the multi-person picture, can `incoming` be automatically merged with this group of similar clothes?
 *
 * The criteria are calculated based on the whole group, not the two - "the same piece of clothing is mentioned twice" is the reason for merging:
 *
 * 1. The bare base tag ("jacket") will always participate in the merger: it does not say which one it is, and whoever has the prefix will follow;
 * 2. If there are unclear words in the group ("white abc jacket" `abc`) will not be merged: it may be in
 * No one should decide for the user to name another piece of clothing;
 * 3. The group is merged only if there is exactly one modifier tag + one color tag. two colors
 * ("white jacket" / "black jacket") or two modifiers ("cropped" / "frilled")
 * There is a high probability that it is two pieces of clothing for two people. Let the user use Tab / right-click to merge.
 *
 * "Completely included" does not follow these three rules, see clothesPairMergeAllowed().
 *
 * @param family Other members of the same family tag (excluding incoming, collected by the caller)
 * Pure, so this set of rules can be asserted in the regression.
 */
inline bool clothesGroupMergeAllowed(const QVector<const teTag*>& family,
                                     const teTag& incoming)
{
    const ClothesDescription in=clothesDescribe(incoming);
    if(!in.descriptive)
        return false;                   // I can’t tell clearly (or empty tag)
    if(in.bare)
        return true;                    // Bare base: always merge with prefixed
    int modifiers = in.hasModifier?1:0;
    int colours = in.hasColour?1:0;
    for(const teTag* tag:family){
        if(!tag)
            continue;
        // The words "not wearing" ("no jacket", "unworn panties") do not participate in clothing merging;
        // They should not serve as veto votes for other tag, so they are neither counted nor vetoed.
        if(clothesHasNegation(*tag))
            continue;
        const ClothesDescription other=clothesDescribe(*tag);
        if(!other.descriptive)
            return false;               // There is one item in the group that is unclear -> not guessing for the user
        if(other.bare)
            continue;                   // Bare foundation does not count for the "one color, one modification" quota
        if(other.hasModifier)
            ++modifiers;
        if(other.hasColour)
            ++colours;
    }
    return modifiers<=1&&colours<=1;
}

/**
 * @brief In the multiplayer picture, can the two tag be automatically merged?
 *
 * **Completely includes permanent merging**: When every word of one tag is in another one, the merge result is the longer one
 * itself - the short one just repeats part of it ("white dress" was replaced by "white frilled
 * dress" contains), removing this line neither adds too many words nor loses words, so there is no need to ask how many colors/modifiers there are,
 * It doesn't matter whether the extra word is in the vocabulary or not.
 *
 * When not included, ask the entire group (see clothesGroupMergeAllowed).
 * Pure。
 */
inline bool clothesPairMergeAllowed(const QVector<const teTag*>& family,
                                    const teTag& target,
                                    const teTag& incoming)
{
    if(clothesTagContains(target,incoming)||clothesTagContains(incoming,target))
        return true;
    // `fishnets` / `frills` are fully spelled again by the concrete garment
    // (`fishnet pantyhose`, `frilled dress`): the merge adds no new fact, so the
    // multi-person modifier/colour quota must not keep the duplicate alive.
    if(clothesStandaloneModifierBridge(target,incoming))
        return true;
    return clothesGroupMergeAllowed(family,incoming);
}

/**
 * @brief The clothes control.
 *
 * Parsing is a pure function of the tag (clothesParse), so the control stores
 * only the tags it links and recomputes on demand. filter() is a predicate;
 * merging is the explicit absorb() step in read()/onTagEdited().
 */
struct ClothesList : public teTagListControl {
    /// The tag this control is rewriting right now.
    ///
    /// Its own announcement must not send it through the merge/rewrite path
    /// again.
    std::shared_ptr<teTag> clothes_editing = nullptr;
    /**
     * @brief The linked clothes tags, in link order.
     *
     * When two tags could absorb a third one, the first one linked wins. Only
     * the order matters: the tags are owned by the tag list and the shared_ptrs
     * here are dropped in unlink(), exactly like linked_tags.
     */
    QVector<std::shared_ptr<teTag>> clothes_order;

    ClothesList(colorsWidget*in_onEdit_widget,TagListView*parentlist,QWidget*parent = nullptr,QString*styleSheet=nullptr)
        :teTagListControl(in_onEdit_widget,parentlist,parent,styleSheet,"clothes"){
        this->info=QStringLiteral("ClothesList");

    }

    /// This list provides the right click merge (Tab / Shift+M).
    bool manualMergeSupported() const override { return true; }

    /**
     * @brief Is this tag a garment? Pure.
     *
     * It changes nothing: the merge, the insertion and the retirement that used
     * to happen in here are absorb() now, called from the two places that really
     * want them (read() and onTagEdited()). That is what makes the answer to
     * "is this mine?" worth something.
     */
    bool filter(std::shared_ptr<teTag> in_tag) const override{
        if(!in_tag||in_tag->words.empty())
            return false;
        if(in_tag==clothes_editing)
            return true;                        // our own rewrite, still ours
        // "reaching through panties" and friends are actions, not garments.
        if(looksLikeActionPhrase(*in_tag))
            return false;
        if(clothesIsFalseFriend(*in_tag))
            return false;
        const QString type=clothesTypeSuffix(*in_tag);
        if(type==qsl("clothes")){
            // Only "<modifier> clothes" is a generic garment ("plaid clothes").
            // A bare "clothes" is not claimed; the standalone forms the dialog
            // composes ("torn clothes", "striped clothes", ...) are registered
            // types of their own and reach the isKnownClothesType() branch.
            const QString text=static_cast<QString>(*in_tag);
            if(text==qsl("clothes"))
                return false;
            return true;
        }
        return isKnownClothesType(type);
    }

    /**
     * @brief The add widget produced `data`.
     *
     * A multi-word type has to reach the tag list as one word, or the tag read
     * back from the picture is not the one the button stands for (see
     * clothesTagFromText). Everything else - including an edit of the selected
     * tag - stays the base class's business.
     */
    void reciveWidgetSignal(QString data,bool ifadd)override{
        // The dialog composes in its own section order ("sleeveless short apron");
        // a clothes tag has one canonical word order ("short sleeveless apron"),
        // which is what the list reads back.
        {
            const std::shared_ptr<teTag> composed=clothesTagFromText(data);
            const ClothesParts parts=clothesParse(*composed);
            if(!parts.type.isEmpty()){
                const QString canonical=clothesCanonicalWords(parts).join(QLatin1Char(' '));
                if(!canonical.isEmpty())
                    data=canonical;
            }
        }
        if(ifedit||!taglistwidget){
            teTagListControl::reciveWidgetSignal(data,ifadd);
            return;
        }
        taglistwidget->tagInsertAbove(false,clothesTagFromText(data),true);
        // Same base class: Select immediately after adding (ref panel is synchronized with the main list) to facilitate continuous addition.
        if(taglistwidget->currentIndex().isValid()){
            const std::shared_ptr<teTag> current=taglistwidget->currentCore();
            if(current)
                if(teTagWidgetBase* widget=widgetForCore(current))
                    setSelectCurrent(widget,true);
        }
    }

    TagHandling read(std::shared_ptr<teTag> tag)override{
        if(!tag)
            return TagHandling::NotMine;
        const bool mine = filter(tag);
        if(tag->retired){
            if(taglistwidget)
                taglistwidget->retire(tag);
            return TagHandling::Consumed;
        }
        if(!mine)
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

    /**
     * @brief The tag was edited: absorb it, or bring it back into shape.
     *
     * This replaces the wrapper's reReadClothes(), which had to find its own
     * wrapper by pointer first and to live with being deleted from inside the
     * signal it was called from.
     */
    void onTagEdited(std::shared_ptr<teTag> tag){
        if(!tag||tag->retired)
            return;
        if(tag==clothes_editing)
            return;                             // our own rewrite
        if(!linked_tags.count(tag))
            return;                             // not one of ours (any more)
        if(!filter(tag)){
            unlink(tag);
            return;
        }
        if(absorb(tag)){
            if(taglistwidget)
                taglistwidget->retire(tag);
            return;
        }
        // No re-sorting here. An edit is the user's word order - dragging a word
        // in the ref list has to stick, and the add widget already writes the
        // canonical order itself. Re-canonicalising on every edit is what made
        // the list feel order-locked (and what tore a multi-word type apart).
        // Merges still produce canonical order: clothesMergedWords() sorts, and
        // that path does not go through here.
    }

    /**
     * @brief Merges `incoming` into the first linked tag that accepts it.
     *
     * Returns true when it did, and the caller then retires `incoming` (marked by
     * this call). The absorbing tag is rewritten through applyWords(), so the
     * result is announced like any other edit.
     */
    bool absorb(std::shared_ptr<teTag> incoming){
        if(!incoming||incoming->words.isEmpty())
            return false;
        if(mergeLevel<1||!MergeSwitch)
            return false;
        if(!isKnownClothesType(clothesTypeSuffix(*incoming)))
            return false;
        // "no shoes" / "unworn panties" means not worn, absorbed or absorbed will be written
        // Contradictory tag("white no shoes"), rejected in both directions.
        if(clothesHasNegation(*incoming))
            return false;
        // The automatic merging of multi-person pictures (girl+boy+other > 1) is based on the **whole group** criterion, not two by two:
        //   There is exactly one modifier tag + one color tag in the group -> merge("white jacket" +
        //   "cropped jacket"); two colors or two modifiers -> do not merge (maybe two people
        //   two pieces of clothing); the bare base tag ("jacket") will always be merged with the one with the prefix.
        // The exception is "completely included": being merged into another included tag is equivalent to deleting a duplicate line.
        // Always do ("white dress" -> "white frilled dress").
        // Single-person pictures don't have these restrictions - similar items of clothing in one picture are the same item.
        // Level 3 lifts the multi-person restriction too. Manual merge (Tab / Shift+M) is never subject to it.
        const bool multiPeople = mergeLevel<3
                && isMultiPeople(taglistwidget?taglistwidget->showing_list:nullptr);
        const QVector<const teTag*> family = multiPeople?clothesFamily(*incoming)
                                                       :QVector<const teTag*>();
        for(const std::shared_ptr<teTag>& target : clothes_order){
            if(!target||target==incoming||target->retired)
                continue;
            if(!linked_tags.count(target))
                continue;
            if(multiPeople&&!clothesGenericClothesMatch(*target,*incoming)
               &&!clothesPairMergeAllowed(family,*target,*incoming))
                continue;
            if(mergeInto(target,incoming)){
                const std::shared_ptr<teTag> survivor=target;
                foldMergeableSiblings(survivor);
                return true;
            }
        }
        return false;
    }

    /**
     * @brief After merging and rewriting the survivors, take away the other tag that can now be merged in.
     *
     * absorb() only merges one incoming at a time, but the rewritten survivor may contain (or be compatible with)
     * The originally incompatible neighbors in the list: the newly merged "white detached puffy long sleeves"
     * and "puffy sleeves", or add widget to "pink and white striped" thighhighs"
     * "striped thighhighs" left behind. These tag will not automatically go through absorb() again, only
     * Rescan (F5 / switch picture) to be merged. Here, the remaining mergeable items are explicitly merged repeatedly
     * Survivor, until there is no progress.
     */
    void foldMergeableSiblings(std::shared_ptr<teTag> survivor){
        if(!survivor||survivor->retired)
            return;
        const bool multiPeople = mergeLevel<3
                && isMultiPeople(taglistwidget?taglistwidget->showing_list:nullptr);
        for(int round=0;round<64;++round){
            bool progressed=false;
            const QVector<std::shared_ptr<teTag>> order=clothes_order;
            for(const std::shared_ptr<teTag>& candidate:order){
                if(!candidate||candidate==survivor||candidate->retired)
                    continue;
                if(!linked_tags.count(candidate))
                    continue;
                if(multiPeople&&!clothesGenericClothesMatch(*survivor,*candidate)){
                    const QVector<const teTag*> family=clothesFamily(*candidate);
                    if(!clothesPairMergeAllowed(family,*survivor,*candidate))
                        continue;
                }
                if(!mergeAllowed(*survivor,*candidate))
                    continue;
                if(mergeInto(survivor,candidate)){
                    if(taglistwidget)
                        taglistwidget->retire(candidate);
                    progressed=true;
                }
            }
            if(!progressed)
                break;
        }
    }

    /**
     * @brief `incoming`'s clothing of the same family tag (excluding itself), in the order of link.
     *
     * Same family = sameClothesType: Two items of the same family are not allowed to exist at the same time in a list.
     * (That's exactly the type/subcategory relationship of clothes). Give clothesGroupMergeAllowed() to count
     * "There are several colors tag and several modifiers tag in the group."
     */
    QVector<const teTag*> clothesFamily(const teTag& incoming) const{
        QVector<const teTag*> family;
        const QString type=clothesTypeSuffix(incoming);
        if(type.isEmpty())
            return family;
        for(const std::shared_ptr<teTag>& tag : clothes_order){
            if(!tag||tag.get()==&incoming||tag->retired)
                continue;
            if(!linked_tags.count(tag))
                continue;
            if(!sameClothesType(clothesTypeSuffix(*tag),type))
                continue;
            family.append(tag.get());
        }
        return family;
    }

    /**
     * @brief Merges `incoming` into the specified `target`.
     *
     * The actual merging step of absorb(). `manual` = User explicit request (list right-click merge /
     * Tab / Shift+M): no longer checks mergeLevel / MergeSwitch and mergeSuppressed;
     * markMerged is executed as usual, and the undo can still be restored in one step.
     */
    bool mergeInto(std::shared_ptr<teTag> target,std::shared_ptr<teTag> incoming,bool manual=false){
        if(!target||!incoming||target==incoming||target->retired||incoming->retired)
            return false;
        if(!linked_tags.count(target))
            return false;
        if(clothesHasNegation(*target)||clothesHasNegation(*incoming))
            return false;
        const ClothesParts parts=clothesParse(*target);
        if(parts.type.isEmpty())
            return false;
        // Inclusion is asked several times below; compute it once and avoid a
        // second parse of the target through clothesTypesCompatible().
        const bool targetContainsIncoming=clothesTagContains(*target,*incoming);
        const bool incomingContainsTarget=clothesTagContains(*incoming,*target);
        if(!targetContainsIncoming&&!incomingContainsTarget
           &&!clothesMergeable(parts,*incoming)
           &&!(manual&&clothesStandaloneModifierCompose(parts,*incoming)))
            return false;
        // The words containing: incoming in the forward direction are already in target, and clothesMergedWords() returns
        // target itself word order. For reverse inclusion (the short one is linked first), the longer one is used directly.
        // canonical word order - otherwise the two types of overlapping spellings will produce duplicate words.
        const QStringList words=incomingContainsTarget&&!targetContainsIncoming
                ? clothesCanonicalWords(clothesParse(*incoming))
                : clothesMergedWords(parts,*incoming);
        if(!manual){
            if(mergeLevel<1)
                return false;
            // Level 1/2: "heart hair ornament" + "wing hair ornament" would
            // invent a combined kind; the same kind (or a bare "hair ornament")
            // still merges. Level 3 and manual merges may combine them.
            if(mergeLevel<3&&clothesHairOrnamentConflict(*target,*incoming))
                return false;
            // "<modifier> clothes" merges from level 1 on, but only into a
            // garment that already carries the modifier ("plaid clothes" +
            // "plaid skirt" -> "plaid skirt").
            const bool targetClothes=parts.type==qsl("clothes");
            const bool incomingClothes=clothesTypeSuffix(*incoming)==qsl("clothes");
            if(targetClothes||incomingClothes){
                const teTag& genericTag=targetClothes?*target:*incoming;
                const teTag& garment=targetClothes?*incoming:*target;
                if(!clothesGenericClothesAccepts(genericTag,garment))
                    return false;
            }
            // "asymmetrical legwear" / "xxx headwear" / "xxx footwear" invent a
            // combined tag, so they only auto-merge at level 3.
            if(mergeLevel<3&&(clothesIsLevel3Generic(*target)||clothesIsLevel3Generic(*incoming)))
                return false;
            // `fishnets` / `frills` -> `fishnet ...` / `frilled ...` is a level-2
            // merge. Even though the result equals one input (which would pass
            // the level-1 safety test below), level 1 must leave the pair alone.
            if(mergeLevel<2&&clothesStandaloneModifierBridge(*target,*incoming))
                return false;
            if(mergeLevel==1&&!clothesLevel1MergeSafe(*target,*incoming,words))
                return false;
            if(!mergeAllowed(*target,*incoming))
                return false;
        }
        // The step joins an open edit gesture (or opens one) and is labelled as
        // a merge even when the survivor's old spelling is also replaced.
        if(taglistwidget&&taglistwidget->showing_list
           &&taglistwidget->showing_list->recordingChanges())
            taglistwidget->showing_list->setNextGestureKind(QStringLiteral("merge"));
        markMerged(*target,*incoming);
        incoming->retired=true;
        writeWords(target,words);
        return true;
    }

    /**
     * @brief `anchor` The nearest neighbor in the list that can be merged with it (search up or down).
     *
     * If not, return nullptr. Pure search, don’t change anything - use it for manually merged cascades hop by hop
     * Advance; who survives is determined by the cascade (survivors above are prioritized upwards).
     */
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
                break;                          // Out of this end
            auto* widget=dynamic_cast<teRefTagWidget*>(layout->itemAt(index)->widget());
            if(!widget||!widget->core||widget->core->retired)
                continue;
            const std::shared_ptr<teTag> candidate=widget->core;
            if(candidate==anchor)
                continue;
            // The same items of clothing with compatible colors can be combined (clothesMergeable symmetrical).
            const ClothesParts candidateParts=clothesParse(*candidate);
            const ClothesParts anchorParts=clothesParse(*anchor);
            if(candidateParts.type.isEmpty()||anchorParts.type.isEmpty())
                continue;
            if(clothesMergeable(candidateParts,*anchor)||clothesMergeable(anchorParts,*candidate)
               ||clothesStandaloneModifierCompose(candidateParts,*anchor)
               ||clothesStandaloneModifierCompose(anchorParts,*candidate))
                return candidate;
        }
        return {};
    }

    /**
     * @brief Manual merge (right click on list merge / Tab / Shift+M).
     *
     * Multiple selection: Chain merge from top to bottom - the first tag is the survivor, and the subsequent ones will be tried one by one.
     * It, the incompatible remains independent (becomes the new survivor). Radio selection: Cascade - starting from tag,
     * First look up for the nearest mergeable neighbor and go in (the one above survives), then look down, and loop to both ends.
     * Until you can't find them (examples given by users: red gradient hair, first go to the above white hair,
     * The obtained white to red gradient hair is then merged into the blue gradient hair) below.
     */
    void manualMerge()override{
        if(!taglistwidget||!taglistwidget->showing_list)
            return;
        const QVector<std::shared_ptr<teTag>> chosen=selectedCoresInVisualOrder();
        if(chosen.isEmpty())
            return;
        if(chosen.size()>=2){
            QVector<std::shared_ptr<teTag>> survivors;
            for(const std::shared_ptr<teTag>& tag:chosen){
                if(!tag||tag->retired)
                    continue;
                bool absorbed=false;
                for(const std::shared_ptr<teTag>& survivor:survivors){
                    if(mergeInto(survivor,tag,true)){
                        taglistwidget->retire(tag);
                        absorbed=true;
                        break;
                    }
                }
                if(!absorbed)
                    survivors.append(tag);
            }
            return;
        }
        // Radio selection: cascade, first up and then down. anchor is always "the living tag".
        std::shared_ptr<teTag> anchor=chosen.first();
        for(int round=0;round<64&&anchor&&!anchor->retired;++round){
            std::shared_ptr<teTag> neighbour=findManualMergeNeighbour(anchor,true);
            if(neighbour&&mergeInto(neighbour,anchor,true)){
                taglistwidget->retire(anchor);
                anchor=neighbour;
                continue;
            }
            if(neighbour&&mergeInto(anchor,neighbour,true)){
                taglistwidget->retire(neighbour);
                continue;
            }
            neighbour=findManualMergeNeighbour(anchor,false);
            if(neighbour&&mergeInto(anchor,neighbour,true)){
                taglistwidget->retire(neighbour);
                continue;
            }
            if(neighbour&&mergeInto(neighbour,anchor,true)){
                taglistwidget->retire(anchor);
                anchor=neighbour;
                continue;
            }
            break;                                  // There are no mergeable neighbors at either end
        }
    }

    /// Puts one tag's words into canonical order (no merge, no widget churn when
    /// the tag already is canonical).
    void applyWords(std::shared_ptr<teTag> tag){
        writeWords(tag,clothesCanonicalWords(clothesParse(*tag)));
    }

    /**
     * @brief The reftag menu picked `tags` for `tag`: swap the garment's type.
     *
     * This is §1.13's "drag a reftag onto a menu entry". The menu stands for one
     * *spelling* of the type (`family`: the longest one this tag ends with -
     * `glowing halo` on `pink glowing halo`, `collar` on `red collar`), and the
     * pick replaces exactly that spelling: `pink glowing halo` + `halo` gives
     * `pink halo`, `red collar` + `sailor collar` gives `red sailor collar`.
     * Using the registered type instead of the spelling kept `glowing` (it is not
     * a type on its own) and put the picked spelling after it.
     *
     * The picked spelling is written the way a tag spells it
     * (`clothesTypeWords`): `sailor collar` becomes `sailor` + `collar`, so the
     * modifier can be taken away again, while `crop top` stays one word.
     *
     * `writeWords` is the internal rewrite path, so the change is one undo step
     * and does not send the tag through absorb() - composing a spelling is not
     * the same as editing a tag into existence, and a merge here would undo the
     * choice the user just made.
     */
    bool retag(std::shared_ptr<teTag> tag,const QString& family,const QStringList& tags){
        if(!tag||tag->words.isEmpty()||tags.size()!=1||family.isEmpty())
            return false;
        const QString wanted=tags.front();
        if(wanted.isEmpty()||!filter(tag))
            return false;
        if(family==wanted)
            return true;                        // already this spelling
        const QString current=static_cast<QString>(*tag);
        if(!(current==family||current.endsWith(QLatin1Char(' ')+family)))
            return false;                       // the spelling is not in this tag
        QStringList words=current.left(current.size()-family.size())
                              .split(QLatin1Char(' '),Qt::SkipEmptyParts);
        words+=clothesTypeWords(wanted);
        writeWords(tag,words);
        // The same duplicate rule an edited tag gets (teTagList::edit): the one
        // the user just renamed wins over an identical twin - the tag list may
        // already hold the spelling that was picked.
        if(taglistwidget&&taglistwidget->showing_list)
            taglistwidget->showing_list->remove_duplicate(tag,true);
        return true;
    }

    /**
     * @brief Writes `words` into `tag` and announces it.
     *
     * Nothing is written when the tag already spells them: an announcement that
     * changes nothing is not harmless here - it makes every list reload, and it
     * is what would turn "already in order" into an endless loop of re-reads.
     */
    void writeWords(std::shared_ptr<teTag> tag,const QStringList& words){
        if(!tag||tag->words.isEmpty())
            return;
        QStringList current;
        current.reserve(tag->words.size());
        for(const teWord* word : tag->words)
            current.append(word->text);
        if(current==words)
            return;
        // Another control reading this tag must not start merging while the words
        // are being replaced (the wrapper suppressed it the same way).
        const bool previousSwitch = MergeSwitch;
        MergeSwitch = false;
        const std::shared_ptr<teTag> previousEditing = clothes_editing;
        clothes_editing = tag;
        clothesApplyWords(tag,words,tagWidgetFor(tag));
        clothes_editing = previousEditing;
        MergeSwitch = previousSwitch;
    }

    void link(std::shared_ptr<teTag> in_tag)override{
        linked_tags.insert(in_tag);
        clothes_order.append(in_tag);
        // Must call this control's override (remove from clothes_order and the
        // reftag layout), not EditorControl's base helper. Binding the base
        // explicitly left merged/deduplicated tags dangling in clothes_order
        // and could crash the next clear()/image switch.
        in_tag->teConnect(teCallbackType::destroy,this,&ClothesList::unlink,in_tag);
        // Canonical order first, before the widget exists, so the widget is built
        // from the final words instead of being rewritten right after creation.
        applyWords(in_tag);
        in_tag->teConnect(teCallbackType::edit,this,&ClothesList::onTagEdited,in_tag);
        in_tag->teConnect(teCallbackType::edit_with_layout,this,&ClothesList::onTagEdited,in_tag);
        // The tag's own second-level menu handles type conversion now
        // ("bow" -> "hair bow" is an entry there); no per-tag extra button.
        taginsert(-1,in_tag,taglistwidget->showing_list);
    }

    void unlink(std::shared_ptr<teTag> in_tag)override{
        teDisconnect(in_tag.get());
        clothes_order.removeAll(in_tag);
        linked_tags.erase(in_tag);
        tagErase(in_tag);
    }

    void resetPolicy()override{
        clothes_order.clear();
        clothes_editing.reset();
    }

};
