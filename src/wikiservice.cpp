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
    // A new tag shows no alias until the user picks one in the wiki page (click
    // the chips in its header); an existing record keeps its choice.
    if(!old)
        return QStringList();
    QStringList shown;
    for(const QString& alias:old->shownAliases)
        if(aliases.contains(alias))
            shown.append(alias);
    return shown;
}

struct PostMedia {
    QString resizedUrl;
    QString resizedToken;
    int resizedWidth=0;
    int resizedHeight=0;
    QString originalUrl;
    QString originalToken;
    int originalWidth=0;
    int originalHeight=0;
};

PostMedia postMediaFor(const QJsonObject& post)
{
    struct Variant { QString url; int width=0; int height=0; };
    Variant sample,v720,v360,v180,original;
    const QJsonObject asset=post.value(QStringLiteral("media_asset")).toObject();
    for(const QJsonValue& value:asset.value(QStringLiteral("variants")).toArray()){
        const QJsonObject variant=value.toObject();
        const QString url=variant.value(QStringLiteral("url")).toString();
        if(url.isEmpty())
            continue;
        const Variant candidate{url,variant.value(QStringLiteral("width")).toInt(),
                                variant.value(QStringLiteral("height")).toInt()};
        const QString type=variant.value(QStringLiteral("type")).toString();
        if(type==QStringLiteral("sample")&&sample.url.isEmpty())
            sample=candidate;
        else if(type==QStringLiteral("720x720")&&v720.url.isEmpty())
            v720=candidate;
        else if(type==QStringLiteral("360x360")&&v360.url.isEmpty())
            v360=candidate;
        else if(type==QStringLiteral("180x180")&&v180.url.isEmpty())
            v180=candidate;
        else if(type==QStringLiteral("original")&&original.url.isEmpty())
            original=candidate;
    }
    if(original.url.isEmpty()){
        original.url=post.value(QStringLiteral("file_url")).toString();
        original.width=post.value(QStringLiteral("image_width")).toInt();
        original.height=post.value(QStringLiteral("image_height")).toInt();
    }
    if(original.url.isEmpty()){
        const QString large=post.value(QStringLiteral("large_file_url")).toString();
        if(!large.isEmpty()){
            original.url=large;
            original.width=post.value(QStringLiteral("image_width")).toInt();
            original.height=post.value(QStringLiteral("image_height")).toInt();
        }
    }
    Variant chosen;
    for(const Variant* variant:{&sample,&v720,&v360,&v180}){
        if(!variant->url.isEmpty()&&variant->url!=original.url){
            chosen=*variant;
            break;
        }
    }
    if(chosen.url.isEmpty()){
        const QString large=post.value(QStringLiteral("large_file_url")).toString();
        if(!large.isEmpty()&&large!=original.url)
            chosen.url=large;
    }
    if(original.url.isEmpty()&&!chosen.url.isEmpty()){
        original=chosen;
        chosen=Variant();
    }
    PostMedia media;
    media.resizedUrl=chosen.url;
    media.resizedWidth=chosen.width;
    media.resizedHeight=chosen.height;
    media.originalUrl=original.url;
    media.originalWidth=original.width;
    media.originalHeight=original.height;
    if(media.originalWidth<=0)
        media.originalWidth=post.value(QStringLiteral("image_width")).toInt();
    if(media.originalHeight<=0)
        media.originalHeight=post.value(QStringLiteral("image_height")).toInt();
    if(media.resizedWidth<=0){
        media.resizedWidth=media.originalWidth;
        media.resizedHeight=media.originalHeight;
    }
    if(media.resizedUrl==media.originalUrl){
        media.resizedUrl.clear();
        media.resizedWidth=0;
        media.resizedHeight=0;
    }
    return media;
}

