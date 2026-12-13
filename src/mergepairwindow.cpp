#include "mergepairwindow.h"

#include "dedupenv.h"
#include "deduputils.h"
#include "paircandidates.h"      // shared candidate rule (same as the dedup window)
#include "autopastelineedit.h"
#include "func.h"                 // mergeARoot / mergeBRoot + save_config()
#include "litemessage.h"
#include "mergefileops.h"
#include "nowheelcombobox.h"      // common/ui: the decision combos must not scroll
#include "pairstate_math.h"
#include "svgicon.h"
#include "task_runner.h"

#include <QApplication>
#include <QCloseEvent>
#include <QComboBox>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPushButton>
#include <QShowEvent>
#include <QPixmap>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QStyle>
#include <QTableWidget>
#include <QTextStream>
#include <QVBoxLayout>

#include <algorithm>
#include <atomic>
#include <functional>
#include <thread>
#include <vector>

namespace {

struct MergeScanFolder {
    QString folder;
    QString regexFilter;
    int internal = static_cast<int>(InternalDedup::All);
    bool cache = true;
    bool reuseCache = true;
    int compareSide = -1;
    bool recursive = true;
};

QString cleanRoot(const QString& path)
{
    return QDir::cleanPath(QDir::fromNativeSeparators(path));
}

bool sameRoot(const QString& left, const QString& right)
{
    return cleanRoot(left).compare(cleanRoot(right), Qt::CaseInsensitive) == 0;
}

/// True when `child` is `parent` or sits below it (Windows path rules).
bool isSubPath(const QString& child, const QString& parent)
{
    const QString c = cleanRoot(child);
    const QString p = cleanRoot(parent);
    if (c.isEmpty() || p.isEmpty())
        return false;
    if (c.compare(p, Qt::CaseInsensitive) == 0)
        return true;
    const QString prefix = p.endsWith(QLatin1Char('/')) ? p : p + QLatin1Char('/');
    return c.startsWith(prefix, Qt::CaseInsensitive);
}

bool shaIsNonZero(const FileEntry& entry)
{
    for (char byte : entry.SHA256)
        if (byte)
            return true;
    return false;
}

QByteArray shaKey(const FileEntry& entry)
{
    return QByteArray(reinterpret_cast<const char*>(entry.SHA256), 32);
}

/// Hash radii that make a pair a *candidate* (see dedup::candidatePairs): loose,
/// because a crop/re-encode moves the hashes and the geometric check is what
/// decides. The acceptance radii are the deduplication window's (§ORB 判据).
constexpr int kCandidatePHashRadius = 12;
constexpr int kCandidateDHashRadius = 4;
constexpr int kAcceptPHash = 6;
constexpr int kAcceptDHash = 1;

QString matchDescription(const MergePair& pair)
{
    if (pair.match == QLatin1String("exact"))
        return QStringLiteral("exact (SHA-256)");
    if (pair.match == QLatin1String("caption"))
        return QStringLiteral("caption only (same relative path)");
    QString text = QStringLiteral("similar  pHash %1  dHash %2")
                       .arg(pair.pHashDistance)
                       .arg(pair.dHashDistance);
    if (pair.orbSimilarity > 0.0)
        text += QStringLiteral("  ORB %1%").arg(int(pair.orbSimilarity * 100.0 + 0.5));
    return text;
}

/// The stem of a relative path, i.e. `sub/a.txt` -> `sub/a` (lower case).
QString relativeStem(const QString& rel)
{
    QString path = QDir::fromNativeSeparators(rel);
    const int slash = path.lastIndexOf(QLatin1Char('/'));
    const int dot = path.lastIndexOf(QLatin1Char('.'));
    if (dot > slash)
        path.truncate(dot);
    return path.toLower();
}

/// Every `*.txt` under `root`, relative to it with '/' separators.
QStringList collectCaptionFiles(const QString& root)
{
    QStringList out;
    QDirIterator it(root, QStringList{QStringLiteral("*.txt")}, QDir::Files,
                    QDirIterator::Subdirectories);
    while (it.hasNext()) {
        it.next();
        const QString rel = mergeRelativePath(root, it.filePath());
        if (!rel.isEmpty())
            out.append(rel);
    }
    out.sort(Qt::CaseInsensitive);
    return out;
}

/// Cheap "does B hold a single picture at all?" check. Stops at the first one,
/// so the common case costs nothing next to the feature scan it guards.
bool hasAnyImageFile(const QString& root)
{
    QStringList filters;
    for (const QString& ext : dedup::supportedExtensions())
        filters.append(QStringLiteral("*.") + ext);
    QDirIterator it(root, filters, QDir::Files, QDirIterator::Subdirectories);
    return it.hasNext();
}

QPushButton* iconButton(const QString& icon, const QString& tooltip, QWidget* parent)
{
    auto* button = new QPushButton(parent);
    button->setIcon(svgicon::menuIcon(icon));
    button->setToolTip(tooltip);
    button->setFixedSize(30, 26);
    return button;
}

QString panelStyleSheet()
{
    return QStringLiteral(
        "#mergePanel{background:#161616;}"
        "#mergePanel QLabel{color:#e8e8e8;font-size:13px;}"
        "#mergePanel QLineEdit{background:#0d0d0d;color:#e8e8e8;"
        "border:1px solid #4c399e;border-radius:3px;padding:4px 6px;}"
        "#mergePanel QPushButton{color:white;border:1px solid #6045d6;"
        "background:#2d2050;padding:4px 10px;border-radius:3px;}"
        "#mergePanel QPushButton:hover{background:#3d2b70;border-color:#00d96d;}"
        "#mergePanel QPushButton#bOnlyToggle[active=\"true\"]{background:#1f8f4d;"
        "border-color:#00d96d;}"
        "#mergePanel QTableWidget{background:#0d0d0d;alternate-background-color:#141414;"
        "color:#e8e8e8;gridline-color:#2a2a2a;border:1px solid #3a2a6a;"
        "selection-background-color:transparent;selection-color:#00d96d;}"
        "#mergePanel QTableWidget::item{padding:4px 6px;}"
        "#mergePanel QTableWidget::item:selected{background:rgba(0,217,109,40);"
        "color:#00d96d;border:1px solid #00d96d;}"
        "#mergePanel QTableWidget::item:focus{border:1px solid #00d96d;color:#00d96d;}"
        "#mergePanel QHeaderView{background:#1b1d25;}"
        "#mergePanel QHeaderView::section{background:#1b1d25;color:#8dfda7;"
        "border:0;border-right:1px solid #2a2a2a;border-bottom:1px solid #4c399e;"
        "padding:5px;}"
        "#mergePanel QTableCornerButton::section{background:#1b1d25;border:0;}"
        "#mergePanel QComboBox{background:#1b1d25;color:#e8e8e8;"
        "border:1px solid #4c399e;border-radius:3px;padding:2px 8px;}"
        "#mergePanel QComboBox:hover{border-color:#00d96d;}"
        "#mergePanel QComboBox QAbstractItemView{background:#1b1d25;color:#e8e8e8;"
        "selection-background-color:#2d2050;selection-color:#00d96d;"
        "border:1px solid #4c399e;outline:0;}"
        "#mergePanel QListWidget{background:#0d0d0d;color:#e8e8e8;"
        "border:1px solid #4c399e;}"
        "#mergePanel QListWidget::item{ padding:2px; }"
        "#mergePanel QListWidget::item:selected{background:rgba(0,217,109,40);"
        "color:#00d96d;}"
        "#mergePanel QListWidget::indicator{width:14px;height:14px;"
        "border:1px solid #4c399e;border-radius:2px;background:#0d0d0d;}"
        "#mergePanel QListWidget::indicator:checked{background:#00d96d;"
        "border-color:#00d96d;image:url(:/icons/check-white.svg);}"
        "#mergePanel QLabel#mergePreviewA,#mergePanel QLabel#mergePreviewB{"
        "background:#0d0d0d;color:#7a7a7a;border:1px solid #4c399e;}");
}

} // namespace

MergePairWindow::MergePairWindow(QWidget* parent)
    : LiteWindow(parent)
{
    setWindowTitle(tr("Merge tags - A/B pairing"));
    setGeometryKey(QStringLiteral("mergePairWindow"));
    resize(1080, 780);
    m_thumbCache.setMaxCost(48 * 1024 * 1024);   // ~48 MB of preview pixels
    buildUi();

    m_previewTimer = new QTimer(this);
    m_previewTimer->setSingleShot(true);
    m_previewTimer->setInterval(55);
    connect(m_previewTimer, &QTimer::timeout, this, [this] {
        updatePreviews(m_pendingPreviewRow);
    });

    m_worker = new DedupWorker(&m_epoch, this);
    m_worker->setCacheEnabled(true);
    connect(m_worker, &DedupWorker::scanProgress, this, &MergePairWindow::onScanProgress);
    connect(m_worker, &DedupWorker::scanFinished, this, &MergePairWindow::onScanFinished);
    connect(m_worker, &DedupWorker::logMessage, this, &MergePairWindow::onScanLog);
}

