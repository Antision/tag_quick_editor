#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QHash>
#include <QMainWindow>
#include <QPointer>
#include "teimagewidget.h"
#include"tepicturefile.h"
#include"teeditor.h"
#include "ui_mainwindow.h"
#include "teeditorlistpageview.h"

QT_BEGIN_NAMESPACE
namespace Ui {
class QAbstractNativeEventFilter;

class MainWindow;
}
QT_END_NAMESPACE


/// Automatic merge strength (0-3): 0 duplicates only, 1 Danbooru-safe
/// merges, 2 standard single-person merges, 3 aggressive (multi-person and
/// generic garment words).
extern int mergeLevel;
extern bool MergeSwitch;
extern int nsfwMode;
extern int autoSaveSec;
extern QString defaultPath;
extern QStringList custom_tags;
extern editorListLayout editorlistlayout;
extern int mainWindowSplitterLength[MainWindowWidgetCount];
extern QRect mainwindowGeometry;

bool is_image_file(const std::filesystem::path& file);
extern std::vector<ctag> ctags;
extern QWidget* global_window;

class QMessageBox;
class PicturePathPreview;
namespace datasetkit { class DatasetBrowserWindow; }

/**
 * @brief Paint About Qt and QMessageBox into the same dark color as the program.
 *
 * The style sheet of MainWindow contains `QWidget{color:white}`; the dialog box uses MainWindow as parent,
 * This rule will leak in along the parent chain, and the bottom of the standard dialog box is white - white text on a white background.
 * `QMessageBox::aboutQt()` is a static function and cannot only style a single dialog box, so About Qt
 * Create QMessageBox yourself and then call here.
 */
void applyAboutQtStyle(QMessageBox& box);

/**
 * @brief Opens the tag decorations dialog, applies the result and saves it.
 *
 * The one entry point for "this tag needs a look": the Options menu, the
 * decoration page's title and the custom tag window's chip menu all come here.
 * The dialog only edits the list; the registry, config.json and every shown row
 * are updated here, because only the window knows them.
 *
 * @param seedTag tag to pre-select (empty = just open the list).
 * @return true when the user pressed Save.
 */
bool editTagDecorations(QWidget* parent,const QString& seedTag);
/// Opens the local tag wiki manager (alias visibility + cache settings).
void openTagWikiManager(QWidget* parent,const QString& seedTag=QString());
/// Recomputes the alias pills of every shown tag (after wiki data changed).
void refreshWikiTagChips();

class tePictureFileModel;
class PictureFileCaptionSource;
class MergeLevelSlider;
class WindowGlyphButton;
class teSelectionTagListView;
class teSelectionTagModel;
class LogWidget;
class ConnectivityOverlay;
class ImageDeduplicateWindow;
class MergePairWindow;
class MergeSession;
class ProvenancePopup;
class WikiBrowserWindow;
class WikiManagerWindow;
class QLabel;
class QFrame;

/// Outcome of teResolveDuplicateStems().
struct teDuplicateStemReport{
    int renamed = 0;
    int skipped = 0;
    QStringList details;    ///< one human readable line per affected file
};

/// One picture's tag list inside a session-wide undo action.
struct UndoListDelta{
    teTagList* list = nullptr;
    teTagSnapshotList before;
    teTagSnapshotList after;
};

/// One user gesture, possibly touching several pictures at once (e.g. an edit
/// in the multi-selection tag list). The session-wide undo stack keeps these so
/// Ctrl+Z always undoes the last *gesture*, whichever list produced it.
struct UndoAction{
    QString kind;
    QString label;
    QString detail;
    QVector<UndoListDelta> lists;
};

/**
 * @brief Renames images of one folder that share the same base name.
 *
 * When a training folder contains e.g. `a.png`, `a.jpg` and `a.txt`, only one
 * of the images can own `a.txt`. The later images (sorted by path) are renamed
 * to `a_1.jpg`, `a_2.jpeg`, ... and their caption file is renamed as well.
 *
 * Safety rules:
 *  - a target that already exists in the folder is never overwritten; the next
 *    `_num` is tried instead;
 *  - a file name that would push the full path past the Win32 limit is trimmed
 *    from its tail, then re-checked for collisions;
 *  - if the caption file cannot be moved, the image rename is rolled back;
 *  - anything that cannot be handled is left untouched and reported.
 *
 * @param imagePaths updated in place with the new paths.
 */
