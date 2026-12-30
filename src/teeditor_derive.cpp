#include "teeditor_derive.h"
#include "teeditorcontrol.h"
// Editor control implementations live in their own headers.
#include "secondarybutton.h"     // the drop-down buttons (SC-01..SC-11)
#include "clothesbuttons.h"      // the 77 clothes buttons, generated from the spec
#include "clothesemoji.h"        // display-only emoji (never part of a tag)
#include "teclothescontrol.h"
#include "tefacecontrols.h"
#include "tebodycontrols.h"
#include "tehaircontrols.h"
#include "temisccontrols.h"
#include "tetaglistwidget.h"
#include "tesignalwidget.h"
#include <QCursor>
#include <QPointer>
#include <QRegularExpression>
#include <QStyle>
#include "testyle.h"
QSet<QString> all_colors = { "red","blue","green","orange","yellow",
                    "blonde","purple","white","black","brown","pink","aqua"
                    ,"grey" };
bool is_color(const QString& color_word)
{
    return all_colors.contains(color_word);
}
QSet<QString> shades = { "light","deep","dark"};
bool is_shade(const QString& shade_word){
    return shades.contains(shade_word);
}
QStringList editorNames{qsl("custom"),qsl("pretreat"),qsl("hair and eyes"),qsl("clothes"),qsl("nsfw"),qsl("decorations"),qsl("wiki"),qsl("auto convert|delete")};

namespace {
/// Vertical gray dashed separator between two add-widget columns. A solid rule
/// read like part of the grid; the dashed gray line only divides the columns.
class DashedColumnSeparator : public QWidget {
public:
    explicit DashedColumnSeparator(QWidget* parent = nullptr) : QWidget(parent) {
        setFixedWidth(1);
        setAttribute(Qt::WA_TransparentForMouseEvents, true);
        setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
    }
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        QPen pen(QColor(0x70, 0x70, 0x70));
        pen.setStyle(Qt::DashLine);
        pen.setDashPattern({4, 4});
        painter.setPen(pen);
        const int x = width() / 2;
        painter.drawLine(x, 0, x, height());
    }
};

/// Give a column-arranged add widget its final geometry: generous horizontal
/// gap with a dashed rule between columns, tight vertical gaps inside a
/// column, and a bottom stretch so sections hug the top instead of spreading
/// their spare height between a caption and its buttons.
void finishColumnLayout(colorsWidget* widget, int horizontalSpacing, int verticalSpacing)
{
    if (!widget)
        return;
    if (auto* box = qobject_cast<QHBoxLayout*>(widget->content_layout)) {
        box->setSpacing(horizontalSpacing);
        for (int i = 1; i < widget->columns.size(); ++i)
            box->insertWidget(i * 2 - 1, new DashedColumnSeparator(widget));
    }
    for (QVBoxLayout* column : widget->columns) {
        column->setSpacing(verticalSpacing);
        // Equal stretch above and below: each column's content is centred
        // vertically while captions still hug their own button group.
        column->insertStretch(0, 1);
        column->addStretch(1);
    }
}
} // namespace

QPair<int,int> is_color(const teTag& tag,int offset) {
    // The whole colour phrase, not only its first colour: "blue and white",
    // "white to blue", with a shade in front of any of them and optionally closed
    // by the pattern word of a multi-colour tag ("blue and white striped",
    // "white to blue gradient").
    //
    // Returning a one-word slot is what let a modifier be inserted *inside* the
    // phrase: "blue and white striped panties" + "frilled" became "blue frilled
    // and white striped panties", i.e. the colour phrase was torn in half and the
    // tag no longer read as the one the add widget wrote.
    const int size=tag.words.size();
    // The first colour may sit behind other words ("torn red dress"): the colour
    // part of a tag is not tied to its first word.
    int index=offset;
    while(index<size&&!all_colors.contains(*tag.words[index]))
        ++index;
    if(index>=size)
        return {0,0};
    int first=index;
    if(first>offset&&is_shade(*tag.words[first-1]))
        --first;
    int last=index;
    ++index;
    while(index<size&&(*tag.words[index]==qsl("and")||*tag.words[index]==qsl("to"))){
        int next=index+1;
        if(next<size&&is_shade(*tag.words[next]))
            ++next;
        if(next>=size||!all_colors.contains(*tag.words[next]))
            break;
        last=next;
        index=next+1;
    }
    // striped / gradient are the two words that say which multi-colour form this
    // is; they travel with the colours, not with the adjectives.
    if(last+1<size&&(*tag.words[last+1]==qsl("striped")||*tag.words[last+1]==qsl("gradient")))
        ++last;
    return {first,last-first+1};
}
QStringList extract_colors(std::shared_ptr<teTag> tag) {
    // Every colour word in the tag, in order - not only the leading run.
    // "yellow hair with blue streaks" has two colours (base + streak) and
    // "gradient from red to blue" starts with no colour at all, so scanning must
    // continue past non-colour words such as "hair" / "from".
    QStringList colors;
    if(!tag)
        return colors;
    for(int i=0;i<tag->words.size();++i){
        const QString word=*tag->words[i];
        if(!all_colors.contains(word))
            continue;
        if(i>0&&is_shade(*tag->words[i-1]))
            colors << (*tag->words[i-1]+QStringLiteral(" ")+word);
        else
            colors << word;
    }
    return colors;
}
bool has_color_conflict(const QStringList& existing, const QStringList& new_colors) {
    foreach(const QString& c, new_colors) {
        if(existing.contains(c)) return true;
    }
    return false;
}


extern int mergeLevel;
extern bool MergeSwitch;
extern QStringList custom_tags;
extern teCustomControlList* custom_controls;
teEditor_custom::teEditor_custom(TagListView*in_taglistwidget,QString&& name, QString* styleSheet, QWidget* parent):teEditor(in_taglistwidget,name, parent) {
    if(!styleSheet)
        setStyleSheet(teStyle::sheet(QStringLiteral("editor_custom")));
    QPushButton* newtagButton = new QPushButton("add custom tags");
    mainLayout->setContentsMargins(1,1,1,1);
    mainLayout->setSpacing(1);
    // Same 1 px gap as every other editor control.
    flowLayout->setVerticalSpacing(1);
    flowLayout->setHorizontalSpacing(1);
    newtagButton->setObjectName("addNewTagButton");
    newtagButton->setFixedHeight(25);
    mainLayout->addWidget(newtagButton);
    mainLayout->addLayout(flowLayout);
    custom_controls=&this->string_controls;
    // The custom tag buttons can be dragged into any order; that order is what
    // gets stored in config.json.
    controlReorderer = new QFlowLayoutReorderer(flowLayout,this,this);
    connect(controlReorderer,&QFlowLayoutReorderer::reordered,this,&teEditor_custom::syncOrderFromLayout);
    connect(newtagButton,&QPushButton::clicked,&controlWidget,&QWidget::show);
    connect(&controlWidget,&customControlWidget::tagsUpdated,this,[this](QStringList strlist){
        setControls(strlist);
    });
    for(const QString &str:custom_tags){
        addControl(str);
        controlWidget.tagWidget->addTag(str);
    }
    connect(&controlWidget,&customControlWidget::tagsClearAll,this,[this](){
        for(EditorControl*ec:controls)
            delete ec;
        controls.clear();string_controls.clear();
        updateGeometry();
    });
}

EditorControl* teEditor_custom::findControl(const QString& str) const {
    for(const auto& [text,control]:string_controls)
        if(text==str)
            return control;
    return nullptr;
}

void teEditor_custom::removeControl(const QString &str){
    for(int i=0;i<string_controls.size();++i){
        if(string_controls[i].first!=str)
            continue;
        EditorControl* control = string_controls[i].second;
        string_controls.removeAt(i);
        controls.removeAll(control);
        if(auto* widget = dynamic_cast<QWidget*>(control)){
            flowLayout->removeWidget(widget);   // deletes the layout item
            widget->hide();
        }
        delete control;
        updateGeometry();
        return;
    }
}

