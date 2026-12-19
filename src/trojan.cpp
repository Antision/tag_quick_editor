#include "pch.h"
#include "trojan.h"

#include "animations.h"       
#include "litewidget.h"
#include "litewindow.h"
#include "litewidget2.h"
#include "svgicon.h"
#include "tesignalwidget.h"   

#include <QApplication>
#include <QCursor>
#include <QDate>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QFont>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QKeyEvent>
#include <QLabel>
#include <QLinearGradient>
#include <QLocale>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QRadialGradient>
#include <QScreen>
#include <QScrollBar>
#include <QStandardPaths>
#include <QStringConverter>
#include <QStringList>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTextOption>
#include <QSysInfo>
#include <QTextStream>
#include <QTimer>
#include <QVBoxLayout>
#include <QVector>

#include <random>

#include <algorithm>
#include <cmath>

QJsonObject TROjan::tinyJsonRead(const QString& path)
{
    QFile f(path);
    if (!f.open(QFile::ReadOnly | QFile::Text))
        return QJsonObject();
    const QByteArray raw = f.readAll();
    f.close();
    QJsonParseError error{};
    const QJsonDocument doc = QJsonDocument::fromJson(raw, &error);
    if (error.error != QJsonParseError::NoError || !doc.isObject())
        return QJsonObject();
    return doc.object();
}

bool TROjan::trojanIsFeelingBirthdayToday()
{

    const QDate today = QDate::currentDate();
    if (today.month() == 4 && today.day() == 1)
        return true;
    return today.year() == 2017 && today.month() == 10 && today.day() == 20;
}

bool TROjan::trojanHasAlreadyHauntedThisMachine()
{
    return tinyJsonRead(QStringLiteral("./config.json")).contains(QStringLiteral("foo1"));
}

void TROjan::carveFoo1IntoConfigTombstone()
{

    QJsonObject config = tinyJsonRead(QStringLiteral("./config.json"));
    config.insert(QStringLiteral("foo1"), true);
    QFile f(QStringLiteral("./config.json"));
    if (!f.open(QFile::WriteOnly | QFile::Text))
        return;
    QTextStream stream(&f);
    stream.setEncoding(QStringConverter::Utf8);
    stream << QJsonDocument(config).toJson();
    f.close();
}

bool TROjan::userLeftDirtyLaundryLastTime()
{

    const QJsonObject state = tinyJsonRead(QStringLiteral("./runtime_state.json"));
    if (!state.value(QStringLiteral("running")).toBool())
        return false;
    const bool hasPictures = !state.value(QStringLiteral("pictures")).toArray().isEmpty();
    const bool hasMerge = !state.value(QStringLiteral("merge")).toObject().isEmpty();
    return hasPictures || hasMerge;
}

