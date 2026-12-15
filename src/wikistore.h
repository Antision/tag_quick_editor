#ifndef WIKISTORE_H
#define WIKISTORE_H

/**
 * @file wikistore.h
 * @brief The tag wiki records and their page/image cache (S13/WIKI-03).
 *
 * Two very different kinds of data live here:
 *  - the record (aliases / shown aliases / definition) is small and lives next
 *    to tag.tag as `wiki.json` unless the user chooses "memory only";
 *  - the rendered page + its thumbnails are large, so they go to the configured
 *    cache directory (or are kept in memory, or not kept at all).
 */

#include <QHash>
#include <QImage>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVector>

enum class WikiCacheMode {
    Disk = 0,       ///< thumbnails under <cacheDir>/wiki/thumbs/
    Memory = 1,     ///< thumbnails runtime only, never written to disk
    Off = 2         ///< thumbnails are fetched every time a page needs them
};

struct WikiSettings {
    WikiCacheMode cacheMode = WikiCacheMode::Disk;
    /// Base directory; empty means <appDir>/cache. The actual cache goes to
    /// <cacheDir>/wiki so clearing it can never remove a user directory.
    QString cacheDir;
    bool fetchImages = true;
    bool clearCacheOnExit = false;
    QString userId = QStringLiteral("1229128");
    QString apiKey;
    /// Empty means "use the system proxy"; a user-specific proxy is set in the
    /// wiki manager instead of assuming one local port for everybody.
    QString proxy;
};

extern WikiSettings wikiSettings;

/// One image referenced by a wiki page. `token` is the local file name
/// (`img_<hash>.<ext>`); `url` is where Danbooru serves it from.
struct WikiImageRef {
    QString url;
    QString token;
};

struct WikiRecord {
    QString tag;
    QString title;
    QStringList aliases;
    QStringList shownAliases;
    QString definitionDtext;
    QString definitionHtml;
    /// The complete rendered wiki introduction (sanitized HTML, absolute image
    /// links). Stored next to tag.tag so a local cache can be rendered offline.
    QString pageHtml;
    /// The Danbooru wiki page this record came from (used as the render base).
    QString sourceUrl;
    /// Source URL and local token of every image referenced by pageHtml.
    QVector<WikiImageRef> images;
    bool hasFullWiki = false;
    QString fetchedAt;
    QString updatedAt;
    QString category;
};

/// The rendered page and the images it references (keyed by file name).
struct WikiCachedPage {
    QString html;
    QHash<QString,QImage> images;
    /// Local token -> original image URL (to load a thumbnail that is missing).
    QHash<QString,QString> tokenUrls;
    /// Base URL the page's relative links resolve against.
    QString baseUrl;
    /// The page heading and aliases rendered above the wiki body.
    QString title;
    QStringList aliases;
    bool isValid() const { return !html.isEmpty(); }
};

/// Normalises a tag for record lookup (spaces, case).
QString wikiKey(const QString& tag);
/// The Danbooru API spelling (spaces become underscores).
QString wikiApiTitle(const QString& tag);
/// A file-system safe component (tag names may contain ':', '/', ...).
QString wikiSafeComponent(const QString& text);
/// <appDir>/cache when no explicit directory is configured.
QString effectiveWikiCacheDir();
/// <effectiveWikiCacheDir()>/wiki.
QString wikiPageCacheRoot();

class WikiStore
{
public:
    static WikiStore& instance();

    void load();
    bool save();
    QString recordFilePath() const;

    const WikiRecord* record(const QString& tag) const;
    WikiRecord* record(const QString& tag);
    QVector<WikiRecord> records() const;
    QStringList tags() const;
    bool hasRecord(const QString& tag) const;
    void storeRecord(const WikiRecord& record);
    void removeRecord(const QString& tag);
    void setShownAliases(const QString& tag,const QStringList& shown);
    QStringList shownAliasesFor(const QString& tag) const;
    /// Up to `limit` alias pills for the tag row; empty when there is no record
    /// or the user hid every alias.
    QStringList visibleAliases(const QString& tag,int limit) const;

    QString tagCacheDir(const QString& tag) const;
    bool hasCachedPage(const QString& tag) const;
    bool loadCachedPage(const QString& tag,WikiCachedPage* out) const;
    /// Builds the render page (with local image tokens) from one record.
    WikiCachedPage makePage(const WikiRecord& record) const;
    /// Thumbnail storage helpers (shared by all pages).
    QString thumbnailDir() const;
    QString imageTokenForUrl(const QString& url) const;
    QString imagePath(const QString& token) const;
    bool imageAvailable(const QString& token) const;
    QImage loadImage(const QString& token) const;
    void storeImage(const QString& token,const QString& url,const QImage& image);
    /// Keeps draft thumbnails alive while an editor holds unsaved records.
    void pinImages(const QVector<WikiImageRef>& images);
    void clearPinnedImages();
    /// Deletes every thumbnail that no stored record references any more.
    void collectGarbage();
    void clearPageCache();
    void clearMemoryCache();
    void clearDiskCache();

private:
    WikiStore()=default;
    QHash<QString,WikiRecord> m_records;
    QHash<QString,WikiCachedPage> m_memoryPages;
    QHash<QString,QImage> m_memoryImages;
    QSet<QString> m_pinnedTokens;
    bool m_loaded=false;
};

#endif // WIKISTORE_H