/**
 * @brief Where the image preview window goes, given the main window and the
 *        available geometry of the screen that window is on.
 *
 * Beside the main window when the screen has a usable strip there, over it (same
 * screen, 70% size, centred) when it has not - and never outside `work`, which is
 * what keeps a two-monitor setup from producing one very long window that starts
 * on the other screen. Pure, so the placement can be checked without windows.
 */
QRect teImagePreviewGeometry(const QRect& windowRect,const QRect& work);

teDuplicateStemReport teResolveDuplicateStems(QVector<tePath>& imagePaths);

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    MainWindow(QWidget *parent = nullptr);
    Ui::MainWindow *ui;

    WindowGlyphButton*close_btn;
    WindowGlyphButton*maximize_btn;
    WindowGlyphButton*minimize_btn;
    int boundaryWidth=6;
    QSplitter* splitter;
    tePictureFileModel*picturefileModel;
    tePictureListView* picturefileListView;
    /// tqe's CaptionSource: turns the path the tag list asks about into the
    /// tePictureFile the picture list already holds (TV-03).
    PictureFileCaptionSource* captionSource=nullptr;
    /// The 0-3 automatic merge level slider above the picture list.
    MergeLevelSlider* mergeLevelSlider=nullptr;
    teImageWidget*imageWidget=nullptr;
    bool wikiPostImageActive=false;
    bool wikiImageWasVisible=false;
    QString wikiImageBeforePath;
    teSelectionTagModel* multitaglistmodel;
    teSelectionTagListView*multitaglist;
    filterWidget*filterWindow=nullptr;
    EditorListLayoutWidget* editorlistlayoutwidget;
    LogWidget* logWindow=nullptr;
    /// The capture lines over the splitter area (S7); owned by this window.
    ConnectivityOverlay* connectivityOverlay=nullptr;
    /// The deduplication window (common/dedup, Tools menu). Created on first
    /// use, closes and deletes itself; QPointer because the window owns its own
    /// lifetime (it is not a child widget).
    QPointer<ImageDeduplicateWindow> dedupWindow;
    /// A/B pairing window (Tools menu). One instance per run, like the dedup
    /// window; its "merge plan" signal is what starts the merge mode.
    QPointer<MergePairWindow> mergePairWindow;
    /// The merge review of the currently loaded plan (nullptr when inactive).
    MergeSession* mergeSession = nullptr;
    QFrame* mergeBar = nullptr;
    QLabel* mergeLabel = nullptr;
    /// The `M` provenance popup; created on first hover, owned by this window.
    ProvenancePopup* provenancePopup = nullptr;
    /// The dedup window used for the "compare pairs" link of the merge flow.
    /// Separate from `dedupWindow`, so it cannot interrupt the user's own
    /// deduplication session.
    QPointer<ImageDeduplicateWindow> mergeCompareWindow;
    quint64 mergeCompareSerial = 0;
    bool mergeCompareActive = false;
    bool mergeMode = false;
    QTimer* autoSaveTimer=nullptr;
    /// Coalesces picture list selection changes into one tag list reload.
    QTimer* selectionTimer=nullptr;
    /// The files the multi tag list currently represents.
    QList<tePictureFile*> shownMultiTagFiles;
    ~MainWindow();
    void save();
    /// Synchronize the NSFW switch: off keeps the editor visible but masks the
    /// captions of inactive buttons and hides the big title letters; on shows
    /// everything. `rebuildLayout` saves the configuration after a user toggle.
    void applyNsfwMode(bool on, bool rebuildLayout);
    int saveState(bool ifRunning=true);
    int loadState();
    bool nativeEvent(const QByteArray &eventType, void *message, qintptr *result)override;
    /// Paints a strip in the menu bar colour behind the fake title bar. The
    /// window is translucent and paints no background of its own, so any
    /// device pixel between the menu bar and the central widget that layout
    /// rounding leaves uncovered would show the desktop wallpaper (a bright
    /// seam that only shows up at fractional display scaling).
    void paintEvent(QPaintEvent* event) override;
    /// Toggles the *system* maximized state. Windows has to own that state: it is
    /// what makes dragging the title bar down from the screen edge restore the
    /// window, and what keeps the button / double click / drag-to-top paths doing
    /// the same thing. Nothing here (or anywhere else) may call setGeometry while
    /// the window is maximized — see the comment on the implementation.
    void toggleMaximize();
    /// When maximizing, the middle button is replaced with the "Restore" graphic (LW-06).
    void updateWindowGlyphs();
    /// When maximized, the window rectangle will have more "invisible borders" (measured 9 physical pixels) than each side of the workspace. client area
    /// You cannot rely on WM_NCCALCSIZE to narrow it (the translucent window will nail the Qt canvas to the old size, leaving only the upper left corner
    /// There is a picture in one piece), so let the content move in by itself.
    void updateMaximizedContentInset();
    void changeEvent(QEvent* event) override;
    /// Rounded mask for the fake title bar so item hover/selection and the
    /// window buttons cannot paint outside the QMenuBar corner radius.
    void updateMenuBarMask();
    bool eventFilter(QObject* watched, QEvent* event) override;
    /// Unified keyboard: Left/Right switch the picture, Up/Down move the cursor
    /// of the tag list that is on screen, Ctrl+C copies its selection - wherever
    /// the focus is, except while text is being edited (a line edit, or the
    /// inline editor of the picture list). False = the key is none of ours, the
    /// caller passes it on.
    ///
    /// `source` is the widget the key was sent to when that is known (the window's
    /// own event filter passes the receiver); empty means "ask the focus widget".
    bool handleGlobalNavKey(QKeyEvent* event, QWidget* source = nullptr);
    /// Moves the cursor of the tag list that is on screen by `delta` rows, with
    /// the plain/Ctrl/Shift walk of its keyPressEvent. Direct calls, never a
    /// synthetic key event: QApplication::notify() redirects every key event
    /// sent through sendEvent() into the *focus widget* chain, so with the
    /// preview window focused a synthetic Up/Down is handed straight back to the
    /// preview's canvas, which re-emits it and overflows the stack.
    void moveTagListCursor(int delta,Qt::KeyboardModifiers mods);
    /// One ↑/↓ step of the keyboard target list, including Shift/Ctrl (which
    /// extend or keep the selection). Used by the native key filter, which sees
    /// the key before Qt decides that a window without activation has no use for
    /// it.
    void moveKeyboardTargetCursor(int delta,Qt::KeyboardModifiers mods);
    /// Ctrl+C: copies the selection of the tag list that is on screen (the same
    /// list moveTagListCursor() moves), never of whatever widget has the focus.
    void copyVisibleTagList();
    /**
     * @brief The tag list the keyboard talks to: the one that is on screen.
     *
     * The tab decides, not the focus: the "All" tab shows the global multi tag
     * list, the "Select" tab shows the selection list while several pictures are
     * selected and the single picture's list otherwise.
     */
    QWidget* visibleTagListWidget() const;
    /**
     * @brief The tag list the keyboard talks to right now.
     *
     * The list the user last clicked wins; when no tag list was clicked in (or
     * something else in the window was clicked last), the middle list of the shown
     * page does. Focus alone is not enough: clicking a reftag list does not
     * always leave QApplication::focusWidget() on that list (its scroll area can
     * take the click), and the window would then move the other list's cursor.
     */
    QWidget* keyboardTargetList() const;
    /**
     * @brief Remembers which tag list a click landed in.
     *
     * `from` is the widget that received the press. A widget outside this window
     * (a menu, the dedup window, a dialog) is ignored, so it cannot clear the
     * target behind the user's back.
     */
    void updateKeyboardTarget(QWidget* from);
    /// True when the focus widget edits text (or its parent chain does - the
    /// inline editors live on the viewports they edit).
    bool focusIsTextEditing() const;
    void keyPressEvent(QKeyEvent* event) override;
    void emitloadlists(const QItemSelection &selected, const QItemSelection &deselected);
    LRESULT OnTestBorder(const QPoint &pt);
    void checkForUpdate();
    /// Asks every queued thumbnail decode to return without decoding. Called
    /// from main() before the pool is drained, so closing a folder of images does
    /// not make the process wait for the rest of the folder; without it a single
    /// stuck task would block shutdown forever.
    void cancelPendingWork();
    /// Makes the log window an owned window of this one: above it, and destroyed
    /// with it (see common/logwidget).
    void attachLogWindow();
    int checkSave();
    /// Files currently selected in the picture list (one entry per row).
    QList<tePictureFile*> selectedPictureFiles() const;
    void onApplicationClose(){
        if(checkSave()){
            // A normal exit is not an unexpected one. In particular the
            // no-unsaved-files branch of checkSave() returns immediately, so
            // without this the last autosave (running=true plus a snapshot
            // taken before the user clicked Save) survived a clean exit and
            // triggered the recovery prompt on the next start.
            saveState(false);
            QCoreApplication::quit();
        }
    };

