#include "tepicturelistview.h"
#include "func.h"
#include "datasetops.h"
#include "datasetprompt.h"
#include "datasettypes.h"
#include "movedialog.h"
#include "recyclebin.h"
#include "menustyle.h"
#include "revealfile.h"
#include "renamedialog.h"
#include "svgicon.h"
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QSet>
#include <QUrl>
#include <algorithm>

#include <QContextMenuEvent>
#include <QFileInfo>
#include <QJsonObject>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QMenu>
#include <QProcess>
#include <QDir>
#include <QDesktopServices>
#include <QUrl>

void tePictureFileModel::clear() {
    // Stop every in-flight thumbnail decode before the files disappear.
    for (tePictureFile* file : picturefiles)
        file->cancelLoading();

    beginResetModel();
    const QList<tePictureFile*> removed = picturefiles;
    picturefiles.clear();
    endResetModel();

    for (tePictureFile* file : removed)
        delete file;

    emit clearAllFiles();
}

void tePictureFileModel::append(const QList<tePictureFile *> &files) {
    if (files.isEmpty())
        return;
    beginInsertRows(QModelIndex(), picturefiles.size(), picturefiles.size() + files.size() - 1);
    picturefiles.append(files);
    for (tePictureFile* file : files) {
        // Refresh the row when the caption changes ...
        file->taglist.teConnect(teCallbackType::edit, this, &tePictureFileModel::updatePicturefile, file);
        // ... and once when the thumbnail has been decoded. The connection is
        // made here (once per file) instead of from the delegate's sizeHint,
        // which would connect repeatedly while the view is laid out.
        file->teConnect(teCallbackType::loading_finished, this, &tePictureFileModel::updatePicturefile, file);
    }
    endInsertRows();
    emit newFileLoaded(files,false);
}

void tePictureFileModel::removeFiles(const QList<tePictureFile *> &files)
{
    if (files.isEmpty())
        return;

    QList<int> rows;
    rows.reserve(files.size());
    for (tePictureFile* file : files) {
        const int row = picturefiles.indexOf(file);
        if (row >= 0)
            rows.append(row);
    }
    if (rows.isEmpty())
        return;

    std::sort(rows.begin(), rows.end(), std::greater<int>());

    QList<tePictureFile*> removed;
    for (int row : rows) {
        // Taking rows from the back keeps the remaining indices valid.
        beginRemoveRows(QModelIndex(), row, row);
        removed.append(picturefiles.takeAt(row));
        endRemoveRows();
    }

    for (tePictureFile* file : removed) {
        file->cancelLoading();
        delete file;
    }
}

QVariant tePictureFileModel::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= picturefiles.size())
        return QVariant();
    if (role == Qt::DisplayRole) {
        return QVariant::fromValue(picturefiles[index.row()]);
    }
    return QVariant();
}

void tePictureFileModel::updatePicturefile(tePictureFile *in_file){
    const int row = picturefiles.indexOf(in_file);
    if (row < 0)
        return;
    const QModelIndex idx = index(row, 0);
    emit dataChanged(idx, idx, {Qt::DisplayRole, Qt::SizeHintRole});
    // A freshly decoded thumbnail changes the row height, so the layout has to
    // be redone. This is called on the GUI thread now (see tePictureFile).
    if (parentView)
        parentView->scheduleDelayedItemsLayout();
}

void tePictureFileModel::save(){
    for(tePictureFile*file:picturefiles){
        file->save();
    }
}

QVector<QModelIndex> tePictureFileModel::filt(const teFiltRule &rule)
{
    QVector<QModelIndex> result;
    const int pictureCount = picturefiles.size();
    result.reserve(pictureCount/3);

    for (int i=0;i<pictureCount;++i) {
        tePictureFile* file = picturefiles[i];
        QSet<teTag> currentTags;
        currentTags.reserve(file->taglist.size());
        for (std::shared_ptr<teTag> tag : file->taglist) {
            currentTags.insert(*tag);
        }
        if (!std::all_of(rule.a.cbegin(), rule.a.cend(),
                         [&](const teTag& tag) { return currentTags.contains(tag); })) {
            continue;
        }
        if (!rule.r.isEmpty() &&
            !std::any_of(rule.r.cbegin(), rule.r.cend(),
                         [&](const teTag& tag) { return currentTags.contains(tag); })) {
            continue;
        }

        if (!std::none_of(rule.n.cbegin(), rule.n.cend(),
                          [&](const teTag& tag) { return currentTags.contains(tag); })) {
            continue;
        }
        if (!rule.x.isEmpty()) {
            const int xCount = std::count_if(rule.x.cbegin(), rule.x.cend(),
                                             [&](const teTag& tag) { return currentTags.contains(tag); });
            if (xCount != 1) continue;
        }
        result.append(index(i));
    }
    return result;
}

void tePictureFileDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const {
    if (!index.isValid()) return;

    auto *file = index.data(Qt::DisplayRole).value<tePictureFile *>();
    if (!file) return;

    painter->save();

    const QRect rect = option.rect;
    QColor borderColor;
    QColor bgColor;

    if (option.state & QStyle::State_Selected) {
        borderColor = QColor(35, 255, 140);
        if (option.state & QStyle::State_MouseOver) {
            bgColor = QColor(72, 169, 123);
        } else {
            bgColor = QColor(43, 95, 80);
        }
    } else {
        borderColor = QColor(97, 57, 255);
        if (option.state & QStyle::State_MouseOver) {
            bgColor = QColor(38, 14, 121);
        } else {
            bgColor = QColor(27, 27, 27);
        }
    }
    painter->setBrush(bgColor);
    painter->setPen(Qt::NoPen);
    painter->drawRect(rect);
    painter->setPen(QPen(borderColor, 1));
    painter->drawRect(rect.adjusted(1, 1, -1, -1));

    // thumbnail() returns a refcounted copy taken under the loader's mutex.
    // A dropped text item has no image at all.
    const bool textOnly = file->isTextItem();
    const QImage image = textOnly ? QImage() : file->thumbnail();
    QRect imageRect{0,0,0,0};
    if (!image.isNull()) {
        imageRect = {rect.topLeft() + QPoint(1, 1), image.size()};
        painter->drawImage(imageRect, image);
    }

    static const QFont nameFont(appFontFamily(), 14);
    static const QFont tagCountFont(appFontFamily(), 12, QFont::StyleItalic);

    if (textOnly) {
        // Text item: TXT badge + file name + tag count, vertically centred.
        QFont badgeFont(appFontFamily(), 10);
        badgeFont.setBold(true);
        painter->setFont(badgeFont);
        const QRect badgeRect(rect.left() + 12, rect.top() + (rect.height() - 24) / 2, 42, 24);
        painter->setPen(Qt::NoPen);
        painter->setBrush(QColor(40, 100, 108, 120));
        painter->drawRoundedRect(badgeRect, 4, 4);
        painter->setPen(QColor(150, 220, 226));
        painter->drawText(badgeRect, Qt::AlignCenter, QStringLiteral("TXT"));

        const int textLeft = badgeRect.right() + 8;
        const int avail = std::max(0, rect.right() - textLeft - 8);
        painter->setFont(nameFont);
        painter->setPen(Qt::white);
        painter->drawText(QPoint(textLeft, rect.center().y() - 2),
                          painter->fontMetrics().elidedText(file->name(), Qt::ElideMiddle, avail));
        painter->setFont(tagCountFont);
        painter->setPen(QColor(200, 200, 200));
        painter->drawText(QPoint(textLeft, rect.center().y() + 16),
                          QString("%1 tags").arg(file->taglist.size()));
        painter->restore();
        return;
    }

    painter->setFont(nameFont);
    painter->setPen(Qt::white);
    painter->drawText(imageRect.right() + 1, rect.top()+(rect.height()-painter->fontMetrics().height())/2+ 20, file->name());

    painter->setFont(tagCountFont);
    painter->setPen(QColor(200, 200, 200));
    painter->drawText(imageRect.right() + 1, rect.bottom()- painter->fontMetrics().height()+15,
                      QString("%1 tags").arg(file->taglist.size()));

    painter->restore();
}

QSize tePictureFileDelegate::sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const {
    Q_UNUSED(option);
    auto *file = index.data(Qt::DisplayRole).value<tePictureFile *>();
    if (!file) return QSize(200, 100);

    const QImage image = file->thumbnail();
    if (image.isNull())
        return QSize(200, 100);

    // Fixed metric objects: this function runs for every visible row on every
    // layout pass, so QFont/QFontMetrics must not be rebuilt each time.
    static const QFont nameFont(appFontFamily(), 14);
    static const QFontMetrics nameMetrics(nameFont);
    return {image.width() + 2 + nameMetrics.horizontalAdvance(file->name()), image.height() + 2};
}

