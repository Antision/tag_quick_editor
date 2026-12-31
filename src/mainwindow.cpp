#include "mainwindow.h"
#include "taglistmodel.h"
#include "litewidget2.h"
#include "windowglyphbutton.h"
#include "picturefilecaptionsource.h"
#include "tagviewhost.h"
#include "decorationeditorpage.h"
#include "wikieditorpage.h"
#include "autoeditorpage.h"
#include "wikistore.h"
#include "wikiservice.h"
#include "wikiwindow.h"
#include "wikitext.h"
#include "settingsdialog.h"
#include "connectivityoverlay.h"
#include "teselectiontaglist.h"
#include "tepicturelistview.h"
#include "ui_mainwindow.h"
#include"tepicturefile.h"
#include"teeditor_derive.h"
#include "teeditorcontrol.h"
#include "logwidget.h"
#include "imagededuplicatewindow.h"   // common/dedup:Tools -> Image Deduplication
#include "mergepairwindow.h"          // A/B pairing (MERGE-02/03)
#include "mergelevelslider.h"         // 0-3 automatic merge level above the picture list
#include "mergesession.h"             // the tag half of the merge mode (S12)
#include "mergeplan.h"
#include "pairstate_math.h"           // PairState, for the compare session
#include "litemessage.h"              // LiteWindow prompts on the dark UI
#include "provenancepopup.h"
#include "windows_frame.h"
#include "task_runner.h"
#include "svgicon.h"
#include "testyle.h"
#include "tereftaglistwidget.h"
#include "picturepathpreview.h"
#include "animations.h"
#include "datasetbrowserwindow.h"      // DS-11: Tools -> Dataset manager
#include "datasetindex.h"
#include "datasetissues.h"
#include "datasettypes.h"              // isImageExtension(): single image-format list

#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QTextStream>
#include <QTimer>
#include <QAbstractNativeEventFilter>
#include <QFrame>
#include <QHBoxLayout>
#include <QPainterPath>
#include <QRegion>
#include <QResizeEvent>
#include <QScreen>
#include <QGuiApplication>
#include <QAbstractItemView>
#include <QAbstractSpinBox>
#include <QComboBox>
#include <QCollator>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QTextEdit>

#include <memory>

QWidget* global_window;
namespace {
/**
 * @brief Keeps the input method off widgets that cannot take typing.
 *
 * QAbstractItemView turns Qt::WA_InputMethodEnabled on (its items are editable),
 * so while a tag/alias list had the keyboard, Windows kept the IME context of
 * the window alive: pressing Shift+letter started an IME composition before the
 * QShortcut could see the key (Shift+A/D/S in the alias manager). A widget that
 * gets the focus and is not a text entry drops that attribute: Qt then detaches
 * the IME context for the window. The inline editor of a list is a QLineEdit
 * child that takes the focus itself, so editing items still has the IME.
 */
class InputMethodGuard : public QObject
{
public:
    explicit InputMethodGuard(QObject* parent) : QObject(parent) {}
protected:
    bool eventFilter(QObject* watched, QEvent* event) override
    {
        switch (event->type()) {
        case QEvent::FocusIn:
        // A mouse press on an editable item view turns WA_InputMethodEnabled
        // back on while Qt handles the press, so the attribute has to be
        // cleared around every click as well, not only on focus (clicking an
        // alias row otherwise brings the IME back).
        case QEvent::MouseButtonPress:
        case QEvent::MouseButtonRelease:
        case QEvent::MouseButtonDblClick:
        case QEvent::KeyPress:
            if (auto* widget = qobject_cast<QWidget*>(watched))
                clearFor(widget);
            break;
        default:
            break;
        }
        return QObject::eventFilter(watched, event);
    }
private:
    /// Clears the "this widget takes input methods" claim on `widget` and on the
    /// non-text ancestors that carry it (a click arrives at the viewport, while
    /// the attribute sits on the item view above it). A text field in the chain
    /// wins: its IME stays.
    static void clearFor(QWidget* widget)
    {
        for (QWidget* w = widget; w; w = w->parentWidget()) {
            if (acceptsTyping(w))
                return;
            // An item view may have the attribute off right now and Qt turns it
            // on while it handles this very event (that is what a click on a
            // row does), so the queued settle is scheduled for views even when
            // the attribute is currently clear.
            const bool view = qobject_cast<QAbstractItemView*>(w) != nullptr;
            if (!view && !w->testAttribute(Qt::WA_InputMethodEnabled))
                continue;
            if (w->testAttribute(Qt::WA_InputMethodEnabled))
                w->setAttribute(Qt::WA_InputMethodEnabled, false);
            // Qt's own handling of the event turns the attribute back on for an
            // editable item view; settle it again once the event was delivered.
            QTimer::singleShot(0, w, [w]() {
                if (!acceptsTyping(w) && w->testAttribute(Qt::WA_InputMethodEnabled))
                    w->setAttribute(Qt::WA_InputMethodEnabled, false);
            });
        }
    }
    /// True for the widgets that really take text (line edits, text boxes,
    /// spin boxes, editable combos). Item views answer yes only through their
    /// editor; the view itself is not a text field.
    static bool acceptsTyping(QWidget* widget)
    {
        if (qobject_cast<QLineEdit*>(widget))
            return true;
        if (auto* text = qobject_cast<QTextEdit*>(widget))
            return !text->isReadOnly();
        if (auto* plain = qobject_cast<QPlainTextEdit*>(widget))
            return !plain->isReadOnly();
        if (qobject_cast<QAbstractSpinBox*>(widget))
            return true;
        if (auto* combo = qobject_cast<QComboBox*>(widget))
            return combo->isEditable();
        if (qobject_cast<QAbstractItemView*>(widget))
            return false;
        return true;
    }
};

void installInputMethodGuard()
{
    static bool installed = false;
    if (installed)
        return;
    installed = true;
    qApp->installEventFilter(new InputMethodGuard(qApp));
}
/**
 * @brief Reads ↑/↓/←/→ and Ctrl+C/V straight from the Windows key messages.
 *
 * Qt only hands a key to the widget chain when it considers the window active.
 * After the image preview (or a file dialog) has been used, Windows still
 * delivers WM_KEYDOWN to this window - the key log proves it - while Qt reports
 * no active window and drops the key: nothing moves in any list, and
 * Shift/Ctrl+↑/↓ lose their multi-selection for the same reason.
 */
class NavNativeFilter : public QAbstractNativeEventFilter
{
public:
    explicit NavNativeFilter(MainWindow* window) : m_window(window) {}

    bool nativeEventFilter(const QByteArray&, void* message, qintptr*) override
    {
        MSG* msg = static_cast<MSG*>(message);
        if (msg->message != WM_KEYDOWN)
            return false;
        if (!m_window || m_window->isMinimized())
            return false;
        // A dialog or an open menu owns the keyboard.
        if (QApplication::activeModalWidget() || QApplication::activePopupWidget())
            return false;
        QWidget* focus = QApplication::focusWidget();
        if (focus) {
            // Text editing is the text's business.
            for (QWidget* widget = focus; widget; widget = widget->parentWidget())
                if (qobject_cast<QLineEdit*>(widget) || qobject_cast<QTextEdit*>(widget)
                    || qobject_cast<QPlainTextEdit*>(widget))
                    return false;
            // Another window of the program (a settings page, the log window, the
            // dedup window, the add widget) keeps its own keys.
            if (focus->window() != m_window && focus->window() != m_window->imageWidget)
                return false;
        }
        const bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
        const bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
        Qt::KeyboardModifiers mods = Qt::NoModifier;
        if (ctrl)
            mods |= Qt::ControlModifier;
        if (shift)
            mods |= Qt::ShiftModifier;

        int key = 0;
        switch (msg->wParam) {
        case VK_UP:    key = Qt::Key_Up; break;
        case VK_DOWN:  key = Qt::Key_Down; break;
        case VK_LEFT:  key = Qt::Key_Left; break;
        case VK_RIGHT: key = Qt::Key_Right; break;
        case 'C':      if (ctrl) key = Qt::Key_C; break;
        case 'V':      if (ctrl) key = Qt::Key_V; break;
        case 'F':      if (shift || ctrl) key = Qt::Key_F; break;
        default: break;
        }
        if (!key)
            return false;
        if ((key == Qt::Key_Up || key == Qt::Key_Down)
            && (mods & (Qt::ShiftModifier | Qt::ControlModifier))) {
            // Shift/Ctrl+↑/↓ extend or keep the selection: the same walk the
            // list's own keyPressEvent does, done here for the same reason.
            m_window->moveKeyboardTargetCursor(key == Qt::Key_Up ? -1 : 1, mods);
            return true;
        }
        QKeyEvent event(QEvent::KeyPress, key, mods);
        return m_window->handleGlobalNavKey(&event, focus);
    }

private:
    MainWindow* m_window = nullptr;
};
} // namespace

int mergeLevel=2;
bool MergeSwitch=true;
int nsfwMode=0;
int autoSaveSec=20;
QString defaultPath;
QStringList custom_tags;
teCustomControlList* custom_controls = nullptr;
editorListLayout editorlistlayout;
int mainWindowSplitterLength[MainWindowWidgetCount];
QRect mainwindowGeometry;
/// Defined below the dialog helpers; the merge entry needs to know which folder
/// is open without reaching through the UI.
extern std::set<tePath> folder_paths;

QPair<QList<tePictureFile*>, QList<tePictureFile*>> findDifferences(
    QList<tePictureFile*> lastfiles,
    QList<tePictureFile*> files)
{
    std::sort(lastfiles.begin(), lastfiles.end());
    std::sort(files.begin(), files.end());

    QList<tePictureFile*> onlyInLast;
    QList<tePictureFile*> onlyInFiles;

    auto itLast = lastfiles.begin();
    auto itFiles = files.begin();

    while (itLast != lastfiles.end() && itFiles != files.end()) {
        if (*itLast < *itFiles) {
            onlyInLast.append(*itLast);
            ++itLast;
        } else if (*itFiles < *itLast) {
            onlyInFiles.append(*itFiles);
            ++itFiles;
        } else {
            ++itLast;
            ++itFiles;
        }
    }

    while (itLast != lastfiles.end()) {
        onlyInLast.append(*itLast);
        ++itLast;
    }
    while (itFiles != files.end()) {
        onlyInFiles.append(*itFiles);
        ++itFiles;
    }

    return qMakePair(onlyInLast, onlyInFiles);
}
void applyAboutQtStyle(QMessageBox& box)
{
    // The dialog box's own style sheet is closer than the ancestor (MainWindow) and can cover up the one QWidget{color:white}
    // It brings about the state of "only words but no bottom".
    box.setStyleSheet(QStringLiteral(
        "QMessageBox{background-color:rgb(27,27,27);}"
        "QMessageBox QLabel{color:white;background:transparent;}"
        "QMessageBox QTextEdit{background-color:rgb(35,35,35);color:white;border:none;}"
        "QMessageBox QPushButton{color:white;border:1px solid #4c399e;"
        "background:transparent;padding:4px 18px;border-radius:3px;}"
        "QMessageBox QPushButton:hover{border-color:#a858f2;"
        "background:rgba(177,100,255,60);}"));
}

bool editTagDecorations(QWidget* parent,const QString& seedTag)
{
    SettingsDialog dialog(seedTag,parent);
    if(dialog.exec()!=1)
        return false;
    tagDecorations=dialog.overrides();
    applyTagDecorations();
    save_config();
    // Re-resolve every shown row. The editors' own widgets follow through the
    // editor host: TagListView::refreshDecorations() calls it for them.
    if(auto* window=dynamic_cast<MainWindow*>(global_window))
        if(window->ui&&window->ui->taglist)
            window->ui->taglist->refreshDecorations();
    return true;
}

void openTagWikiManager(QWidget* parent,const QString& seedTag)
{
    Q_UNUSED(parent);
    if(auto* window=dynamic_cast<MainWindow*>(global_window))
        window->openWikiManager(seedTag);
}

void refreshWikiTagChips()
{
    if(auto* window=dynamic_cast<MainWindow*>(global_window))
        window->refreshWikiChips();
}