void teEditor_custom::addControl(const QString &str){
    teTagCheckBox* cbptr=new teTagCheckBox({str,str});
    string_controls.append({str,cbptr});
    // Registers it (it learns the tag list there) instead of two hand-written
    // lines that had to agree with each other.
    registerControl(cbptr);
    if(taglist)
        for(std::shared_ptr<teTag>tc:*taglist)
            cbptr->read(tc);
    flowLayout->addWidget(cbptr);   // addWidget() reparents the button
    controlReorderer->attach(cbptr);
    // The tag row makes the editor taller: the dialog / the config can add
    // controls long after the page was laid out, and the page layout has to be
    // told (see QFlowLayout::addItem()).
    updateGeometry();
}

bool teEditor_custom::event(QEvent* event){
    switch (event->type()) {
    case QEvent::StyleChange:
    case QEvent::FontChange:
        // The tag buttons inherit their font (and so their height) from the
        // editor column's style sheet, and that sheet is applied when the editor
        // is dropped into the column - i.e. after this editor was built and
        // already asked for room. Without re-asking, the page keeps the height
        // the editor had as an empty frame and the rows are painted on top of the
        // "add custom tags" button.
        updateGeometry();
        break;
    default:
        break;
    }
    return QFrame::event(event);
}

teEditor_custom::~teEditor_custom(){
    // save_config() lists the custom tags through this pointer; it must not keep
    // pointing into a destroyed editor. A rebuilt layout (layout dialog, NSFW
    // toggle) deletes editors, and the next save then read freed memory - the
    // release build reported that as an unhandled win32 exception.
    if (custom_controls == &string_controls)
        custom_controls = nullptr;
}

void teEditor_custom::syncOrderFromLayout(){
    teCustomControlList reordered;
    reordered.reserve(string_controls.size());
    for(int i=0;i<flowLayout->count();++i){
        QWidget* widget = flowLayout->itemAt(i)->widget();
        for(const auto& entry:string_controls){
            if(dynamic_cast<QWidget*>(entry.second)==widget&&!reordered.contains(entry)){
                reordered.append(entry);
                break;
            }
        }
    }
    // Anything that is not in the layout (should not happen) keeps its place at
    // the end so no control is ever lost.
    for(const auto& entry:string_controls)
        if(!reordered.contains(entry))
            reordered.append(entry);
    string_controls=reordered;
}

void teEditor_custom::setControls(const QStringList& order){
    // Remove the controls the user deleted from the dialog.
    for(int i=string_controls.size()-1;i>=0;--i)
        if(!order.contains(string_controls[i].first))
            removeControl(string_controls[i].first);
    // Add the new ones.
    for(const QString& str:order)
        if(!findControl(str))
            addControl(str);
    // Reorder so the editor matches the dialog.
    int target=0;
    for(const QString& str:order){
        EditorControl* control=findControl(str);
        if(!control){
            ++target;
            continue;
        }
        int current=-1;
        for(int i=0;i<flowLayout->count();++i)
            if(flowLayout->itemAt(i)->widget()==dynamic_cast<QWidget*>(control)){
                current=i;
                break;
            }
        if(current>=0&&current!=target)
            flowLayout->moveItem(current,target);
        ++target;
    }
    syncOrderFromLayout();
    updateGeometry();
}


/**
 * @brief The people editor: one page, character types in a menu.
 *
 * A single page: the character types live in a secondary menu that stays out
 * of the way, and the three counts are edit boxes with a number pad.
 *
 * Every control is created and handed to addRow()/addRowTo(), which puts it on
 * screen and registers it with the editor, so no second list has to be kept in
 * step.
 */
teEditor_pretreat::teEditor_pretreat(TagListView*in_taglistwidget,QString&& name, QWidget* parent) :teEditor_standard(in_taglistwidget,name, QStringLiteral("pretreat"), parent) {
    // One page: the character types are a menu of their own and the three
    // counts sit where they are used.
    auto* characterType = new SecondaryButton(
        QStringLiteral(":/secondarymenu/character_type_menu.ui"),QStringLiteral("(character type)"));
    characterType->setObjectName(qsl("character_type"));
    addControl(characterType);

    // The counts keep the line-edit control (typing "10" is still allowed); the
    // number pad is only a shortcut that appears under the box (NumberPad).
    auto* girls = new teTagLineedit_people(qsl("girl"),qsl("girl"));
    auto* boys  = new teTagLineedit_people(qsl("boy"),qsl("boy"));
    auto* others= new teTagLineedit_people(qsl("other"),qsl("other"));
    addRow({{},{},{girls,boys,others}});

    // --- the rest of the page ------------------------------------------------
    auto* loli = [] {
        auto* button = new SecondaryButton(QStringLiteral(":/secondarymenu/loli_menu.ui"), qsl("loli"));
        button->setObjectName(qsl("loli"));
        button->setOwnTag(qsl("loli"));
        return button;
    }();
    auto* shota = new teTagCheckBox({"shota"});
    auto* chibi = [] {
        // "chibi" is an activatable secondary button: "chibi only" and
        // "chibi inset" live in its own menu.
        auto* button = new SecondaryButton(QStringLiteral(":/secondarymenu/chibi_menu.ui"), qsl("chibi"));
        button->setObjectName(qsl("chibi"));
        button->setOwnTag(qsl("chibi"));
        return button;
    }();
    auto* solo = [&] {
        // "solo" opens its own menu: "solo focus" sits under it. The group keeps
        // the two exclusive in every picture and at every merge level, and
        // neither entry carries a merge rule, so one never auto-merges.
        auto* button = new SecondaryButton(QStringLiteral(":/secondarymenu/solo_menu.ui"), qsl("solo"));
        button->setObjectName(qsl("solo"));
        button->setOwnTag(qsl("solo"));
        return button;
    }();
    addRow({{},{},{loli,shota,chibi,solo}});

    addControl(new Mature_Buttongroup);
    addControl(new multipeople_CheckBox(qsl("multiple (people)s")));

    // (image effects) - the entries are buttons in
    // res/secondarymenu/image_effects_menu.ui; the ids here are those buttons'
    // objectNames without the "btn_" prefix. The control sits next to (format).
    // Two controls per row: a page of full-width bars is a wall, and these
    // four pairs are what is read together (shape + layout, framing + angle,
    // facing + posture, light + place). `multiple views` keeps its own row under
    // framing/angle, as before.
    auto* imageEffects = new SecondaryButton(QStringLiteral(":/secondarymenu/image_effects_menu.ui"),
                                             QStringLiteral("(image effects)"));
    imageEffects->setObjectName(qsl("image_effects"));
    auto* format = new SecondaryButton(QStringLiteral(":/secondarymenu/format_menu.ui"),QStringLiteral("(format)"));
    format->setObjectName(qsl("format"));
    addRow({{},{},{imageEffects,format}});

    auto* framing = new SecondaryButton(QStringLiteral(":/secondarymenu/framing_menu.ui"),QStringLiteral("(framing)"));
    framing->setObjectName(qsl("framing"));
    auto* angle = new SecondaryButton(QStringLiteral(":/secondarymenu/angle_menu.ui"),QStringLiteral("(angle)"));
    angle->setObjectName(qsl("angle"));
    addRow({{},{},{framing,angle}});

    auto* facing = new SecondaryButton(QStringLiteral(":/secondarymenu/facing_menu.ui"),QStringLiteral("(facing)"));
    facing->setObjectName(qsl("facing"));
    auto* posture = new SecondaryButton(QStringLiteral(":/secondarymenu/posture_menu.ui"),QStringLiteral("(posture)"));
    posture->setObjectName(qsl("posture"));
    addRow({{},{},{facing,posture}});

    auto* lighting = new SecondaryButton(QStringLiteral(":/secondarymenu/lighting_menu.ui"),QStringLiteral("(lighting)"));
    lighting->setObjectName(qsl("lighting"));
    auto* scene = new SecondaryButton(QStringLiteral(":/secondarymenu/scene_menu.ui"),QStringLiteral("(scene)"));
    scene->setObjectName(qsl("scene"));
    addRow({{},{},{lighting,scene}});

    // The face tags are one additive menu (misc/faces.txt): every entry is a
    // checkable button, so "smile" and "blush" coexist. Two caption lines,
    // because this is the control that captures the most at once.
    auto* faces = new SecondaryButton(
        QStringLiteral(":/secondarymenu/faces_menu.ui"),QStringLiteral("(face)"));
    faces->setObjectName(qsl("faces"));
    faces->setMaxCaptionLines(2);
    addControl(faces);

    // blush is its own activatable button, with the whole blush family in its
    // menu (blush, light blush, blush stickers, nose blush, and the
    // striped/head/hair/ear/full-face/spoken variants).
    {
        auto* blush = new SecondaryButton(QStringLiteral(":/secondarymenu/blush_menu.ui"),
                                          qsl("(blush)"));
        blush->setObjectName(qsl("blush"));
        blush->setOwnTag(qsl("blush"));
        addRow({{},{},{blush}});
    }

    addControl(new mouth_buttongroup);
    addControl(new Breast_Buttongroup);
}

