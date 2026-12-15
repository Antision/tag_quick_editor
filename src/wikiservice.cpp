#include "wikiservice.h"
#include "danbooruclient.h"
#include "log.h"
#include "wikitext.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTimer>
#include <QUrl>
#include <QUrlQuery>

#include <memory>

namespace {
bool looksLikeHtml(const QByteArray& body)
{
    const QByteArray trimmed=body.trimmed();
    if(trimmed.isEmpty())
        return false;
    if(trimmed.startsWith('{')||trimmed.startsWith('['))
        return false;
    return trimmed.startsWith('<')||trimmed.contains('<');
}

QStringList parseAliases(const QJsonArray& array)
{
    QStringList out;
    for(const QJsonValue& value:array){
        const QString alias=value.toString().trimmed();
        if(!alias.isEmpty()&&!out.contains(alias))
            out.append(alias);
    }
    return out;
}

QString danbooruWikiUrl(const QString& tag)
{
    return QStringLiteral("https://danbooru.donmai.us/wiki_pages/")
           +QString::fromLatin1(QUrl::toPercentEncoding(wikiApiTitle(tag)));
}

/// Makes every <img src> absolute; the stored page must not depend on the
/// renderer remembering the page's URL.
QString absolutizeImages(const QString& html,const QString& baseUrl)
{
    QHash<QString,QString> mapping;
    const QUrl base(baseUrl.isEmpty()?QStringLiteral("https://danbooru.donmai.us/"):baseUrl);
    for(const QString& src:wikitools::imageSources(html)){
        if(src.startsWith(QStringLiteral("data:")))
            continue;
        const QUrl absolute=wikitools::absoluteUrl(src,base);
        const QString value=absolute.toString();
        if(!value.isEmpty()&&value!=src)
            mapping.insert(src,value);
    }
    return wikitools::rewriteImageSources(html,mapping);
}

QStringList imageUrlsOf(const QString& html)
{
    QStringList out;
    for(const QString& src:wikitools::imageSources(html)){
        if(src.startsWith(QStringLiteral("data:")))
            continue;
        const QUrl absolute=wikitools::absoluteUrl(src,QUrl(QStringLiteral("https://danbooru.donmai.us/")));
        const QString value=absolute.toString();
        if(!value.isEmpty()&&!out.contains(value))
            out.append(value);
    }
    return out;
}

QStringList preserveShown(const WikiRecord* old,const QStringList& aliases)
{
    if(!old)
        return aliases;
    QStringList shown;
    for(const QString& alias:old->shownAliases)
        if(aliases.contains(alias))
            shown.append(alias);
    return shown;
}
} // namespace

struct WikiFetchContext {
    QString tag;
    bool fullPage=false;
    QString pendingKey;
    bool persist=true;
    QHash<QString,QImage> knownImages;
    QString title;
    QString body;
    QStringList aliases;
    QString updatedAt;
    QString category;
};

WikiService& WikiService::instance()
{
    static WikiService service;
    return service;
}

void WikiService::fetch(const QString& tag,bool fullPage,Callback done,
                        const QHash<QString,QImage>& knownImages,bool persist)
{
    const QString clean=tag.trimmed();
    if(clean.isEmpty()){
        if(done)
            done(false,WikiFetchResult(),QStringLiteral("Empty tag"));
        return;
    }
    const QString key=wikiKey(clean)+(fullPage?QStringLiteral("|full"):QStringLiteral("|definition"))
                      +(persist?QString():QStringLiteral("|draft"));
    auto it=m_pending.find(key);
    if(it!=m_pending.end()){
        it->fullPage=it->fullPage||fullPage;
        for(auto image=knownImages.constBegin();image!=knownImages.constEnd();++image)
            it->knownImages.insert(image.key(),image.value());
        it->callbacks.append(std::move(done));
        updateBusy();
        return;
    }
    Pending pending;
    pending.fullPage=fullPage;
    pending.knownImages=knownImages;
    pending.callbacks.append(std::move(done));
    m_pending.insert(key,pending);
    updateBusy();
    auto ctx=std::make_shared<WikiFetchContext>();
    ctx->tag=clean;
    ctx->fullPage=fullPage;
    ctx->pendingKey=key;
    ctx->persist=persist;
    ctx->knownImages=knownImages;
    start(ctx);
}

