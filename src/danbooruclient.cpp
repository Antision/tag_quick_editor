#include "danbooruclient.h"
#include "log.h"
#include "wikistore.h"

#include <QCoreApplication>
#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTcpSocket>
#include <QTimer>
#include <QUrlQuery>

namespace {
constexpr int kMaxConcurrent=2;
constexpr int kMinSpacingMs=300;
constexpr int kTimeoutMs=15000;

/// Common local proxy listeners, most common first (Clash, Clash Verge,
/// v2rayN, Shadowsocks, general HTTP proxies).
constexpr quint16 kLocalProxyPorts[]={
    7890,7897,7891,10809,10808,1080,20171,2080,8888,8889,8080,8118,3128,1087,7899
};

bool proxyConfigured()
{
    return !wikiSettings.proxy.trimmed().isEmpty();
}

QString replyError(QNetworkReply* reply,const QByteArray& body,int status)
{
    if(body.contains("Just a moment")||body.contains("cf-chl"))
        return QStringLiteral("Blocked by the server");
    if(reply->error()!=QNetworkReply::NoError){
        if(status==404)
            return QStringLiteral("Not found on Danbooru");
        return reply->errorString();
    }
    if(status>=400)
        return QStringLiteral("Danbooru returned HTTP %1").arg(status);
    return {};
}
} // namespace

QNetworkProxy networkProxyFromText(const QString& text)
{
    const QString trimmed=text.trimmed();
    if(trimmed.isEmpty())
        return QNetworkProxy(QNetworkProxy::NoProxy);
    QString urlText=trimmed;
    if(!urlText.contains(QStringLiteral("://")))
        urlText.prepend(QStringLiteral("http://"));
    const QUrl url(urlText);
    if(url.host().isEmpty())
        return QNetworkProxy(QNetworkProxy::NoProxy);
    const QString scheme=url.scheme().toLower();
    QNetworkProxy::ProxyType type=QNetworkProxy::HttpProxy;
    quint16 defaultPort=8080;
    if(scheme.startsWith(QStringLiteral("socks"))){
        type=QNetworkProxy::Socks5Proxy;
        defaultPort=1080;
    }
    const int port=url.port()>0?url.port():defaultPort;
    return QNetworkProxy(type,url.host(),static_cast<quint16>(port),
                         url.userName(),url.password());
}

QString scanLocalProxyPort()
{
    for(const quint16 port:kLocalProxyPorts){
        QTcpSocket socket;
        socket.connectToHost(QHostAddress::LocalHost,port);
        const bool connected=socket.waitForConnected(120);
        socket.abort();
        if(connected)
            return QStringLiteral("http://127.0.0.1:%1").arg(port);
    }
    return {};
}

DanbooruClient& DanbooruClient::instance()
{
    static DanbooruClient client;
    return client;
}

DanbooruClient::DanbooruClient()
    :m_nam(nullptr)
{
    // No system proxy: the tag wiki proxy setting is the only proxy this client
    // ever uses, and an empty setting means a direct connection.
    m_nam=new QNetworkAccessManager(this);
    m_nam->setProxy(QNetworkProxy(QNetworkProxy::NoProxy));
    m_proxyNam=new QNetworkAccessManager(this);
    m_proxyNam->setProxy(QNetworkProxy(QNetworkProxy::NoProxy));
}

QString DanbooruClient::userAgent() const
{
    const QString version=QCoreApplication::applicationVersion();
    const QString base=QStringLiteral("tag-quick-editor/%1")
        .arg(version.isEmpty()?QStringLiteral("1.0.0"):version);
    const QString id=wikiSettings.userId.trimmed();
    if(id.isEmpty())
        return base;
    return QStringLiteral("%1 (by danbooru user %2)").arg(base,id);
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
        const bool viaProxy=proxyConfigured();
        if(viaProxy)
            applyProxy();
        QNetworkReply* reply=sendRequest(task,viaProxy);
        connect(reply,&QNetworkReply::finished,this,[this,reply,task=std::move(task),viaProxy]() mutable {
            const QByteArray body=reply->readAll();
            const int status=reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            const QString error=replyError(reply,body,status);
            const QUrl url=reply->url();
            reply->deleteLater();
            if(viaProxy&&!error.isEmpty()&&status!=404){
                // A configured proxy may be stale or temporarily down; one
                // direct attempt still goes through the normal error handling.
                telog(QStringLiteral("[wiki] proxy request failed, retrying directly: %1").arg(error));
                QNetworkReply* direct=sendRequest(task,false);
                const Callback callback=std::move(task.callback);
                connect(direct,&QNetworkReply::finished,this,[this,direct,callback=std::move(callback)]{
                    finish(direct,callback);
                    --m_active;
                    pump();
                });
                return;
            }
            if(!error.isEmpty())
                telog(QStringLiteral("[wiki] request failed: %1 (%2)").arg(error,url.toString()));
            if(task.callback)
                task.callback(error.isEmpty(),body,error);
            --m_active;
            pump();
        });
    }
}

void DanbooruClient::applyProxy()
{
    // Empty/invalid text maps to NoProxy, i.e. a direct connection.
    m_proxyNam->setProxy(networkProxyFromText(wikiSettings.proxy));
}

QNetworkReply* DanbooruClient::sendRequest(const Task& task,bool viaProxy)
{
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
    QNetworkAccessManager* manager=viaProxy?m_proxyNam:m_nam;
    return task.verb=="POST"
        ?manager->post(request,task.body)
        :manager->get(request);
}

void DanbooruClient::finish(QNetworkReply* reply,const Callback& callback)
{
    const QByteArray body=reply->readAll();
    const int status=reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QString error=replyError(reply,body,status);
    const QUrl url=reply->url();
    reply->deleteLater();
    if(!error.isEmpty())
        telog(QStringLiteral("[wiki] request failed: %1 (%2)").arg(error,url.toString()));
    if(callback)
        callback(error.isEmpty(),body,error);
}
