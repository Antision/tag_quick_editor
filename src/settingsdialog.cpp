#include "settingsdialog.h"
#include "ui_settingsdialog.h"
#include "colorpicker.h"
#include "func.h"

#include <QDir>
#include <QEventLoop>
#include <QFileDialog>
#include <QFileInfo>
#include <QHeaderView>
#include <QPushButton>
#include <QShortcut>

#include "menustyle.h"
#include "svgicon.h"

#include <algorithm>

QVector<TagMarkOverride> SettingsDialog::overrides() const
{
    QVector<TagMarkOverride> result;
    result.reserve(m_items.size());
    for(const TagMarkOverride& item:m_items)
        if(!item.tag.trimmed().isEmpty()
            &&(!item.color.trimmed().isEmpty()||!item.icon.trimmed().isEmpty()))
            result.push_back(item);
    return result;
}

SettingsDialog::SettingsDialog(const QString& seedTag,QWidget* parent)
    :LiteWindow(parent),ui(new Ui::SettingsDialog)
{
    auto* content=new QWidget(this);
    content->setObjectName(QStringLiteral("content"));
    ui->setupUi(content);
    setContentWidget(content);
    setWindowTitle(QStringLiteral("Tag Decorations"));
    setWindowModality(Qt::ApplicationModal);
    // The table reports a narrow sizeHint of its own; the dialog is laid out for
    // the widths the editor fields need (the QDialog it replaced was 540x460).
    resize(560,520);
    // The main window's sheet says `QWidget{color:white}`; this window is a child
    // of it, so without its own sheet the text would be white on the light system
    // background. The window body is painted by LiteWindow, the content stays
    // transparent on top of it.
    setStyleSheet(QStringLiteral(
        "QWidget#content{background:transparent;}"
        "QLabel{color:white;background:transparent;}"
        "QGroupBox{color:white;border:1px solid #4c399e;border-radius:4px;"
        "margin-top:9px;padding-top:4px;}"
        "QGroupBox::title{subcontrol-origin:margin;left:8px;padding:0 4px;}"
        "QTableWidget{background-color:rgb(24,24,24);color:white;"
        "gridline-color:#3a3a3a;border:1px solid #4c399e;"
        "alternate-background-color:rgb(31,31,31);selection-background-color:#1d5c36;"
        "selection-color:white;}"
        "QTableWidget::item{padding:2px 4px;}"
        // A selected row has to be unmistakable: green fill + green frame, and it
        // stays green while the table does not have focus instead of falling
        // back to the light system inactive colour.
        "QTableWidget::item:selected{background:#1d5c36;border:1px solid #2fe07f;"
        "color:white;}"
        "QTableWidget::item:selected:!active{background:#173d3e;"
        "border:1px solid #2a6b45;color:white;}"
        "QHeaderView::section{background-color:rgb(40,40,40);color:white;"
        "border:none;border-right:1px solid #3a3a3a;padding:4px;}"
        "QLineEdit{background-color:rgb(35,35,35);color:white;"
        "border:1px solid #4c399e;border-radius:3px;padding:3px 6px;}"
        "QPushButton{color:white;border:1px solid #4c399e;background:transparent;"
        "padding:4px 14px;border-radius:3px;}"
        "QPushButton:hover{background:rgba(177,100,255,60);}"
        "QPushButton:disabled{color:#777;border-color:#555;}"
        // The + and - buttons are 38x38 squares painted with the Lucide icons:
        // the 14px horizontal padding above would leave too little room, so
        // they get the whole square instead.
        "QPushButton#addButton,QPushButton#removeButton{padding:0px;}"));
    ui->addButton->setFixedSize(38,38);
    ui->removeButton->setFixedSize(38,38);
    ui->addButton->setText(QString());
    ui->addButton->setIcon(svgicon::menuIcon(QStringLiteral(":/icons/plus.svg"),QSize(18,18)));
    ui->addButton->setIconSize(QSize(18,18));
    ui->removeButton->setText(QString());
    ui->removeButton->setIcon(svgicon::menuIcon(QStringLiteral(":/icons/minus.svg"),QSize(18,18)));
    ui->removeButton->setIconSize(QSize(18,18));
    ui->table->horizontalHeader()->setSectionResizeMode(0,QHeaderView::Stretch);
    ui->table->horizontalHeader()->setSectionResizeMode(1,QHeaderView::ResizeToContents);
    ui->table->horizontalHeader()->setSectionResizeMode(2,QHeaderView::ResizeToContents);
    // Row numbers are noise here, and the vertical header has no sheet of its own:
    // it stayed a white strip with white digits on the dark dialog.
    ui->table->verticalHeader()->setVisible(false);
    // Several decorations are edited (and deleted) together. The .ui still says
    // SingleSelection; the dialog owns the real behaviour.
    ui->table->setSelectionMode(QAbstractItemView::ExtendedSelection);
    ui->table->setSelectionBehavior(QAbstractItemView::SelectRows);
    ui->table->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(ui->table,&QWidget::customContextMenuRequested,
            this,&SettingsDialog::showTableMenu);
    // WidgetShortcut, not WidgetWithChildrenShortcut: while a cell editor is
    // open the focus is in its QLineEdit, and Delete has to delete text there,
    // not the whole row.
    auto* deleteShortcut=new QShortcut(QKeySequence::Delete,ui->table);
    deleteShortcut->setContext(Qt::WidgetShortcut);
    connect(deleteShortcut,&QShortcut::activated,this,&SettingsDialog::removeSelection);
    // Ctrl+W: same as the "+" button, add a new decoration row (the tag list's
    // add shortcut). WindowShortcut so it also works after addItem() moved the
    // focus into the tag editor field; this dialog has no inline cell editor.
    auto* addShortcut=new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_W),this);
    addShortcut->setContext(Qt::WindowShortcut);
    connect(addShortcut,&QShortcut::activated,this,&SettingsDialog::addItem);

    m_items=tagDecorations;
    int seedRow=0;
    if(!seedTag.trimmed().isEmpty()){
        const QString seed=seedTag.trimmed();
        seedRow=-1;
        for(int row=0;row<int(m_items.size());++row){
            if(m_items[row].tag.compare(seed,Qt::CaseInsensitive)==0){
                seedRow=row;    // already has an override: edit that one
                break;
            }
        }
        if(seedRow<0){
            TagMarkOverride item;
            item.tag=seed;
            m_items.prepend(item);
            seedRow=0;
        }
    }
    reloadTable();
    if(!m_items.isEmpty()){
        // Open on the tag the user was looking at (or the first saved override
        // when the list was opened without one). selectRow() only changes the
        // selection, not the current cell, so the editor fields are filled
        // explicitly - a selection alone would leave m_row at -1 and the first
        // keystroke would go nowhere.
        seedRow=std::clamp(seedRow,0,int(m_items.size())-1);
        ui->table->setCurrentCell(seedRow,0);
        ui->table->selectRow(seedRow);
        fillEditor(seedRow);
    }

    connect(ui->table,&QTableWidget::currentCellChanged,this,
            [this](int row,int,int,int){ fillEditor(row); });
    connect(ui->addButton,&QPushButton::clicked,this,&SettingsDialog::addItem);
    connect(ui->removeButton,&QPushButton::clicked,this,&SettingsDialog::removeSelection);
    connect(ui->colorButton,&QPushButton::clicked,this,&SettingsDialog::pickColor);
    connect(ui->iconButton,&QPushButton::clicked,this,&SettingsDialog::pickIcon);
    connect(ui->tagEdit,&QLineEdit::textChanged,this,[this]{ writeEditorToItem(); });
    connect(ui->colorEdit,&QLineEdit::textChanged,this,[this]{ writeEditorToItem(); });
    connect(ui->iconEdit,&QLineEdit::textChanged,this,[this]{ writeEditorToItem(); });
    // Save only: the caller writes config.json and repaints the lists.
    connect(ui->buttonBox,&QDialogButtonBox::accepted,this,[this]{
        emit accepted();
        close();
    });
    connect(ui->buttonBox,&QDialogButtonBox::rejected,this,[this]{
        emit rejected();
        close();
    });
}

