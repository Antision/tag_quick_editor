#ifndef TEEDITORLISTPAGEVIEW_H
#define TEEDITORLISTPAGEVIEW_H
#include "pch.h"
#include "teselectiontaglist.h"
#include "tesignalwidget.h"

class teEditorListPageView;
class EditorListLayoutWidget;
class teEditorListPageModel : public QAbstractItemModel,public teObject {
    Q_OBJECT
public:
    explicit teEditorListPageModel(EditorListLayoutWidget*in_parentLayoutWidget,editorListLayout*in_page,int in_pageIdx,QObject *parent = nullptr)
        : QAbstractItemModel(parent),layout(in_page),parentLayoutWidget(in_parentLayoutWidget),myPageIdx(in_pageIdx) {}

    editorListLayout*layout=nullptr;
    EditorListLayoutWidget*parentLayoutWidget=nullptr;
    int myPageIdx=0;
    void setPagePtr(editorListLayout*in_page){
        layout=in_page;
    }
    QModelIndex index(int row, int column, const QModelIndex &parent = QModelIndex()) const override {
        if (!layout || myPageIdx < 0 || myPageIdx >= layout->editors.size())
            return QModelIndex();
        if (!parent.isValid() && row >= 0 && row < layout->editors[myPageIdx].size())
            return createIndex(row, column);
        return QModelIndex();
    }
    QModelIndex parent(const QModelIndex &child) const override { return QModelIndex(); }
    int rowCount(const QModelIndex &parent = QModelIndex()) const override {
        if (!layout || myPageIdx < 0 || myPageIdx >= layout->editors.size()) return 0;
        if (!parent.isValid()) return layout->editors[myPageIdx].size();
        return 0;
    }
    bool setData(const QModelIndex &index, const QVariant &value, int role)override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override { return 1; }

    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override {
        if (!layout || myPageIdx < 0 || myPageIdx >= layout->editors.size()
            || !index.isValid() || index.row() < 0 || index.row() >= layout->editors[myPageIdx].size())
            return QVariant();
        return QVariant::fromValue(layout->editors[myPageIdx][index.row()]);
    }

    Qt::ItemFlags flags(const QModelIndex &index) const override {
        return Qt::ItemIsSelectable | Qt::ItemIsEnabled | Qt::ItemIsDragEnabled | Qt::ItemIsDropEnabled;
    }
    Qt::DropActions supportedDropActions() const override {
        return Qt::CopyAction;
    }
    Qt::DropActions supportedDragActions() const override {
        return Qt::CopyAction;
    }
    QMimeData *mimeData(const QModelIndexList &indexes) const override;
    bool dropMimeData(const QMimeData *data, Qt::DropAction action, int row, int column, const QModelIndex &parent) override;
    bool removeRows(int row, int count=1, const QModelIndex &parent = QModelIndex()) override;
signals:
    void listModified();
};

// --- Custom Delegate for teTagList ---
class teEditorListPageDelegate : public QStyledItemDelegate {
    Q_OBJECT
public:
    int tagheight=30;
    explicit teEditorListPageDelegate(QObject *parent = nullptr) : QStyledItemDelegate(parent) {}
    void setEditorData(QWidget *editor, const QModelIndex &index) const override {}
    void setModelData(QWidget *editor, QAbstractItemModel *model, const QModelIndex &index) const override {
        QLineEdit *lineEdit = qobject_cast<QLineEdit*>(editor);
        model->setData(index,lineEdit->text());
    }
    mutable bool showEditor=false;
    void updateEditorGeometry(QWidget *editor, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override {
        return QSize(80, tagheight); // only height matters; rows span the viewport width
    }
};

class EditorListLayoutWidget : public LiteWindow {
    Q_OBJECT
public:
    QVector<QPair<QListView*,teEditorListPageModel*>>listviews;
    teEditorListPageDelegate* delegate = new teEditorListPageDelegate;
    editorListLayout*editorlistlayout=nullptr;
    QHBoxLayout *layout = new QHBoxLayout;
    QPushButton*addPageButton;
    int pageCount=0;
    EditorListLayoutWidget(editorListLayout*in_editorlistlayout,QWidget*parent=nullptr);
    void loadPages(){
        clear();
        for(int i=0;i<editorlistlayout->editors.size();++i){
            addList(true);
        }
    }

    void clear(){
        for(auto[list,pagelayout]:listviews){
            delete list;
        }
        listviews.clear();
        pageCount=0;
    }
    void addList(bool notAddPageInLayout);
    /// Editor typesetting window: The minimum list size per page is 200px, and each column is equally and adaptively stretched when the window becomes wider;
    /// The recommended width tightens with the number of pages (2 pages = 200*2 + spacing 2*2 + plus sign 48 = 452),
    /// The height follows 420.
    QSize sizeHint() const override {
        const int pages = qMax(1, int(listviews.size()));
        return QSize(qMax(300, pages * 200 + pages * 2 + 48), 420);
    }
    QSize minimumSizeHint() const override { return QSize(300, 240); }

    void load(){
        loadPages();
        liteRaiseOnTop(this, true);
    }
signals:
    /// When closing the window, notify the main window to restore the editor layout (no longer the teSignalWidget set).
    void cancelSignal();
    /// A drag/drop between pages changed the order; apply it immediately.
    void pagesChanged();
};

#endif // TEEDITORLISTPAGEVIEW_H