MergePairWindow::~MergePairWindow()
{
    // The preview decoder posts back to this window. Wait for the running task
    // before the QObject goes away (a queued call to a destroyed receiver is
    // dropped by Qt, but the task must not still be holding `this`).
    teWaitForTask("merge-preview", std::chrono::milliseconds(3000));
}

void MergePairWindow::buildUi()
{
    // Every decision box below is protected from the wheel. The program installs
    // it in main() too; this covers the tests and any other host.
    installNoWheelComboBoxFilter();
    auto* content = new QWidget;
    content->setObjectName(QStringLiteral("mergePanel"));
    content->setStyleSheet(panelStyleSheet());
    auto* root = new QVBoxLayout(content);
    root->setContentsMargins(10, 8, 10, 10);
    root->setSpacing(8);

    auto makeFolderRow = [this, content](const QString& caption, QLineEdit** edit,
                                         bool a) {
        auto* row = new QHBoxLayout;
        row->addWidget(new QLabel(caption, content));
        *edit = new AutoPasteLineEdit(content);
        (*edit)->setPlaceholderText(a ? tr("folder whose captions receive the merge")
                                      : tr("folder with the new annotations"));
        row->addWidget(*edit, 1);
        auto* browse = iconButton(QStringLiteral(":/icons/folder-open.svg"),
                                  a ? tr("Choose folder A") : tr("Choose folder B"), content);
        connect(browse, &QPushButton::clicked, this,
                a ? &MergePairWindow::browseA : &MergePairWindow::browseB);
        row->addWidget(browse);
        return row;
    };
    root->addLayout(makeFolderRow(tr("A (stays):"), &m_aEdit, true));
    root->addLayout(makeFolderRow(tr("B (merges in):"), &m_bEdit, false));

    auto* actions = new QHBoxLayout;
    m_scanButton = new QPushButton(tr("Scan and pair"), content);
    m_scanButton->setObjectName(QStringLiteral("mergeScanButton"));
    m_scanButton->setIcon(svgicon::menuIcon(QStringLiteral(":/icons/scan-search.svg")));
    connect(m_scanButton, &QPushButton::clicked, this, &MergePairWindow::startScan);
    actions->addWidget(m_scanButton);
    m_statusLabel = new QLabel(tr("Choose both folders, then scan."), content);
    m_statusLabel->setWordWrap(true);
    m_statusLabel->setTextInteractionFlags(Qt::TextBrowserInteraction);
    m_statusLabel->setOpenExternalLinks(false);
    m_statusLabel->setAttribute(Qt::WA_Hover, true);
    m_statusLabel->installEventFilter(this);
    connect(m_statusLabel, &QLabel::linkActivated, this, [this](const QString&) {
        if (m_scanned)
            emit comparePairsRequested(pairPaths());
    });
    actions->addWidget(m_statusLabel, 1);
    root->addLayout(actions);

    m_table = new QTableWidget(0, 4, content);
    m_table->setHorizontalHeaderLabels({tr("A (old)"), tr("B (new)"), tr("Match"), tr("Decision")});
    m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setHighlightSections(false);
    m_table->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    m_table->verticalHeader()->setVisible(false);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    // Batch decisions: select several pairs, right-click, pick one action.
    m_table->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_table->setContextMenuPolicy(Qt::CustomContextMenu);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setAlternatingRowColors(true);
    connect(m_table, &QTableWidget::currentCellChanged, this,
            [this](int row, int, int, int) { schedulePreview(row); });
    // currentCellChanged does not fire when the same row is clicked again (the
    // B-only list keeps its item selected too); the preview must still come
    // back, so every click schedules it as well.
    connect(m_table, &QTableWidget::cellClicked, this,
            [this](int row, int) { schedulePreview(row); });
    connect(m_table, &QTableWidget::customContextMenuRequested,
            this, &MergePairWindow::showTableMenu);
    root->addWidget(m_table, 1);

    // MERGE-02: previews only. The comparison itself happens in the dedup window.
    auto* previews = new QHBoxLayout;
    auto makePreview = [this, content](const QString& title, const QString& name) {
        auto* column = new QVBoxLayout;
        auto* caption = new QLabel(title, content);
        caption->setStyleSheet(QStringLiteral("color:#9a9a9a;"));
        auto* image = new QLabel(content);
        image->setObjectName(name);
        image->setMinimumHeight(140);
        image->setAlignment(Qt::AlignCenter);
        image->setWordWrap(true);
        image->setText(tr("select a pair"));
        column->addWidget(caption);
        column->addWidget(image, 1);
        return QPair<QVBoxLayout*, QLabel*>(column, image);
    };
    const auto aPreview = makePreview(tr("A (stays)"), QStringLiteral("mergePreviewA"));
    const auto bPreview = makePreview(tr("B (merges in)"), QStringLiteral("mergePreviewB"));
    m_aPreview = aPreview.second;
    m_bPreview = bPreview.second;
    previews->addLayout(aPreview.first, 1);
    previews->addLayout(bPreview.first, 1);
    root->addLayout(previews);

    m_bOnlySection = new QWidget(content);
    auto* bOnlyLayout = new QVBoxLayout(m_bOnlySection);
    bOnlyLayout->setContentsMargins(0, 0, 0, 0);
    bOnlyLayout->setSpacing(4);
    auto* bOnlyHeader = new QHBoxLayout;
    bOnlyHeader->addWidget(new QLabel(tr("B only (unchecked by default):"), content));
    bOnlyHeader->addStretch(1);
    m_bOnlyToggle = iconButton(QStringLiteral(":/icons/square.svg"),
                               tr("Select all B-only images"), content);
    m_bOnlyToggle->setObjectName(QStringLiteral("bOnlyToggle"));
    connect(m_bOnlyToggle, &QPushButton::clicked, this, &MergePairWindow::toggleBOnlyAll);
    bOnlyHeader->addWidget(m_bOnlyToggle);
    bOnlyLayout->addLayout(bOnlyHeader);

    m_bOnlyList = new QListWidget(content);
    m_bOnlyList->setMaximumHeight(150);
    m_bOnlyList->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_bOnlyList->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_bOnlyList, &QListWidget::itemChanged, this,
            [this](QListWidgetItem*) { updateBOnlyToggle(); });
    connect(m_bOnlyList, &QListWidget::currentItemChanged, this,
            [this](QListWidgetItem* current, QListWidgetItem*) {
                if (current)
                    showBOnlyPreview(current);
            });
    // A single B-only row is always "current" after the first click; clicking it
    // again (after looking at a pair) has to show it again. currentItemChanged
    // stays silent then, so the click drives the preview directly.
    connect(m_bOnlyList, &QListWidget::itemClicked, this, [this](QListWidgetItem* item) {
        if (!item)
            return;
        m_bOnlyList->setCurrentItem(item);
        showBOnlyPreview(item);
    });
    connect(m_bOnlyList, &QListWidget::customContextMenuRequested,
            this, &MergePairWindow::showBOnlyMenu);
    bOnlyLayout->addWidget(m_bOnlyList);
    root->addWidget(m_bOnlySection);

    auto* footer = new QHBoxLayout;
    m_pendingLabel = new QLabel(content);
    footer->addWidget(m_pendingLabel, 1);
    // The checked B-only images are copied as part of Merge; a separate button
    // meant two ways to do the same thing (and was easy to press twice).
    m_enterButton = new QPushButton(tr("Merge"), content);
    m_enterButton->setObjectName(QStringLiteral("mergeEnterButton"));
    m_enterButton->setIcon(svgicon::menuIcon(QStringLiteral(":/icons/square-letter-m.svg")));
    m_enterButton->setToolTip(tr("Copy the checked B-only images, write mergeplan.json "
                                 "and enter merge mode"));
    connect(m_enterButton, &QPushButton::clicked, this, &MergePairWindow::saveAndEnter);
    footer->addWidget(m_enterButton);
    root->addLayout(footer);

    setContentWidget(content);
    // The base LiteWindow sheet must come first: applyLiteWindowStyle() replaces
    // the content stylesheet, so setting ours before it would wipe every rule
    // (header/combo included) and leave them at the native white defaults.
    applyLiteWindowStyle(this);
    content->setStyleSheet(content->styleSheet() + panelStyleSheet());
    // Typing another folder must not leave the old scan (and its plan) armed:
    // Merge would write the old plan into the old A while the boxes show B2.
    connect(m_aEdit, &QLineEdit::textChanged, this, [this](const QString&) { onRootEdited(); });
    connect(m_bEdit, &QLineEdit::textChanged, this, [this](const QString&) { onRootEdited(); });
    // Both folders are remembered between runs; A is replaced by the folder the
    // editor has open when there is one (see MainWindow::showMergePairWindow).
    if (!mergeARoot.isEmpty())
        m_aEdit->setText(cleanRoot(mergeARoot));
    if (!mergeBRoot.isEmpty())
        m_bEdit->setText(cleanRoot(mergeBRoot));
    updateBOnlyToggle();
    updatePendingState();
}