public slots:
    void dialog_LoadPath(bool clear=true);
    /// Loads `folderPath` (the body of the Open/Add dialog, also used by the
    /// merge entry which has to open A without a file dialog).
    bool openFolderPath(const QString& folderPath,bool clear=true,bool askSave=true,
                        bool resolveDuplicates=true);
    /// Tools -> Merge Tags: opens the A/B pairing window (one instance per run).
    void showMergePairWindow();
    /**
     * @brief Enters the merge mode for a plan written by the pairing window.
     *
     * Opens the plan's A folder when it is not the one being edited, then shows
     * A pictures with their merged tags and the `+ − M` chips.
     */
    void enterMergeMode(const QString& planPath);
    bool mergeModeActive() const { return mergeMode; }
    /// Options -> NSFW Mode: mask/unmask the NSFW editor; the layout stays put.
    void onNsfwModeToggled(bool on);
    /// Options -> "Tag Edit Popup": the right-hand popup follows every row, or
    /// only previews a selected sentence / over-long tag (see TagListView).
    void onTagEditPopupToggled(bool on);
    /// Applies the pending picture-list selection (debounced).
    void applyPendingSelection();
    /// Runs autoSaveSec after the last change; safely on the GUI thread.
    void autoSaveTick();
    void showLogWindow();
    /**
     * @brief Tools -> Image Deduplication: the shared dedup window (S10).
     *
     * One instance per program run, created on first use. It is a top-level
     * window with its own title bar, not a dialog: the scan runs while the user
     * keeps editing tags here.
     */
    void showDedupWindow();
    /// Tools → Dataset manager…: the shared dataset browser (DS-11).
    void showDatasetManager();
    /// Fetches wiki data for `tags` (Shift+F / context menu). Multi selection
    /// stores the records and opens the alias manager instead of the browser.
    void fetchWikiForTags(const QStringList& tags,bool fullPage);
    /// Opens (or raises) the tabbed wiki browser on `tag`.
    void openWikiForTag(const QString& tag,bool forceRefresh=false);
    /// Opens (or raises) the local wiki manager.
    void openWikiManager(const QString& seedTag=QString());
    /// Stops the running wiki fetch batch (clicking the breathing wiki title).
    void cancelWikiFetch();
    /// Fetches the next tag of the current batch (selected order).
    void fetchNextWikiTag();
    /// Recomputes the alias pills of every row shown in the tag list.
    void refreshWikiChips();
    /// An alias of a tag was shown/hidden elsewhere (the wiki page header):
    /// refresh the rows and the manager when it is open and unedited.
    void notifyWikiAliasesChanged();
    /// Blue breathing effect on the wiki editor title while a fetch is running.
    void setWikiEditorFetching(bool busy);
    /// Shows a Danbooru post image in the image display window while its wiki
    /// tab is current; `restorePictureListImage()` puts the list image back.
    void showWikiPostImage(const QImage& image,const QString& title);
    void restorePictureListImage();
