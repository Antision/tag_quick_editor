#ifndef SECONDARYCAPTION_H
#define SECONDARYCAPTION_H

#include <QFontMetrics>
#include <QString>
#include <QStringList>

/**
 * @brief How a SecondaryButton's caption is broken into lines.
 *
 * A multi-tag capture uses the width the button is given: as many tags per
 * line as fit, up to `maxLines` lines, and only then falls back to an ellipsis
 * in the middle instead of stopping at "<first tag> …".
 *
 * The elision is a *middle* one, not a tail one: the first and the last tags
 * carry the meaning ("1girl, solo, …, from behind"), and keeping a prefix plus a
 * suffix says more than keeping only the prefix.
 */
struct CaptionLayout
{
    QStringList lines;      ///< the text of each line, already wrapped
    int shownTags = 0;      ///< tags that are readable (the elided ones are not)
    bool elided = false;

    int lineCount() const { return int(lines.size()); }
};

/**
 * @brief Lays `tags` out for a button `width` wide and `maxLines` tall.
 *
 * Pure: the regression check asserts the wrapping and the middle elision without
 * a window. `width <= 0` yields an empty layout (the widget has not been sized
 * yet), and an empty tag list yields an empty layout as well - the caller shows
 * its placeholder in that case.
 */
CaptionLayout layoutCaption(const QStringList& tags, const QFontMetrics& metrics,
                            int width, int maxLines);

/**
 * @brief Label for a menu button representing more than one captured tag.
 *
 * `text` is the captured labels joined for display (for example
 * "stomach, navel"). The result always ends in an ellipsis: when everything
 * fits it is `text…`; when it does not, the text is cut at the right so that
 * as much of the following tag as the button width allows stays visible
 * before the ellipsis (even one or two letters of the second tag).
 */
QString fitEllipsizedLabel(const QString& text, const QFontMetrics& metrics, int width);

#endif // SECONDARYCAPTION_H