SettingsDialog::~SettingsDialog()
{
    delete ui;
}

int SettingsDialog::exec()
{
    bool acceptedRun=false;
    QEventLoop loop;
    connect(this,&SettingsDialog::accepted,&loop,[&acceptedRun,&loop]{
        acceptedRun=true;
        loop.quit();
    });
    connect(this,&SettingsDialog::rejected,&loop,&QEventLoop::quit);
    // LiteWindow closes through close(); Esc and the close glyph must end the
    // modal run as "cancelled" instead of leaving it spinning.
    connect(this,&LiteWindow::closed,&loop,&QEventLoop::quit);
    show();
    loop.exec();
    return acceptedRun?1:0;
}

void SettingsDialog::reloadTable()
{
    m_filling=true;
    ui->table->setRowCount(int(m_items.size()));
    for(int row=0;row<int(m_items.size());++row)
        updateRow(row);
    m_filling=false;
}

void SettingsDialog::updateRow(int row)
{
    if(row<0||row>=int(m_items.size()))
        return;
    const TagMarkOverride& item=m_items[row];
    auto setCell=[this,row](int column,const QString& text){
        QTableWidgetItem* cell=ui->table->item(row,column);
        if(!cell){
            cell=new QTableWidgetItem;
            ui->table->setItem(row,column,cell);
        }
        cell->setText(text);
    };
    setCell(0,item.tag);
    setCell(1,item.color);
    setCell(2,item.icon);
}

void SettingsDialog::fillEditor(int row)
{
    m_row=row;
    const bool hasRow=row>=0&&row<int(m_items.size());
    for(QWidget* widget:{static_cast<QWidget*>(ui->tagEdit),static_cast<QWidget*>(ui->colorEdit),
                         static_cast<QWidget*>(ui->iconEdit),static_cast<QWidget*>(ui->colorButton),
                         static_cast<QWidget*>(ui->iconButton)})
        widget->setEnabled(hasRow);
    m_filling=true;
    if(hasRow){
        ui->tagEdit->setText(m_items[row].tag);
        ui->colorEdit->setText(m_items[row].color);
        ui->iconEdit->setText(m_items[row].icon);
    }else{
        ui->tagEdit->clear();
        ui->colorEdit->clear();
        ui->iconEdit->clear();
    }
    m_filling=false;
}