void WikiService::fetchSource(const QString& input,bool fullPage,Callback done,bool persist)
{
    const QString clean=input.trimmed();
    auto fail=[this,done](const QString& error){
        QTimer::singleShot(0,this,[done,error]{
            if(done)
                done(false,WikiFetchResult(),error);
        });
    };
    if(clean.isEmpty()){
        fail(QStringLiteral("Empty tag"));
        return;
    }
    QUrl url;
    const bool urlLike=clean.startsWith(QStringLiteral("http://"))
                       ||clean.startsWith(QStringLiteral("https://"))
                       ||clean.startsWith(QLatin1Char('/'))
                       ||clean.contains(QStringLiteral("wiki_pages/"));
    if(urlLike){
        QString text=clean;
        if(text.startsWith(QLatin1Char('/')))
            text=QStringLiteral("https://danbooru.donmai.us")+text;
        else if(!text.startsWith(QStringLiteral("http://"))
                &&!text.startsWith(QStringLiteral("https://")))
            text=QStringLiteral("https://")+text;
        url=QUrl(text);
    }
    if(url.isValid()&&!url.scheme().isEmpty()){
        const QString title=wikitools::wikiTagFromUrl(url);
        if(title.isEmpty()){
            const QString scheme=url.scheme().toLower();
            if(scheme!=QStringLiteral("http")&&scheme!=QStringLiteral("https")){
                fail(QStringLiteral("Unsupported URL scheme"));
                return;
            }
            // Any other web page can be cached by hand as well (its images are
            // tracked exactly like a wiki page's).
            const QString textUrl=url.toString();
            const QString key=QStringLiteral("\x1fweb:")+textUrl
                              +(fullPage?QStringLiteral("|full"):QStringLiteral("|definition"))
                              +(persist?QString():QStringLiteral("|draft"));
            auto it=m_pending.find(key);
            if(it!=m_pending.end()){
                it->fullPage=it->fullPage||fullPage;
                it->callbacks.append(std::move(done));
                return;
            }
            Pending pending;
            pending.fullPage=fullPage;
            pending.callbacks.append(std::move(done));
            m_pending.insert(key,pending);
            updateBusy();
            startWeb(url,fullPage,key,persist);
            return;
        }
        bool numeric=false;
        title.toLongLong(&numeric);
        if(!numeric){
            fetch(title,fullPage,std::move(done),{},persist);
            return;
        }
        const QUrl api=DanbooruClient::instance().apiUrl(
            QStringLiteral("/wiki_pages/%1.json").arg(title));
        DanbooruClient::instance().get(api,
            [this,fullPage,done,title,persist](bool ok,const QByteArray& body,const QString& error){
            if(!ok){
                if(done)
                    done(false,WikiFetchResult(),error);
                return;
            }
            const QJsonDocument doc=QJsonDocument::fromJson(body);
            const QString resolved=doc.object().value(QStringLiteral("title")).toString();
            if(resolved.isEmpty()){
                if(done)
                    done(false,WikiFetchResult(),
                         QStringLiteral("No wiki page with id %1").arg(title));
                return;
            }
            fetch(resolved,fullPage,std::move(done),{},persist);
        });
        return;
    }
    fetch(clean,fullPage,std::move(done),{},persist);
}

