#ifndef WIKISERVICE_H
#define WIKISERVICE_H

/**
 * @brief Fetches Danbooru wiki pages and keeps the local caches consistent.
 *
 * A fetch always stores the complete rendered introduction (sanitized HTML with
 * absolute image links) in the record next to tag.tag. Thumbnails are downloaded
 * separately, reused when their URL has not changed, and garbage-collected when
 * no record references them any more.
 */

#include "wikistore.h"

#include <QImage>
#include <QObject>
#include <QString>

#include <functional>
#include <memory>

class QUrl;

struct WikiFetchResult {
    WikiRecord record;
    WikiCachedPage page;
    bool hasPage = false;
};

struct WikiFetchContext;

class WikiService : public QObject
{
    Q_OBJECT
public:
    using Callback=std::function<void(bool ok,const WikiFetchResult& result,const QString& error)>;
    using ImageCallback=std::function<void(const QImage& image)>;

    static WikiService& instance();
    /// `fullPage` downloads the page's thumbnails (when they are not already
    /// cached). `knownImages` are images an open tab already holds; unchanged
    /// URLs are reused from there even in no-cache mode.
    void fetch(const QString& tag,bool fullPage,Callback done,
               const QHash<QString,QImage>& knownImages={},bool persist=true);
    /// Accepts either a tag or a Danbooru wiki URL (including a numeric page id).
    void fetchSource(const QString& input,bool fullPage,Callback done,bool persist=true);
    /// Fetches one Danbooru post and caches its resized image (or the cached
    /// original when it is already available).
    void fetchPost(const QString& postId,Callback done);
    /// Downloads and caches the post's original, dropping the resized reference.
    void fetchPostOriginal(const QString& postId,Callback done);
    /// Loads one thumbnail, from cache when available and from Danbooru when not.
    void ensureImage(const QString& token,const QString& url,ImageCallback done);

signals:
    /// Emitted while at least one wiki page request is in flight.
    void busyChanged(bool busy);

private:
    struct Pending {
        bool fullPage=false;
        QHash<QString,QImage> knownImages;
        QVector<Callback> callbacks;
    };
    WikiService()=default;
    void start(std::shared_ptr<WikiFetchContext> ctx);
    void startWeb(const QUrl& url,bool fullPage,const QString& pendingKey,bool persist);
    void fetchAliases(std::shared_ptr<WikiFetchContext> ctx);
    void buildDefinition(std::shared_ptr<WikiFetchContext> ctx);
    void fetchMissingImages(std::shared_ptr<WikiFetchContext> ctx,const WikiRecord& record);
    void finish(const QString& pendingKey,bool ok,const WikiFetchResult& result,
                const QString& error);
    void updateBusy();

    QHash<QString,Pending> m_pending;
    QHash<QString,QVector<ImageCallback>> m_imageWaiters;
    bool m_busy=false;
};

#endif // WIKISERVICE_H
