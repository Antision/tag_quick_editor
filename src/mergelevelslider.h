/*
 * mergelevelslider.h - the 0-3 automatic merge level slider above the picture
 * list.
 *
 * Drawn by hand so it stays slim (32 px) while the groove shows the whole
 * scale: program purple (level 0) through blue and cyan to program green
 * (level 3). The handle takes the colour of its stop.
 */
#pragma once
#include <QSlider>
#include <QEnterEvent>
#include <QMouseEvent>

class MergeLevelSlider : public QSlider
{
public:
    explicit MergeLevelSlider(QWidget* parent=nullptr);

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

    /// Short English name of a level ("Duplicates only", ...).
    static QString levelName(int level);
    /// One-sentence English explanation of what the level does.
    static QString levelDescription(int level);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    QRectF grooveRect() const;
    qreal handleCenterX() const;
    qreal stopX(int level) const;
    int levelAt(int x) const;
    void updateTooltip();

    bool m_dragging=false;
    bool m_hover=false;
};
