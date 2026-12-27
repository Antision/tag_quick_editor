#include "tetagdisplaywidget.h"
#include "func.h"
#include "tetaglistwidget.h"
#include "qflowlayout.h"

#include <QApplication>

namespace {

/// The tag list draws its words at this point size (see teTagListWidget).
constexpr int kTagListWordPointSize = 15;

/// The measured font size must have the same origin as the font actually rendered by teWordWidgetBase: QSS only covers the font size,
/// family/weight inherits the global (in the real program, it is QApplication::font() = Ubuntu Light).
/// Using QFont (family) cold start will return the word weight to Regular, and if the width and height are miscalculated, the word will wrap.
QFont wordFont(int pointSize)
{
    QFont f = QApplication::font();
    f.setPointSize(pointSize);
    return f;
}

constexpr int kHorizontalMargin = 6;
constexpr int kVerticalMargin = 4;
constexpr int kGap = 6;          ///< distance to the tag the popup belongs to

namespace {
/// Scrolls `editor` so that its cursor sits in the middle of the viewport.
void centerEditorCursor(QPlainTextEdit* editor)
{
    if(!editor)
        return;
    editor->centerCursor();                     // vertical part
    QScrollBar* bar = editor->horizontalScrollBar();
    // cursorRect() is in viewport coordinates, the scrollbar in content ones.
    const int cursorInContent = editor->cursorRect().center().x()+bar->value();
    bar->setValue(cursorInContent-editor->viewport()->width()/2);
}
}

/// Opacity while the popup only follows the pointer: at full opacity it swallowed
/// the clicks and wheel events meant for the list behind it.
constexpr qreal kIdleOpacity = 0.3;

QScreen* screenAt(const QPoint& globalPos)
{
    if (QScreen* screen = QGuiApplication::screenAt(globalPos))
        return screen;
    return QGuiApplication::primaryScreen();
}

/**
 * @brief A word inside the popup.
 *
 * The base class moves itself while the mouse is dragged and reorders the tag
 * from widget geometry, which cannot work once the tag wraps onto several
 * lines. Here the QFlowLayout owns the position (the word reorderer drives it)
 * and every mouse event is forwarded to the popup so the whole tag can still be
 * dragged like in the tag list.
 */
class teDisplayWord : public teWordWidgetBase {
public:
    explicit teDisplayWord(teWord& wordCore) : teWordWidgetBase(wordCore) {}
    void mousePressEvent(QMouseEvent* event) override {
        if (auto* tag = qobject_cast<teTagDisplayWidget*>(parentWidget()))
            tag->mousePressEvent(event);
    }
    void mouseMoveEvent(QMouseEvent* event) override {
        if (auto* tag = qobject_cast<teTagDisplayWidget*>(parentWidget()))
            tag->mouseMoveEvent(event);
    }
    void mouseReleaseEvent(QMouseEvent* event) override {
        if (auto* tag = qobject_cast<teTagDisplayWidget*>(parentWidget()))
            tag->mouseReleaseEvent(event);
    }
    void mouseDoubleClickEvent(QMouseEvent* event) override {
        // The words cover the whole popup, so without this the popup never saw a
        // double click (editing a sentence tag did nothing).
        if (auto* tag = qobject_cast<teTagDisplayWidget*>(parentWidget()))
            tag->mouseDoubleClickEvent(event);
    }
};

}

teTagDisplayWidget::teTagDisplayWidget(TagDisplayOwner* owner)
    : QFrame(), m_owner(owner)
{
    // A tool window: it floats above the main window, never takes focus by being
    // shown and is not part of the window's z-order. It deliberately does *not*
    // use Qt::WindowDoesNotAcceptFocus: that flag has to be removed and added
    // again around editing, and changing a window flag re-parents the window,
    // which hides the popup and every word in it. WA_ShowWithoutActivating keeps
    // the focus where it is just as well.
    setWindowFlags(Qt::Tool|Qt::FramelessWindowHint|Qt::NoDropShadowWindowHint);
    setAttribute(Qt::WA_ShowWithoutActivating);
    setObjectName(QStringLiteral("tagDisplay"));
    setFocusPolicy(Qt::StrongFocus);

    m_flow = new QFlowLayout(this,kHorizontalMargin,8,4);
    m_flow->setContentsMargins(kHorizontalMargin,kVerticalMargin,kHorizontalMargin,kVerticalMargin);

    // Reuse the flow layout reorderer so a word can be dragged onto another line.
    m_wordReorderer = new QFlowLayoutReorderer(m_flow,this,this);
    connect(m_wordReorderer,&QFlowLayoutReorderer::reordered,this,&teTagDisplayWidget::syncWordOrderFromLayout);
}