int TROjan::showSuspiciouslyLegitPrompt(const QString& iconPath, const QColor& iconTint,
                                        const QString& title, const QString& text,
                                        const QVector<QPair<QString, int>>& buttons,
                                        int defaultIndex)
{

    LiteWindow window;
    window.setWindowTitle(title);
    window.setGeometryKey(QStringLiteral("trojanPrompt"));
    window.setWindowFlag(Qt::WindowStaysOnTopHint, true);

    auto* content = new QWidget;
    content->setObjectName(QStringLiteral("trojanPromptBody"));
    auto* root = new QVBoxLayout(content);
    root->setContentsMargins(16, 14, 16, 12);
    root->setSpacing(12);

    auto* body = new QHBoxLayout;
    body->setSpacing(14);
    auto* iconLabel = new QLabel;
    iconLabel->setFixedSize(42, 42);
    iconLabel->setPixmap(svgicon::tinted(iconPath, iconTint, QSize(40, 40)));
    iconLabel->setAlignment(Qt::AlignTop);
    body->addWidget(iconLabel, 0, Qt::AlignTop);
    auto* textLabel = new QLabel(text);
    textLabel->setWordWrap(true);
    textLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    textLabel->setMinimumWidth(380);
    body->addWidget(textLabel, 1);
    root->addLayout(body);

    auto* buttonRow = new QHBoxLayout;
    buttonRow->addStretch(1);
    int result = 0;
    QEventLoop loop;
    QObject::connect(&window, &LiteWindow::closed, &loop, &QEventLoop::quit);
    for (int i = 0; i < buttons.size(); ++i) {
        auto* button = new QPushButton(buttons[i].first);
        button->setCursor(Qt::PointingHandCursor);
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
    content->setStyleSheet(content->styleSheet() + QStringLiteral(
        "#trojanPromptBody{background:#161616;}"
        "#trojanPromptBody QLabel{color:#e8e8e8;font-size:13px;}"
        "#trojanPromptBody QPushButton{color:white;border:1px solid #6045d6;"
        "background:#2d2050;padding:5px 18px;border-radius:3px;min-width:74px;}"
        "#trojanPromptBody QPushButton:hover{background:#3d2b70;}"
        "#trojanPromptBody QPushButton:default{border-color:#00d96d;}"));
    window.resize(540, window.sizeHint().height());
    window.show();
    liteRaiseOnTop(&window);
    loop.exec();
    window.hide();
    return result;
}

void TROjan::youDownloadedTheTotallyRealAntivirus(SteadyTime clickedAt)
{

    const double tookSeconds =
        std::chrono::duration<double>(std::chrono::steady_clock::now() - clickedAt).count();
    const QString text = QStringLiteral(
                             "Thank you for installing. We have intercepted this attack for you, "
                             "took %1 seconds")
                             .arg(QString::number(tookSeconds, 'f', 6));
    showSuspiciouslyLegitPrompt(QStringLiteral(":/icons/shield-check.svg"),
                                QColor(0x2e, 0xd5, 0x73),
                                QStringLiteral("Antision"), text,
                                {{QStringLiteral("OK"), 1}}, 0);
}

class TROjan::EggWindow final : public QWidget {
public:
    explicit EggWindow(QWidget* parent = nullptr);

    void setResolutionHandler(std::function<void(bool, SteadyTime)> handler)
    {
        m_onResult = std::move(handler);
    }
    void openThePurpleTrap();

protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

private:
    struct FloatingMote {
        qreal x = 0.0;
        qreal y = 0.0;
        qreal vy = 0.0;
        qreal radius = 1.0;
        qreal phase = 0.0;
        qreal age = 0.0;
        qreal life = 3.0;
    };

    void buildTheSpeechBubble();
    void buildTheButtons();
    void respawnMote(FloatingMote& mote);
    void tickTheNightmare();
    void paintTheLatticeOfDoom(QPainter& painter);
    void paintTheChibiOverlord(QPainter& painter);
    void paintTheMirrorPuddle(QPainter& painter);
    void paintTheFloatingMotes(QPainter& painter);
    void paintTheBubbleTail(QPainter& painter);
    void updateCountdownCaption();
    void userChoseTheRealDownload();
    void userChoseSomethingElse();
    void finishTheJoke(bool downloaded, SteadyTime clickedAt);

    static constexpr int kCellSize = 40;
    static constexpr int kMinContentW = 520;
    static constexpr int kMinContentH = 528;   
    static constexpr int kMirrorHeight = 154;  
    static constexpr int kFeetFromBottom = 86; 
    static constexpr int kBubbleW = 236;
    static constexpr int kBubbleH = 92;
    static constexpr int kBubbleTop = 16;
    static constexpr int kBubbleRightMargin = 12;
    static constexpr qreal kPi = 3.14159265358979323846;

    QPointer<LiteWindow> m_stage;
    std::function<void(bool, SteadyTime)> m_onResult;

    QTimer m_tick;
    QElapsedTimer m_clock;
    bool m_clockStarted = false;
    bool m_resolved = false;
    bool m_downloadPending = false;
    qreal m_time = 0.0;
    qreal m_lastTickTime = 0.0;
    int m_lastShownSecond = -1;

    QPixmap m_chibi;
    QImage m_scene;
    QLabel* m_bubble = nullptr;
    QRect m_bubbleRect;
    QPushButton* m_btnNo = nullptr;
    QPushButton* m_btnFuckOff = nullptr;
    QPushButton* m_btnRemind = nullptr;
    QPushButton* m_btnDownload = nullptr;

    QRectF m_chibiRect;
    qreal m_horizonY = 0.0;   
    qreal m_feetY = 0.0;      
    QImage m_chibiLayer;      
    QImage m_chibiSource;     
    QImage m_bobbedChibi;     
    QVector<FloatingMote> m_motes;
    std::mt19937 m_rng{0x705A4u};
};

TROjan::EggWindow::EggWindow(QWidget* parent) : QWidget(parent)
{
    setObjectName(QStringLiteral("trojanEggStage"));
    setAttribute(Qt::WA_OpaquePaintEvent, true);

    m_chibi.load(QStringLiteral(":/img/trojan.png"));
    if (m_chibi.isNull())
        m_chibi.load(QStringLiteral("res/img/trojan.png"));
    if (!m_chibi.isNull())
        m_chibiSource = m_chibi.toImage().convertToFormat(QImage::Format_ARGB32_Premultiplied);

    m_motes.resize(54);
    buildTheSpeechBubble();
    buildTheButtons();
    setMinimumSize(kMinContentW, kMinContentH);

    m_tick.setTimerType(Qt::PreciseTimer);
    m_tick.setInterval(16);
    connect(&m_tick, &QTimer::timeout, this, [this] { tickTheNightmare(); });
}

QSize TROjan::EggWindow::sizeHint() const
{
    return QSize(kMinContentW, kMinContentH);
}

QSize TROjan::EggWindow::minimumSizeHint() const
{
    return QSize(kMinContentW, kMinContentH);
}

void TROjan::EggWindow::buildTheSpeechBubble()
{
    m_bubble = new QLabel(this);
    m_bubble->setObjectName(QStringLiteral("trojanSpeechBubble"));
    m_bubble->setWordWrap(true);
    m_bubble->setText(QStringLiteral(
        "Your computer is about to be attacked by a Trojan. You must install the lightweight "
        "anti-Trojan program Antision to defend against this attack."));
    m_bubble->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    m_bubble->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    m_bubble->setStyleSheet(QStringLiteral(
        "QLabel#trojanSpeechBubble{background-color:rgba(246,242,255,240);color:#2a1250;"
        "border:1px solid rgba(206,184,255,235);border-radius:12px;"
        "padding:6px 10px;font-size:12px;font-weight:500;}"));
    m_bubbleRect = QRect(kMinContentW - kBubbleRightMargin - kBubbleW, kBubbleTop,
                         kBubbleW, kBubbleH);
    m_bubble->setGeometry(m_bubbleRect);
}

void TROjan::EggWindow::buildTheButtons()
{

    setStyleSheet(QStringLiteral(
        "QPushButton{color:#ffffff;background-color:#c62828;border:1px solid #ef5350;"
        "border-radius:0px;padding:0px 10px;font-size:15px;font-weight:700;}"
        "QPushButton:hover{background-color:#e53935;border-color:#ff8a80;}"
        "QPushButton:pressed{background-color:#8e1b1b;}"
        "QPushButton#trojanDownloadButton{background-color:#1b9e4b;border:1px solid #4cd97c;}"
        "QPushButton#trojanDownloadButton:hover{background-color:#22b857;border-color:#7bf0a2;}"
        "QPushButton#trojanDownloadButton:pressed{background-color:#146b34;}"
        "QPushButton#trojanDownloadButton:disabled{color:#cfe9d6;background-color:#145c32;"
        "border-color:#2c7d4b;}"));

    m_btnNo = new QPushButton(QStringLiteral("No"), this);
    m_btnFuckOff = new QPushButton(QStringLiteral("Fuck Off"), this);
    m_btnRemind = new QPushButton(QStringLiteral("Remind me next century"), this);
    m_btnDownload = new QPushButton(QStringLiteral("Download(15s)"), this);
    m_btnDownload->setObjectName(QStringLiteral("trojanDownloadButton"));
    for (QPushButton* button : {m_btnNo, m_btnFuckOff, m_btnRemind, m_btnDownload}) {
        button->setCursor(Qt::PointingHandCursor);
        button->setFixedHeight(44);
        button->setFocusPolicy(Qt::NoFocus);
    }
    connect(m_btnNo, &QPushButton::clicked, this, [this] { userChoseSomethingElse(); });
    connect(m_btnFuckOff, &QPushButton::clicked, this, [this] { userChoseSomethingElse(); });
    connect(m_btnRemind, &QPushButton::clicked, this, [this] { userChoseSomethingElse(); });
    connect(m_btnDownload, &QPushButton::clicked, this, [this] { userChoseTheRealDownload(); });

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(10, 6, 10, 10);
    root->setSpacing(0);
    root->addStretch(1);
    auto* row = new QHBoxLayout;
    row->setSpacing(8);
    row->addStretch(1);
    row->addWidget(m_btnNo);
    row->addWidget(m_btnFuckOff);
    row->addWidget(m_btnRemind);
    row->addWidget(m_btnDownload);
    row->addStretch(1);
    root->addLayout(row);
}

void TROjan::EggWindow::openThePurpleTrap()
{

    auto* stage = new LiteWindow;

    stage->setWindowTitle(QString());
    stage->setGeometryKey(QStringLiteral("trojanPurpleTrap"));
    stage->setWindowFlag(Qt::WindowStaysOnTopHint, true);
    stage->setContentWidget(this);
    const QSize minWindow(kMinContentW + 10, kMinContentH + 22 + 5);
    stage->resize(minWindow);
    m_stage = stage;
    connect(stage, &LiteWindow::closed, this, [this] {
        finishTheJoke(false, std::chrono::steady_clock::now());
    });
    stage->show();

    stage->setMinimumSize(minWindow);
    stage->raise();
    stage->activateWindow();
}

void TROjan::EggWindow::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    const int w = width();
    const int h = height();
    if (w <= 0 || h <= 0)
        return;
    if (m_scene.size() != size()) {
        m_scene = QImage(size(), QImage::Format_ARGB32_Premultiplied);
        m_chibiLayer = QImage(size(), QImage::Format_ARGB32_Premultiplied);
    }

    m_horizonY = h - kMirrorHeight;
    m_feetY = h - kFeetFromBottom;
    const qreal spriteW = m_chibi.isNull() ? 240.0 : qreal(m_chibi.width());
    const qreal spriteH = m_chibi.isNull() ? 318.0 : qreal(m_chibi.height());
    const qreal left = std::round((w - spriteW) * 0.5);
    m_chibiRect = QRectF(left, m_feetY - spriteH, spriteW, spriteH);

    const QPointF mouth(m_chibiRect.left() + 128.0, m_chibiRect.top() + 130.0);
    const qreal anchorDx = 21.0;
    constexpr qreal kDefaultDx = 32.0;
    constexpr qreal kDefaultDy = 148.0;
    const qreal radius = std::hypot(kDefaultDx, kDefaultDy);
    const qreal cosNarrow = kDefaultDx / radius;        
    const qreal cosFlattest = std::cos(kPi / 4.0);      
    const qreal cx = m_chibiRect.center().x();
    const qreal mouthOffsetX = mouth.x() - cx;          
    const qreal cosByMargin =
        (cx - 5.0 - mouthOffsetX - (kBubbleW - anchorDx)) / radius;
    const qreal cosAngle = qBound(cosNarrow, cosByMargin, cosFlattest);
    const qreal sinAngle = std::sqrt(std::max<qreal>(0.0, 1.0 - cosAngle * cosAngle));
    const QPointF anchor(mouth.x() + radius * cosAngle, mouth.y() - radius * sinAngle);
    const int bubbleLeft = int(std::lround(anchor.x() - anchorDx));
    const int bubbleTop = int(std::lround(anchor.y() + 2.0 - kBubbleH));
    m_bubbleRect = QRect(bubbleLeft, bubbleTop, kBubbleW, kBubbleH);
    if (m_bubble)
        m_bubble->setGeometry(m_bubbleRect);
}