namespace {

qint64 rectGapSquared(const QRect& a,const QRect& b)
{
    const qint64 dx=a.left()>b.right() ? a.left()-b.right()
                  :(b.left()>a.right() ? b.left()-a.right() : 0);
    const qint64 dy=a.top()>b.bottom() ? a.top()-b.bottom()
                  :(b.top()>a.bottom() ? b.top()-a.bottom() : 0);
    return dx*dx+dy*dy;
}

/// The screen showing the largest part of `rect`, or the closest one when none
/// of it is on screen any more (a secondary monitor that was switched off).
QScreen* screenNearestToRect(const QRect& rect)
{
    QScreen* best=nullptr;
    qint64 bestScore=-1;
    for(QScreen* screen: QGuiApplication::screens()){
        const QRect available=screen->availableGeometry();
        const QRect overlap=rect.intersected(available);
        const qint64 score=overlap.isEmpty()
            ?rectGapSquared(rect,available)
            :-(qint64(overlap.width())*qint64(overlap.height()));
        if(bestScore<0||score<bestScore){
            bestScore=score;
            best=screen;
        }
    }
    return best?best:QGuiApplication::primaryScreen();
}

/// True when the window covers a screen's work-area height completely: the
/// signature of Windows' vertical fill and side-by-side snap (both keep the
/// window's width but span the full work-area height).
bool rectFillsScreenAxis(const QRect& rect)
{
    if(rect.width()<=0||rect.height()<=0)
        return false;
    for(QScreen* screen: QGuiApplication::screens()){
        const QRect available=screen->availableGeometry();
        if(rect.intersected(available).isEmpty())
            continue;
        if(rect.top()<=available.top()+1&&rect.bottom()>=available.bottom()-1)
            return true;
    }
    return false;
}

/// Windows 11's snap/arrange state (vertical fill, side-by-side snap). Resolved
/// dynamically so older Windows versions simply report "not arranged".
bool mainWindowIsArranged(QWidget* window)
{
#ifdef Q_OS_WIN
    using IsWindowArrangedFn=BOOL(WINAPI*)(HWND);
    static const IsWindowArrangedFn isArranged=[]{
        const HMODULE user32=GetModuleHandleW(L"user32.dll");
        return user32?reinterpret_cast<IsWindowArrangedFn>(
                   GetProcAddress(user32,"IsWindowArranged")):nullptr;
    }();
    if(isArranged&&isArranged(reinterpret_cast<HWND>(window->winId())))
        return true;
#else
    Q_UNUSED(window);
#endif
    return false;
}

/// Bring a restored window back to the nearest screen where it can be seen in
/// full. A rect that fills a screen's height or width is a maximized / snapped
/// snapshot, not a normal floating window: give it a comfortable size at the
/// screen center instead of restoring a weird tall window (dragging the window
/// to the top edge and restarting used to restore exactly that).
QRect fitRestoredMainWindowGeometry(const QRect& desired)
{
    if(desired.width()<=0||desired.height()<=0)
        return desired;
    QScreen* screen=screenNearestToRect(desired);
    if(!screen)
        return desired;
    const QRect available=screen->availableGeometry();
    QRect result=desired;
    const bool fillsHeight=result.height()>=available.height();
    const bool fillsWidth=result.width()>=available.width();
    if(fillsHeight){
        result.setHeight(qMax(1,qRound(available.height()*0.85)));
        if(fillsWidth)
            result.setWidth(qMax(1,qRound(available.width()*0.85)));
    }
    result.setWidth(qMin(result.width(),available.width()));
    result.setHeight(qMin(result.height(),available.height()));
    if(fillsHeight)
        result.moveCenter(available.center());
    else
        result.moveTopLeft(QPoint(
            qBound(available.left(),result.left(),
                   qMax(available.left(),available.right()-result.width()+1)),
            qBound(available.top(),result.top(),
                   qMax(available.top(),available.bottom()-result.height()+1))));
    return result;
}

QPointer<QTimer> g_normalGeometryTimer;

} // namespace

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
{
    ui->setupUi(this);
    // The Proxy line edit in the Tag Wiki manager is the single place where a
    // detected proxy is shown; keep it in sync when update/wiki/tag finds one.
    QPointer<MainWindow> proxyUiSelf(this);
    setWikiProxyChangedHandler([proxyUiSelf](const QString&){
        if(proxyUiSelf&&proxyUiSelf->wikiManager)
            proxyUiSelf->wikiManager->syncProxyFromSettings();
    });
    setWikiStoreAlertHandler([proxyUiSelf](const QString& message){
        if(!proxyUiSelf)
            return;
        QTimer::singleShot(0,proxyUiSelf,[proxyUiSelf,message]{
            if(proxyUiSelf&&global_window)
                createFloatingLabel(global_window,message);
        });
    });
    // The fake title bar is a QMenuBar; its height is whatever the current
    // style/Qt version derives from font metrics (35 logical px here on Qt 6.9,
    // and a different value on another Qt version or with a bigger system text
    // size). The .ui design height is 26: pin it, so the title bar keeps the
    // same height on every machine, DPI and Qt version.
    ui->menuBar->setFixedHeight(26);
    ui->menuBar->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    installInputMethodGuard();
    // The persistent wiki records live next to tag.tag; load them before the
    // editor list reads its first picture.
    WikiStore::instance().load();
    connect(&WikiService::instance(),&WikiService::busyChanged,
            this,&MainWindow::setWikiEditorFetching);

    // The log window is created first so that everything logged from here on
    // (including the tag list loading) is visible to the user.
    // The log window is the shared one from common/logwidget (moved out of
    // gallery_info): coloured levels, a "something went wrong" light, sounds and
    // the habit of showing itself again for a Warning/Error. It is owned by this
    // window, so closing the editor closes it too.
    logWindow = new LogWidget(nullptr);
    logWindow->setTitle(QStringLiteral("Log - tag quick editor"));
    logWindow->setWindowIcon(QIcon(":/res/icon.ico"));
    teSetLogTarget([this](const QString& line, teLogLevel level){
        if (!logWindow)
            return;
        switch (level) {
        case teLogLevel::Detail:  logWindow->append(line, LogWidget::Level::Detail); break;
        case teLogLevel::Good:    logWindow->append(line, LogWidget::Level::Good); break;
        case teLogLevel::Warning: logWindow->append(line, LogWidget::Level::Warning); break;
        case teLogLevel::Error:   logWindow->append(line, LogWidget::Level::Error); break;
        case teLogLevel::Info:
        default:                  logWindow->append(line, LogWidget::Level::Info); break;
        }
    });
    attachLogWindow();
    connect(ui->action_log_window,&QAction::triggered,this,&MainWindow::showLogWindow,Qt::DirectConnection);
    connect(ui->action_image_dedup,&QAction::triggered,this,&MainWindow::showDedupWindow,Qt::DirectConnection);
    connect(ui->action_merge_tags,&QAction::triggered,this,&MainWindow::showMergePairWindow,Qt::DirectConnection);
    connect(ui->action_dataset_manager,&QAction::triggered,this,&MainWindow::showDatasetManager,Qt::DirectConnection);

    teDetachTask("tags-load", load_tags);

    setWindowFlags(Qt::WindowMinimizeButtonHint|Qt::FramelessWindowHint);
    setAttribute(Qt::WA_TranslucentBackground);

    HWND hwnd = reinterpret_cast<HWND>(winId());
    DWORD style = GetWindowLong(hwnd, GWL_STYLE);
    SetWindowLongPtr(hwnd, GWL_STYLE, style | WS_MAXIMIZEBOX | WS_THICKFRAME | WS_CAPTION);

    // Caption text is always normalised now (merge level 0 spells this out;
    // the old "Normalize tags" toggle is gone).
    setTagTextNormalization(true);

    // Auto save runs on a GUI timer so the tag lists are only read on the GUI
    // thread; saving from a worker thread could crash when the list was closed.
    autoSaveTimer = new QTimer(this);
    autoSaveTimer->setInterval(std::max(1,autoSaveSec)*1000);
    connect(autoSaveTimer,&QTimer::timeout,this,&MainWindow::autoSaveTick);
    connect(ui->actionAuto_Save_State,&QAction::toggled,this,[this](bool state){
        autoSaveSec = state ? 20 : 0;
        if(state){
            autoSaveTimer->setInterval(autoSaveSec*1000);
            autoSaveTimer->start();
        }else{
            autoSaveTimer->stop();
        }
    });
    if(autoSaveSec>0){
        autoSaveTimer->setInterval(autoSaveSec*1000);
        autoSaveTimer->start();
    }

    setWindowIcon(QIcon(":/res/icon.ico"));
    {
        // Restore the last normal geometry, but bring it onto the nearest
        // visible screen first: a position saved on a monitor that is switched
        // off used to launch the window off-screen, and a maximized / vertically
        // filled snapshot used to restore as a strange tall normal window.
        const QRect restored=mainwindowGeometry.width()>0
            ?fitRestoredMainWindowGeometry(mainwindowGeometry)
            :fitRestoredMainWindowGeometry(geometry());
        if(restored.width()>0&&restored.height()>0){
            mainwindowGeometry=restored;
            setGeometry(restored);
        }
        auto* normalGeometryTimer=new QTimer(this);
        normalGeometryTimer->setSingleShot(true);
        normalGeometryTimer->setInterval(250);
        connect(normalGeometryTimer,&QTimer::timeout,this,[this]{
            if(isMaximized()||isMinimized()||isFullScreen()||mainWindowIsArranged(this)
               ||rectFillsScreenAxis(geometry()))
                return;
            mainwindowGeometry=geometry();
        });
        g_normalGeometryTimer=normalGeometryTimer;
    }
    splitter = new QSplitter(Qt::Horizontal);
    splitter->setStyleSheet("background-color:transparent");
    splitter->setAttribute(Qt::WA_TranslucentBackground);
    // The picture list sits under the merge level slider in one vertical
    // column. The column is the splitter's first widget, so the saved splitter
    // widths still refer to the same three columns.
    auto* pictureColumn = new QWidget;
    auto* pictureColumnLayout = new QVBoxLayout(pictureColumn);
    pictureColumnLayout->setContentsMargins(0,0,0,0);
    pictureColumnLayout->setSpacing(2);
    mergeLevelSlider = new MergeLevelSlider(pictureColumn);
    mergeLevelSlider->setValue(qBound(0,mergeLevel,3));
    connect(mergeLevelSlider,&QSlider::valueChanged,this,[](int level){
        mergeLevel=qBound(0,level,3);
        save_config();
    });
    pictureColumnLayout->addWidget(mergeLevelSlider);
    pictureColumnLayout->addWidget(ui->picturelist,1);
    splitter->addWidget(pictureColumn);
    splitter->addWidget(ui->tagListTabWidget);
    splitter->addWidget(ui->editorlist);
    if(mainWindowSplitterLength[0]>0){
        QList<int>sizes;
        for(int i=0;i<MainWindowWidgetCount;++i){
            sizes.push_back(mainWindowSplitterLength[i]);
        }
        splitter->setSizes(sizes);
    }
    else{
        int totalWidth = this->width();
        splitter->setSizes({totalWidth/7*1,totalWidth/7*2,static_cast<int>(totalWidth/7*(2+editorlistlayout.editors.size()*2))});
    }
    // The merge bar sits above the splitter; the splitter is the only item the
    // original horizontal layout has left after its three widgets moved in.
    auto* mergeContainer = new QWidget;
    auto* mergeContainerLayout = new QVBoxLayout(mergeContainer);
    mergeContainerLayout->setContentsMargins(0,0,0,0);
    mergeContainerLayout->setSpacing(0);
    buildMergeBar();
    mergeContainerLayout->addWidget(mergeBar);
    mergeContainerLayout->addWidget(splitter,1);
    centralWidget()->layout()->addWidget(mergeContainer);
    mergeSession = new MergeSession;
    connect(ui->taglist,&TagListView::mergeChipClicked,this,&MainWindow::onMergeChipClicked);
    connect(ui->taglist,&TagListView::mergeChipHovered,this,&MainWindow::onMergeChipHovered);
    connect(ui->taglist,&TagListView::mergeChipHoverLeft,this,[this]{
        if(provenancePopup)
            provenancePopup->dismiss();
    });
    connect(ui->taglist,&TagListView::mergeActivateRequested,
            this,&MainWindow::onMergeActivateRequested);
    connect(ui->taglist,&TagListView::tagClicked,this,&MainWindow::locateTagInEditors);
    connect(ui->taglist,&TagListView::wikiFetchRequested,this,
            [this](bool full){
        fetchWikiForTags(ui->taglist->selectedTagTexts(),full);
    });
    connect(ui->taglist,&TagListView::wikiOpenRequested,this,
            [this](const QString& tag){
        openWikiManager(tag);
    });
    connect(ui->taglist,&TagListView::wikiChipClicked,this,
            [this](teTag* core,const QString& chipId){
        if(!core)
            return;
        const QString tag=static_cast<QString>(*core);
        if(chipId==QStringLiteral("wiki:more"))
            openWikiManager(tag);
        else
            openWikiForTag(tag);
    });
    // A merge the user triggers after computeStates() (an edit, a Tab merge)
    // writes a record but no chip; reclassify the rows it touched.
    if (auto* model = ui->taglist->tagModel()) {
        connect(model,&QAbstractItemModel::dataChanged,this,[this]{
            if (!mergeMode||!mergeSession)
                return;
            const QList<tePictureFile*> files = selectedPictureFiles();
            if (files.size()!=1)
                return;
            if (mergeSession->reclassifyMergedRows(files.first())) {
                if (auto* m = ui->taglist->tagModel())
                    m->refreshAll();
                pruneMergeCancelledMultiTags();
            }
        });
    }
    multitaglist = new teSelectionTagListView;
    multitaglistmodel=multitaglist->model;

    connect(ui->GlobalMultiTaglistView->model,&teSelectionTagModel::listModified,this,[this]{
        connect(ui->tagListTabWidget,&QTabWidget::currentChanged,ui->taglist,[this]{
            const QString shownImage = ui->taglist->captionImagePath();
            QItemSelection tmpSelection= picturefileListView->selectionModel()->selection();
            if(tmpSelection.count()==1){
                tePictureFile* tmpPictureFile = qvariant_cast<tePictureFile*>(
                    picturefileListView->model()->data(tmpSelection.indexes().first()));
                if(tmpPictureFile&&shownImage==tmpPictureFile->filepath.qstring)
                    ui->taglist->loadCaption(shownImage);
            }
            disconnect(ui->tagListTabWidget,&QTabWidget::currentChanged,ui->taglist,0);
        },Qt::SingleShotConnection);
    },Qt::DirectConnection);

    ui->selectList_tab_layout->addWidget(multitaglist);
    ui->tagListTabWidget->setContentsMargins(0,0,0,0);
    ui->selectList_tab_layout->setContentsMargins(0,0,0,0);
    ui->allList_tab_layout->setContentsMargins(0,0,0,0);
    multitaglist->hide();
    connect(ui->action_open, &QAction::triggered,this, [&]{this->dialog_LoadPath(true);});
    connect(ui->action_add, &QAction::triggered,this, [&]{this->dialog_LoadPath(false);});
    connect(ui->action_close, &QAction::triggered,this, [this]{
        // Closing the work area throws away every unsaved caption in it. Ask
        // first (the same prompt Open/Add and the window's close button use).
        if(!checkSave())
            return;
        if(mergeMode)
            finishMergeMode(false);
        // Empty the editors and the multi tag list *before* the model drops the
        // tePictureFile objects they point at; the reset of the model does not
        // deliver a selection change, so nothing else would do it.
        ui->taglist->clear();
        if(multitaglist->isVisible()){
            ui->taglist->show();
            multitaglist->hide();
        }
        multitaglistmodel->clear();
        shownMultiTagFiles.clear();
        ui->editorlist->unloadList();
        picturefileModel->clear();
        clearUndoHistory();
        folder_paths.clear();
    });
    editorlistlayoutwidget = new EditorListLayoutWidget(&editorlistlayout);
    connect(ui->action_editor_setting,&QAction::triggered,this,[this]{
        editorlistlayoutwidget->load();
    });
    connect(ui->actionTag_Decorations,&QAction::triggered,this,[this]{
        // The row the user was looking at is offered as the tag to decorate: the
        // usual reason to open this dialog is "this tag needs an icon".
        const std::shared_ptr<teTag> current=ui->taglist->currentCore();
        editTagDecorations(this,current?static_cast<QString>(*current):QString());
    });
    connect(ui->actionTag_Wiki,&QAction::triggered,this,[this]{
        openWikiManager(QString());
    });
    connect(ui->actionAbout_Qt,&QAction::triggered,this,[this]{
        // No need to use QMessageBox::aboutQt(): it is static and cannot be applied to a separate style, while the main window
        // `QWidget{color:white}` will make it white on a white background.
        QMessageBox box(this);
        box.setWindowTitle(tr("About Qt"));
        box.setWindowIcon(windowIcon());
        box.setIconPixmap(QApplication::style()->standardIcon(QStyle::SP_MessageBoxInformation).pixmap(64, 64));
        box.setTextFormat(Qt::RichText);
        box.setText(tr("<h3>About Qt</h3><p>This program uses Qt version %1.</p>")
                        .arg(QString::fromLatin1(qVersion())));
        box.setInformativeText(tr(
            "<p>Qt is a C++ toolkit for cross-platform application development.</p>"
            "<p>Qt is available under the GNU Lesser General Public License v3 and a "
            "commercial license; this program is distributed under the GNU General "
            "Public License v3.0.</p>"
            "<p>Copyright (C) The Qt Company Ltd and other contributors.<br>"
            "Qt and the Qt logo are trademarks of The Qt Company Ltd.</p>"
            "<p><a href=\"https://www.qt.io/licensing/\">qt.io/licensing</a></p>"));
        applyAboutQtStyle(box);
        box.exec();
    });
    connect(ui->actionLicense,&QAction::triggered,this,[this]{
        auto* licenseWidget = new LiteWindow;
        licenseWidget->setWindowTitle(tr("License"));
        // The license text is QTextEdit, and the background is drawn according to the color palette; if the window color matching is not applied, it will become white text on a white background.
        // After applying the dark window color scheme, the background color is dark gray and the text is white.
        applyLiteWindowStyle(licenseWidget);
        connect(licenseWidget,&LiteWindow::closed,licenseWidget,&QWidget::deleteLater);
        QScrollArea* textScrollArea = new QScrollArea;
        textScrollArea->setWidgetResizable(true);
        QWidget*centralWidget = new QWidget;
        textScrollArea->setWidget(centralWidget);
        QVBoxLayout* textLayout = new QVBoxLayout(centralWidget);
        // License for the program itself and embedded fonts. Fonts compiled by QFontDatabase into exe are redistributed.
        // UFL requires the license text to be included, so it is packaged with GPL and displayed in licenses.qrc.
        const struct{const char* heading;const char* resource;} licenseSections[] = {
            {"Tag Quick Editor - GNU General Public License v3.0", ":/gpl-3.0.txt"},
            {"Embedded font \"Ubuntu\" (Light/Regular/Bold) - Ubuntu Font Licence 1.0", ":/UFL.txt"},
        };
        for (const auto& section : licenseSections) {
            QLabel* headingLabel = new QLabel(QString::fromUtf8(section.heading));
            QFont headingFont = headingLabel->font();
            headingFont.setBold(true);
            headingLabel->setFont(headingFont);
            headingLabel->setWordWrap(true);
            textLayout->addWidget(headingLabel);
            QFile licenseFile(QString::fromUtf8(section.resource));
            if (licenseFile.open(QIODevice::ReadOnly)) {
                QTextEdit* textEdit = new QTextEdit();
                textEdit->setReadOnly(true);
                textEdit->setWordWrapMode(QTextOption::WordWrap);
                textEdit->setText(QString::fromUtf8(licenseFile.readAll()));
                textLayout->addWidget(textEdit);
            }
        }
        textLayout->addStretch();
        licenseWidget->contentLayout()->addWidget(textScrollArea);
        licenseWidget->resize(400,500);
        licenseWidget->show();
    });
    connect(editorlistlayoutwidget,&EditorListLayoutWidget::cancelSignal,ui->editorlist,&teEditorList::setEditorsToPages);
    connect(editorlistlayoutwidget,&EditorListLayoutWidget::pagesChanged,ui->editorlist,&teEditorList::setEditorsToPages);

    picturefileListView=ui->picturelist;
    picturefileModel = picturefileListView->fileModel();
    captionSource = new PictureFileCaptionSource(picturefileModel);
    ui->taglist->setCaptionSource(captionSource);
    // The popup and the sentence window are tqe's; the view only knows the
    // interfaces (TV-03), which is what lets it live in common.
    ui->taglist->setViewHost(new TqeTagViewHost(ui->taglist));
    // The tag view is a child widget, so ~QWidget deletes it *after* this
    // destructor body; the source it points at has to go last. `destroyed` is
    // emitted once the children are gone.
    {
        PictureFileCaptionSource* source = captionSource;
        connect(this,&QObject::destroyed,this,[source]{ delete source; });
    }
    imageWidget = new teImageWidget{nullptr};
    // A viewer next to the window, not a place where the keyboard goes: showing
    // it must not take focus, or every arrow key (and Ctrl+C) would land in
    // the preview until the user clicked back into the main window.
    // A tool window is what does it: a normal top-level window deactivates the
    // main window the moment it is shown, even with WA_ShowWithoutActivating
    // (verified in the key log: MainWindow deactivated, then the preview became
    // active and swallowed the arrows).
    imageWidget->setWindowFlags(imageWidget->windowFlags() | Qt::Tool);
    imageWidget->setAttribute(Qt::WA_ShowWithoutActivating, true);
    imageWidget->hide();
    connect(picturefileListView, &QListView::doubleClicked, this, [this](const QModelIndex &index) {
        imageWidget->show();

        tePictureFile *file = picturefileModel->data(index, Qt::DisplayRole).value<tePictureFile*>();
        if (!file) return;

        imageWidget->setImage(file->filepath.qstring);
        if(wikiPostImageActive)
            wikiImageBeforePath=file->filepath.qstring;

        const QRect windowRect = this->geometry();
        // The screen the program is on, not the primary one: on two displays those
        // are different screens and the preview belongs next to the window.
        QScreen* screen = this->screen();
        if (!screen)
            screen = QGuiApplication::screenAt(windowRect.center());
        if (!screen)
            screen = QGuiApplication::primaryScreen();
        const QRect work = screen ? screen->availableGeometry() : windowRect;
        imageWidget->setGeometry(teImagePreviewGeometry(windowRect, work));
        // Every double click brings the preview forward: show() is a no-op once
        // the preview is visible, so an explicit raise is needed to keep it
        // above the main window.
        // It is raised without taking the keyboard: the main window keeps the
        // focus, so ↑/↓ keep working on the tag list (the preview takes it only
        // when the user clicks into it).
        liteRaiseOnTop(imageWidget, false);
        // The preview is a viewer, not an editor: hand the focus back to the
        // list the double click came from. The canvas is ClickFocus, so the
        // Preview only takes the keyboard when the user clicks into it; the
        // inline tag editor then keeps the arrow keys.
        if (picturefileListView)
            picturefileListView->setFocus(Qt::OtherFocusReason);
    }, Qt::DirectConnection);

    // The preview's own arrows go through the same text-editing guard: while a
    // text box of the program has the keyboard, they belong to the text.
    connect(imageWidget, &teImageWidget::prevImage, this, [this] {
        if (!focusIsTextEditing())
            picturefileListView->selectPrevious();
    }, Qt::DirectConnection);

    connect(imageWidget, &teImageWidget::nextImage, this, [this] {
        if (!focusIsTextEditing())
            picturefileListView->selectNext();
    }, Qt::DirectConnection);
    // Unified keyboard: Up/Down from the preview window move the cursor of the
    // tag list on screen, and Ctrl+C copies its selection; neither switches the
    // picture. The cursor moves through a direct call (moveTagListCursor),
    // because a synthetic key sent via sendEvent() is redirected by Qt into the
    // focus widget chain (the preview's own canvas) and re-enters the signal
    // forever.
    connect(imageWidget, &teImageWidget::upArrowPressed, this, [this] {
        moveTagListCursor(-1,Qt::NoModifier);
    }, Qt::DirectConnection);
    connect(imageWidget, &teImageWidget::downArrowPressed, this, [this] {
        moveTagListCursor(1,Qt::NoModifier);
    }, Qt::DirectConnection);
    connect(imageWidget, &teImageWidget::copyRequested, this, [this] {
        copyVisibleTagList();
    }, Qt::DirectConnection);

    connect(ui->action_save, &QAction::triggered,
            this, &MainWindow::save, Qt::DirectConnection);

    connect(picturefileListView->selectionModel(), &QItemSelectionModel::selectionChanged,
            this, [this] {
                if (!imageWidget->isVisible())
                    return;
                const QModelIndexList rows = picturefileListView->selectionModel()->selectedRows();
                if (rows.size() != 1)
                    return;
                if (auto *file = rows.first().data(Qt::DisplayRole).value<tePictureFile*>())
                    imageWidget->setImage(file->filepath.qstring);
                if (auto *file = rows.first().data(Qt::DisplayRole).value<tePictureFile*>())
                    if(wikiPostImageActive)
                        wikiImageBeforePath=file->filepath.qstring;
            }, Qt::DirectConnection);

    connect(picturefileModel,&tePictureFileModel::newFileLoaded,ui->GlobalMultiTaglistView->model,&teSelectionTagModel::loadFiles,Qt::DirectConnection);
    // Every picture's tag list feeds the session-wide undo history, including
    // files added later by drag & drop or a merge session restore.
    connect(picturefileModel,&tePictureFileModel::newFileLoaded,this,
            [this](QList<tePictureFile*> files,bool){
                for(tePictureFile* file:files)
                    if(file)
                        trackUndoList(&file->taglist,file->name());
            },Qt::DirectConnection);
    connect(picturefileModel,&tePictureFileModel::clearAllFiles,ui->GlobalMultiTaglistView->model,&teSelectionTagModel::clear,Qt::DirectConnection);

    // Removing files (recycle bin) has to go through the model so the rows
    // disappear and the objects are deleted exactly once.
    connect(picturefileListView,&tePictureListView::filesRemoved,
            picturefileModel,&tePictureFileModel::removeFiles,Qt::DirectConnection);
    // Moved groups leave the list exactly like removed ones; the objects and
    // their row go away, the files on disk were already moved by the dialog.
    connect(picturefileListView,&tePictureListView::filesMoved,
            picturefileModel,&tePictureFileModel::removeFiles,Qt::DirectConnection);
    // A rename changes where the caption is written. The tag view only keeps
    // the path for "which image is shown"; keep it in step when it is this file.
    connect(picturefileListView,&tePictureListView::fileRenamed,this,
            [this](tePictureFile*,const QString& oldPath,const QString& newPath){
                if(ui->taglist->captionImagePath().compare(oldPath,Qt::CaseInsensitive)==0)
                    ui->taglist->m_imagePath=newPath;
            },Qt::DirectConnection);
    picturefileListView->setDatasetAutoPaste(datasetAutoPaste);
    connect(picturefileListView,&tePictureListView::datasetAutoPasteChanged,this,
            [](bool on){ datasetAutoPaste=on; save_config(); });

    // Hovering the picture list shows where the file lives, relative to the
    // common parent of every opened folder, in a 70% bubble at the right of the
    // tag list. It is input-transparent and leaves with the pointer.
    connect(picturefileListView,&tePictureListView::hoveredFileChanged,this,
            [this](tePictureFile* file,const QPoint& itemCenter){
                if(!file){
                    if(picturePathPreview) picturePathPreview->hideNow();
                    return;
                }
                if(!picturePathPreview)
                    // Unparented on purpose. A Qt::Tool window owned by this
                    // window (parent = this) is shown 60 times a second as the
                    // pointer crosses the picture list, and Windows brings the
                    // *owner* forward with an owned window: MainWindow jumped
                    // above the independent Filter / Editor Layout windows every
                    // time the path bubble appeared. Without an owner the bubble
                    // still goes to the top when shown, but the main window stays
                    // where it was. The destructor deletes it explicitly.
                    picturePathPreview=new PicturePathPreview(nullptr);
                // The bubble belongs to the picture list, so it appears at *its*
                // right edge - not at the tag list's (that would repeat the tag
                // editor popup's position, which the user called out).
                const QPoint listRight =
                    picturefileListView->mapToGlobal(QPoint(picturefileListView->width(),0));
                picturePathPreview->showPath(datasetRelativePath(file->filepath.qstring),
                                             QPoint(listRight.x(),itemCenter.y()));
            },Qt::DirectConnection);
    connect(picturefileListView,&tePictureListView::hoverLeft,this,[this]{
        if(picturePathPreview) picturePathPreview->hideNow();
    },Qt::DirectConnection);

    filterWindow = new filterWidget(picturefileListView);
    connect(ui->action_filt,&QAction::triggered,this,[this]{
        liteRaiseOnTop(filterWindow, true);
    },Qt::DirectConnection);

    // Selection changes are coalesced: clicking through the list quickly would
    // otherwise start a reload per click, and the reloads re-enter the widget
    // (processEvents) so the displayed file can differ from the selected one.
    // Exactly one reload runs per event loop pass and reads the current
    // selection.
    selectionTimer = new QTimer(this);
    selectionTimer->setSingleShot(true);
    selectionTimer->setInterval(0);
    connect(selectionTimer,&QTimer::timeout,this,&MainWindow::applyPendingSelection);
    connect(picturefileListView->selectionModel(), &QItemSelectionModel::selectionChanged,
            this,[this]{
                selectionTimer->start();
                ui->tagListTabWidget->setCurrentIndex(0);
            },Qt::DirectConnection);

    ui->editorlist->tagListWidget = ui->taglist;
    global_window=this;
    connect(ui->action_undo,&QAction::triggered,this,&MainWindow::undoStep,Qt::DirectConnection);
    // Undo restores the merge provenance with the words (see teTagSnapshot), so
    // it needs no warning of its own: the chips come back with their rows.
    connect(ui->action_redo,&QAction::triggered,this,&MainWindow::redoStep,Qt::DirectConnection);
    connect(ui->taglist,&TagListView::undoStepPerformed,this,
            [this](bool redo,const QString& kind,const QString& label,const QString& detail){
                if(label.isEmpty()&&detail.isEmpty())
                    return;
                const QString prefix=redo?QStringLiteral("redo"):QStringLiteral("undo");
                liteToast(visibleTagListWidget(),
                          QStringLiteral("%1  %2").arg(prefix,label.isEmpty()?kind:label));
                telog(QStringLiteral("[%1] %2 | %3")
                          .arg(prefix,kind.isEmpty()?QStringLiteral("edit"):kind,detail));
            },Qt::DirectConnection);
    // Lucide icon (runtime coloring): menu bar actions and sort buttons. Old PNG has been deleted.
    ui->action_save->setIcon(svgicon::menuIcon(":/icons/save.svg",QSize(14,14)));
    ui->action_undo->setIcon(svgicon::menuIcon(":/icons/undo-2.svg",QSize(14,14)));
    ui->action_redo->setIcon(svgicon::menuIcon(":/icons/redo-2.svg",QSize(14,14)));
    ui->action_filt->setIcon(svgicon::menuIcon(":/icons/funnel.svg",QSize(14,14)));
    ui->sortByLexButton->setIcon(svgicon::menuIcon(":/icons/arrow-down-a-z.svg",QSize(14,14)));
    ui->sortByOccurrenceButton->setIcon(svgicon::menuIcon(":/icons/arrow-down-wide-narrow.svg",QSize(14,14)));

    QHBoxLayout* menulayout = new QHBoxLayout(ui->menuBar);
    QSpacerItem *menuspacer1 = new QSpacerItem(0,0,QSizePolicy::Expanding,QSizePolicy::Fixed);
    QSpacerItem *menuspacer2 = new QSpacerItem(0,0,QSizePolicy::Expanding,QSizePolicy::Fixed);
    menulayout->setContentsMargins(0,0,0,0);
    menulayout->setSpacing(0);
    menulayout->addSpacing(50);
    menulayout->addItem(menuspacer1);
    QPixmap icon(":/res/icon.png");
    QLabel* titleLabel1 = new QLabel{"tag quick editor"};
    QLabel* titleLabel2 = new QLabel{};
    // px, not pt: same unit as the QMenuBar QSS (13px), so the title text and
    // the menu items scale together with the logical DPI (10pt was 13.33px).
    titleLabel1->setStyleSheet(
        "font-size:13px;font-weight:bold;"
        "color: qlineargradient(spread:pad, x1:0, y1:0, x1:0, y1:1,stop:0 #666666, stop:1 #000000);");

    titleLabel2->setPixmap(icon.scaled(20,20,Qt::KeepAspectRatio,Qt::SmoothTransformation));
    menulayout->addWidget(titleLabel2);//title
    menulayout->addWidget(titleLabel1);
    menulayout->addItem(menuspacer2);
    close_btn = new WindowGlyphButton(WindowGlyphButton::Glyph::Close, ui->menuBar);
    maximize_btn = new WindowGlyphButton(WindowGlyphButton::Glyph::Maximize, ui->menuBar);
    minimize_btn = new WindowGlyphButton(WindowGlyphButton::Glyph::Minimize, ui->menuBar);

    connect(close_btn,&QPushButton::pressed,this, &MainWindow::onApplicationClose);
    connect(maximize_btn,&QPushButton::pressed,this,&MainWindow::toggleMaximize);

    connect(minimize_btn,&QPushButton::pressed,this,&QMainWindow::showMinimized);
    // The hover highlight is occasionally not drawn (see the instructions in eventFilter), and the changes in the hover state are taken over from here.
    close_btn->installEventFilter(this);
    maximize_btn->installEventFilter(this);
    minimize_btn->installEventFilter(this);
    menulayout->addWidget(minimize_btn);
    menulayout->addWidget(maximize_btn);
    menulayout->addWidget(close_btn);
    for (WindowGlyphButton* button : {minimize_btn, maximize_btn, close_btn}) {
        button->setFixedWidth(30);
        button->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
    }
    updateWindowGlyphs();

    QVector<teEditor*>allEditors{
        new teEditor_custom{ui->taglist,QStringLiteral("custom")}
        ,new teEditor_pretreat{ui->taglist,QStringLiteral("pretreat")}
        ,new teEditor_hair_and_eyes{ui->taglist,QStringLiteral("hair and eyes")}
        ,new teEditor_clothes{ui->taglist,QStringLiteral("clothes")}
        ,new teEditor_nsfw{ui->taglist,QStringLiteral("nsfw")}
        // Last on purpose (MARK-07): it has no tag controls, it only explains
        // where the painting-time decoration rules come from.
        ,new DecorationEditorPage{ui->taglist,QStringLiteral("decorations")}
        // WIKI-01: the alias pills on the tag rows; its title opens the manager.
        ,new WikiEditorPage{ui->taglist,QStringLiteral("wiki")}
        // Auto convert / delete: rules applied when a tag list is loaded; its
        // title opens the rule editor.
        ,new AutoEditEditorPage{ui->taglist,QStringLiteral("auto convert|delete")}
    };
    extern int nsfwMode;
    ui->editorlist->loadEditors(allEditors,&editorlistlayout);

    // NSFW The editor is always constructed, and the switch only determines whether it participates in column splitting and display;
    // In this way, there is no need to rebuild the entire editorlist when switching (so the control state will not be lost)
    ui->actionNsfw_Mode->setChecked(nsfwMode > 0);
    connect(ui->actionNsfw_Mode, &QAction::toggled, this, &MainWindow::onNsfwModeToggled);
    applyNsfwMode(nsfwMode > 0, false);

    // Off for a new user: the popup is then only a preview for a sentence or a
    // tag the row has to elide (the green word frame covers the rest).
    extern bool tagEditPopupAlways;
    ui->actionTag_Edit_Popup->setChecked(tagEditPopupAlways);
    connect(ui->actionTag_Edit_Popup, &QAction::toggled, this, &MainWindow::onTagEditPopupToggled);
    for(TagListView* view: findChildren<TagListView*>())
        view->setEditPopupAlways(tagEditPopupAlways);

    // The main window tag list is a bare QListView: without any style sheet, and the scroll bar is the default Qt
    // The small triangle is invisible under dark themes. Only give it the scroll bar's share (arrow + slider), the list itself
    // Borders/font sizes don't move.
    ui->taglist->setStyleSheet(teStyle::scrollbar());
    ui->taglist->setWikiActionsVisible(true);
    ui->editorlist->connectTaglistWidget(ui->taglist);
    // The editor's own tag lists (the ref lists) have their own wiki gesture:
    // Ctrl/Shift+F or the right-click menu. They only ask for the lookup; no
    // alias pills are added to those compact rows.
    for (teTagListWidgetBase* refList : ui->editorlist->findChildren<teTagListWidgetBase*>()) {
        connect(refList, &teTagListWidgetBase::wikiFetchRequested, this,
                [this](const QStringList& tags, bool full) {
            fetchWikiForTags(tags, full);
        });
    }
    // The pool gets the view as its parking parent (the view is the widget; the
    // controller is a plain QObject). No layout is needed: pooled widgets are
    // parked on the parent until they are shown again.
    widgetpool.initialize(ui->taglist,nullptr);
    widgetpool_ref.initialize(ui->taglist,ui->editorlist->layout);

    // The capture lines (S7). Built last on purpose: it overlays the splitter and
    // has to be the topmost sibling; it resolves the columns and the tag rows at
    // paint time, so it does not care when pages are rebuilt afterwards.
    connectivityOverlay = new ConnectivityOverlay(this,ui->taglist,ui->editorlist);
    // Things the overlay cannot see from the widgets it watches: a tab switch
    // changes which list is visible, and a layout edit rebuilds the columns.
    connect(ui->tagListTabWidget,&QTabWidget::currentChanged,connectivityOverlay,&ConnectivityOverlay::schedule);
    // Which tag list the keyboard talks to: the one the user last clicked (see
    // keyboardTargetList()). Only clicks set it - a reftag list cannot be reached
    // with Tab (it is ClickFocus and skips the focus chain), so the click is the
    // one reliable signal, and following the focus instead is what let a stray
    // focus change drag the cursor back to the middle list.
    qApp->installEventFilter(this);
    m_navNativeFilter = new NavNativeFilter(this);
    qApp->installNativeEventFilter(m_navNativeFilter);
    // A tab switch decides which list the keyboard talks to: focus follows the
    // list the tab shows, so ↑/↓ and typing to locate a tag land on the list
    // the user is looking at without a click first. The second tab is the "All"
    // list, not the selection list: the selection list lives inside the first
    // tab.
    connect(ui->tagListTabWidget,&QTabWidget::currentChanged,this,[this]{
        if (QWidget* list = visibleTagListWidget()) {
            m_keyboardTarget = list;
            list->setFocus();
        }
    });
    connect(editorlistlayoutwidget,&EditorListLayoutWidget::pagesChanged,connectivityOverlay,&ConnectivityOverlay::schedule);
    connect(editorlistlayoutwidget,&EditorListLayoutWidget::cancelSignal,connectivityOverlay,&ConnectivityOverlay::schedule);

    setTagTextNormalization(true);

    // Rounded corner cropping of pseudo title bar (menubar): see updateMenuBarMask()
    ui->menuBar->installEventFilter(this);
    updateMenuBarMask();
}

