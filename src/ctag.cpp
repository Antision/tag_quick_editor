#include "ctag.h"
#include "danbooruclient.h"
#include "func.h"
#include "task_runner.h"
#include "wikistore.h"
#include <QDate>
#include <QEventLoop>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrl>
#include <algorithm>
std::vector<ctag> ctags;

ctag::ctag() {}

ctag::ctag(std::ifstream &f) {
    if (f.flags() | std::ios::binary) {
        f.read((char*)&length, sizeof(unsigned int));
        text = new char[length+1];
        f.read(text, length);
        text[length] = '\0';
        f.read((char*)&ref_pos, sizeof(unsigned int));
        if (ref_pos == 0xffffffffu) {
            f.read((char*)&frequency, sizeof(unsigned int));
        }
    }
}

bool ctag::operator<(const ctag &other) const {
    return std::strcmp(text, other.text) < 0;
}

std::pair<size_t, size_t> find_prefix_range(const std::vector<ctag> &read_tags, char *str) {
    auto compare = [](const ctag& w, const char* s) {
        return std::strncmp(w.text, s, std::strlen(s)) < 0;
    };

    auto compare_end = [](const char* s, const ctag& w) {
        return std::strncmp(s, w.text, std::strlen(s)) < 0;
    };

    auto start = std::lower_bound(read_tags.begin(), read_tags.end(), str, compare);
    auto end = std::upper_bound(read_tags.begin(), read_tags.end(), str, compare_end);
    return { start - read_tags.begin(), end - read_tags.begin() };
}

std::pair<size_t, size_t> refine_range(const std::vector<ctag> &readtags, const char *str, size_t left, size_t right, char *new_content, unsigned int n)
{
    size_t str_len = std::strlen(str);
    size_t new_content_len = new_content ? std::strlen(new_content) : 0;

    char* new_str = new char[str_len - n + new_content_len + 1];
    std::strncpy(new_str, str, str_len - n);
    if (new_content) {
        std::strcpy(new_str + str_len - n, new_content);
    }

    auto compare = [](const ctag& w, const char* s) {
        return std::strncmp(w.text, s, std::strlen(s)) < 0;
    };

    auto compare_end = [](const char* s, const ctag& w) {
        return std::strncmp(s, w.text, std::strlen(s)) < 0;
    };

    auto start = std::lower_bound(readtags.begin() + left, readtags.begin() + right, new_str, compare);
    auto end = std::upper_bound(readtags.begin() + left, readtags.begin() + right, new_str, compare_end);

    delete[] new_str;
    return { start - readtags.begin(), end - readtags.begin() };
}

using namespace std;

/**
 * @brief Temporary storage structure for unordered tags during .csv to .tag file conversion
 *        Used when local tag.tag file is missing and auto-converting from danbooru_e621_merged.csv
 */
struct tag_read {
    tag_read(string&& str, int frequency=0, tag_read* ref_tag = nullptr)
        :text(std::move(str)), frequency(frequency), ref_tag(ref_tag)
    {}
    string text;
    tag_read* ref_tag;
    unsigned int frequency;
    unsigned int ref_tag_pos = 0xffffffffu;
    bool operator<(const tag_read& in) const{
        return text < in.text;
    }
};

vector<tag_read*> read_tags;
std::pair<size_t, size_t> find_prefix_range(const std::vector<ctag>& read_tags, const char* str) {
    auto compare = [](const ctag& w, const char* s) {
        return std::strncmp(w.text, s, std::strlen(s)) < 0;
        };

    auto compare_end = [](const char* s, const ctag& w) {
        return std::strncmp(s, w.text, std::strlen(s)) < 0;
        };

    auto start = std::lower_bound(read_tags.begin(), read_tags.end(), str, compare);
    auto end = std::upper_bound(read_tags.begin(), read_tags.end(), str, compare_end);

    return { start - read_tags.begin(), end - read_tags.begin() };
}
std::pair<size_t, size_t> refine_range(
    const std::vector<ctag>& readtags,
    const char* str,
    size_t left,
    size_t right,
    const char* new_content,
    unsigned int n)
{
    size_t str_len = std::strlen(str);
    size_t new_content_len = new_content ? std::strlen(new_content) : 0;

    char* new_str = new char[str_len - n + new_content_len + 1];
    std::strncpy(new_str, str, str_len - n);
    if (new_content) {
        std::strcpy(new_str + str_len - n, new_content);
    }

    auto compare = [](const ctag& w, const char* s) {
        return std::strncmp(w.text, s, std::strlen(s)) < 0;
        };

    auto compare_end = [](const char* s, const ctag& w) {
        return std::strncmp(s, w.text, std::strlen(s)) < 0;
        };

    auto start = std::lower_bound(readtags.begin() + left, readtags.begin() + right, new_str, compare);
    auto end = std::upper_bound(readtags.begin() + left, readtags.begin() + right, new_str, compare_end);

    delete[] new_str;
    return { start - readtags.begin(), end - readtags.begin() };
}