teEditor_hair_and_eyes::teEditor_hair_and_eyes(TagListView*in_taglistwidget,QString &&name, QWidget *parent):teEditor_standard(in_taglistwidget,name, QStringLiteral("hair"), parent){
    // Section 4 (hair/eyes) falls back to "hair": streaked or inner chosen
    // without a category still composes a hair colour. The ctor inserts TWO
    // columns in front of the objects: shade (light/dark/deep) at
    // colorListPos=0 and the colour grid at colorListPos+1 - so the sections
    // sit at 0 shade, 1 colours, 2 pattern, 3 inner, 4 hair/eyes. An off-by-one
    // here made the fallback fire on the inner column and composed
    // "grey hair hair".
    // Pattern (gradient / streaked) and inner share one column; hair/eyes is
    // the next column. Dashed gray rules divide the three columns.
    auto* hairPalette = new colorsWidget({{{qsl("gradient"),qsl("streaked")},true},
                                          {{qsl("inner")},false},
                                          {{qsl("hair"),qsl("eyes"),qsl("pupils")},true}},
                                         nullptr, 0, {}, {}, nullptr, false, {1, 1, 2});
    hairPalette->setFallbackCategory(4,qsl("hair"));
    finishColumnLayout(hairPalette, 12, 8);
    // "streaked" / "gradient" turn the colour grid into the same draggable
    // colour queue the clothes add widget uses ("blue and white streaks",
    // "white to blue gradient hair").
    hairPalette->setMultiColorTriggers({qsl("streaked"),qsl("gradient")});
    // Editing `bright pupils` and picking a colour must write `<colour> pupils`:
    // "bright" is only the colour-less placeholder.
    hairPalette->setComposedTagRewriter([](const QString& text){
        return composePupilsTagText(text);
    });
    addControl(new hair_and_eyes_color_list(hairPalette,taglistwidget));

    // Eye effects: one pure launcher for every eye tag group
    // (tag_group:eyes_tags). `symbol-shaped pupils` lives inside as a pure
    // secondary entry - it deletes a captured parent tag but never adds one.
    auto* eyeEffects = new SecondaryButton(QStringLiteral(":/secondarymenu/eye_menu.ui"),
                                           QStringLiteral("(eye effects)"));
    eyeEffects->setObjectName(qsl("eye_effects"));
    addControl(eyeEffects);

    // These two do not belong to the composed hair tag: they are live toggles
    // for the tag list (lit whenever the tag exists, click writes immediately),
    // so they move into the add widget as global controls instead of taking a
    // row of the editor page. They still read the tag list like every control.
    auto* multicoloredEyes = new teTagCheckBox({ "multicolored eyes" });
    auto* multicoloredHair = [] {
        auto* button = new SecondaryButton(QStringLiteral(":/secondarymenu/multicolored_hair_menu.ui"),
                                           qsl("multicolored hair"));
        button->setObjectName(qsl("multicolored_hair"));
        button->setOwnTag(qsl("multicolored hair"));
        return button;
    }();
    hairPalette->addGlobalControls({multicoloredEyes,multicoloredHair});
    registerControl(multicoloredEyes);
    registerControl(multicoloredHair);
    // `bright pupils` is a standard Danbooru tag but not a tqe recommended
    // add-widget toggle: the hair list captures it and merges it with a
    // concrete `<colour> pupils` tag; it never gets a checkbox here.

    addControl(new ponytail_buttongroup);
    // Hairstyles: the pure launcher below the ponytail control. The entries
    // that carry a `~` (hair rings / braid) are activatable and open their own
    // variant menu; `(Hair buns)` and `(drill)` only open theirs.
    auto* hairstyles = new SecondaryButton(QStringLiteral(":/secondarymenu/hairstyle_menu.ui"),
                                           qsl("hairstyle"));
    hairstyles->setObjectName(qsl("hairstyle"));
    // `sidelocks` family: both plural and singular spellings are real tags
    // ("single sidelock"), and the bare base merges into any subtype only at
    // level >= 1 in single-person pictures.
    hairstyles->setCaptureSuffixes({qsl("sidelocks"),qsl("sidelock")});
    hairstyles->setBaseMergeRule(qsl("sidelocks"),{qsl("sidelocks"),qsl("sidelock")},true);
    addControl(hairstyles);

    // Bangs are menu entries, not a composed add-widget list: choosing an entry
    // toggles its exact tag. The entries are independent (a character may need
    // "hair between eyes" plus "double-parted bangs", and multi-character images
    // need different bangs on different people); long/short are ordinary tags
    // such as "long bangs", never a prefix modifier.
    auto* bangs = new SecondaryButton(QStringLiteral(":/secondarymenu/bangs_menu.ui"),
                                      qsl("bangs"));
    bangs->setObjectName(qsl("bangs"));
    addControl(bangs);

    auto* ahoge = new SecondaryButton(QStringLiteral(":/secondarymenu/ahoge_menu.ui"), qsl("ahoge"));
    ahoge->setObjectName(qsl("ahoge"));
    ahoge->setOwnTag(qsl("ahoge"));
    addRow({{},{},{new teTagCheckBox({ "forehead" }), ahoge}});

    addControl(new HairLength_Buttongroup);
}


namespace {
/**
 * @brief "🎩 hat" - what a clothes button or menu entry shows.
 *
 * The emoji is display text and nothing else: emoji_for_tag() is a display table,
 * a tag never carries it (§1.8).
 */
QString clothesLabel(const QString& tag)
{
    const QString symbol = emoji_for_tag(tag);
    return symbol.isEmpty() ? tag : symbol + QLatin1Char(' ') + tag;
}

/**
 * @brief Give `widget` a font family list that has an emoji face behind the text.
 *
 * The embedded Ubuntu face has no emoji glyphs; Windows resolves a missing glyph
 * per character, but only through the families the widget names.
 */
void applyEmojiFont(QWidget* widget)
{
    QFont font = widget->font();
    font.setFamilies({appFontFamily(), QStringLiteral("Segoe UI Emoji")});
    widget->setFont(font);
}

/**
 * @brief One `>>T` / `>>P` button: it opens res/secondarymenu/clothes_<id>_menu.ui.
 *
 * The tag builder is what keeps a multi-word type together ("school uniform" is
 * one word, §1.2), so a tag written from the menu reads back as the same type.
 */
SecondaryButton* clothesMenuButton(const QString& tag,char kind,QWidget* parent,const char* display=nullptr)
{
    auto* button = new SecondaryButton(clothesMenuPath(tag), clothesLabel(tag), parent);
    button->setObjectName(clothesMenuId(tag));
    button->setMaxCaptionLines(2);
    button->setTagBuilder(clothesTagFromText);
    // T writes its own tag when clicked (the menu's first entry is the same tag);
    // P has no tag of its own and only opens its menu, which is also the style
    // difference the sheet draws (solid vs dashed).
    button->setOwnTag(kind=='T' ? tag : QString());
    button->setDisplayName(clothesLabel(display?QString::fromUtf8(display):tag));
    applyEmojiFont(button);
    // Let the layout ask for the width the caption actually needs with the font
    // the sheet paints, instead of a hand-measured width that squeezed long
    // labels below their text.
    button->setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Fixed);
    return button;
}