void WikiService::startWeb(const QUrl& url,bool fullPage,const QString& pendingKey,bool persist)
{
    auto ctx=std::make_shared<WikiFetchContext>();
    ctx->tag=url.toString();
    ctx->fullPage=fullPage;
    ctx->pendingKey=pendingKey;
    ctx->persist=persist;
    DanbooruClient::instance().get(url,
        [this,ctx,url,fullPage](bool ok,const QByteArray& body,const QString& error){
        if(!ok){
            finish(ctx->pendingKey,false,WikiFetchResult(),error);
            return;
        }
        QString html=QString::fromUtf8(body);
        if(html.contains(QStringLiteral("<body"),Qt::CaseInsensitive))
            html=wikitools::bodyInnerHtml(html);
        html=wikitools::sanitizeHtml(html);
        if(html.trimmed().isEmpty()){
            finish(ctx->pendingKey,false,WikiFetchResult(),
                   QStringLiteral("The page has no readable content"));
            return;
        }
        const QString baseUrl=url.toString();
        html=absolutizeImages(html,baseUrl);
        QVector<WikiImageRef> refs;
        for(const QString& imageUrl:imageUrlsOf(html)){
            WikiImageRef ref;
            ref.url=imageUrl;
            ref.token=WikiStore::instance().imageTokenForUrl(imageUrl);
            refs.append(ref);
        }
        WikiRecord record;
        record.tag=baseUrl;
        record.title=baseUrl;
        record.definitionHtml=html;
        record.pageHtml=html;
        record.sourceUrl=baseUrl;
        record.images=refs;
        record.hasFullWiki=true;
        record.fetchedAt=QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
        record.category=QStringLiteral("web");
        if(ctx->persist)
            WikiStore::instance().storeRecord(record);
        if(fullPage){
            fetchMissingImages(ctx,record);
            return;
        }
        WikiFetchResult result;
        result.record=record;
        result.page=WikiStore::instance().makePage(record);
        result.hasPage=result.page.isValid();
        finish(ctx->pendingKey,true,result,QString());
    });
}

void WikiService::start(std::shared_ptr<WikiFetchContext> ctx)
{
    const QString apiTitle=wikiApiTitle(ctx->tag);
    const QUrl url=DanbooruClient::instance().apiUrl(
        QStringLiteral("/wiki_pages.json"),
        {{QStringLiteral("search[title]"),apiTitle},
         {QStringLiteral("limit"),QStringLiteral("1")}});
    DanbooruClient::instance().get(url,
        [this,ctx](bool ok,const QByteArray& body,const QString& error){
        if(!ok&&error!=QStringLiteral("Not found on Danbooru")){
            finish(ctx->pendingKey,false,WikiFetchResult(),error);
            return;
        }
        ctx->title=ctx->tag;
        if(ok){
            const QJsonDocument doc=QJsonDocument::fromJson(body);
            QJsonObject wiki;
            if(doc.isArray()&&!doc.array().isEmpty())
                wiki=doc.array().first().toObject();
            else if(doc.isObject())
                wiki=doc.object();
            if(!wiki.isEmpty()){
                ctx->title=wiki.value(QStringLiteral("title")).toString(ctx->tag);
                ctx->body=wiki.value(QStringLiteral("body")).toString();
                ctx->aliases=parseAliases(wiki.value(QStringLiteral("other_names")).toArray());
                ctx->updatedAt=wiki.value(QStringLiteral("updated_at")).toString();
                ctx->category=wiki.value(QStringLiteral("category_name")).toString();
                if(ctx->category.isEmpty())
                    ctx->category=wiki.value(QStringLiteral("category")).toString();
            }
        }
        fetchAliases(ctx);
    });
}

void WikiService::fetchAliases(std::shared_ptr<WikiFetchContext> ctx)
{
    const QUrl aliasUrl=DanbooruClient::instance().apiUrl(
        QStringLiteral("/tag_aliases.json"),
        {{QStringLiteral("search[consequent_name]"),wikiApiTitle(ctx->tag)},
         {QStringLiteral("status"),QStringLiteral("active")},
         {QStringLiteral("limit"),QStringLiteral("200")}});
    DanbooruClient::instance().get(aliasUrl,
        [this,ctx](bool ok,const QByteArray& body,const QString&){
        if(ok){
            const QJsonDocument doc=QJsonDocument::fromJson(body);
            if(doc.isArray()){
                for(const QJsonValue& value:doc.array()){
                    const QString name=value.toObject()
                        .value(QStringLiteral("antecedent_name")).toString().trimmed();
                    if(!name.isEmpty()&&wikiKey(name)!=wikiKey(ctx->tag)
                       &&!ctx->aliases.contains(name))
                        ctx->aliases.append(name);
                }
            }
        }
        if(ctx->body.trimmed().isEmpty()){
            const WikiRecord* old=WikiStore::instance().record(ctx->tag);
            if(ctx->aliases.isEmpty()&&!old){
                finish(ctx->pendingKey,false,WikiFetchResult(),
                       QStringLiteral("No wiki page or aliases found for %1").arg(ctx->tag));
                return;
            }
            if(ctx->aliases.isEmpty()&&old){
                // The wiki page is gone (or the server returned nothing); keep
                // the record the user already has instead of degrading it.
                WikiFetchResult result;
                result.record=*old;
                result.page=WikiStore::instance().makePage(*old);
                result.hasPage=result.page.isValid();
                finish(ctx->pendingKey,true,result,QString());
                return;
            }
            WikiRecord record;
            record.tag=ctx->tag;
            record.title=ctx->title;
            if(old){
                record=*old;
                if(!ctx->aliases.isEmpty()){
                    record.aliases=ctx->aliases;
                    record.shownAliases=preserveShown(old,ctx->aliases);
                }
                record.definitionDtext=old->definitionDtext;
                record.definitionHtml=old->definitionHtml;
                record.pageHtml=old->pageHtml;
                record.sourceUrl=old->sourceUrl;
                record.images=old->images;
                record.hasFullWiki=old->hasFullWiki;
            }else{
                record.aliases=ctx->aliases;
                record.shownAliases=ctx->aliases;
            }
            record.fetchedAt=QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
            record.updatedAt=ctx->updatedAt;
            record.category=ctx->category;
            if(ctx->persist)
                WikiStore::instance().storeRecord(record);
            WikiFetchResult result;
            result.record=record;
            result.page=WikiStore::instance().makePage(record);
            result.hasPage=result.page.isValid();
            finish(ctx->pendingKey,true,result,QString());
            return;
        }
        buildDefinition(ctx);
    });
}

