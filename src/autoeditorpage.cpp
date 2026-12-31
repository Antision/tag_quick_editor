#include "autoeditorpage.h"
#include "taglistview.h"
#include "teeditorcontrol.h"
#include "func.h"
#include "litewindow.h"
#include "svgicon.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QEventLoop>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonObject>
#include <QLabel>
#include <QPushButton>
#include <QShortcut>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>

#include <algorithm>

bool autoEditEnabled = true;
QVector<AutoEditRule> autoEditRules;

void loadAutoEditSettings(const QJsonObject& config)
{
    autoEditEnabled = config.value(QStringLiteral("autoEditEnabled")).toBool(true);
    autoEditRules.clear();
    for(const QJsonValue& value : config.value(QLatin1String(kAutoEditJsonKey)).toArray()){
        const QJsonObject item = value.toObject();
        AutoEditRule rule;
        rule.from = item.value(QStringLiteral("from")).toString().trimmed();
        rule.to = item.value(QStringLiteral("to")).toString().trimmed();
        rule.enabled = item.value(QStringLiteral("enabled")).toBool(true);
        if(!rule.from.isEmpty())
            autoEditRules.push_back(rule);
    }
}

void saveAutoEditSettings(QJsonObject& config)
{
    config.insert(QStringLiteral("autoEditEnabled"), autoEditEnabled);
    QJsonArray rules;
    for(const AutoEditRule& rule : autoEditRules){
        if(rule.from.trimmed().isEmpty())
            continue;
        QJsonObject item;
        item.insert(QStringLiteral("from"), rule.from.trimmed());
        if(!rule.to.trimmed().isEmpty())
            item.insert(QStringLiteral("to"), rule.to.trimmed());
        item.insert(QStringLiteral("enabled"), rule.enabled);
        rules.append(item);
    }
    config.insert(QLatin1String(kAutoEditJsonKey), rules);
}

namespace {

class AutoEditDialog : public LiteWindow
{
public:
    explicit AutoEditDialog(QWidget* parent)
        : LiteWindow(parent)
    {
        auto* panel = new QWidget(this);
        panel->setObjectName(QStringLiteral("autoEditContent"));
        setContentWidget(panel);
        setWindowTitle(QStringLiteral("Auto Convert / Delete"));
        setWindowModality(Qt::ApplicationModal);
        resize(560, 460);
        // Same dark shell as the decoration settings dialog.
        setStyleSheet(QStringLiteral(
            "QWidget#autoEditContent{background:transparent;}"
            "QLabel{color:white;background:transparent;}"
            "QCheckBox{color:white;background:transparent;}"
            "QTableWidget{background-color:rgb(24,24,24);color:white;"
            "gridline-color:#3a3a3a;border:1px solid #4c399e;"
            "alternate-background-color:rgb(31,31,31);selection-background-color:#1d5c36;"
            "selection-color:white;}"
            "QTableWidget::item:selected{background:#1d5c36;border:1px solid #2fe07f;color:white;}"
            "QHeaderView::section{background-color:rgb(40,40,40);color:white;"
            "border:none;border-right:1px solid #3a3a3a;padding:4px;}"
            "QPushButton{color:white;border:1px solid #4c399e;background:transparent;"
            "padding:4px 14px;border-radius:3px;}"
            "QPushButton:hover{background:rgba(177,100,255,60);}"
            "QPushButton#autoAdd, QPushButton#autoRemove{padding:0px;}"));

        auto* root = new QVBoxLayout(panel);
        root->setContentsMargins(12, 10, 12, 10);
        root->setSpacing(8);

        m_enable = new QCheckBox(QStringLiteral("Enabled when switching to a tag list"), panel);
        m_enable->setChecked(autoEditEnabled);
        root->addWidget(m_enable);

        auto* hint = new QLabel(QStringLiteral(
            "When a tag list is loaded, every enabled row whose \"Tag\" matches an\n"
            "exact tag replaces it with \"Replace with\". Leave the target empty to\n"
            "delete the tag. Rows are applied in order (top to bottom)."), panel);
        root->addWidget(hint);

        m_table = new QTableWidget(0, 2, panel);
        m_table->setHorizontalHeaderLabels({QStringLiteral("Tag"), QStringLiteral("Replace with (empty = delete)")});
        m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
        m_table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
        m_table->verticalHeader()->setVisible(false);
        m_table->setSelectionMode(QAbstractItemView::ExtendedSelection);
        m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
        root->addWidget(m_table, 1);

        auto* rowButtons = new QHBoxLayout;
        auto* addButton = new QPushButton(panel);
        addButton->setObjectName(QStringLiteral("autoAdd"));
        addButton->setIcon(svgicon::menuIcon(QStringLiteral(":/icons/plus.svg"), QSize(18, 18)));
        addButton->setIconSize(QSize(18, 18));
        addButton->setToolTip(QStringLiteral("Add rule"));
        addButton->setFixedSize(38, 38);
        auto* removeButton = new QPushButton(panel);
        removeButton->setObjectName(QStringLiteral("autoRemove"));
        removeButton->setIcon(svgicon::menuIcon(QStringLiteral(":/icons/minus.svg"), QSize(18, 18)));
        removeButton->setIconSize(QSize(18, 18));
        removeButton->setToolTip(QStringLiteral("Remove selected rules"));
        removeButton->setFixedSize(38, 38);
        rowButtons->addWidget(addButton);
        rowButtons->addWidget(removeButton);
        rowButtons->addStretch(1);
        root->addLayout(rowButtons);

        auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, panel);
        buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("OK"));
        buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("Cancel"));
        root->addWidget(buttons);

        for(const AutoEditRule& rule : autoEditRules)
            appendRow(rule.from, rule.to);
        if(m_table->rowCount() == 0)
            appendRow(QString(), QString());

        const auto addEmptyRow = [this] {
            appendRow(QString(), QString());
            const int row = m_table->rowCount() - 1;
            m_table->setCurrentCell(row, 0);
            if(QTableWidgetItem* item = m_table->item(row, 0))
                m_table->editItem(item);
        };
        QObject::connect(addButton, &QPushButton::clicked, this, addEmptyRow);
        // Ctrl+W: the same "new row" gesture as the tag lists and the decoration
        // dialog. WidgetShortcut so an open cell editor keeps its own Ctrl+W.
        auto* addShortcut = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_W), m_table);
        addShortcut->setContext(Qt::WidgetShortcut);
        QObject::connect(addShortcut, &QShortcut::activated, this, addEmptyRow);
        QObject::connect(removeButton, &QPushButton::clicked, this, [this] {
            QList<int> rows;
            for(const QModelIndex& index : m_table->selectionModel()->selectedRows())
                rows.append(index.row());
            std::sort(rows.begin(), rows.end(), std::greater<int>());
            for(int row : rows)
                if(row >= 0 && row < m_table->rowCount())
                    m_table->removeRow(row);
        });
        QObject::connect(buttons, &QDialogButtonBox::accepted, this, [this] {
            acceptDialog();
        });
        QObject::connect(buttons, &QDialogButtonBox::rejected, this, [this] {
            m_result = 0;
            close();
        });
    }

    int exec()
    {
        bool finished = false;
        QEventLoop loop;
        QObject::connect(this, &LiteWindow::closed, &loop, [&] {
            if(!finished){
                m_result = 0;
                finished = true;
            }
            loop.quit();
        });
        show();
        loop.exec();
        return m_result;
    }