void MergePairWindow::setARoot(const QString& path)
{
    // The last A folder is remembered in config.json; an empty "currently open"
    // folder must not wipe it.
    if (!path.isEmpty())
        m_aEdit->setText(cleanRoot(path));
}

void MergePairWindow::setBRoot(const QString& path)
{
    if (!path.isEmpty())
        m_bEdit->setText(cleanRoot(path));
}

void MergePairWindow::onRootEdited()
{
    // Nothing scanned yet -> nothing can go stale.
    if (!m_scanned && m_plan.pairs.isEmpty() && m_plan.bOnly.isEmpty())
        return;
    const QString a = cleanRoot(m_aEdit->text());
    const QString b = cleanRoot(m_bEdit->text());
    if (a.compare(cleanRoot(m_plan.aRoot), Qt::CaseInsensitive) == 0
        && b.compare(cleanRoot(m_plan.bRoot), Qt::CaseInsensitive) == 0) {
        return;
    }

    if (m_worker)
        m_worker->cancel();
    ++m_epoch;                       // an in-flight scan's answer is stale now
    m_scanned = false;
    m_aFiles.clear();
    m_bFiles.clear();
    m_table->setRowCount(0);
    m_bOnlyList->clear();
    m_duplicateBOnly.clear();
    m_naturalBOnly.clear();
    m_jumpBOnly.clear();
    m_importedBOnly.clear();
    m_thumbCache.clear();
    m_unpairedCaptions = 0;
    m_plan = MergePlan();
    m_enterButton->setEnabled(false);
    m_scanButton->setEnabled(true);
    m_statusLabel->setTextFormat(Qt::PlainText);
    m_statusLabel->setText(tr("Folders changed: scan again before merging."));
    m_statusLabel->setCursor(Qt::ArrowCursor);
    m_statusLabel->setToolTip(QString());
    updateBOnlyToggle();
    updatePendingState();
}

void MergePairWindow::resetForRescan(const QString& message)
{
    if (m_worker)
        m_worker->cancel();
    ++m_epoch;
    m_scanned = false;
    m_aFiles.clear();
    m_bFiles.clear();
    m_table->setRowCount(0);
    m_bOnlyList->clear();
    m_duplicateBOnly.clear();
    m_naturalBOnly.clear();
    m_jumpBOnly.clear();
    m_importedBOnly.clear();
    m_thumbCache.clear();
    m_unpairedCaptions = 0;
    m_plan = MergePlan();
    m_enterButton->setEnabled(false);
    m_scanButton->setEnabled(true);
    m_statusLabel->setTextFormat(Qt::PlainText);
    m_statusLabel->setText(message);
    m_statusLabel->setCursor(Qt::ArrowCursor);
    m_statusLabel->setToolTip(QString());
    updateBOnlyToggle();
    updatePendingState();
}

void MergePairWindow::scanForTest(const QString& aRoot, const QString& bRoot)
{
    m_aEdit->setText(cleanRoot(aRoot));
    m_bEdit->setText(cleanRoot(bRoot));
    startScan();
}

void MergePairWindow::browseA()
{
    const QString path = QFileDialog::getExistingDirectory(this, tr("Folder A (stays)"),
                                                           m_aEdit->text());
    if (!path.isEmpty())
        m_aEdit->setText(cleanRoot(path));
}

void MergePairWindow::browseB()
{
    const QString path = QFileDialog::getExistingDirectory(this, tr("Folder B (merges in)"),
                                                           m_bEdit->text());
    if (!path.isEmpty())
        m_bEdit->setText(cleanRoot(path));
}

QString MergePairWindow::rootValidationError(const QString& aRoot, const QString& bRoot)
{
    const QString a = cleanRoot(aRoot);
    const QString b = cleanRoot(bRoot);
    if (a.isEmpty() || b.isEmpty())
        return tr("Choose both folders first.");
    if (sameRoot(a, b))
        return tr("A and B must be different folders.");
    // Nested roots make one file appear in both scans, so the deduplicator
    // pairs it with itself; a Remove A would then recycle the only copy (in B).
    if (isSubPath(a, b) || isSubPath(b, a))
        return tr("A and B must not contain each other. Choose two separate folders.");
    if (!QFileInfo(a).isDir() || !QFileInfo(b).isDir())
        return tr("One of the folders does not exist.");
    return {};
}

void MergePairWindow::startScan()
{
    const QString aRoot = cleanRoot(m_aEdit->text());
    const QString bRoot = cleanRoot(m_bEdit->text());
    const QString validation = rootValidationError(aRoot, bRoot);
    if (!validation.isEmpty()) {
        liteWarning(this, tr("Merge tags"), validation);
        return;
    }

    m_plan = MergePlan();
    m_plan.aRoot = aRoot;
    m_plan.bRoot = bRoot;
    m_plan.createdAt = QDateTime::currentDateTime().toString(Qt::ISODate);
    // Remember both slots now: a scan that fails or is aborted still leaves the
    // user in front of the folders they picked.
    mergeARoot = aRoot;
    mergeBRoot = bRoot;
    save_config();
    m_aFiles.clear();
    m_bFiles.clear();
    m_table->setRowCount(0);
    m_bOnlyList->clear();
    m_duplicateBOnly.clear();
    m_naturalBOnly.clear();
    m_jumpBOnly.clear();
    m_importedBOnly.clear();
    m_thumbCache.clear();
    m_unpairedCaptions = 0;
    m_scanned = false;
    m_statusLabel->setTextFormat(Qt::PlainText);
    m_statusLabel->setText(tr("Scanning..."));
    m_statusLabel->setCursor(Qt::ArrowCursor);
    m_scanButton->setEnabled(false);
    m_enterButton->setEnabled(false);
    ++m_epoch;                       // any older scan's answer is now stale

    /*
     * A caption-only B has nothing to compare, so A's pHash/ORB/SHA would be
     * computed for nothing - and that is the expensive half of a scan (one
     * decode + feature pass per image). Listing the file names is enough: the
     * pairs come from the relative paths.
     */
    m_bHadImageFiles = hasAnyImageFile(bRoot);
    if (!m_bHadImageFiles) {
        if (m_worker)
            m_worker->cancel();
        m_bFiles.clear();
        m_aFiles.clear();
        const QStringList aImages = collectImageFiles(aRoot);
        m_aFiles.reserve(aImages.size());
        for (const QString& path : aImages) {
            const QFileInfo info(path);
            FileEntry entry;
            entry.currentPath = path;
            entry.originalPath = path;
            entry.folder = info.absolutePath();
            entry.filename = info.fileName();
            entry.rootInputFolder = aRoot;
            m_aFiles.append(entry);
        }
        finishPairing();
        return;
    }

    QVector<MergeScanFolder> folders;
    folders.append(MergeScanFolder{aRoot, QString(), static_cast<int>(InternalDedup::All),
                                   true, true, -1, true});
    folders.append(MergeScanFolder{bRoot, QString(), static_cast<int>(InternalDedup::All),
                                   true, true, -1, true});
    m_worker->startScan(folders, m_epoch.load());
}

void MergePairWindow::onScanProgress(int done, int total)
{
    m_statusLabel->setText(tr("Scanning and computing features... %1 / %2").arg(done).arg(total));
}

void MergePairWindow::onScanLog(const QString& line)
{
    Q_UNUSED(line);
}

void MergePairWindow::onScanFinished(QVector<FileEntry> files, int epoch)
{
    if (epoch != m_epoch.load())
        return;
    m_aFiles.clear();
    m_bFiles.clear();
    const QString aRoot = m_plan.aRoot;
    const QString bRoot = m_plan.bRoot;
    for (const FileEntry& entry : files) {
        if (!entry.rootInputFolder.isEmpty()) {
            if (sameRoot(entry.rootInputFolder, aRoot))
                m_aFiles.append(entry);
            else if (sameRoot(entry.rootInputFolder, bRoot))
                m_bFiles.append(entry);
            continue;
        }
        if (cleanRoot(entry.currentPath).startsWith(cleanRoot(aRoot) + QLatin1Char('/'),
                                                    Qt::CaseInsensitive))
            m_aFiles.append(entry);
        else
            m_bFiles.append(entry);
    }
    finishPairing();
}