private slots:
    void on_sortByLexButton_clicked();
    void on_sortByOccurrenceButton_clicked();
    /// "Save all" in the merge bar: writes every caption, runs the file actions
    /// and leaves the mode (MERGE-11). Returns false when something failed and
    /// the review stays open so the user can retry.
    bool saveMergeAll();
    /// The mid-session save: writes the captions of the pictures the user
    /// opened, performs no file action, and stays in merge mode.
    bool saveMergeOpened();
    /// Exit requested by the bar / by opening another folder: Save and exit,
    /// Discard, or Cancel when there are unwritten merges.
    bool leaveMergeModeInteractive();
    /// The chip click of an `+ − M` row (MERGE-07/09).
    void onMergeChipClicked(teTag* core,const QString& chipId);
    /// Hovering `M` shows the provenance popup (MERGE-10).
    void onMergeChipHovered(teTag* core,const QString& chipId,const QPoint& globalPos);
    /// Context menu batch toggle of the selected `+ − M` rows (MERGE-07).
    void onMergeActivateRequested(bool activate);
    /// Opens ImageDeduplicateWindow with the pairs (MERGE-02: real comparison).
    void openMergeCompare(const QVector<QPair<QString,QString>>& pairs);
    /// Reads the decisions made in it and pushes them back to the pair window.
    void onMergeCompareClosed();
