#include "pch.h"
#include "trojan.h"
#include "func.h"

#include "animations.h"
#include "litewidget.h"
#include "litewindow.h"
#include "litewidget2.h"
#include "svgicon.h"
#include "windowglyphbutton.h"
#include "tesignalwidget.h"
#include "audio.h"
#include "teeditorlist.h"
#include "teeditor.h"
#include "teeditorcontrol.h"
#include "secondarybutton.h"

#include <QAbstractSocket>
#include <QApplication>
#include <QAudioOutput>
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
#include <QMediaPlayer>
#include <QMouseEvent>
#include <QNetworkInterface>
#include <QHostAddress>
#include <QPainter>
#include <QPainterPath>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPropertyAnimation>
#include <QPushButton>
#include <QRadialGradient>
#include <QScreen>
#include <QScrollBar>
#include <QSet>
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

namespace {

QString trojConsoleFontFamily()
{
    static const QString family = [] {
        for (const char* path : {":/common/fonts/ShareTechMono-Regular.ttf",
                                 ":/res/fonts/ShareTechMono-Regular.ttf",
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

bool trojIsNewYearEdition()
{
    const QDate today = QDate::currentDate();
    return today.year() == 2017 && today.month() == 10 && today.day() == 20;
}

} // namespace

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
    return tinyJsonRead(appConfigPath()).contains(QStringLiteral("foo1"));
}

void TROjan::carveFoo1IntoConfigTombstone()
{

    QJsonObject config = tinyJsonRead(appConfigPath());
    config.insert(QStringLiteral("foo1"), true);
    QFile f(appConfigPath());
    if (!f.open(QFile::WriteOnly | QFile::Text))
        return;
    QTextStream stream(&f);
    stream.setEncoding(QStringConverter::Utf8);
    stream << QJsonDocument(config).toJson();
    f.close();
}

bool TROjan::userLeftDirtyLaundryLastTime()
{

    const QJsonObject state = tinyJsonRead(appRuntimeStatePath());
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

// Animated stage: backdrop, sprite, speech bubble and choice buttons.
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
    void mousePressEvent(QMouseEvent* event) override;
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
    void drawTheChibiInto(QPainter& painter);
    void paintTheMirrorPuddle(QPainter& painter);
    void paintTheFloatingMotes(QPainter& painter);
    void paintTheBubbleTail(QPainter& painter);
    void updateCountdownCaption();
    void userChoseTheRealDownload();
    void userChoseSomethingElse();
    void enterBlueScreen();
    void paintBlueScreen(QPainter& painter);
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
    static constexpr qreal kAppearSeconds = 0.5;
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
    QPixmap m_chibiAlt;
    QImage m_scene;
    QLabel* m_bubble = nullptr;
    QRect m_bubbleRect;
    QString m_defaultBubbleText;
    QPushButton* m_btnNo = nullptr;
    QPushButton* m_btnFuckOff = nullptr;
    QPushButton* m_btnRemind = nullptr;
    QPushButton* m_btnDownload = nullptr;

    QRectF m_chibiRect;
    qreal m_sceneOffsetX = 0.0;
    qreal m_horizonY = 0.0;   
    qreal m_feetY = 0.0;      
    QImage m_chibiLayer;      
    QImage m_chibiSource;     
    QImage m_chibiAltSource;
    QImage m_bobbedChibi;     
    QImage m_fadeLayer;
    QVector<FloatingMote> m_motes;
    std::mt19937 m_rng{0x705A4u};
    bool m_bubbleShown = false;
    bool m_altDialog = false;
    qreal m_altUntil = -1.0;
    bool m_blueScreen = false;
    qreal m_blueUntil = -1.0;
};

TROjan::EggWindow::EggWindow(QWidget* parent) : QWidget(parent)
{
    setObjectName(QStringLiteral("trojanEggStage"));
    setAttribute(Qt::WA_OpaquePaintEvent, true);

    m_chibi.load(QStringLiteral(":/img/trojan1.png"));
    if (m_chibi.isNull())
        m_chibi.load(QStringLiteral("res/img/trojan1.png"));
    if (!m_chibi.isNull())
        m_chibiSource = m_chibi.toImage().convertToFormat(QImage::Format_ARGB32_Premultiplied);
    m_chibiAlt.load(QStringLiteral(":/img/trojan2.png"));
    if (m_chibiAlt.isNull())
        m_chibiAlt.load(QStringLiteral("res/img/trojan2.png"));
    if (!m_chibiAlt.isNull())
        m_chibiAltSource = m_chibiAlt.toImage().convertToFormat(QImage::Format_ARGB32_Premultiplied);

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
    m_defaultBubbleText = QStringLiteral(
        "Your computer is about to be attacked by a Trojan. You must install the lightweight "
        "anti-Trojan program Antision to defend against this attack.");
    m_bubble->setText(m_defaultBubbleText);
    m_bubble->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    m_bubble->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    m_bubble->setStyleSheet(QStringLiteral(
        "QLabel#trojanSpeechBubble{background-color:rgba(246,242,255,240);color:#2a1250;"
        "border:1px solid rgba(206,184,255,235);border-radius:12px;"
        "padding:6px 10px;font-size:12px;font-weight:500;}"));
    m_bubbleRect = QRect(kMinContentW - kBubbleRightMargin - kBubbleW, kBubbleTop,
                         kBubbleW, kBubbleH);
    m_bubble->setGeometry(m_bubbleRect);
    m_bubble->hide();
}

void TROjan::EggWindow::buildTheButtons()
{

    setStyleSheet(QStringLiteral(
        "QPushButton{color:#c62828;background-color:#ffffff;border:1px solid #ffffff;"
        "border-radius:16px;padding:0px 12px;font-size:13px;font-weight:700;}"
        "QPushButton:hover{background-color:#ffecec;border-color:#ffd6d6;}"
        "QPushButton:pressed{background-color:#f6d5d5;}"
        "QPushButton#trojanDownloadButton{color:#ffffff;background-color:#1b9e4b;"
        "border:1px solid #4cd97c;border-radius:16px;}"
        "QPushButton#trojanDownloadButton:hover{background-color:#22b857;border-color:#7bf0a2;}"
        "QPushButton#trojanDownloadButton:pressed{background-color:#146b34;}"
        "QPushButton#trojanDownloadButton:disabled{color:#cfe9d6;background-color:#145c32;"
        "border-color:#2c7d4b;}"));

    m_btnNo = new QPushButton(QStringLiteral("No"), this);
    m_btnFuckOff = new QPushButton(QStringLiteral("Fuck Off"), this);
    m_btnRemind = new QPushButton(QStringLiteral("Remind me next century"), this);
    m_btnDownload = new QPushButton(QStringLiteral("Download(30s)"), this);
    m_btnDownload->setObjectName(QStringLiteral("trojanDownloadButton"));
    for (QPushButton* button : {m_btnNo, m_btnFuckOff, m_btnRemind, m_btnDownload}) {
        button->setCursor(Qt::PointingHandCursor);
        button->setFixedHeight(32);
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

    stage->setWindowTitle(QStringLiteral("Large-Scale Trojan Attack Detected"));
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

    // The scene is centred horizontally; growing the window shifts the whole
    // scene so the sprite stays in the middle and everything keeps its place.
    m_horizonY = kMinContentH - kMirrorHeight;
    m_feetY = kMinContentH - kFeetFromBottom;
    const qreal oldOffset = m_sceneOffsetX;
    m_sceneOffsetX = (qreal(w) - kMinContentW) * 0.5;
    const qreal offsetShift = m_sceneOffsetX - oldOffset;
    if (std::abs(offsetShift) > 0.01) {
        for (FloatingMote& mote : m_motes)
            mote.x += offsetShift;
    }
    const qreal spriteW = m_chibi.isNull() ? 240.0 : qreal(m_chibi.width());
    const qreal spriteH = m_chibi.isNull() ? 318.0 : qreal(m_chibi.height());
    const qreal left = m_sceneOffsetX + std::round((kMinContentW - spriteW) * 0.5);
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
    const int seconds = qMax(0, m_lastShownSecond);
    if (m_btnDownload)
        m_btnDownload->setText(QStringLiteral("Download(%1s)").arg(seconds));
    if (m_bubble) {
        if (m_altDialog) {
            m_bubble->setText(QStringLiteral(
                "Oh my, your computer will be attacked by a Trojan in %1 seconds, "
                "and you still have time to click me?").arg(seconds));
        } else {
            m_bubble->setText(m_defaultBubbleText);
        }
    }
}

void TROjan::EggWindow::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton && m_bubbleShown && !m_resolved && !m_blueScreen
        && !m_downloadPending && m_chibiRect.contains(event->position())) {
        m_altDialog = true;
        m_altUntil = m_time + 7.0;
        updateCountdownCaption();
        update();
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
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

    if (m_blueScreen) {
        if (m_time >= m_blueUntil)
            finishTheJoke(false, std::chrono::steady_clock::now());
        else
            update();
        return;
    }

    if (!m_downloadPending) {
        const qreal remaining = 30.0 - m_time;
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

    if (!m_bubbleShown && m_time >= kAppearSeconds) {
        m_bubbleShown = true;
        if (m_bubble)
            m_bubble->show();
    }
    if (m_altDialog && m_time >= m_altUntil) {
        m_altDialog = false;
        m_altUntil = -1.0;
        updateCountdownCaption();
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
    if (m_resolved || m_blueScreen)
        return;
    enterBlueScreen();
}

void TROjan::EggWindow::enterBlueScreen()
{
    if (m_blueScreen || m_resolved)
        return;
    m_blueScreen = true;
    m_blueUntil = m_time + 2.5;
    if (m_stage)
        m_stage->setWindowTitle(QString());
    if (m_bubble)
        m_bubble->hide();
    for (QPushButton* button : {m_btnNo, m_btnFuckOff, m_btnRemind, m_btnDownload}) {
        if (button)
            button->hide();
    }
    update();
}

void TROjan::EggWindow::paintBlueScreen(QPainter& painter)
{
    painter.fillRect(rect(), QColor(0, 0, 170));
    QFont font(trojConsoleFontFamily());
    font.setPixelSize(16);
    font.setBold(true);
    painter.setFont(font);
    painter.setPen(QColor(255, 255, 255));
    const QRect textRect(3, 3, qMax(1, width() - 6), qMax(1, height() - 6));
    painter.drawText(textRect, Qt::AlignLeft | Qt::AlignTop,
                     QStringLiteral("Connection unexpectedly interrupted,\n"
                                    "error code: 0x000000000133C90C"));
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
    if (m_blueScreen) {
        QPainter painter(this);
        paintBlueScreen(painter);
        return;
    }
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
    const int rows = (height() + kCellSize - 1) / kCellSize;
    const qreal offsetX = m_sceneOffsetX;
    const int startCol = int(std::floor(-offsetX / cell));
    const int endCol = int(std::ceil((width() - offsetX) / cell));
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
        for (int c = startCol; c < endCol; ++c) {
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
            const qreal cx = offsetX + (c + 0.5) * cell;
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
    const qreal fade = qBound(0.0, m_time / kAppearSeconds, 1.0);
    if (fade <= 0.0)
        return;
    if (fade >= 1.0) {
        drawTheChibiInto(painter);
        return;
    }
    if (m_fadeLayer.size() != size())
        m_fadeLayer = QImage(size(), QImage::Format_ARGB32_Premultiplied);
    m_fadeLayer.fill(Qt::transparent);
    {
        QPainter layerPainter(&m_fadeLayer);
        layerPainter.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform, true);
        drawTheChibiInto(layerPainter);
    }
    painter.save();
    painter.setOpacity(fade);
    painter.drawImage(0, 0, m_fadeLayer);
    painter.restore();
}

void TROjan::EggWindow::drawTheChibiInto(QPainter& painter)
{
    const QImage& spriteSource = (m_altDialog && !m_chibiAltSource.isNull())
                                     ? m_chibiAltSource : m_chibiSource;
    if (m_chibi.isNull() || spriteSource.isNull())
        return;

    constexpr int kBobPad = 2;
    const qreal bob = std::sin(m_time * 1.7) * 1.5;
    const int sw = spriteSource.width();
    const int sh = spriteSource.height();
    if (m_bobbedChibi.size() != QSize(sw, sh + 2 * kBobPad))
        m_bobbedChibi = QImage(sw, sh + 2 * kBobPad, QImage::Format_ARGB32_Premultiplied);
    m_bobbedChibi.fill(Qt::transparent);
    for (int j = 0; j < m_bobbedChibi.height(); ++j) {
        const qreal s = qreal(j - kBobPad) - bob;
        if (s <= -1.0 || s >= sh)
            continue;
        const int s0 = int(std::floor(s));
        const qreal t = s - s0;
        const uchar* row0 = (s0 >= 0 && s0 < sh) ? spriteSource.constScanLine(s0) : nullptr;
        const uchar* row1 = (s0 + 1 >= 0 && s0 + 1 < sh)
                                ? spriteSource.constScanLine(s0 + 1)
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
    if (!m_bubbleShown || m_bubbleRect.isNull() || m_chibi.isNull())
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

// Lightweight line console: each line is rendered once and cached as a strip,
// so frequent output stays cheap to repaint.
class TrojConsole final : public QWidget {
public:
    explicit TrojConsole(QWidget* parent = nullptr) : QWidget(parent)
    {
        setAttribute(Qt::WA_OpaquePaintEvent, true);
    }
    void setConsoleFont(const QFont& font)
    {
        m_font = font;
        m_lineHeight = qMax(8, QFontMetrics(font).height() + 4);
    }
    void appendLine(const QString& text)
    {
        if (m_lineHeight <= 0)
            m_lineHeight = 26;
        const int w = qMax(1, width());
        QImage strip(w, m_lineHeight, QImage::Format_ARGB32_Premultiplied);
        strip.fill(QColor(0, 0, 0));
        QPainter painter(&strip);
        painter.setRenderHint(QPainter::TextAntialiasing, true);
        painter.setFont(m_font);
        painter.setPen(Qt::white);
        const QFontMetrics metrics(m_font);
        const int baseline = (m_lineHeight - metrics.height()) / 2 + metrics.ascent();
        painter.drawText(20, baseline, text);
        painter.drawText(21, baseline, text);
        painter.end();
        m_lines.push_back(strip);
        ++m_totalLines;
        trim();
        update();
    }
    void clear()
    {
        m_lines.clear();
        m_totalLines = 0;
        update();
    }

protected:
    void resizeEvent(QResizeEvent* event) override
    {
        QWidget::resizeEvent(event);
        trim();
    }
    void paintEvent(QPaintEvent* event) override
    {
        Q_UNUSED(event);
        QPainter painter(this);
        painter.fillRect(rect(), Qt::black);
        if (m_lineHeight <= 0)
            return;
        const int capacity = visibleCapacity();
        const int count = m_lines.size();
        const int drawCount = qMin(count, capacity);
        const int first = count - drawCount;
        for (int i = 0; i < drawCount; ++i) {
            const QImage& strip = m_lines.at(first + i);
            painter.drawImage(0, kTopMargin + i * m_lineHeight, strip);
        }
    }

private:
    int visibleCapacity() const
    {
        if (m_lineHeight <= 0)
            return 1;
        return qMax(1, (height() - kTopMargin * 2) / m_lineHeight);
    }
    void trim()
    {
        const int keep = visibleCapacity() + 6;
        while (m_lines.size() > keep)
            m_lines.pop_front();
    }

    static constexpr int kTopMargin = 12;
    QFont m_font;
    int m_lineHeight = 0;
    QVector<QImage> m_lines;
    int m_totalLines = 0;
};

// Full-screen black console that plays the fake infection log.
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
    void skipToBurst();
    void wrapItUp();
    QString randomAsciiLine();

    TrojConsole* m_console = nullptr;
    QStringList m_firstRunLines;
    QStringList m_propagationLines;
    QTimer m_heartbeat;
    QElapsedTimer m_clock;
    std::function<void()> m_onDone;
    std::mt19937 m_rng{0xBADF00Du};
    qreal m_nextAt = 0.0;
    qreal m_holdUntil = 0.0;
    int m_stage = 0;
    int m_lineCursor = 0;
    int m_propagationCursor = 0;
    int m_ellipsisCount = 0;
    int m_burstLines = 0;
    bool m_burstDone = false;
    bool m_wrappedUp = false;
    bool m_appFilterInstalled = false;
};

QString TROjan::GlitchWindow::consoleFontFamily()
{

    static const QString family = [] {
        for (const char* path : {":/common/fonts/ShareTechMono-Regular.ttf",
                                 ":/res/fonts/ShareTechMono-Regular.ttf",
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

    QStringList ipv4, ipv6, macs, adapters;
    for (const QNetworkInterface& iface : QNetworkInterface::allInterfaces()) {
        if (!(iface.flags() & QNetworkInterface::IsUp))
            continue;
        if (iface.flags() & QNetworkInterface::IsLoopBack)
            continue;
        if (!iface.name().isEmpty())
            adapters << iface.name();
        const QString hw = iface.hardwareAddress();
        if (!hw.isEmpty() && hw != QLatin1String("00:00:00:00:00:00"))
            macs << hw;
        for (const QNetworkAddressEntry& entry : iface.addressEntries()) {
            const QHostAddress addr = entry.ip();
            if (addr.protocol() == QAbstractSocket::IPv4Protocol && !addr.isLoopback())
                ipv4 << addr.toString();
            else if (addr.protocol() == QAbstractSocket::IPv6Protocol && !addr.isLinkLocal())
                ipv6 << addr.toString();
        }
    }
    ipv4.removeDuplicates();
    ipv6.removeDuplicates();
    macs.removeDuplicates();
    const QString ipv4Text = ipv4.isEmpty() ? QStringLiteral("0.0.0.0")
                                            : ipv4.join(QStringLiteral(", "));
    const QString ipv6Text = ipv6.isEmpty() ? QStringLiteral("none")
                                            : ipv6.join(QStringLiteral(", "));
    const QString macText = macs.isEmpty() ? QStringLiteral("00:00:00:00:00:00")
                                           : macs.join(QStringLiteral(", "));
    const QString adapterText = adapters.isEmpty() ? QStringLiteral("none")
                                                   : adapters.join(QStringLiteral(", "));
    QString subnet = QStringLiteral("192.168.1");
    if (!ipv4.isEmpty()) {
        const QStringList parts = ipv4.first().split(QLatin1Char('.'));
        if (parts.size() == 4)
            subnet = parts.mid(0, 3).join(QLatin1Char('.'));
    }
    std::uniform_int_distribution<int> hostDist(6, 48);
    const QString hostsAlive = QString::number(hostDist(m_rng));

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

    m_propagationLines.clear();
    m_propagationLines
        << QStringLiteral("[4708] propagation routine started: %1 adapters online").arg(adapters.size())
        << QStringLiteral("[4708] local IPv4 %1  IPv6 %2").arg(ipv4Text, ipv6Text)
        << QStringLiteral("[4708] adapter %1  MAC %2").arg(adapterText, macText)
        << QStringLiteral("[4708] probing LAN %1.0/24 ... %2 hosts alive").arg(subnet, hostsAlive)
        << QStringLiteral("[4708] \\\\%1\\admin$ ... denied").arg(subnet + QStringLiteral(".1"))
        << QStringLiteral("[4708] \\\\%1\\c$ ... connected (admin)").arg(subnet + QStringLiteral(".7"))
        << QStringLiteral("[4708] dropping copy -> \\\\%1\\c$\\Windows\\Temp\\TROJAN.exe")
               .arg(subnet + QStringLiteral(".7"))
        << QStringLiteral("[4708] creating service on %1: TROJAN.exe --spread")
               .arg(subnet + QStringLiteral(".7"))
        << QStringLiteral("[4708] writing autorun.inf + TROJAN.exe to removable drives (%1)")
               .arg(driveList)
        << QStringLiteral("[4708] registering Run key: HKCU\\...\\Run\\TROJAN")
        << QStringLiteral("[4708] appending 32 bytes to *.exe *.scr *.html *.asp ... %1 queued")
               .arg(queueTotal)
        << QStringLiteral("[4708] terminating 360Tray.exe RavMonD.exe kxetray.exe ... 3 stopped")
        << QStringLiteral("[4708] deleting backup images: C:\\*.gho D:\\*.gho ... 2 removed")
        << QStringLiteral("[4708] payload active: %1 files rewritten").arg(queueTotal)
        << QStringLiteral("[4708] backup images purged: 0 remain - no rollback");
}

TROjan::GlitchWindow::GlitchWindow(QWidget* parent) : LiteWidget(parent)
{
    setWindowFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint
                   | Qt::WindowStaysOnTopHint);
    setWindowTitle(QStringLiteral("TROJAN.exe"));

    m_console = new TrojConsole;
    QFont consoleFont(consoleFontFamily());
    consoleFont.setPixelSize(18);
    consoleFont.setBold(true);
    m_console->setConsoleFont(consoleFont);
    setContentWidget(m_console);

    m_heartbeat.setTimerType(Qt::PreciseTimer);
    m_heartbeat.setInterval(8);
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
        skipToBurst();
        return true;
    }
    if (event->type() == QEvent::KeyPress) {
        auto* keyEvent = static_cast<QKeyEvent*>(event);
        if (keyEvent->key() == Qt::Key_Escape) {
            skipToBurst();
            return true;
        }
    }
    return LiteWidget::eventFilter(watched, event);
}

void TROjan::GlitchWindow::keyPressEvent(QKeyEvent* event)
{
    if (event->key() == Qt::Key_Escape) {
        skipToBurst();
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
    m_console->appendLine(text);
}

void TROjan::GlitchWindow::skipToBurst()
{
    if (m_wrappedUp || m_burstDone)
        return;
    if (m_stage < 5) {
        m_stage = 5;
        m_burstLines = 0;
    }
}

QString TROjan::GlitchWindow::randomAsciiLine()
{
    std::uniform_int_distribution<int> lengthDist(220, 320);
    std::uniform_int_distribution<int> charDist(0x21, 0x7E);
    const int length = lengthDist(m_rng);
    QString line;
    line.reserve(length);
    for (int i = 0; i < length; ++i)
        line.append(QChar(charDist(m_rng)));
    return line;
}

void TROjan::GlitchWindow::handleTheDoomScript()
{
    if (m_wrappedUp || m_burstDone)
        return;
    const qreal t = m_clock.nsecsElapsed() / 1e9;
    constexpr qreal kIntelGap = 0.30;
    constexpr qreal kEllipsisGap = 0.02;
    constexpr int kEllipsisLines = 90;
    constexpr int kEllipsisDots = 220;
    constexpr qreal kPropagationGap = 0.28;
    constexpr qreal kHoldBeforeBurst = 3.0;
    constexpr int kBurstLinesPerTick = 2;
    constexpr int kBurstLinesTotal = 200;

    if (m_stage == 0) {
        appendConsoleLine(QStringLiteral("Starting TROJAN.exe"));
        m_stage = 1;
        m_lineCursor = 0;
        m_ellipsisCount = 0;
        m_propagationCursor = 0;
        m_burstLines = 0;
        m_nextAt = t + 0.6;
    }
    if (m_stage == 1) {
        while (m_lineCursor < m_firstRunLines.size() && t >= m_nextAt) {
            appendConsoleLine(m_firstRunLines.at(m_lineCursor++));
            m_nextAt += kIntelGap;
        }
        if (m_lineCursor >= m_firstRunLines.size()) {
            m_stage = 2;
            m_nextAt = t;
        }
    }
    if (m_stage == 2) {
        while (m_ellipsisCount < kEllipsisLines && t >= m_nextAt) {
            appendConsoleLine(QString(kEllipsisDots, QLatin1Char('.')));
            ++m_ellipsisCount;
            m_nextAt += kEllipsisGap;
        }
        if (m_ellipsisCount >= kEllipsisLines) {
            m_stage = 3;
            m_nextAt = t + 0.5;
        }
    }
    if (m_stage == 3) {
        while (m_propagationCursor < m_propagationLines.size() && t >= m_nextAt) {
            appendConsoleLine(m_propagationLines.at(m_propagationCursor++));
            m_nextAt += kPropagationGap;
        }
        if (m_propagationCursor >= m_propagationLines.size()) {
            m_stage = 4;
            m_holdUntil = t + kHoldBeforeBurst;
        }
    }
    if (m_stage == 4 && t >= m_holdUntil) {
        m_stage = 5;
        m_burstLines = 0;
    }
    if (m_stage == 5) {
        const int lines = qMin(kBurstLinesPerTick, kBurstLinesTotal - m_burstLines);
        for (int i = 0; i < lines; ++i)
            appendConsoleLine(randomAsciiLine());
        m_burstLines += lines;
        if (m_burstLines >= kBurstLinesTotal) {
            m_burstDone = true;
            QPointer<GlitchWindow> self(this);
            QTimer::singleShot(70, this, [self] {
                if (self)
                    self->wrapItUp();
            });
        }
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

// Transparent overlay for the red-x trail and burst particles.
class TROjan::TrailOverlay final : public QWidget {
public:
    explicit TrailOverlay(QWidget* parent = nullptr);
    void startMischief();
    void beginEmission(qreal seconds);
    void setBursting(bool on, const QRectF& windowGlobalRect);
    void finishMischief();

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    struct TrailGhost {
        QPointF pos;
        qreal born = 0.0;
        qreal wobble = 0.0;
    };
    struct BurstParticle {
        QPointF pos;
        QPointF vel;
        qreal born = 0.0;
        qreal life = 0.7;
        qreal angle = 0.0;
        qreal spin = 0.0;
        qreal size = 20.0;
    };

    void tickTheTrail();
    void spawnBurstParticles(qreal now);
    QRect ghostBounds(const TrailGhost& ghost) const;
    QRect particleBounds(const BurstParticle& particle) const;

    QTimer m_frame;
    QElapsedTimer m_clock;
    QVector<TrailGhost> m_ghosts;
    QVector<BurstParticle> m_particles;
    QPixmap m_redX;
    QPoint m_lastCursor;
    QRect m_dirty;
    QRectF m_burstWindow;
    qreal m_lastTickTime = 0.0;
    qreal m_emitUntil = 0.0;
    bool m_bursting = false;
    bool m_finished = false;
    std::mt19937 m_rng{0x51A7u};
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
    m_lastTickTime = 0.0;
    m_frame.start();
}

void TROjan::TrailOverlay::beginEmission(qreal seconds)
{
    if (!m_clock.isValid())
        return;
    const qreal now = m_clock.nsecsElapsed() / 1e9;
    m_emitUntil = qMax(m_emitUntil, now + seconds);
}

void TROjan::TrailOverlay::setBursting(bool on, const QRectF& windowGlobalRect)
{
    m_bursting = on;
    if (on)
        m_burstWindow = windowGlobalRect.translated(-geometry().topLeft());
}

QRect TROjan::TrailOverlay::ghostBounds(const TrailGhost& ghost) const
{
    const QSize iconSize = m_redX.isNull() ? QSize(36, 36) : m_redX.size();
    const int half = qMax(iconSize.width(), iconSize.height()) / 2 + 10;
    return QRect(int(ghost.pos.x()) - half, int(ghost.pos.y()) - half, half * 2, half * 2);
}

QRect TROjan::TrailOverlay::particleBounds(const BurstParticle& particle) const
{
    const int half = int(particle.size * 0.75) + 10;
    return QRect(int(particle.pos.x()) - half, int(particle.pos.y()) - half,
                 half * 2, half * 2);
}

void TROjan::TrailOverlay::spawnBurstParticles(qreal now)
{
    if (!m_bursting || m_burstWindow.isEmpty() || m_redX.isNull())
        return;
    std::uniform_real_distribution<qreal> uni(0.0, 1.0);
    const QRectF& r = m_burstWindow;
    const QPointF center = r.center();
    const int count = 2;
    for (int i = 0; i < count; ++i) {
        QPointF edge;
        switch (m_rng() % 4) {
        case 0: edge = QPointF(r.left() + uni(m_rng) * r.width(), r.top()); break;
        case 1: edge = QPointF(r.right(), r.top() + uni(m_rng) * r.height()); break;
        case 2: edge = QPointF(r.left() + uni(m_rng) * r.width(), r.bottom()); break;
        default: edge = QPointF(r.left(), r.top() + uni(m_rng) * r.height()); break;
        }
        QPointF dir = edge - center;
        const qreal len = std::hypot(dir.x(), dir.y());
        if (len > 0.5)
            dir /= len;
        else
            dir = QPointF(0.0, -1.0);
        const qreal jitter = (uni(m_rng) - 0.5) * 0.9;
        const qreal c = std::cos(jitter), s = std::sin(jitter);
        dir = QPointF(dir.x() * c - dir.y() * s, dir.x() * s + dir.y() * c);
        const qreal speed = 140.0 + uni(m_rng) * 300.0;

        BurstParticle p;
        p.pos = edge;
        p.vel = dir * speed;
        p.born = now;
        p.life = 0.45 + uni(m_rng) * 0.55;
        p.angle = uni(m_rng) * 360.0;
        p.spin = (uni(m_rng) - 0.5) * 720.0;
        p.size = 14.0 + uni(m_rng) * 18.0;
        m_particles.push_back(p);
    }
}

void TROjan::TrailOverlay::tickTheTrail()
{
    const qreal now = m_clock.nsecsElapsed() / 1e9;
    qreal dt = now - m_lastTickTime;
    m_lastTickTime = now;
    if (dt <= 0.0 || dt > 0.1)
        dt = 0.016;
    const QPoint cursor = QCursor::pos();
    if (cursor != m_lastCursor) {
        if (now < m_emitUntil) {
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
        }
        m_lastCursor = cursor;
    }
    while (!m_ghosts.isEmpty() && now - m_ghosts.front().born > 0.6)
        m_ghosts.pop_front();

    spawnBurstParticles(now);
    constexpr qreal kGravity = 900.0;
    for (BurstParticle& p : m_particles) {
        p.vel.setY(p.vel.y() + kGravity * dt);
        p.pos += p.vel * dt;
    }
    while (!m_particles.isEmpty() && now - m_particles.front().born > m_particles.front().life)
        m_particles.pop_front();
    // Particles are appended in spawn order, but lifetimes differ, so prune all.
    for (int i = m_particles.size() - 1; i >= 0; --i) {
        if (now - m_particles.at(i).born > m_particles.at(i).life)
            m_particles.removeAt(i);
    }

    QRect newDirty;
    for (const TrailGhost& ghost : m_ghosts)
        newDirty = newDirty.united(ghostBounds(ghost));
    for (const BurstParticle& particle : m_particles)
        newDirty = newDirty.united(particleBounds(particle));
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

    for (const BurstParticle& particle : m_particles) {
        const qreal age = now - particle.born;
        if (age < 0.0 || age > particle.life)
            continue;
        if (!event->rect().intersects(particleBounds(particle)))
            continue;
        const qreal freshness = qBound(0.0, 1.0 - age / particle.life, 1.0);
        const qreal side = particle.size * (0.65 + 0.35 * freshness);
        painter.save();
        painter.setOpacity(qBound(0.0, std::pow(freshness, 0.7), 1.0));
        painter.translate(particle.pos);
        painter.rotate(particle.angle + particle.spin * age);
        painter.drawPixmap(QRectF(-side * 0.5, -side * 0.5, side, side),
                           m_redX, QRectF(m_redX.rect()));
        painter.restore();
    }
}

void TROjan::TrailOverlay::finishMischief()
{
    if (m_finished)
        return;
    m_finished = true;
    m_frame.stop();
    hide();
    deleteLater();
}

namespace {

constexpr qreal kTrojPi = 3.14159265358979323846;

// Paints the flying windows: black at rest, tinted red while struck.
class TrojTintCover final : public QWidget {
public:
    explicit TrojTintCover(QWidget* parent = nullptr) : QWidget(parent)
    {
        setAttribute(Qt::WA_TransparentForMouseEvents, true);
    }
    void setRedness(qreal redness)
    {
        const qreal clamped = qBound(0.0, redness, 1.0);
        if (qFuzzyCompare(clamped + 1.0, m_redness + 1.0))
            return;
        m_redness = clamped;
        update();
    }

protected:
    void paintEvent(QPaintEvent* event) override
    {
        Q_UNUSED(event);
        QPainter painter(this);
        const qreal r = m_redness;
        const int cr = int(std::lround(4.0 + (238.0 - 4.0) * r));
        const int cg = int(std::lround(4.0 + (18.0 - 4.0) * r));
        const int cb = int(std::lround(4.0 + (18.0 - 4.0) * r));
        painter.fillRect(rect(), QColor(cr, cg, cb));
    }

private:
    qreal m_redness = 0.0;
};

// Overlay that shows an editor button as lit or extinguished.
class TrojButtonOverlay final : public QWidget {
public:
    explicit TrojButtonOverlay(QAbstractButton* button) : QWidget(button), m_button(button)
    {
        setAttribute(Qt::WA_TransparentForMouseEvents, true);
        setGeometry(button->rect());
        button->installEventFilter(this);
        show();
        raise();
    }
    void setLit(bool lit)
    {
        if (m_lit == lit)
            return;
        m_lit = lit;
        update();
    }
    bool isLit() const { return m_lit; }

protected:
    bool eventFilter(QObject* watched, QEvent* event) override
    {
        if (watched == m_button && event->type() == QEvent::Resize && m_button) {
            setGeometry(m_button->rect());
            raise();
        }
        return QWidget::eventFilter(watched, event);
    }
    void paintEvent(QPaintEvent* event) override
    {
        Q_UNUSED(event);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);
        if (m_lit) {
            painter.setBrush(QColor(0, 217, 109, 28));
            painter.setPen(QPen(QColor(0, 217, 109, 230), 2.0));
            painter.drawRoundedRect(QRectF(rect()).adjusted(1.0, 1.0, -1.0, -1.0), 3.0, 3.0);
        } else {
            painter.fillRect(rect(), QColor(8, 8, 8, 205));
            painter.setBrush(Qt::NoBrush);
            painter.setPen(QPen(QColor(70, 70, 70, 220), 1.0));
            painter.drawRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5));
        }
    }

private:
    QPointer<QAbstractButton> m_button;
    bool m_lit = true;
};

// Locates the desktop host window that paints behind the desktop icons.
BOOL CALLBACK trojEnumDesktopProc(HWND top, LPARAM lp)
{
    HWND* out = reinterpret_cast<HWND*>(lp);
    if (!FindWindowExW(top, nullptr, L"SHELLDLL_DefView", nullptr))
        return TRUE;
    HWND worker = FindWindowExW(nullptr, top, L"WorkerW", nullptr);
    *out = worker ? worker : top;
    return FALSE;
}

HWND trojFindDesktopHost()
{
    HWND progman = FindWindowW(L"Progman", nullptr);
    if (!progman)
        return nullptr;
    DWORD_PTR result = 0;
    SendMessageTimeoutW(progman, 0x052C, 0xD, 0x1, SMTO_NORMAL, 1000, &result);
    HWND host = nullptr;
    EnumWindows(trojEnumDesktopProc, reinterpret_cast<LPARAM>(&host));
    if (host)
        return host;
    HWND worker = FindWindowExW(nullptr, nullptr, L"WorkerW", nullptr);
    return worker ? worker : progman;
}

} // namespace

// Temporary deep-blue wallpaper layer parented under the desktop icons.
class TROjan::DesktopVeil final : public QWidget {
public:
    explicit DesktopVeil(QWidget* parent = nullptr) : QWidget(parent)
    {
        setWindowFlags(Qt::FramelessWindowHint | Qt::Tool | Qt::WindowTransparentForInput
                       | Qt::WindowDoesNotAcceptFocus);
        setAttribute(Qt::WA_ShowWithoutActivating, true);
        setAttribute(Qt::WA_TransparentForMouseEvents, true);
        setAttribute(Qt::WA_NativeWindow, true);
    }
    void raiseVeil()
    {
        show();
        const HWND self = reinterpret_cast<HWND>(winId());
        const HWND host = trojFindDesktopHost();
        if (!host)
            return;
        m_host = host;
        SetParent(self, host);
        RECT hostRect{};
        GetWindowRect(host, &hostRect);
        const int w = hostRect.right - hostRect.left;
        const int h = hostRect.bottom - hostRect.top;
        SetWindowPos(self, HWND_BOTTOM, 0, 0, w, h,
                     SWP_NOACTIVATE | SWP_FRAMECHANGED | SWP_SHOWWINDOW);
    }
    void dropVeil()
    {
        const HWND self = reinterpret_cast<HWND>(winId());
        ShowWindow(self, SW_HIDE);
        if (m_host)
            SetParent(self, nullptr);
        m_host = nullptr;
        hide();
        deleteLater();
    }

protected:
    void paintEvent(QPaintEvent* event) override
    {
        Q_UNUSED(event);
        QPainter painter(this);
        painter.fillRect(rect(), QColor(0, 0, 128));
    }

private:
    HWND m_host = nullptr;
};

// A flying LiteWindow used as a target.
class TROjan::AttackWindow final : public LiteWindow {
public:
    explicit AttackWindow(const QSize& forcedSize)
        : LiteWindow(nullptr), m_forcedSize(forcedSize)
    {
        setWindowFlags(windowFlags() | Qt::Tool | Qt::WindowStaysOnTopHint
                       | Qt::WindowDoesNotAcceptFocus);
        setAttribute(Qt::WA_ShowWithoutActivating, true);
        setGeometryKey(QStringLiteral("trojanAttack"));
        setGeometryManagedByHost(true);
        setWindowTitle(QString());
        setMinimumSize(forcedSize);
        resize(forcedSize);
        m_cover = new TrojTintCover(this);
        m_cover->setGeometry(rect());
        raiseCloseButton();
    }
    void setRedness(qreal redness)
    {
        if (m_cover)
            static_cast<TrojTintCover*>(m_cover)->setRedness(redness);
    }
    QSize sizeHint() const override { return m_forcedSize; }
    QSize minimumSizeHint() const override { return m_forcedSize; }
    bool activatesOnShow() const override { return false; }

protected:
    bool eventFilter(QObject* watched, QEvent* event) override
    {
        Q_UNUSED(watched);
        Q_UNUSED(event);
        return false;
    }
    void mousePressEvent(QMouseEvent* event) override { event->ignore(); }
    void mouseMoveEvent(QMouseEvent* event) override { event->ignore(); }
    void mouseReleaseEvent(QMouseEvent* event) override { event->ignore(); }
    void mouseDoubleClickEvent(QMouseEvent* event) override { event->ignore(); }
    void keyPressEvent(QKeyEvent* event) override { event->ignore(); }
    void showEvent(QShowEvent* event) override
    {
        LiteWindow::showEvent(event);
        QTimer::singleShot(0, this, [this] {
            if (m_cover) {
                m_cover->setGeometry(rect());
                m_cover->raise();
            }
            raiseCloseButton();
        });
    }
    void resizeEvent(QResizeEvent* event) override
    {
        LiteWindow::resizeEvent(event);
        if (m_cover) {
            m_cover->setGeometry(rect());
            m_cover->raise();
        }
        raiseCloseButton();
    }

private:
    void raiseCloseButton()
    {
        for (WindowGlyphButton* button : findChildren<WindowGlyphButton*>()) {
            if (button->glyph() == WindowGlyphButton::Glyph::Close) {
                button->show();
                button->raise();
            } else {
                button->hide();
            }
        }
    }

    QSize m_forcedSize;
    QWidget* m_cover = nullptr;
};

// Bottom-right notification shown for in-game achievements.
class TROjan::AchievementToast final : public QWidget {
public:
    AchievementToast(const QString& titleText, const QString& bodyText,
                     QWidget* parent = nullptr)
        : QWidget(parent)
    {
        setWindowFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint
                       | Qt::WindowDoesNotAcceptFocus);
        setAttribute(Qt::WA_ShowWithoutActivating, true);
        setAttribute(Qt::WA_TranslucentBackground, true);
        setAttribute(Qt::WA_TransparentForMouseEvents, true);
        setFixedSize(420, 108);

        auto* icon = new QLabel(this);
        icon->setPixmap(QPixmap(QStringLiteral(":/res/icon.png"))
                            .scaled(56, 56, Qt::KeepAspectRatio, Qt::SmoothTransformation));
        icon->setGeometry(18, 26, 56, 56);
        icon->setAlignment(Qt::AlignCenter);

        auto* title = new QLabel(titleText, this);
        title->setStyleSheet(
            QStringLiteral("color:#f4f4f4;font-size:14px;font-weight:600;background:transparent;"));
        title->setGeometry(90, 20, 316, 24);

        auto* body = new QLabel(bodyText, this);
        body->setWordWrap(true);
        body->setStyleSheet(QStringLiteral("color:#b9bcc4;font-size:12px;background:transparent;"));
        body->setGeometry(90, 44, 316, 54);

        auto* output = new QAudioOutput(this);
        const int volume = qBound(10, appaudio::masterVolume(), 100);
        output->setVolume(float(volume) / 100.0f * 0.9f);
        auto* player = new QMediaPlayer(this);
        player->setAudioOutput(output);
        player->setSource(QUrl(QStringLiteral("qrc:/sounds/achievement.mp3")));
        player->play();
    }

    void showToast()
    {
        QScreen* screen = QGuiApplication::primaryScreen();
        const QRect avail = screen ? screen->availableGeometry() : QRect(0, 0, 1920, 1080);
        const QRect full = screen ? screen->geometry() : avail;
        const int x = avail.right() - width() - 16;
        const int yFinal = avail.bottom() - height() - 14;
        const int yStart = full.bottom() + 8;
        move(x, yStart);
        show();
        raise();
        QPointer<AchievementToast> self(this);
        auto* slide = new QPropertyAnimation(this, "pos", this);
        slide->setDuration(360);
        slide->setStartValue(QPoint(x, yStart));
        slide->setEndValue(QPoint(x, yFinal));
        slide->setEasingCurve(QEasingCurve::OutCubic);
        slide->start(QAbstractAnimation::DeleteWhenStopped);
        QTimer::singleShot(8000, this, [self, slide, x, yFinal] {
            Q_UNUSED(slide);
            if (!self)
                return;
            QScreen* scr = self->screen();
            const int yEnd = scr ? scr->geometry().bottom() + self->height() + 8
                                 : yFinal + self->height() + 40;
            auto* out = new QPropertyAnimation(self, "pos", self);
            out->setDuration(280);
            out->setStartValue(QPoint(x, yFinal));
            out->setEndValue(QPoint(x, yEnd));
            out->setEasingCurve(QEasingCurve::InCubic);
            QObject::connect(out, &QPropertyAnimation::finished, self, &QObject::deleteLater);
            out->start(QAbstractAnimation::DeleteWhenStopped);
        });
    }

protected:
    void paintEvent(QPaintEvent* event) override
    {
        Q_UNUSED(event);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);
        QPainterPath path;
        path.addRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 7.0, 7.0);
        painter.fillPath(path, QColor(24, 24, 27, 245));
        painter.setPen(QPen(QColor(62, 64, 70), 1.0));
        painter.drawPath(path);
    }
};

// Desktop mini-game: falling targets, hit feedback and editor buttons.
class TROjan::AttackGame final : public QObject {
public:
    explicit AttackGame() : QObject(qApp) {}
    ~AttackGame() override;
    void start();

private:
    struct SwarmEntry {
        QPointer<AttackWindow> window;
        QPointF pos;
        QPointF vel;
        QSize size;
    };
    struct GameButton {
        QPointer<QPushButton> button;
        QPointer<TrojButtonOverlay> overlay;
        bool wasEnabled = true;
        bool wasTransparent = false;
    };
    struct SpawnMark {
        qreal x = 0.0;
        qreal t = 0.0;
    };
    enum class HitPhase { Idle, Contact, Recover };

    void collectButtons();
    void restoreButtons();
    void extinguishNext();
    void tick();
    void updateSpawn(qreal dt);
    void updateMovement(qreal dt);
    void updateHitState(qreal dt, bool hitNow);
    void spawnOne();
    void recycleEntry(SwarmEntry& entry);
    void onWindowClosed(AttackWindow* window);
    bool cursorOverAnyWindow(QRectF* hitRect) const;
    void endGame(bool success);
    void finishIfDone();

    static constexpr qreal kGameDuration = 60.0;

    QTimer m_tick;
    QElapsedTimer m_clock;
    std::mt19937 m_rng{0x705A4u};
    QPointer<DesktopVeil> m_veil;
    QPointer<TrailOverlay> m_trail;
    QPointer<teEditorList> m_editorList;
    QVector<SwarmEntry> m_swarm;
    QVector<QPointer<AttackWindow>> m_pool;
    QVector<GameButton> m_buttons;
    QVector<SpawnMark> m_spawnMarks;
    QSize m_windowSize;
    QRectF m_screenRect;
    qreal m_lastTick = 0.0;
    qreal m_elapsed = 0.0;
    qreal m_spawnAcc = 0.0;
    qreal m_spawnGap = 0.07;
    int m_buttonsLeft = 0;
    bool m_spawning = false;
    bool m_ended = false;
    bool m_success = false;
    bool m_biteShown = false;
    bool m_buttonsRestored = false;
    HitPhase m_phase = HitPhase::Idle;
    qreal m_redness = 0.0;
    qreal m_animFrom = 0.0;
    qreal m_animT = 0.0;
    qreal m_cooldownT = 0.0;
    bool m_snapped = false;
};

TROjan::AttackGame::~AttackGame()
{
    m_tick.stop();
    if (m_trail)
        m_trail->finishMischief();
    if (m_veil)
        m_veil->dropVeil();
    restoreButtons();
    for (SwarmEntry& entry : m_swarm) {
        if (entry.window)
            entry.window->deleteLater();
    }
    m_swarm.clear();
    for (auto& window : m_pool) {
        if (window)
            window->deleteLater();
    }
    m_pool.clear();
}

void TROjan::AttackGame::start()
{
    QScreen* screen = QGuiApplication::primaryScreen();
    const QRect sg = screen ? screen->geometry() : QRect(0, 0, 1920, 1080);
    m_screenRect = QRectF(sg);
    m_windowSize = QSize(qMax(96, sg.width() / 6), qMax(64, sg.height() / 6));

    m_veil = new DesktopVeil;
    m_veil->raiseVeil();
    m_trail = new TrailOverlay;
    m_trail->startMischief();
    collectButtons();

    m_spawning = true;
    m_spawnAcc = m_spawnGap;
    m_clock.start();
    m_lastTick = 0.0;
    m_tick.setTimerType(Qt::PreciseTimer);
    m_tick.setInterval(16);
    connect(&m_tick, &QTimer::timeout, this, [this] { tick(); });
    m_tick.start();
}

void TROjan::AttackGame::collectButtons()
{
    teEditorList* editors = nullptr;
    for (QWidget* top : QApplication::topLevelWidgets()) {
        if (auto* found = top->findChild<teEditorList*>()) {
            editors = found;
            break;
        }
    }
    if (!editors)
        return;
    m_editorList = editors;
    QSet<QPushButton*> seen;
    QWidget* hostWindow = editors->window();
    for (teEditor* editor : editors->editorlist) {
        if (!editor)
            continue;
        for (EditorControl* control : editor->controls) {
            auto* button = dynamic_cast<QPushButton*>(control);
            if (!button || seen.contains(button))
                continue;
            if (button->window() != hostWindow || !button->isVisible())
                continue;
            seen.insert(button);
            GameButton entry;
            entry.button = button;
            entry.wasEnabled = button->isEnabled();
            entry.wasTransparent = button->testAttribute(Qt::WA_TransparentForMouseEvents);
            control->teDisconnect();
            button->blockSignals(true);
            button->setAttribute(Qt::WA_TransparentForMouseEvents, true);
            button->setEnabled(true);
            entry.overlay = new TrojButtonOverlay(button);
            m_buttons.push_back(entry);
        }
    }
    m_buttonsLeft = m_buttons.size();
}

void TROjan::AttackGame::restoreButtons()
{
    if (m_buttonsRestored)
        return;
    m_buttonsRestored = true;
    for (GameButton& entry : m_buttons) {
        if (entry.overlay) {
            entry.overlay->hide();
            entry.overlay->deleteLater();
        }
        if (entry.button) {
            entry.button->setEnabled(entry.wasEnabled);
            entry.button->setAttribute(Qt::WA_TransparentForMouseEvents, entry.wasTransparent);
            entry.button->blockSignals(false);
        }
    }
    m_buttons.clear();
    if (m_editorList && m_editorList->connectedList)
        m_editorList->readAll(m_editorList->connectedList);
}

void TROjan::AttackGame::extinguishNext()
{
    for (GameButton& entry : m_buttons) {
        if (entry.overlay && entry.overlay->isLit()) {
            entry.overlay->setLit(false);
            if (entry.button)
                entry.button->setEnabled(false);
            --m_buttonsLeft;
            return;
        }
    }
}

void TROjan::AttackGame::recycleEntry(SwarmEntry& entry)
{
    if (entry.window) {
        entry.window->hide();
        m_pool.push_back(entry.window);
    }
}

void TROjan::AttackGame::spawnOne()
{
    const qreal screenW = m_screenRect.width();
    const qreal screenH = m_screenRect.height();
    const qreal w = m_windowSize.width();
    const qreal h = m_windowSize.height();
    std::uniform_real_distribution<qreal> uni(0.0, 1.0);

    for (int i = m_spawnMarks.size() - 1; i >= 0; --i) {
        if (m_elapsed - m_spawnMarks.at(i).t > 1.0)
            m_spawnMarks.removeAt(i);
    }
    qreal sx = m_screenRect.left() + uni(m_rng) * screenW;
    for (int attempt = 0; attempt < 10; ++attempt) {
        bool clash = false;
        for (const SpawnMark& mark : m_spawnMarks) {
            if (qAbs(mark.x - sx) < w * 0.6 && (m_elapsed - mark.t) < 0.45) {
                clash = true;
                break;
            }
        }
        if (!clash)
            break;
        sx = m_screenRect.left() + uni(m_rng) * screenW;
    }
    m_spawnMarks.push_back({sx, m_elapsed});

    qreal theta = 0.0;
    if (sx < m_screenRect.center().x())
        theta = -uni(m_rng) * 90.0 * kTrojPi / 180.0;
    else
        theta = (180.0 + uni(m_rng) * 90.0) * kTrojPi / 180.0;
    const qreal speed = screenH * (0.30 + uni(m_rng) * 0.24);
    const QPointF vel(speed * std::cos(theta), -speed * std::sin(theta));
    const QPointF pos(sx - w * 0.5, m_screenRect.top() - h * uni(m_rng) * 0.20);

    AttackWindow* window = nullptr;
    if (!m_pool.isEmpty()) {
        window = m_pool.takeLast();
    } else {
        window = new AttackWindow(m_windowSize);
        if (window) {
            connect(window, &LiteWindow::closed, this,
                    [this, window] { onWindowClosed(window); });
        }
    }
    if (!window)
        return;
    SwarmEntry entry;
    entry.window = window;
    entry.pos = pos;
    entry.vel = vel;
    entry.size = m_windowSize;
    window->setRedness(m_redness);
    window->move(qRound(pos.x()), qRound(pos.y()));
    window->show();
    window->raise();
    m_swarm.push_back(entry);
}

void TROjan::AttackGame::onWindowClosed(AttackWindow* window)
{
    for (int i = 0; i < m_swarm.size(); ++i) {
        if (m_swarm.at(i).window != window)
            continue;
        m_swarm.removeAt(i);
        if (window)
            m_pool.push_back(window);
        if (!m_ended && !m_biteShown) {
            m_biteShown = true;
            auto* toast = new AchievementToast(
                QStringLiteral("Bite Back!!!"),
                QStringLiteral("Successfully closed a window during the trojan invasion"));
            toast->showToast();
        }
        return;
    }
}

void TROjan::AttackGame::updateSpawn(qreal dt)
{
    constexpr int kMaxAlive = 24;
    if (m_swarm.size() >= kMaxAlive) {
        m_spawnAcc = 0.0;
        return;
    }
    m_spawnAcc += dt;
    while (m_spawnAcc >= m_spawnGap && m_swarm.size() < kMaxAlive) {
        m_spawnAcc -= m_spawnGap;
        spawnOne();
        std::uniform_real_distribution<qreal> gapDist(0.05, 0.11);
        m_spawnGap = gapDist(m_rng);
    }
}

void TROjan::AttackGame::updateMovement(qreal dt)
{
    for (int i = m_swarm.size() - 1; i >= 0; --i) {
        SwarmEntry& entry = m_swarm[i];
        if (!entry.window) {
            m_swarm.removeAt(i);
            continue;
        }
        entry.pos += entry.vel * dt;
        entry.window->move(qRound(entry.pos.x()), qRound(entry.pos.y()));
        const QRectF bounds(entry.pos, QSizeF(entry.size));
        if (!bounds.intersects(m_screenRect)) {
            recycleEntry(entry);
            m_swarm.removeAt(i);
        }
    }
}

bool TROjan::AttackGame::cursorOverAnyWindow(QRectF* hitRect) const
{
    const QPoint cursor = QCursor::pos();
    for (const SwarmEntry& entry : m_swarm) {
        if (!entry.window)
            continue;
        const QRect g = entry.window->geometry();
        if (g.contains(cursor)) {
            if (hitRect)
                *hitRect = QRectF(g);
            return true;
        }
    }
    return false;
}

void TROjan::AttackGame::updateHitState(qreal dt, bool hitNow)
{
    constexpr qreal kRiseDur = 0.30;
    constexpr qreal kCooldown = 0.10;
    auto enterContact = [this](qreal from, bool freshTouch) {
        m_phase = HitPhase::Contact;
        m_redness = from;
        m_animFrom = from;
        m_animT = 0.0;
        m_cooldownT = 0.0;
        m_snapped = false;
        extinguishNext();
        if (freshTouch && m_trail)
            m_trail->beginEmission(3.0);
    };
    // Consume the whole elapsed step at once, so a slow paint frame cannot
    // stretch the cooldown or the hit cadence.
    qreal remaining = dt;
    int guard = 0;
    while (remaining > 1e-9 && guard++ < 20000) {
        switch (m_phase) {
        case HitPhase::Idle:
            if (!hitNow) {
                m_redness = 0.0;
                remaining = 0.0;
            } else {
                enterContact(0.0, true);
            }
            break;
        case HitPhase::Contact: {
            if (!hitNow) {
                m_phase = HitPhase::Recover;
                break;
            }
            const qreal cdLeft = qMax(0.0, kCooldown - m_cooldownT);
            const qreal animLeft = m_snapped ? remaining : qMax(0.0, kRiseDur - m_animT);
            qreal step = qMin(remaining, qMin(cdLeft, animLeft));
            if (step < 0.0)
                step = 0.0;
            if (step > 0.0) {
                m_cooldownT += step;
                if (!m_snapped)
                    m_animT += step;
                remaining -= step;
                if (!m_snapped) {
                    const qreal p = qBound(0.0, m_animT / kRiseDur, 1.0);
                    m_redness = m_animFrom + (1.0 - m_animFrom) * p;
                    if (p >= 1.0) {
                        m_redness = 1.0;
                        m_snapped = true;
                    }
                } else {
                    m_redness = 1.0;
                }
            }
            if (m_cooldownT >= kCooldown - 1e-9) {
                m_cooldownT -= kCooldown;
                if (m_cooldownT < 0.0)
                    m_cooldownT = 0.0;
                // Re-triggered after the cooldown: snap to full red, no animation.
                m_redness = 1.0;
                m_snapped = true;
                extinguishNext();
                if (remaining <= 1e-9)
                    remaining = 0.0;
                break;
            }
            if (!m_snapped && m_animT >= kRiseDur - 1e-9) {
                m_redness = 1.0;
                m_snapped = true;
            }
            if (remaining > 1e-9 && step <= 0.0)
                remaining = 0.0;
            break;
        }
        case HitPhase::Recover:
            if (hitNow) {
                enterContact(m_redness, true);
            } else {
                const qreal timeToZero = m_redness * 0.30;
                if (remaining >= timeToZero) {
                    remaining -= timeToZero;
                    m_redness = 0.0;
                    m_phase = HitPhase::Idle;
                } else {
                    m_redness -= remaining / 0.30;
                    remaining = 0.0;
                }
            }
            break;
        }
    }
    m_redness = qBound(0.0, m_redness, 1.0);
    for (SwarmEntry& entry : m_swarm) {
        if (entry.window)
            entry.window->setRedness(m_redness);
    }
}

void TROjan::AttackGame::endGame(bool success)
{
    if (m_ended)
        return;
    m_ended = true;
    m_success = success;
    m_spawning = false;
    if (m_trail)
        m_trail->finishMischief();
    m_trail = nullptr;
    if (m_veil)
        m_veil->dropVeil();
    m_veil = nullptr;
    restoreButtons();
    createFloatingLabel(nullptr, QStringLiteral("trojan has left your computer"));
    if (success) {
        const bool newYear = trojIsNewYearEdition();
        auto* toast = new AchievementToast(
            newYear ? QStringLiteral("Happy New Year!")
                    : QStringLiteral("April Fools' Day, happy!"),
            newYear ? QStringLiteral("Wishing you a wonderful continuation of wonderful things. "
                                     "Best wishes, best regards, and best congratulations.")
                    : QStringLiteral("Know the Kingdom, Phylum, Class, Order, Family, Genus, "
                                     "Species of Computers?"));
        toast->showToast();
    }
}

void TROjan::AttackGame::finishIfDone()
{
    if (!m_ended || !m_swarm.isEmpty())
        return;
    m_tick.stop();
    for (auto& window : m_pool) {
        if (window) {
            window->hide();
            window->deleteLater();
        }
    }
    m_pool.clear();
    deleteLater();
}

void TROjan::AttackGame::tick()
{
    const qreal now = m_clock.nsecsElapsed() / 1e9;
    qreal dt = now - m_lastTick;
    m_lastTick = now;
    if (dt < 0.0)
        dt = 0.0;
    else if (dt > 0.75)
        dt = 0.75;
    m_elapsed += dt;

    if (m_spawning && !m_ended) {
        updateSpawn(dt);
        if (m_elapsed >= kGameDuration)
            endGame(m_buttonsLeft > 0);
    }
    updateMovement(dt);

    QRectF hitRect;
    const bool hitNow = !m_ended && cursorOverAnyWindow(&hitRect);
    updateHitState(dt, hitNow);
    if (m_trail)
        m_trail->setBursting(hitNow, hitRect);

    if (!m_ended && !m_buttons.isEmpty() && m_buttonsLeft <= 0)
        endGame(false);
    finishIfDone();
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

    QTimer::singleShot(2000, qApp, [] {
        auto* trap = new EggWindow;
        trap->setResolutionHandler([](bool clickedDownload, SteadyTime clickedAt) {
            if (clickedDownload) {
                TROjan::youDownloadedTheTotallyRealAntivirus(clickedAt);
                return;
            }

            TROjan::unleashTheGlitchApocalypse();
        });
        trap->openThePurpleTrap();
    });
}

void TROjan::unleashTheGlitchApocalypse()
{
    auto* glitch = new GlitchWindow;
    glitch->startTheDoomClock([] {
        TROjan::startTheDesktopInvasion();
    });
}

void TROjan::startTheDesktopInvasion()
{
    auto* game = new AttackGame;
    game->start();
}