teTagDisplayWidget::~teTagDisplayWidget()
{
    deleteWordWidgets();
    m_source = nullptr;
    core.reset();
}

void teTagDisplayWidget::deleteWordWidgets()
{
    const QList<teWordWidgetBase*> words = findChildren<teWordWidgetBase*>();
    for (teWordWidgetBase* word : words)
        word->core = nullptr;       // ~teWordBase must not clear core->widget
    for (teWordWidgetBase* word : words)
        delete word;
}

void teTagDisplayWidget::readCore(std::shared_ptr<teTag> in_core)
{
    if (core == in_core) {
        load();
        return;
    }
    if (core)
        core->teDisconnect(this);
    core = in_core;
    if (core){
        core->teConnect(teCallbackType::edit,this,&teTagDisplayWidget::load);
        core->teConnect(teCallbackType::edit_with_layout,this,&teTagDisplayWidget::load);
    }
    load();
}

bool teTagDisplayWidget::isCoreStillListed() const
{
    // Holding the shared_ptr keeps the tag object alive, but a merge moves (and
    // deletes) its word cores and takes the tag out of the list. Anything that
    // touches the words - dragging one, editing one - has to ask first, otherwise
    // it works on freed word cores.
    if (!core)
        return false;
    if (!m_owner)
        return false;
    teTagList* list = m_owner->shownList();
    if (!list)
        return false;
    return list->find(core) >= 0;
}

void teTagDisplayWidget::load()
{
    if (!core)
        return;

    // The tag list owns the real word widgets; ours are a magnified copy.
    deleteWordWidgets();

    const int pointSize = displayPointSize();
    const QString style = QStringLiteral("teTagDisplayWidget{background-color:#2b2b2b;border:1px solid #6b6b6b;}"
                                         "teWordWidgetBase{font-size:%1pt;color:white;background:transparent;}"
                                         "teWordWidgetBase:hover{border:1px solid #21ffbd;}")
                              .arg(pointSize);
    setStyleSheet(style);

    for (teWord* wordCore : core->words) {
        auto* word = new teDisplayWord(*wordCore);
        word->setParent(this);
        word->setMaximumHeight(QWIDGETSIZE_MAX);       // undo the 27px tag-list cap
        word->setSizePolicy(QSizePolicy::Fixed,QSizePolicy::Fixed);
        if (core->type == teTag::sentence) {
            // A sentence cannot be reordered word by word, so it may as well wrap.
            // A *fixed* width is what makes it work: with only min/max the flow
            // layout still used the label's unwrapped sizeHint, so the popup grew
            // to that width while the label stayed at the maximum - the text
            // wrapped into the left half with the right half empty.
            word->setWordWrap(true);
            word->setFixedWidth(sentenceWordWidth());            word->setAlignment(Qt::AlignLeft|Qt::AlignVCenter);
        }
        // While the inline editor is open it covers the popup: the words must not
        // shine through below it (a wrapped tag would otherwise show its second
        // and later lines next to the editor).
        if (m_editor)
            word->hide();
        else
            word->show();
        connect(word,&teWordWidgetBase::mouseDoubleClicked,this,[this](teWordWidgetBase* clicked){
            startEditing(clicked);
        });
        m_flow->addWidget(word);
        m_wordReorderer->attach(word);
    }

    // Natural single-line width: the width the popup *would* like to have, capped
    // when it is placed (see placeNextTo()). It deliberately does not setFixedSize()
    // here: that also set the popup's *minimum* width, so for a long tag the popup
    // stayed as wide as the whole line no matter what maximum was applied later -
    // which is why a long tag (and a long sentence) kept its empty right half.
    const QFontMetrics metrics(wordFont(pointSize));
    int natural = 2*kHorizontalMargin;
    for (teWord* wordCore : core->words)
        natural += metrics.horizontalAdvance(wordCore->text) + 8;
    m_naturalWidth = std::max(natural,60);

    // Lay the words out *now*. Qt defers a layout pass while the widget is hidden
    // and skips it again when a resize does not change the size, so a freshly
    // built word kept whatever geometry show() had given it until something else
    // ran the layout - which is what made the first word sit on a line of its own
    // at the very top until a drag "fixed" it. placeNextTo() also ends with this.
    if (isVisible()&&!m_lastAnchor.isNull())
        placeNextTo(m_lastAnchor);              // reloaded while shown: refit
    else
        layOutNow();
}