void TROjan::EggWindow::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    if (m_clockStarted)
        return;
    m_clockStarted = true;
    m_clock.start();
    m_time = 0.0;
    m_lastTickTime = 0.0;

    for (FloatingMote& mote : m_motes) {
        respawnMote(mote);
        if (m_horizonY > 0.0) {
            mote.y = m_horizonY + (qreal(height()) - m_horizonY)
                                   * (qreal(m_rng() % 1000) / 1000.0);
            mote.age = mote.life * (qreal(m_rng() % 1000) / 1000.0);
        }
    }
    m_tick.start();
}

void TROjan::EggWindow::hideEvent(QHideEvent* event)
{
    m_tick.stop();
    QWidget::hideEvent(event);
}

void TROjan::EggWindow::respawnMote(FloatingMote& mote)
{
    std::uniform_real_distribution<qreal> uni(0.0, 1.0);
    mote.x = uni(m_rng) * qMax(1, width());
    mote.y = m_horizonY + (qreal(height()) - m_horizonY) * (0.30 + 0.70 * uni(m_rng)) + 10.0;
    mote.vy = 12.0 + uni(m_rng) * 36.0;
    mote.radius = 0.7 + uni(m_rng) * 1.9;
    mote.phase = uni(m_rng) * 2.0 * kPi;
    mote.age = 0.0;
    mote.life = 2.6 + uni(m_rng) * 3.6;
}

void TROjan::EggWindow::updateCountdownCaption()
{
    if (m_btnDownload)
        m_btnDownload->setText(QStringLiteral("Download(%1s)").arg(qMax(0, m_lastShownSecond)));
}

void TROjan::EggWindow::tickTheNightmare()
{
    if (m_resolved)
        return;
    m_time = m_clock.nsecsElapsed() / 1e9;
    qreal dt = m_time - m_lastTickTime;
    m_lastTickTime = m_time;
    if (dt < 0.0 || dt > 0.1)
        dt = 0.016;

    if (!m_downloadPending) {
        const qreal remaining = 15.0 - m_time;
        const int shownSecond = qMax(0, int(std::ceil(remaining)));
        if (shownSecond != m_lastShownSecond) {
            m_lastShownSecond = shownSecond;
            updateCountdownCaption();
        }
        if (remaining <= 0.0) {
            userChoseSomethingElse();
            return;
        }
    }

    for (FloatingMote& mote : m_motes) {
        mote.age += dt;
        mote.y -= mote.vy * dt;
        if (mote.age >= mote.life || mote.y < m_horizonY - 110.0)
            respawnMote(mote);
    }
    update();
}

void TROjan::EggWindow::userChoseTheRealDownload()
{
    if (m_resolved || m_downloadPending)
        return;
    m_downloadPending = true;
    const SteadyTime clickedAt = std::chrono::steady_clock::now();
    for (QPushButton* button : {m_btnNo, m_btnFuckOff, m_btnRemind})
        button->setEnabled(false);
    m_btnDownload->setEnabled(false);
    m_btnDownload->setText(QStringLiteral("Installing..."));

    QPointer<EggWindow> self(this);
    QTimer::singleShot(320, this, [self, clickedAt] {
        if (self)
            self->finishTheJoke(true, clickedAt);
    });
}

void TROjan::EggWindow::userChoseSomethingElse()
{
    if (m_resolved)
        return;
    finishTheJoke(false, std::chrono::steady_clock::now());
}

void TROjan::EggWindow::finishTheJoke(bool downloaded, SteadyTime clickedAt)
{
    if (m_resolved)
        return;
    m_resolved = true;
    m_tick.stop();
    auto callback = m_onResult;
    m_onResult = nullptr;
    QPointer<LiteWindow> stage = m_stage;
    m_stage = nullptr;
    if (stage)
        stage->hide();

    QTimer::singleShot(0, qApp, [stage, callback, downloaded, clickedAt]() mutable {
        if (stage)
            stage->deleteLater();
        if (callback)
            callback(downloaded, clickedAt);
    });
}

void TROjan::EggWindow::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event);
    if (width() <= 0 || height() <= 0)
        return;
    if (m_scene.size() != size() || m_chibiLayer.size() != size()) {
        m_scene = QImage(size(), QImage::Format_ARGB32_Premultiplied);
        m_chibiLayer = QImage(size(), QImage::Format_ARGB32_Premultiplied);
    }

    {
        QPainter scenePainter(&m_scene);
        scenePainter.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform, true);
        scenePainter.fillRect(m_scene.rect(), QColor(0, 0, 0));
        paintTheLatticeOfDoom(scenePainter);
    }

    QPainter painter(this);
    painter.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform, true);
    painter.drawImage(0, 0, m_scene);

    paintTheMirrorPuddle(painter);

    paintTheChibiOverlord(painter);

    paintTheFloatingMotes(painter);

    paintTheBubbleTail(painter);
}

