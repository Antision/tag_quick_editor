#include "wikistore.h"
#include "log.h"
#include "wikitext.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QUrl>

#include <algorithm>

WikiSettings wikiSettings;

QString wikiKey(const QString& tag)
{
    QString key=tag.trimmed();
    key.replace(QLatin1Char('_'),QLatin1Char(' '));
    return key.toLower();
}

QString wikiApiTitle(const QString& tag)
{
    QString title=tag.trimmed();
    title.replace(QLatin1Char(' '),QLatin1Char('_'));
    return title;
}

QString wikiSafeComponent(const QString& text)
{
    QString out=text.trimmed();
    static const QRegularExpression bad(QStringLiteral(R"([<>:"/\\|?*\x00-\x1f])"));
    out.replace(bad,QStringLiteral("_"));
    while(out.endsWith(QLatin1Char('.'))||out.endsWith(QLatin1Char(' ')))
        out.chop(1);
    if(out.isEmpty())
        out=QStringLiteral("tag");
    if(out.size()>90){
        // Keep a short suffix so two long names sharing a prefix stay distinct.
        const quint32 hash=quint32(qHash(out));
        out=out.left(80)+QStringLiteral("_%1").arg(hash,8,16,QLatin1Char('0'));
    }
    return out;
}

QString effectiveWikiCacheDir()
{
    const QString configured=wikiSettings.cacheDir.trimmed();
    if(!configured.isEmpty())
        return QDir::cleanPath(configured);
    return QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("cache"));
}

QString wikiPageCacheRoot()
{
    return QDir(effectiveWikiCacheDir()).filePath(QStringLiteral("wiki"));
}

namespace {
QJsonArray stringArray(const QStringList& values)
{
    QJsonArray out;
    for(const QString& value:values)
        out.append(value);
    return out;
}

QStringList stringList(const QJsonValue& value)
{
    QStringList out;
    for(const QJsonValue& item:value.toArray()){
        const QString text=item.toString();
        if(!text.isEmpty())
            out.append(text);
    }
    return out;
}

bool safeToken(const QString& token)
{
    if(token.isEmpty()||token.size()>120)
        return false;
    static const QRegularExpression safe(QStringLiteral(R"(^[A-Za-z0-9_.-]+$)"));
    return safe.match(token).hasMatch();
}
} // namespace

WikiStore& WikiStore::instance()
{
    static WikiStore store;
    return store;
}

QString WikiStore::recordFilePath() const
{
    return QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("wiki.json"));
}