void teTagDisplayWidget::layOutNow()
{
    m_flow->invalidate();
    m_flow->setGeometry(rect());
}

int teTagDisplayWidget::displayPointSize() const
{
    if (core && core->type == teTag::sentence)
        return kTagListWordPointSize;           // sentences must not get bigger
    return int(kTagListWordPointSize * 1.5);
}

void teTagDisplayWidget::showFor(teTagWidgetBase* source,const QPoint& anchor)
{
    if (!source || !source->core)
        return;
    if (m_editor)
        finishEditing(true);                   // keep what was typed when switching tag

    m_source = source;
    readCore(source->core);
    showIdle();
    placeNextTo(anchor);
    show();
    layOutNow();                                // exact geometry once it is mapped
    raise();
}

void teTagDisplayWidget::showForCore(std::shared_ptr<teTag> tagCore,const QPoint& anchor)
{
    if (!tagCore)
        return;
    if (m_editor)
        finishEditing(true);                   // keep what was typed when switching tag

    m_source = nullptr;                         // no widget behind this row
    readCore(tagCore);
    showIdle();
    placeNextTo(anchor);
    show();
    layOutNow();                                // exact geometry once it is mapped
    raise();
}

void teTagDisplayWidget::showIdle()
{
    // Translucent while it just hangs next to the tag, so that clicks and wheel
    // events reach the list behind it. Clicking it (or dragging a word) makes it
    // opaque, see setOpaque().
    setWindowOpacity(kIdleOpacity);
    // Watch the application while it is up, so a click anywhere outside it and
    // outside the tag list closes it.
    if (qApp && !m_watching){
        qApp->installEventFilter(this);
        m_watching=true;
    }
}

void teTagDisplayWidget::setOpaque()
{
    if (!qFuzzyCompare(windowOpacity(),qreal(1.0)))
        setWindowOpacity(1.0);
}

bool teTagDisplayWidget::eventFilter(QObject* watched,QEvent* event)
{
    // Keys of the inline editor: Enter accepts, Escape cancels. A QPlainTextEdit
    // would otherwise insert a newline.
    if (m_editor&&watched==m_editor&&event->type()==QEvent::KeyPress){
        const int key = static_cast<QKeyEvent*>(event)->key();
        if (key==Qt::Key_Return||key==Qt::Key_Enter){
            finishEditing(true);
            return true;
        }
        if (key==Qt::Key_Escape){
            finishEditing(false);
            return true;
        }
        // One line of text: the arrows are the editor's own begin/end keys
        // (there is no suggestion list here).
        if (key==Qt::Key_Up||key==Qt::Key_Down){
            auto* plain = static_cast<QPlainTextEdit*>(m_editor);
            QTextCursor cursor = plain->textCursor();
            if (key==Qt::Key_Up)
                cursor.movePosition(QTextCursor::StartOfBlock);
            else
                cursor.movePosition(QTextCursor::EndOfBlock);
            plain->setTextCursor(cursor);
            return true;
        }
        return QWidget::eventFilter(watched,event);
    }
    // Escape cancels the pending edit wherever it arrives; every other close
    // path (outside click, wheel, switching tag, hiding the popup) commits in
    // finishEditing(true) / hideDisplay(). Watch this before the outside-press
    // branch so Escape on the view while the editor owns focus does not count
    // as "close and keep".
    if (m_editor&&event->type()==QEvent::KeyPress
        &&static_cast<QKeyEvent*>(event)->key()==Qt::Key_Escape){
        finishEditing(false);
        return true;
    }
    if (event->type()!=QEvent::MouseButtonPress&&event->type()!=QEvent::Wheel)
        return QWidget::eventFilter(watched,event);
    const QPoint global = (event->type()==QEvent::MouseButtonPress)
                              ? static_cast<QMouseEvent*>(event)->globalPosition().toPoint()
                              : QCursor::pos();
    if (frameGeometry().contains(global))
        return QWidget::eventFilter(watched,event);     // our own event
    QWidget* under = QApplication::widgetAt(global);
    if (!under)
        return QWidget::eventFilter(watched,event);     // cannot tell where it landed
    if (m_owner&&m_owner->ownsWidget(under))
        return QWidget::eventFilter(watched,event);     // a click in the tag list
    hideDisplay();
    return QWidget::eventFilter(watched,event);
}

