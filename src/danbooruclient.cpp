#include "danbooruclient.h"
#include "log.h"
#include "wikistore.h"

#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QNetworkProxy>
#include <QNetworkProxyFactory>
#include <QNetworkProxyQuery>
#include <QTimer>
#include <QUrlQuery>

namespace {
constexpr int kMaxConcurrent=2;
constexpr int kMinSpacingMs=300;
constexpr int kTimeoutMs=15000;
}

DanbooruClient& DanbooruClient::instance()
{
    static DanbooruClient client;
    return client;
}

DanbooruClient::DanbooruClient()
    :m_nam(nullptr)
{
    // Follow the Windows proxy configuration (including a system PAC / Clash
    // style proxy) without any program-specific proxy switch.
    QNetworkProxyFactory::setUseSystemConfiguration(true);
    m_nam=new QNetworkAccessManager(this);
}

QString DanbooruClient::userAgent() const
{
    QString id=wikiSettings.userId.trimmed();
    if(id.isEmpty())
        id=QStringLiteral("1229128");
    const QString version=QCoreApplication::applicationVersion();
    return QStringLiteral("tag-quick-editor/%1 (by danbooru user %2)")
        .arg(version.isEmpty()?QStringLiteral("1.0.0"):version,id);
}

QUrl DanbooruClient::apiUrl(const QString& path,const QList<QPair<QString,QString>>& query) const
{
    QUrl url(QStringLiteral("https://danbooru.donmai.us")+path);
    QUrlQuery q;
    for(const auto& item:query)
        q.addQueryItem(item.first,item.second);
    const QString apiKey=wikiSettings.apiKey.trimmed();
    if(!apiKey.isEmpty())
        q.addQueryItem(QStringLiteral("api_key"),apiKey);
    url.setQuery(q);
    return url;
}

void DanbooruClient::get(const QUrl& url,Callback callback)
{
    enqueue(Task{url,"GET",QByteArray(),std::move(callback)});
}

void DanbooruClient::post(const QUrl& url,const QByteArray& form,Callback callback)
{
    enqueue(Task{url,"POST",form,std::move(callback)});
}

void DanbooruClient::enqueue(Task task)
{
    m_queue.enqueue(std::move(task));
    pump();
}

void DanbooruClient::pump()
{
    if(m_timerActive)
        return;
    while(!m_queue.isEmpty()&&m_active<kMaxConcurrent){
        qint64 wait=0;
        if(m_lastStart.isValid())
            wait=kMinSpacingMs-m_lastStart.elapsed();
        if(wait>0){
            m_timerActive=true;
            QTimer::singleShot(int(wait),this,[this]{
                m_timerActive=false;
                pump();
            });
            return;
        }
        Task task=m_queue.dequeue();
        ++m_active;
        m_lastStart.restart();
        applyProxy();
        QNetworkRequest request(task.url);
        request.setRawHeader("User-Agent",userAgent().toUtf8());
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                             QNetworkRequest::NoLessSafeRedirectPolicy);
        request.setTransferTimeout(kTimeoutMs);
        if(task.verb=="POST"){
            request.setHeader(QNetworkRequest::ContentTypeHeader,
                              QStringLiteral("application/x-www-form-urlencoded; charset=utf-8"));
        }else{
            request.setRawHeader("Accept",QByteArrayLiteral("application/json,text/html;q=0.9,*/*;q=0.8"));
        }
        QNetworkReply* reply=task.verb=="POST"
            ?m_nam->post(request,task.body)
            :m_nam->get(request);
        const Callback callback=std::move(task.callback);
        connect(reply,&QNetworkReply::finished,this,[this,reply,callback]{
            finish(reply,callback);
            --m_active;
            pump();
        });
    }
}

void DanbooruClient::applyProxy()
{
    const QString text=wikiSettings.proxy.trimmed();
    if(text.isEmpty()){
        // No explicit proxy: ask the system which proxy it would use for
        // Danbooru. QNetworkProxy::DefaultProxy alone did not pick up the
        // Windows registry setting in the debug build.
        QNetworkProxyFactory::setUseSystemConfiguration(true);
        QNetworkProxy system(QNetworkProxy::NoProxy);
        const QList<QNetworkProxy> candidates=QNetworkProxyFactory::systemProxyForQuery(
            QNetworkProxyQuery(QUrl(QStringLiteral("https://danbooru.donmai.us"))));
        if(!candidates.isEmpty()&&candidates.first().type()!=QNetworkProxy::NoProxy)
            system=candidates.first();
        QNetworkProxy::setApplicationProxy(system);
        m_nam->setProxy(system);
        return;
    }
    QString urlText=text;
    if(!urlText.contains(QStringLiteral("://")))
        urlText.prepend(QStringLiteral("http://"));
    const QUrl url(urlText);
    if(url.host().isEmpty()){
        QNetworkProxyFactory::setUseSystemConfiguration(true);
        QNetworkProxy::setApplicationProxy(QNetworkProxy(QNetworkProxy::NoProxy));
        m_nam->setProxy(QNetworkProxy(QNetworkProxy::NoProxy));
        return;
    }
    QNetworkProxy proxy(QNetworkProxy::HttpProxy,url.host(),
                        static_cast<quint16>(url.port(8080)),
                        url.userName(),url.password());
    QNetworkProxy::setApplicationProxy(proxy);
    m_nam->setProxy(proxy);
}

void DanbooruClient::finish(QNetworkReply* reply,const Callback& callback)
{
    const QByteArray body=reply->readAll();
    const int status=reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    QString error;
    if(body.contains("Just a moment")||body.contains("cf-chl")){
        error=QStringLiteral("Blocked by the server");
    }else if(reply->error()!=QNetworkReply::NoError){
        if(status==404)
            error=QStringLiteral("Not found on Danbooru");
        else
            error=reply->errorString();
    }else if(status>=400){
        error=QStringLiteral("Danbooru returned HTTP %1").arg(status);
    }
    const QUrl url=reply->url();
    reply->deleteLater();
    if(!error.isEmpty())
        telog(QStringLiteral("[wiki] request failed: %1 (%2)").arg(error,url.toString()));
    if(callback)
        callback(error.isEmpty(),body,error);
}
