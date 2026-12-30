#include "teeditorlistpageview.h"
#include "testyle.h"
#include "func.h"


bool teEditorListPageModel::setData(const QModelIndex &index, const QVariant &value, int role) {
    if (!index.isValid() || role != Qt::EditRole) {
        return false;
    }

    if (!value.canConvert<QString>()) {
        return false;
    }

    int row = index.row();
    if (row < 0 || row >= layout->editors[myPageIdx].size()) {
        return false;
    }

    QString& data = (layout->editors)[myPageIdx][row];

    data = value.toString();

    emit dataChanged(index, index, {role});

    return true;
}

QMimeData *teEditorListPageModel::mimeData(const QModelIndexList &indexes) const {
    if (indexes.isEmpty() || !layout || myPageIdx < 0 || myPageIdx >= layout->editors.size())
        return nullptr;
    QMimeData *mimeData = new QMimeData;

    QByteArray encodedData;
    QDataStream stream(&encodedData, QIODevice::WriteOnly);
    QStringList rows;
    const int rowCount = layout->editors[myPageIdx].size();
    for (const QModelIndex &index : indexes) {
        if (!index.isValid() || index.row() < 0 || index.row() >= rowCount)
            continue;
        stream << myPageIdx << index.row();
        rows.append(layout->editors[myPageIdx][index.row()]);
    }
    if (rows.isEmpty()) {
        delete mimeData;
        return nullptr;
    }
    mimeData->setData("application/x-qabstractitemmodeldatalist", encodedData);
    mimeData->setText(rows.join(QStringLiteral(", ")));
    return mimeData;
}

bool teEditorListPageModel::removeRows(int row, int count, const QModelIndex &parent) {
    Q_UNUSED(parent);
    if (!layout || myPageIdx < 0 || myPageIdx >= layout->editors.size() || count <= 0)
        return false;
    QStringList &rows = layout->editors[myPageIdx];
    if (row < 0 || row + count > rows.size())
        return false;
    beginRemoveRows(QModelIndex(), row, row + count - 1);
    for (int i = 0; i < count; ++i)
        rows.removeAt(row);
    endRemoveRows();
    return true;
}

bool teEditorListPageModel::dropMimeData(const QMimeData *data, Qt::DropAction action, int row, int column, const QModelIndex &parent) {
    Q_UNUSED(action);
    Q_UNUSED(column);
    if (!data || !layout || !parentLayoutWidget || myPageIdx < 0 || myPageIdx >= layout->editors.size())
        return false;

    const QByteArray encodedData = data->data(QStringLiteral("application/x-qabstractitemmodeldatalist"));
    QDataStream stream(encodedData);
    if (stream.atEnd())
        return false;
    QVector<QPair<int, int>> pageAndIndex;
    while (!stream.atEnd()) {
        int pageIndex = -1, sourceRow = -1;
        stream >> pageIndex >> sourceRow;
        if (stream.status() != QDataStream::Ok)
            return false;
        // Stale or malformed payloads (e.g. a page model rebuilt while the
        // drag was in flight) must not index into the widget vectors.
        if (pageIndex < 0 || pageIndex >= layout->editors.size()
            || pageIndex >= parentLayoutWidget->listviews.size())
            return false;
        if (sourceRow < 0 || sourceRow >= layout->editors[pageIndex].size())
            continue;
        const QPair<int, int> item{pageIndex, sourceRow};
        if (!pageAndIndex.contains(item))
            pageAndIndex.append(item);
    }
    if (pageAndIndex.isEmpty())
        return false;

    if (row == -1) {
        if (parent.isValid() && parent.model() == this && parent.row() >= 0)
            row = parent.row();
        else
            row = layout->editors[myPageIdx].size();
    }
    const int targetSize = layout->editors[myPageIdx].size();
    row = qBound(0, row, targetSize);

    // Collect the names first: removing rows from any page shifts the vectors.
    std::sort(pageAndIndex.begin(), pageAndIndex.end());
    QStringList movedNames;
    movedNames.reserve(pageAndIndex.size());
    for (const auto &[pageIndex, sourceRow] : pageAndIndex)
        movedNames.append(layout->editors[pageIndex][sourceRow]);

    int removedBeforeRow = 0;
    QMap<int, QList<int>> rowsByPage;
    for (const auto &[pageIndex, sourceRow] : pageAndIndex) {
        rowsByPage[pageIndex].append(sourceRow);
        if (pageIndex == myPageIdx && sourceRow < row)
            ++removedBeforeRow;
    }

    // Remove one page at a time from the bottom up, through the model so the
    // matching QListView receives proper begin/endRemoveRows signals. Without
    // updating the backing list, repeated drags would corrupt the view's indexes.
    for (auto it = rowsByPage.begin(); it != rowsByPage.end(); ++it) {
        QList<int> &rows = it.value();
        std::sort(rows.begin(), rows.end(), std::greater<int>());
        rows.erase(std::unique(rows.begin(), rows.end()), rows.end());
        QAbstractItemModel *sourceModel = nullptr;
        if (it.key() >= 0 && it.key() < parentLayoutWidget->listviews.size())
            sourceModel = parentLayoutWidget->listviews[it.key()].second;
        if (!sourceModel)
            continue;
        for (int sourceRow : rows) {
            if (!sourceModel->removeRow(sourceRow))
                sourceModel->removeRows(sourceRow, 1);
        }
    }

    const int insertAt = qBound(0, row - removedBeforeRow, int(layout->editors[myPageIdx].size()));
    beginInsertRows(QModelIndex(), insertAt, insertAt + movedNames.size() - 1);
    for (int i = 0; i < movedNames.size(); ++i)
        layout->editors[myPageIdx].insert(insertAt + i, movedNames[i]);
    endInsertRows();
    return true;
}