private:
    void appendRow(const QString& from, const QString& to)
    {
        const int row = m_table->rowCount();
        m_table->insertRow(row);
        m_table->setItem(row, 0, new QTableWidgetItem(from));
        m_table->setItem(row, 1, new QTableWidgetItem(to));
    }

    void acceptDialog()
    {
        autoEditEnabled = m_enable->isChecked();
        QVector<AutoEditRule> next;
        for(int row = 0; row < m_table->rowCount(); ++row){
            const QString from = m_table->item(row, 0) ? m_table->item(row, 0)->text().trimmed() : QString();
            const QString to = m_table->item(row, 1) ? m_table->item(row, 1)->text().trimmed() : QString();
            if(from.isEmpty())
                continue;
            AutoEditRule rule;
            rule.from = from;
            rule.to = to;
            next.push_back(rule);
        }
        autoEditRules = next;
        save_config();
        m_result = 1;
        close();
    }

    QCheckBox* m_enable = nullptr;
    QTableWidget* m_table = nullptr;
    int m_result = 0;
};

void openAutoEditSettings(QWidget* parent)
{
    AutoEditDialog dialog(parent);
    dialog.exec();
}

/// Invisible control of the page; it applies the rules once the list is read.
class AutoEditControl : public EditorControl
{
public:
    bool filter(std::shared_ptr<teTag>) const override { return false; }
    void reset() override { clear(); }
    void clear() override { clearLinks(); }
    TagHandling read(std::shared_ptr<teTag>) override { return TagHandling::NotMine; }

    void listReadFinished(teTagList* list) override
    {
        apply(list);
    }

private:
    void apply(teTagList* list)
    {
        if(m_applying || !autoEditEnabled || !taglistwidget || !list || autoEditRules.isEmpty())
            return;
        m_applying = true;
        for(const AutoEditRule& rule : autoEditRules){
            if(!rule.enabled)
                continue;
            const QString from = rule.from.trimmed();
            if(from.isEmpty())
                continue;
            const QString to = rule.to.trimmed();
            const QVector<std::shared_ptr<teTag>> tags = list->getTags();
            for(const std::shared_ptr<teTag>& tag : tags){
                if(!tag || tag->retired || tag->type != teTag::tag)
                    continue;
                if(list->find(tag) < 0)
                    continue;
                const QString text = static_cast<QString>(*tag);
                if(text.compare(from, Qt::CaseInsensitive) != 0)
                    continue;
                if(to.isEmpty()){
                    taglistwidget->tagErase(tag);
                }else if(to.compare(text, Qt::CaseSensitive) != 0){
                    taglistwidget->tagEdit(tag, to);
                }
            }
        }
        m_applying = false;
    }

    bool m_applying = false;
};

} // namespace

AutoEditEditorPage::AutoEditEditorPage(TagListView* list, const QString& name)
    : teEditor_standard(list, name, QStringLiteral("autoedit"))
{
    addControl(new AutoEditControl);

    // Same compact title-button shell as the decoration and wiki pages.
    content->setVisible(false);
    content->setFixedHeight(0);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    editor_switch->setProperty("small", true);
    editor_switch->setFixedHeight(20);
    editor_switch->setCheckable(false);
    disconnect(editor_switch, &QPushButton::clicked, this, &teEditor_standard::onSwitchToggled);
    connect(editor_switch, &QPushButton::clicked, this, [this] {
        openAutoEditSettings(this);
    });
}
