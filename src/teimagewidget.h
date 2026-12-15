#ifndef TEIMAGEWIDGET_H
#define TEIMAGEWIDGET_H

#include "imageview.h"
#include "tesignalwidget.h"     // applyLiteWindowStyle()

#include <QEvent>
#include <QKeyEvent>

/**
 * @brief tqe's preview window: the shared ImageView with tqe's window look.
 *
 * The canvas and the window live in common/imageview now; only the stylesheet is
 * program-specific, so this class exists just to apply it.
 *
 * Keyboard semantics are tqe's own (2026-12-13, unified with the main window):
 * Left/Right switch the picture, but Up/Down belong to the tag list cursor and
 * Ctrl+C copies the displayed tag list - the base ImageView maps every arrow to
 * prev/next, so this class intercepts before the base sees anything.
 */
class teImageWidget : public ImageView {
    Q_OBJECT
public:
    explicit teImageWidget(QWidget *parent = nullptr)
        : ImageView(parent)
    {
        applyLiteWindowStyle(this);
        // The canvas is the widget that holds focus once the user clicked into
        // the picture; its keyPressEvent consumes every arrow, so the filter
        // (which runs before it) is the only place to intercept.
        if (auto* canvas = findChild<ImageViewCanvas*>())
            canvas->installEventFilter(this);
    }

    /// The preview is a viewer beside the window, not a prompt: opening it must
    /// not take the keyboard away from the tag lists (2026-12-14). Clicking into
    /// it still focuses it, and its arrows then work as before.
    bool activatesOnShow() const override { return false; }

    void keyPressEvent(QKeyEvent *event) override
    {
        if (handleNavKey(event))
            return;
        ImageView::keyPressEvent(event);
    }

    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (event->type() == QEvent::KeyPress
            && handleNavKey(static_cast<QKeyEvent*>(event)))
            return true;
        return ImageView::eventFilter(watched, event);
    }

signals:
    /// Up/Down: the visible tag list moves its cursor (MainWindow forwards).
    void upArrowPressed();
    void downArrowPressed();
    /// Ctrl+C: copy the selection of the displayed tag list.
    void copyRequested();

private:
    /// The unified mapping. True when the key was one of the four.
    bool handleNavKey(QKeyEvent *event)
    {
        // Only the window the user is actually working in owns the arrows. The
        // preview tool window can receive key events while the main window is
        // still the active one (the serialised key log: native pass with the
        // inline editor focused, yet the tag list moved - the keys reached this
        // canvas). Never drive the tag list / picture switch from an inactive
        // preview - 2026-12-15.
        if (!isActiveWindow())
            return false;
        switch (event->key()) {
        case Qt::Key_Left:
            event->accept();
            emit prevImage();
            return true;
        case Qt::Key_Right:
            event->accept();
            emit nextImage();
            return true;
        case Qt::Key_Up:
            event->accept();
            emit upArrowPressed();
            return true;
        case Qt::Key_Down:
            event->accept();
            emit downArrowPressed();
            return true;
        case Qt::Key_C:
            if (event->modifiers() & Qt::ControlModifier) {
                event->accept();
                emit copyRequested();
                return true;
            }
            return false;
        default:
            return false;
        }
    }
};

#endif // TEIMAGEWIDGET_H