private:
    /// Shows/raises the compare window, with one deferred raise for the first map.
    void bringMergeCompareForward(ImageDeduplicateWindow* window);
    void buildMergeBar();
    void refreshMergeBar();
    /// Re-applies the merge look (strike-through / inert) to the editor ref
    /// lists after a chip toggled `mergeActive` under them.
    void refreshEditorMergeAppearance();
    /// Leaves the mode without asking and reloads A (file actions changed it).
    /// Leaves merge review. `reload` re-opens A (the file actions moved
    /// pictures); closing the work area does not need that and passes false.
    void finishMergeMode(bool reload=true);
    /**
     * @brief Hides the pictures a merge session has nothing to review on.
     *
     * MERGE-04: the list shows A only - and within A, only the pictures whose
     * tags really take part in the merge (RemoveB, plus RemoveA for a
     * caption-only plan). Jumped or unpaired images are left out.
     */
    void applyMergePictureFilter(bool active);
    /// Every loaded picture that takes part in the merge (the plan's A files).
    QList<tePictureFile*> mergePictureFiles() const;
    /// Drops the multi tag list rows whose every link is a merge row the user
    /// cancelled (not written on save, so it must not be captured either).
    void pruneMergeCancelledMultiTags();
    /// First row not hidden by the merge filter, or -1.
    int firstVisiblePictureRow() const;
    /// Runs the editor scan for every mergeable pair the user never opened, so
    /// "Save all" writes the same text a visit would have produced.
    bool ensureAllMergePicturesPrepared();
    /// Shows the captions about to be written (MERGE-11); false = cancelled.
    bool showMergePreview();
    /// Rebuilds A's image_features.tscch in the background (MERGE-12).
    void rebuildMergeCache();
    tePictureFile* findPictureByPath(const QString& path) const;
    /// The dataset manager renamed an image group on disk: follow the new path
    /// in the picture list so the row name and later saves target the new file.
    void onExternalImageRenamed(const QString& oldPath,const QString& newPath);
    /// The dataset manager renamed a folder: rewrite every picture below it.
    void onExternalFolderRenamed(const QString& oldPath,const QString& newPath);
    /// The single opened root folder, or empty when several are open.
    QString openedRootFolder() const;
    /// Path of `filePath` relative to the common parent of the opened folders.
    QString datasetRelativePath(const QString& filePath) const;
    /// DS-10: scans a freshly opened folder and reports issues to log + hint.
    void checkDatasetIssues(const QString& root);

    // ---- session-wide undo/redo -------------------------------------------
    /// Watches one picture's tag list for committed undo steps.
    void trackUndoList(teTagList* list,const QString& name);
    /// Collects a step; steps of the same event across lists become one action.
    void onUndoListStepCommitted(teTagList* list,const teTagSnapshotList& before,
                                 const teTagSnapshotList& after,const QString& kind,
                                 const QString& label,const QString& detail);
    /// Turns the collected per-list steps into one UndoAction.
    void flushPendingUndoSteps();
    void undoStep();
    void redoStep();
    /// Drops a destroyed picture's list from the history.
    void pruneUndoList(teTagList* list);
    void clearUndoHistory();
    /// Floating label + log line for a finished undo/redo.
    void announceUndo(bool redo,const UndoAction& action);
    QVector<UndoAction> m_undoSteps;
    int m_undoCursor = 0;
    QVector<UndoAction> m_pendingUndoSteps;
    QTimer* m_undoFlushTimer = nullptr;
    QHash<teTagList*,QString> m_undoListNames;

    /// The relative-path bubble next to the tag list (DS-10, hover).
    PicturePathPreview* picturePathPreview = nullptr;
    /// The tag list the keyboard talks to (see keyboardTargetList()). Weak: the
    /// editors rebuild their lists, and a hidden one simply loses the target.
    QPointer<QWidget> m_keyboardTarget;
    /// Reads the arrows straight from the Windows key messages (see
    /// NavNativeFilter in mainwindow.cpp).
    QAbstractNativeEventFilter* m_navNativeFilter = nullptr;
    /// The shared dataset browser, opened by Tools → Dataset manager….
    QPointer<datasetkit::DatasetBrowserWindow> datasetBrowser;
    /// Scrolls every editor's reftag list that owns `core` to that tag (the
    /// reverse of the click-in-a-reftag-list locate).
    void locateTagInEditors(teTag* core);
    /// The tabbed wiki browser (created on first use, owned by this window).
    QPointer<WikiBrowserWindow> wikiBrowser;
    /// The local wiki manager (created on first use, owned by this window).
    QPointer<WikiManagerWindow> wikiManager;
    /// Sequential wiki fetch batch (multiple tags are fetched and opened in the
    /// order they were selected).
    QStringList m_wikiFetchQueue;
    bool m_wikiFetchFull=false;
    bool m_wikiFetchSingle=false;
    bool m_wikiFetchAnyOk=false;
    int m_wikiFetchNext=0;
    quint64 m_wikiFetchGeneration=0;
};

#endif // MAINWINDOW_H