void WikiStore::load()
{
    m_records.clear();
    m_posts.clear();
    QFile file(recordFilePath());
    if(!file.open(QIODevice::ReadOnly)){
        m_loaded=true;
        collectGarbage();
        return;
    }
    QJsonParseError error{};
    const QJsonDocument doc=QJsonDocument::fromJson(file.readAll(),&error);
    file.close();
    if(error.error!=QJsonParseError::NoError||!doc.isObject()){
        telog(QStringLiteral("[wiki] failed to read wiki.json: %1").arg(error.errorString()));
        m_loaded=true;
        collectGarbage();
        return;
    }
    auto parseRecord=[this](const QJsonObject& obj,const QString& fallbackTag,bool post){
        WikiRecord record;
        record.tag=obj.value(QStringLiteral("tag")).toString(fallbackTag);
        if(post&&!record.tag.startsWith(QStringLiteral("post:")))
            record.tag=fallbackTag;
        record.title=obj.value(QStringLiteral("title")).toString();
        record.aliases=stringList(obj.value(QStringLiteral("aliases")));
        record.shownAliases=stringList(obj.value(QStringLiteral("shown_aliases")));
        record.definitionDtext=obj.value(QStringLiteral("definition_dtext")).toString();
        record.definitionHtml=obj.value(QStringLiteral("definition_html")).toString();
        record.pageHtml=obj.value(QStringLiteral("page_html")).toString();
        if(record.pageHtml.isEmpty())
            record.pageHtml=record.definitionHtml;
        record.category=obj.value(QStringLiteral("category")).toString();
        if(post&&record.category.isEmpty())
            record.category=QStringLiteral("post");
        record.sourceUrl=obj.value(QStringLiteral("source_url")).toString();
        if(record.sourceUrl.isEmpty()&&record.category==QStringLiteral("post")){
            QString id=record.tag;
            if(id.startsWith(QStringLiteral("post:")))
                id.remove(0,5);
            if(!id.isEmpty())
                record.sourceUrl=QStringLiteral("https://danbooru.donmai.us/posts/")+id;
        }
        if(record.sourceUrl.isEmpty()&&!record.pageHtml.isEmpty())
            record.sourceUrl=QStringLiteral("https://danbooru.donmai.us/wiki_pages/")
                             +wikiApiTitle(record.tag);
        for(const QJsonValue& imageValue:obj.value(QStringLiteral("images")).toArray()){
            const QJsonObject image=imageValue.toObject();
            WikiImageRef ref;
            ref.url=image.value(QStringLiteral("url")).toString();
            ref.token=image.value(QStringLiteral("token")).toString();
            ref.postUrl=image.value(QStringLiteral("post_url")).toString();
            if(ref.token.isEmpty()&&!ref.url.isEmpty())
                ref.token=imageTokenForUrl(ref.url);
            if(!ref.url.isEmpty()||!ref.token.isEmpty())
                record.images.append(ref);
        }
        record.hasFullWiki=obj.value(QStringLiteral("has_full_wiki")).toBool();
        record.fetchedAt=obj.value(QStringLiteral("fetched_at")).toString();
        record.updatedAt=obj.value(QStringLiteral("updated_at")).toString();
        record.postJson=obj.value(QStringLiteral("post_json")).toString();
        if(record.category!=QStringLiteral("post")&&!record.pageHtml.isEmpty()){
            const QString base=record.sourceUrl.isEmpty()
                ?QStringLiteral("https://danbooru.donmai.us/"):record.sourceUrl;
            const QHash<QString,QString> postUrls=wikitools::imagePostUrls(record.pageHtml,base);
            for(WikiImageRef& ref:record.images)
                if(ref.postUrl.isEmpty())
                    ref.postUrl=postUrls.value(ref.url);
        }
        // A record written before shown_aliases existed shows every alias.
        if(!obj.contains(QStringLiteral("shown_aliases")))
            record.shownAliases=record.aliases;
        return record;
    };
    const QJsonObject tags=doc.object().value(QStringLiteral("tags")).toObject();
    for(auto it=tags.begin();it!=tags.end();++it){
        const WikiRecord record=parseRecord(it.value().toObject(),it.key(),false);
        m_records.insert(wikiKey(record.tag),record);
    }
    const QJsonObject posts=doc.object().value(QStringLiteral("posts")).toObject();
    for(auto it=posts.begin();it!=posts.end();++it){
        const WikiRecord record=parseRecord(it.value().toObject(),
                                            QStringLiteral("post:")+it.key(),true);
        m_posts.insert(it.key(),record);
    }
    m_loaded=true;
    // Remove thumbnails left behind by a page that was removed/changed while
    // the previous process was not running.
    collectGarbage();
}

bool WikiStore::save()
{
    auto recordJson=[](const WikiRecord& record){
        QJsonObject obj;
        obj.insert(QStringLiteral("tag"),record.tag);
        obj.insert(QStringLiteral("title"),record.title);
        obj.insert(QStringLiteral("aliases"),stringArray(record.aliases));
        obj.insert(QStringLiteral("shown_aliases"),stringArray(record.shownAliases));
        obj.insert(QStringLiteral("definition_dtext"),record.definitionDtext);
        obj.insert(QStringLiteral("definition_html"),record.definitionHtml);
        obj.insert(QStringLiteral("page_html"),record.pageHtml);
        obj.insert(QStringLiteral("source_url"),record.sourceUrl);
        QJsonArray images;
        for(const WikiImageRef& ref:record.images){
            QJsonObject image;
            image.insert(QStringLiteral("url"),ref.url);
            image.insert(QStringLiteral("token"),ref.token);
            image.insert(QStringLiteral("post_url"),ref.postUrl);
            images.append(image);
        }
        obj.insert(QStringLiteral("images"),images);
        obj.insert(QStringLiteral("has_full_wiki"),record.hasFullWiki);
        obj.insert(QStringLiteral("fetched_at"),record.fetchedAt);
        obj.insert(QStringLiteral("updated_at"),record.updatedAt);
        obj.insert(QStringLiteral("category"),record.category);
        obj.insert(QStringLiteral("post_json"),record.postJson);
        return obj;
    };
    QJsonObject tags;
    for(auto it=m_records.constBegin();it!=m_records.constEnd();++it)
        tags.insert(it.key(),recordJson(it.value()));
    QJsonObject posts;
    for(auto it=m_posts.constBegin();it!=m_posts.constEnd();++it)
        posts.insert(it.key(),recordJson(it.value()));
    QJsonObject root;
    root.insert(QStringLiteral("version"),3);
    root.insert(QStringLiteral("tags"),tags);
    root.insert(QStringLiteral("posts"),posts);
    QSaveFile file(recordFilePath());
    if(!file.open(QIODevice::WriteOnly)){
        telog(QStringLiteral("[wiki] cannot write %1").arg(recordFilePath()));
        return false;
    }
    file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    if(!file.commit()){
        telog(QStringLiteral("[wiki] failed to save wiki.json"));
        return false;
    }
    return true;
}