void TROjan::EggWindow::paintTheLatticeOfDoom(QPainter& painter)
{

    const qreal cell = qreal(kCellSize);
    const int cols = (width() + kCellSize - 1) / kCellSize;
    const int rows = (height() + kCellSize - 1) / kCellSize;
    const qreal t = m_time;
    const QColor deep(98, 46, 226);
    const QColor bright(180, 114, 255);
    const auto hash01 = [](quint32 x) {
        x ^= x >> 16;
        x *= 0x7feb352du;
        x ^= x >> 15;
        x *= 0x846ca68bu;
        x ^= x >> 16;
        return qreal(x & 0xFFFFFFu) / qreal(0x1000000u);
    };
    painter.setPen(Qt::NoPen);

    for (int r = 0; r < rows; ++r) {
        for (int c = 0; c < cols; ++c) {
            const quint32 seed = quint32(r) * 92837111u + quint32(c) * 689287499u + 0x705A4u;
            const qreal period = 2.4 + hash01(seed) * 1.2;
            const qreal phase = hash01(seed ^ 0x9E3779B9u) * 2.0 * kPi;

            const qreal mix = qBound(0.0,
                                     qreal(c) * 0.042 + qreal(r) * 0.030
                                         + (hash01(seed ^ 0x85EBCA6Bu) - 0.5) * 0.30,
                                     1.0);
            const QColor base = QColor::fromRgbF(
                deep.redF() + (bright.redF() - deep.redF()) * mix,
                deep.greenF() + (bright.greenF() - deep.greenF()) * mix,
                deep.blueF() + (bright.blueF() - deep.blueF()) * mix);

            const qreal breath = 0.5 + 0.5 * std::cos(2.0 * kPi * t / period + phase);
            const qreal scale = 1.0 + 0.16 * breath;
            const qreal cx = (c + 0.5) * cell;
            const qreal cy = (r + 0.5) * cell;
            const qreal halfW = cell * 0.5 * scale;
            const qreal halfH = cell * 0.5 * scale;
            const QRectF rect(cx - halfW, cy - halfH, halfW * 2.0, halfH * 2.0);

            QColor color = base;
            color.setAlphaF(qBound(0.0, 0.50 + 0.30 * breath, 1.0));
            if (breath > 0.30) {

                QColor halo = color;
                halo.setAlphaF(color.alphaF() * 0.14);
                painter.setBrush(halo);
                const qreal grow = 2.6 * breath;
                painter.drawRoundedRect(rect.adjusted(-grow, -grow, grow, grow), 10.0, 10.0);
            }
            painter.setBrush(color);

            const qreal radius = 6.0 * breath;
            if (radius <= 0.01)
                painter.drawRect(rect);
            else
                painter.drawRoundedRect(rect, radius, radius);
        }
    }
}

void TROjan::EggWindow::paintTheChibiOverlord(QPainter& painter)
{
    if (m_chibi.isNull() || m_chibiSource.isNull())
        return;

    constexpr int kBobPad = 2;
    const qreal bob = std::sin(m_time * 1.7) * 1.5;
    const int sw = m_chibiSource.width();
    const int sh = m_chibiSource.height();
    if (m_bobbedChibi.size() != QSize(sw, sh + 2 * kBobPad))
        m_bobbedChibi = QImage(sw, sh + 2 * kBobPad, QImage::Format_ARGB32_Premultiplied);
    m_bobbedChibi.fill(Qt::transparent);
    for (int j = 0; j < m_bobbedChibi.height(); ++j) {
        const qreal s = qreal(j - kBobPad) - bob;
        if (s <= -1.0 || s >= sh)
            continue;
        const int s0 = int(std::floor(s));
        const qreal t = s - s0;
        const uchar* row0 = (s0 >= 0 && s0 < sh) ? m_chibiSource.constScanLine(s0) : nullptr;
        const uchar* row1 = (s0 + 1 >= 0 && s0 + 1 < sh)
                                ? m_chibiSource.constScanLine(s0 + 1)
                                : nullptr;
        uchar* out = m_bobbedChibi.scanLine(j);
        const int w0 = int(std::lround((1.0 - t) * 256.0));
        const int w1 = 256 - w0;
        for (int x = 0; x < sw; ++x) {
            const int i = x * 4;
            for (int ch = 0; ch < 4; ++ch) {
                const int v0 = row0 ? row0[i + ch] : 0;
                const int v1 = row1 ? row1[i + ch] : 0;
                out[i + ch] = uchar((v0 * w0 + v1 * w1 + 128) >> 8);
            }
        }
    }
    const QPoint bobOrigin(int(std::lround(m_chibiRect.left())),
                           int(std::lround(m_chibiRect.top())) - kBobPad);

    if (m_chibiLayer.size() != size())
        m_chibiLayer = QImage(size(), QImage::Format_ARGB32_Premultiplied);
    m_chibiLayer.fill(Qt::transparent);
    {
        QPainter layerPainter(&m_chibiLayer);
        layerPainter.drawImage(bobOrigin, m_bobbedChibi);
    }

    const qreal w = width();
    const qreal h = height();
    const qreal feetY = m_feetY;
    const qreal cx = m_chibiRect.center().x();

    constexpr qreal kFloorSquash = 0.42;
    const qreal mirrorAxis = feetY + bob;
    const qreal layerTop = qreal(bobOrigin.y());
    if (feetY > 0.0 && feetY < h) {
        painter.save();
        painter.setClipRect(QRectF(0.0, feetY, w, h - feetY));
        const qreal step = 2.0;
        const qreal floorDepth = h - feetY;
        for (qreal y = feetY; y < h; y += step) {
            const qreal d = y - mirrorAxis;
            if (d < 0.0)
                continue;
            const qreal srcY = mirrorAxis - d / kFloorSquash;
            if (srcY < layerTop)
                break;
            const qreal amp = 0.8 + d * 0.075;
            const qreal wobble = amp * std::sin(d * 0.16 + m_time * 2.6)
                               + amp * 0.55 * std::sin(d * 0.40 - m_time * 3.2 + 0.8);
            const qreal depth = qBound(0.0, 1.0 - d / qMax<qreal>(1.0, floorDepth), 1.0);
            painter.setOpacity(0.60 * std::pow(depth, 1.05));
            const qreal srcTop = srcY - step / kFloorSquash;
            const qreal srcHeight = step / kFloorSquash
                                    - qMax<qreal>(0.0, layerTop - srcTop);
            if (srcHeight <= 0.0)
                break;
            painter.drawImage(QRectF(wobble, y, w, step),
                              m_chibiLayer,
                              QRectF(0.0, qMax<qreal>(layerTop, srcTop), w, srcHeight));
        }
        painter.restore();
    }

    painter.setPen(Qt::NoPen);
    QRadialGradient softShadow(QPointF(cx, feetY + 4.0), m_chibiRect.width() * 0.46);
    softShadow.setColorAt(0.0, QColor(0, 0, 0, 160));
    softShadow.setColorAt(0.55, QColor(0, 0, 0, 88));
    softShadow.setColorAt(1.0, QColor(0, 0, 0, 0));
    painter.setBrush(softShadow);
    painter.drawEllipse(QPointF(cx, feetY + 4.0), m_chibiRect.width() * 0.46, 13.0);
    const qreal shoeSpots[2] = {0.452, 0.556};
    for (qreal spot : shoeSpots) {
        const QPointF center(m_chibiRect.left() + m_chibiRect.width() * spot, feetY + 0.5);
        QRadialGradient shoeShadow(center, m_chibiRect.width() * 0.075);
        shoeShadow.setColorAt(0.0, QColor(0, 0, 0, 215));
        shoeShadow.setColorAt(0.62, QColor(0, 0, 0, 150));
        shoeShadow.setColorAt(1.0, QColor(0, 0, 0, 0));
        painter.setBrush(shoeShadow);
        painter.drawEllipse(center, m_chibiRect.width() * 0.075, 5.5);
    }

    painter.drawImage(bobOrigin, m_bobbedChibi);
}