int teTagDisplayWidget::maxContentWidth() const
{
    // The popup never grows wider than a third of the screen it appears on.
    QScreen* screen = screenAt(QCursor::pos());
    const int screenWidth = screen?screen->availableGeometry().width():1200;
    return std::max(240,screenWidth/3);
}

int teTagDisplayWidget::sentenceWordWidth() const
{
    // While the popup is on screen *its* width is the truth - deriving the label
    // from the popup is what stops the two from disagreeing (the empty right half
    // came from the label being sized from one screen while the popup was sized
    // from another). Before the popup exists there is nothing to measure, so the
    // cap is used and fitWrappedSentence() corrects it right after placement.
    // Both margin pairs are taken from Qt instead of guessed: guessing left the
    // layout's minimum 2px above the popup's maximum, and a minimum wins.
    const QMargins flow = m_flow->contentsMargins();
    const QMargins own = contentsMargins();
    const int horizontal = flow.left()+flow.right()+own.left()+own.right();
    return std::max(80,(isVisible()?width():maxContentWidth())-horizontal);
}

void teTagDisplayWidget::fitWrappedSentence()
{
    if (!core||core->type!=teTag::sentence)
        return;
    // Twice: narrowing the label can change the popup's height, and with it the
    // width the label should take.
    for (int pass=0;pass<2;++pass){
        const int wanted = sentenceWordWidth();
        bool changed = false;
        for (teWordWidgetBase* word : findChildren<teWordWidgetBase*>()){
            if (word->wordWrap()&&word->width()!=wanted){
                word->setFixedWidth(wanted);
                changed = true;
            }
        }
        adjustSize();
        if (!changed)
            break;
    }
}

void teTagDisplayWidget::placeNextTo(const QPoint& anchor)
{
    m_lastAnchor = anchor;
    // The popup belongs to the right of the tag (the user asked for the right
    // edge of the list), flipping to its left when that would leave the screen.
    const QScreen* screen = screenAt(anchor);
    const QRect available = screen?screen->availableGeometry():QRect(anchor,QSize(800,600));
    // Never wider than a third of the screen the popup is placed on.
    const int maxWidth = std::max(240,available.width()/3);
    const int wanted = std::clamp(std::min(m_naturalWidth,maxWidth),120,maxWidth);
    // setMinimumWidth(0) as well: nothing may keep the popup wide once the cap
    // shrinks, otherwise a leftover minimum makes the cap ineffective.
    setMinimumWidth(0);
    setMaximumWidth(maxWidth);
    const QFontMetrics metrics(wordFont(displayPointSize()));
    const int height = std::max(m_flow->heightForWidth(wanted),
                                metrics.height()+2*kVerticalMargin);
    resize(wanted,height);
    fitWrappedSentence();                       // a wrapped sentence fills the popup
    layOutNow();                                // positions every word, first one included
    int x = anchor.x()+kGap;
    if (x + width() > available.right())
        x = anchor.x() - width() - kGap;        // flip to the left of the anchor
    x = std::clamp(x,available.left(),std::max(available.left(),available.right()-width()));
    const int y = std::clamp(anchor.y() - height/2,
                             available.top(),
                             std::max(available.top(),available.bottom()-height));
    move(x,y);
}

void teTagDisplayWidget::hideDisplay()
{
    if (m_editor)
        finishEditing(true);                    // closing keeps the typed text (Esc cancels)
    if (m_watching&&qApp){
        qApp->removeEventFilter(this);
        m_watching=false;
    }
    hide();
    m_source = nullptr;
    if (core)
        core->teDisconnect(this);
    core.reset();
}

void teTagDisplayWidget::leaveEvent(QEvent* event)
{
    Q_UNUSED(event);
    if(m_pointerLeft)
        m_pointerLeft();
}

void teTagDisplayWidget::mousePressEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton)
        return;
    if (!isCoreStillListed()) {
        hideDisplay();                          // its tag was merged away
        return;
    }
    // Clicking the popup (or one of its words: those forward their events here)
    // also selects the tag it shows, so the list view follows.
    if (m_owner)
        m_owner->setSelectCurrentCore(core);
    setOpaque();                                // clicked: show it at full opacity
    m_pressGlobal = event->globalPosition().toPoint();
    m_draggingTag = false;
    if (m_source) {
        m_grabOffsetY = m_pressGlobal.y() - m_source->mapToGlobal(QPoint(0,0)).y();
        // Give the source tag focus so the tag list keeps its selection in sync.
        m_source->setFocus();
    }
}