/// A `B` button: an ordinary toggle that writes its own word, caption with emoji.
QPushButton* clothesPlainButton(const QString& tag,QWidget* parent,QButtonGroup* group,const char* display=nullptr)
{
    auto* button = new QPushButton(clothesLabel(display?QString::fromUtf8(display):tag),parent);
    button->setCheckable(true);
    // The caption carries the emoji, the tag does not: sendString() reads this.
    button->setProperty("tag",tag);
    applyEmojiFont(button);
    group->addButton(button);
    return button;
}

/// How one body area is laid out: which column of the dialog it sits in and how
/// many buttons wide it is. Two areas share a column, which is what keeps the
/// 77 buttons on one screen instead of in a strip.
struct clothesAreaLayout {
    int row;        // 0 = upper row of the category grid, 1 = lower row
    int column;     // macro column (0..3); the colour column is outside this grid
    int columns;    // how many button columns the block itself needs
};
/**
 * @brief Hovering a reftag previews the menu of its type (§1.13).
 *
 * The add widget is not an editor control of the tag list in the button-group
 * sense: the *tag* is what the list captured, and the menu is only a way to
 * change which spelling of that type the tag uses. So the preview belongs to the
 * tag, not to the button: the cursor over `microskirt` in the list shows the
 * skirt menu right there, a click on the tag solidifies it, and dragging onto an
 * entry switches the spelling.
 *
 * A timer is enough: the tag widgets are created and destroyed by the list, so an
 * event filter would have to follow every one of them.
 */
class ClothesHoverPreview : public QObject {
public:
    ClothesHoverPreview(QWidget* page,const QVector<SecondaryButton*>& buttons,QObject* parent)
        :QObject(parent),m_page(page),m_buttons(buttons){
        m_timer.setInterval(120);
        connect(&m_timer,&QTimer::timeout,this,[this]{ poll(); });
        m_timer.start();
        // The hold-drag follows the pointer wherever it goes: the preview is a
        // separate window and the tag can lose the pointer on the way to an
        // entry, so the gesture is driven from the application's mouse events
        // instead of events delivered to the tag alone.
        qApp->installEventFilter(this);
    }
    ~ClothesHoverPreview() override {
        // The menu buttons are siblings that may already be gone; just stop
        // watching. Closing the page tears their menus down with it.
        m_timer.stop();
        if(qApp)
            qApp->removeEventFilter(this);
    }
protected:
    bool eventFilter(QObject* watched,QEvent* event) override{
        Q_UNUSED(watched);
        switch(event->type()){
        case QEvent::MouseButtonPress: {
            auto* mouse=static_cast<QMouseEvent*>(event);
            const QPoint global=mouse->globalPosition().toPoint();
            if(mouse->button()==Qt::RightButton){
                if(m_dragging&&m_pinned){
                    // Holding left + right click: the same thing a right click
                    // does while dragging a normal SecondaryButton - expand a
                    // launcher or toggle the entry under the pointer. Consumed
                    // so the tag's context menu never opens during the hold.
                    m_pinned->rightPressMenuAt(global);
                    return true;
                }
                if(m_shown||(m_pinned&&m_pinned->menu())){
                    // Right click belongs to the tag's own context menu now: the
                    // hover preview is gone before it opens and stays away while
                    // the pointer rests on this tag.
                    suppress();
                    dismiss();
                }
                return false;
            }
            if(mouse->button()!=Qt::LeftButton)
                break;
            // A gesture whose menu was picked/closed elsewhere must not swallow
            // the next press.
            if(m_dragging&&!menuShown())
                endGesture();
            if(m_dragging)
                break;
            if(mouse->modifiers()!=Qt::NoModifier)
                break;
            if(m_shown&&m_anchor&&anchorContains(global)){
                SecondaryButton* button=m_shown;
                m_shown=nullptr;
                // Solid from the press on, exactly like holding a SecondaryButton:
                // the menu must not stay translucent while the button is down.
                button->makeMenuInteractive();
                m_pinned=button;
                m_dragging=true;
                button->setMenuHoverAt(global);
                return false;               // the tag list still gets the press
            }
            break;
        }
        case QEvent::MouseMove: {
            if(!m_dragging||!m_pinned)
                break;
            if(auto* mouse=static_cast<QMouseEvent*>(event))
                m_pinned->setMenuHoverAt(mouse->globalPosition().toPoint());
            return false;
        }
        case QEvent::MouseButtonRelease: {
            auto* mouse=static_cast<QMouseEvent*>(event);
            if(mouse->button()==Qt::RightButton){
                if(m_dragging)
                    return true;            // consumed by the hold gesture
                break;
            }
            if(mouse->button()!=Qt::LeftButton||!m_dragging||!m_pinned)
                break;
            const QPoint global=mouse->globalPosition().toPoint();
            SecondaryButton* pinned=m_pinned;
            const bool picked=pinned->releaseMenuLeafAt(global);
            // Releasing on a launcher/blank/outside leaves the menu up (pinned)
            // for normal use; a picked leaf has already closed it.
            if(!picked&&menuShown())
                pinned->pinShownMenu();
            endGesture();
            return false;
        }
        default:
            break;
        }
        return false;
    }
private:
    /// The menu button that stands for `under`'s tag, and the tag widget itself.
    bool resolve(QWidget* under,SecondaryButton*& button,teTagWidgetBase*& tagWidget){
        button = nullptr;
        tagWidget = nullptr;
        for(QWidget* widget = under;widget;widget = widget->parentWidget())
            if(auto* candidate = qobject_cast<teTagWidgetBase*>(widget)){
                tagWidget = candidate;
                break;
            }
        if(!tagWidget||!tagWidget->core)
            return false;
        const QString text = static_cast<QString>(*tagWidget->core);
        QString best;
        for(SecondaryButton* candidate : m_buttons){
            const QString match = candidate->paletteTagFor(text);
            if(match.size() > best.size()){
                best = match;
                button = candidate;
            }
        }
        return !best.isEmpty();
    }
    static teTagListWidgetBase* listOf(QWidget* tag){
        for(QWidget* widget = tag;widget;widget = widget->parentWidget())
            if(auto* list = qobject_cast<teTagListWidgetBase*>(widget))
                return list;
        return nullptr;
    }
    bool anchorContains(const QPoint& global) const{
        return m_anchor&&m_anchor->rect().contains(m_anchor->mapFromGlobal(global));
    }
    bool menuShown() const{
        return m_pinned&&m_pinned->menu()&&m_pinned->menu()->isVisible();
    }
    /// Right click on the hovered tag: keep the preview away while the pointer
    /// stays on that tag (the context menu is the only menu allowed here).
    void suppress(){
        if(m_anchor){
            m_suppressRect=QRect(m_anchor->mapToGlobal(QPoint(0,0)),m_anchor->size());
            m_suppressed=true;
        }
    }
    void endGesture(){
        if(m_pinned)
            m_pinned->setMenuHoverAt(QPoint(-100000,-100000));
        m_pinned=nullptr;
        m_dragging=false;
        dropAnchor();
    }
    void dismiss(){
        if(m_dragging){
            if(m_pinned)
                m_pinned->dismissMenu();
            m_pinned=nullptr;
            m_dragging=false;
        }
        if(m_shown&&m_shown->previewVisible())
            m_shown->dismissMenu();
        m_shown=nullptr;
        dropAnchor();
    }
    void dropAnchor(){
        m_anchor=nullptr;
        m_anchorShown=false;
    }
    void showAt(SecondaryButton* button,teTagWidgetBase* tagWidget){
        m_anchor=tagWidget;
        m_anchorShown=true;
        m_shown=button;
        button->showPreviewAt(QRect(tagWidget->mapToGlobal(QPoint(0,0)),tagWidget->size()),
                              tagWidget->core);
    }
    void poll(){
        if(!m_page->isVisible()){
            dismiss();
            return;
        }
        // While holding there is no hover tracking: the gesture is driven by
        // the mouse events, and a menu picked/closed by the button ends it.
        if(m_dragging){
            if(!menuShown())
                endGesture();
            return;
        }
        if(m_suppressed&&!m_suppressRect.contains(QCursor::pos()))
            m_suppressed=false;
        if(m_shown&&!m_shown->previewVisible())
            m_shown=nullptr;
        if(QApplication::activePopupWidget()||QGuiApplication::mouseButtons()!=Qt::NoButton){
            if(m_shown)
                dismiss();
            return;
        }
        if(m_suppressed){
            if(m_shown)
                dismiss();
            return;
        }
        const QPoint global = QCursor::pos();
        if(!m_page->rect().contains(m_page->mapFromGlobal(global))){
            dismiss();
            return;
        }
        SecondaryButton* button = nullptr;
        teTagWidgetBase* tagWidget = nullptr;
        if(!resolve(QApplication::widgetAt(global),button,tagWidget)){
            // The pointer left every tag (a popup, another control): the hover
            // preview belongs to the tag it was opened on.
            if(m_shown||m_anchor)
                dismiss();
            return;
        }
        teTagListWidgetBase* owner = listOf(tagWidget);
        const bool selected = owner && owner->isSelected(tagWidget);
        if(tagWidget==m_anchor){
            if(!selected||!button||(button->menu()&&!button->previewVisible())){
                dismiss();
                return;
            }
            if(!m_anchorShown||m_shown!=button)
                showAt(button,tagWidget);
            return;
        }
        if(!button){
            dismiss();
            return;
        }
        dismiss();
        if(!selected||(button->menu()&&!button->previewVisible()))
            return;
        showAt(button,tagWidget);
    }
    QWidget* m_page;
    QVector<SecondaryButton*> m_buttons;
    QTimer m_timer;
    SecondaryButton* m_shown = nullptr;
    /// The menu held open by the left-drag gesture.
    SecondaryButton* m_pinned = nullptr;
    QPointer<teTagWidgetBase> m_anchor;
    QRect m_suppressRect;
    bool m_anchorShown = false;
    bool m_dragging = false;
    bool m_suppressed = false;
};