void MergePairWindow::finishPairing()
{
    const QString bRoot = m_plan.bRoot;
    m_statusLabel->setText(tr("Pairing %1 A images with %2 B images...")
                               .arg(m_aFiles.size())
                               .arg(m_bFiles.size()));
    QApplication::setOverrideCursor(Qt::WaitCursor);
    QApplication::processEvents();
    buildPairs();
    // MERGE-02 (caption-only): B without a single image is still a valid source
    // of tags. There is nothing to compare visually, so the pairs come from the
    // relative path instead of from the pixels.
    if (m_bFiles.isEmpty() && !m_aFiles.isEmpty() && !m_bHadImageFiles) {
        const QStringList captions = collectCaptionFiles(bRoot);
        if (!captions.isEmpty()) {
            m_plan.captionOnly = true;
            buildCaptionPairs(captions);
        }
    }
    // Descriptors/thumbnails were only needed for matching; previews are decoded
    // from the files (and cached), so release the heavy per-file data.
    for (FileEntry& entry : m_aFiles) {
        entry.orbDescriptors.release();
        entry.orbPoints.release();
        entry.thumbnail = QImage();
    }
    for (FileEntry& entry : m_bFiles) {
        entry.orbDescriptors.release();
        entry.orbPoints.release();
        entry.thumbnail = QImage();
    }
    QApplication::restoreOverrideCursor();

    fillTable();
    m_scanned = true;
    m_scanButton->setEnabled(true);
    m_enterButton->setEnabled(true);
    if (m_plan.captionOnly) {
        // Nothing to compare: a link to the dedup window would open empty.
        m_statusLabel->setTextFormat(Qt::PlainText);
        QString text = tr("B has no images: %1 of %2 A images have a matching caption.")
                           .arg(m_plan.pairs.size())
                           .arg(m_aFiles.size());
        if (m_unpairedCaptions > 0)
            text += tr(" %1 caption(s) had no A image.").arg(m_unpairedCaptions);
        text += tr(" Remove A and Remove B both merge the tags into A.");
        m_statusLabel->setText(text);
        m_statusLabel->setCursor(Qt::ArrowCursor);
        m_statusLabel->setToolTip(QString());
    } else if (m_plan.pairs.isEmpty()) {
        m_statusLabel->setTextFormat(Qt::PlainText);
        // "B has images but the scan returned none" means they could not be
        // read; calling that "caption-only" would pair the wrong files.
        if (m_bHadImageFiles && m_bFiles.isEmpty())
            m_statusLabel->setText(tr("B has image files, but none could be read. "
                                      "See the log."));
        else
            m_statusLabel->setText(
                tr("No pair found. Check that both folders hold the same pictures."));
        m_statusLabel->setCursor(Qt::ArrowCursor);
        m_statusLabel->setToolTip(QString());
    } else {
        m_statusLabel->setTextFormat(Qt::RichText);
        m_statusLabel->setText(QStringLiteral(
            "<a href='compare' style='color:#00d96d;'><u>Compare pairs in Image Deduplication</u></a>"));
        m_statusLabel->setCursor(Qt::PointingHandCursor);
        m_statusLabel->setToolTip(tr("Opens ImageDeduplicateWindow with these pairs "
                                     "(a/s/d shortcuts, aligned images)"));
    }
    updatePendingState();
}

void MergePairWindow::buildPairs()
{
    std::sort(m_aFiles.begin(), m_aFiles.end(),
              [](const FileEntry& left, const FileEntry& right) {
                  return left.currentPath.compare(right.currentPath, Qt::CaseInsensitive) < 0;
              });
    std::sort(m_bFiles.begin(), m_bFiles.end(),
              [](const FileEntry& left, const FileEntry& right) {
                  return left.currentPath.compare(right.currentPath, Qt::CaseInsensitive) < 0;
              });

    const int aCount = m_aFiles.size();
    const int bCount = m_bFiles.size();
    QVector<bool> usedA(aCount, false);
    QVector<bool> usedB(bCount, false);

    QHash<QByteArray, QVector<int>> bBySha;
    for (int i = 0; i < bCount; ++i)
        if (shaIsNonZero(m_bFiles[i]))
            bBySha[shaKey(m_bFiles[i])].append(i);

    auto addPair = [this](int a, int b, const QString& match, int pd, int dd, double orb) {
        MergePair pair;
        pair.aRel = mergeRelativePath(m_plan.aRoot, m_aFiles[a].currentPath);
        pair.bRel = mergeRelativePath(m_plan.bRoot, m_bFiles[b].currentPath);
        pair.match = match;
        pair.pHashDistance = pd;
        pair.dHashDistance = dd;
        pair.orbSimilarity = orb;
        pair.decision = MergeDecision::Pending;
        if (!pair.aRel.isEmpty() && !pair.bRel.isEmpty())
            m_plan.pairs.append(pair);
    };

    // 1) Byte-identical files need no features at all (MERGE-02).
    for (int a = 0; a < aCount; ++a) {
        if (!shaIsNonZero(m_aFiles[a]))
            continue;
        const auto hit = bBySha.constFind(shaKey(m_aFiles[a]));
        if (hit == bBySha.constEnd())
            continue;
        for (int b : hit.value()) {
            if (usedB[b])
                continue;
            usedA[a] = true;
            usedB[b] = true;
            addPair(a, b, QStringLiteral("exact"),
                    dedup::hammingDistance(m_aFiles[a].pHash, m_bFiles[b].pHash),
                    dedup::hammingDistance(m_aFiles[a].dHash, m_bFiles[b].dHash),
                    0.0);
            break;
        }
    }

    // 2) Similar pairs. The candidate set comes from the shared module, which is
    //    the same rule the deduplication window walks: pHash/dHash *and* shared
    //    ORB descriptors. The hashes used to be the whole gate ("pHash > 12 and
    //    dHash > 4 -> not a candidate"), so a cropped, re-encoded or slightly
    //    rotated copy of the same picture never reached the geometric check: the
    //    deduplication window found that pair, the merge window did not. Hashes
    //    only *add* candidates now; the geometric check is what decides.
    const QVector<dedup::CandidatePair> candidates =
        dedup::candidatePairs(m_aFiles, m_bFiles,
                              kCandidatePHashRadius, kCandidateDHashRadius);

    // The geometric check is the expensive half (kNN + RANSAC per pair) and it is
    // the one that decides, so it runs on every candidate - in parallel, like the
    // deduplication window, because the UI is waiting for this.
    QVector<dedup::OrbVerifyResult> verified(candidates.size());
    {
        dedup::OrbVerifyOptions orbOptions;
        const unsigned hardware = std::thread::hardware_concurrency();
        const int wanted = std::clamp(int(hardware ? hardware : 4u) - 1, 1, 8);
        const int threads = std::min<int>(wanted, int(candidates.size()));
        std::atomic<int> next{0};
        auto runOne = [&] {
            for (;;) {
                const int i = next.fetch_add(1, std::memory_order_relaxed);
                if (i >= int(candidates.size()))
                    return;
                const dedup::CandidatePair& candidate = candidates[i];
                const FileEntry& a = m_aFiles[candidate.a];
                const FileEntry& b = m_bFiles[candidate.b];
                if (a.orbDescriptors.rows < 20 || b.orbDescriptors.rows < 20)
                    continue;               // too few keypoints: the hash rule decides
                verified[i] = dedup::verifyOrbPair(a.orbDescriptors, a.orbPoints,
                                                   b.orbDescriptors, b.orbPoints, orbOptions);
            }
        };
        if (threads <= 1) {
            runOne();
        } else {
            std::vector<std::thread> pool;
            pool.reserve(size_t(threads));
            for (int t = 0; t < threads; ++t)
                pool.emplace_back(runOne);
            for (std::thread& thread : pool)
                thread.join();
        }
    }

    for (int i = 0; i < candidates.size(); ++i) {
        const dedup::CandidatePair& candidate = candidates[i];
        if (usedA[candidate.a] || usedB[candidate.b])
            continue;
        const FileEntry& a = m_aFiles[candidate.a];
        const FileEntry& b = m_bFiles[candidate.b];
        const bool enoughKeypoints = a.orbDescriptors.rows >= 20 && b.orbDescriptors.rows >= 20;
        // The acceptance rule of the deduplication window: a close hash pair is a
        // pair even when the geometric check is not convinced, and a geometric
        // match is a pair whatever the hashes say. With too few keypoints there is
        // nothing to check against, so only the strict hash pair is trustworthy
        // (otherwise two plain covers would "match").
        const bool hashClose = candidate.pHashDistance <= kAcceptPHash
                               || candidate.dHashDistance <= kAcceptDHash;
        bool matched = false;
        if (enoughKeypoints)
            matched = verified[i].matched || hashClose;
        else
            matched = candidate.pHashDistance <= 6 && candidate.dHashDistance <= 2;
        if (!matched)
            continue;
        usedA[candidate.a] = true;
        usedB[candidate.b] = true;
        addPair(candidate.a, candidate.b, QStringLiteral("similar"),
                candidate.pHashDistance, candidate.dHashDistance,
                verified[i].inlierRatio);
    }

    std::sort(m_plan.pairs.begin(), m_plan.pairs.end(),
              [](const MergePair& left, const MergePair& right) {
                  return left.aRel.compare(right.aRel, Qt::CaseInsensitive) < 0;
              });

    // A B-only file whose bytes already exist in A is most likely another copy:
    // list it for the record, but it stays unchecked like every other B-only row.
    QSet<QByteArray> aShas;
    for (const FileEntry& entry : m_aFiles)
        if (shaIsNonZero(entry))
            aShas.insert(shaKey(entry));
    m_duplicateBOnly.clear();
    m_naturalBOnly.clear();
    for (int b = 0; b < bCount; ++b) {
        if (usedB[b])
            continue;
        const QString rel = mergeRelativePath(m_plan.bRoot, m_bFiles[b].currentPath);
        m_naturalBOnly.insert(rel);
        if (shaIsNonZero(m_bFiles[b]) && aShas.contains(shaKey(m_bFiles[b])))
            m_duplicateBOnly.insert(rel);
    }
    m_plan.bOnly.clear();
    for (const QString& rel : m_naturalBOnly)
        m_plan.bOnly.append(rel);
}

