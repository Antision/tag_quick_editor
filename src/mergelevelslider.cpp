#include "mergelevelslider.h"
#include "pch.h"

#include <QEnterEvent>
#include <QLinearGradient>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>

namespace {
constexpr int kHeight = 32;
constexpr int kHorizontalMargin = 12;
constexpr int kTrackTop = 7;
constexpr int kTrackHeight = 6;
constexpr qreal kHandleRadius = 7.0;

/// Track and handle colour of a level stop: purple -> blue -> cyan -> green.
QColor levelColor(int level)
{
    static const QColor colors[] = {
        QColor(0x6a, 0x2b, 0xff),   // 0 purple (program purple)
        QColor(0x2f, 0x82, 0xff),   // 1 blue
        QColor(0x18, 0xd4, 0xe6),   // 2 cyan
        QColor(0x0a, 0xf5, 0x81),   // 3 program green
    };
    return colors[qBound(0,level,3)];
}
}

MergeLevelSlider::MergeLevelSlider(QWidget* parent)
    : QSlider(Qt::Horizontal,parent)
{
    setRange(0,3);
    setSingleStep(1);
    setPageStep(1);
    setTickInterval(1);
    setTickPosition(QSlider::NoTicks);
    setFixedHeight(kHeight);
    setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
    setFocusPolicy(Qt::StrongFocus);
    setAccessibleName(QStringLiteral("Merge level"));
    setMouseTracking(true);
    connect(this,&QSlider::valueChanged,this,[this]{
        updateTooltip();
        update();
    });
    updateTooltip();
}

QSize MergeLevelSlider::sizeHint() const
{
    return QSize(220,kHeight);
}

QSize MergeLevelSlider::minimumSizeHint() const
{
    return QSize(120,kHeight);
}

QString MergeLevelSlider::levelName(int level)
{
    switch(qBound(0,level,3)){
    case 0: return QStringLiteral("Duplicates only");
    case 1: return QStringLiteral("Danbooru-safe");
    case 2: return QStringLiteral("Standard");
    case 3: return QStringLiteral("Aggressive");
    }
    return QString();
}

QString MergeLevelSlider::levelDescription(int level)
{
    switch(qBound(0,level,3)){
    case 0:
        return QStringLiteral("Only duplicate tags are removed; underscores become spaces and escaped parentheses are unescaped.");
    case 1:
        return QStringLiteral("Only merges Danbooru can infer back: a base garment into a derived one, implicit tags, and xxx clothes into a garment with the same modifier.");
    case 2:
        return QStringLiteral("Single-person clothes, hair and eyes merge freely within their family; multi-person pictures keep the group rule.");
    case 3:
        return QStringLiteral("Multi-person merges are unrestricted, and xxx headwear/footwear/legwear merge into matching garments.");
    }
    return QString();
}

void MergeLevelSlider::updateTooltip()
{
    setAccessibleDescription(levelDescription(value()));
    setToolTip(QStringLiteral("Merge level %1 - %2\n%3")
                   .arg(value()).arg(levelName(value()),levelDescription(value())));
}

QRectF MergeLevelSlider::grooveRect() const
{
    return QRectF(kHorizontalMargin,kTrackTop,
                  qMax(1,width()-2*kHorizontalMargin),kTrackHeight);
}

qreal MergeLevelSlider::stopX(int level) const
{
    const qreal span=qMax(1,width()-2*kHorizontalMargin);
    return kHorizontalMargin+span*qBound(0,level,3)/3.0;
}

qreal MergeLevelSlider::handleCenterX() const
{
    return stopX(value());
}

int MergeLevelSlider::levelAt(int x) const
{
    const qreal span=qMax(1,width()-2*kHorizontalMargin);
    const qreal ratio=(x-kHorizontalMargin)/span;
    return qBound(0,qRound(ratio*3.0),3);
}

void MergeLevelSlider::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing,true);

    // ---- groove: purple (0) -> blue (1) -> cyan (2) -> green (3) ----
    const QRectF groove=grooveRect();
    QPainterPath groovePath;
    groovePath.addRoundedRect(groove,kTrackHeight/2.0,kTrackHeight/2.0);
    QLinearGradient gradient(groove.topLeft(),groove.topRight());
    gradient.setColorAt(0.0,levelColor(0));
    gradient.setColorAt(1.0/3.0,levelColor(1));
    gradient.setColorAt(2.0/3.0,levelColor(2));
    gradient.setColorAt(1.0,levelColor(3));
    p.fillPath(groovePath,gradient);
    p.setPen(QPen(QColor(255,255,255,34),1.0));
    p.setBrush(Qt::NoBrush);
    p.drawPath(groovePath);

    const qreal cx=handleCenterX();
    const qreal cy=groove.center().y();
    const QColor active=levelColor(value());

    // Soft glow on hover/drag/focus.
    if(m_hover||m_dragging){
        QColor glow=active;
        glow.setAlpha(78);
        p.setPen(Qt::NoPen);
        p.setBrush(glow);
        p.drawEllipse(QPointF(cx,cy),kHandleRadius+4,kHandleRadius+4);
    }
    if(hasFocus()){
        QColor focus=active;
        focus.setAlpha(50);
        p.setPen(Qt::NoPen);
        p.setBrush(focus);
        p.drawEllipse(QPointF(cx,cy),kHandleRadius+5,kHandleRadius+5);
    }

    // Handle: colour of the current stop, white ring, small drop shadow.
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0,0,0,120));
    p.drawEllipse(QPointF(cx,cy+1.2),kHandleRadius,kHandleRadius);
    p.setBrush(active);
    p.setPen(QPen(QColor(255,255,255,235),1.6));
    p.drawEllipse(QPointF(cx,cy),kHandleRadius,kHandleRadius);

    // Stop numbers under the groove; the active level is bright and bold.
    QFont font=this->font();
    font.setPixelSize(9);
    for(int level=0;level<=3;++level){
        const bool current=(level==value());
        font.setBold(current);
        p.setFont(font);
        p.setPen(current?QColor(246,246,252):QColor(132,132,152));
        const QRectF labelRect(stopX(level)-8,18,16,kHeight-18);
        p.drawText(labelRect,Qt::AlignHCenter|Qt::AlignVCenter,QString::number(level));
    }
}

void MergeLevelSlider::mousePressEvent(QMouseEvent* event)
{
    if(event->button()!=Qt::LeftButton){
        QSlider::mousePressEvent(event);
        return;
    }
    m_dragging=true;
    setFocus(Qt::MouseFocusReason);
    setValue(levelAt(int(event->position().x())));
    event->accept();
}

void MergeLevelSlider::mouseMoveEvent(QMouseEvent* event)
{
    if(!m_dragging){
        QSlider::mouseMoveEvent(event);
        return;
    }
    setValue(levelAt(int(event->position().x())));
    event->accept();
}

void MergeLevelSlider::mouseReleaseEvent(QMouseEvent* event)
{
    if(event->button()==Qt::LeftButton&&m_dragging){
        m_dragging=false;
        setValue(levelAt(int(event->position().x())));
        update();
        event->accept();
        return;
    }
    QSlider::mouseReleaseEvent(event);
}

void MergeLevelSlider::enterEvent(QEnterEvent* event)
{
    m_hover=true;
    update();
    QSlider::enterEvent(event);
}

void MergeLevelSlider::leaveEvent(QEvent* event)
{
    m_hover=false;
    update();
    QSlider::leaveEvent(event);
}