void MainWindow::applyNsfwMode(bool on, bool rebuildLayout)
{
    nsfwMode = on ? 1 : 0;

    // NSFW mode no longer removes/hides the editor or moves it between columns.
    // The editor stays in the layout all the time; off only masks the captions
    // of inactive buttons and the big title letters. Captured buttons still
    // light up and show their real text, and the controls keep reading tags.
    for (teEditor* e : ui->editorlist->editorlist) {
        if (e->name != QStringLiteral("nsfw"))
            continue;
        e->setVisible(true);
        if (auto* nsfw = dynamic_cast<teEditor_nsfw*>(e))
            nsfw->setTextMasked(!on);
    }
    if (rebuildLayout)
        save_config();
}

void MainWindow::onNsfwModeToggled(bool on)
{
    applyNsfwMode(on, true);
}

void MainWindow::onTagEditPopupToggled(bool on)
{
    extern bool tagEditPopupAlways;
    tagEditPopupAlways=on;
    for(TagListView* view: findChildren<TagListView*>())
        view->setEditPopupAlways(on);
    save_config();
}

void MainWindow::fetchWikiForTags(const QStringList& tags,bool fullPage)
{
    QStringList unique;
    for(const QString& raw:tags){
        const QString tag=raw.trimmed();
        if(tag.isEmpty())
            continue;
        bool seen=false;
        for(const QString& existing:unique)
            if(existing.compare(tag,Qt::CaseInsensitive)==0){
                seen=true;
                break;
            }
        if(!seen)
            unique.append(tag);
    }
    if(unique.isEmpty())
        return;
    const bool single=unique.size()==1;
    // Cached page mode: "fetch wiki" is also the way to reopen it, so a page
    // that is already on disk / in memory is shown without another request.
    if(fullPage&&single&&wikiSettings.cacheMode!=WikiCacheMode::Off
       &&WikiStore::instance().hasCachedPage(unique.first())){
        openWikiForTag(unique.first());
        return;
    }
    // A new gesture replaces whatever batch is running.
    ++m_wikiFetchGeneration;
    m_wikiFetchQueue=unique;
    m_wikiFetchFull=fullPage;
    m_wikiFetchSingle=single;
    m_wikiFetchAnyOk=false;
    m_wikiFetchNext=0;
    fetchNextWikiTag();
}

void MainWindow::fetchNextWikiTag()
{
    if(m_wikiFetchNext>=m_wikiFetchQueue.size()){
        const bool anyOk=m_wikiFetchAnyOk;
        const bool fullPage=m_wikiFetchFull;
        m_wikiFetchQueue.clear();
        m_wikiFetchNext=0;
        setWikiEditorFetching(false);
        if(!fullPage&&anyOk&&!m_wikiFetchSingle)
            openWikiManager(QString());
        return;
    }
    const QString tag=m_wikiFetchQueue.at(m_wikiFetchNext++);
    const bool fullPage=m_wikiFetchFull;
    const bool single=m_wikiFetchQueue.size()==1;
    const quint64 generation=m_wikiFetchGeneration;
    // Batch (multi-selection) requests use the same local-cache-first rule as
    // a single tag. Reuse every cached full page without going through
    // WikiService::fetch() (which deliberately performs a network fetch);
    // only tags missing from the cache go down the network path below.
    if(fullPage&&wikiSettings.cacheMode!=WikiCacheMode::Off
       &&WikiStore::instance().hasCachedPage(tag)){
        WikiCachedPage cached;
        if(WikiStore::instance().loadCachedPage(tag,&cached)){
            m_wikiFetchAnyOk=true;
            telog(QStringLiteral("[wiki] %1: local cache").arg(tag));
            openWikiForTag(tag);
            QTimer::singleShot(0,this,&MainWindow::fetchNextWikiTag);
            return;
        }
    }
    setWikiEditorFetching(true);
    WikiService::instance().fetch(tag,fullPage,
        [this,tag,fullPage,single,generation]
        (bool ok,const WikiFetchResult&,const QString& error){
        if(generation!=m_wikiFetchGeneration)
            return;                         // the title click stopped the batch
        if(ok){
            m_wikiFetchAnyOk=true;
            telog(QStringLiteral("[wiki] %1: %2")
                      .arg(fullPage?QStringLiteral("fetched"):QStringLiteral("fetched aliases"),tag));
            refreshWikiChips();
            if(wikiManager&&wikiManager->isVisible()&&!wikiManager->isDirty())
                wikiManager->reload();
            // Each fetched tag is opened in the browser as it arrives, in the
            // order it was selected.
            if(fullPage)
                openWikiForTag(tag);
            else if(single)
                openWikiManager(tag);
        }else{
            telog(QStringLiteral("[wiki] fetch failed for %1: %2").arg(tag,error));
            if(global_window)
                createFloatingLabel(global_window,
                                    QStringLiteral("Wiki fetch failed: %1").arg(error));
        }
        // Next tag: the title keeps breathing until the last one is done.
        QTimer::singleShot(0,this,&MainWindow::fetchNextWikiTag);
    });
}

void MainWindow::cancelWikiFetch()
{
    ++m_wikiFetchGeneration;
    m_wikiFetchQueue.clear();
    m_wikiFetchNext=0;
    setWikiEditorFetching(false);
}

void MainWindow::openWikiForTag(const QString& tag,bool forceRefresh)
{
    if(!wikiBrowser){
        wikiBrowser=new WikiBrowserWindow(this);
        connect(wikiBrowser,&WikiBrowserWindow::postImageChanged,
                this,&MainWindow::showWikiPostImage);
        connect(wikiBrowser,&WikiBrowserWindow::postImageCleared,
                this,&MainWindow::restorePictureListImage);
    }
    wikiBrowser->openTag(tag,forceRefresh);
    wikiBrowser->raiseWindow();
}

void MainWindow::locateTagInEditors(teTag* core)
{
    if(!core||!ui||!ui->editorlist)
        return;
    for(teEditor* editor:ui->editorlist->editorlist){
        if(!editor)
            continue;
        for(EditorControl* control:editor->controls){
            auto* ref=dynamic_cast<teRefTagListWidget*>(control);
            if(!ref)
                continue;
            for(const std::shared_ptr<teTag>& tag:control->linked_tags){
                if(tag.get()!=core)
                    continue;
                // Only one tag is located: drop whatever else was selected in
                // this ref list first (sweeping it would leave every visited
                // tag selected). setUnselect(nullptr) does not mirror to the
                // main list, so the main list keeps its own selection.
                ref->setUnselect(nullptr);
                // The ref list scrolls to it and marks it current; the tag list
                // control mirrors that selection into the same row.
                ref->setSelectCurrentCore(tag,false);
                break;
            }
        }
    }
}

void MainWindow::openWikiManager(const QString& seedTag)
{
    if(!wikiManager){
        wikiManager=new WikiManagerWindow(this,seedTag);
    }else{
        if(!wikiManager->isDirty())
            wikiManager->reload();
        if(!seedTag.trimmed().isEmpty())
            wikiManager->selectTag(seedTag);
    }
    liteRaiseOnTop(wikiManager, true);
}

void MainWindow::showWikiPostImage(const QImage& image,const QString& title)
{
    if(!imageWidget||image.isNull())
        return;
    if(!wikiPostImageActive){
        wikiPostImageActive=true;
        wikiImageWasVisible=imageWidget->isVisible();
        wikiImageBeforePath=imageWidget->currentImagePath();
    }
    if(!imageWidget->isVisible()){
        const QRect windowRect=this->geometry();
        QScreen* screen=this->screen();
        if(!screen)
            screen=QGuiApplication::screenAt(windowRect.center());
        if(!screen)
            screen=QGuiApplication::primaryScreen();
        const QRect work=screen?screen->availableGeometry():windowRect;
        imageWidget->setGeometry(teImagePreviewGeometry(windowRect,work));
        imageWidget->show();
    }
    imageWidget->setImage(image,title);
    liteRaiseOnTop(imageWidget,false);
}

void MainWindow::restorePictureListImage()
{
    if(!wikiPostImageActive)
        return;
    wikiPostImageActive=false;
    if(!imageWidget)
        return;
    QString path;
    if(picturefileListView&&picturefileListView->selectionModel()){
        const QModelIndexList rows=picturefileListView->selectionModel()->selectedRows();
        if(rows.size()==1){
            if(auto* file=rows.first().data(Qt::DisplayRole).value<tePictureFile*>())
                path=file->filepath.qstring;
        }
    }
    if(path.isEmpty())
        path=wikiImageBeforePath;
    wikiImageBeforePath.clear();
    if(!path.isEmpty()){
        imageWidget->setImage(path);
        if(wikiImageWasVisible)
            liteRaiseOnTop(imageWidget,false);
        else
            imageWidget->hide();
    }else{
        imageWidget->hide();
    }
    wikiImageWasVisible=false;
}