void MergePairWindow::buildCaptionPairs(const QStringList& captionFiles)
{
    // A image per relative stem. `a.png` and `a.jpg` in the same folder would
    // both read the same `a.txt`; the first path-sorted image owns it.
    QHash<QString, int> byStem;
    for (int i = 0; i < m_aFiles.size(); ++i) {
        const QString rel = mergeRelativePath(m_plan.aRoot, m_aFiles[i].currentPath);
        const QString stem = relativeStem(rel);
        if (stem.isEmpty() || byStem.contains(stem))
            continue;
        byStem.insert(stem, i);
    }

    m_unpairedCaptions = 0;
    for (const QString& rel : captionFiles) {
        const auto hit = byStem.constFind(relativeStem(rel));
        if (hit == byStem.constEnd()) {
            ++m_unpairedCaptions;       // an orphan caption cannot merge anywhere
            continue;
        }
        MergePair pair;
        pair.aRel = mergeRelativePath(m_plan.aRoot, m_aFiles[hit.value()].currentPath);
        pair.bRel = rel;
        pair.match = QStringLiteral("caption");
        pair.decision = MergeDecision::Pending;
        if (!pair.aRel.isEmpty() && !pair.bRel.isEmpty())
            m_plan.pairs.append(pair);
    }

    std::sort(m_plan.pairs.begin(), m_plan.pairs.end(),
              [](const MergePair& left, const MergePair& right) {
                  return left.aRel.compare(right.aRel, Qt::CaseInsensitive) < 0;
              });
    // The B-only list is about images; a caption-only B has none.
    m_plan.bOnly.clear();
}

void MergePairWindow::fillTable()
{
    m_table->setUpdatesEnabled(false);
    m_table->setRowCount(m_plan.pairs.size());
    for (int row = 0; row < m_plan.pairs.size(); ++row) {
        const MergePair& pair = m_plan.pairs[row];
        auto* aItem = new QTableWidgetItem(pair.aRel);
        aItem->setToolTip(pair.aRel);
        auto* bItem = new QTableWidgetItem(pair.bRel);
        bItem->setToolTip(pair.bRel);
        auto* matchItem = new QTableWidgetItem(matchDescription(pair));
        matchItem->setToolTip(matchItem->text());
        m_table->setItem(row, 0, aItem);
        m_table->setItem(row, 1, bItem);
        m_table->setItem(row, 2, matchItem);

        auto* combo = new QComboBox;
        // QTableWidget cell widgets sit under the viewport; the panel's
        // descendant rule is not reliable there (the native white combo wins),
        // so the decision box carries its own dark sheet.
        combo->setStyleSheet(QStringLiteral(
            "QComboBox{background:#1b1d25;color:#e8e8e8;"
            "border:1px solid #4c399e;border-radius:3px;padding:2px 8px;}"
            "QComboBox:hover{border-color:#00d96d;}"
            "QComboBox::drop-down{border:0;width:18px;}"
            "QComboBox QAbstractItemView{background:#1b1d25;color:#e8e8e8;"
            "selection-background-color:#2d2050;selection-color:#00d96d;"
            "border:1px solid #4c399e;outline:0;}"));
        // The native Windows style paints the closed combo's text from the
        // palette, not from the QSS `color` rule; without this the dark box
        // keeps black "Pending" text.
        QPalette comboPalette = combo->palette();
        comboPalette.setColor(QPalette::ButtonText, QColor(0xe8, 0xe8, 0xe8));
        comboPalette.setColor(QPalette::Text, QColor(0xe8, 0xe8, 0xe8));
        comboPalette.setColor(QPalette::WindowText, QColor(0xe8, 0xe8, 0xe8));
        comboPalette.setColor(QPalette::Button, QColor(0x1b, 0x1d, 0x25));
        comboPalette.setColor(QPalette::Base, QColor(0x1b, 0x1d, 0x25));
        combo->setPalette(comboPalette);
        const MergeDecision decisions[] = {
            MergeDecision::Pending, MergeDecision::RemoveA, MergeDecision::RemoveB,
            MergeDecision::Jump, MergeDecision::RemoveBoth
        };
        for (MergeDecision decision : decisions)
            combo->addItem(mergeDecisionDescription(decision), mergeDecisionName(decision));
        if (m_plan.captionOnly) {
            // Both mean "merge the captions" here; say so instead of promising a
            // file swap that cannot happen (B has no image).
            const int removeA = combo->findData(mergeDecisionName(MergeDecision::RemoveA));
            const int removeB = combo->findData(mergeDecisionName(MergeDecision::RemoveB));
            if (removeA >= 0)
                combo->setItemText(removeA, tr("Remove A (merge captions)"));
            if (removeB >= 0)
                combo->setItemText(removeB, tr("Remove B (merge captions)"));
        }
        combo->setCurrentIndex(0);
        connect(combo, &QComboBox::currentIndexChanged, this, [this, row, combo](int) {
            if (row < 0 || row >= m_plan.pairs.size())
                return;
            const MergeDecision now = mergeDecisionFromName(combo->currentData().toString());
            if (m_plan.pairs[row].decision == now)
                return;
            m_plan.pairs[row].decision = now;
            syncJumpBOnly();
            updatePendingState();
        });
        m_table->setCellWidget(row, 3, combo);
    }
    m_table->setUpdatesEnabled(true);

    m_bOnlyList->clear();
    for (const QString& rel : m_plan.bOnly)
        addBOnlyRow(rel);
    if (m_table->rowCount() > 0)
        m_table->setCurrentCell(0, 0);
    updatePendingState();
}

void MergePairWindow::schedulePreview(int row)
{
    m_pendingPreviewRow = row;
    if (m_previewTimer)
        m_previewTimer->start();
}

QVector<int> MergePairWindow::selectedPairRows() const
{
    QVector<int> rows;
    if (QItemSelectionModel* selection = m_table->selectionModel())
        for (const QModelIndex& index : selection->selectedRows())
            if (index.row() >= 0 && index.row() < m_plan.pairs.size())
                rows.append(index.row());
    std::sort(rows.begin(), rows.end());
    rows.erase(std::unique(rows.begin(), rows.end()), rows.end());
    return rows;
}

void MergePairWindow::applyDecisionToRows(const QVector<int>& rows, MergeDecision decision)
{
    for (int row : rows) {
        if (row < 0 || row >= m_plan.pairs.size())
            continue;
        m_plan.pairs[row].decision = decision;
        if (auto* combo = qobject_cast<QComboBox*>(m_table->cellWidget(row, 3))) {
            const int index = combo->findData(mergeDecisionName(decision));
            if (index >= 0) {
                // The combo's own handler would only re-apply the same decision
                // once per row; the batch is applied here, once.
                QSignalBlocker blocker(combo);
                combo->setCurrentIndex(index);
            }
        }
    }
    syncJumpBOnly();
    updatePendingState();
}

void MergePairWindow::applyDecisionToSelectionForTest(MergeDecision decision)
{
    applyDecisionToRows(selectedPairRows(), decision);
}