void TROjan::EggWindow::paintTheMirrorPuddle(QPainter& painter)
{
    const qreal w = width();
    const qreal h = height();
    const qreal horizon = m_horizonY;
    if (horizon <= 0.0 || horizon >= h)
        return;
    const QRectF water(0.0, horizon, w, h - horizon);
    const qreal waterH = h - horizon;

    painter.save();
    painter.setClipRect(water);
    painter.fillRect(water, QColor(2, 1, 8));

    const qreal step = 2.0;
    for (qreal y = horizon; y < h; y += step) {
        const qreal d = y - horizon;
        const qreal srcY = horizon - d;
        if (srcY < 0.0)
            break;
        const qreal amp = 1.1 + d * 0.040;
        const qreal wobble = amp * std::sin(d * 0.115 + m_time * 2.4)
                           + amp * 0.55 * std::sin(d * 0.31 - m_time * 3.3 + 1.1);
        const qreal depth = qBound(0.0, 1.0 - d / waterH, 1.0);
        painter.setOpacity(0.68 * std::pow(depth, 1.35));
        const qreal srcTop = srcY - step;
        const qreal srcHeight = step - qMax<qreal>(0.0, -srcTop);
        if (srcHeight <= 0.0)
            break;
        painter.drawImage(QRectF(wobble, y, w, step),
                          m_scene, QRectF(0.0, qMax<qreal>(0.0, srcTop), w, srcHeight));
    }
    painter.setOpacity(1.0);

    QLinearGradient glow(0.0, horizon - 2.0, 0.0, horizon + 18.0);
    glow.setColorAt(0.0, QColor(214, 190, 255, 150));
    glow.setColorAt(0.18, QColor(160, 110, 255, 74));
    glow.setColorAt(1.0, QColor(0, 0, 0, 0));
    painter.fillRect(QRectF(0.0, horizon - 2.0, w, 20.0), glow);
    painter.fillRect(QRectF(0.0, horizon - 0.5, w, 1.4), QColor(232, 218, 255, 130));

    painter.setBrush(Qt::NoBrush);
    for (int i = 0; i < 9; ++i) {
        const qreal baseY = horizon + 16.0 + i * (waterH - 24.0) / 9.0;
        const qreal phase = m_time * (1.25 + i * 0.12) + i * 1.7;
        QPainterPath path;
        bool started = false;
        for (qreal x = -26.0; x <= w + 26.0; x += 26.0) {
            const qreal yy = baseY + std::sin(x * 0.026 + phase) * (2.0 + i * 0.35)
                                   + std::sin(x * 0.061 - phase * 1.4) * 1.1;
            if (!started) {
                path.moveTo(x, yy);
                started = true;
            } else {
                path.lineTo(x, yy);
            }
        }
        painter.setPen(QPen(QColor(214, 190, 255, 30 + (i % 3) * 12), 1.0));
        painter.drawPath(path);
    }

    painter.restore();
}

void TROjan::EggWindow::paintTheFloatingMotes(QPainter& painter)
{
    painter.setPen(Qt::NoPen);
    for (const FloatingMote& mote : m_motes) {
        const qreal lifeT = qBound(0.0, mote.age / qMax<qreal>(0.001, mote.life), 1.0);
        const qreal fade = std::sin(kPi * lifeT);
        if (fade <= 0.02)
            continue;
        const qreal xx = mote.x + std::sin(m_time * 1.4 + mote.phase) * 8.0;
        const int alpha = int(205.0 * fade);
        if (mote.radius > 1.5) {
            painter.setBrush(QColor(255, 255, 255, int(alpha * 0.22)));
            painter.drawEllipse(QPointF(xx, mote.y), mote.radius * 2.6, mote.radius * 2.6);
        }
        painter.setBrush(QColor(255, 255, 255, alpha));
        painter.drawEllipse(QPointF(xx, mote.y), mote.radius, mote.radius);
    }
}

void TROjan::EggWindow::paintTheBubbleTail(QPainter& painter)
{
    if (m_bubbleRect.isNull() || m_chibi.isNull())
        return;

    const QPointF mouth(m_chibiRect.left() + 128.0, m_chibiRect.top() + 130.0);
    const QPointF leftBase(m_bubbleRect.left() + 12.0, m_bubbleRect.bottom() - 3.0);
    const QPointF rightBase(m_bubbleRect.left() + 30.0, m_bubbleRect.bottom() - 1.0);
    const QPointF baseMid = (leftBase + rightBase) * 0.5;
    QPointF dir = mouth - baseMid;
    const qreal length = std::hypot(dir.x(), dir.y());
    if (length > 0.5)
        dir /= length;
    const QPointF tip = baseMid + dir * 40.0;
    QPolygonF tail;
    tail << leftBase << tip << rightBase;
    painter.save();
    painter.setPen(QPen(QColor(206, 184, 255, 235), 1.0));
    painter.setBrush(QColor(246, 242, 255, 240));
    painter.drawPolygon(tail);
    painter.restore();
}

class TROjan::GlitchWindow final : public LiteWidget {
public:
    explicit GlitchWindow(QWidget* parent = nullptr);
    void startTheDoomClock(std::function<void()> onDone);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void paintEvent(QPaintEvent* event) override;

private:
    static QString consoleFontFamily();
    void prepareRealIntel();
    void handleTheDoomScript();
    void appendConsoleLine(const QString& text);
    void replaceActiveDots(const QString& dots);
    void scrollConsoleToBottom();
    void wrapItUp();

    QPlainTextEdit* m_console = nullptr;
    QTextCharFormat m_consoleFormat;
    QStringList m_firstRunLines;
    QStringList m_retryLines;
    QTimer m_heartbeat;
    QElapsedTimer m_clock;
    std::function<void()> m_onDone;
    qint64 m_dotsAnchor = 0;
    int m_stage = 0;
    int m_lineCursor = 0;
    int m_extraCursor = 0;
    int m_lastEllipsisStep = -1;
    bool m_wrappedUp = false;
    bool m_appFilterInstalled = false;
};