void SettingsDialog::writeEditorToItem()
{
    if(m_filling||m_row<0||m_row>=int(m_items.size()))
        return;
    TagMarkOverride& item=m_items[m_row];
    item.tag=ui->tagEdit->text().trimmed();
    item.color=ui->colorEdit->text().trimmed();
    item.icon=ui->iconEdit->text().trimmed();
    m_filling=true;
    updateRow(m_row);
    m_filling=false;
}

void SettingsDialog::addItem()
{
    TagMarkOverride item;
    // Starting from the text that is already in the field makes "add another
    // colour for this tag" a two-click job.
    item.tag=ui->tagEdit->text().trimmed();
    m_items.append(item);
    reloadTable();
    const int row=int(m_items.size())-1;
    ui->table->setCurrentCell(row,0);
    ui->table->selectRow(row);
    fillEditor(row);
    ui->tagEdit->setFocus();
    ui->tagEdit->selectAll();
}

void SettingsDialog::removeSelection()
{
    QList<int> rows;
    if(QItemSelectionModel* selection=ui->table->selectionModel())
        for(const QModelIndex& index:selection->selectedRows())
            rows.append(index.row());
    if(rows.isEmpty()&&m_row>=0&&m_row<int(m_items.size()))
        rows.append(m_row);                 // nothing selected: the editor's row
    if(rows.isEmpty())
        return;
    // Bottom-up: removing a row shifts every row below it.
    std::sort(rows.begin(),rows.end(),std::greater<int>());
    rows.erase(std::unique(rows.begin(),rows.end()),rows.end());
    for(int row:rows)
        if(row>=0&&row<int(m_items.size()))
            m_items.removeAt(row);

    reloadTable();
    if(m_items.isEmpty()){
        fillEditor(-1);
        return;
    }
    const int row=std::clamp(rows.last(),0,int(m_items.size())-1);
    ui->table->setCurrentCell(row,0);
    ui->table->selectRow(row);
    fillEditor(row);
}

void SettingsDialog::showTableMenu(const QPoint& pos)
{
    const QModelIndex clicked=ui->table->indexAt(pos);
    if(!clicked.isValid())
        return;
    QItemSelectionModel* selection=ui->table->selectionModel();
    // Right click inside the selection keeps it (that is how a bulk delete is
    // reached); outside it, the row under the cursor becomes the selection.
    if(!selection->isRowSelected(clicked.row(),QModelIndex())){
        selection->select(clicked,QItemSelectionModel::ClearAndSelect
                                      |QItemSelectionModel::Rows);
    }
    selection->setCurrentIndex(clicked,QItemSelectionModel::NoUpdate);
    fillEditor(clicked.row());

    const int selected=selection->selectedRows().size();
    QMenu menu(this);
    menu.setStyleSheet(commonui::menuSheet());
    QAction* edit=menu.addAction(svgicon::menuIcon(QStringLiteral(":/common/pen-line.svg")),
                                 QStringLiteral("Edit"));
    menu.addSeparator();
    QAction* remove=menu.addAction(svgicon::menuIcon(QStringLiteral(":/common/trash.svg")),
                                   selected>1?QStringLiteral("Delete %1 decorations").arg(selected)
                                             :QStringLiteral("Delete"));
    QAction* chosen=menu.exec(ui->table->viewport()->mapToGlobal(pos));
    if(chosen==edit){
        ui->tagEdit->setFocus();
        ui->tagEdit->selectAll();
    }else if(chosen==remove){
        removeSelection();
    }
}

void SettingsDialog::pickColor()
{
    // Qt's own colour dialog, framed by a LiteWindow: on its own it is a light
    // window whose labels inherit this dialog's `color:white` rule (white on
    // white), and the native Windows one ignores every stylesheet.
    QString text=ui->colorEdit->text().trimmed();
    if(!ColorPickerWindow::pick(&text,this))
        return;
    ui->colorEdit->setText(text);
}

void SettingsDialog::pickIcon()
{
    const QString path=QFileDialog::getOpenFileName(
        this,QStringLiteral("Tag icon"),
        QCoreApplication::applicationDirPath()+QStringLiteral("/data/icons"),
        QStringLiteral("Images (*.png *.ico *.bmp *.jpg *.jpeg *.webp *.heic *.heif);;All files (*)"));
    if(path.isEmpty())
        return;
    // A file inside data/icons is stored by name: the config then survives moving
    // the whole installation.
    const QString iconDir=QDir(QCoreApplication::applicationDirPath()+QStringLiteral("/data/icons"))
                               .absolutePath();
    const QFileInfo info(path);
    const QString relative=QDir(iconDir).relativeFilePath(info.absoluteFilePath());
    ui->iconEdit->setText(relative.startsWith(QLatin1String(".."))
                              ?info.absoluteFilePath()
                              :relative);
}
