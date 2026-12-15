#ifndef WIKITEXT_H
#define WIKITEXT_H

/**
 * @brief Pure helpers for the wiki feature: DText fallback, HTML cleaning,
 *        image/link extraction and the page wrapper.
 */

#include <QHash>
#include <QString>
#include <QStringList>
#include <QUrl>

namespace wikitools {

/// Title of a Danbooru wiki page when `url` points at /wiki_pages/<title>.
/// Empty for every other link (those open as ordinary web tabs).
QString wikiTagFromUrl(const QUrl& url);
/// Numeric post id when `url` points at /posts/<id>; empty for every other URL.
QString wikiPostIdFromUrl(const QUrl& url);

/// Resolves a possibly relative URL against Danbooru.
QUrl absoluteUrl(const QString& raw,const QUrl& base);

/// Removes script/style/event-handler/javascript: content (WIKI-04).
QString sanitizeHtml(const QString& html);
/// Inner HTML of the element whose id is `id` (the wiki page body). Empty when
/// there is no such element.
QString elementInnerHtml(const QString& html,const QString& id);
/// Inner HTML of the document's body (the whole document when it has none).
QString bodyInnerHtml(const QString& html);

/// The built-in minimal DText converter used when dtext_preview fails.
QString dtextToHtml(const QString& dtext);

/// Wraps an HTML fragment in the dark page shell the render view shows.
QString wrapPageHtml(const QString& bodyHtml);

/// Unique <img src="..."> values, in document order.
QStringList imageSources(const QString& html);
/// Absolute image URL -> Danbooru post URL for <a href="/posts/..."> wrappers.
QHash<QString,QString> imagePostUrls(const QString& html,const QString& baseUrl);

    /// Replaces <img src> values found in `mapping` (original URL -> cache token).
QString rewriteImageSources(const QString& html,const QHash<QString,QString>& mapping);
/// Turns Danbooru's <media-gallery> example blocks into a compact table of
/// equally sized thumbnails (the renderer has no CSS grid).
QString formatWikiBody(const QString& bodyHtml,int columns=4,int maxImagePx=140);

} // namespace wikitools

#endif // WIKITEXT_H