tePictureListView::tePictureListView(QWidget *parent):QListView(parent){
    setModel(&picturefileModel);
    picturefileModel.parentView=this;
    setItemDelegate(&picturefileDelegate);
    setSelectionMode(QAbstractItemView::ExtendedSelection);
    setSelectionBehavior(QAbstractItemView::SelectItems);
    setContextMenuPolicy(Qt::DefaultContextMenu);
    setMouseTracking(true);
    setAcceptDrops(true);
}

namespace {
/// True when a dropped local path is something the picture list accepts: an
/// image (its same-name .txt is picked up by tePictureFile) or a caption file.
bool isDropTargetFile(const QString& path)
{
    const QFileInfo info(path);
    if(!info.exists() || !info.isFile())
        return false;
    const QString suffix = info.suffix();
    if(suffix.compare(QStringLiteral("txt"), Qt::CaseInsensitive) == 0)
        return true;
    return datasetkit::isImageExtension(suffix);
}

bool mimeHasDropTargetFiles(const QMimeData* mime)
{
    if(!mime || !mime->hasUrls())
        return false;
    for(const QUrl& url : mime->urls())
        if(url.isLocalFile() && isDropTargetFile(QDir::cleanPath(QDir::fromNativeSeparators(url.toLocalFile()))))
            return true;
    return false;
}
} // namespace

void tePictureListView::dragEnterEvent(QDragEnterEvent* event)
{
    if(mimeHasDropTargetFiles(event->mimeData()))
        event->acceptProposedAction();
    else
        event->ignore();
}

void tePictureListView::dragMoveEvent(QDragMoveEvent* event)
{
    if(mimeHasDropTargetFiles(event->mimeData()))
        event->acceptProposedAction();
    else
        event->ignore();
}

void tePictureListView::dropEvent(QDropEvent* event)
{
    if(!mimeHasDropTargetFiles(event->mimeData())) {
        event->ignore();
        return;
    }
    QSet<QString> present;
    for(tePictureFile* file : picturefileModel.picturefiles)
        if(file)
            present.insert(QDir::cleanPath(QDir::fromNativeSeparators(file->filepath.qstring)).toLower());

    QList<tePictureFile*> added;
    for(const QUrl& url : event->mimeData()->urls()) {
        if(!url.isLocalFile())
            continue;
        const QString path = QDir::cleanPath(QDir::fromNativeSeparators(url.toLocalFile()));
        if(!isDropTargetFile(path))
            continue;
        const QString key = path.toLower();
        if(present.contains(key))
            continue;                       // already in the list
        present.insert(key);
        const bool isText = QFileInfo(path).suffix().compare(QStringLiteral("txt"), Qt::CaseInsensitive) == 0;
        added.append(new tePictureFile(tePath(path), 80, isText));
    }
    if(added.isEmpty()) {
        event->ignore();
        return;
    }
    picturefileModel.append(added);
    event->acceptProposedAction();
}

tePictureListView::~tePictureListView(){
    // setItemDelegate() is deliberately not touched: QAbstractItemView does not
    // own the delegate, and ours is a member of this very object.
    setModel(nullptr);
}

void tePictureListView::selectNext(){
    if(auto selections = selectionModel()->selectedRows();!selections.empty()){
        // Merge mode hides the pictures that take no part in the review; the
        // keyboard has to skip them instead of landing on an invisible row.
        for(int row=selections[0].row()+1;row<model()->rowCount();++row){
            if(isRowHidden(row))
                continue;
            selectionModel()->select(model()->index(row,0),QItemSelectionModel::ClearAndSelect);
            return;
        }
    }
}

void tePictureListView::selectPrevious(){
    if(auto selections = selectionModel()->selectedRows();!selections.empty()){
        for(int row=selections[0].row()-1;row>=0;--row){
            if(isRowHidden(row))
                continue;
            selectionModel()->select(model()->index(row,0),QItemSelectionModel::ClearAndSelect);
            return;
        }
    }
}

void tePictureListView::selectIndexList(QVector<QModelIndex> indexes){
    if (indexes.isEmpty())
        return;
    selectionModel()->clearSelection();
    for(QModelIndex&idx:indexes)
        selectionModel()->select(idx,QItemSelectionModel::Select);
    // Keep "current" in sync with the selection, otherwise keyboard navigation
    // and auto-scrolling start from a stale row.
    selectionModel()->setCurrentIndex(indexes.first(), QItemSelectionModel::NoUpdate);
    scrollTo(indexes.first(), QAbstractItemView::EnsureVisible);
}

QList<tePictureFile*> tePictureListView::selectedFiles() const
{
    QList<tePictureFile*> files;
    const QModelIndexList rows = selectionModel()->selectedRows();
    files.reserve(rows.size());
    for (const QModelIndex& idx : rows) {
        if (auto* file = idx.data(Qt::DisplayRole).value<tePictureFile*>())
            files.append(file);
    }
    return files;
}