constexpr clothesAreaLayout kClothesAreaLayout[] = {
    { 0, 0, 3 },   // head
    { 1, 0, 3 },   // neck - collar/choker/necktie/neckerchief/scarf/necklace
    { 0, 1, 2 },   // upper body
    { 1, 1, 2 },   // lower body
    { 0, 2, 2 },   // legwear - thighhighs/kneehighs/socks/pantyhose/leggings/leg warmers
    { 1, 2, 2 },   // feet
    { 0, 3, 2 },   // full body / uniform / swimwear (+ the merged `clothes` button)
    { 1, 3, 2 },   // accessories
};
} // namespace


teEditor_clothes::teEditor_clothes(TagListView*in_taglistwidget,QString &&name, QWidget *parent):teEditor_standard(in_taglistwidget,name, QStringLiteral("clothes"), parent){
    QVector<clothesAddArea> areas = clothesAddAreas();
    // `clothes` (the traditional-clothes menu) is a one-button area in the
    // generated table. One button does not need a block of its own: it joins the
    // full-body block, which it fills exactly (11 + 1 = 12 = 2 x 6).
    for(int i=areas.size()-1;i>=0;--i){
        if(QString::fromUtf8(areas[i].heading)!=QStringLiteral("traditional"))
            continue;
        bool merged=false;
        for(clothesAddArea& target:areas)
            if(QString::fromUtf8(target.heading)==QStringLiteral("full body / uniform / swimwear")){
                target.buttons+=areas[i].buttons;
                merged=true;
                break;
            }
        if(merged)
            areas.removeAt(i);
    }
    // Split the neck accessories out of the generated `head` area. A scarf or a
    // collar is not headwear, and the eight resulting blocks fill the 4 x 2
    // category grid without an empty cell.
    {
        const QStringList neckTags{
            QStringLiteral("collar"),QStringLiteral("choker"),QStringLiteral("necktie"),
            QStringLiteral("neckerchief"),QStringLiteral("scarf"),
            QStringLiteral("necklace")};
        for(int i=0;i<areas.size();++i){
            if(QString::fromUtf8(areas[i].heading)!=QStringLiteral("head"))
                continue;
            clothesAddArea neck;
            neck.heading="neck";
            QVector<clothesAddButton> headButtons;
            for(const clothesAddButton& entry:areas[i].buttons)
                if(neckTags.contains(QString::fromUtf8(entry.tag)))
                    neck.buttons.push_back(entry);
                else
                    headButtons.push_back(entry);
            areas[i].buttons=headButtons;
            areas.insert(i+1,neck);
            break;
        }
    }

    // Every type button shares one exclusive group, so a clothes tag always keeps
    // exactly one type word. The constructor is handed only the colour column (the
    // shades, the palette and the four feature toggles); the garment categories are
    // one grid to the right of it (see the block grid below).
    auto* typeGroup = new QButtonGroup(nullptr);
    // The colour column also carries the modifiers: what a garment *is* (colour,
    // state, trim) is one composed tag, and these are the words that go in front
    // of the type. They are all additive, so two trims can be on together. Only
    // words that really combine are here - `naked apron`, `see-through dress`,
    // `fur-trimmed coat` - a noun tag of its own (`frills`, `tassel`) is not a
    // modifier and stays out of this column.
    auto* widget = new colorsWidget(
        {
            // The two pattern words sit next to each other (they are the two
            // triggers of the colour queue), the rest around them.
            {{qsl("torn"),qsl("frilled"),qsl("pleated"),qsl("plaid"),qsl("polka dot"),qsl("striped"),qsl("gradient"),qsl("fishnet"),qsl("layered")},false},
            {{qsl("off-shoulder"),qsl("naked"),qsl("open"),qsl("unworn")},false},
            {{qsl("see-through"),qsl("wet"),qsl("backless"),qsl("sleeveless")},false},
            {{qsl("crotchless"),qsl("double-breasted"),qsl("side slit")},false},
            {{qsl("fur-trimmed"),qsl("lace-trimmed")},false},
            {{qsl("ribbon-trimmed"),qsl("gold-trimmed")},false},
        },
        nullptr, 0, {},
        { QString{}, QString{}, QString{}, QString{}, QString{}, QString{} },
        typeGroup,
        false,
        { 0, 0, 0, 0, 0, 0 });
    // "striped" and "gradient" describe a pattern of *several* colours, so they
    // turn the colour column into a queue: "blue and white striped panties",
    // "white to blue gradient pants".
    widget->setMultiColorTriggers({qsl("striped"),qsl("gradient")});
    // With no garment type chosen, a modifier composes its standalone tag:
    // [black] + [ribbon-trimmed] -> "black ribbon trim". The modifier column is
    // also read backwards when editing, so [black] [ribbon trim] lights the
    // ribbon-trimmed button again.
    widget->setStandaloneModifiers(clothesStandaloneModifierForms());
    // A generic old type is not a modifier: replacing it with a concrete type
    // keeps only the descriptors ("checkered clothes" -> "checkered apron").
    widget->setReplaceableTypePrefixWords(genericGarmentWords());
    // The modifier column is a little wider than the bare captions ask for: the
    // two-column sections (naked / open / unworn, crotchless / double-breasted /
    // side slit) and the long trims must not squeeze the labels.
    for (QPushButton* button : widget->findChildren<QPushButton*>())
        if (button->text() == qsl("torn") || button->text() == qsl("naked")
            || button->text() == qsl("off-shoulder")
            || button->text() == qsl("see-through") || button->text() == qsl("crotchless")
            || button->text() == qsl("fur-trimmed") || button->text() == qsl("ribbon-trimmed"))
            button->setMinimumWidth(126);

    // A type and its children are one garment here: the menu writes "halter
    // dress", so the dress button lights up, and a click on it must clear it.
    // (current, requested): only a child spelling that is already composed makes
    // the parent a toggle-off; picking a child of the composed parent switches.
    widget->setTypeFamily([](const QString& current,const QString& requested){
        // A captured singular alias is shown by the thighhighs button, but the
        // button itself is the plural spelling. Clicking it edits thighhigh ->
        // thighhighs (reverse direction); the singular is never a selectable
        // add-widget type, so thighhighs can never be switched to it.
        if(current==qsl("thighhigh")&&requested==qsl("thighhighs"))
            return false;
        return clothesTypeIsA(current,requested);
    });
    // The type list reads tags before the buttons do, exactly as it did when it
    // was the only control here.
    auto* clothesList = new ClothesList(widget,taglistwidget);
    addControl(clothesList);

    // A choice made in one of the menus clears the plain type buttons that are
    // still ticked: they live in another button group, so nothing else would.
    const auto clearPlainTypes = [typeGroup]{
        for(QAbstractButton* button : typeGroup->buttons())
            button->setChecked(false);
    };

    // One grid for every garment category: the four macro columns hold
    // head/legwear, upper/lower body, feet/full body and accessories, and the two
    // macro rows start at the same height. Without the shared grid, each
    // section followed its own height, so `legwear` could start halfway down
    // while `lower body` started at the top.
    auto* blockGrid = new QGridLayout;
    blockGrid->setContentsMargins(0,0,0,0);
    blockGrid->setHorizontalSpacing(14);
    blockGrid->setVerticalSpacing(8);
    QVector<SecondaryButton*> menuButtons;
    for(int index=0;index<areas.size()&&index<int(std::size(kClothesAreaLayout));++index){
        const clothesAddArea& area = areas[index];
        const clothesAreaLayout& layout = kClothesAreaLayout[index];
        const int columns = layout.columns;
        const int rows = (area.buttons.size()+columns-1)/columns;
        auto* grid = new QGridLayout;
        grid->setContentsMargins(0,0,0,0);
        grid->setSpacing(1);
        int position = 0;
        for(const clothesAddButton& entry : area.buttons){
            const QString tag = QString::fromUtf8(entry.tag);
            QWidget* control = nullptr;
            if(entry.kind == 'B'){
                control = clothesPlainButton(tag,widget,typeGroup,entry.display);
            }else{
                auto* button = clothesMenuButton(tag,entry.kind,widget,entry.display);
                menuButtons.push_back(button);
                // A control of the page (it writes tags itself), not of the dialog.
                registerControl(button);
                button->teConnect(teCallbackType::edit,clearPlainTypes);
                control = button;
            }
            grid->addWidget(control,position%rows,position/rows);
            ++position;
        }
        // The heading and its grid stay together as one block, and the block is
        // pinned to the top of its grid cell: the row height is the tallest block
        // in it, and the others must not stretch their label away from the buttons.
        auto* block = new QWidget(widget);
        auto* blockLayout = new QVBoxLayout(block);
        blockLayout->setContentsMargins(0,0,0,0);
        blockLayout->setSpacing(1);
        blockLayout->addWidget(makeSectionHeading(QString::fromUtf8(area.heading),block));
        blockLayout->addLayout(grid);
        blockGrid->addWidget(block,layout.row,layout.column,Qt::AlignTop);
    }
    // One built section for the whole category grid; addBuiltSection() resets the
    // spacing to its default single-pixel, so put the real gaps back afterwards.
    widget->addBuiltSection(blockGrid,typeGroup,QString(),1);
    blockGrid->setHorizontalSpacing(14);
    blockGrid->setVerticalSpacing(8);
    // A little air between the colour/modifier column and the garment categories:
    // with only a 1px layout spacing the two groups read as one wide grid. A plain
    // full-height rule (makeColumnSeparator() draws an 18px tick, right for a
    // toolbar but not for a column that is 600px tall).
    if(auto* box=qobject_cast<QHBoxLayout*>(widget->content_layout)){
        auto* host=new QWidget(widget);
        host->setFixedWidth(9);
        auto* sepLayout=new QHBoxLayout(host);
        sepLayout->setContentsMargins(4,4,4,4);
        sepLayout->setSpacing(0);
        auto* line=new QFrame(host);
        line->setFixedWidth(1);
        line->setStyleSheet(QStringLiteral("QFrame{background:#4c399e;border:none;}"));
        sepLayout->addWidget(line);
        box->insertWidget(1,host);
    }
    // Both columns keep their content at the top. The colour column is taller than
    // the category grid; without the stretch its spare height would be spread
    // between the modifier sections.
    for(QVBoxLayout* column : widget->columns)
        column->addStretch(1);
    // The add widget edits one tag at a time: its type buttons light for that tag
    // and for nothing else (a "skirt" somewhere else in the list is irrelevant).
    // They also *select* the type instead of writing the tag list: `+` is what
    // turns the colour / modifier / type composition into a tag.
    for(SecondaryButton* button : menuButtons){
        button->setPaletteMode(true);
        button->setComposeSink([widget](const QString& tag,bool toggle){
            widget->chooseComposedType(tag,toggle);
        });
        // §1.13: a menu opened from a reftag edits that tag's type. The rule
        // lives in the list (it owns "what is this tag's type" and how a tag is
        // rewritten); the button only knows the gesture and which spelling its
        // menu stands for.
        button->setTagRewrite([clothesList](std::shared_ptr<teTag> tag,const QString& family,
                                            const QStringList& tags){
            return clothesList->retag(tag,family,tags);
        });
    }
    connect(widget,&colorsWidget::editingTagChanged,this,[menuButtons](const QString& tagText){
        for(SecondaryButton* button : menuButtons)
            button->setCaptureFromTag(tagText);
    });
    // §1.13: hovering a tag in the list previews the menu of its type right there.
    new ClothesHoverPreview(this,menuButtons,this);

    // Animal ears are an accessory type (`ears` + its menu, in the add widget);
    // a separate Ears_Buttongroup would claim "X ears" a second time and draw
    // two links for one tag.
}