void teEditorListPageDelegate::updateEditorGeometry(QWidget *editor, const QStyleOptionViewItem &option, const QModelIndex &index) const {
    if(!showEditor)return;
    editor->setGeometry(option.rect.adjusted(4,2,-1,-2));
    ((SuggestionEdit*)editor)->moveSuggestionBox();
}

void teEditorListPageDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const {
    painter->save();
    const QString editorName = index.data(Qt::DisplayRole).toString();
    // Rows are rounded green cards (moderately dark green, not bold) with a
    // translucent green fill while selected.
    const bool selected=option.state&QStyle::State_Selected;
    const bool hovered=option.state&QStyle::State_MouseOver;
    QColor borderColor;
    QColor fillColor;
    QColor textColor;
    if(selected){
        borderColor=hovered?QColor(112,208,162):QColor(94,192,146);
        fillColor=hovered?QColor(86,196,143,104):QColor(86,196,143,72);
        textColor=QColor(226,248,236);
    }else{
        borderColor=hovered?QColor(94,186,142):QColor(63,158,110);
        fillColor=hovered?QColor(86,196,143,36):QColor(0,0,0,0);
        textColor=QColor(Qt::white);
    }
    const QRect rect = option.rect;
    painter->setRenderHint(QPainter::Antialiasing,true);
    painter->setPen(Qt::NoPen);
    painter->setBrush(QColor(0,0,0));
    painter->drawRect(rect);

    const QRectF card = QRectF(rect).adjusted(2.0, 2.0, -2.0, -2.0);
    if(fillColor.alpha()>0){
        painter->setPen(Qt::NoPen);
        painter->setBrush(fillColor);
        painter->drawRoundedRect(card, 5.0, 5.0);
    }
    painter->setPen(QPen(borderColor, 2));
    painter->setBrush(Qt::NoBrush);
    painter->drawRoundedRect(card, 5.0, 5.0);

    QFont font(appFontFamily(), 13);
    painter->setFont(font);
    painter->setPen(textColor);
    painter->drawText(rect.adjusted(8, 0, -4, 0), Qt::AlignVCenter | Qt::AlignLeft, editorName);
    painter->restore();
}

EditorListLayoutWidget::EditorListLayoutWidget(editorListLayout *in_editorlistlayout, QWidget *parent):LiteWindow(parent),editorlistlayout(in_editorlistlayout){
    setWindowTitle(QStringLiteral("Editor Layout"));
    applyLiteWindowStyle(this);
    contentWidget()->setLayout(layout);
    connect(this,&LiteWindow::closed,this,&EditorListLayoutWidget::cancelSignal,Qt::DirectConnection);
    layout->setContentsMargins(0,0,0,0);
    layout->setSpacing(2);
    addPageButton = new QPushButton;
    addPageButton->setStyleSheet(addButtonStyle);
    addPageButton->setFixedWidth(48);
    addPageButton->setSizePolicy(QSizePolicy::Fixed,QSizePolicy::Expanding);
    // Attach the green plus (same hover-glow icon as the add widgets).
    applySignalButtonIcons(nullptr, addPageButton, nullptr);
    connect(addPageButton,&QPushButton::clicked,this,&EditorListLayoutWidget::addList,Qt::DirectConnection);
}

void EditorListLayoutWidget::addList(bool notAddPageInLayout){
    QListView* newlistview = new QListView;
    teEditorListPageModel* neweditorlistpagemodel = new teEditorListPageModel(this,editorlistlayout,pageCount++,newlistview);
    if(!notAddPageInLayout)
        editorlistlayout->editors.push_back({});
    newlistview->setModel(neweditorlistpagemodel);
    newlistview->setItemDelegate(delegate);
    newlistview->setEditTriggers(QAbstractItemView::NoEditTriggers);
    newlistview->setSelectionMode(QAbstractItemView::ExtendedSelection);
    newlistview->setDragDropMode(QAbstractItemView::DragDrop);
    // The model implements the move itself in dropMimeData and returns true.
    // Announcing MoveAction here also made QAbstractItemView call
    // clearOrRemove() after the drop, deleting a second row from the source
    // model; with CopyAction the view leaves the move entirely to the model.
    newlistview->setDefaultDropAction(Qt::CopyAction);
    newlistview->setDragDropOverwriteMode(false);
    newlistview->setDragEnabled(true);
    newlistview->setAcceptDrops(true);
    newlistview->setDropIndicatorShown(true);
    // List columns share the window width, growing/shrinking with it. Rows fill
    // the viewport, so the horizontal bar is only a 2px border-overflow
    // artifact; disable it rather than let a fixed 200px column show it.
    newlistview->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    newlistview->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    listviews.push_back({newlistview,neweditorlistpagemodel});
    newlistview->setStyleSheet(teStyle::list(0));
    layout->addWidget(newlistview, 1);
    layout->addWidget(addPageButton, 0);
}