void MainWindow::refreshWikiChips()
{
    if(!ui||!ui->editorlist)
        return;
    for(teEditor* editor:ui->editorlist->editorlist){
        if(auto* page=dynamic_cast<WikiEditorPage*>(editor))
            page->refreshChips();
    }
}

void MainWindow::notifyWikiAliasesChanged()
{
    refreshWikiChips();
    if(wikiManager&&wikiManager->isVisible()&&!wikiManager->isDirty())
        wikiManager->reload();
}

void MainWindow::setWikiEditorFetching(bool busy)
{
    if(!ui||!ui->editorlist)
        return;
    for(teEditor* editor:ui->editorlist->editorlist){
        if(auto* page=dynamic_cast<WikiEditorPage*>(editor))
            page->setFetching(busy);
    }
}

// The window has no true non-rectangular shape (no mask), border-radius of menubar only works on
// Its own background drawing; the hover background for menu item selection highlight, close/maximize button are all
// Rectangle drawing will overflow outside the rounded corners of 7px (QMenuBar::item of Qt does not support: first
// Pseudo state, so relying on QSS to add rounded corners to the "first menu item" alone will not work).
// Here, add a rounded corner to menubar itself mask, physically cut off the overflow part, and highlight it naturally
// Fits rounded corners and has nothing to do with menu font size.
void MainWindow::paintEvent(QPaintEvent* event)
{
    QMainWindow::paintEvent(event);

    // Place a layer of the same color as menubar under the pseudo title bar.
    // This window is WA_TranslucentBackground, Qt will not paint the background for it (QSS
    // background-color does not take effect on top-level windows without system background), so menubar and
    // As long as there is 1 device pixel between the central controls that is not covered, the desktop wallpaper will be revealed - in
    // On a screen with fractional scaling such as 125%/150%, a border of 1 logical pixel will be spread into 2 device pixels.
    // The gaps are more visible (this is why they are invisible on a small screen at 100% zoom).
    if (!ui || !ui->menuBar)
        return;
    const int bottom = ui->menuBar->geometry().bottom() + 1;
    if (bottom <= 0)
        return;

    // The bar ends on a logical pixel edge; at 125%/150% that edge sits between
    // two device pixels (26*1.25 = 32.5, 40*1.5 = 60), so any antialiased edge
    // drawn there becomes a half-transparent device row, and on a
    // WA_TranslucentBackground window the wallpaper shows through that row: the
    // "1px seam" between the bar and the body. Round the covered area UP to the
    // next whole device row and paint it opaque (no AA), so no row under the bar
    // is ever only partially covered.
    const qreal dpr = devicePixelRatioF();
    const qreal devBottom = std::ceil(bottom * dpr - 1e-6);   // exclusive device row, >= the bar's edge
    const qreal snappedBottom = devBottom / dpr;              // logical y landing on that device edge
    const QColor barColor(27, 27, 27);

    if (isMaximized()) {
        // When maximized, the entire menu bar is on the screen (the white space at the top has been lost by the shrinking of the content), here
        // Just fill in the 1 device pixel gap between the menu bar and the middle control. Redrawing the entire bar will cause the menu bar to
        // After the window is enlarged, the bottom part is redrawn first, and the three window buttons on the right side of the menu bar are no longer redrawn when the frame is in use.
        // It looks like the button has disappeared from the screen (you can drag it back and see it again).
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, false);
        painter.fillRect(QRectF(0, snappedBottom - 2.0, width(), 2.0), barColor);
        return;
    }

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(Qt::NoPen);
    painter.setBrush(barColor);                    // == background-color of QMenuBar
    const qreal radius = 7.0;                      // == QSS of border-top-*-radius
    QPainterPath strip;
    strip.moveTo(0, snappedBottom);
    strip.lineTo(0, radius);
    strip.quadTo(0, 0, radius, 0);
    strip.lineTo(width() - radius, 0);
    strip.quadTo(width(), 0, width(), radius);
    strip.lineTo(width(), snappedBottom);
    strip.closeSubpath();
    painter.drawPath(strip);
}

// The maximized state is given to Windows to hold (IsZoomed):
//   1. Drag the title bar from the upper edge of the screen to restore the window;
//   2. Double-click the title bar, drag it to the top of the screen to adsorb it, and click the maximize button. The three paths behave the same;
//   3. The restored size is recorded by the system and no additional saving is required.
//
// Don't setGeometry yourself while maximizing. In this case, the system will be in a "maximized but window rectangle is not expanded" state.
// Status: The window is only attached to the upper left corner of the workspace, and WM_NCCALCSIZE pins the client area to the workspace.
// The client area is larger than the window, and the content will flow out of the screen from all sides.
void MainWindow::updateMaximizedContentInset()
{
    // After the translucent window is maximized, the window rectangle = working area + a circle of invisible borders (about 9 physical pixels on each side,
    // See windows_frame.h). The client area cannot be narrowed (the canvas of Qt will not be enlarged accordingly), so the content
    // It shrinks inward so much: the menu bar and the middle splitter shrink together, and the visible border falls exactly on the work area.
    HWND hwnd = reinterpret_cast<HWND>(winId());
    const int overshoot = teMaximizedFrameOvershoot(hwnd);       // physical pixels
    const double scale = getWindowScale(hwnd);                   // 1.0 / 1.25 / 1.5
    const int inset = overshoot > 0 ? qRound(overshoot / scale) : 0;
    setContentsMargins(inset, inset, inset, inset);
    // Rounded corners are for windows that "float on the desktop": when maximized, the content is already attached to the screen, and then press Rounded Corners to cut off the two upper corners.
    // The desktop will be exposed in the corner of the screen, so here you can clear/restore the mask of the menu bar.
    updateMenuBarMask();
}

void MainWindow::toggleMaximize()
{
    HWND hwnd = reinterpret_cast<HWND>(winId());
    // Based on the system status: Qt The window status recorded may be behind (the window was dragged out from the maximized state, or the last time
    // Switching is interrupted in the middle), the message Qt will appear "No response after clicking, you must click a second time".
    const bool zoomed = ::IsZoomed(hwnd) != 0;

    if (zoomed) {
        showNormal();
        // Qt did not follow the restore (it will directly swallow this call when the status is not synchronized): directly let the system restore.
        if (::IsZoomed(hwnd))
            ::ShowWindow(hwnd, SW_RESTORE);
    } else {
        showMaximized();
        // Same as above: If the system does not really enter the maximized state, just fill it in once to ensure that the state is flipped every time you click.
        if (!::IsZoomed(hwnd))
            ::ShowWindow(hwnd, SW_MAXIMIZE);
    }
    updateMaximizedContentInset();
    updateWindowGlyphs();
}

void MainWindow::updateWindowGlyphs()
{
    if (!maximize_btn)
        return;
    const bool zoomed = ::IsZoomed(reinterpret_cast<HWND>(winId())) != 0;
    maximize_btn->setGlyph(zoomed ? WindowGlyphButton::Glyph::Restore
                                  : WindowGlyphButton::Glyph::Maximize);
}

void MainWindow::changeEvent(QEvent* event)
{
    // Double-clicking the title bar, dragging it to the top of the screen and adsorbing it will automatically enter the maximized state: the content will be recalculated when the state changes.
    if (event->type() == QEvent::WindowStateChange) {
        // The path bubble is an unowned tool window now (see the hover handler):
        // it does not follow the main window's minimize on its own.
        if (isMinimized() && picturePathPreview)
            picturePathPreview->hideNow();
        if (isMinimized() && provenancePopup)
            provenancePopup->dismiss();
        QTimer::singleShot(0, this, [this]{
            updateMaximizedContentInset();
            updateWindowGlyphs();
            // The entire window is redrawn simultaneously. When maximized, the window rectangle is expanded by the system, but the client area is still the original size.
            // (The canvas of the translucent window will not be enlarged accordingly). The right half of the sub-control may miss the drawing.
            // The three window buttons are completely blank. A full amount of repaint can be filled in at a cost of only one frame.
            repaint();
        });
    }
    QMainWindow::changeEvent(event);
}

void MainWindow::updateMenuBarMask()
{
    QMenuBar* mb = ui->menuBar;
    if (!mb)
        return;
    // When maximized, the content is close to the edge of the screen, and the rounded corners at the upper corners will expose a strip of the desktop, so there is no need to cover it.
    if (isMaximized()) {
        if (!mb->mask().isEmpty()) {
            mb->clearMask();
            // The mask only cares about "where to draw". Removing the mask will not automatically redraw the newly exposed area: after the menu bar becomes wider
            // The right half (title, three window buttons) will remain empty and look like the buttons have disappeared.
            mb->update();
        }
        return;
    }
    const QRect r = mb->rect();
    if (r.isEmpty())
        return;

    // The fillet radius is the same as border-top-left/right-radius for QSS.
    // Just click "Whole Row" to cut off the two upper corners: calculate the width of the section where the center of the row falls outside the arc line by line, and then use
    // Integer rectangles are subtracted from the entire area. The old way of writing QPainterPath to QRegion is deliberately not used here:
    // The path is a floating point coordinate, which will be rounded on a screen with fractional scaling such as 125%/150%, even menubar
    // The last line of my own is also discarded, and a 1px desktop wallpaper seam is revealed at the bottom (100% zoomed
    // It will not appear on the screen, so it can only be seen on the big screen).
    const int rad = 7;
    QRegion region(r);
    QRegion corners;
    for (int y = 0; y < rad && y < r.height(); ++y) {
        const double dy = rad - y - 0.5;                        // The vertical distance from the center of the row to the center of the circle
        const double inner = double(rad) * rad - dy * dy;       // The horizontal margin of the row within the circle
        const double dx = inner <= 0.0 ? 0.0 : std::sqrt(inner);
        const int cut = static_cast<int>(std::ceil(double(rad) - dx));
        if (cut <= 0)
            continue;
        const int w = qMin(cut, r.width());
        corners += QRect(0, y, w, 1);
        corners += QRect(r.width() - w, y, w, 1);
    }
    region -= corners;
    if (mb->mask() != region) {
        mb->setMask(region);
        // The mask only determines "where to draw". If you change it, you have to redraw it: when the menu bar becomes wider, the newly exposed section
        // It does not belong to any invalid area, and update is always empty (the window button seems to have disappeared).
        mb->update();
    }
}

namespace {
/// The keys handleGlobalNavKey() routes: picture switching, tag list cursor and
/// the tag clipboard. Everything else is none of the window's business.
bool isNavigationKey(const QKeyEvent& event)
{
    const int key = event.key();
    const Qt::KeyboardModifiers mods = event.modifiers();
    if (key == Qt::Key_Up || key == Qt::Key_Down)
        return (mods & ~Qt::KeypadModifier) == 0;
    if (key == Qt::Key_Left || key == Qt::Key_Right)
        return (mods & ~Qt::KeypadModifier) == 0;
    if (key == Qt::Key_C || key == Qt::Key_V)
        return mods == Qt::ControlModifier;
    return false;
}

/// True when `widget` (or anything above it) edits text: the navigation keys then
/// belong to the text, not to a tag list.
bool editsText(QWidget* widget)
{
    for (; widget; widget = widget->parentWidget())
        if (qobject_cast<QLineEdit*>(widget) || qobject_cast<QTextEdit*>(widget)
            || qobject_cast<QPlainTextEdit*>(widget))
            return true;
    return false;
}
} // namespace

bool MainWindow::eventFilter(QObject* watched, QEvent* event)
{
    // A press inside a tag list makes that list the keyboard target; a press
    // anywhere else in this window hands the keyboard back to the middle list.
    // Done here (not only on focus) because the list's scroll area may take the
    // click and its focus, leaving the list itself unfocused.
    if (event->type() == QEvent::MouseButtonPress) {
        if (auto* widget = qobject_cast<QWidget*>(watched)) {
            updateKeyboardTarget(widget);
        }
    }
    // The navigation keys reach the *target* list even when the focus sits
    // somewhere else (the list's scroll area, a button, the window). This is what
    // makes "I clicked a reftag, then ↑/↓" move that list's cursor no matter which
    // child widget ended up with the focus. The event receiver decides whether the
    // window is allowed to take the key: the focus widget for a real key press,
    // and whatever the sender addressed for a synthetic one.
    if (event->type() == QEvent::KeyPress) {
        auto* key = static_cast<QKeyEvent*>(event);
        QWidget* receiver = qobject_cast<QWidget*>(watched);
        if (receiver && isNavigationKey(*key)) {
            if (editsText(receiver))
                return false;
            // Only this window and the image preview take part: dialogs, menus,
            // the dedup window and the tag popup keep their own keys.
            if (receiver->window() != this && receiver->window() != imageWidget)
                return false;
            // The picture list walks the pictures with ↑/↓ itself.
            for (QWidget* widget = receiver; widget; widget = widget->parentWidget())
                if (widget == picturefileListView)
                    return false;
            // The target list is the one the user clicked; it takes the key even
            // when the focus sits somewhere else.
            if (handleGlobalNavKey(key, receiver))
                return true;
        }
    }
    if (watched == ui->menuBar && event->type() == QEvent::Resize)
        updateMenuBarMask();
    // Remember the last floating geometry for the next launch. The commit is
    // debounced so the intermediate frames of a drag that ends in Windows'
    // vertical fill / maximize never become the saved "normal" rect.
    if (watched == this && (event->type() == QEvent::Move || event->type() == QEvent::Resize)) {
        if (!isMaximized() && !isMinimized() && !isFullScreen()
            && !mainWindowIsArranged(this) && !rectFillsScreenAxis(geometry())
            && g_normalGeometryTimer)
            g_normalGeometryTimer->start();
    }
    // The hover highlighting of three window buttons (QSS: hover) occasionally cannot be drawn: small blocks of sub-controls on the semi-transparent window
    // Asynchronous redrawing will be lost (especially obvious after maximizing the switch, but the click function has always been normal, because the hit test is
    // another way). When hovering in and out, the button will be redrawn simultaneously to make up for the lost frames; redraw a 40x26
    // button, the cost is negligible.
    if (watched == close_btn || watched == maximize_btn || watched == minimize_btn) {
        const auto type = event->type();
        if (type == QEvent::HoverEnter || type == QEvent::HoverLeave
            || type == QEvent::Enter || type == QEvent::Leave) {
            // Delay for one beat: wait until the hover state actually takes effect before drawing. repaint() is synchronously refreshing the screen and will not be lost.
            if (auto* btn = qobject_cast<QPushButton*>(watched))
                QTimer::singleShot(0, btn, [btn]{ btn->repaint(); });
        }
    }
    return QMainWindow::eventFilter(watched, event);
}

QList<tePictureFile*> MainWindow::selectedPictureFiles() const
{
    QList<tePictureFile*> files;
    const QModelIndexList rows = picturefileListView->selectionModel()->selectedRows();
    files.reserve(rows.size());
    for (const QModelIndex& index : rows) {
        if (auto* file = index.data(Qt::DisplayRole).value<tePictureFile*>())
            files.append(file);
    }
    return files;
}

void MainWindow::applyPendingSelection()
{
    emitloadlists(QItemSelection(), QItemSelection());
}

void MainWindow::autoSaveTick()
{
    if (autoSaveSec <= 0)
        return;
    // Merge mode: the timer still saves the runtime state (including the merge
    // session and its chips), but saveState() never performs file actions or
    // caption writes; "Save all" is the explicit gesture for those.
    saveState(true);
}

void MainWindow::showLogWindow()
{
    if (!logWindow)
        return;
    liteRaiseOnTop(logWindow, true);
}

void MainWindow::showDedupWindow()
{
    // One instance per run, like gi keeps it in main(): the window owns thread
    // pools and a scan session, and rebuilding it on every click would throw
    // that away. WA_DeleteOnClose lets the user close it for good; QPointer
    // clears itself when that happens.
    if (!dedupWindow) {
        dedupWindow = new ImageDeduplicateWindow(nullptr);
        dedupWindow->setAttribute(Qt::WA_DeleteOnClose);
        // The main window is frameless/translucent; a parented window would be
        // clipped by it. Top level (no parent) is what gi does too.
        dedupWindow->setWindowFlag(Qt::Window, true);
    }

    /*
     * The window has no path picker of its own (and is not getting one), so the
     * action was opening an empty window. Hand it the folders the editor already
     * has open: that is exactly the set the user means by "deduplicate".
     *
     * Only on the first load: clicking the menu again must bring the existing
     * comparison to the front, not throw away the pairs the user already marked.
     */
    if (dedupWindow->sessionSerial() == 0) {
        QStringList folders;
        for (const tePath& path : folder_paths) {
            const QString clean =
                QDir::cleanPath(QDir::fromNativeSeparators(path.qstring));
            if (!clean.isEmpty() && !folders.contains(clean))
                folders.append(clean);
        }
        if (folders.isEmpty() && !defaultPath.isEmpty())
            folders.append(QDir::cleanPath(QDir::fromNativeSeparators(defaultPath)));
        if (folders.isEmpty()) {
            createFloatingLabel(this,
                                tr("Open a folder first: deduplication scans the opened folders."));
            return;
        }
        dedupWindow->load(folders);
    }
    liteRaiseOnTop(dedupWindow, true);
}

void MainWindow::showDatasetManager()
{
    // One browser per run: it owns the scan index and the companion viewer, and
    // re-creating it would drop the selection and the open folder.
    if (!datasetBrowser) {
        datasetBrowser = new datasetkit::DatasetBrowserWindow(nullptr);
        datasetBrowser->setAttribute(Qt::WA_DeleteOnClose);
        datasetBrowser->setWindowFlag(Qt::Window, true);
        datasetBrowser->setAutoPastePreference(datasetAutoPaste);
        connect(datasetBrowser, &datasetkit::DatasetBrowserWindow::autoPastePreferenceChanged,
                this, [](bool on) {
                    datasetAutoPaste = on;
                    save_config();
                });
        // The picture list's rename dialog uses the same preference.
        connect(datasetBrowser, &datasetkit::DatasetBrowserWindow::autoPastePreferenceChanged,
                picturefileListView, &tePictureListView::setDatasetAutoPaste);
        // Renames done in the dataset manager must reach the picture list: its
        // rows would otherwise keep the old name/path and save to a file that
        // no longer exists.
        connect(datasetBrowser, &datasetkit::DatasetBrowserWindow::imageRenamed,
                this, &MainWindow::onExternalImageRenamed);
        connect(datasetBrowser, &datasetkit::DatasetBrowserWindow::folderRenamed,
                this, &MainWindow::onExternalFolderRenamed);
    }
    liteRaiseOnTop(datasetBrowser, true);

    QString folder = openedRootFolder();
    if (folder.isEmpty())
        folder = defaultPath;
    // A remembered folder may have been deleted or moved since the last run.
    // Opening the manager must not pop "Not a folder" before the user typed
    // anything, so only auto-open a path that still exists.
    if (!folder.isEmpty() && QFileInfo(folder).isDir())
        datasetBrowser->openDirectory(folder);
}

QString MainWindow::datasetRelativePath(const QString& filePath) const
{
    if (folder_paths.empty())
        return QDir::toNativeSeparators(filePath);

    QStringList folders;
    for (const tePath& path : folder_paths)
        folders.append(QDir::cleanPath(QDir::fromNativeSeparators(path.qstring)));
    if (folders.isEmpty())
        return QDir::toNativeSeparators(filePath);

    // Longest common directory prefix of every opened folder: with two sibling
    // folders the bubble shows "a/x.jpg" / "b/x.jpg" instead of just "x.jpg".
    QStringList parts = folders.first().split(QLatin1Char('/'), Qt::SkipEmptyParts);
    for (int i = 1; i < folders.size(); ++i) {
        const QStringList other =
            folders.at(i).split(QLatin1Char('/'), Qt::SkipEmptyParts);
        int common = 0;
        while (common < parts.size() && common < other.size()
               && parts.at(common).compare(other.at(common), Qt::CaseInsensitive) == 0) {
            ++common;
        }
        parts = parts.mid(0, common);
    }
    QString base = parts.join(QLatin1Char('/'));
    if (base.size() == 2 && base.endsWith(QLatin1Char(':')))
        base += QLatin1Char('/');
    if (base.isEmpty())
        return QDir::toNativeSeparators(filePath);

    const QString cleanFile = QDir::cleanPath(QDir::fromNativeSeparators(filePath));
    QString relative = QDir(base).relativeFilePath(cleanFile);
    if (relative.startsWith(QLatin1String("../"))) {
        // The file is outside the common parent (a root folder was removed from
        // the set); fall back to the opened folder that owns it.
        for (const QString& folder : folders) {
            if (cleanFile.startsWith(folder + QLatin1Char('/'), Qt::CaseInsensitive)) {
                relative = QDir(folder).relativeFilePath(cleanFile);
                break;
            }
        }
    }
    return relative;
}