namespace {

/**
 * @brief The generic `object insertion`: captured, never offered.
 *
 * `object insertion` is a danbooru tag the software does not recommend, but old
 * pictures still contain it. The button therefore claims it (so it can be seen
 * and switched off through the button) while its menu only offers the specific
 * spellings. Any of those - or an insertion site the editor does recommend
 * (`vaginal`, `anal`, `large insertion`) - retires the generic tag, whichever of
 * the two is read first.
 */
struct ObjectInsertionButton : public SecondaryButton
{
    ObjectInsertionButton()
        : SecondaryButton(QStringLiteral(":/secondarymenu/object_insertion_menu.ui"),
                          QStringLiteral("(object insertion)"))
    {
        setObjectName(qsl("object_insertion"));
        setMaxCaptionLines(2);
        captureList.insert(qsl("object insertion"));
    }

    TagHandling read(std::shared_ptr<teTag> tag) override
    {
        if (!tag)
            return TagHandling::NotMine;
        if (!tag->retired) {
            const QString text = static_cast<QString>(*tag);
            if (text == qsl("object insertion")) {
                // Read before the specific tags: ask the whole list, not only
                // what has been claimed so far (the scan is top to bottom).
                if (showingListHasTrigger()) {
                    if (taglistwidget)
                        taglistwidget->retire(tag);
                    return TagHandling::Consumed;
                }
            } else if (triggers().contains(text)) {
                retireGeneric();
            }
        }
        return EditorControl::read(tag);
    }

private:
    static const QSet<QString>& triggers()
    {
        static const QSet<QString> set{
            qsl("vaginal object insertion"), qsl("anal object insertion"),
            qsl("nipple object insertion"), qsl("urethral insertion"),
            qsl("vaginal"), qsl("anal"), qsl("large insertion")};
        return set;
    }