bool cmp(tag_read*a, tag_read*b) {
    return a->text < b->text;
}
map<tag_read*, int> ref_tags;
void removeunderline(string&str) {
    std::replace(str.begin(), str.end(), '_', ' ');
}
/**
 * @brief One line of the HDiffusion/historical-danbooru-tag-counts CSV:
 *        `tag,<category>,<count>,"syn1,syn2,..."`.
 *
 * The count is the third field, and the
 * synonyms ride in a single quoted field. Category is not used here; the
 * frequency propagation to synonyms goes through the ref_tag mechanism that
 * readCSV already applies.
 */
void load_hf(string& str) {
    if (!str.empty() && str.back() == '\r')
        str.pop_back();
    const size_t p1 = str.find(',');
    if (p1 == string::npos) return;
    const size_t p2 = str.find(',', p1 + 1);
    if (p2 == string::npos) return;
    const size_t p3 = str.find(',', p2 + 1);
    if (p3 == string::npos) {
        // `tag,<category>,<count>` - no synonym field at all.
        tag_read* main = new tag_read(str.substr(0, p1),
                                      atoi(str.substr(p2 + 1).c_str()));
        removeunderline(main->text);
        read_tags.push_back(main);
        return;
    }

    tag_read* main = new tag_read(str.substr(0, p1),
                                  atoi(str.substr(p2 + 1, p3 - p2 - 1).c_str()));
    removeunderline(main->text);
    read_tags.push_back(main);

    string syns = str.substr(p3 + 1);
    if (!syns.empty() && syns.front() == '"') syns.erase(0, 1);
    if (!syns.empty() && syns.back() == '"') syns.pop_back();
    size_t start = 0;
    while (start < syns.size()) {
        size_t comma = syns.find(',', start);
        if (comma == string::npos) comma = syns.size();
        string syn = syns.substr(start, comma - start);
        start = comma + 1;
        if (syn.empty()) continue;
        removeunderline(syn);
        // tag_read stores the frequency as int; the brace init would flag the
        // unsigned->int conversion as narrowing.
        read_tags.push_back(new tag_read{std::move(syn), int(main->frequency), main});
    }
}

int binarySearch(int begin, int end, tag_read* value) {
    int low = begin, high = end;
    while (low < high) {
        int mid = low + (high - low) / 2;
        if (*read_tags[mid] < *value) {
            low = mid + 1;
        }
        else if (*value < *read_tags[mid]) {
            high = mid;
        }
        else {
            return mid;
        }
    }
    return end;
}