void MainWindow::checkDatasetIssues(const QString& root)
{
    datasetkit::DatasetIndex index;
    QString error;
    if (!index.scan(root, &error)) {
        telog(QStringLiteral("[dataset] scan failed: %1").arg(error));
        return;
    }
    const QVector<datasetkit::Issue> issues = datasetkit::DatasetScanner::issues(index);
    telog(QStringLiteral("[dataset] %1: %2 image(s), %3 missing caption, %4 empty caption, %5 issue(s)")
              .arg(QDir::toNativeSeparators(index.root()))
              .arg(index.imageCount())
              .arg(index.missingCaptionCount())
              .arg(index.emptyCaptionCount())
              .arg(issues.size()));
    const int maxLogged = 100;
    int logged = 0;
    for (const datasetkit::Issue& issue : issues) {
        if (logged >= maxLogged) {
            telog(QStringLiteral("[dataset] ... %1 more issue(s), see the dataset manager")
                      .arg(issues.size() - maxLogged));
            break;
        }
        telog(QStringLiteral("[dataset][%1][%2] %3")
                  .arg(datasetkit::DatasetScanner::kindName(issue.kind),
                       datasetkit::DatasetScanner::severityName(issue.severity),
                       issue.detail));
        ++logged;
    }
    if (!issues.isEmpty()) {
        createFloatingLabel(this,
                            tr("Dataset check: %1 issue(s) — see the log").arg(issues.size()));
    }
}

QString MainWindow::openedRootFolder() const
{
    if (folder_paths.size() != 1)
        return {};
    return folder_paths.begin()->qstring;
}

tePictureFile* MainWindow::findPictureByPath(const QString& path) const
{
    const QString clean = QDir::cleanPath(QDir::fromNativeSeparators(path));
    for (tePictureFile* file : picturefileModel->picturefiles) {
        if (!file)
            continue;
        if (QDir::cleanPath(QDir::fromNativeSeparators(file->filepath.qstring))
                .compare(clean, Qt::CaseInsensitive) == 0)
            return file;
    }
    return nullptr;
}

namespace {
QString cleanExternalPath(const QString& path)
{
    return QDir::cleanPath(QDir::fromNativeSeparators(path));
}
}

void MainWindow::onExternalImageRenamed(const QString& oldPath,const QString& newPath)
{
    if (!picturefileModel)
        return;
    const QString oldClean = cleanExternalPath(oldPath);
    const QString newClean = cleanExternalPath(newPath);
    if (oldClean.isEmpty() || newClean.isEmpty())
        return;
    for (tePictureFile* file : picturefileModel->picturefiles) {
        if (!file)
            continue;
        if (cleanExternalPath(file->filepath.qstring).compare(oldClean, Qt::CaseInsensitive) != 0)
            continue;
        file->filepath.set(QDir::toNativeSeparators(newClean));
        picturefileModel->updatePicturefile(file);
        return;
    }
}

void MainWindow::onExternalFolderRenamed(const QString& oldPath,const QString& newPath)
{
    if (!picturefileModel)
        return;
    QString oldPrefix = cleanExternalPath(oldPath);
    QString newPrefix = cleanExternalPath(newPath);
    while (oldPrefix.size() > 1 && oldPrefix.endsWith(QLatin1Char('/')))
        oldPrefix.chop(1);
    while (newPrefix.size() > 1 && newPrefix.endsWith(QLatin1Char('/')))
        newPrefix.chop(1);
    if (oldPrefix.isEmpty() || newPrefix.isEmpty() || oldPrefix == newPrefix)
        return;
    const QString oldSlash = oldPrefix + QLatin1Char('/');

    bool changed = false;
    for (tePictureFile* file : picturefileModel->picturefiles) {
        if (!file)
            continue;
        const QString clean = cleanExternalPath(file->filepath.qstring);
        if (clean.compare(oldPrefix, Qt::CaseInsensitive) != 0
            && !clean.startsWith(oldSlash, Qt::CaseInsensitive))
            continue;
        file->filepath.set(QDir::toNativeSeparators(newPrefix + clean.mid(oldPrefix.size())));
        picturefileModel->updatePicturefile(file);
        changed = true;
    }

    // The opened-folder set and the saved default path have to follow the
    // folder too, otherwise the next open/duplicate check points at a folder
    // that no longer exists.
    std::set<tePath> updatedFolders;
    bool foldersChanged = false;
    for (const tePath& entry : folder_paths) {
        const QString clean = cleanExternalPath(entry.qstring);
        if (clean.compare(oldPrefix, Qt::CaseInsensitive) != 0
            && !clean.startsWith(oldSlash, Qt::CaseInsensitive)) {
            updatedFolders.insert(entry);
            continue;
        }
        tePath replacement(QDir::toNativeSeparators(newPrefix + clean.mid(oldPrefix.size())));
        if (clean.compare(oldPrefix, Qt::CaseInsensitive) == 0 && entry.qstring.endsWith(QLatin1Char('/')))
            replacement.set(QDir::toNativeSeparators(newPrefix) + QLatin1Char('/'));
        updatedFolders.insert(replacement);
        foldersChanged = true;
    }
    if (foldersChanged)
        folder_paths = std::move(updatedFolders);

    const QString defaultClean = cleanExternalPath(defaultPath);
    if (defaultClean.compare(oldPrefix, Qt::CaseInsensitive) == 0
        || defaultClean.startsWith(oldSlash, Qt::CaseInsensitive))
        defaultPath = QDir::toNativeSeparators(newPrefix + defaultClean.mid(oldPrefix.size()));
    if (changed || foldersChanged)
        save_config();
}

void MainWindow::buildMergeBar()
{
    mergeBar = new QFrame;
    mergeBar->setObjectName(QStringLiteral("mergeBar"));
    mergeBar->setFixedHeight(34);
    mergeBar->setStyleSheet(QStringLiteral(
        "#mergeBar{background:#241a3a;border-bottom:1px solid #6045d6;}"
        "#mergeBar QLabel{color:#ffd23f;font-weight:bold;}"
        "#mergeBar QPushButton{color:white;border:1px solid #6045d6;"
        "background:#2d2050;padding:3px 10px;border-radius:3px;}"
        "#mergeBar QPushButton:hover{background:#3d2b70;}"));
    auto* layout = new QHBoxLayout(mergeBar);
    layout->setContentsMargins(10, 0, 10, 0);
    layout->setSpacing(8);
    mergeLabel = new QLabel;
    layout->addWidget(mergeLabel, 1);
    auto* saveButton = new QPushButton(tr("Save all"));
    saveButton->setIcon(svgicon::menuIcon(QStringLiteral(":/icons/save.svg")));
    connect(saveButton, &QPushButton::clicked, this, [this] { saveMergeAll(); });
    layout->addWidget(saveButton);
    auto* saveOpenedButton = new QPushButton(tr("Save opened"));
    saveOpenedButton->setToolTip(tr("Write the captions of the pictures you opened, "
                                    "stay in merge mode (no file actions)"));
    saveOpenedButton->setIcon(svgicon::menuIcon(QStringLiteral(":/icons/save.svg")));
    connect(saveOpenedButton, &QPushButton::clicked, this, [this] { saveMergeOpened(); });
    layout->addWidget(saveOpenedButton);
    auto* cacheButton = new QPushButton(tr("Rebuild cache"));
    cacheButton->setIcon(svgicon::menuIcon(QStringLiteral(":/icons/refresh-cw.svg")));
    cacheButton->setToolTip(tr("Rebuild image_features.tscch for folder A"));
    connect(cacheButton, &QPushButton::clicked, this, [this] { rebuildMergeCache(); });
    layout->addWidget(cacheButton);
    auto* exitButton = new QPushButton(tr("Exit merge mode"));
    exitButton->setIcon(svgicon::menuIcon(QStringLiteral(":/icons/log-out.svg")));
    connect(exitButton, &QPushButton::clicked, this, [this] { leaveMergeModeInteractive(); });
    layout->addWidget(exitButton);
    mergeBar->hide();
}

void MainWindow::refreshMergeBar()
{
    if (!mergeMode || !mergeSession || !mergeLabel)
        return;
    const MergePlan& plan = mergeSession->plan();
    mergeLabel->setText(tr("Merge mode - pairs: %1, B-only imported: %2")
                            .arg(plan.pairs.size())
                            .arg(plan.imported.size()));
}

void MainWindow::showMergePairWindow()
{
    if (!mergePairWindow) {
        mergePairWindow = new MergePairWindow(nullptr);
        mergePairWindow->setAttribute(Qt::WA_DeleteOnClose);
        connect(mergePairWindow, &MergePairWindow::mergeRequested,
                this, &MainWindow::enterMergeMode, Qt::DirectConnection);
        connect(mergePairWindow, &MergePairWindow::comparePairsRequested,
                this, &MainWindow::openMergeCompare, Qt::DirectConnection);
    }
    mergePairWindow->setARoot(openedRootFolder());
    liteRaiseOnTop(mergePairWindow, true);
}

void MainWindow::openMergeCompare(const QVector<QPair<QString, QString>>& pairs)
{
    if (pairs.isEmpty() || !mergePairWindow)
        return;
    if (!mergeCompareWindow) {
        mergeCompareWindow = new ImageDeduplicateWindow(nullptr);
        connect(mergeCompareWindow, &ImageDeduplicateWindow::importSessionClosed,
                this, &MainWindow::onMergeCompareClosed);
    }

    // Carry the decisions already made in the pair window into the compare
    // session; otherwise opening it would silently reset them to Pending.
    QVector<ImageDeduplicateWindow::PairInitialState> states;
    const MergePlan& plan = mergePairWindow->plan();
    for (const MergePair& pair : plan.pairs) {
        int state = int(PairState::Pending);
        switch (pair.decision) {
        case MergeDecision::RemoveA:    state = int(PairState::RemovedA); break;
        case MergeDecision::RemoveB:    state = int(PairState::RemovedB); break;
        case MergeDecision::RemoveBoth: state = int(PairState::RemovedBoth); break;
        case MergeDecision::Jump:       state = int(PairState::Skipped); break;
        case MergeDecision::Pending:    state = int(PairState::Pending); break;
        }
        ImageDeduplicateWindow::PairInitialState one;
        one.pathA = mergeAbsolutePath(plan.aRoot, pair.aRel);
        one.pathB = mergeAbsolutePath(plan.bRoot, pair.bRel);
        one.state = state;
        states.append(one);
    }

    ImageDeduplicateWindow* window = mergeCompareWindow.data();
    // Same batch that is already open: just bring it forward. Pushing the
    // preview's states here would overwrite decisions the user is making in the
    // live compare window (they are only exported when it closes).
    if (window->sessionActive() && window->hasPairBatch(pairs)) {
        mergeCompareActive = true;
        bringMergeCompareForward(window);
        return;
    }

    mergeCompareActive = true;
    // Show it *before* the session starts. Creating, loading and only then
    // showing made the first click look dead when the load took a moment - and
    // it never appeared at all when another session was still busy and the
    // request had to queue.
    telog(QStringLiteral("[merge] compare: %1 pairs").arg(pairs.size()));
    bringMergeCompareForward(window);
    // Pair mode is the dedup window's "explicit pairs, deferred file ops" path:
    // a/s/d compare exactly these pairs and nothing touches the disk. A same
    // batch that is merely closed is reused inside loadPairSessionWithStates().
    window->enqueueSession(tr("Tag merge compare"),
                           [this, window, pairs, states] {
        window->loadPairSessionWithStates(pairs, states);
        mergeCompareActive = true;
        mergeCompareSerial = window->sessionSerial();
        bringMergeCompareForward(window);
    });
}

void MainWindow::bringMergeCompareForward(ImageDeduplicateWindow* window)
{
    if (!window)
        return;
    // A window raised in the same event that mapped it can still end up behind
    // its owner on Windows (and a menu-bar action may still have its popup
    // open); liteRaiseOnTop waits for the popup and confirms once more.
    liteRaiseOnTop(window, true);
}

void MainWindow::onMergeCompareClosed()
{
    if (!mergeCompareActive || !mergeCompareWindow)
        return;
    if (mergeCompareWindow->sessionSerial() != mergeCompareSerial)
        return;                             // another session replaced ours
    mergeCompareActive = false;
    QVector<MergeCompareResult> mapped;
    const QVector<ImageDeduplicateWindow::ImportPairResult> results =
        mergeCompareWindow->importPairResults();
    mapped.reserve(results.size());
    for (const auto& result : results) {
        MergeCompareResult one;
        one.aPath = result.pathA;
        one.bPath = result.pathB;
        one.state = result.state;
        one.removedMask = result.removedMask;
        mapped.append(one);
    }
    if (mergePairWindow)
        mergePairWindow->applyCompareResults(mapped);
}

void MainWindow::enterMergeMode(const QString& planPath)
{
    if (mergeMode && !leaveMergeModeInteractive())
        return;

    MergePlan plan;
    QString error;
    if (!readMergePlan(planPath, &plan, &error)) {
        liteError(this, tr("Merge tags"),
                  tr("Could not read %1:\n%2").arg(planPath, error));
        return;
    }
    if (plan.mergeableCount() == 0) {
        liteInfo(this, tr("Merge tags"),
                 tr("This plan has no pair to merge (all Jump / Remove both)."));
    }

    const QString current = QDir::cleanPath(QDir::fromNativeSeparators(openedRootFolder()));
    const QString wanted = QDir::cleanPath(QDir::fromNativeSeparators(plan.aRoot));
    if (current.compare(wanted, Qt::CaseInsensitive) != 0) {
        // The plan names A's files exactly as they were scanned. Renaming
        // duplicate stems here would invalidate every aRel in the plan.
        if (!openFolderPath(plan.aRoot, true, true, false))
            return;
    }

    mergeSession->setPlan(plan);
    mergeMode = true;
    mergeBar->show();
    ui->taglist->setMergeActionsVisible(true);
    applyMergePictureFilter(true);
    // The "all tags" tab follows the picture filter: only pictures in the plan
    // contribute rows while the merge is being reviewed.
    if (ui->GlobalMultiTaglistView->model) {
        const QList<tePictureFile*> mergeFiles = mergePictureFiles();
        ui->GlobalMultiTaglistView->model->setAllowedFiles(mergeFiles);
        ui->GlobalMultiTaglistView->model->clear();
        ui->GlobalMultiTaglistView->model->loadFiles(mergeFiles, false);
    }
    refreshMergeBar();
    telog(QStringLiteral("[merge] plan %1: %2 pairs, %3 B-only")
              .arg(planPath).arg(plan.pairs.size()).arg(plan.bOnly.size()));

    // Eager preparation: every pair's B rows exist right away, so a picture's
    // tag count never changes behind the user's back on first click, and the
    // "all tags" tab sees the B additions from the start. What
    // stays lazy is the reviewed work: only pictures the user opened or edited
    // are written by "Save opened".
    ensureAllMergePicturesPrepared();

    // Re-show the current picture through the merge path: prepare() appends B's
    // tags and the load runs the editor scan (MERGE-05 steps 1-3). A multi
    // selection would show the multi tag list, which has no merge chips.
    const QList<tePictureFile*> selected = selectedPictureFiles();
    const bool selectionIsMergePicture =
        selected.size() == 1 && mergeSession->isMergePicture(selected.first()->filepath.qstring);
    const int firstRow = firstVisiblePictureRow();
    ui->taglist->closeCaption();
    if (!selectionIsMergePicture && firstRow >= 0)
        picturefileListView->selectIndexList({picturefileModel->index(firstRow, 0)});
    else
        applyPendingSelection();
}

bool MainWindow::ensureAllMergePicturesPrepared()
{
    if (!mergeSession)
        return false;
    const MergePlan& plan = mergeSession->plan();
    bool didWork = false;
    for (const MergePair& pair : plan.pairs) {
        const QString aPath = mergeAbsolutePath(plan.aRoot, pair.aRel);
        if (!mergeSession->isMergePicture(aPath))
            continue;
        if (mergeSession->isPrepared(aPath))
            continue;
        tePictureFile* file = findPictureByPath(aPath);
        if (!file)
            continue;                  // applyAll() reports it
        if (!didWork) {
            // The rows are appended by hand below: an inline editor or the tag
            // popup on the shown list must not observe half of it.
            ui->taglist->closeCaption();
            didWork = true;
        }
        mergeSession->prepare(file);
        mergeSession->computeStates(file);
    }
    if (!didWork)
        return true;
    // closeCaption() unloaded the caption area; put back what the selection
    // shows (the merge open path appends nothing new - the rows exist now).
    const QList<tePictureFile*> selected = selectedPictureFiles();
    if (selected.size() == 1)
        ui->taglist->loadCaption(selected.first()->filepath.qstring);
    return true;
}

bool MainWindow::showMergePreview()
{
    const QVector<QPair<QString, QString>> rows =
        mergeSession->previewTexts(picturefileModel->picturefiles);
    if (rows.isEmpty())
        return true;

    QDialog dialog(this);
    dialog.setWindowTitle(tr("Captions to be written"));
    dialog.setStyleSheet(QStringLiteral(
        "QDialog{background:#161616;}"
        "QLabel{color:#e8e8e8;}"
        "QPlainTextEdit{background:#0d0d0d;color:#e8e8e8;"
        "border:1px solid #4c399e;font-family:Consolas,monospace;}"
        "QPushButton{color:white;border:1px solid #6045d6;background:#2d2050;"
        "padding:4px 14px;border-radius:3px;}"));
    auto* layout = new QVBoxLayout(&dialog);
    auto* hint = new QLabel(tr("%1 captions will be written. Review them, then apply.").arg(rows.size()));
    layout->addWidget(hint);
    auto* view = new QPlainTextEdit;
    view->setReadOnly(true);
    view->setLineWrapMode(QPlainTextEdit::NoWrap);
    QString text;
    for (const auto& row : rows)
        text += QStringLiteral("=== %1 ===\n%2\n\n").arg(row.first, row.second);
    view->setPlainText(text);
    layout->addWidget(view, 1);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Ok)->setText(tr("Write captions"));
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);
    dialog.resize(780, 580);
    return dialog.exec() == QDialog::Accepted;
}

void MainWindow::rebuildMergeCache()
{
    if (!mergeMode || !mergeSession)
        return;
    const QString root = mergeSession->aRoot();
    if (root.isEmpty())
        return;
    telog(QStringLiteral("[merge] rebuilding %1/image_features.tscch").arg(root));
    teDetachTask("merge-rebuild-cache", [root] {
        QString error;
        DedupWorker::CacheUpdateStats stats;
        DedupWorker::updateFileEntryCache(root, false, true, {}, {}, &error, &stats);
        QString line;
        if (error.isEmpty()) {
            line = QStringLiteral("[merge] cache rebuilt: %1 entries, %2 reused, %3 recomputed")
                       .arg(stats.total).arg(stats.reused).arg(stats.recomputed);
        } else {
            line = QStringLiteral("[merge] cache rebuild failed: %1").arg(error);
        }
        QMetaObject::invokeMethod(qApp, [line] { telog(line); }, Qt::QueuedConnection);
    });
}