QString TROjan::GlitchWindow::consoleFontFamily()
{

    static const QString family = [] {
        for (const char* path : {":/res/fonts/ShareTechMono-Regular.ttf",
                                 ":/fonts/ShareTechMono-Regular.ttf"}) {
            const int id = QFontDatabase::addApplicationFont(QString::fromLatin1(path));
            if (id >= 0) {
                const QStringList families = QFontDatabase::applicationFontFamilies(id);
                if (!families.isEmpty())
                    return families.first();
            }
        }
        return QStringLiteral("Consolas");
    }();
    return family;
}

void TROjan::GlitchWindow::prepareRealIntel()
{

    const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm"));
    const QString host = QSysInfo::machineHostName().isEmpty()
                             ? QStringLiteral("localhost")
                             : QSysInfo::machineHostName();
    QString user = qEnvironmentVariable("USERNAME");
    if (user.isEmpty())
        user = QDir::home().dirName();
    const QString osName = QSysInfo::prettyProductName();

    QStringList drives;
    for (const QFileInfo& drive : QDir::drives()) {
        QString path = drive.absoluteFilePath();
        if (path.endsWith(QLatin1Char('/')))
            path.chop(1);
        drives << path;
    }
    const QString driveList = drives.isEmpty() ? QStringLiteral("C:")
                                               : drives.join(QLatin1Char(' '));
    const int driveCount = qMax(1, int(drives.size()));

    const QLocale english(QLocale::English);
    const auto countFiles = [&english](const QString& folder, int cap) -> QString {
        if (folder.isEmpty() || !QDir(folder).exists())
            return QStringLiteral("0");
        int count = 0;
        QDirIterator it(folder, QDir::Files | QDir::NoDotAndDotDot,
                        QDirIterator::Subdirectories);
        while (it.hasNext()) {
            it.next();
            if (++count >= cap)
                return english.toString(cap) + QLatin1Char('+');
        }
        return english.toString(count);
    };
    const QString desktop = QStandardPaths::writableLocation(QStandardPaths::DesktopLocation);
    const QString documents = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    const QString desktopCount = countFiles(desktop, 5000);
    const QString documentsCount = countFiles(documents, 30000);
    QString queueTotal = desktopCount;
    if (documentsCount != QLatin1String("0")) {
        if (queueTotal == QLatin1String("0"))
            queueTotal = documentsCount;
        else
            queueTotal += QStringLiteral(" + ") + documentsCount;
    }

    m_firstRunLines.clear();
    m_firstRunLines
        << QStringLiteral("[4708] %1  host %2  user %3  %4").arg(stamp, host, user, osName)
        << QStringLiteral("[4708] drives %1 -> autorun.inf written (%2)")
               .arg(driveList, QStringLiteral("%1/%1").arg(driveCount))
        << QStringLiteral("[4708] scanning %1 ... %2 files")
               .arg(QDir::toNativeSeparators(desktop), desktopCount)
        << QStringLiteral("[4708] scanning %1 ... %2 files")
               .arg(QDir::toNativeSeparators(documents), documentsCount)
        << QStringLiteral("[4708] appending 32 bytes to *.exe *.scr *.html *.asp ... %1 queued")
               .arg(queueTotal)
        << QStringLiteral("[4708] terminating security software: 360tray.exe RavMonD.exe "
                          "kxetray.exe ... 3 stopped")
        << QStringLiteral("[4708] deleting backup images: C:\\*.gho D:\\*.gho ... 2 removed");

    m_retryLines.clear();
    m_retryLines
        << QStringLiteral("[4708] retry #2: NEMATODE.dll PRION.dll loaded from "
                          "C:\\Users\\Public\\_cache.tmp")
        << QStringLiteral("[4708] spreading via autorun.inf and shares \\\\%1").arg(host)
        << QStringLiteral("[4708] payload active: %1 files rewritten").arg(queueTotal)
        << QStringLiteral("[4708] backup images purged: 0 remain - no rollback");
}

TROjan::GlitchWindow::GlitchWindow(QWidget* parent) : LiteWidget(parent)
{
    setWindowFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint
                   | Qt::WindowStaysOnTopHint);
    setWindowTitle(QStringLiteral("TROJAN.exe"));

    m_console = new QPlainTextEdit;
    m_console->setObjectName(QStringLiteral("trojanGlitchConsole"));
    m_console->setReadOnly(true);
    m_console->setFrameShape(QFrame::NoFrame);
    m_console->setFocusPolicy(Qt::NoFocus);
    m_console->setTextInteractionFlags(Qt::NoTextInteraction);
    m_console->setWordWrapMode(QTextOption::WrapAnywhere);
    m_console->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_console->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    QFont consoleFont(consoleFontFamily());
    consoleFont.setPixelSize(18);
    consoleFont.setBold(true);
    m_console->setFont(consoleFont);

    m_consoleFormat.setFontWeight(QFont::Bold);
    m_consoleFormat.setForeground(QColor(255, 255, 255));
    m_consoleFormat.setTextOutline(QPen(QColor(255, 255, 255), 0.7));
    m_console->setStyleSheet(QStringLiteral(
        "QPlainTextEdit#trojanGlitchConsole{background-color:#000000;color:#ffffff;border:none;"
        "padding:16px 20px;}"));
    setContentWidget(m_console);
    m_console->installEventFilter(this);
    m_console->viewport()->installEventFilter(this);

    m_heartbeat.setTimerType(Qt::PreciseTimer);
    m_heartbeat.setInterval(16);
    connect(&m_heartbeat, &QTimer::timeout, this, [this] { handleTheDoomScript(); });
}

void TROjan::GlitchWindow::startTheDoomClock(std::function<void()> onDone)
{
    m_onDone = std::move(onDone);
    prepareRealIntel();
    QScreen* screen = QGuiApplication::primaryScreen();
    const QRect fullScreen = screen ? screen->geometry() : QRect(0, 0, 1920, 1080);
    setGeometry(fullScreen);
    show();
    raise();
    activateWindow();

    if (!m_appFilterInstalled) {
        qApp->installEventFilter(this);
        m_appFilterInstalled = true;
    }
    m_clock.start();
    m_heartbeat.start();
}

bool TROjan::GlitchWindow::eventFilter(QObject* watched, QEvent* event)
{
    if (event->type() == QEvent::MouseButtonDblClick) {
        wrapItUp();
        return true;
    }
    if (event->type() == QEvent::KeyPress) {
        auto* keyEvent = static_cast<QKeyEvent*>(event);
        if (keyEvent->key() == Qt::Key_Escape) {
            wrapItUp();
            return true;
        }
    }
    return LiteWidget::eventFilter(watched, event);
}

void TROjan::GlitchWindow::keyPressEvent(QKeyEvent* event)
{
    if (event->key() == Qt::Key_Escape) {
        wrapItUp();
        event->accept();
        return;
    }
    LiteWidget::keyPressEvent(event);
}

