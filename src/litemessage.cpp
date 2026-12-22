#include "litemessage.h"

#include "litewindow.h"
#include "svgicon.h"
#include "tesignalwidget.h"     // applyLiteWindowStyle(LiteWindow*)

#include <QEventLoop>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

namespace {

int g_activePromptCount=0;

QString iconPath(LiteMessageIcon icon)
{
    switch (icon) {
    case LiteMessageIcon::Warning:  return QStringLiteral(":/icons/badge-exclamation-point.svg");
    case LiteMessageIcon::Error:    return QStringLiteral(":/icons/circle-x.svg");
    case LiteMessageIcon::Question: return QStringLiteral(":/icons/info.svg");
    case LiteMessageIcon::Info:
    default:                       return QStringLiteral(":/icons/info.svg");
    }
}

QColor iconColor(LiteMessageIcon icon)
{
    switch (icon) {
    case LiteMessageIcon::Warning: return QColor(0xff, 0xd2, 0x3f);
    case LiteMessageIcon::Error:   return QColor(0xff, 0x5d, 0x5d);
    case LiteMessageIcon::Question:return QColor(0x00, 0xd9, 0x6d);
    case LiteMessageIcon::Info:
    default:                       return QColor(0x7f, 0xc8, 0xff);
    }
}

} // namespace

int liteActivePromptCount()
{
    return g_activePromptCount;
}

int liteMessage(QWidget* owner, const QString& title, const QString& text,
                const QVector<QPair<QString, int>>& buttons,
                LiteMessageIcon icon, int defaultIndex)
{
    LiteWindow window(owner);
    window.setWindowTitle(title);
    window.setGeometryKey(QStringLiteral("liteMessage"));

    auto* content = new QWidget;
    content->setObjectName(QStringLiteral("liteMessageBody"));
    auto* root = new QVBoxLayout(content);
    root->setContentsMargins(16, 14, 16, 12);
    root->setSpacing(12);

    auto* body = new QHBoxLayout;
    body->setSpacing(14);
    auto* iconLabel = new QLabel;
    iconLabel->setFixedSize(42, 42);
    iconLabel->setPixmap(svgicon::icon(iconPath(icon), iconColor(icon), QSize(40, 40))
                             .pixmap(40, 40));
    iconLabel->setAlignment(Qt::AlignTop);
    body->addWidget(iconLabel, 0, Qt::AlignTop);
    auto* textLabel = new QLabel(text);
    textLabel->setWordWrap(true);
    textLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    body->addWidget(textLabel, 1);
    root->addLayout(body);

    auto* buttonRow = new QHBoxLayout;
    buttonRow->addStretch(1);
    int result = 0;
    QEventLoop loop;
    QObject::connect(&window, &LiteWindow::closed, &loop, &QEventLoop::quit);
    for (int i = 0; i < buttons.size(); ++i) {
        auto* button = new QPushButton(buttons[i].first);
        buttonRow->addWidget(button);
        if (i == defaultIndex) {
            button->setDefault(true);
            button->setFocus();
        }
        const int value = buttons[i].second;
        QObject::connect(button, &QPushButton::clicked, &window, [&, value] {
            result = value;
            loop.quit();
        });
    }
    root->addLayout(buttonRow);

    window.setContentWidget(content);
    applyLiteWindowStyle(&window);
    // Append after the base sheet (applyLiteWindowStyle replaces it).
    content->setStyleSheet(content->styleSheet() + QStringLiteral(
        "#liteMessageBody{background:#161616;}"
        "#liteMessageBody QLabel{color:#e8e8e8;font-size:13px;}"
        "#liteMessageBody QPushButton{color:white;border:1px solid #6045d6;"
        "background:#2d2050;padding:5px 18px;border-radius:3px;min-width:74px;}"
        "#liteMessageBody QPushButton:hover{background:#3d2b70;}"
        "#liteMessageBody QPushButton:default{border-color:#00d96d;}"));
    window.resize(520, window.sizeHint().height());
    window.show();
    // Above the window it blocks, and above it again after the owner's activation
    // has settled (see liteRaiseOnTop): the prompt was open and invisible, and the
    // X of the main window looked dead while its event loop waited here.
    liteRaiseOnTop(&window);
    {
        struct ActivePromptGuard {
            ActivePromptGuard() { ++g_activePromptCount; }
            ~ActivePromptGuard() { --g_activePromptCount; }
        } guard;
        loop.exec();
    }
    window.hide();
    return result;
}

void liteInfo(QWidget* owner, const QString& title, const QString& text)
{
    liteMessage(owner, title, text, {{QStringLiteral("OK"), 1}},
                LiteMessageIcon::Info);
}

void liteWarning(QWidget* owner, const QString& title, const QString& text)
{
    liteMessage(owner, title, text, {{QStringLiteral("OK"), 1}},
                LiteMessageIcon::Warning);
}

void liteError(QWidget* owner, const QString& title, const QString& text)
{
    liteMessage(owner, title, text, {{QStringLiteral("OK"), 1}},
                LiteMessageIcon::Error);
}

bool liteConfirm(QWidget* owner, const QString& title, const QString& text,
                 const QString& okText, const QString& cancelText,
                 LiteMessageIcon icon)
{
    return liteMessage(owner, title, text,
                       {{cancelText, 0}, {okText, 1}}, icon, 1)
           == 1;
}