bool MainWindow::focusIsTextEditing() const
{
    // Inline editors live on the viewports they edit, so the parent chain is
    // checked too: a QLineEdit anywhere above the focus widget means the user
    // is typing and the navigation keys belong to the text.
    for (QWidget* widget = QApplication::focusWidget(); widget; widget = widget->parentWidget()) {
        if (qobject_cast<QLineEdit*>(widget) || qobject_cast<QTextEdit*>(widget)
            || qobject_cast<QPlainTextEdit*>(widget))
            return true;
    }
    // The picture list's inline editor needs no check of its own: Qt's item
    // view editors are QLineEdit/QTextEdit widgets with focus, so the parent
    // chain above already caught them.
    return false;
}

void MainWindow::moveKeyboardTargetCursor(int delta,Qt::KeyboardModifiers mods)
{
    // The picture list walks its pictures with ↑/↓ (Shift/Ctrl extend that
    // selection); it keeps them.
    if (QWidget* focus = QApplication::focusWidget()) {
        for (QWidget* widget = focus; widget; widget = widget->parentWidget())
            if (widget == picturefileListView)
                return;
    }
    QWidget* list = keyboardTargetList();
    if (auto* refList = dynamic_cast<teRefTagListWidget*>(list))
        refList->moveSelectionRow(delta, mods);
    else
        moveTagListCursor(delta, mods);
}

void MainWindow::moveTagListCursor(int delta,Qt::KeyboardModifiers mods)
{
    // The same plain/Ctrl/Shift walk the list's own keyPressEvent performs -
    // only without a QKeyEvent, which Qt would deliver to the focus widget
    // instead of the widget it was sent to.
    QWidget* list = keyboardTargetList();
    if (auto* multi = qobject_cast<teSelectionTagListView*>(list)) {
        multi->arrowMove(delta,mods);
        return;
    }
    auto* single = qobject_cast<TagListView*>(list);
    if (!single)
        return;
    if (mods & Qt::ControlModifier)
        single->moveCursorRow(delta);
    else if (mods & Qt::ShiftModifier)
        single->extendCurrentRow(delta);
    else
        single->moveCurrentRow(delta);
}

void MainWindow::copyVisibleTagList()
{
    QWidget* list = keyboardTargetList();
    if (auto* multi = qobject_cast<teSelectionTagListView*>(list))
        multi->copyToClipBoard(false);
    else if (auto* single = qobject_cast<TagListView*>(list))
        single->copy();
}

QWidget* MainWindow::visibleTagListWidget() const
{
    // The tab, not the focus, says which list is on screen. The "All" tab holds
    // its own model (every loaded picture); the "Select" tab swaps the selection
    // list in for a multi picture selection over the single list.
    if (ui && ui->tagListTabWidget && ui->tagListTabWidget->currentWidget() == ui->allList_tab)
        return ui->GlobalMultiTaglistView;
    if (multitaglist && multitaglist->isVisible())
        return multitaglist;
    return ui->taglist;
}

QWidget* MainWindow::keyboardTargetList() const
{
    // The list the user actually works in wins. It is remembered from clicks and
    // focus changes because QApplication::focusWidget() is not enough: clicking a
    // reftag list can leave the focus on the list's scroll area, which would
    // otherwise make the window move the middle list's cursor.
    if (m_keyboardTarget && m_keyboardTarget->isVisible())
        return m_keyboardTarget;
    return visibleTagListWidget();
}

void MainWindow::updateKeyboardTarget(QWidget* from)
{
    if (!ui || !from)
        return;
    // A widget of another window (a menu, a dialog, the dedup window) says nothing
    // about which list is being worked in: keep the target as it was.
    if (from != this && !isAncestorOf(from))
        return;
    for (QWidget* widget = from; widget && widget != this; widget = widget->parentWidget()) {
        if (dynamic_cast<teRefTagListWidget*>(widget)) {
            m_keyboardTarget = widget;
            return;
        }
        if (widget == ui->taglist || widget == multitaglist
            || widget == ui->GlobalMultiTaglistView) {
            m_keyboardTarget = widget;
            return;
        }
    }
    // The click/focus is somewhere else in this window: the middle list of the
    // shown page is the one the keyboard talks to.
    m_keyboardTarget = nullptr;
}

bool MainWindow::handleGlobalNavKey(QKeyEvent* event, QWidget* source)
{
    // Text editing owns the arrows: not only when the key was addressed to the
    // editor itself, but also when the application's focus sits in a text box
    // (an inline editor, the sentence window, the popup's editor). A key that
    // arrives through another widget (the preview's canvas, the window itself)
    // must not switch the picture while the user is typing.
    if (source ? editsText(source) || focusIsTextEditing() : focusIsTextEditing())
        return false;
    const int key = event->key();
    const Qt::KeyboardModifiers mods = event->modifiers();
    if(key==Qt::Key_F&&(mods==Qt::ShiftModifier||mods==Qt::ControlModifier)){
        if(auto* single=qobject_cast<TagListView*>(keyboardTargetList())){
            fetchWikiForTags(single->selectedTagTexts(),true);
            return true;
        }
        return false;
    }
    if((key==Qt::Key_W||key==Qt::Key_D)
       &&(mods==Qt::ControlModifier||mods==Qt::ShiftModifier)){
        if(auto* single=qobject_cast<TagListView*>(keyboardTargetList())){
            if(key==Qt::Key_W)
                single->tagInsertAbove();
            else
                single->tagErase();
            return true;
        }
        return false;
    }
    if (key == Qt::Key_Left || key == Qt::Key_Right) {
        // Plain arrows only: Ctrl+Left and friends stay with whoever wants them.
        if (mods & ~Qt::KeypadModifier)
            return false;
        if (key == Qt::Key_Left)
            picturefileListView->selectPrevious();
        else
            picturefileListView->selectNext();
        return true;
    }
    // The editors' reftag lists are tag lists too: when one of them is the target,
    // ↑/↓ walk *its* cursor (never the middle list's) and Ctrl+C / Ctrl+V work on
    // its selection. Called directly rather than left to the focus chain: the key
    // can arrive here even though the click landed in that list.
    QWidget* list = keyboardTargetList();
    auto* refList = dynamic_cast<teRefTagListWidget*>(list);
    if (key == Qt::Key_Up || key == Qt::Key_Down) {
        if (mods & ~Qt::KeypadModifier)
            return false;
        const int delta = key == Qt::Key_Up ? -1 : 1;
        if (refList) {
            refList->moveSelectionRow(delta, mods);
            return true;
        }
        // The list that is on screen owns the cursor: the "All" tab's list, the
        // selection list while several pictures are selected, or the single
        // picture's list otherwise. Direct call - see moveTagListCursor for why a
        // synthetic key event must not be used.
        moveTagListCursor(delta, mods);
        return true;
    }
    if (refList && key == Qt::Key_C && (mods & Qt::ControlModifier)) {
        refList->copy();
        return true;
    }
    if (refList && key == Qt::Key_V && (mods & Qt::ControlModifier)) {
        refList->paste();
        return true;
    }
    if (key == Qt::Key_C && (mods & Qt::ControlModifier)) {
        // Ctrl+C copies tags - whatever list is displayed - not whatever the
        // focused widget would copy.
        copyVisibleTagList();
        return true;
    }
    return false;
}

void MainWindow::keyPressEvent(QKeyEvent* event)
{
    if (handleGlobalNavKey(event)) {
        event->accept();
        return;
    }
    QMainWindow::keyPressEvent(event);
}

bool MainWindow::saveMergeAll()
{
    if (!mergeMode || !mergeSession)
        return true;
    ensureAllMergePicturesPrepared();
    if (!showMergePreview())
        return false;

    QStringList log;
    QString error;
    const bool ok = mergeSession->applyAll(picturefileModel->picturefiles, &log, &error);
    if (logWindow) {
        for (const QString& line : log)
            logWindow->append(line, LogWidget::Level::Info);
        if (!error.isEmpty())
            logWindow->append(error, LogWidget::Level::Error);
    }
    if (!ok) {
        QStringList lines = log;
        if (!error.isEmpty())
            lines.append(error);
        liteError(this, tr("Merge tags"),
                  tr("Some pairs could not be written:\n\n%1")
                      .arg(lines.join(QLatin1Char('\n'))));
        refreshMergeBar();
        return false;
    }
    save_config();
    finishMergeMode();
    return true;
}

bool MainWindow::saveMergeOpened()
{
    if (!mergeMode || !mergeSession)
        return true;
    QStringList log;
    QString error;
    const bool ok = mergeSession->applyOpened(picturefileModel->picturefiles,
                                              &log, &error);
    if (logWindow) {
        for (const QString& line : log)
            logWindow->append(line, LogWidget::Level::Info);
        if (!error.isEmpty())
            logWindow->append(error, LogWidget::Level::Error);
    }
    if (!ok) {
        QStringList lines = log;
        if (!error.isEmpty())
            lines.append(error);
        liteError(this, tr("Merge tags"),
                  tr("Some captions could not be written:\n\n%1")
                      .arg(lines.join(QLatin1Char('\n'))));
        return false;
    }
    // Stay in merge mode: this is the mid-session save, not the exit.
    save_config();
    saveState(true);
    return true;
}

bool MainWindow::leaveMergeModeInteractive()
{
    if (!mergeMode)
        return true;
    const bool dirty = mergeSession && mergeSession->anyDirty();
    if (dirty) {
        const int answer = liteMessage(
            this, tr("Merge tags"),
            tr("Save the merge results before leaving merge mode?"),
            {{tr("Cancel"), 0}, {tr("Discard"), 2}, {tr("Save"), 1}},
            LiteMessageIcon::Warning, 2);
        if (answer == 0)
            return false;
        if (answer == 1)
            return saveMergeAll();
        // Discard: the in-memory lists still carry the plan's B rows (eager
        // preparation). Reloading the folder is the only way memory agrees
        // with "nothing was written".
        finishMergeMode(true);
        return true;
    }
    finishMergeMode();
    return true;
}

void MainWindow::applyMergePictureFilter(bool active)
{
    if (!picturefileListView || !picturefileModel)
        return;
    QVector<bool> show(picturefileModel->rowCount(), true);
    if (active && mergeSession) {
        for (int row = 0; row < show.size(); ++row) {
            const tePictureFile* file = picturefileModel->picturefiles.value(row);
            show[row] = file && mergeSession->isMergePicture(file->filepath.qstring);
        }
        // Pictures that do not participate in merge will be hidden. There are no mergeable alignments in the plan and the list is empty: merge
        // The numbers and logs will show that the rest are Jump / Remove both, no need to browse again.
    }
    for (int row = 0; row < show.size(); ++row)
        picturefileListView->setRowHidden(row, !show[row]);
}

int MainWindow::firstVisiblePictureRow() const
{
    if (!picturefileListView || !picturefileModel)
        return -1;
    for (int row = 0; row < picturefileModel->rowCount(); ++row)
        if (!picturefileListView->isRowHidden(row))
            return row;
    return -1;
}

QList<tePictureFile*> MainWindow::mergePictureFiles() const
{
    QList<tePictureFile*> out;
    if (!picturefileModel || !mergeSession)
        return out;
    for (tePictureFile* f : picturefileModel->picturefiles)
        if (f && mergeSession->isMergePicture(f->filepath.qstring))
            out.append(f);
    return out;
}

void MainWindow::pruneMergeCancelledMultiTags()
{
    if (multitaglistmodel)
        multitaglistmodel->pruneUnwritableLinks();
    if (ui && ui->GlobalMultiTaglistView && ui->GlobalMultiTaglistView->model)
        ui->GlobalMultiTaglistView->model->pruneUnwritableLinks();
}

void MainWindow::finishMergeMode(bool reload)
{
    if (!mergeMode)
        return;
    const QString root = mergeSession ? mergeSession->aRoot() : QString();
    mergeMode = false;
    if (mergeBar)
        mergeBar->hide();
    if (ui->taglist)
        ui->taglist->setMergeActionsVisible(false);
    if (provenancePopup)
        provenancePopup->dismiss();
    if (mergeSession)
        mergeSession->clear();
    applyMergePictureFilter(false);
    // The "all tags" tab is unrestricted again and gets every loaded picture
    // back (enterMergeMode cleared it down to the merge participants).
    if (ui->GlobalMultiTaglistView->model) {
        ui->GlobalMultiTaglistView->model->setAllowedFiles({});
        ui->GlobalMultiTaglistView->model->clear();
        if (picturefileModel)
            ui->GlobalMultiTaglistView->model->loadFiles(picturefileModel->picturefiles, false);
    }
    // The file actions moved/recycled pictures: reloading A is the only way the
    // model, the thumbnails and the plan stay in agreement.
    if (reload && !root.isEmpty())
        openFolderPath(root, true, false);
}

void MainWindow::onMergeChipClicked(teTag* core, const QString& chipId)
{
    if (!mergeMode || !mergeSession || !core)
        return;
    const QList<tePictureFile*> files = selectedPictureFiles();
    if (files.size() != 1)
        return;
    tePictureFile* file = files.first();
    const MergeSession::ChipResult result = mergeSession->activateChip(file, core, chipId);
    if (result == MergeSession::ChipResult::Changed) {
        if (auto* model = ui->taglist->tagModel())
            model->refreshAll();
        refreshEditorMergeAppearance();
        pruneMergeCancelledMultiTags();
    } else if (result == MergeSession::ChipResult::Dissolved) {
        // MERGE-09: run a full scan with automatic merges disabled, then make
        // sure nothing came back together. The suppressed marks alone would
        // suffice; the scan is the proof the requirement asks for.
        const bool previousSwitch = MergeSwitch;
        MergeSwitch = false;
        ui->editorlist->readList(&file->taglist);
        MergeSwitch = previousSwitch;
        if (auto* model = ui->taglist->tagModel())
            model->refreshAll();
        pruneMergeCancelledMultiTags();
    }
    refreshMergeBar();
}

void MainWindow::onMergeChipHovered(teTag* core, const QString& chipId,
                                    const QPoint& globalPos)
{
    if (!mergeMode || chipId != QLatin1String("merge:modified") || !core
        || core->mergeRecord.absorbedTexts.isEmpty()) {
        if (provenancePopup)
            provenancePopup->dismiss();
        return;
    }
    if (!provenancePopup)
        // Unparented like the path bubble: an owned tool window brings the main
        // window forward when it is shown, which buried the Filter / Editor
        // Layout windows. The destructor deletes it.
        provenancePopup = new ProvenancePopup(nullptr);
    provenancePopup->showFor(core->mergeRecord.survivorText,
                             core->mergeRecord.absorbedTexts,
                             core->mergeRecord.absorbedFrom,
                             globalPos);
}

void MainWindow::onMergeActivateRequested(bool activate)
{
    if (!mergeMode || !mergeSession)
        return;
    const QList<tePictureFile*> files = selectedPictureFiles();
    if (files.size() != 1)
        return;
    tePictureFile* file = files.first();
    QVector<teTag*> cores;
    if (QItemSelectionModel* selection = ui->taglist->selectionModel()) {
        for (const QModelIndex& index : selection->selectedRows()) {
            if (auto* core = index.data(TagListModel::TagCoreRole).value<teTag*>())
                cores.append(core);
        }
    }

    bool dissolved = false;
    for (teTag* core : cores) {
        if (!core || core->mergeState == TagMergeState::None)
            continue;
        if (activate) {
            // M is always active; "activating" it would mean merging again,
            // which MERGE-09 does not allow in place.
            if (core->mergeState != TagMergeState::Modified)
                core->mergeActive = true;
        } else if (core->mergeState == TagMergeState::Modified) {
            dissolved = (mergeSession->activateChip(file, core,
                                                    QStringLiteral("merge:modified"))
                             == MergeSession::ChipResult::Dissolved)
                        || dissolved;
        } else {
            core->mergeActive = false;
        }
    }
    if (dissolved) {
        const bool previousSwitch = MergeSwitch;
        MergeSwitch = false;
        ui->editorlist->readList(&file->taglist);
        MergeSwitch = previousSwitch;
    } else {
        // Chip states travel in the undo snapshots; the batch toggle is not an
        // edit, so the next step has to start from the states it produced.
        file->taglist.refreshUndoBaseline();
    }
    if (auto* model = ui->taglist->tagModel())
        model->refreshAll();
    refreshEditorMergeAppearance();
    pruneMergeCancelledMultiTags();
    refreshMergeBar();
}

void MainWindow::refreshEditorMergeAppearance()
{
    if (!ui || !ui->editorlist)
        return;
    for (teEditor* editor : ui->editorlist->editorlist) {
        if (!editor)
            continue;
        // Walk the widgets, not `controls`: EditorControl is not polymorphic and
        // teRefTagListWidget has no Q_OBJECT, so neither dynamic_cast from the
        // control nor findChildren<T>() can find these lists.
        const QList<QWidget*> widgets = editor->findChildren<QWidget*>();
        for (QWidget* widget : widgets) {
            if (auto* list = dynamic_cast<teRefTagListWidget*>(widget))
                list->refreshMergeAppearance();
        }
    }
}

void MainWindow::attachLogWindow()
{
    if (!logWindow)
        return;
    // An owned window: it is a real top level window (so it is never clipped by
    // this frameless, translucent main window), but it stays above its owner and
    // disappears together with it.
    logWindow->setParent(this);
    logWindow->setWindowFlags(logWindow->windowFlags() | Qt::Window);
}

void MainWindow::emitloadlists(const QItemSelection &selected, const QItemSelection &deselected){
    Q_UNUSED(selected);
    Q_UNUSED(deselected);

    const QList<tePictureFile*> selectedFiles = selectedPictureFiles();
    const int selectcount = selectedFiles.size();

    if (selectcount == 1) {
        ui->editorlist->unloadList();
        if(multitaglist->isVisible()){
            ui->taglist->show();
            multitaglistmodel->clear();
            multitaglist->hide();
        }
        shownMultiTagFiles.clear();
        // The list is a QListView now; its own scrollbar is the one to reset.
        ui->taglist->scrollToTop();
        tePictureFile* file = selectedFiles.first();
        if (mergeMode && mergeSession && mergeSession->isMergePicture(file->filepath.qstring)) {
            // MERGE-05: append B's tags *before* the view loads the list, so the
            // editor scan that load() runs sees them. Classify BEFORE the load
            // too: the classification only reads aKeys/bKeys, and doing it here
            // puts the `+ − M` chips into the undo baseline. The editor scan of
            // load() may open an undo step, and a step whose "before" state has
            // no chips is exactly the "undo lost every mark" bug.
            ui->taglist->closeCaption();
            mergeSession->prepare(file);
            mergeSession->computeStates(file);
            mergeSession->markTouched(file->filepath.qstring);
            ui->taglist->loadCaption(file->filepath.qstring);
            // Merges that happened while this picture was not on screen wrote
            // records without chips; classify them now.
            mergeSession->reclassifyMergedRows(file);
            if (auto* model = ui->taglist->tagModel())
                model->refreshAll();
            // A cancelled merge row (its `+` off / `-` on) is treated as
            // deleted: the multi tag lists stop capturing it.
            pruneMergeCancelledMultiTags();
            refreshMergeBar();
        } else {
            ui->taglist->loadCaption(file->filepath.qstring);
        }
        return;
    }

    if (selectcount == 0) {
        multitaglistmodel->clear();
        shownMultiTagFiles.clear();
        ui->taglist->clear();
        ui->editorlist->unloadList();
        return;
    }

    if(ui->taglist->isVisible()){
        multitaglist->show();
        ui->taglist->hide();
        ui->editorlist->unloadList();
    }

    // Incremental update when only a few files entered/left the selection,
    // full reload otherwise.
    const QSet<tePictureFile*> oldSet(shownMultiTagFiles.begin(),shownMultiTagFiles.end());
    const QSet<tePictureFile*> newSet(selectedFiles.begin(),selectedFiles.end());
    QList<tePictureFile*> removed,added;
    for(tePictureFile* f:shownMultiTagFiles)
        if(!newSet.contains(f))
            removed.append(f);
    for(tePictureFile* f:selectedFiles)
        if(!oldSet.contains(f))
            added.append(f);

    if(!shownMultiTagFiles.isEmpty()
        && (removed.size()+added.size())*2 <= shownMultiTagFiles.size()+selectedFiles.size()){
        if(!removed.isEmpty())
            multitaglistmodel->eraseFiles(removed);
        if(!added.isEmpty())
            multitaglistmodel->loadFiles(added,false);
    }else{
        multitaglistmodel->clear();
        multitaglistmodel->loadFiles(selectedFiles,false);
    }
    shownMultiTagFiles = selectedFiles;
}
void MainWindow::cancelPendingWork()
{
    // Every decode checks this before and after the image reader, so the pool
    // drains within one image instead of one whole folder. Without it the shutdown
    // had to wait for the folder (or, before, forever).
    if (picturefileModel)
        for (tePictureFile* file : picturefileModel->picturefiles)
            file->cancelLoading();
}

