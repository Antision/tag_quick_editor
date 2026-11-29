#ifndef PICTUREPATHPREVIEW_H
#define PICTUREPATHPREVIEW_H

/**
 * @file picturepathpreview.h
 * @brief The relative-path bubble that follows the pointer over the picture list.
 *
 * It sits at the right edge of the **picture list** (the list it describes - not
 * at the tag list, whose own editor popup lives there), is nearly opaque, and is
 * transparent for input: the pointer keeps working on the picture list
 * underneath it. Moving the pointer off the list hides it immediately
 * (`hoverLeft`), because the bubble is an aid, not something to dismiss.
 */

#include "litewidget.h"

class QLabel;

class PicturePathPreview : public LiteWidget
{
    Q_OBJECT
public:
    explicit PicturePathPreview(QWidget* parent = nullptr);

    /**
     * @brief Shows `relativePath` with its top-left near `anchor`.
     *
     * `anchor` is a global position; the bubble is clamped into the screen that
     * contains it, so a list at the right edge still shows the whole text.
     */
    void showPath(const QString& relativePath, const QPoint& anchor);
    void hideNow();

private:
    QLabel* m_label = nullptr;
};

#endif // PICTUREPATHPREVIEW_H
