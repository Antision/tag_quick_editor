#ifndef DANBOORUCLIENT_H
#define DANBOORUCLIENT_H

/**
 * @brief The one Danbooru HTTP client (WIKI-08).
 *
 * Everything the wiki feature asks Danbooru for goes through this queue:
 *  - a recognisable User-Agent (`tag-quick-editor/<version> (by danbooru user
 *    <id>)`, never a browser UA);
 *  - at most two concurrent requests and at least 300 ms between starts;
 *  - a 15 s transfer timeout and challenge-page detection.
 */

#include <QByteArray>
#include <QElapsedTimer>
#include <QList>
#include <QObject>
#include <QPair>
#include <QQueue>
#include <QString>
#include <QUrl>

#include <functional>

class QNetworkAccessManager;
class QNetworkReply;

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
    DanbooruClient();
    void enqueue(Task task);
    void pump();
    void applyProxy();
    void finish(QNetworkReply* reply,const Callback& callback);

    QNetworkAccessManager* m_nam=nullptr;
    QQueue<Task> m_queue;
    QElapsedTimer m_lastStart;
    int m_active=0;
    bool m_timerActive=false;
};

#endif // DANBOORUCLIENT_H