MainWindow::~MainWindow()
{
    setWikiProxyChangedHandler({});
    setWikiStoreAlertHandler({});
    // Stop every timer first: none of them may fire while the widgets are gone.
    if (m_navNativeFilter) {
        qApp->removeNativeEventFilter(m_navNativeFilter);
        delete m_navNativeFilter;
        m_navNativeFilter = nullptr;
    }
    if (autoSaveTimer)
        autoSaveTimer->stop();
    if (selectionTimer)
        selectionTimer->stop();

    // Detach the log target before the window that receives the lines dies.
    teSetLogTarget({});

    // Flush a pending move/resize into the saved normal geometry, but never
    // while the window is maximized or snapped (vertical fill / half snap).
    if(!isMaximized()&&!isMinimized()&&!isFullScreen()
       &&!mainWindowIsArranged(this)&&!rectFillsScreenAxis(geometry()))
        mainwindowGeometry=geometry();
    save_config();
    WikiStore::instance().save();
    if(wikiSettings.clearCacheOnExit)
        WikiStore::instance().clearDiskCache();
    // The overlay watches the splitter and the page columns: it has to go before
    // the ui does, or its timer and its application wide filter would reach freed
    // widgets.
    delete connectivityOverlay;
    connectivityOverlay = nullptr;
    delete filterWindow;
    delete imageWidget;
    delete logWindow;
    delete provenancePopup;
    provenancePopup = nullptr;
    delete picturePathPreview;
    picturePathPreview = nullptr;
    delete mergeSession;
    mergeSession = nullptr;
    if (mergePairWindow)
        delete mergePairWindow;
    if (mergeCompareWindow)
        delete mergeCompareWindow;
    delete ui;
    // captionSource is deleted from the `destroyed` handler (see the constructor):
    // the view that points at it is a child widget and dies after this body.
    // Nothing may read the window through this any more: save_config() uses it for
    // the splitter sizes and the geometry, and running it after the window is gone
    // was an access violation on freed memory (the release build reported it as an
    // unhandled win32 exception while closing).
    global_window = nullptr;
}

void MainWindow::save(){
    if(mergeMode){
        // Saving in merge mode is not "write every list": it applies the plan's
        // file actions and the per-row activation filter (MERGE-07/11).
        saveMergeAll();
        return;
    }
    picturefileListView->setProperty("saving",true);
    picturefileListView->style()->unpolish(picturefileListView);
    picturefileListView->style()->polish(picturefileListView);
    QApplication::processEvents();
    picturefileModel->save();
    // Saving captions makes the previous auto-saved recovery snapshot stale.
    // Rewrite it immediately: if every file was saved the picture list is now
    // empty, so even a forced termination before the next autosave tick will
    // not offer recovery for work that is already on disk. Files that failed
    // to save stay in the list and remain recoverable.
    saveState(true);
    save_config();
    QTimer::singleShot(100, [this]() {
        picturefileListView->setProperty("saving",false);
        picturefileListView->style()->unpolish(picturefileListView);
        picturefileListView->style()->polish(picturefileListView);
    });
}

int MainWindow::saveState(bool ifRunning)
{
    QJsonDocument doc;
    QJsonObject configObj;

    configObj.insert("running", ifRunning);
    auto &picturefiles = picturefileModel->picturefiles;

    QJsonArray picturesArr;

    // Runs on the GUI thread (autoSaveTimer / checkSave), so the tag lists are
    // read while nothing else can be mutating them.
    for (tePictureFile* file : picturefiles) {
        QJsonObject picture;
        auto &taglist = file->taglist;

        if (taglist.isSaved)
            continue;

        std::lock_guard<std::recursive_mutex> lg(taglist.tagsMt);

        // New format: Entire text
        picture.insert("filepath", file->filepath.qstring);
        picture.insert("tagsText", taglist.toText());

        // Compatible with legacy status format: labels are saved as arrays
        QJsonArray tags;
        const int tagCount = int(taglist.size());
        for (int t = 0; t < tagCount; ++t) {
            teTag* tag = taglist.at(t);
            if (tag)
                tags.append(QString::fromStdString(joinTag(*tag)));
        }
        picture.insert("tags", tags);

        picturesArr.append(picture);
    }

    configObj.insert("pictures", picturesArr);

    // The merge session travels with the state (plan path, prepared rows and
    // their chips), so a restart during a merge session restores the full
    // review instead of only plain texts.
    if (mergeMode && mergeSession && mergeSession->hasPlan())
        configObj.insert("merge", mergeSession->serializeState(picturefiles));

    doc.setObject(configObj);

    QFile f(appRuntimeStatePath());
    if (f.open(QFile::WriteOnly | QFile::Text)) {
        QTextStream stream(&f);
        stream.setEncoding(QStringConverter::Utf8);
        stream << doc.toJson();
        f.close();
        return 0;
    }
    return -1;
}

int MainWindow::loadState()
{
    QFile f(appRuntimeStatePath());
    if (!f.open(QFile::ReadOnly | QFile::Text)) {
        return -1;
    }

    QTextStream stream(&f);
    stream.setEncoding(QStringConverter::Utf8);
    QString str = stream.readAll();
    f.close();

    QJsonParseError jsonError;
    QJsonDocument doc = QJsonDocument::fromJson(str.toUtf8(), &jsonError);
    if (jsonError.error != QJsonParseError::NoError || doc.isNull())
        return -1;

    QJsonObject configObj = doc.object();
    QJsonArray picturesArr = configObj.value("pictures").toArray();
    const QJsonObject mergeObj = configObj.value("merge").toObject();
    const bool hasMergeState = !mergeObj.isEmpty();

    if (configObj.value("running").toBool()
        && (!picturesArr.isEmpty() || hasMergeState)) {
        // Owned by this window: `main()` shows the window *before* loadState(), so
        // a parentless box came up behind it and looked like the program had
        // stopped responding (its nested event loop swallowed every click).
        if (!liteConfirm(this, tr("Recover session"),
                         tr("An unexpected exit was detected during your last session. "
                            "Load the auto-saved states of your unsaved files?"),
                         tr("Load"), tr("Ignore"), LiteMessageIcon::Question)) {
            return 0;
        }
    } else {
        return 0;
    }

    QList<tePictureFile*> appendPicturelist;
    if (picturesArr.isEmpty() && !hasMergeState)
        return 0;
    clearUndoHistory();

    for (QJsonValue pictureV : picturesArr) {
        QJsonObject picture = pictureV.toObject();
        const QString restoredPath = picture.value("filepath").toString();
        const bool textItem = QFileInfo(restoredPath).suffix().compare(QStringLiteral("txt"), Qt::CaseInsensitive) == 0;
        tePictureFile* newpicture = new tePictureFile(QString(restoredPath), 80, textItem);

        newpicture->taglist.clear();

        // New format: Entire text
        QString tagsText = picture.value("tagsText").toString();
        if (!tagsText.isEmpty()) {
            const auto pieces = splitTextToPieces(tagsText);
            for (const auto& piece : pieces) {
                if (!piece.text.isEmpty()) {
                    newpicture->taglist.initialize_push_back(piece.text, piece.sentence);
                }
            }
        } else {
            // Legacy status format: labels as arrays
            QJsonArray tags = picture.value("tags").toArray();
            for (QJsonValue tagstrV : tags) {
                QString tagstr = tagstrV.toString();
                newpicture->taglist.initialize_push_back(tagstr,false);
            }
        }

        newpicture->taglist.isSaved = false;
        appendPicturelist.push_back(newpicture);
    }

    // Merge session recovery: every prepared picture comes back with its rows
    // and chips. A picture the "pictures" array does not cover (its list was
    // already saved) is created here so the rows have somewhere to live.
    if (hasMergeState && mergeSession) {
        const QJsonArray mergePictures = mergeObj.value(QStringLiteral("pictures")).toArray();
        const QString aRoot = mergeObj.value(QStringLiteral("aRoot")).toString();
        if (!aRoot.isEmpty()) {
            QSet<QString> known;
            for (tePictureFile* file : appendPicturelist)
                known.insert(QDir::cleanPath(QDir::fromNativeSeparators(
                    file->filepath.qstring)).toLower());
            for (const QJsonValue& value : mergePictures) {
                const QString rel = value.toObject().value(QStringLiteral("a")).toString();
                const QString path = mergeAbsolutePath(aRoot, rel);
                const QString key = QDir::cleanPath(QDir::fromNativeSeparators(path)).toLower();
                if (!known.contains(key)) {
                    tePictureFile* file = new tePictureFile(path);
                    file->taglist.isSaved = false;
                    appendPicturelist.push_back(file);
                    known.insert(key);
                }
            }
        }
    }

    ((tePictureFileModel*)ui->picturelist->model())->append(appendPicturelist);

    if (hasMergeState && mergeSession
        && mergeSession->restoreState(mergeObj, appendPicturelist)) {
        mergeMode = true;
        if (mergeBar)
            mergeBar->show();
        ui->taglist->setMergeActionsVisible(true);
        applyMergePictureFilter(true);
        refreshMergeBar();
        telog("[merge] session restored from the runtime state");
    }
    return 0;
}

extern QStringList custom_tags;


bool MainWindow::nativeEvent(const QByteArray &eventType, void *message, qintptr *result)
{
    if (eventType != "windows_generic_MSG")
        return false;

    MSG* msg = static_cast<MSG*>(message);
    QWidget* widget = QWidget::find(reinterpret_cast<WId>(msg->hwnd));
    if (!widget)
        return false;

    switch (msg->message) {

    case WM_NCCALCSIZE: {
        if (msg->wParam) {
            // Borderless window: The entire window is the client area. When maximized, the system will press the window rectangle to the invisible border.
            // Prop outward 9px. The client area cannot be narrowed here: this window is translucent, and the client area is smaller than the window.
            // When rectangular, the canvas of Qt will not be enlarged, and will only be drawn to the size before it was maximized, leaving nothing on the screen.
            // A piece of interface plus the rest of the transparent area. Instead, let the content move inward 9px, see
            // updateMaximizedContentInset()。
            *result = 0;
            return true;
        }
        break;
    }
    case WM_NCHITTEST: {
        // lParam is a physical screen coordinate. Under mixed-DPI multi-monitor setups
        // Qt's global logical coordinates are NOT simply physical / GetDpiForWindow(hwnd):
        // Qt converts native positions using the DPI of the screen/context at that point,
        // so dividing by the window scale and calling mapFromGlobal() can shift local.x()
        // far enough that the right half of the window matches `x >= width - boundaryWidth`
        // and becomes an HTRIGHT resize zone after dragging across monitors.
        //
        // Do the border hit test purely in Win32 physical pixels relative to the native
        // client origin. ClientToScreen() also accounts for the invisible overshoot Windows
        // adds when maximizing a borderless window, which frameGeometry() does not.
        const QPoint phys(GET_X_LPARAM(msg->lParam), GET_Y_LPARAM(msg->lParam));
        POINT origin = {0, 0};
        ::ClientToScreen(msg->hwnd, &origin);
        const QPoint localPhys(phys.x() - origin.x, phys.y() - origin.y);
        RECT cr = {0, 0, 0, 0};
        ::GetClientRect(msg->hwnd, &cr);
        const int clientW = cr.right - cr.left;
        const int clientH = cr.bottom - cr.top;
        const double scale = getWindowScale(msg->hwnd); // e.g. 1.0, 1.25, 1.5, 2.0
        const int edge = qMax(1, qRound(boundaryWidth * scale));
        const bool zoomed = IsZoomed(msg->hwnd) != 0;

        // Widget geometry from Qt is in logical pixels of this window; dividing the
        // physical offset by this window's own scale is exact for those rectangles.
        const QPoint local(qRound(localPhys.x() / scale), qRound(localPhys.y() / scale));
        const QRect barRect(ui->menuBar->mapTo(this, QPoint(0, 0)), ui->menuBar->size());
        const QRect minBtnRect(minimize_btn->mapTo(this, QPoint(0, 0)), minimize_btn->size());
        const QRect lastActionGeom = ui->menuBar->actionGeometry(ui->menuBar->actions().back());
        const int lastActionRightX = barRect.x() + lastActionGeom.x() + lastActionGeom.width();

        LRESULT hit = HTCLIENT;
        // The top strip takes priority over HTCAPTION: it is a resize border even where
        // it overlaps the title bar, otherwise the top edge could only drag the window.
        const bool topEdge = !zoomed && localPhys.y() < edge;
        if (topEdge) {
            if (localPhys.x() < edge)                 hit = HTTOPLEFT;
            else if (localPhys.x() >= clientW - edge) hit = HTTOPRIGHT;
            else                                      hit = HTTOP;
        } else if (barRect.contains(local) && local.x() > lastActionRightX && local.x() < minBtnRect.left()) {
            // HTCAPTION must also be returned while maximized: Windows relies on
            // dragging the title bar down to restore the window.
            hit = HTCAPTION;
        } else if (!zoomed) {
            // Maximized windows have no resizable border, matching normal Windows windows.
            const bool left   = localPhys.x() < edge;
            const bool right  = localPhys.x() >= clientW - edge;
            const bool bottom = localPhys.y() >= clientH - edge;
            if (bottom && left)       hit = HTBOTTOMLEFT;
            else if (bottom && right) hit = HTBOTTOMRIGHT;
            else if (left)            hit = HTLEFT;
            else if (right)           hit = HTRIGHT;
            else if (bottom)          hit = HTBOTTOM;
        }

        if (hit == HTCLIENT)
            return false;   // Hand it back to Qt (it will give the client area/child control itself)
        *result = hit;
        return true;
    }
    default:
        break;
    }
    return QWidget::nativeEvent(eventType, message, result);
}
LRESULT MainWindow::OnTestBorder(const QPoint &pt)
{
    if (::IsZoomed((HWND)this->winId()))
    {
        return HTCLIENT;
    }
    int borderSize = 0;
    int cx = this->size().width();
    int cy = this->size().height();
    QRect rectTopLeft(0, 0, borderSize, borderSize);
    if (rectTopLeft.contains(pt))
    {
        return HTTOPLEFT;
    }
    QRect rectLeft(0, borderSize, borderSize, cy - borderSize * 2);
    if (rectLeft.contains(pt))
    {
        return HTLEFT;
    }
    QRect rectTopRight(cx - borderSize, 0, borderSize, borderSize);
    if (rectTopRight.contains(pt))
    {
        return HTTOPRIGHT;
    }
    QRect rectRight(cx - borderSize, borderSize, borderSize, cy - borderSize * 2);
    if (rectRight.contains(pt))
    {
        return HTRIGHT;
    }
    QRect rectTop(borderSize, 0, cx - borderSize * 2, borderSize);
    if (rectTop.contains(pt))
    {
        return HTTOP;
    }
    QRect rectBottomLeft(0, cy - borderSize, borderSize, borderSize);
    if (rectBottomLeft.contains(pt))
    {
        return HTBOTTOMLEFT;
    }
    QRect rectBottomRight(cx - borderSize, cy - borderSize, borderSize, borderSize);
    if (rectBottomRight.contains(pt))
    {
        return HTBOTTOMRIGHT;
    }
    QRect rectBottom(borderSize, cy - borderSize, cx - borderSize * 2, borderSize);
    if (rectBottom.contains(pt))
    {
        return HTBOTTOM;
    }
    return HTCLIENT;
}

int MainWindow::checkSave(){
    if(mergeMode){
        if(!mergeSession||!mergeSession->anyDirty())
            return 1;
        const int answer=liteMessage(
            this,tr("Merge tags"),tr("Save the merge results?"),
            {{tr("Cancel"),0},{tr("Discard"),2},{tr("Save"),1}},
            LiteMessageIcon::Warning,2);
        if(answer==0)
            return 0;
        if(answer==1)
            return saveMergeAll()?1:0;
        // Discard: the reload that follows throws the unwritten merges away.
        return 1;
    }
    for(tePictureFile*file:picturefileModel->picturefiles){
        if(!file->taglist.isSaved)
            goto saveFlag;
    }
    return 1;
saveFlag:
    const int ret=liteMessage(
        this,tr("Save changes?"),tr("Save changes before continuing?"),
        {{tr("Cancel"),0},{tr("No"),2},{tr("Yes"),1}},
        LiteMessageIcon::Warning,2);
    if (ret == 0) {
        return 0;
    }else if(ret == 1){
        save();
        QJsonDocument doc;
        QJsonObject configObj;

        configObj.insert("running", false);
        doc.setObject(configObj);
        QFile f(appRuntimeStatePath());
        if (f.open(QFile::WriteOnly | QFile::Text)) {
            QTextStream stream(&f);
            stream.setEncoding(QStringConverter::Utf8);
            stream << doc.toJson();
            f.close();
        }
        saveState(false);
        return 1;
    }else{
        saveState(false);
    }
    return 1;
}
std::set<tePath>folder_paths;

QList<QPair<tePath,bool>> is_duplicate_path(const tePath&in){
    if(folder_paths.empty()) return {};
    std::set<tePath>::iterator l = folder_paths.lower_bound(in);

    if(l==folder_paths.end()) return {};
    else if(in==*l||in.isSubpath(*l)) return {{*l,true}};
    else if(l->isSubpath(in)){
        QList<QPair<tePath,bool>> r{{*l,false}};
        for(++l;l!=folder_paths.end();++l){
            if(l->isSubpath(in)){
                r.push_back({*l,false});
            }else return r;
        }return r;
    }
    // Neither an ancestor nor a descendant: nothing to filter.
    return {};
}

namespace {

/// Win32's classic path limit, including the terminating null.
constexpr int kMaxPathLength = 259;

/**
 * @brief Builds `<base>_<number><suffix>` without exceeding the path limit.
 *
 * Only the base name is shortened (from its tail); the `_<number>` marker is
 * never trimmed away - trimming it would turn the candidate back into the name
 * of the file being renamed, which then looks "already taken" for every number.
 */
QString makeCandidateName(const QString& folder,const QString& base,int number,const QString& suffix)
{
    const QString tail = QStringLiteral("_%1").arg(number) + suffix;
    const int prefixLength = folder.size() + 1;         // folder + '/'
    QString trimmed = base;
    while (trimmed.size() > 1 && prefixLength + trimmed.size() + tail.size() > kMaxPathLength)
        trimmed.chop(1);            // trim the tail of the name, never the head
    return trimmed + tail;
}

/// Lower-cased base names of every entry in `folder`, whatever its extension.
///
/// Working with the *base* name (instead of the complete file name) is what
/// makes the result stable: renaming `b.png` to `b_1.png` while `b_1.jpg`
/// exists would just create a new duplicate pair, and the next scan would have
/// to rename again.
QSet<QString> folderBaseNames(const QString& folder)
{
    QSet<QString> bases;
    const QDir dir(folder);
    const QStringList entries = dir.entryList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
    for (const QString& entry : entries)
        bases.insert(QFileInfo(entry).completeBaseName().toLower());
    return bases;
}

}