void readCSV(stringstream&& ss) {
    read_tags.reserve(262144);
    string buffer;
    buffer.reserve(1024);
    while (getline(ss, buffer, '\n')) {
        load_hf(buffer);
    }
    sort(read_tags.begin(), read_tags.end(), cmp);
    unsigned int size = read_tags.size();
    for (int i = 0; i < size; ++i) {
        if (read_tags[i]->ref_tag != nullptr) {
            int reftagpos=-1;
            map<tag_read*, int>::iterator reftag_it = ref_tags.find(read_tags[i]->ref_tag);
            if (reftag_it != ref_tags.end())
                reftagpos = reftag_it->second;
            else {
                reftagpos = binarySearch(0, size, read_tags[i]->ref_tag);
                ref_tags[read_tags[i]->ref_tag] = reftagpos;
            }
            read_tags[i]->ref_tag_pos = reftagpos;
        }
    }
    ofstream f("./tag.tag",ios::binary);
    ctags.reserve(size+1);
    f.write((char*)&size, sizeof(unsigned int));
    for (int i = 0; i < size; ++i) {
        unsigned int length = read_tags[i]->text.size();
        f.write((char*)&length, sizeof(unsigned int));
        f.write(read_tags[i]->text.data(), length);
        unsigned int ref_pos = read_tags[i]->ref_tag_pos;
        f.write((char*)&ref_pos, sizeof(unsigned int));
        if(ref_pos== 0xffffffffu){
            unsigned int frequency = read_tags[i]->frequency;
            f.write((char*)&frequency, sizeof(unsigned int));
            ctags.push_back({length,read_tags[i]->text.data(),frequency,ref_pos});
        }
        else
            ctags.push_back({length,read_tags[i]->text.data(),0,ref_pos});
    }
    f.close();
}
namespace {

constexpr const char* kHfTreeApi =
    "https://huggingface.co/api/datasets/HDiffusion/"
    "historical-danbooru-tag-counts/tree/main";
constexpr const char* kHfMirrorTreeApi =
    "https://hf-mirror.com/api/datasets/HDiffusion/"
    "historical-danbooru-tag-counts/tree/main";
constexpr const char* kHfDatasetBase =
    "https://huggingface.co/datasets/HDiffusion/"
    "historical-danbooru-tag-counts/resolve/main/";
constexpr const char* kHfMirrorDatasetBase =
    "https://hf-mirror.com/datasets/HDiffusion/"
    "historical-danbooru-tag-counts/resolve/main/";

struct HttpResult {
    QByteArray body;
    /// True when the server was reached (any HTTP status); false on transport
    /// failures such as a refused connection or a timeout.
    bool reachable=false;
};

HttpResult httpGet(const QString& url,int timeoutMs,const QString& proxyText)
{
    QNetworkAccessManager manager;
    // Always set the proxy explicitly: NoProxy is a genuinely direct
    // connection, independent of any system proxy configuration.
    manager.setProxy(networkProxyFromText(proxyText));
    QNetworkRequest request{QUrl(url)};   // braces: QUrl(url) would vexing-parse
    // The reply is awaited by a local event loop, so without a timeout a server
    // that accepts the connection and then goes quiet would keep this pool thread
    // (and therefore the whole process, see main.cpp) alive forever.
    request.setTransferTimeout(timeoutMs);
    QNetworkReply* reply = manager.get(request);

    QEventLoop loop;
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    loop.exec();
    HttpResult result;
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    result.reachable = reply->error() == QNetworkReply::NoError || status > 0;
    const QByteArray data = reply->readAll();
    if (reply->error() == QNetworkReply::NoError)
        result.body = data;
    reply->deleteLater();
    return result;
}

/// Newest `danbooru-YYYY-MM-DD.csv` in a HF repo tree API response.
QString latestDanbooruCsv(const QByteArray& data)
{
    const QJsonDocument doc = QJsonDocument::fromJson(data);
    if (!doc.isArray())
        return {};
    QStringList names;
    for (const QJsonValue& v : doc.array()) {
        const QString path =
            v.toObject().value(QStringLiteral("path")).toString();
        if (path.startsWith(QStringLiteral("danbooru-"))
            && path.endsWith(QStringLiteral(".csv")))
            names.append(path);
    }
    std::sort(names.begin(), names.end());   // ISO dates sort correctly
    return names.isEmpty() ? QString() : names.last();
}

bool downloadCandidates(const QStringList& candidates,const QString& base,
                        const QString& proxyText)
{
    for (const QString& name : candidates) {
        if (g_appShuttingDown)
            return false;
        const HttpResult result = httpGet(base + name, 60000, proxyText);
        if (!result.body.isEmpty()) {
            readCSV(std::stringstream(result.body.toStdString()));
            return true;
        }
        if (!result.reachable)
            break;   // host unreachable on this route: skip the date probes
    }
    return false;
}

} // namespace