    bool showingListHasTrigger() const
    {
        if (!taglistwidget || !taglistwidget->showing_list)
            return false;
        for (const std::shared_ptr<teTag>& tag : taglistwidget->showing_list->getTags())
            if (tag && !tag->retired && triggers().contains(static_cast<QString>(*tag)))
                return true;
        return false;
    }

    void retireGeneric()
    {
        if (!taglistwidget)
            return;
        // The claim is a set; retiring a tag erases the claim it holds, so work
        // on a copy.
        const std::set<std::shared_ptr<teTag>> linked = linked_tags;
        for (const std::shared_ptr<teTag>& tag : linked)
            if (tag && !tag->retired && static_cast<QString>(*tag) == qsl("object insertion")) {
                taglistwidget->retire(tag);
                return;
            }
    }
};

} // namespace

teEditor_nsfw::teEditor_nsfw(TagListView*in_taglistwidget,QString &&name, QWidget *parent):teEditor_standard(in_taglistwidget,name, QStringLiteral("nsfw"), parent){
    // Object insertion-ish words: three columns (object / preposition / body
    // part) with the long columns split into visual categories. Sections of one
    // column still share one exclusive button group, so the composed tag has
    // one word from each column. `sectionGroups` ties them together.
    const QVector<QStringList> objectGroups{
        {qsl("penis"),qsl("erection"),qsl("penetration")},
        {qsl("cum"),qsl("slime")},
        {qsl("tentacle"),qsl("egg"),qsl("worm"),qsl("insect")},
    };
    const QVector<QStringList> prepositionGroups{
        {qsl("in"),qsl("on"),qsl("under"),qsl("onto"),qsl("inside"),
         qsl("beneath"),qsl("underneath"),qsl("at"),qsl("beside"),qsl("between")},
        {qsl("from"),qsl("through"),qsl("into"),qsl("across"),qsl("around"),
         qsl("against"),qsl("past"),qsl("toward"),qsl("towards")},
    };
    const QVector<QStringList> bodyPartGroups{
        {qsl("body"),qsl("breasts"),qsl("nipples"),qsl("stomach")},
        {qsl("pussy"),qsl("ass"),qsl("penis"),qsl("urethra"),qsl("uterus"),qsl("cervix")},
        {qsl("face"),qsl("mouth")},
        {qsl("clothes"),qsl("panties"),qsl("pantyhose"),qsl("shoes")},
    };
    QVector<QPair<QStringList,bool>> objectSections;
    QVector<QString> objectHeadings;
    QVector<int> objectColumns;
    QVector<int> objectGroupIds;
    const auto appendGroups=[&](const QVector<QStringList>& groups,
                                const QStringList& headings,int column,int groupId){
        for(int i=0;i<groups.size();++i){
            objectSections.append({groups[i],true});
            objectHeadings.append(headings.value(i));
            objectColumns.append(column);
            objectGroupIds.append(groupId);
        }
    };
    appendGroups(objectGroups,{qsl("body"),qsl("fluids"),qsl("creatures")},0,0);
    appendGroups(prepositionGroups,{qsl("position"),qsl("direction")},1,1);
    appendGroups(bodyPartGroups,{qsl("torso"),qsl("lower body / internal"),
                                  qsl("face"),qsl("clothing")},2,2);
    auto* objectWidget=new colorsWidget(std::move(objectSections),nullptr,-1,{},
                                        objectHeadings,nullptr,false,
                                        objectColumns,{},objectGroupIds);
    // Dashed gray rules between the three columns; inside a column the caption
    // hugs its group and sections are separated by a small vertical gap only.
    finishColumnLayout(objectWidget, 12, 8);
    addControl(new Object_list(objectWidget,taglistwidget));

    // Body parts: one button, three regions, and every part with variants opens
    // one more level (region -> part -> variant, four in all).
    auto* bodyParts = new SecondaryButton(
        QStringLiteral(":/secondarymenu/body_parts_menu.ui"), qsl("(body part)"));
    bodyParts->setObjectName(qsl("body_parts"));
    bodyParts->setMaxCaptionLines(2);
    // `animal penis` is a real tag but not one tqe recommends next to a species:
    // keeping it automatically gives way to any specific animal penis tag.
    bodyParts->setGenericMergeRule(qsl("animal penis"),{
        qsl("bull penis"),qsl("cat penis"),qsl("dog penis"),qsl("dolphin penis"),
        qsl("duck penis"),qsl("goat penis"),qsl("horse penis"),qsl("knotted penis"),
        qsl("pig penis"),qsl("snake penis"),qsl("spiked penis"),qsl("beaded penis")});
    addControl(bodyParts);

    addRow({{qsl("type")},{},{new teTagCheckBox({ "sex" }),
                                new teTagCheckBox({ "nude" }),
                                new teTagCheckBox({ "vaginal" }),
                                new teTagCheckBox({ "anal" }),
                                new teTagCheckBox({ "oral" })}});

    addRow({{},{},{new teTagCheckBox({ "paizuri" }),
                    new teTagCheckBox({ "footjob" }),
                    new teTagCheckBox({ "fingering" }),
                    new teTagCheckBox({ "group","group sex" })}});

    addRow({{},{},{new teTagCheckBox({"(female)", "female masturbation" }),
                    new teTagCheckBox({ "(male)", "male masturbation"  }),
                    new teTagCheckBox({ "masturbation" })}});

    // after / imminent moved down to the last row of the type block: two pure
    // secondary buttons, each grouping the tags that start with its word.
    {
        auto* after = new SecondaryButton(QStringLiteral(":/secondarymenu/after_menu.ui"),
                                          qsl("after"));
        after->setObjectName(qsl("after"));
        auto* imminent = new SecondaryButton(QStringLiteral(":/secondarymenu/imminent_menu.ui"),
                                             qsl("imminent"));
        imminent->setObjectName(qsl("imminent"));
        addRow({{},{},{after,imminent}});
    }

    addRow({{qsl("liquid")},{},{new teTagCheckBox({ "cum inside" }),
                                  new teTagCheckBox({ "lactation" }),
                                  new teTagCheckBox({ "sweat" })}});
    addRow({{},{},{new teTagCheckBox({ "facial" }),
                    new teTagCheckBox({ "bukkake" })}});

    {
        // ejaculation is an activatable secondary button: a click writes the
        // tag itself, its menu folds female ejaculation / precum / pussy juice.
        auto* ejaculation = new SecondaryButton(
            QStringLiteral(":/secondarymenu/ejaculation_menu.ui"), qsl("ejaculation"));
        ejaculation->setObjectName(qsl("ejaculation"));
        ejaculation->setOwnTag(qsl("ejaculation"));
        addRow({{},{},{ejaculation}});
    }

    // orgasm / moaning and the worked-up expressions live in the faces menu now
    // (`orgasm face` is not a danbooru tag - it is `orgasm`).

    addRow({{qsl("comic elements")},{},{new teTagCheckBox({ "trembling" }),
                                        new teTagCheckBox({ "twitching" }),
                                        new teTagCheckBox({ "heavy breathing" })}});
    addRow({{},{},{new teTagCheckBox({ "speech bubble" }),
                    new teTagCheckBox({ "sound effects" })}});
    // "text" is not a danbooru tag: the button only opens the menu of tags
    // that say what kind of text it is.
    {
        auto* textMenu = new SecondaryButton(QStringLiteral(":/secondarymenu/text_menu.ui"),
                                             qsl("(text)"));
        textMenu->setObjectName(qsl("text"));
        auto* cutaway = new SecondaryButton(QStringLiteral(":/secondarymenu/cutaway_menu.ui"),
                                            qsl("(x-ray / cross-section)"));
        cutaway->setObjectName(qsl("cutaway"));
        addRow({{},{},{textMenu, cutaway}});
    }
    {
        auto* emphasis = new SecondaryButton(
            QStringLiteral(":/secondarymenu/emphasis_lines_menu.ui"),
            qsl("(emphasis lines)"));
        emphasis->setObjectName(qsl("emphasis_lines"));
        addRow({{},{},{emphasis}});
    }

    addRow({{},{},{new teTagCheckBox({ "smalldom" }),
                    new teTagCheckBox({ "size diff","size difference" })}});

    addRow({{},{},{new teTagCheckBox({ "pregnant" }),
                    new teTagCheckBox({ "cum inflation" })}});

    // The two insertion buttons share a row: the generic one (capture only) on
    // the left, the objects that can actually be added on the right. The four
    // object buttons (riding machine / sex machine / sex toy / gaping) moved
    // into the (objects) menu with their full names.
    addRow({{qsl("object")},{},{new ObjectInsertionButton,
                    [] {
                        auto* objects = new SecondaryButton(
                            QStringLiteral(":/secondarymenu/objects_menu.ui"),
                            qsl("(objects)"));
                        objects->setObjectName(qsl("objects"));
                        objects->setMaxCaptionLines(2);
                        return objects;
                    }()}});

    addRow({{},{},{new teTagCheckBox({ "giving birth" }),
                    new teTagCheckBox({ "unbirth" })}});

    // Bestiality is one button whose menu holds the animals (and zoophilia):
    // a click writes `bestiality` itself, a menu pick adds the animal word.
    {
        auto* bestiality = new SecondaryButton(
            QStringLiteral(":/secondarymenu/bestiality_menu.ui"), qsl("bestiality"));
        bestiality->setObjectName(qsl("bestiality"));
        bestiality->setMaxCaptionLines(2);
        bestiality->setOwnTag(qsl("bestiality"));
        addControl(bestiality);
    }

    addRow({{},{},{new teTagCheckBox({"living clothes"}),
                    new teTagCheckBox({"bondage"}),
                    new teTagCheckBox({"tickling"})}});

    addRow({{},{},{new teTagCheckBox({"plant", "plant tentacles" }),
                    new teTagCheckBox({ "tentacles" }),
                    new teTagCheckBox({ "ovipositor" }),
                    new teTagCheckBox({ "egg" })}});

    // Sexual positions, in the five groups of misc/sexual positions.txt. The
    // entries are toggles: a parent position and its variant can both be on, the
    // document is explicit that no implication is implied.
    auto* positions = new SecondaryButton(
        QStringLiteral(":/secondarymenu/sexual_positions_menu.ui"),QStringLiteral("(position)"));
    positions->setObjectName(qsl("sexual_positions"));
    positions->setMaxCaptionLines(2);
    addControl(positions);

    addRow({{qsl("misc")},{},{new teTagCheckBox({ "cervical penetration" }),
                              new teTagCheckBox({ "prolapse" })}});
    addRow({{},{},{new teTagCheckBox({ "toddlercon" }),
                    new teTagCheckBox({ "diaper" })}});
    addRow({{},{},{new teTagCheckBox({"fisting"}),
                    new teTagCheckBox({"omorashi"}),
                    new teTagCheckBox({"peeing"}),
                    new teTagCheckBox({"fart"})}});
    addRow({{},{},{new teTagCheckBox({"vore"}),
                    new teTagCheckBox({"vomit"}),
                    new teTagCheckBox({"enema"}),
                    new teTagCheckBox({"scat"})}});

    addRow({{},{},{new teTagCheckBox({"guro"}),
                    new teTagCheckBox({"incest"}),
                    new teTagCheckBox({"amputee"}),
                    new teTagCheckBox({"netorare"})}});

    auto* censor = new SecondaryButton(QStringLiteral(":/secondarymenu/censor_menu.ui"),QStringLiteral("(censor)"));
    censor->setObjectName(qsl("censor"));
    addControl(censor);
}