void WikiService::buildDefinition(std::shared_ptr<WikiFetchContext> ctx)
{
    // The rendered wiki page carries the complete interface (headers, lists,
    // example-post thumbnails, links), which is exactly what the browser tab
    // shows. dtext_preview needs a CSRF session token for anonymous clients, so
    // the GET of the wiki page is the primary source and the local DText
    // converter is the offline fallback.
    const QString encodedTitle=QString::fromLatin1(
        QUrl::toPercentEncoding(wikiApiTitle(ctx->tag)));
    const QUrl url=DanbooruClient::instance().apiUrl(
        QStringLiteral("/wiki_pages/")+encodedTitle);
    DanbooruClient::instance().get(url,
        [this,ctx](bool ok,const QByteArray& response,const QString&){
        const bool pageOk=ok&&looksLikeHtml(response);
        QString bodyHtml;
        if(pageOk)
            bodyHtml=wikitools::elementInnerHtml(QString::fromUtf8(response),
                                                 QStringLiteral("wiki-page-body"));
        const WikiRecord* old=WikiStore::instance().record(ctx->tag);
        QString pageHtml;
        QString definitionHtml;
        QVector<WikiImageRef> imageRefs;
        if(!bodyHtml.trimmed().isEmpty()){
            pageHtml=wikitools::sanitizeHtml(bodyHtml);
            pageHtml=wikitools::formatWikiBody(pageHtml,4,140);
            pageHtml=absolutizeImages(pageHtml,danbooruWikiUrl(ctx->tag));
            definitionHtml=pageHtml;
            for(const QString& imageUrl:imageUrlsOf(pageHtml)){
                WikiImageRef ref;
                ref.url=imageUrl;
                ref.token=WikiStore::instance().imageTokenForUrl(imageUrl);
                imageRefs.append(ref);
            }
        }else if(old&&!old->pageHtml.isEmpty()){
            // A failed preview must not destroy the page the user already has.
            pageHtml=old->pageHtml;
            definitionHtml=old->definitionHtml;
            imageRefs=old->images;
        }else{
            pageHtml=wikitools::sanitizeHtml(wikitools::dtextToHtml(ctx->body));
            definitionHtml=pageHtml;
        }
        WikiRecord record;
        record.tag=ctx->tag;
        record.title=ctx->title;
        record.aliases=ctx->aliases;
        record.shownAliases=preserveShown(old,ctx->aliases);
        record.definitionDtext=ctx->body;
        record.definitionHtml=definitionHtml;
        record.pageHtml=pageHtml;
        record.sourceUrl=danbooruWikiUrl(ctx->tag);
        record.images=imageRefs;
        record.hasFullWiki=!pageHtml.isEmpty();
        record.fetchedAt=QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
        record.updatedAt=ctx->updatedAt;
        record.category=ctx->category;
        // Store the record first: collectGarbage() runs there and must see the
        // new image references before old thumbnails are removed.
        if(ctx->persist)
            WikiStore::instance().storeRecord(record);
        if(ctx->fullPage)
            fetchMissingImages(ctx,record);
        else{
            WikiFetchResult result;
            result.record=record;
            result.page=WikiStore::instance().makePage(record);
            result.hasPage=result.page.isValid();
            finish(ctx->pendingKey,true,result,QString());
        }
    });
}