void tePictureListView::mouseMoveEvent(QMouseEvent* event)
{
    QListView::mouseMoveEvent(event);
    const QModelIndex index = indexAt(event->pos());
    tePictureFile* file = index.isValid()
                              ? index.data(Qt::DisplayRole).value<tePictureFile*>()
                              : nullptr;
    if (file == m_hoveredFile)
        return;                          // same item: the bubble already shows it
    m_hoveredFile = file;
    if (!file) {
        emit hoverLeft();
        return;
    }
    const QRect itemRect = visualRect(index);
    emit hoveredFileChanged(file, viewport()->mapToGlobal(itemRect.center()));
}

void tePictureListView::leaveEvent(QEvent* event)
{
    m_hoveredFile = nullptr;
    emit hoverLeft();
    QListView::leaveEvent(event);
}

void tePictureListView::wheelEvent(QWheelEvent* event)
{
    // The pointer stays on the list while the rows move underneath it; the path
    // preview would point at the wrong file until the next mouse move.
    m_hoveredFile = nullptr;
    emit hoverLeft();
    QListView::wheelEvent(event);
}

void tePictureListView::openInExplorer(tePictureFile* file)
{
    if (!file)
        return;
    // Shared with the dataset manager: SHOpenFolderAndSelectItems.
    commonui::revealInExplorer(file->filepath.qstring);
}

void tePictureListView::renameTarget(tePictureFile* file)
{
    if (!file)
        return;
    const QString oldPath = file->filepath.qstring;
    datasetkit::RenameDialog dialog(window());
    connect(&dialog, &datasetkit::RenameDialog::autoPasteChanged, this, [this](bool on) {
        m_datasetAutoPaste = on;
        emit datasetAutoPasteChanged(on);
    });
    const QStringList group = datasetkit::DatasetGroupOps::groupFilesForImage(oldPath);
    dialog.setup(oldPath,
                 group.size() > 1
                     ? tr("The image and its same-name .txt are renamed together.")
                     : tr("The image is renamed."),
                 m_datasetAutoPaste,
                 [this, file, oldPath](const QString& base, const QString& suffix,
                                       QString* error) -> bool {
                     datasetkit::GroupPlan plan = datasetkit::DatasetGroupOps::planRename(
                         QFileInfo(oldPath).absolutePath(), {oldPath}, base, suffix,
                         datasetkit::ConflictPolicy::Abort, error);
                     if (plan.groups.isEmpty()) {
                         if (error && error->isEmpty())
                             *error = tr("Nothing to rename.");
                         return false;
                     }
                     QJsonObject manifest;
                     QString applyError;
                     if (!datasetkit::DatasetGroupOps::apply(plan, &manifest, &applyError)) {
                         if (error)
                             *error = applyError;
                         return false;
                     }
                     const QString newPath = plan.groups.first().targetImage;
                     // The caption moved with the image; the loaded tag list is
                     // still valid, only the paths change.
                     file->filepath.set(newPath);
                     picturefileModel.updatePicturefile(file);
                     emit fileRenamed(file, oldPath, newPath);
                     return true;
                 });
    dialog.run();
}

void tePictureListView::moveTargets(const QList<tePictureFile*>& files)
{
    if (files.isEmpty())
        return;

    // Moving removes the row from the list; unsaved tag edits would die with it.
    // Ask once (the prompt can save every dirty list, like Ctrl+S does).
    bool dirty = false;
    tePictureFile* dirtyFile = nullptr;
    for (tePictureFile* file : files) {
        if (!file->taglist.isSaved) {
            dirty = true;
            dirtyFile = file;
            break;
        }
    }
    if (dirty) {
        const datasetkit::SaveChoice choice = datasetkit::askSaveDiscard(
            window(), QFileInfo(dirtyFile->filepath.qstring).fileName(),
            tr("The image leaves this list after the move."));
        if (choice == datasetkit::SaveChoice::Cancel)
            return;
        if (choice == datasetkit::SaveChoice::Save)
            for (tePictureFile* file : files)
                file->save();
    }

    QStringList paths;
    for (tePictureFile* file : files)
        paths.append(file->filepath.qstring);

    datasetkit::MoveDialog dialog(window());
    dialog.setup(QFileInfo(paths.first()).absolutePath(), paths);
    if (!dialog.run() || !dialog.moved())
        return;
    emit filesMoved(files);
}