namespace {
/// Builds the masked stylesheet for an ordinary checkable button.
///
/// The editor controls reset their own sheet to a bare `color:white;` in
/// clear() (setStyleSheetOnce). A selector-less declaration beats a type
/// selector in the same sheet, so the appended QPushButton colour rule never
/// won and inactive buttons kept showing their captions. Strip the bare colour
/// first, then append the mask rules.
QString maskedButtonSheet(const QString& original)
{
    QString base = original.trimmed();
    if(!base.contains(QLatin1Char('{'))){
        QStringList kept;
        const QStringList decls = base.split(QLatin1Char(';'), Qt::SkipEmptyParts);
        for(const QString& decl : decls){
            if(decl.trimmed().startsWith(QStringLiteral("color"), Qt::CaseInsensitive))
                continue;
            kept.append(decl.trimmed() + QLatin1Char(';'));
        }
        base = kept.join(QLatin1Char(' '));
    }else{
        static const QRegularExpression bareColor(
            QStringLiteral("(?<![\\w-])color\\s*:\\s*[^;{}]+;?"));
        base.remove(bareColor);
    }
    return base + QStringLiteral("\nQPushButton{color:rgba(0,0,0,0);}\n"
                                 "QPushButton:checked{color:#ffffff;}\n");
}
}

void teEditor_nsfw::setTextMasked(bool masked)
{
    m_textMasked=masked;
    setProperty("nsfwTextMasked",masked);
    // The big four letters of the title disappear while the title button keeps
    // its geometry and fold behaviour. The stylesheet makes the text transparent
    // instead of clearing it, so text() still reads "nsfw".
    editor_switch->setProperty("nsfwTitleMasked",masked);
    // An inline transparent colour is reliable for the gradient title across
    // Qt's stylesheet cache; clearing it restores the accent rule from editor.qss.
    editor_switch->setStyleSheet(masked ? QStringLiteral("color: rgba(0,0,0,0);")
                                       : QString());
    editor_switch->update();
    if(!content)
        return;
    for(QPushButton* button:content->findChildren<QPushButton*>()){
        if(!button)
            continue;
        if(qobject_cast<SecondaryButton*>(button)){
            // SecondaryButton paints its own wrapped caption; paintEvent checks
            // this property and leaves an active/captured button fully visible.
            // Its secondary menus get the same mask for their inactive entries.
            static_cast<SecondaryButton*>(button)->setNsfwMenuTextMasked(masked);
        }else if(button->isCheckable()){
            // Ordinary checkable controls keep their text and checked state.
            // Only the inactive ones are painted transparent: the appended
            // :checked rule keeps a captured button's caption visible.
            button->setProperty("nsfwMasked",masked);
            if(masked){
                if(!button->property("nsfwMaskApplied").toBool()){
                    button->setProperty("nsfwOriginalStyle",button->styleSheet());
                    button->setProperty("nsfwMaskApplied",true);
                }
                const QString original=button->property("nsfwOriginalStyle").toString();
                button->setStyleSheet(maskedButtonSheet(original));
            }else if(button->property("nsfwMaskApplied").toBool()){
                button->setStyleSheet(button->property("nsfwOriginalStyle").toString());
                button->setProperty("nsfwMaskApplied",false);
            }
        }
        button->update();
    }
}

void teEditor_nsfw::clear()
{
    teEditor_standard::clear();
    if(m_textMasked)
        setTextMasked(true);
}
