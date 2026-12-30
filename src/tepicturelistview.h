#ifndef TEPICTURELISTVIEW_H
#define TEPICTURELISTVIEW_H
#include "qstyleditemdelegate.h"
#include "tepicturefile.h"

/// One rule of the filter window: all / any / none / exactly one of.
struct teFiltRule{
    QVector<teTag> a;
    QVector<teTag> r;
    QVector<teTag> n;
    QVector<teTag> x;
};

class tePictureListView;

class tePictureFileModel : public QAbstractListModel, public teObject {
    Q_OBJECT

public:
    QList<tePictureFile*> picturefiles;
    tePictureListView*parentView = nullptr;

    explicit tePictureFileModel(QObject *parent = nullptr) : QAbstractListModel(parent) {}

    /// Deletes every file. Emits clearAllFiles().
    void clear();
    /// Appends files, wires their signals and starts their thumbnail decode.
    void append(const QList<tePictureFile *> &files);
    /// Removes and deletes the given files (used by "move to recycle bin").
    void removeFiles(const QList<tePictureFile *> &files);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override {
        if (parent.isValid())
            return 0;
        return picturefiles.size();
    }

    void save();

    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    /// Refreshes one row (tag count changed, thumbnail arrived, ...).
    void updatePicturefile(tePictureFile* in_file);

    QVector<QModelIndex> filt(const teFiltRule& rule);

    /// Index of `file`, or -1.
    int indexOf(tePictureFile* file) const { return picturefiles.indexOf(file); }

signals:
    void newFileLoaded(QList<tePictureFile *> files, bool ifclear);
    void clearAllFiles();
};

class tePictureFileDelegate : public QStyledItemDelegate {
    Q_OBJECT

public:
    explicit tePictureFileDelegate(QObject *parent = nullptr) : QStyledItemDelegate(parent) {}

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override;

    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override;
};

class tePictureListView:public QListView{
    Q_OBJECT
    friend class tePictureFileModel;
public:
    tePictureFileDelegate picturefileDelegate;
    tePictureFileModel picturefileModel;
    explicit tePictureListView(QWidget*parent=nullptr);
    /**
     * @brief Detaches the model before the members die.
     *
     * picturefileModel is a member, so it is destroyed *before* ~QListView runs
     * (Qt destroys the members first and the QObject base last). The view and its
     * selection model still hold persistent model indexes at that point, and
     * releasing them after their model is gone trips
     * "QPersistentModelIndex: persistent model indexes corrupted" when the
     * program shuts down. Detach while both sides are still alive.
     */
    ~tePictureListView() override;

    tePictureFileModel* fileModel(){ return &picturefileModel; }

    /// Focus follows the pointer: the list under the mouse is the one the
    /// keyboard talks to (its own shortcuts, and the type-to-search of the tag
    /// list next to it). This is how it behaved before the refactor.
    void enterEvent(QEnterEvent *event) override {
        setFocus();
        QListView::enterEvent(event);
    }

    void selectNext();
    void selectPrevious();
    void selectIndexList(QVector<QModelIndex> indexes);

    QVector<QModelIndex> filt(const teFiltRule&rule){
        return picturefileModel.filt(rule);
    }

    /// Data of the rows currently selected, in view order.
    QList<tePictureFile*> selectedFiles() const;

    void contextMenuEvent(QContextMenuEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    /// Accepts dropped image files and .txt caption files (multiple items at
    /// once): an image scans its directory for a same-name .txt; a .txt becomes
    /// a text-only item with no thumbnail.
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragMoveEvent(QDragMoveEvent* event) override;
    void dropEvent(QDropEvent* event) override;

    /// DS-05's "auto paste" check box; the host persists it.
    void setDatasetAutoPaste(bool on) { m_datasetAutoPaste = on; }
    bool datasetAutoPaste() const { return m_datasetAutoPaste; }

signals:
    /// Emitted after files were successfully removed (recycle bin or, after the
    /// red warning, permanent deletion). The model deletes the objects.
    void filesRemoved(QList<tePictureFile*> files);
    /// Emitted after groups were moved to another folder; they leave the list.
    void filesMoved(QList<tePictureFile*> files);
    /// The image + same-name .txt were renamed on disk.
    void fileRenamed(tePictureFile* file, const QString& oldPath, const QString& newPath);
    void datasetAutoPasteChanged(bool on);
    /// The pointer entered another item; `globalItemCenter` is where the item is
    /// on screen, so the host can place its relative-path preview.
    void hoveredFileChanged(tePictureFile* file, const QPoint& globalItemCenter);
    void hoverLeft();

private:
    void renameTarget(tePictureFile* file);
    void moveTargets(const QList<tePictureFile*>& files);
    void removeTargets(const QList<tePictureFile*>& files);
    void openInExplorer(tePictureFile* file);

    bool m_datasetAutoPaste = true;
    /// Item the relative-path bubble is currently about (throttles moves).
    tePictureFile* m_hoveredFile = nullptr;
};
#endif