void MergePairWindow::showTableMenu(const QPoint& pos)
{
    if (m_plan.pairs.isEmpty())
        return;
    QVector<int> rows = selectedPairRows();
    const QModelIndex under = m_table->indexAt(pos);
    if (under.isValid() && !rows.contains(under.row())) {
        // A right click outside the selection means "this row only".
        m_table->clearSelection();
        m_table->selectRow(under.row());
        rows = {under.row()};
    }
    if (rows.isEmpty())
        return;

    QMenu menu(this);
    menu.setStyleSheet(QStringLiteral(
        "QMenu{background:#1b1d25;color:#e8e8e8;border:1px solid #4c399e;}"
        "QMenu::item{padding:4px 18px;}"
        "QMenu::item:selected{background:#2d2050;color:#00d96d;}"
        "QMenu::item:disabled{color:#8a8a8a;}"));
    if (m_plan.captionOnly) {
        QAction* hint = menu.addAction(tr("B has no images: Remove A / Remove B both merge captions"));
        hint->setEnabled(false);
        menu.addSeparator();
    }
    QAction* removeA = menu.addAction(tr("Remove A"));
    QAction* removeB = menu.addAction(tr("Remove B"));
    QAction* jump = menu.addAction(tr("Jump"));
    QAction* removeBoth = menu.addAction(tr("Remove both"));
    menu.addSeparator();
    QAction* clear = menu.addAction(tr("Mark undecided"));

    QAction* chosen = menu.exec(m_table->viewport()->mapToGlobal(pos));
    if (!chosen)
        return;
    if (chosen == removeA)
        applyDecisionToRows(rows, MergeDecision::RemoveA);
    else if (chosen == removeB)
        applyDecisionToRows(rows, MergeDecision::RemoveB);
    else if (chosen == jump)
        applyDecisionToRows(rows, MergeDecision::Jump);
    else if (chosen == removeBoth)
        applyDecisionToRows(rows, MergeDecision::RemoveBoth);
    else if (chosen == clear)
        applyDecisionToRows(rows, MergeDecision::Pending);
}

void MergePairWindow::showCaptionPreview(const QString& captionPath)
{
    if (!m_bPreview)
        return;
    QFile file(captionPath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        m_bPreview->setPixmap(QPixmap());
        m_bPreview->setText(tr("cannot read this caption"));
        return;
    }
    QTextStream in(&file);
    in.setEncoding(QStringConverter::Utf8);
    QString text = in.readAll().simplified();
    if (text.isEmpty())
        text = tr("(empty caption)");
    m_bPreview->setPixmap(QPixmap());
    m_bPreview->setText(text);
}

void MergePairWindow::updatePreviews(int row)
{
    if (!m_aPreview || !m_bPreview)
        return;
    if (row < 0 || row >= m_plan.pairs.size()) {
        ++m_previewSerial;
        m_aPreview->setPixmap(QPixmap());
        m_bPreview->setPixmap(QPixmap());
        m_aPreview->setText(tr("select a pair"));
        m_bPreview->setText(tr("select a pair"));
        return;
    }
    const MergePair& pair = m_plan.pairs[row];
    const QString aPath = mergeAbsolutePath(m_plan.aRoot, pair.aRel);
    const QString bPath = mergeAbsolutePath(m_plan.bRoot, pair.bRel);
    const quint64 serial = ++m_previewSerial;
    // A caption-only pair's B side is a text file, not a picture: decoding it as
    // an image only produced "cannot read this image".
    const bool captionSide = pair.bRel.endsWith(QLatin1String(".txt"), Qt::CaseInsensitive);

    QImage aImage;
    QImage bImage;
    if (const QImage* cached = m_thumbCache.object(aPath))
        aImage = *cached;
    if (!captionSide)
        if (const QImage* cached = m_thumbCache.object(bPath))
            bImage = *cached;

    if (!aImage.isNull())
        m_aPreview->setPixmap(QPixmap::fromImage(aImage)
                                  .scaledToHeight(140, Qt::SmoothTransformation));
    else
        m_aPreview->setText(tr("loading..."));
    if (captionSide)
        showCaptionPreview(bPath);
    else if (!bImage.isNull())
        m_bPreview->setPixmap(QPixmap::fromImage(bImage)
                                  .scaledToHeight(140, Qt::SmoothTransformation));
    else
        m_bPreview->setText(tr("loading..."));
    if (!aImage.isNull() && (captionSide || !bImage.isNull()))
        return;

    // Decode off the GUI thread and cache the result. The serial drops the
    // answer of a row the user already moved away from.
    teDetachTask("merge-preview", [this, serial, aPath, bPath, aImage, bImage, captionSide] {
        QImage loadedA = aImage;
        QImage loadedB = bImage;
        if (loadedA.isNull())
            loadedA = dedup::makeThumbnailFromFile(aPath, 360);
        if (!captionSide && loadedB.isNull())
            loadedB = dedup::makeThumbnailFromFile(bPath, 360);
        QMetaObject::invokeMethod(this, [this, serial, aPath, bPath, loadedA, loadedB, captionSide] {
            if (serial != m_previewSerial)
                return;
            if (!loadedA.isNull()) {
                m_thumbCache.insert(aPath, new QImage(loadedA),
                                    std::max(1, loadedA.width() * loadedA.height() * 4));
                m_aPreview->setPixmap(QPixmap::fromImage(loadedA)
                                          .scaledToHeight(140, Qt::SmoothTransformation));
            } else {
                m_aPreview->setText(tr("cannot read this image"));
            }
            // The caption pane was filled synchronously; only an image B side is
            // replaced here.
            if (captionSide)
                return;
            if (!loadedB.isNull()) {
                m_thumbCache.insert(bPath, new QImage(loadedB),
                                    std::max(1, loadedB.width() * loadedB.height() * 4));
                m_bPreview->setPixmap(QPixmap::fromImage(loadedB)
                                          .scaledToHeight(140, Qt::SmoothTransformation));
            } else {
                m_bPreview->setText(tr("cannot read this image"));
            }
        }, Qt::QueuedConnection);
    });
}

void MergePairWindow::updatePendingState()
{
    int pending = 0;
    for (int row = 0; row < m_table->rowCount(); ++row) {
        auto* combo = qobject_cast<QComboBox*>(m_table->cellWidget(row, 3));
        if (!combo || combo->currentData().toString() == QLatin1String("pending"))
            ++pending;
    }
    if (m_plan.captionOnly)
        m_pendingLabel->setText(tr("%1 caption pairs, %2 undecided (left alone)")
                                    .arg(m_plan.pairs.size())
                                    .arg(pending));
    else
        m_pendingLabel->setText(tr("%1 pairs, %2 B-only, %3 undecided (left alone)")
                                    .arg(m_plan.pairs.size())
                                    .arg(m_bOnlyList->count())
                                    .arg(pending));
    if (m_bOnlySection)
        m_bOnlySection->setVisible(!m_plan.captionOnly);
    // An undecided pair is a Jump. It must not keep the user out of the review,
    // but an empty scan (no pairs, no B-only import) has nothing to write.
    const bool hasWork = !m_plan.pairs.isEmpty() || !m_plan.bOnly.isEmpty();
    m_enterButton->setEnabled(m_scanned && hasWork);
}

void MergePairWindow::syncJumpBOnly()
{
    QSet<QString> wanted;
    // A caption-only B has no images to import; a jumped caption is simply not
    // merged and does not belong in a B-only image list.
    if (!m_plan.captionOnly)
        for (const MergePair& pair : m_plan.pairs)
            if (pair.decision == MergeDecision::Jump)
                wanted.insert(pair.bRel);

    // MERGE-03: a jumped B image is, in practice, "an image A does not have",
    // so it belongs to B-only. Newly contributed rows start unchecked.
    for (const QString& rel : wanted) {
        if (m_jumpBOnly.contains(rel) || m_importedBOnly.contains(rel))
            continue;
        m_jumpBOnly.insert(rel);
        if (!m_naturalBOnly.contains(rel))
            addBOnlyRow(rel);
    }
    // A pair that is no longer Jump loses the row it contributed.
    for (const QString& rel : m_jumpBOnly) {
        if (wanted.contains(rel))
            continue;
        if (!m_naturalBOnly.contains(rel))
            removeBOnlyRow(rel);
    }
    for (const QString& rel : m_importedBOnly)
        wanted.remove(rel);
    m_jumpBOnly = wanted;

    m_plan.bOnly.clear();
    for (int row = 0; row < m_bOnlyList->count(); ++row)
        if (QListWidgetItem* item = m_bOnlyList->item(row))
            m_plan.bOnly.append(item->data(Qt::UserRole).toString());
    updateBOnlyToggle();
}

void MergePairWindow::addBOnlyRow(const QString& rel)
{
    if (rel.isEmpty())
        return;
    for (int row = 0; row < m_bOnlyList->count(); ++row)
        if (m_bOnlyList->item(row)->data(Qt::UserRole).toString() == rel)
            return;
    auto* item = new QListWidgetItem(rel, m_bOnlyList);
    item->setData(Qt::UserRole, rel);
    item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
    // MERGE-03: copying B into A is an explicit choice, never the default.
    item->setCheckState(Qt::Unchecked);
    if (m_duplicateBOnly.contains(rel))
        item->setText(rel + tr("  (same bytes as an A image)"));
}