void download_tags(){
    /*
     * Tag frequency source: HDiffusion/historical-danbooru-tag-counts on
     * Hugging Face - one full danbooru-YYYY-MM-DD.csv per day. The tree API
     * names the newest snapshot; if the API is unreachable, recent dates are
     * probed as a fallback so a stale binary date is never hard-coded here.
     *
     * Route order: a proxy already configured for the tag wiki is tried first;
     * otherwise direct huggingface.co comes first (reachable without a proxy in
     * most countries) and a local proxy is scanned only after that fails.
     * hf-mirror directly is the last resort.
     */
    const QString hfBase = QString::fromLatin1(kHfDatasetBase);
    const QString mirrorBase = QString::fromLatin1(kHfMirrorDatasetBase);

    QString proxy = configuredWikiProxy();
    bool proxyResolved = !proxy.isEmpty();
    const bool proxyFirst = !proxy.isEmpty();
    auto resolveProxy = [&]() -> QString {
        if (!proxyResolved) {
            proxyResolved = true;
            const QString detected = scanLocalProxyPort();
            if (!detected.isEmpty()) {
                telog(QStringLiteral("[tags] local proxy detected: %1").arg(detected));
                proxy = rememberDetectedWikiProxy(detected);
            }
        }
        return proxy;
    };

    QString latest;
    bool proxyApiFailed = false;
    bool directReachable = true;
    HttpResult hfTree;
    if (!proxy.isEmpty() && !g_appShuttingDown) {
        hfTree = httpGet(QString::fromLatin1(kHfTreeApi), 20000, proxy);
        latest = latestDanbooruCsv(hfTree.body);
        proxyApiFailed = latest.isEmpty();
    }
    if (latest.isEmpty() && !g_appShuttingDown) {
        hfTree = httpGet(QString::fromLatin1(kHfTreeApi), 20000, QString());
        directReachable = hfTree.reachable;
        latest = latestDanbooruCsv(hfTree.body);
    }
    if (latest.isEmpty() && !g_appShuttingDown && !proxyResolved) {
        const QString p = resolveProxy();
        if (!p.isEmpty()) {
            hfTree = httpGet(QString::fromLatin1(kHfTreeApi), 20000, p);
            latest = latestDanbooruCsv(hfTree.body);
            proxyApiFailed = latest.isEmpty();
        }
    }
    if (latest.isEmpty() && !g_appShuttingDown) {
        hfTree = httpGet(QString::fromLatin1(kHfMirrorTreeApi), 20000, QString());
        latest = latestDanbooruCsv(hfTree.body);
    }

    QStringList candidates;
    if (!latest.isEmpty()) {
        candidates << latest;
    } else {
        QDate day = QDate::currentDate();
        for (int i = 0; i < 21; ++i, day = day.addDays(-1))
            candidates << QStringLiteral("danbooru-%1.csv")
                              .arg(day.toString(QStringLiteral("yyyy-MM-dd")));
    }
    if (g_appShuttingDown)
        return;

    auto tryProxyDownload = [&]() -> bool {
        const QString p = resolveProxy();
        return !p.isEmpty() && !proxyApiFailed
            && downloadCandidates(candidates, hfBase, p);
    };
    if (proxyFirst) {
        if (tryProxyDownload())
            return;
        if (directReachable && downloadCandidates(candidates, hfBase, QString()))
            return;
    } else {
        if (directReachable && downloadCandidates(candidates, hfBase, QString()))
            return;
        if (tryProxyDownload())
            return;
    }
    if (downloadCandidates(candidates, mirrorBase, QString()))
        return;
    tewarn(QStringLiteral("failed to download danbooru tags from HF"));
}
void load_tags(){
    std::ifstream inf("./tag.tag", std::ios::binary);
    if(!inf.is_open()){
        telog("could not open tag path");
        teDetachTask("tags-download", download_tags);
        return;
    }
    unsigned int inwords_size;
    inf.read((char*)&inwords_size, sizeof(unsigned int));
    ctags.reserve(inwords_size);
    for (int i = 0; i < inwords_size; ++i) {
        ctags.push_back(ctag(inf));
    }
    inf.close();
    for (int i = 0; i < inwords_size; ++i) {
        ctag&thistag = ctags[i];
        if(thistag.frequency==0)
        {
            if(thistag.ref_pos>inwords_size-1){
                telog(QString("[load_tags]:Tag ref to a index which is out of range"));
                continue;
            }
            thistag.frequency=ctags[thistag.ref_pos].frequency;
        }
    }
}

std::pair<char *, int> compareStrings(const QString &str1, const QString &str2) {
    int len1 = str1.length();
    int len2 = str2.length();
    int diffIndex = 0;
    while (diffIndex < len1 && diffIndex < len2 && str1[diffIndex] == str2[diffIndex]) {
        diffIndex++;
    }

    QString subStr = str2.mid(diffIndex);
    int subStrLength = subStr.length()+1;
    char* cStyleSubStr = new char[subStrLength];
    memcpy(cStyleSubStr,subStr.toLatin1().data(),subStrLength);

    int charsToRemove = len1 - diffIndex;

    return {cStyleSubStr, charsToRemove};
}

getSuggestionTagsArray_type getSuggestionTagsArray(std::vector<ctag>& ctags, int l, int r, int max) {
    std::priority_queue<TagIndexPair, std::vector<TagIndexPair>, TagIndexPairCmp> minHeap(TagIndexPairCmp{});
    for (int i = l; i < r; ++i) {
        minHeap.push({ctags[i].frequency, i});
        if (minHeap.size() > max) {
            minHeap.pop();
        }
    }
    return minHeap;
}