QRect teImagePreviewGeometry(const QRect& windowRect,const QRect& work)
{
    if(!work.isValid()||!windowRect.isValid())
        return windowRect;
    // The free strip beside the main window, on *its* screen. Measuring it against
    // the primary screen is what put the preview on the wrong monitor: with tqe on
    // the secondary screen the "free space" came out negative (or as wide as the
    // whole primary screen) and setGeometry clamped it into one long window
    // starting there. `work` is the available geometry of the window's own screen.
    const int rightSpace=work.right()-windowRect.right();
    const int leftSpace=windowRect.left()-work.left();
    // A sliver is not a preview: below this the window goes over the main one.
    const int minWidth=qMin(240,qMax(1,work.width()/2));

    QRect target;
    if(rightSpace>=minWidth&&rightSpace>=leftSpace)
        target=QRect(windowRect.right()+1,windowRect.top(),rightSpace,windowRect.height());
    else if(leftSpace>=minWidth)
        target=QRect(work.left(),windowRect.top(),leftSpace,windowRect.height());
    else{
        // No room beside it: the same screen, a usable size, centred.
        const QSize size(work.width()*7/10,work.height()*7/10);
        target=QRect(QPoint(work.center().x()-size.width()/2,
                            work.center().y()-size.height()/2),size);
    }
    // Keep it inside that screen: the main window may itself be taller than the
    // work area (a maximised window on a screen with a taskbar).
    const int top=qBound(work.top(),target.top(),qMax(work.top(),work.bottom()));
    target.moveTop(top);
    target.setHeight(qMax(1,qMin(target.height(),work.bottom()+1-top)));
    return target;
}

teDuplicateStemReport teResolveDuplicateStems(QVector<tePath>& imagePaths)
{
    teDuplicateStemReport report;

    // Group by (folder, base name). Windows file names are case insensitive.
    QHash<QString,QVector<int>> groups;
    for (int i = 0; i < imagePaths.size(); ++i) {
        const QFileInfo info(imagePaths[i].qstring);
        const QString key = info.absolutePath().toLower() + QLatin1Char('|')
                            + info.completeBaseName().toLower();
        groups[key].append(i);
    }

    QHash<QString,QSet<QString>> folderBases;

    for (auto it = groups.cbegin(); it != groups.cend(); ++it) {
        QVector<int> ids = it.value();
        if (ids.size() < 2)
            continue;

        // The first path keeps its name (and therefore the shared caption);
        // every later one is renamed.
        std::sort(ids.begin(),ids.end(),[&](int a,int b){
            return imagePaths[a].qstring < imagePaths[b].qstring;
        });

        const QString folder = QFileInfo(imagePaths[ids[0]].qstring).absolutePath();
        QSet<QString>& bases = folderBases[folder.toLower()];
        if (bases.isEmpty())
            bases = folderBaseNames(folder);

        const QString first = QFileInfo(imagePaths[ids[0]].qstring).fileName();
        telog(QStringLiteral("[dataset] %1 images share the name \"%2\" in %3")
                  .arg(ids.size()).arg(QFileInfo(first).completeBaseName(),folder));
        report.details << QStringLiteral("%1: %2 images with the same name")
                              .arg(folder, QString::number(ids.size()));

        for (int n = 1; n < ids.size(); ++n) {
            const int index = ids[n];
            const QFileInfo info(imagePaths[index].qstring);
            const QString fileName = info.fileName();
            const QString base = info.completeBaseName();
            const QString suffix = fileName.mid(base.size());   // includes the dot
            const QString sourcePath = imagePaths[index].qstring;

            if (!info.exists()) {
                report.skipped++;
                report.details << QStringLiteral("  skipped %1: the file does not exist").arg(fileName);
                telog(QStringLiteral("[dataset] skipped %1: the file does not exist").arg(sourcePath));
                continue;
            }

            // `<base>.txt` is the caption of *every* image called `<base>.*`, so
            // it belongs to the image that keeps the original name. It must never
            // be moved away from it - that would silently strip the tags of the
            // kept image, which is exactly the kind of loss this function exists
            // to prevent. The renamed image gets a copy instead.
            const QString sourceTagPath = folder + QLatin1Char('/') + base + QStringLiteral(".txt");
            const bool hasTagFile = QFileInfo::exists(sourceTagPath);

            // Find a free `<base>_<n>` name. The candidate base is checked
            // against the real folder contents, so
            //  - an unrelated file with that base (any extension) can never be
            //    overwritten, and
            //  - the result cannot contain a new duplicate pair either.
            QString targetName;
            QString targetPath;
            QString targetTagPath;
            QString targetBase;
            bool foundFreeName = false;
            for (int counter = 1; counter <= 9999; ++counter) {
                targetName = makeCandidateName(folder,base,counter,suffix);
                targetBase = targetName.left(targetName.size() - suffix.size());
                if (bases.contains(targetBase.toLower()))
                    continue;
                targetPath = folder + QLatin1Char('/') + targetName;
                targetTagPath = folder + QLatin1Char('/') + targetBase + QStringLiteral(".txt");
                foundFreeName = true;
                break;
            }

            if (!foundFreeName) {
                report.skipped++;
                report.details << QStringLiteral("  skipped %1: no free name could be built").arg(fileName);
                telog(QStringLiteral("[dataset] skipped %1: no free name could be built").arg(sourcePath));
                continue;
            }

            if (!QFile::rename(sourcePath,targetPath)) {
                report.skipped++;
                report.details << QStringLiteral("  skipped %1: the file could not be renamed").arg(fileName);
                tewarn(QStringLiteral("[dataset] could not rename %1 to %2").arg(sourcePath,targetPath));
                continue;
            }

            if (hasTagFile && !QFile::copy(sourceTagPath,targetTagPath)) {
                // Roll the image rename back so the caption layout stays
                // consistent with what the user had before.
                const bool rolledBack = QFile::rename(targetPath,sourcePath);
                report.skipped++;
                report.details << QStringLiteral("  skipped %1: the caption file could not be copied").arg(fileName);
                tewarn(QStringLiteral("[dataset] could not copy the caption of %1; image rename rolled back: %2")
                          .arg(sourcePath, rolledBack ? QStringLiteral("yes") : QStringLiteral("NO - check this file manually")));
                continue;
            }

            // The new base is taken from now on; the old one is never reused.
            bases.insert(targetBase.toLower());

            imagePaths[index].set(targetPath);
            report.renamed++;
            report.details << QStringLiteral("  renamed %1 -> %2").arg(fileName, targetName);
            telog(QStringLiteral("[dataset] renamed %1 to %2").arg(sourcePath,targetPath));
            if (hasTagFile)
                telog(QStringLiteral("[dataset] copied the shared caption %1 to %2")
                          .arg(sourceTagPath, targetTagPath));
        }
    }

    return report;
}

void MainWindow::dialog_LoadPath(bool clear){
    const QString folderPath = QFileDialog::getExistingDirectory(this, tr("Select folder"), defaultPath)+"/";

    if(folderPath.size()<2)return;
    openFolderPath(folderPath,clear);
}

bool MainWindow::openFolderPath(const QString& folderPath, bool clear, bool askSave,
                                bool resolveDuplicates)
{
    // Merge mode owns the folder (the plan is tied to A). Opening another one
    // has to end the review first - otherwise the plan and the list disagree.
    if(mergeMode&&!leaveMergeModeInteractive())
        return false;
    try{
        const tePath rootpath(folderPath);
        QVector<tePath> paths;

        auto collectFrom = [&paths](const tePath& root){
            for(const std::filesystem::directory_entry& entry : std::filesystem::recursive_directory_iterator(root.stdpath)){
                if(!entry.is_directory()&&is_image_file(entry.path()))
                    paths.append(tePath(entry));
            }
        };

        if(clear){
            if(askSave&&!checkSave())
                return false;                     // the user cancelled the save prompt
            picturefileModel->clear();
            clearUndoHistory();
            // A different dataset is being opened: this is the right moment to
            // give the recycled tag/word widgets back to the system.
            widgetpool.realloc();
            widgetpool_ref.realloc();
            folder_paths.clear();
            collectFrom(rootpath);
            folder_paths.insert(rootpath);
        }else{
            const QList<QPair<tePath,bool>> duplicate_list = is_duplicate_path(rootpath);
            if(duplicate_list.size()==1&&duplicate_list.front().second==true)
                return true;
            else if(!duplicate_list.empty()){
                for (const auto& entry : std::filesystem::directory_iterator(rootpath.stdpath)) {
                    if (entry.is_directory()) {
                        const tePath currentPath(QString::fromStdString(entry.path().string())+'/');
                        bool shouldExclude = false;
                        for (const auto& excludedFolder : folder_paths) {
                            if (currentPath.isSubpath(excludedFolder)||currentPath==excludedFolder) {
                                shouldExclude = true;
                                break;
                            }
                        }
                        if (!shouldExclude)
                            collectFrom(currentPath);
                    }else if(is_image_file(entry.path())){
                        paths.append(tePath(entry));
                    }
                }
            }else{
                collectFrom(rootpath);
            }
            folder_paths.insert(rootpath);
        }

        // The picture list follows Windows Explorer's natural name order:
        // `x_2.png` before `x_10.png`. The directory iterator returns the
        // filesystem's plain lexicographic order (`x_10` first), which looked
        // sorted but put numbers out of order.
        QCollator collator;
        collator.setNumericMode(true);
        collator.setCaseSensitivity(Qt::CaseInsensitive);
        std::stable_sort(paths.begin(), paths.end(),
                         [&collator](const tePath& left, const tePath& right) {
            return collator.compare(left.qstring, right.qstring) < 0;
        });

        // Two images with the same base name cannot share one caption file:
        // rename the later ones and tell the user what happened. A merge plan
        // is tied to the names it scanned, so entering merge mode must not
        // rename A's files out from under it (the plan would point at nothing).
        const teDuplicateStemReport report =
            resolveDuplicates ? teResolveDuplicateStems(paths) : teDuplicateStemReport{};
        if (!report.details.isEmpty()) {
            QString text = tr("Some images in the selected folder share the same name.\n"
                              "%1 were renamed, %2 were skipped.\n\nSee the log window for details.")
                               .arg(report.renamed).arg(report.skipped);
            liteWarning(this, tr("Duplicate image names"), text);
        }

        QList<tePictureFile*> appendPicturelist;
        appendPicturelist.reserve(paths.size());
        for (const tePath& path : paths)
            appendPicturelist.push_back(new tePictureFile(path));
        picturefileModel->append(appendPicturelist);
    }catch(const std::exception& e){
        telog(e.what());
        telog("[MainWindow::openFolderPath]: exception occurred, maybe a path contains characters that the C++ runtime cannot handle");
        return false;
    }
    defaultPath=folderPath;
    save_config();
    // DS-10: every opened/added folder is checked once; the result goes to the
    // log and a short hint, and nothing is fixed automatically.
    checkDatasetIssues(folderPath);
    return true;
}

bool is_image_file(const std::filesystem::path &file) {
    // Shared image-format list (common/datasetkit): keeps tqe, Dataset Manager
    // and the dedup module from silently drifting apart (HEIC/HEIF included).
    return datasetkit::isImageExtension(QString::fromStdString(file.extension().string()));
}

void MainWindow::on_sortByLexButton_clicked()
{
    // The multi tag list only *shows* the tags the selected pictures carry; a
    // multi tag holds links to the per picture tags, never copies of them. So
    // reordering its rows cannot reorder - or otherwise touch - the tag list of
    // any single picture.
    if(ui->GlobalMultiTaglistView->model)
        ui->GlobalMultiTaglistView->model->sortByText();
}


void MainWindow::on_sortByOccurrenceButton_clicked()
{
    // Most carried tag first; ties fall back to dictionary order. See
    // on_sortByLexButton_clicked() on why this stays a pure row reorder.
    if(ui->GlobalMultiTaglistView->model)
        ui->GlobalMultiTaglistView->model->sortByOccurrence();
}

// ---------------------------------------------------------------------------
// Session-wide undo/redo
//
// The per-list histories still serve the single TagListView (and the tests),
// but the window keeps one chronological stack built from every list's
// undoStepCommitted. Steps committed in the same event turn (a selection-taglist
// edit fans out to every selected picture) are grouped into one action, so one
// Ctrl+Z undoes the whole gesture. Undo/redo then walks that stack and explains
// the step in a floating label + a log line.
// ---------------------------------------------------------------------------

void MainWindow::trackUndoList(teTagList* list, const QString& name)
{
    if(!list)
        return;
    m_undoListNames.insert(list, name);
    if(list->property("tqeUndoTracked").toBool())
        return;
    list->setProperty("tqeUndoTracked", true);
    connect(list, &teTagList::undoStepCommitted, this,
            [this](teTagList* l, const teTagSnapshotList& before,
                   const teTagSnapshotList& after, const QString& kind,
                   const QString& label, const QString& detail){
                onUndoListStepCommitted(l, before, after, kind, label, detail);
            }, Qt::DirectConnection);
    connect(list, &QObject::destroyed, this, [this, list] {
        pruneUndoList(list);
    });
}

void MainWindow::onUndoListStepCommitted(teTagList* list, const teTagSnapshotList& before,
                                         const teTagSnapshotList& after, const QString& kind,
                                         const QString& label, const QString& detail)
{
    if(!list)
        return;
    if(!m_undoFlushTimer){
        m_undoFlushTimer = new QTimer(this);
        m_undoFlushTimer->setSingleShot(true);
        m_undoFlushTimer->setInterval(0);
        connect(m_undoFlushTimer, &QTimer::timeout, this, &MainWindow::flushPendingUndoSteps);
    }
    // The same list committing again inside one event extends the pending step.
    for(UndoAction& action : m_pendingUndoSteps){
        for(UndoListDelta& delta : action.lists){
            if(delta.list == list){
                delta.after = after;
                if(!kind.isEmpty())
                    action.kind = kind;
                if(!label.isEmpty())
                    action.label = label;
                if(!detail.isEmpty())
                    action.detail = detail;
                m_undoFlushTimer->start();
                return;
            }
        }
    }
    UndoAction action;
    action.kind = kind;
    action.label = label;
    action.detail = detail;
    action.lists.append(UndoListDelta{list, before, after});
    m_pendingUndoSteps.append(action);
    m_undoFlushTimer->start();
}

void MainWindow::flushPendingUndoSteps()
{
    if(m_undoFlushTimer)
        m_undoFlushTimer->stop();
    if(m_pendingUndoSteps.isEmpty())
        return;
    UndoAction combined;
    if(m_pendingUndoSteps.size() == 1){
        combined = m_pendingUndoSteps.first();
    }else{
        QString firstLabel;
        for(const UndoAction& a : m_pendingUndoSteps){
            if(firstLabel.isEmpty())
                firstLabel = a.label;
            combined.lists += a.lists;
            if(teUndoKindPriority(a.kind) > teUndoKindPriority(combined.kind))
                combined.kind = a.kind;
            if(!a.detail.isEmpty()){
                if(!combined.detail.isEmpty())
                    combined.detail += QStringLiteral(" || ");
                combined.detail += a.detail;
            }
        }
        if(combined.kind.isEmpty())
            combined.kind = QStringLiteral("edit");
        combined.label = QStringLiteral("%1 [x%2]").arg(firstLabel).arg(combined.lists.size());
        if(combined.detail.size() > 800)
            combined.detail = combined.detail.left(797) + QStringLiteral("...");
    }
    m_pendingUndoSteps.clear();
    if(m_undoCursor < m_undoSteps.size())
        m_undoSteps.resize(m_undoCursor);
    while(m_undoSteps.size() >= 100)
        m_undoSteps.removeFirst();
    m_undoSteps.append(combined);
    m_undoCursor = m_undoSteps.size();
}

void MainWindow::undoStep()
{
    if(m_undoFlushTimer && m_undoFlushTimer->isActive())
        flushPendingUndoSteps();
    // A gesture done just before Ctrl+Z may still be open on its list (the
    // 0 ms commit timer has not fired yet). Close it so this undo takes that
    // gesture, not the one before it.
    const QList<teTagList*> tracked = m_undoListNames.keys();
    for(teTagList* list : tracked)
        if(list)
            list->commitChange();
    if(!m_pendingUndoSteps.isEmpty())
        flushPendingUndoSteps();
    if(m_undoCursor <= 0){
        liteToast(visibleTagListWidget(), QStringLiteral("undo: nothing to undo"));
        telog(QStringLiteral("[undo] nothing to undo"));
        return;
    }
    const UndoAction action = m_undoSteps.at(m_undoCursor - 1);
    --m_undoCursor;
    for(const UndoListDelta& delta : action.lists){
        if(!delta.list)
            continue;
        if(ui->taglist && ui->taglist->showing_list == delta.list)
            ui->taglist->applySnapshot(delta.before);
        else
            teApplySnapshotToList(delta.list, delta.before);
    }
    refreshEditorMergeAppearance();
    if(mergeMode)
        refreshMergeBar();
    announceUndo(false, action);
}

void MainWindow::redoStep()
{
    if(m_undoFlushTimer && m_undoFlushTimer->isActive())
        flushPendingUndoSteps();
    const QList<teTagList*> tracked = m_undoListNames.keys();
    for(teTagList* list : tracked)
        if(list)
            list->commitChange();
    if(!m_pendingUndoSteps.isEmpty())
        flushPendingUndoSteps();
    if(m_undoCursor >= m_undoSteps.size()){
        liteToast(visibleTagListWidget(), QStringLiteral("redo: nothing to redo"));
        telog(QStringLiteral("[redo] nothing to redo"));
        return;
    }
    const UndoAction action = m_undoSteps.at(m_undoCursor);
    ++m_undoCursor;
    for(const UndoListDelta& delta : action.lists){
        if(!delta.list)
            continue;
        if(ui->taglist && ui->taglist->showing_list == delta.list)
            ui->taglist->applySnapshot(delta.after);
        else
            teApplySnapshotToList(delta.list, delta.after);
    }
    refreshEditorMergeAppearance();
    if(mergeMode)
        refreshMergeBar();
    announceUndo(true, action);
}

void MainWindow::announceUndo(bool redo, const UndoAction& action)
{
    const QString prefix = redo ? QStringLiteral("redo") : QStringLiteral("undo");
    const QString label = action.label.isEmpty() ? action.kind : action.label;
    liteToast(visibleTagListWidget(), QStringLiteral("%1  %2").arg(prefix, label));
    const int ordinal = redo ? m_undoCursor : m_undoCursor + 1;
    QStringList names;
    for(const UndoListDelta& delta : action.lists){
        const QString name = m_undoListNames.value(delta.list, QStringLiteral("?"));
        if(!names.contains(name))
            names.append(name);
    }
    QString detail = action.detail;
    if(detail.size() > 600)
        detail = detail.left(597) + QStringLiteral("...");
    telog(QStringLiteral("[%1 %2/%3] %4 | lists=[%5] %6")
              .arg(prefix)
              .arg(ordinal)
              .arg(m_undoSteps.size())
              .arg(action.kind.isEmpty() ? QStringLiteral("edit") : action.kind,
                   names.join(QStringLiteral(", ")),
                   detail));
}

void MainWindow::pruneUndoList(teTagList* list)
{
    m_undoListNames.remove(list);
    for(UndoAction& action : m_pendingUndoSteps){
        QVector<UndoListDelta> kept;
        for(const UndoListDelta& delta : action.lists)
            if(delta.list != list)
                kept.append(delta);
        action.lists = kept;
    }
    {
        QVector<UndoAction> keepPending;
        for(const UndoAction& action : m_pendingUndoSteps)
            if(!action.lists.isEmpty())
                keepPending.append(action);
        m_pendingUndoSteps = keepPending;
    }
    QVector<UndoAction> next;
    int nextCursor = 0;
    for(int i = 0; i < m_undoSteps.size(); ++i){
        UndoAction action = m_undoSteps.at(i);
        QVector<UndoListDelta> kept;
        for(const UndoListDelta& delta : action.lists)
            if(delta.list != list)
                kept.append(delta);
        action.lists = kept;
        if(action.lists.isEmpty())
            continue;
        if(i < m_undoCursor)
            ++nextCursor;
        next.append(action);
    }
    m_undoSteps = next;
    m_undoCursor = qBound(0, nextCursor, int(m_undoSteps.size()));
}

void MainWindow::clearUndoHistory()
{
    if(m_undoFlushTimer)
        m_undoFlushTimer->stop();
    m_pendingUndoSteps.clear();
    m_undoSteps.clear();
    m_undoCursor = 0;
}