QString postPageHtml(const QJsonObject& post,const PostMedia& media,bool original,
                     const QString& id)
{
    const bool showOriginal=original||media.resizedUrl.isEmpty();
    const QString imageUrl=showOriginal?media.originalUrl:media.resizedUrl;
    int naturalWidth=showOriginal?media.originalWidth:media.resizedWidth;
    int naturalHeight=showOriginal?media.originalHeight:media.resizedHeight;
    if(naturalWidth<=0)
        naturalWidth=post.value(QStringLiteral("image_width")).toInt();
    if(naturalHeight<=0)
        naturalHeight=post.value(QStringLiteral("image_height")).toInt();
    const int displayWidth=naturalWidth>0?qMin(naturalWidth,760):760;
    const int displayHeight=naturalWidth>0&&naturalHeight>0
        ?qMax(1,int(qint64(naturalHeight)*displayWidth/naturalWidth)):naturalHeight;
    QString html;
    if(showOriginal){
        if(naturalWidth>0&&naturalHeight>0)
            html+=QStringLiteral("<p>Original %1x%2</p>")
                      .arg(naturalWidth).arg(naturalHeight);
    }else{
        const int resizedWidth=media.resizedWidth>0?media.resizedWidth:naturalWidth;
        const int resizedHeight=media.resizedHeight>0?media.resizedHeight:naturalHeight;
        html+=QStringLiteral("<p style=\"font-size:10pt;\">Resized to %1x%2 &middot; "
                             "<a href=\"wiki-original:///%3\">View original</a></p>")
                  .arg(resizedWidth).arg(resizedHeight).arg(id.toHtmlEscaped());
    }
    html+=QStringLiteral("<p align=\"center\"><img src=\"%1\"")
              .arg(imageUrl.toHtmlEscaped());
    if(displayWidth>0)
        html+=QStringLiteral(" width=\"%1\"").arg(displayWidth);
    if(displayHeight>0)
        html+=QStringLiteral(" height=\"%1\"").arg(displayHeight);
    html+=QStringLiteral("></p>");
    const QString source=post.value(QStringLiteral("source")).toString().trimmed();
    if(!source.isEmpty()){
        const QUrl sourceUrl(source);
        const bool link=sourceUrl.isValid()
            &&(sourceUrl.scheme()==QStringLiteral("http")
               ||sourceUrl.scheme()==QStringLiteral("https"));
        if(link)
            html+=QStringLiteral("<p><b>Source</b>: <a href=\"%1\">%2</a></p>")
                      .arg(source.toHtmlEscaped(),source.toHtmlEscaped());
        else
            html+=QStringLiteral("<p><b>Source</b>: %1</p>").arg(source.toHtmlEscaped());
    }
    const auto appendTags=[&html](const QString& label,const QString& raw){
        const QString trimmed=raw.trimmed();
        if(trimmed.isEmpty())
            return;
        html+=QStringLiteral("<p><b>%1</b><br>").arg(label);
        for(const QString& tag:trimmed.split(QLatin1Char(' '),Qt::SkipEmptyParts)){
            QString display=tag;
            display.replace(QLatin1Char('_'),QLatin1Char(' '));
            const QString href=QStringLiteral("/wiki_pages/")
                +QString::fromLatin1(QUrl::toPercentEncoding(wikiApiTitle(tag)));
            html+=QStringLiteral("<a href=\"%1\">%2</a> ")
                      .arg(href.toHtmlEscaped(),display.toHtmlEscaped());
        }
        html+=QStringLiteral("</p>");
    };
    appendTags(QStringLiteral("Artist"),post.value(QStringLiteral("tag_string_artist")).toString());
    appendTags(QStringLiteral("Copyright"),post.value(QStringLiteral("tag_string_copyright")).toString());
    appendTags(QStringLiteral("Character"),post.value(QStringLiteral("tag_string_character")).toString());
    appendTags(QStringLiteral("General"),post.value(QStringLiteral("tag_string_general")).toString());
    appendTags(QStringLiteral("Meta"),post.value(QStringLiteral("tag_string_meta")).toString());
    return html;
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

void WikiService::fetchPost(const QString& postId,Callback done)
{
    const QString id=postId.trimmed();
    const auto fail=[done](const QString& error){
        if(done)
            done(false,WikiFetchResult(),error);
    };
    if(id.isEmpty()){
        fail(QStringLiteral("Empty post id"));
        return;
    }
    const QString pageUrl=QStringLiteral("https://danbooru.donmai.us/posts/")+id;
    const QUrl api=DanbooruClient::instance().apiUrl(
        QStringLiteral("/posts/%1.json").arg(id));
    DanbooruClient::instance().get(api,
        [this,id,pageUrl,done](bool ok,const QByteArray& body,const QString& error){
        if(!ok){
            if(done)
                done(false,WikiFetchResult(),error);
            return;
        }
        const QJsonDocument doc=QJsonDocument::fromJson(body);
        if(!doc.isObject()){
            if(done)
                done(false,WikiFetchResult(),QStringLiteral("Invalid post JSON"));
            return;
        }
        const QJsonObject post=doc.object();
        PostMedia media=postMediaFor(post);
        media.resizedToken=media.resizedUrl.isEmpty()
            ?QString():WikiStore::instance().imageTokenForUrl(media.resizedUrl);
        media.originalToken=media.originalUrl.isEmpty()
            ?QString():WikiStore::instance().imageTokenForUrl(media.originalUrl);
        bool showingOriginal=media.resizedUrl.isEmpty();
        if(!showingOriginal&&!media.originalToken.isEmpty()
           &&WikiStore::instance().imageAvailable(media.originalToken))
            showingOriginal=true;
        if(showingOriginal&&media.originalUrl.isEmpty()){
            if(done)
                done(false,WikiFetchResult(),QStringLiteral("Post has no image"));
            return;
        }
        if(!showingOriginal&&media.resizedUrl.isEmpty()){
            if(done)
                done(false,WikiFetchResult(),QStringLiteral("Post has no resized image"));
            return;
        }
        WikiRecord record;
        record.tag=QStringLiteral("post:")+id;
        record.title=QStringLiteral("Post ")+id;
        record.sourceUrl=pageUrl;
        record.category=QStringLiteral("post");
        record.fetchedAt=QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
        record.postJson=QString::fromUtf8(body);
        record.hasFullWiki=true;
        if(!media.resizedUrl.isEmpty()){
            WikiImageRef ref;
            ref.url=media.resizedUrl;
            ref.token=showingOriginal?QString():media.resizedToken;
            ref.postUrl=pageUrl;
            record.images.append(ref);
        }
        if(!media.originalUrl.isEmpty()){
            WikiImageRef ref;
            ref.url=media.originalUrl;
            ref.token=media.originalToken;
            ref.postUrl=pageUrl;
            record.images.append(ref);
        }
        record.pageHtml=postPageHtml(post,media,showingOriginal,id);
        const QString token=showingOriginal?media.originalToken:media.resizedToken;
        const QString url=showingOriginal?media.originalUrl:media.resizedUrl;
        auto finish=[this,id,record,token,done](const QImage& image){
            if(image.isNull()){
                if(done)
                    done(false,WikiFetchResult(),
                         QStringLiteral("Could not download the post image"));
                return;
            }
            WikiStore::instance().storePostRecord(id,record);
            WikiCachedPage page=WikiStore::instance().makePage(record);
            if(!page.images.contains(token))
                page.images.insert(token,image);
            WikiFetchResult result;
            result.record=record;
            result.page=page;
            result.hasPage=page.isValid();
            if(done)
                done(true,result,QString());
        };
        if(token.isEmpty()||url.isEmpty()){
            if(done)
                done(false,WikiFetchResult(),QStringLiteral("Post has no image"));
            return;
        }
        if(WikiStore::instance().imageAvailable(token)){
            finish(WikiStore::instance().loadImage(token));
            return;
        }
        ensureImage(token,url,[finish](const QImage& image){ finish(image); });
    });
}

void WikiService::fetchPostOriginal(const QString& postId,Callback done)
{
    const QString id=postId.trimmed();
    const auto fail=[done](const QString& error){
        if(done)
            done(false,WikiFetchResult(),error);
    };
    if(id.isEmpty()){
        fail(QStringLiteral("Empty post id"));
        return;
    }
    const WikiRecord* stored=WikiStore::instance().postRecord(id);
    if(!stored){
        fail(QStringLiteral("Post is not loaded"));
        return;
    }
    const WikiRecord record=*stored;
    const QJsonDocument doc=QJsonDocument::fromJson(record.postJson.toUtf8());
    if(!doc.isObject()){
        fail(QStringLiteral("Post metadata is invalid"));
        return;
    }
    const QJsonObject post=doc.object();
    PostMedia media=postMediaFor(post);
    if(media.originalUrl.isEmpty()){
        fail(QStringLiteral("Post has no original image"));
        return;
    }
    media.originalToken=WikiStore::instance().imageTokenForUrl(media.originalUrl);
    const QString pageUrl=record.sourceUrl.isEmpty()
        ?QStringLiteral("https://danbooru.donmai.us/posts/")+id:record.sourceUrl;
    auto finish=[this,id,record,media,post,pageUrl,done](const QImage& image){
        if(image.isNull()){
            if(done)
                done(false,WikiFetchResult(),
                     QStringLiteral("Could not download the original image"));
            return;
        }
        WikiRecord out=record;
        for(WikiImageRef& ref:out.images){
            if(ref.url==media.resizedUrl)
                ref.token.clear();
            else if(ref.url==media.originalUrl)
                ref.token=media.originalToken;
        }
        bool hasOriginal=false;
        for(const WikiImageRef& ref:out.images)
            if(ref.url==media.originalUrl){
                hasOriginal=true;
                break;
            }
        if(!hasOriginal){
            WikiImageRef ref;
            ref.url=media.originalUrl;
            ref.token=media.originalToken;
            ref.postUrl=pageUrl;
            out.images.append(ref);
        }
        out.pageHtml=postPageHtml(post,media,true,id);
        WikiStore::instance().storePostRecord(id,out);
        WikiCachedPage page=WikiStore::instance().makePage(out);
        if(!page.images.contains(media.originalToken))
            page.images.insert(media.originalToken,image);
        WikiFetchResult result;
        result.record=out;
        result.page=page;
        result.hasPage=page.isValid();
        if(done)
            done(true,result,QString());
    };
    if(WikiStore::instance().imageAvailable(media.originalToken)){
        finish(WikiStore::instance().loadImage(media.originalToken));
        return;
    }
    ensureImage(media.originalToken,media.originalUrl,
                [finish](const QImage& image){ finish(image); });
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
        const QHash<QString,QString> postUrls=wikitools::imagePostUrls(html,baseUrl);
        QVector<WikiImageRef> refs;
        for(const QString& imageUrl:imageUrlsOf(html)){
            WikiImageRef ref;
            ref.url=imageUrl;
            ref.token=WikiStore::instance().imageTokenForUrl(imageUrl);
            ref.postUrl=postUrls.value(imageUrl);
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
                record.shownAliases=QStringList();   // a new tag shows no aliases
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
            const QString pageUrl=danbooruWikiUrl(ctx->tag);
            pageHtml=absolutizeImages(pageHtml,pageUrl);
            definitionHtml=pageHtml;
            const QHash<QString,QString> postUrls=wikitools::imagePostUrls(pageHtml,pageUrl);
            for(const QString& imageUrl:imageUrlsOf(pageHtml)){
                WikiImageRef ref;
                ref.url=imageUrl;
                ref.token=WikiStore::instance().imageTokenForUrl(imageUrl);
                ref.postUrl=postUrls.value(imageUrl);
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