void teTagDisplayWidget::mouseMoveEvent(QMouseEvent* event)
{
    if (!m_source || !(event->buttons() & Qt::LeftButton))
        return;
    const QPoint global = event->globalPosition().toPoint();
    if (!m_draggingTag) {
        if ((global - m_pressGlobal).manhattanLength() < QApplication::startDragDistance())
            return;
        m_draggingTag = true;
        setOpaque();                            // dragging a tag: full opacity
        if (m_editor)
            finishEditing(true);       // keep the text when leaving the editor
    }

    if (QWidget* container = m_source->parentWidget()) {
        const int newY = container->mapFromGlobal(global).y() - m_grabOffsetY;
        m_source->move(m_source->x(),newY);
    }
    placeNextTo(global);                // the popup follows the pointer
    raise();
}

void teTagDisplayWidget::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton)
        return;
    if (m_draggingTag && m_source && m_owner) {
        m_draggingTag = false;
        teTagWidgetBase* source = m_source;
        hideDisplay();                  // destroys nothing the reorder needs
        // Same entry point the tag itself uses when it is dropped.
        m_owner->tagDragged(source,event->modifiers());
    }
}

void teTagDisplayWidget::mouseDoubleClickEvent(QMouseEvent* event)
{
    if (!core)
        return;
    if (core->type == teTag::sentence) {
        // Sentences are edited in the plain text window of the tag list.
        const std::shared_ptr<teTag> tagCore = core;
        hideDisplay();
        if (m_owner)
            m_owner->tagEditCore(tagCore);
        return;
    }
    // The word under the pointer is the one to preselect; a double click next to
    // the words (on the border of the popup) selects the whole tag. The position
    // is taken from the *global* one: the event may have been forwarded by a word,
    // in which case its local position belongs to that word.
    teWordWidgetBase* clicked = nullptr;
    if (QWidget* under = childAt(mapFromGlobal(event->globalPosition().toPoint()))) {
        clicked = qobject_cast<teWordWidgetBase*>(under);
        if (!clicked)
            clicked = qobject_cast<teWordWidgetBase*>(under->parentWidget());
    }
    startEditing(clicked);
}

void teTagDisplayWidget::startEditing(teWordWidgetBase* clickedWord)
{
    if (!core || m_editor)
        return;
    if (!isCoreStillListed()) {
        hideDisplay();                          // its tag was merged away
        return;
    }
    setOpaque();                                // editing: do not dim the text
    // The editor needs the keyboard focus: the popup is shown without activating
    // (that is what kept the focus in the list), so it asks for it explicitly now.
    activateWindow();

    // A QPlainTextEdit, not a QLineEdit: QLineEdit always scrolls to the very
    // right end of the text, so a word clicked late in a long tag ended up
    // squeezed against the right border. centerCursor() puts it in the middle,
    // which is what makes editing a long tag bearable.
    auto* editor = new QPlainTextEdit(this);
    m_editor = editor;
    editor->setStyleSheet(QStringLiteral("QPlainTextEdit{font-size:%1pt;color:white;"
                                         "background-color:#101010;border:1px solid #12b594;}")
                              .arg(displayPointSize()));
    editor->setLineWrapMode(QPlainTextEdit::NoWrap);
    editor->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    editor->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    editor->setFrameShape(QFrame::NoFrame);
    editor->setPlainText(*core);
    m_editorInitialText=editor->toPlainText();
    const QFontMetrics metrics(editor->font());
    editor->setGeometry(QRect(rect().left()+2,rect().top()+2,
                             std::max(40,rect().width()-4),metrics.height()+8));
    editor->show();
    editor->setFocus();
    editor->installEventFilter(this);           // Enter accepts, Escape cancels
    // The editor covers the whole popup, so the words go away while it is open.
    hideWordWidgets();

    int index = -1;
    if (clickedWord && clickedWord->core) {
        for (int i = 0; i < core->words.size(); ++i) {
            if (core->words[i] == clickedWord->core) {
                index = i;
                break;
            }
        }
    }
    QTextCursor cursor = editor->textCursor();
    if (index >= 0) {
        const int start = wordOffsetInText(index);
        cursor.setPosition(start);
        cursor.setPosition(start+clickedWord->core->text.size(),QTextCursor::KeepAnchor);
    }else{
        cursor.select(QTextCursor::Document);   // the whole tag
    }
    editor->setTextCursor(cursor);
    // Put the clicked word in the middle of the view. centerCursor() only centers
    // vertically (it is meant for typewriter scrolling), so the horizontal part is
    // done on the scrollbar - and again on the next event loop turn, because the
    // scrollbars only exist once the editor has been laid out.
    centerEditorCursor(editor);
    QTimer::singleShot(0,editor,[editor]{
        centerEditorCursor(editor);
    });
}