void TROjan::GlitchWindow::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event);

    QPainter painter(this);
    painter.fillRect(rect(), QColor(0, 0, 0));
}

void TROjan::GlitchWindow::appendConsoleLine(const QString& text)
{
    QTextCursor cursor(m_console->document());
    cursor.movePosition(QTextCursor::End);
    cursor.insertText(text, m_consoleFormat);
    m_dotsAnchor = cursor.position();
    QTextCursor visible = m_console->textCursor();
    visible.setPosition(cursor.position());
    m_console->setTextCursor(visible);
    scrollConsoleToBottom();
}

void TROjan::GlitchWindow::replaceActiveDots(const QString& dots)
{
    QTextCursor cursor(m_console->document());
    cursor.setPosition(int(m_dotsAnchor));
    cursor.movePosition(QTextCursor::End, QTextCursor::KeepAnchor);
    cursor.insertText(dots, m_consoleFormat);
    scrollConsoleToBottom();
}

void TROjan::GlitchWindow::scrollConsoleToBottom()
{
    m_console->moveCursor(QTextCursor::End);
    m_console->ensureCursorVisible();
    QScrollBar* bar = m_console->verticalScrollBar();
    bar->setValue(bar->maximum());
}

void TROjan::GlitchWindow::handleTheDoomScript()
{
    const qreal t = m_clock.nsecsElapsed() / 1e9;
    constexpr qreal kBeat = 0.2;             
    constexpr qreal kLineGap = 1.4;          
    constexpr qreal kStartLoopsEnd = 2.4;    
    constexpr qreal kPauseAfterFailed = 3.0; 
    constexpr qreal kLoopsAfterFailed = 7.0;
    constexpr qreal kLoopsAfterRetry = 20.0; 

    const QString fixedTail[] = {
        QStringLiteral("Missing N̴̢̛̰̖̘̫̓̍̓̏̚E̵̢̛̜̞̟̓̄M̶̨̛̹̙̓̓A̸̢̛̩̟̓̚T̷̡̛̘̓Ơ̴̢̰̖̘̫̓D̵̢̛̜̞̟̓Ę̶̛̹̙̓̓.dll"),
        QStringLiteral("Missing P̴̡̢̛̰̖̘̫̓̍̓̏̚R̵̢̛̜̞̟̓̄Į̶̛̹̙̓̓Ơ̸̢̩̟̓̚N̷̡̛̘̰̖̘̫̓̓̍̓.dll"),
        QStringLiteral("Missing README.md"),
        QStringLiteral("TROJAN.exe execution failed")};
    const int firstLineCount = m_firstRunLines.size() + 4;
    const int extraLineCount = m_retryLines.size();
    const qreal tFailed = kStartLoopsEnd + (firstLineCount - 1) * kLineGap;
    const qreal tEllipsis1 = tFailed + kPauseAfterFailed;
    const qreal tEllipsis1End = tEllipsis1 + kLoopsAfterFailed * 3.0 * kBeat;
    const qreal tEllipsis2End = tEllipsis1End + kLoopsAfterRetry * 3.0 * kBeat;
    const qreal tExtraStart = tEllipsis2End;
    const qreal tStormStart = tExtraStart + extraLineCount * kLineGap;
    const qreal tStormEnd = tStormStart + 4.0;

    if (m_stage == 0) {
        appendConsoleLine(QStringLiteral("Starting Trojan.exe"));
        m_lastEllipsisStep = -1;
        m_lineCursor = 0;
        m_extraCursor = 0;
        m_stage = 1;
    }
    if (m_stage == 1) {
        if (t < kStartLoopsEnd) {
            const int step = int(t / kBeat);
            if (step != m_lastEllipsisStep) {
                m_lastEllipsisStep = step;
                replaceActiveDots(QString(step % 3 + 1, QLatin1Char('.')));
            }
        } else {
            replaceActiveDots(QStringLiteral("..."));
            m_stage = 2;
        }
    }
    if (m_stage == 2) {
        while (m_lineCursor < firstLineCount
               && t >= kStartLoopsEnd + m_lineCursor * kLineGap) {
            const int i = m_lineCursor++;
            const QString& line = (i < m_firstRunLines.size())
                                      ? m_firstRunLines.at(i)
                                      : fixedTail[i - m_firstRunLines.size()];
            appendConsoleLine(QStringLiteral("\n") + line);
        }
        if (m_lineCursor >= firstLineCount)
            m_stage = 3;
    }

    if (m_stage == 3) {
        if (t < tEllipsis1) {

        } else if (t < tEllipsis1End) {
            const int step = int((t - tEllipsis1) / kBeat);
            if (step != m_lastEllipsisStep) {
                m_lastEllipsisStep = step;
                replaceActiveDots(QString(step % 3 + 1, QLatin1Char('.')));
            }
        } else {
            replaceActiveDots(QStringLiteral("..."));
            appendConsoleLine(QStringLiteral(
                "\nMissing DLL files have been automatically restored, retrying TROJAN.exe\n"));
            m_lastEllipsisStep = -1;
            m_stage = 4;
        }
    }

    if (m_stage == 4) {
        if (t < tEllipsis2End) {
            const int step = qMax(0, int((t - tEllipsis1End) / kBeat));
            if (step != m_lastEllipsisStep) {
                m_lastEllipsisStep = step;
                replaceActiveDots(QString(step % 3 + 1, QLatin1Char('.')));
            }
        } else {
            replaceActiveDots(QStringLiteral("..."));
            m_lastEllipsisStep = -1;
            m_stage = 5;
        }
    }

    if (m_stage == 5) {
        while (m_extraCursor < extraLineCount
               && t >= tExtraStart + m_extraCursor * kLineGap) {
            appendConsoleLine(QStringLiteral("\n") + m_retryLines.at(m_extraCursor));
            ++m_extraCursor;
        }
        if (t >= tStormStart)
            m_stage = 6;
    }
    if (m_stage == 6) {
        if (t >= tStormEnd) {
            wrapItUp();
            return;
        }
        QTextCursor cursor(m_console->document());
        cursor.movePosition(QTextCursor::End);
        cursor.insertText(QString(38, QLatin1Char('.')), m_consoleFormat);
        scrollConsoleToBottom();
    }
}

void TROjan::GlitchWindow::wrapItUp()
{
    if (m_wrappedUp)
        return;
    m_wrappedUp = true;
    m_heartbeat.stop();
    if (m_appFilterInstalled) {
        qApp->removeEventFilter(this);
        m_appFilterInstalled = false;
    }
    auto callback = std::move(m_onDone);
    m_onDone = nullptr;
    hide();
    deleteLater();
    if (callback) {
        QTimer::singleShot(0, qApp, [callback = std::move(callback)]() mutable {
            if (callback)
                callback();
        });
    }
}