void MergePairWindow::removeBOnlyRow(const QString& rel)
{
    for (int row = m_bOnlyList->count() - 1; row >= 0; --row) {
        if (m_bOnlyList->item(row)->data(Qt::UserRole).toString() == rel)
            delete m_bOnlyList->takeItem(row);
    }
}

void MergePairWindow::setAllBOnly(Qt::CheckState state)
{
    const QSignalBlocker blocker(m_bOnlyList);
    for (int row = 0; row < m_bOnlyList->count(); ++row)
        if (QListWidgetItem* item = m_bOnlyList->item(row))
            item->setCheckState(state);
    updateBOnlyToggle();
}

void MergePairWindow::updateBOnlyToggle()
{
    if (!m_bOnlyToggle)
        return;
    int total = 0;
    int checked = 0;
    for (int row = 0; row < m_bOnlyList->count(); ++row) {
        const QListWidgetItem* item = m_bOnlyList->item(row);
        if (!item)
            continue;
        ++total;
        if (item->checkState() == Qt::Checked)
            ++checked;
    }

    QString icon;
    QString tooltip;
    bool active = false;
    if (total > 0 && checked == 0) {
        icon = QStringLiteral(":/icons/square.svg");
        tooltip = tr("Select all B-only images");
    } else if (total > 0 && checked < total) {
        icon = QStringLiteral(":/icons/square-minus.svg");
        tooltip = tr("Some selected - click to deselect all");
        active = true;
    } else {
        icon = QStringLiteral(":/icons/square-check.svg");
        tooltip = total > 0 ? tr("All selected - click to deselect all")
                            : tr("No B-only images");
        active = total > 0;
    }
    m_bOnlyToggle->setIcon(svgicon::menuIcon(icon));
    m_bOnlyToggle->setToolTip(tooltip);
    m_bOnlyToggle->setEnabled(total > 0);
    m_bOnlyToggle->setProperty("active", active);
    m_bOnlyToggle->style()->unpolish(m_bOnlyToggle);
    m_bOnlyToggle->style()->polish(m_bOnlyToggle);
    m_bOnlyToggle->update();
}

void MergePairWindow::toggleBOnlyAll()
{
    int checked = 0;
    for (int row = 0; row < m_bOnlyList->count(); ++row)
        if (const QListWidgetItem* item = m_bOnlyList->item(row))
            if (item->checkState() == Qt::Checked)
                ++checked;
    // Any selection (including a partial one) means "the next click takes it
    // back"; only an empty selection means "select all".
    setAllBOnly(checked > 0 ? Qt::Unchecked : Qt::Checked);
}

void MergePairWindow::showBOnlyPreview(QListWidgetItem* item)
{
    if (!item || !m_aPreview || !m_bPreview)
        return;
    const QString rel = item->data(Qt::UserRole).toString();
    const QString bPath = mergeAbsolutePath(m_plan.bRoot, rel);
    const quint64 serial = ++m_previewSerial;

    m_aPreview->setPixmap(QPixmap());
    m_aPreview->setText(tr("B-only (no A counterpart)"));
    QImage bImage;
    if (const QImage* cached = m_thumbCache.object(bPath))
        bImage = *cached;
    if (!bImage.isNull()) {
        m_bPreview->setPixmap(QPixmap::fromImage(bImage)
                                  .scaledToHeight(140, Qt::SmoothTransformation));
        return;
    }
    m_bPreview->setText(tr("loading..."));
    teDetachTask("merge-preview", [this, serial, bPath] {
        const QImage loaded = dedup::makeThumbnailFromFile(bPath, 360);
        QMetaObject::invokeMethod(this, [this, serial, bPath, loaded] {
            if (serial != m_previewSerial)
                return;
            if (loaded.isNull()) {
                m_bPreview->setText(tr("cannot read this image"));
                return;
            }
            m_thumbCache.insert(bPath, new QImage(loaded),
                                std::max(1, loaded.width() * loaded.height() * 4));
            m_bPreview->setPixmap(QPixmap::fromImage(loaded)
                                      .scaledToHeight(140, Qt::SmoothTransformation));
        }, Qt::QueuedConnection);
    });
}

void MergePairWindow::showBOnlyMenu(const QPoint& pos)
{
    QList<QListWidgetItem*> items = m_bOnlyList->selectedItems();
    QListWidgetItem* item = m_bOnlyList->itemAt(pos);
    if (item && !items.contains(item)) {
        m_bOnlyList->clearSelection();
        item->setSelected(true);
        items = {item};
    }
    if (items.isEmpty())
        return;
    if (item)
        m_bOnlyList->setCurrentItem(item);
    else
        item = items.first();

    bool allChecked = true;
    for (const QListWidgetItem* one : items)
        if (one->checkState() != Qt::Checked)
            allChecked = false;

    QMenu menu(this);
    menu.setStyleSheet(QStringLiteral(
        "QMenu{background:#1b1d25;color:#e8e8e8;border:1px solid #4c399e;}"
        "QMenu::item{padding:4px 18px;}"
        "QMenu::item:selected{background:#2d2050;color:#00d96d;}"));
    QAction* toggle = menu.addAction(allChecked ? tr("Uncheck selected") : tr("Check selected"));
    QAction* copy = menu.addAction(items.size() > 1 ? tr("Copy %1 to A").arg(items.size())
                                                    : tr("Copy to A"));
    menu.addSeparator();
    QAction* preview = menu.addAction(tr("Preview"));
    QAction* chosen = menu.exec(m_bOnlyList->viewport()->mapToGlobal(pos));
    if (!chosen)
        return;
    if (chosen == toggle) {
        const Qt::CheckState state = allChecked ? Qt::Unchecked : Qt::Checked;
        const QSignalBlocker blocker(m_bOnlyList);
        for (QListWidgetItem* one : items)
            one->setCheckState(state);
        updateBOnlyToggle();
        updatePendingState();
    } else if (chosen == copy) {
        // Copying removes rows, so walk the list bottom-up and keep the rows
        // valid for every item still to be handled.
        QVector<int> rows;
        for (QListWidgetItem* one : items)
            rows.append(m_bOnlyList->row(one));
        std::sort(rows.begin(), rows.end(), std::greater<int>());
        QStringList errors;
        int copied = 0;
        for (int row : rows) {
            QString error;
            if (copyBOnlyItem(row, &error))
                ++copied;
            if (!error.isEmpty())
                errors.append(error);
        }
        updateBOnlyToggle();
        updatePendingState();
        if (!errors.isEmpty())
            liteWarning(this, tr("Copy B-only images"),
                        tr("%1 copied, %2 failed:\n\n%3")
                            .arg(copied).arg(errors.size())
                            .arg(errors.join(QLatin1Char('\n'))));
    } else if (chosen == preview) {
        showBOnlyPreview(item);
    }
}

bool MergePairWindow::readPendingFromTable()
{
    if (m_table->rowCount() != m_plan.pairs.size())
        return false;
    for (int row = 0; row < m_table->rowCount(); ++row) {
        auto* combo = qobject_cast<QComboBox*>(m_table->cellWidget(row, 3));
        if (!combo)
            return false;
        m_plan.pairs[row].decision =
            mergeDecisionFromName(combo->currentData().toString());
    }
    m_plan.bOnly.clear();
    for (int row = 0; row < m_bOnlyList->count(); ++row)
        if (QListWidgetItem* item = m_bOnlyList->item(row))
            m_plan.bOnly.append(item->data(Qt::UserRole).toString());
    return true;
}

bool MergePairWindow::copyBOnlyItem(int row, QString* error)
{
    QListWidgetItem* item = m_bOnlyList->item(row);
    if (!item)
        return false;
    const QString rel = item->data(Qt::UserRole).toString();
    const QString bAbs = mergeAbsolutePath(m_plan.bRoot, rel);
    if (!QFileInfo::exists(bAbs)) {
        if (error)
            *error = tr("%1 no longer exists").arg(rel);
        return false;
    }
    // Keep B's relative folder: a merge must not flatten two `1.png` from
    // different subfolders into one directory (MERGE-03).
    const QString bName = QFileInfo(bAbs).fileName();
    const QString wanted = mergeAbsolutePath(m_plan.aRoot, rel);
    const QString targetDir = QFileInfo(wanted).absolutePath();
    if (!QDir().mkpath(targetDir)) {
        if (error)
            *error = tr("cannot create %1").arg(targetDir);
        return false;
    }
    // Never overwrite: the same `_1`, `_2`, ... rule the dedup import uses,
    // applied inside the destination folder (image and caption both free).
    const QString name = uniqueMergeFileName(targetDir, bName);
    if (name.isEmpty()) {
        if (error)
            *error = tr("no free name for %1").arg(rel);
        return false;
    }
    const QString target = targetDir + QLatin1Char('/') + name;
    QString copyError;
    // MERGE-03: copy, never move. B is read-only in a merge session; the user is
    // adding a copy to A, not relocating B's file.
    if (!copyMergeFile(bAbs, target, &copyError)) {
        if (error)
            *error = tr("%1: %2").arg(rel, copyError);
        return false;
    }
    const QString bCaption = mergeCaptionPath(bAbs);
    if (QFileInfo::exists(bCaption)) {
        QString captionError;
        if (!copyMergeFile(bCaption, mergeCaptionPath(target), &captionError)) {
            // All or nothing: a picture without its caption is not an import,
            // and the row must stay so the user can retry.
            QFile::remove(mergeCaptionPath(target));
            QFile::remove(target);
            if (error)
                *error = tr("%1 caption: %2").arg(rel, captionError);
            return false;
        }
    }
    m_plan.bOnly.removeAll(rel);
    m_plan.imported.append(rel);
    m_naturalBOnly.remove(rel);
    m_jumpBOnly.remove(rel);
    m_importedBOnly.insert(rel);
    delete m_bOnlyList->takeItem(row);
    return true;
}