const WikiRecord* WikiStore::record(const QString& tag) const
{
    const auto it=m_records.constFind(wikiKey(tag));
    return it==m_records.constEnd()?nullptr:&it.value();
}

WikiRecord* WikiStore::record(const QString& tag)
{
    const auto it=m_records.find(wikiKey(tag));
    return it==m_records.end()?nullptr:&it.value();
}

QVector<WikiRecord> WikiStore::records() const
{
    QVector<WikiRecord> out;
    out.reserve(m_records.size());
    for(const WikiRecord& record:m_records)
        out.append(record);
    std::sort(out.begin(),out.end(),[](const WikiRecord&a,const WikiRecord&b){
        return a.tag.compare(b.tag,Qt::CaseInsensitive)<0;
    });
    return out;
}

QStringList WikiStore::tags() const
{
    QStringList out;
    for(const WikiRecord& record:records())
        out.append(record.tag);
    return out;
}

bool WikiStore::hasRecord(const QString& tag) const
{
    return m_records.contains(wikiKey(tag));
}

void WikiStore::storeRecord(const WikiRecord& record)
{
    if(record.tag.trimmed().isEmpty())
        return;
    m_records.insert(wikiKey(record.tag),record);
    save();
    collectGarbage();
}

void WikiStore::removeRecord(const QString& tag)
{
    if(m_records.remove(wikiKey(tag))>0){
        save();
        collectGarbage();
    }
}

const WikiRecord* WikiStore::postRecord(const QString& postId) const
{
    const auto it=m_posts.constFind(postId.trimmed());
    return it==m_posts.constEnd()?nullptr:&it.value();
}

WikiRecord* WikiStore::postRecord(const QString& postId)
{
    const auto it=m_posts.find(postId.trimmed());
    return it==m_posts.end()?nullptr:&it.value();
}

void WikiStore::storePostRecord(const QString& postId,const WikiRecord& record)
{
    const QString key=postId.trimmed();
    if(key.isEmpty())
        return;
    m_posts.insert(key,record);
    save();
    collectGarbage();
}

QString WikiStore::postUrlForImageToken(const QString& token) const
{
    if(token.isEmpty())
        return QString();
    for(const WikiRecord& record:m_posts)
        for(const WikiImageRef& ref:record.images)
            if(ref.token==token&&!ref.postUrl.isEmpty())
                return ref.postUrl;
    return QString();
}

QString WikiStore::postUrlForImageUrl(const QString& url) const
{
    if(url.isEmpty())
        return QString();
    for(const WikiRecord& record:m_posts)
        for(const WikiImageRef& ref:record.images)
            if(ref.url==url&&!ref.postUrl.isEmpty())
                return ref.postUrl;
    return QString();
}

void WikiStore::setShownAliases(const QString& tag,const QStringList& shown)
{
    WikiRecord* rec=record(tag);
    if(!rec)
        return;
    QStringList filtered;
    for(const QString& alias:rec->aliases)
        if(shown.contains(alias)&&!filtered.contains(alias))
            filtered.append(alias);
    rec->shownAliases=filtered;
    save();
}

