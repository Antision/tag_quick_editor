#include "picturepathpreview.h"

#include <QApplication>
#include <QDir>
#include <QLabel>
#include <QScreen>
#include <QVBoxLayout>

PicturePathPreview::PicturePathPreview(QWidget* parent)
    : LiteWidget(parent)
{
    setWindowTitle(QStringLiteral("Path"));
    setNoActivate(true);
    // A separate top-level window under the pointer: the Qt attribute only
    // covers Qt-internal delivery, the window flag makes Windows route clicks
    // through it as well.
    setAttribute(Qt::WA_TransparentForMouseEvents, true);
    setWindowFlag(Qt::WindowTransparentForInput, true);
    setWindowOpacity(0.88);
    setFocusPolicy(Qt::NoFocus);

    auto* content = new QWidget;
    auto* layout = new QVBoxLayout(content);
    layout->setContentsMargins(10, 7, 10, 7);
    m_label = new QLabel;
    m_label->setWordWrap(true);
    m_label->setFixedWidth(380);
    m_label->setTextInteractionFlags(Qt::NoTextInteraction);
    layout->addWidget(m_label);
    content->setStyleSheet(QStringLiteral(
        "QWidget{background:#161616;}"
        "QLabel{color:#d8d8d8;font-size:14px;}"));
    setContentWidget(content);

    // A tool window does not hide itself when the user switches away on Windows.
    connect(qApp, &QGuiApplication::applicationStateChanged, this,
            [this](Qt::ApplicationState state) {
                if (state != Qt::ApplicationActive)
                    hideNow();
            });
}

void PicturePathPreview::showPath(const QString& relativePath, const QPoint& anchor)
{
    m_label->setText(QDir::toNativeSeparators(relativePath));
    adjustSize();

    int x = anchor.x() + 8;
    int y = anchor.y() - height() / 2;
    QScreen* screen = QGuiApplication::screenAt(anchor);
    if (!screen)
        screen = QGuiApplication::primaryScreen();
    if (screen) {
        const QRect available = screen->availableGeometry();
        if (x + width() > available.right())
            x = available.right() - width();
        if (y + height() > available.bottom())
            y = available.bottom() - height();
        x = qMax(available.left(), x);
        y = qMax(available.top(), y);
    }
    move(x, y);
    show();
    raise();
}

void PicturePathPreview::hideNow()
{
    if (isVisible())
        hide();
}
