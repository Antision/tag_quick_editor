#ifndef MERGEPAIRWINDOW_H
#define MERGEPAIRWINDOW_H

/**
 * @file mergepairwindow.h
 * @brief The A/B pairing review (MERGE-02/03): two folders in, a merge plan out.
 *
 * This window is a **pairing preview and post-processing** surface, not the
 * comparison UI. The actual "are these two the same picture" work is done in
 * `ImageDeduplicateWindow` (a/s/d, aligned images, fast switching): after the
 * scan the status label becomes a green link that opens it with the pairs.
 * The table here stays for reviewing / overriding decisions afterwards, and the
 * two thumbnails below it are just previews.
 *
 * A = the folder that stays, B = the folder that is merged into it. An
 * undecided pair is written as Jump (MERGE-02), i.e. it changes nothing. The
 * plan goes to `<A>/mergeplan.json`; the main window then owns the merge mode.
 */

#include "litewindow.h"
#include "mergeplan.h"

// The scanner's FileEntry is the pair window's working set; the dedup module is
// already linked into tqe (S10), so this costs nothing extra here.
#include "dedupworker.h"

#include <QCache>
#include <QImage>
#include <QPointer>
#include <QSet>
#include <QTimer>

#include <atomic>

class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QTableWidget;
class DedupWorker;

class MergePairWindow : public LiteWindow
{
    Q_OBJECT
public:
    explicit MergePairWindow(QWidget* parent = nullptr);
    ~MergePairWindow() override;

    /// Pre-fills A (the folder currently open in the editor, if any).
    void setARoot(const QString& path);
    void setBRoot(const QString& path);
    /// Empty when A/B may be scanned; otherwise the reason shown to the user.
    static QString rootValidationError(const QString& aRoot, const QString& bRoot);
    const MergePlan& plan() const { return m_plan; }
    bool captionOnly() const { return m_plan.captionOnly; }
    /// Test hook: runs the same scan the button runs, without a click.
    void scanForTest(const QString& aRoot,const QString& bRoot);
    bool scanned() const { return m_scanned; }
    /// Test hook: the same code path the table's context menu calls.
    void applyDecisionToSelectionForTest(MergeDecision decision);

    /**
     * @brief Applies the decisions made in ImageDeduplicateWindow.
     *
     * `state` is PairState's integer value (Pending / RemovedA / RemovedB /
     * RemovedBoth / Skipped / Invalid*), `removedMask` the SideBit mask. Jumped
     * pairs contribute their B image to the B-only list (MERGE-03).
     */
    void applyCompareResults(const QVector<MergeCompareResult>& results);

signals:
    /// The plan was written; the main window should enter merge mode.
    void mergeRequested(const QString& planPath);
    /// The host should open ImageDeduplicateWindow with these A/B pairs.
    void comparePairsRequested(const QVector<QPair<QString,QString>>& pairs);

protected:
    void closeEvent(QCloseEvent* event) override;
    /**
     * @brief Re-opening after a handed-over plan starts a fresh scan, so the
     * window is usable again instead of showing a disabled Merge button.
     */
    void showEvent(QShowEvent* event) override;
    bool eventFilter(QObject* watched,QEvent* event) override;

private:
    void buildUi();
    void browseA();
    void browseB();
    void startScan();
    /// A/B text changed: the table belongs to the old roots, so invalidate it.
    void onRootEdited();
    /**
     * @brief Throws the scanned table away and returns to the pre-scan state.
     *
     * Used after the plan was handed over (Merge clicked): the table showed the
     * applied decisions and the Merge button stayed disabled, so re-opening the
     * window looked broken. The folders keep their text; only the scan results
     * go.
     */
    void resetForRescan(const QString& message);
    void onScanProgress(int done, int total);
    void onScanFinished(QVector<FileEntry> files, int epoch);
    void onScanLog(const QString& line);
    /// Pairs the scanned files and fills the table. Shared by the feature scan
    /// and the caption-only quick path.
    void finishPairing();
    /// Pairs m_aFiles with m_bFiles; both vectors are consumed read-only.
    void buildPairs();
    /**
     * @brief Pairs A images with B captions by relative path + base name.
     *
     * Used when B has no images at all, so there is nothing to compare: every
     * A image whose `sub/name.<ext>` has a `sub/name.txt` in B becomes a pair.
     */
    void buildCaptionPairs(const QStringList& captionFiles);
    void fillTable();
    /// Selected pair rows (or the row under the cursor).
    QVector<int> selectedPairRows() const;
    /// Applies one decision to several rows at once (context menu batch).
    void applyDecisionToRows(const QVector<int>& rows, MergeDecision decision);
    void showTableMenu(const QPoint& pos);
    /// Selected pair -> previews; debounced and decoded off the GUI thread.
    void schedulePreview(int row);
    void updatePreviews(int row);
    /// A B caption shown in the preview pane (caption-only plans have no B image).
    void showCaptionPreview(const QString& captionPath);
    void updatePendingState();
    void syncJumpBOnly();
    void addBOnlyRow(const QString& rel);
    void removeBOnlyRow(const QString& rel);
    void setAllBOnly(Qt::CheckState state);
    void updateBOnlyToggle();
    void toggleBOnlyAll();
    void showBOnlyPreview(QListWidgetItem* item);
    void showBOnlyMenu(const QPoint& pos);
    bool copyBOnlyItem(int row,QString* error);
    void importBOnly();
    void saveAndEnter();
    bool readPendingFromTable();
    QVector<QPair<QString,QString>> pairPaths() const;

    QLineEdit* m_aEdit = nullptr;
    QLineEdit* m_bEdit = nullptr;
    QPushButton* m_scanButton = nullptr;
    QLabel* m_statusLabel = nullptr;
    QTableWidget* m_table = nullptr;
    QLabel* m_aPreview = nullptr;
    QLabel* m_bPreview = nullptr;
    QListWidget* m_bOnlyList = nullptr;
    /// Header + list; hidden for a caption-only plan (there are no B images).
    QWidget* m_bOnlySection = nullptr;
    QPushButton* m_bOnlyToggle = nullptr;
    QPushButton* m_enterButton = nullptr;
    QLabel* m_pendingLabel = nullptr;

    QPointer<DedupWorker> m_worker;
    std::atomic<int> m_epoch{0};
    QVector<FileEntry> m_aFiles;
    QVector<FileEntry> m_bFiles;
    /// B-only entries whose bytes already exist in A (still unchecked).
    QSet<QString> m_duplicateBOnly;
    /// B-only from the scan, and the extra ones a Jump contributed.
    QSet<QString> m_naturalBOnly;
    QSet<QString> m_jumpBOnly;
    QSet<QString> m_importedBOnly;
    MergePlan m_plan;
    bool m_scanned = false;
    /// The last scan's plan was handed over to a merge session; re-showing the
    /// window must rescan instead of leaving a dead Merge button.
    bool m_handedOver = false;
    /// B contained image files, so an empty scan result is a read failure and
    /// must not silently fall back to "caption-only".
    bool m_bHadImageFiles = false;
    /// Captions in B with no A image of the same relative base name (caption-only).
    int m_unpairedCaptions = 0;

    QTimer* m_previewTimer = nullptr;
    int m_pendingPreviewRow = -1;
    quint64 m_previewSerial = 0;
    QCache<QString, QImage> m_thumbCache;
};

#endif // MERGEPAIRWINDOW_H