void WikiService::fetchMissingImages(std::shared_ptr<WikiFetchContext> ctx,
                                     const WikiRecord& record)
{
    WikiCachedPage page=WikiStore::instance().makePage(record);
    struct State {
        int remaining=0;
        WikiCachedPage page;
    };
    auto state=std::make_shared<State>();
    state->page=page;
    if(!wikiSettings.fetchImages){
        WikiFetchResult result;
        result.record=record;
        result.page=state->page;
        result.hasPage=result.page.isValid();
        finish(ctx->pendingKey,true,result,QString());
        return;
    }
    QStringList missingUrls;
    for(const WikiImageRef& ref:record.images){
        if(ref.url.isEmpty()||ref.token.isEmpty())
            continue;
        if(state->page.images.contains(ref.token))
            continue;
        if(ctx->knownImages.contains(ref.token)&&!ctx->knownImages.value(ref.token).isNull()){
            const QImage image=ctx->knownImages.value(ref.token);
            state->page.images.insert(ref.token,image);
            WikiStore::instance().storeImage(ref.token,ref.url,image);
            continue;
        }
        if(WikiStore::instance().imageAvailable(ref.token))
            continue;
        if(!missingUrls.contains(ref.token))
            missingUrls.append(ref.token);
    }
    if(missingUrls.isEmpty()){
        WikiFetchResult result;
        result.record=record;
        result.page=state->page;
        result.hasPage=result.page.isValid();
        finish(ctx->pendingKey,true,result,QString());
        return;
    }
    // Keep url per token from the record.
    QHash<QString,QString> tokenUrl;
    for(const WikiImageRef& ref:record.images)
        tokenUrl.insert(ref.token,ref.url);
    state->remaining=int(missingUrls.size());
    for(const QString& token:missingUrls){
        ensureImage(token,tokenUrl.value(token),
            [this,ctx,state,token,record](const QImage& image){
            if(!image.isNull())
                state->page.images.insert(token,image);
            if(--state->remaining==0){
                WikiFetchResult result;
                result.record=record;
                result.page=state->page;
                result.hasPage=result.page.isValid();
                finish(ctx->pendingKey,true,result,QString());
            }
        });
    }
}

void WikiService::ensureImage(const QString& token,const QString& url,ImageCallback done)
{
    if(token.isEmpty()||url.isEmpty()){
        if(done)
            done(QImage());
        return;
    }
    const QImage cached=WikiStore::instance().loadImage(token);
    if(!cached.isNull()){
        if(done)
            done(cached);
        return;
    }
    auto it=m_imageWaiters.find(token);
    if(it!=m_imageWaiters.end()){
        it->append(std::move(done));
        return;
    }
    m_imageWaiters.insert(token,{std::move(done)});
    const QUrl absolute=wikitools::absoluteUrl(url,QUrl(QStringLiteral("https://danbooru.donmai.us/")));
    DanbooruClient::instance().get(absolute,
        [this,token,url](bool ok,const QByteArray& body,const QString&){
        QImage image;
        if(ok&&!body.isEmpty()&&image.loadFromData(body))
            WikiStore::instance().storeImage(token,url,image);
        const QVector<ImageCallback> waiters=m_imageWaiters.take(token);
        for(const ImageCallback& callback:waiters)
            if(callback)
                callback(image);
    });
}

void WikiService::finish(const QString& pendingKey,bool ok,const WikiFetchResult& result,
                         const QString& error)
{
    const Pending pending=m_pending.take(pendingKey);
    updateBusy();
    if(!ok)
        telog(QStringLiteral("[wiki] %1").arg(error));
    for(const Callback& callback:pending.callbacks)
        if(callback)
            callback(ok,result,error);
}

void WikiService::updateBusy()
{
    const bool busy=!m_pending.isEmpty();
    if(busy==m_busy)
        return;
    m_busy=busy;
    emit busyChanged(busy);
}