QStringList WikiStore::shownAliasesFor(const QString& tag) const
{
    if(const WikiRecord* rec=record(tag))
        return rec->shownAliases;
    return QStringList();
}

QStringList WikiStore::visibleAliases(const QString& tag,int limit) const
{
    const WikiRecord* rec=record(tag);
    if(!rec)
        return QStringList();
    QStringList out;
    for(const QString& alias:rec->shownAliases){
        if(alias.trimmed().isEmpty())
            continue;
        out.append(alias);
        if(limit>0&&out.size()>=limit)
            break;
    }
    return out;
}

QString WikiStore::tagCacheDir(const QString& tag) const
{
    return QDir(wikiPageCacheRoot()).filePath(wikiSafeComponent(wikiKey(tag)));
}

QString WikiStore::thumbnailDir() const
{
    return QDir(wikiPageCacheRoot()).filePath(QStringLiteral("thumbs"));
}

QString WikiStore::imageTokenForUrl(const QString& url) const
{
    const QUrl parsed(url);
    QString ext=QFileInfo(parsed.path()).suffix().toLower();
    static const QStringList known{QStringLiteral("jpg"),QStringLiteral("jpeg"),
                                   QStringLiteral("png"),QStringLiteral("gif"),
                                   QStringLiteral("webp"),QStringLiteral("bmp")};
    if(!known.contains(ext))
        ext=QStringLiteral("png");
    const QString hash=QString::fromLatin1(
        QCryptographicHash::hash(url.toUtf8(),QCryptographicHash::Sha1).toHex().left(16));
    return QStringLiteral("img_%1.%2").arg(hash).arg(ext);
}

QString WikiStore::imagePath(const QString& token) const
{
    if(!safeToken(token))
        return QString();
    return QDir(thumbnailDir()).filePath(token);
}

bool WikiStore::hasCachedPage(const QString& tag) const
{
    const WikiRecord* rec=record(tag);
    return rec&&!rec->pageHtml.isEmpty();
}

bool WikiStore::imageAvailable(const QString& token) const
{
    if(!m_loaded)
        const_cast<WikiStore*>(this)->load();
    if(wikiSettings.cacheMode==WikiCacheMode::Off)
        return false;
    const QImage cached=loadImage(token);
    return !cached.isNull();
}

QImage WikiStore::loadImage(const QString& token) const
{
    if(!safeToken(token))
        return QImage();
    const auto it=m_memoryImages.constFind(token);
    if(it!=m_memoryImages.constEnd())
        return it.value();
    if(wikiSettings.cacheMode==WikiCacheMode::Disk){
        QImage image;
        if(image.load(imagePath(token)))
            return image;
    }
    return QImage();
}

void WikiStore::storeImage(const QString& token,const QString& url,const QImage& image)
{
    Q_UNUSED(url);
    if(image.isNull()||!safeToken(token))
        return;
    if(wikiSettings.cacheMode==WikiCacheMode::Off)
        return;
    m_memoryImages.insert(token,image);
    if(wikiSettings.cacheMode==WikiCacheMode::Disk){
        const QString dir=thumbnailDir();
        if(!QDir().mkpath(dir)){
            telog(QStringLiteral("[wiki] cannot create thumbnail directory %1").arg(dir));
            return;
        }
        const QString path=imagePath(token);
        if(!image.save(path))
            telog(QStringLiteral("[wiki] failed to write thumbnail %1").arg(path));
    }
}

void WikiStore::pinImages(const QVector<WikiImageRef>& images)
{
    for(const WikiImageRef& ref:images)
        if(!ref.token.isEmpty())
            m_pinnedTokens.insert(ref.token);
}

void WikiStore::clearPinnedImages()
{
    m_pinnedTokens.clear();
}