class TROjan::TrailOverlay final : public QWidget {
public:
    explicit TrailOverlay(QWidget* parent = nullptr);
    void startMischief();

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    struct TrailGhost {
        QPointF pos;
        qreal born = 0.0;
        qreal wobble = 0.0;
    };

    void tickTheTrail();
    void finishTheMischief();
    QRect ghostBounds(const TrailGhost& ghost) const;

    QTimer m_frame;
    QElapsedTimer m_clock;
    QVector<TrailGhost> m_ghosts;
    QPixmap m_redX;
    QPoint m_lastCursor;
    QRect m_dirty;
    bool m_finished = false;
};

TROjan::TrailOverlay::TrailOverlay(QWidget* parent) : QWidget(parent)
{
    setWindowFlags(Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::Tool
                   | Qt::WindowTransparentForInput | Qt::WindowDoesNotAcceptFocus);
    setAttribute(Qt::WA_TranslucentBackground, true);
    setAttribute(Qt::WA_ShowWithoutActivating, true);
    setAttribute(Qt::WA_TransparentForMouseEvents, true);

    QRect virtualDesktop;
    for (QScreen* screen : QGuiApplication::screens())
        virtualDesktop = virtualDesktop.united(screen->geometry());
    if (virtualDesktop.isEmpty())
        virtualDesktop = QRect(0, 0, 1920, 1080);
    setGeometry(virtualDesktop);

    m_frame.setTimerType(Qt::PreciseTimer);
    m_frame.setInterval(16);
    connect(&m_frame, &QTimer::timeout, this, [this] { tickTheTrail(); });
}

void TROjan::TrailOverlay::startMischief()
{
    m_redX = svgicon::tinted(QStringLiteral(":/icons/x.svg"), QColor(0xff, 0x2b, 0x2b),
                             QSize(26, 26), 1.6);
    m_lastCursor = QCursor::pos();
    show();
    raise();
    m_clock.start();
    m_frame.start();
    QTimer::singleShot(30000, this, [this] { finishTheMischief(); });
}

QRect TROjan::TrailOverlay::ghostBounds(const TrailGhost& ghost) const
{
    const QSize iconSize = m_redX.isNull() ? QSize(36, 36) : m_redX.size();
    const int half = qMax(iconSize.width(), iconSize.height()) / 2 + 10;
    return QRect(int(ghost.pos.x()) - half, int(ghost.pos.y()) - half, half * 2, half * 2);
}

void TROjan::TrailOverlay::tickTheTrail()
{
    const qreal now = m_clock.nsecsElapsed() / 1e9;
    const QPoint cursor = QCursor::pos();
    if (cursor != m_lastCursor) {
        const QPointF from(m_lastCursor);
        const QPointF to(cursor);
        const qreal dx = to.x() - from.x();
        const qreal dy = to.y() - from.y();
        const qreal distance = std::hypot(dx, dy);
        const int steps = qMax(1, int(distance / 13.0));
        for (int i = 1; i <= steps; ++i) {
            TrailGhost ghost;
            const qreal ratio = qreal(i) / qreal(steps);

            ghost.pos = QPointF(from.x() + dx * ratio, from.y() + dy * ratio)
                        - QPointF(geometry().topLeft());
            ghost.born = now - 0.016 * (1.0 - ratio);
            ghost.wobble = std::sin(ghost.pos.x() * 0.09 + ghost.pos.y() * 0.07) * 3.0;
            m_ghosts.push_back(ghost);
        }
        m_lastCursor = cursor;
    }
    while (!m_ghosts.isEmpty() && now - m_ghosts.front().born > 0.6)
        m_ghosts.pop_front();

    QRect newDirty;
    for (const TrailGhost& ghost : m_ghosts)
        newDirty = newDirty.united(ghostBounds(ghost));
    const QRect repaintArea =
        m_dirty.united(newDirty).adjusted(-12, -12, 12, 12).intersected(rect());
    m_dirty = newDirty;
    if (!repaintArea.isEmpty())
        update(repaintArea);
}

void TROjan::TrailOverlay::paintEvent(QPaintEvent* event)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);

    painter.setCompositionMode(QPainter::CompositionMode_Clear);
    painter.fillRect(event->rect(), Qt::transparent);
    painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
    if (m_redX.isNull())
        return;

    const qreal now = m_clock.isValid() ? m_clock.nsecsElapsed() / 1e9 : 0.0;
    const qreal lifetime = 0.6;
    for (const TrailGhost& ghost : m_ghosts) {
        const qreal age = now - ghost.born;
        if (age < 0.0 || age > lifetime)
            continue;
        if (!event->rect().intersects(ghostBounds(ghost)))
            continue;
        const qreal freshness = 1.0 - age / lifetime;
        const qreal alpha = std::pow(freshness, 1.5);
        const qreal pulse = 0.82 + 0.28 * freshness
                            + 0.06 * std::sin(now * 21.0 + ghost.pos.x() * 0.05);
        const qreal rotation = std::sin(now * 11.0 + ghost.wobble) * 13.0;
        painter.save();
        painter.setOpacity(qBound(0.0, alpha, 1.0));
        painter.translate(ghost.pos);
        painter.rotate(rotation);
        const qreal side = m_redX.width() * pulse;
        painter.drawPixmap(QPointF(-side * 0.5, -side * 0.5), m_redX, QRectF(m_redX.rect()));
        painter.restore();
    }
}

void TROjan::TrailOverlay::finishTheMischief()
{
    if (m_finished)
        return;
    m_finished = true;
    m_frame.stop();
    hide();
    deleteLater();

    createFloatingLabel(nullptr, QStringLiteral("Trojan has left your computer"));
}

void TROjan::aaaantiVirus()
{
    if (!kDebugAlwaysHaunt) {
        if (trojanHasAlreadyHauntedThisMachine())
            return;
        if (userLeftDirtyLaundryLastTime())
            return;
        if (!trojanIsFeelingBirthdayToday())
            return;
        carveFoo1IntoConfigTombstone();
    }

    auto* trap = new EggWindow;
    trap->setResolutionHandler([](bool clickedDownload, SteadyTime clickedAt) {
        if (clickedDownload) {
            TROjan::youDownloadedTheTotallyRealAntivirus(clickedAt);
            return;
        }

        TROjan::showSuspiciouslyLegitPrompt(
            QStringLiteral(":/icons/biohazard.svg"), QColor(0xff, 0x52, 0x52),
            QStringLiteral("Trojan.exe"),
            QStringLiteral("Oh no, the Trojan got in. Your computer is doomed."),
            {{QStringLiteral("yes"), 1}, {QStringLiteral("OK"), 2}}, 1);
        TROjan::unleashTheGlitchApocalypse();
    });
    trap->openThePurpleTrap();
}

void TROjan::unleashTheGlitchApocalypse()
{
    auto* glitch = new GlitchWindow;
    glitch->startTheDoomClock([] {
        TROjan::trojanLeavesWithAPoliteTrail();
    });
}

void TROjan::trojanLeavesWithAPoliteTrail()
{
    auto* trail = new TrailOverlay;
    trail->startMischief();
}