void tePictureListView::removeTargets(const QList<tePictureFile*>& files)
{
    if (files.isEmpty())
        return;

    QStringList paths;
    QStringList missingImages;
    for (tePictureFile* file : files) {
        // The image plus its same-name .txt; npz or any other file stays.
        const QString imagePath = file->filepath.qstring;
        const QStringList group =
            datasetkit::DatasetGroupOps::groupFilesForImage(imagePath);
        if (group.isEmpty()) {
            // The image was already deleted outside the program (Explorer): its
            // group comes back empty, and paths.first() below would have crashed.
            // Report it and drop the stale row from the list instead.
            missingImages.append(QDir::toNativeSeparators(imagePath));
            const QFileInfo info(imagePath);
            const QString caption = info.absolutePath() + QLatin1Char('/')
                                    + info.completeBaseName() + QStringLiteral(".txt");
            if (QFileInfo::exists(caption))
                paths.append(caption);
            continue;
        }
        paths.append(group);
    }
    paths.removeDuplicates();
    for (const QString& missing : missingImages)
        tewarn(QStringLiteral("[picture list] image no longer exists on disk, "
                              "removing the list entry only: %1")
                   .arg(missing));

    bool dirty = false;
    for (tePictureFile* file : files) {
        if (!file->taglist.isSaved) {
            dirty = true;
            break;
        }
    }
    if (paths.isEmpty()) {
        // Nothing is left on disk to remove; the rows are stale. The warning
        // above is already in the log window.
        emit filesRemoved(files);
        return;
    }
    const bool recycleAvailable =
        datasetkit::RecycleBin::isAvailableFor(paths.first());
    const datasetkit::RemovePromptResult prompt = datasetkit::askRemove(
        window(), paths, recycleAvailable,
        dirty ? tr("Unsaved tag changes of the removed image(s) will be discarded.")
              : QString());
    if (!prompt.accepted)
        return;

    datasetkit::TrashResult result =
        recycleAvailable ? datasetkit::RecycleBin::trash(paths)
                         : datasetkit::RecycleBin::deletePermanently(paths);
    if (!result.ok) {
        datasetkit::showError(window(), tr("Remove"),
                              result.error.isEmpty()
                                  ? tr("The files could not be removed.")
                                  : result.error);
        return;
    }
    emit filesRemoved(files);
}

void tePictureListView::contextMenuEvent(QContextMenuEvent* event)
{
    emit hoverLeft();
    const QModelIndex clicked = indexAt(event->pos());
    if (!clicked.isValid()) {
        QListView::contextMenuEvent(event);
        return;
    }
    tePictureFile* underCursor =
        clicked.data(Qt::DisplayRole).value<tePictureFile*>();
    if (!underCursor)
        return;

    // The row under the cursor is the subject of the menu. Qt also makes it the
    // current row on right-press; there is no way to stop that from here, and
    // the user explicitly said not to keep fighting it (one extra load is fine).
    // Bulk actions still use the selection when the cursor row is part of it.
    QList<tePictureFile*> targets;
    if (selectionModel()->isSelected(clicked) && selectedFiles().size() > 1)
        targets = selectedFiles();
    else
        targets = {underCursor};

    QMenu menu(this);
    menu.setStyleSheet(commonui::menuSheet());
    // Every action carries an icon: "Remove" and "Move" read almost the same
    // without one.
    QAction* renameAction =
        menu.addAction(svgicon::menuIcon(QStringLiteral(":/common/pen-line.svg")),
                       tr("Rename…"));
    renameAction->setEnabled(targets.size() == 1);
    QAction* moveAction =
        menu.addAction(svgicon::menuIcon(QStringLiteral(":/common/folder-input.svg")),
                       tr("Move…"));
    QAction* removeAction = menu.addAction(
        svgicon::menuIcon(QStringLiteral(":/common/trash.svg")),
        targets.size() > 1 ? tr("Remove %1 groups").arg(targets.size()) : tr("Remove"));
    menu.addSeparator();
    QAction* locateAction = menu.addAction(
        svgicon::menuIcon(QStringLiteral(":/common/folder-search.svg")),
        tr("Open in File Explorer"));

    QAction* chosen = menu.exec(event->globalPos());
    if (!chosen)
        return;
    if (chosen == renameAction) {
        renameTarget(underCursor);
    } else if (chosen == moveAction) {
        moveTargets(targets);
    } else if (chosen == removeAction) {
        removeTargets(targets);
    } else if (chosen == locateAction) {
        openInExplorer(underCursor);
    }
}
