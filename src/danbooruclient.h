#ifndef DANBOORUCLIENT_H
#define DANBOORUCLIENT_H

/**
 * @brief The one Danbooru HTTP client (WIKI-08).
 *
 * Everything the wiki feature asks Danbooru for goes through this queue:
 *  - a recognisable User-Agent (`tag-quick-editor/<version> (by danbooru user
 *    <id>)`, never a browser UA);
 *  - at most two concurrent requests and at least 300 ms between starts;
 *  - a 15 s transfer timeout and challenge-page detection;
 *  - the proxy configured for the tag wiki when one is set, otherwise a direct
 *    connection (most users reach Danbooru without a proxy); a failed proxy
 *    request is retried once directly, and a failed direct request with no
 *    proxy configured probes local proxy ports once and retries through the
 *    detected proxy (the shared `wikiProxy` setting).
 */

#include <QByteArray>
#include <QElapsedTimer>
#include <QList>
#include <QNetworkProxy>
#include <QObject>
#include <QPair>
#include <QQueue>
#include <QString>
#include <QUrl>

#include <functional>

class QNetworkAccessManager;
class QNetworkReply;

/// Parses a proxy setting ("http://host:port", "socks5://host:port", "host:port").
/// Empty or invalid text yields QNetworkProxy::NoProxy (a direct connection).
QNetworkProxy networkProxyFromText(const QString& text);

/// Probes common local proxy ports; returns "http://127.0.0.1:<port>" for the
/// first listening one, or an empty string when none answers.
QString scanLocalProxyPort();

class DanbooruClient : public QObject
{
    Q_OBJECT
public:
    using Callback=std::function<void(bool ok,const QByteArray& body,const QString& error)>;

    static DanbooruClient& instance();
    /// Full URL with the optional api_key appended.
    QUrl apiUrl(const QString& path,const QList<QPair<QString,QString>>& query={}) const;
    QString userAgent() const;
    void get(const QUrl& url,Callback callback);
    void post(const QUrl& url,const QByteArray& form,Callback callback);

private:
    struct Task {
        QUrl url;
        QByteArray verb;
        QByteArray body;
        Callback callback;
    };
    struct ProbeWaiter {
        Task task;
        QString error;
    };
    DanbooruClient();
    void enqueue(Task task);
    void pump();
    void applyProxy();
    void startProxyProbe();
    void finishProxyProbe(const QString& detected);
    QString effectiveProxy() const;
    QNetworkReply* sendRequest(const Task& task,bool viaProxy);
    void finish(QNetworkReply* reply,const Callback& callback);

    QNetworkAccessManager* m_nam=nullptr;
    QNetworkAccessManager* m_proxyNam=nullptr;
    QQueue<Task> m_queue;
    QList<ProbeWaiter> m_probeWaiters;
    QElapsedTimer m_lastStart;
    QElapsedTimer m_lastProxyProbe;
    /// Port discovered by the probe and currently being verified; only written
    /// to config.json after a request through it actually succeeds.
    QString m_pendingProxy;
    int m_active=0;
    bool m_timerActive=false;
    bool m_proxyProbeInFlight=false;
};

#endif // DANBOORUCLIENT_H