WikiCachedPage WikiStore::makePage(const WikiRecord& record) const
{
    WikiCachedPage page;
    if(record.pageHtml.isEmpty())
        return page;
    QHash<QString,QString> mapping;
    for(const WikiImageRef& ref:record.images){
        if(ref.url.isEmpty()||ref.token.isEmpty())
            continue;
        mapping.insert(ref.url,QStringLiteral("wikiimg:///")+ref.token);
        page.tokenUrls.insert(ref.token,ref.url);
        if(!ref.postUrl.isEmpty())
            page.tokenPostUrls.insert(ref.token,ref.postUrl);
        const QImage image=loadImage(ref.token);
        if(!image.isNull())
            page.images.insert(ref.token,image);
    }
    page.html=wikitools::rewriteImageSources(record.pageHtml,mapping);
    page.baseUrl=record.sourceUrl.isEmpty()
        ?QStringLiteral("https://danbooru.donmai.us/"):record.sourceUrl;
    if(record.category!=QStringLiteral("web")){
        page.title=record.title.isEmpty()?record.tag:record.title;
        page.title.replace(QLatin1Char('_'),QLatin1Char(' '));
        page.aliases=record.aliases;
        page.shownAliases=record.shownAliases;
    }
    return page;
}

bool WikiStore::loadCachedPage(const QString& tag,WikiCachedPage* out) const
{
    if(!out)
        return false;
    const WikiRecord* rec=record(tag);
    if(!rec||rec->pageHtml.isEmpty())
        return false;
    *out=makePage(*rec);
    return out->isValid();
}

void WikiStore::collectGarbage()
{
    QSet<QString> referenced;
    for(const WikiRecord& record:m_records)
        for(const WikiImageRef& ref:record.images)
            if(!ref.token.isEmpty())
                referenced.insert(ref.token);
    for(const WikiRecord& record:m_posts)
        for(const WikiImageRef& ref:record.images)
            if(!ref.token.isEmpty())
                referenced.insert(ref.token);
    for(const QString& token:m_pinnedTokens)
        referenced.insert(token);
    for(auto it=m_memoryImages.begin();it!=m_memoryImages.end();){
        if(!referenced.contains(it.key()))
            it=m_memoryImages.erase(it);
        else
            ++it;
    }
    QDir dir(thumbnailDir());
    if(!dir.exists())
        return;
    const QStringList files=dir.entryList(QDir::Files|QDir::Hidden|QDir::NoDotAndDotDot);
    for(const QString& file:files){
        if(!referenced.contains(file)){
            if(!dir.remove(file))
                telog(QStringLiteral("[wiki] failed to remove stale thumbnail %1")
                          .arg(dir.filePath(file)));
        }
    }
}

void WikiStore::pruneMissingImages()
{
    if(!m_loaded)
        load();
    if(wikiSettings.cacheMode!=WikiCacheMode::Disk)
        return;                     // nothing is stored on disk to be missing
    bool changed=false;
    auto prune=[this,&changed](QHash<QString,WikiRecord>& records){
        for(auto it=records.begin();it!=records.end();++it){
            WikiRecord& record=it.value();
            bool recordChanged=false;
            for(int i=record.images.size()-1;i>=0;--i){
                const WikiImageRef& ref=record.images.at(i);
                if(ref.token.isEmpty())
                    continue;
                if(QFileInfo::exists(imagePath(ref.token)))
                    continue;
                // The local thumbnail file is gone: the old reference would show
                // as a load failure. Drop it so the next fetch of the page/post
                // downloads the image again.
                record.images.removeAt(i);
                m_memoryImages.remove(ref.token);
                recordChanged=true;
                changed=true;
            }
            if(recordChanged){
                // The cached HTML still points at the dropped tokens; with the
                // references gone the page has to be fetched again next time.
                record.pageHtml.clear();
                telog(QStringLiteral("[wiki] local thumbnail missing: %1 needs a refetch").arg(it.key()));
            }
        }
    };
    prune(m_records);
    prune(m_posts);
    if(changed)
        save();
}

void WikiStore::clearMemoryCache()
{
    m_memoryImages.clear();
    m_memoryPages.clear();
    m_pinnedTokens.clear();
}

void WikiStore::clearDiskCache()
{
    const QString root=QDir::cleanPath(wikiPageCacheRoot());
    // Only the dedicated `wiki` folder under the configured base is ever
    // removed. A user who pointed the base at a drive root loses nothing else.
    if(root.size()<5||!root.endsWith(QStringLiteral("/wiki"),Qt::CaseInsensitive))
        return;
    QDir dir(root);
    if(dir.exists()&&!dir.removeRecursively())
        telog(QStringLiteral("[wiki] failed to clear cache directory %1").arg(root));
}

void WikiStore::clearPageCache()
{
    clearMemoryCache();
    clearDiskCache();
}