void MergePairWindow::importBOnly()
{
    if (m_plan.aRoot.isEmpty() || m_plan.bRoot.isEmpty())
        return;
    QStringList errors;
    int copied = 0;
    for (int row = m_bOnlyList->count() - 1; row >= 0; --row) {
        QListWidgetItem* item = m_bOnlyList->item(row);
        if (!item || item->checkState() != Qt::Checked)
            continue;
        QString error;
        if (copyBOnlyItem(row, &error))
            ++copied;
        if (!error.isEmpty())
            errors.append(error);
    }
    updateBOnlyToggle();
    if (!errors.isEmpty()) {
        liteWarning(this, tr("Copy B-only images"),
                    tr("%1 copied, %2 failed:\n\n%3")
                        .arg(copied).arg(errors.size())
                        .arg(errors.join(QLatin1Char('\n'))));
    }
    updatePendingState();
}

QVector<QPair<QString, QString>> MergePairWindow::pairPaths() const
{
    QVector<QPair<QString, QString>> pairs;
    pairs.reserve(m_plan.pairs.size());
    for (const MergePair& pair : m_plan.pairs) {
        const QString aPath = mergeAbsolutePath(m_plan.aRoot, pair.aRel);
        const QString bPath = mergeAbsolutePath(m_plan.bRoot, pair.bRel);
        if (!aPath.isEmpty() && !bPath.isEmpty())
            pairs.append({aPath, bPath});
    }
    return pairs;
}

void MergePairWindow::applyCompareResults(const QVector<MergeCompareResult>& results)
{
    if (results.isEmpty() || m_plan.captionOnly)
        return;
    QHash<QString, int> byA;
    for (int i = 0; i < m_plan.pairs.size(); ++i) {
        const QString key = QDir::cleanPath(QDir::fromNativeSeparators(
                                mergeAbsolutePath(m_plan.aRoot, m_plan.pairs[i].aRel)))
                                .toLower();
        byA.insert(key, i);
    }

    for (const MergeCompareResult& result : results) {
        const QString key = QDir::cleanPath(QDir::fromNativeSeparators(result.aPath)).toLower();
        const auto hit = byA.constFind(key);
        if (hit == byA.constEnd())
            continue;
        const int row = hit.value();
        MergeDecision decision = MergeDecision::Pending;
        switch (result.state) {
        case PairState::RemovedA:    decision = MergeDecision::RemoveA; break;
        case PairState::RemovedB:    decision = MergeDecision::RemoveB; break;
        case PairState::RemovedBoth: decision = MergeDecision::RemoveBoth; break;
        case PairState::Skipped:     decision = MergeDecision::Jump; break;
        case PairState::Pending:     decision = MergeDecision::Pending; break;
        default: {
            // Invalid*: the pair's file was handled in another pair. Our premise
            // says A/B are internally unique; keep the mask as a fallback.
            if ((result.removedMask & SideBitA) && (result.removedMask & SideBitB))
                decision = MergeDecision::RemoveBoth;
            else if (result.removedMask & SideBitA)
                decision = MergeDecision::RemoveA;
            else if (result.removedMask & SideBitB)
                decision = MergeDecision::RemoveB;
            break;
        }
        }
        m_plan.pairs[row].decision = decision;
        if (auto* combo = qobject_cast<QComboBox*>(m_table->cellWidget(row, 3))) {
            const int index = combo->findData(mergeDecisionName(decision));
            if (index >= 0) {
                QSignalBlocker blocker(combo);
                combo->setCurrentIndex(index);
            }
        }
    }
    syncJumpBOnly();
    updatePendingState();
}

void MergePairWindow::saveAndEnter()
{
    if (!m_scanned || m_plan.aRoot.isEmpty() || m_plan.bRoot.isEmpty()
        || !readPendingFromTable()) {
        liteWarning(this, tr("Merge tags"), tr("Scan both folders first."));
        return;
    }
    // The boxes are the user's intent now; the table was filled for the roots
    // the plan remembers. If they diverged (typing did not invalidate in some
    // path) refuse to write a plan for a folder the table does not describe.
    const QString aNow = cleanRoot(m_aEdit->text());
    const QString bNow = cleanRoot(m_bEdit->text());
    if (aNow.compare(cleanRoot(m_plan.aRoot), Qt::CaseInsensitive) != 0
        || bNow.compare(cleanRoot(m_plan.bRoot), Qt::CaseInsensitive) != 0) {
        liteWarning(this, tr("Merge tags"),
                    tr("The folders changed. Scan again before merging."));
        return;
    }
    // MERGE-02: an undecided pair is a Jump - it changes nothing. Writing it as
    // Jump keeps the plan honest instead of leaving a `pending` nobody reviews.
    for (MergePair& pair : m_plan.pairs)
        if (pair.decision == MergeDecision::Pending)
            pair.decision = MergeDecision::Jump;

    // MERGE-03: the checked B-only images are imported as part of Merge, so
    // there is only one button that starts the session. Same rules as before:
    // copy (never move), same relative folder, `_1` on a name collision.
    if (!m_plan.captionOnly)
        importBOnly();

    m_plan.createdAt = QDateTime::currentDateTime().toString(Qt::ISODate);
    const QString path = mergePlanPath(m_plan.aRoot);
    QString error;
    if (!writeMergePlan(m_plan, path, &error)) {
        liteError(this, tr("Merge tags"),
                  tr("Could not write %1:\n%2").arg(path, error));
        return;
    }
    mergeARoot = m_plan.aRoot;
    mergeBRoot = m_plan.bRoot;
    save_config();
    // The plan has been handed over; the table below still shows the applied
    // decisions, so a re-opened window looked frozen (Merge disabled, no hint).
    // Start over instead: the next visit shows a clean pre-scan state.
    m_handedOver=true;
    resetForRescan(tr("Plan handed over. Scan again for the next merge."));
    emit mergeRequested(path);
    hide();
}

void MergePairWindow::showEvent(QShowEvent* event)
{
    LiteWindow::showEvent(event);
    if(!m_handedOver)
        return;
    m_handedOver=false;
    // The roots are still in the boxes; a fresh scan repopulates the table and
    // re-enables Merge (the old plan has already been applied).
    QTimer::singleShot(0,this,[this]{
        if(isVisible())
            startScan();
    });
}

void MergePairWindow::closeEvent(QCloseEvent* event)
{
    // Closing with undecided pairs is allowed: they mean "do nothing" and the
    // plan is only written by the Merge button anyway.
    if (m_scanned)
        readPendingFromTable();
    // Keep what the user typed, even when they scanned and then walked away.
    const QString a = cleanRoot(m_aEdit->text());
    const QString b = cleanRoot(m_bEdit->text());
    if (!a.isEmpty())
        mergeARoot = a;
    if (!b.isEmpty())
        mergeBRoot = b;
    save_config();
    LiteWindow::closeEvent(event);
}

bool MergePairWindow::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_statusLabel) {
        if (event->type() == QEvent::Enter || event->type() == QEvent::Leave) {
            QFont font = m_statusLabel->font();
            font.setBold(event->type() == QEvent::Enter);
            m_statusLabel->setFont(font);
        } else if (event->type() == QEvent::MouseButtonRelease) {
            /*
             * The whole label is the compare link once the scan is done. Treating
             * any left release on it as the activation removes the dependence on
             * the anchor's exact rectangle (the first click after a scan used to
             * land on a stale layout and do nothing) and gives the link a much
             * larger hit target. Consumed, so linkActivated() cannot fire twice.
             */
            auto* mouse = static_cast<QMouseEvent*>(event);
            if (mouse->button() == Qt::LeftButton && m_scanned
                && !m_plan.captionOnly && !m_plan.pairs.isEmpty()
                && mouse->position().x() <= m_statusLabel->sizeHint().width() + 4) {
                emit comparePairsRequested(pairPaths());
                return true;
            }
        }
    }
    return LiteWindow::eventFilter(watched, event);
}