void teTagDisplayWidget::finishEditing(bool accept)
{
    if (!m_editor)
        return;
    QPlainTextEdit* editor = m_editor;
    m_editor = nullptr;                     // never re-enter through the signals
    editor->removeEventFilter(this);
    editor->disconnect(this);
    const QString text = editor->toPlainText();
    const bool typed = text != m_editorInitialText;
    m_editorInitialText.clear();
    editor->hide();
    editor->deleteLater();
    showWordWidgets();                      // the words are back (editor is gone)

    if (accept && typed && core && m_owner && text != static_cast<QString>(*core)
        && isCoreStillListed())
        m_owner->tagEdit(core,text);        // dedupe + undo + editors, all in one place
    // The edit signal normally rebuilds the words (edit_with_layout -> load), but
    // the popup that is being edited must show the new text even when that signal
    // is suppressed or the tag was rewritten in place - the list already shows it.
    if (accept && core)
        load();
}

int teTagDisplayWidget::wordOffsetInText(int index) const
{
    if (!core)
        return 0;
    const bool sentence = (core->type == teTag::sentence);
    QString out;
    for (int i = 0; i < core->words.size(); ++i) {
        const QString word = core->words[i]->text;
        if (i == index)
            return out.size();
        out += word;
        if (sentence) {
            out += QLatin1Char(' ');
            continue;
        }
        const QString next = (i + 1 < core->words.size()) ? core->words[i+1]->text : QString();
        const bool open = (word == QLatin1String("(") || word == QLatin1String("\\("));
        const bool close = (next == QLatin1String(")") || next == QLatin1String(")\\)"));
        if (!open && !close)
            out += QLatin1Char(' ');
    }
    return out.size();
}

void teTagDisplayWidget::worddroped(teWordWidgetBase* in_word,int xpos)
{
    Q_UNUSED(in_word);
    Q_UNUSED(xpos);
    // Word order is maintained by the flow layout reorderer; the tag list's
    // geometry based reordering cannot work across wrapped lines.
    syncWordOrderFromLayout();
}

void teTagDisplayWidget::hideWordWidgets()
{
    for (teWordWidgetBase* word : findChildren<teWordWidgetBase*>())
        word->hide();
}

void teTagDisplayWidget::showWordWidgets()
{
    for (teWordWidgetBase* word : findChildren<teWordWidgetBase*>())
        word->show();
}

void teTagDisplayWidget::syncWordOrderFromLayout()
{
    if (!core)
        return;
    if (!isCoreStillListed()) {
        // The tag was merged away while the drag was running: its word cores now
        // belong to (or were deleted by) the surviving tag, so the order must not
        // be written anywhere.
        hideDisplay();
        return;
    }

    QList<teWord*> ordered;
    for (int i = 0; i < m_flow->count(); ++i) {
        if (auto* word = dynamic_cast<teWordWidgetBase*>(m_flow->itemAt(i)->widget())) {
            if (word->core && core->words.contains(word->core) && !ordered.contains(word->core))
                ordered.append(word->core);
        }
    }
    for (teWord* wordCore : core->words)
        if (!ordered.contains(wordCore))
            ordered.append(wordCore);
    if (ordered == core->words)
        return;
    core->words = ordered;

    std::shared_ptr<teTag> tag = core;
    TagDisplayOwner* owner = m_owner;
    if (!owner)
        return;
    const QString text = static_cast<QString>(*core);
    // Deferred on purpose: applying the edit rebuilds our word widgets, and
    // doing that synchronously would delete the widget that is still handling
    // the mouse release inside the reorderer's event filter. The tag may be gone
    // by then (a merge), hence the check inside the lambda.
    QTimer::singleShot(0,this,[this,owner,tag,text]{
        if (core != tag || !isCoreStillListed()) {
            if (core == tag)
                hideDisplay();
            return;
        }
        owner->tagEdit(tag,text);
    });
}

void teTagDisplayWidget::keyPressEvent(QKeyEvent* event)
{
    if (event->key() == Qt::Key_Escape) {
        hideDisplay();
        event->accept();
        return;
    }
    event->ignore();
}
