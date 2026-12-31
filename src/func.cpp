#include "func.h"
#include "autoeditorpage.h"

#include <QFile>
#include <QPointer>
#include <QTextStream>
#include <QCoreApplication>
#include <QDir>
#include "pch.h"
#include"mainwindow.h"
#include "danbooruclient.h"
#include "litemessage.h"
#include "task_runner.h"
#include "wikistore.h"

/// The merge pairing window's last two folders, persisted in config.json.
QString mergeARoot;
QString mergeBRoot;
bool datasetAutoPaste = true;

QString appConfigPath()
{
    return QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("config.json"));
}

QString appRuntimeStatePath()
{
    return QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("runtime_state.json"));
}

void setStyleSheetOnce(QWidget* widget,const QString& sheet){
    if (!widget)
        return;
    static const char* const kLastSheet = "teLastStyleSheet";
    if (widget->property(kLastSheet).toString() == sheet)
        return;                                 // already in place, do not re-parse
    widget->setProperty(kLastSheet,sheet);
    widget->setStyleSheet(sheet);
}

namespace {
constexpr const char* kSeparatorColor = "#4c8dff";
}

QWidget* makeGroupSeparator(QWidget* parent)
{
    auto* label = new QLabel(QStringLiteral("-"), parent);
    label->setAlignment(Qt::AlignCenter);
    label->setFixedWidth(7);
    label->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    label->setStyleSheet(QStringLiteral(
        "QLabel{color:#4c8dff;background:transparent;border:none;padding:0px;}"));
    return label;
}

QWidget* makeColumnSeparator(QWidget* parent)
{
    auto* host = new QWidget(parent);
    host->setFixedWidth(5);
    host->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    auto* layout = new QVBoxLayout(host);
    layout->setContentsMargins(2, 0, 2, 0);
    layout->setSpacing(0);
    auto* line = new QFrame(host);
    line->setFixedSize(1, 18);
    line->setStyleSheet(QStringLiteral("QFrame{background:%1;border:none;}")
                            .arg(QLatin1String(kSeparatorColor)));
    layout->addWidget(line, 0, Qt::AlignCenter);
    return host;
}

QWidget* makeRowSeparator(QWidget* parent)
{
    auto* host = new QWidget(parent);
    host->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    auto* layout = new QVBoxLayout(host);
    layout->setContentsMargins(6, 3, 6, 3);
    layout->setSpacing(0);
    auto* line = new QFrame(host);
    line->setFixedHeight(1);
    line->setStyleSheet(QStringLiteral("QFrame{background:%1;border:none;}")
                            .arg(QLatin1String(kSeparatorColor)));
    layout->addWidget(line);
    return host;
}

void setStateTextColor(QWidget* widget,const QColor& color)
{
    if (!widget)
        return;
    static const char* const kStateColor = "teStateColor";
    const QVariant cached = widget->property(kStateColor);
    if (cached.isValid() && cached.value<QColor>() == color)
        return;
    widget->setProperty(kStateColor,color);
    // Through the widget's own sheet, not through the palette: a sheet colour
    // always wins over a palette one, and the editors' page sheet sets
    // `*{color:white}` for every widget inside it, which would hide a palette
    // colour and stop a captured tag from turning green.
    //
    // setStyleSheetOnce() is what keeps it cheap: the sheet is only re-parsed
    // when the colour really changes (Qt re-parsing one costs about 6 ms per
    // combo box, see the regression harness, which measures this).
    setStyleSheetOnce(widget,QStringLiteral("color:%1;").arg(color.name()));
}

int findWidgetIndexInLayout(QBoxLayout* layout, QWidget* widget) {
    if (!layout || !widget)
        return -1;

    for (int i = 0; i < layout->count(); ++i) {
        QLayoutItem* item = layout->itemAt(i);
        if (item && item->widget() == widget) {
            return i;
        }
    }
    return -1;
}



extern QWidget* global_window;

void editorLayoutFix(editorListLayout&layout){
    extern QStringList editorNames;
    int size = editorNames.size();
    bool* ifExist = new bool[size]();
    for(QStringList& strlist:layout.editors){
        for(QString&str:strlist){
            for(int i=0;i<size;++i)
                if(editorNames[i]==str){
                    ifExist[i]=true;
                }
        }
    }
    if(layout.editors.size()==0)
        layout.editors.push_back({});
    for(int i=0;i<size;++i){
        if(ifExist[i])
            continue;
        // New users get every editor, in two columns. The second column starts
        // with NSFW and continues with decorations and wiki, whether NSFW mode
        // is on or off (off only masks captions, it does not remove the page).
        // Existing configurations keep their explicit column layout; only
        // missing editors are filled in here.
        if(editorNames[i]==QStringLiteral("nsfw")){
            while(layout.editors.size()<2)
                layout.editors.push_back({});
            // An older config saved while NSFW was off has decorations/wiki in
            // column two but no nsfw entry: put it above them, as the default.
            if(!layout.editors[1].contains(editorNames[i]))
                layout.editors[1].prepend(editorNames[i]);
            continue;
        }
        if(editorNames[i]==QStringLiteral("decorations")
           ||editorNames[i]==QStringLiteral("wiki")
           ||editorNames[i]==QStringLiteral("auto convert|delete")){
            while(layout.editors.size()<2)
                layout.editors.push_back({});
            layout.editors[1].push_back(editorNames[i]);
            continue;
        }
        layout.editors[0].push_back(editorNames[i]);
    }
    delete[] ifExist;
}

QVector<TagMarkOverride> tagDecorations;
bool tagEditPopupAlways=false;

void applyTagDecorations(){
    // One source, one place: the decorations dialog writes `tagDecorations` and
    // the registry applies it. Everything that displays a tag's look reads the
    // registry, so nothing else may keep a second copy of "this tag has an icon".
    TagMarkRegistry::instance().setOverrides(tagDecorations);
}


namespace {
std::function<void(const QString&)> g_wikiProxyChangedHandler;

QString wikiProxyFromConfigFile()
{
    QFile f(appConfigPath());
    if(!f.open(QFile::ReadOnly | QFile::Text))
        return {};
    const QByteArray data=f.readAll();
    f.close();
    QJsonParseError error;
    const QJsonDocument doc=QJsonDocument::fromJson(data,&error);
    if(error.error!=QJsonParseError::NoError||!doc.isObject())
        return {};
    return doc.object().value(QStringLiteral("wikiProxy")).toString().trimmed();
}
} // namespace

void setWikiProxyChangedHandler(WikiProxyChangedHandler handler)
{
    g_wikiProxyChangedHandler=std::move(handler);
}

QString configuredWikiProxy()
{
    const QString memory=wikiSettings.proxy.trimmed();
    if(!memory.isEmpty())
        return memory;
    const QString stored=wikiProxyFromConfigFile();
    if(!stored.isEmpty()){
        wikiSettings.proxy=stored;
        return stored;
    }
    return {};
}

QString rememberDetectedWikiProxy(const QString& detected)
{
    const QString existing=configuredWikiProxy();
    if(!existing.isEmpty())
        return existing;
    const QString value=detected.trimmed();
    if(value.isEmpty())
        return {};
    auto apply=[value]{
        if(wikiSettings.proxy.trimmed().isEmpty())
            wikiSettings.proxy=value;
        save_config();
        if(g_wikiProxyChangedHandler&&!wikiSettings.proxy.trimmed().isEmpty())
            g_wikiProxyChangedHandler(wikiSettings.proxy);
    };
    if(QCoreApplication::instance()
        &&QThread::currentThread()!=QCoreApplication::instance()->thread()){
        // persist on the GUI thread so it serialises with every other save_config().
        QMetaObject::invokeMethod(QCoreApplication::instance(),apply,Qt::QueuedConnection);
    }else{
        apply();
    }
    return value;
}

int load_config(){
    QFile f(appConfigPath());
    QJsonObject configObj;
    try{
        if(!f.open(QFile::ReadOnly | QFile::Text)){
            throw std::exception("[load_config]:failed to open config json file");
        }
        QTextStream stream(&f);
        stream.setEncoding(QStringConverter::Utf8);

        QString str = stream.readAll();
        f.close();

        QJsonParseError jsonError;
        QJsonDocument doc = QJsonDocument::fromJson(str.toUtf8(), &jsonError);
        if (jsonError.error != QJsonParseError::NoError && !doc.isNull()) {
            throw std::exception("[load_config]:error json");
        }
        configObj = doc.object();

        defaultPath = configObj.value("defaultPath").toString();
        // Optional: a config written before the merge window stored them simply
        // leaves both empty, which the window treats as "nothing remembered".
        mergeARoot = configObj.value("mergeARoot").toString();
        mergeBRoot = configObj.value("mergeBRoot").toString();
        if (configObj.contains("datasetAutoPaste"))
            datasetAutoPaste = configObj.value("datasetAutoPaste").toBool();

        if(configObj.contains("nsfwMode"))
            nsfwMode = configObj.value("nsfwMode").toInt();

        // Merge strength 0-3. A config written before the slider stored a
        // boolean `autoMergeTags`: false was "off" (level 0) and true the
        // former default (level 2).
        if(configObj.contains("mergeLevel")&&configObj.value("mergeLevel").isDouble()){
            mergeLevel=qBound(0,configObj.value("mergeLevel").toInt(2),3);
        }else{
            QJsonValue ifautoMergeV= configObj.value("autoMergeTags");
            if(ifautoMergeV.isBool())
                mergeLevel=ifautoMergeV.toBool()?2:0;
        }
        setTagTextNormalization(true);

        QJsonValue autoSaveSecV = configObj.value("autoSaveSecs");
        if(autoSaveSecV.isDouble())
            autoSaveSec = autoSaveSecV.toInt();

        if(configObj.contains("tagEditPopup"))
            tagEditPopupAlways = configObj.value("tagEditPopup").toBool();

        // Wiki (S13): the cache mode / folder, the example-image switch and the
        // Danbooru identity. Missing keys keep the defaults so an old config
        // stays valid.
        if(configObj.contains("wikiCacheMode")){
            const int mode=configObj.value("wikiCacheMode").toInt(0);
            if(mode>=int(WikiCacheMode::Disk)&&mode<=int(WikiCacheMode::Off))
                wikiSettings.cacheMode=static_cast<WikiCacheMode>(mode);
        }
        if(configObj.contains("wikiCacheDir"))
            wikiSettings.cacheDir=configObj.value("wikiCacheDir").toString();
        if(configObj.contains("wikiFetchImages"))
            wikiSettings.fetchImages=configObj.value("wikiFetchImages").toBool(true);
        if(configObj.contains("wikiClearCacheOnExit"))
            wikiSettings.clearCacheOnExit=configObj.value("wikiClearCacheOnExit").toBool(false);
        if(configObj.contains("danbooruUserId"))
            wikiSettings.userId=configObj.value("danbooruUserId").toString();
        if(configObj.contains("danbooruApiKey"))
            wikiSettings.apiKey=configObj.value("danbooruApiKey").toString();
        if(configObj.contains("wikiProxy"))
            wikiSettings.proxy=configObj.value("wikiProxy").toString();

        QJsonArray customTagsArray = configObj.value("customTags").toArray();
        for(QJsonValue v:customTagsArray){
            custom_tags.push_back(v.toString());
        }

        loadAutoEditSettings(configObj);

        // Per-tag icon/colour overrides (settings dialog).
        tagDecorations.clear();
        for(const QJsonValue& value:configObj.value("tagDecorations").toArray()){
            const QJsonObject item=value.toObject();
            TagMarkOverride override;
            override.tag=item.value("tag").toString();
            override.color=item.value("color").toString();
            override.icon=item.value("icon").toString();
            if(!override.tag.isEmpty())
                tagDecorations.push_back(override);
        }

        QJsonArray mainWindowSplitterLengthArr = configObj.value("mainWindowSplitterLength").toArray();
        if(!mainWindowSplitterLengthArr.isEmpty())
            for(int i =0;i<MainWindowWidgetCount;++i){
                mainWindowSplitterLength[i]=mainWindowSplitterLengthArr[i].toInt();
            }

        QJsonArray mainWindowSizeArr = configObj.value("mainWindowSize").toArray();
        if(!mainWindowSizeArr.isEmpty())
            mainwindowGeometry = {mainWindowSizeArr[0].toInt(),mainWindowSizeArr[1].toInt(),mainWindowSizeArr[2].toInt(),mainWindowSizeArr[3].toInt()};

        QJsonArray editorListPages = configObj.value("editorListPages").toArray();
        for(QJsonValue v:editorListPages){
            QJsonArray editorObjs = v.toArray();
            QStringList pageEditorsStrList;
            for(QJsonValue editorObjstr:editorObjs){
                pageEditorsStrList.push_back(editorObjstr.toString());
            }
            editorlistlayout.editors.push_back(std::move(pageEditorsStrList));
        }
    }catch(std::exception &e){
        telog(e.what());
    }
    editorLayoutFix(editorlistlayout);
    return -1;
}
bool isOpenBracket(const std::string &s) {
    return s == "(" || s == "\\(";
}

bool isCloseBracket(const std::string &s) {
    return s == ")" || s == "\\)";
}

std::string joinTag(const teTag& tag) {
    std::string res;
    int wordCount = tag.words.size();
    for (int i = 0; i < wordCount; ++i) {
        std::string currentWord = tag.words[i]->text.toStdString();
        if (i == 0) {
            res += currentWord;
        } else {
            if (isCloseBracket(currentWord)) {
                res += currentWord;
            }
            else {
                std::string prevWord = tag.words[i-1]->text.toStdString();
                if (isOpenBracket(prevWord)) {
                    res += currentWord;
                }
                else {
                    res += " " + currentWord;
                }
            }
        }
    }
    return res;
}

int save_config() {
    QJsonDocument doc;
    QJsonObject configObj;

    configObj.insert("mergeLevel", mergeLevel);
    configObj.insert("autoSaveSecs", autoSaveSec);

    configObj.insert("defaultPath", defaultPath);
    if (!mergeARoot.isEmpty())
        configObj.insert("mergeARoot", mergeARoot);
    if (!mergeBRoot.isEmpty())
        configObj.insert("mergeBRoot", mergeBRoot);
    configObj.insert("datasetAutoPaste", datasetAutoPaste);

    QJsonArray customTags;
    if (custom_controls)
        for (const auto& [name, control] : *custom_controls) {
            Q_UNUSED(control);
            customTags.append(name);
        }
    configObj.insert("customTags", customTags);
    configObj.insert("nsfwMode", nsfwMode);
    configObj.insert("tagEditPopup", tagEditPopupAlways);
    configObj.insert("wikiCacheMode", int(wikiSettings.cacheMode));
    if(!wikiSettings.cacheDir.isEmpty())
        configObj.insert("wikiCacheDir", wikiSettings.cacheDir);
    configObj.insert("wikiFetchImages", wikiSettings.fetchImages);
    configObj.insert("wikiClearCacheOnExit", wikiSettings.clearCacheOnExit);
    configObj.insert("danbooruUserId", wikiSettings.userId);
    if(!wikiSettings.apiKey.isEmpty())
        configObj.insert("danbooruApiKey", wikiSettings.apiKey);
    configObj.insert("wikiProxy", wikiSettings.proxy);
    // The splitter sizes and the geometry can only be read while the window
    // exists; saving after destruction would dereference freed memory.
    if (global_window) {
        QJsonArray mainWindowSplitterLengthArr;
        QList<int> mainwindowSplitterSizes = static_cast<MainWindow*>(global_window)->splitter->sizes();
        for(int i =0;i<MainWindowWidgetCount;++i){
            mainWindowSplitterLengthArr.push_back(mainwindowSplitterSizes[i]);
        }
        configObj.insert("mainWindowSplitterLength", mainWindowSplitterLengthArr);

        // mainwindowGeometry tracks the last floating (not maximized, not
        // vertically/fully snapped) rectangle, updated by MainWindow itself.
        // Saving the live geometry while snapped or maximized would restore a
        // strange tall/full-screen window on the next launch.
        const QRect windowGeom = mainwindowGeometry.width() > 0
                                     ? mainwindowGeometry
                                     : global_window->geometry();
        QJsonArray mainWindowSizeArr;
        mainWindowSizeArr.append(windowGeom.x());
        mainWindowSizeArr.append(windowGeom.y());
        mainWindowSizeArr.append(windowGeom.width());
        mainWindowSizeArr.append(windowGeom.height());
        configObj.insert("mainWindowSize", mainWindowSizeArr);
    }

    QJsonArray editorlistPages;
    for (QStringList &strlist : editorlistlayout.editors) {
        QJsonArray pageEditors;
        for (QString &str : strlist) {
            pageEditors.append(str);
        }
        editorlistPages.append(pageEditors);
    }
    configObj.insert("editorListPages", editorlistPages);

    QJsonArray tagDecorationArr;
    for(const TagMarkOverride& item:tagDecorations){
        QJsonObject obj;
        obj.insert("tag",item.tag);
        if(!item.color.isEmpty())
            obj.insert("color",item.color);
        if(!item.icon.isEmpty())
            obj.insert("icon",item.icon);
        tagDecorationArr.append(obj);
    }
    configObj.insert("tagDecorations", tagDecorationArr);
    saveAutoEditSettings(configObj);

    {
    QFile previous(appConfigPath());
        if (previous.open(QFile::ReadOnly | QFile::Text)) {
            const QJsonDocument previousDoc = QJsonDocument::fromJson(previous.readAll());
            previous.close();
            if (previousDoc.isObject() && previousDoc.object().contains("foo1"))
                configObj.insert("foo1", previousDoc.object().value("foo1"));
        }
    }

    doc.setObject(configObj);
    QFile f(appConfigPath());
    if (f.open(QFile::WriteOnly | QFile::Text)) {
        QTextStream stream(&f);
        stream.setEncoding(QStringConverter::Utf8);
        stream << doc.toJson();
        f.close();
        return 0;
    }
    return -1;
}

namespace {
enum class UpdateRetry {
    None,
    Direct,
    DetectProxy
};

struct UpdateCheckSession {
    QPointer<MainWindow> window;
    QVersionNumber currentVersion;
    bool promptPending = false;
    QVersionNumber latestVersion;
    QUrl downloadUrl;
};

void sendUpdateAttempt(const std::shared_ptr<UpdateCheckSession>& session,
                       const QString& proxyText, bool viaProxy,
                       UpdateRetry retry, const QString& commitProxy = QString());

QUrl updateDownloadUrl(const QJsonObject& release)
{
    const QJsonArray assets = release.value(QStringLiteral("assets")).toArray();
    for (const QJsonValue& value : assets) {
        const QJsonObject asset = value.toObject();
        if (asset.value(QStringLiteral("name")).toString().compare(
                QStringLiteral("tag_quick_editor_windows.zip"),
                Qt::CaseInsensitive) != 0)
            continue;
        const QUrl url(asset.value(QStringLiteral("browser_download_url")).toString());
        if (url.isValid() && !url.isEmpty())
            return url;
    }
    return {};
}

void showUpdatePromptWhenFree(const std::shared_ptr<UpdateCheckSession>& session)
{
    if (!session->window || !session->promptPending)
        return;
    if (liteActivePromptCount() > 0) {
        // An unsaved-changes (or other) prompt is open: it always goes first.
        QTimer::singleShot(100, session->window, [session] {
            showUpdatePromptWhenFree(session);
        });
        return;
    }
    session->promptPending = false;
    const int answer = liteMessage(
        session->window,
        QCoreApplication::translate("MainWindow", "Update Available"),
        QCoreApplication::translate("MainWindow",
                                    "New version %1 is available. Download now?")
            .arg(session->latestVersion.toString()),
        {{QCoreApplication::translate("MainWindow", "No"), 0},
         {QCoreApplication::translate("MainWindow", "Yes"), 1}},
        LiteMessageIcon::Question, 1);
    if (answer == 1 && !session->downloadUrl.isEmpty())
        QDesktopServices::openUrl(session->downloadUrl);
}

void scanLocalProxyForUpdate(const std::shared_ptr<UpdateCheckSession>& session)
{
    QObject* context = QCoreApplication::instance();
    if (!context)
        return;
    teDetachTask("update-proxy-scan", [session, context] {
        if (g_appShuttingDown)
            return;
        const QString detected = scanLocalProxyPort();
        if (detected.isEmpty() || g_appShuttingDown)
            return;
        QMetaObject::invokeMethod(context, [session, detected] {
            if (!session->window)
                return;
            const QString configuredNow = configuredWikiProxy();
            if (!configuredNow.isEmpty()) {
                sendUpdateAttempt(session, configuredNow, true, UpdateRetry::None);
                return;
            }
            // Candidate only: remember it once the request through it succeeds.
            sendUpdateAttempt(session, detected, true, UpdateRetry::None, detected);
        }, Qt::QueuedConnection);
    });
}

void handleUpdateReply(const std::shared_ptr<UpdateCheckSession>& session,
                       QNetworkReply* reply, QNetworkAccessManager* manager,
                       bool viaProxy, UpdateRetry retry,
                       const QString& commitProxy)
{
    const QByteArray body = reply->readAll();
    const int status =
        reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QNetworkReply::NetworkError netError = reply->error();
    const QString errorText = reply->errorString();
    reply->deleteLater();
    manager->deleteLater();

    QJsonDocument doc;
    QString failure;
    if (netError != QNetworkReply::NoError) {
        failure = status > 0
            ? QStringLiteral("HTTP %1: %2").arg(status).arg(errorText)
            : errorText;
    } else {
        QJsonParseError parseError{};
        doc = QJsonDocument::fromJson(body, &parseError);
        if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
            failure = QStringLiteral("invalid JSON: %1").arg(parseError.errorString());
        } else if (!doc.object().value(QStringLiteral("tag_name")).isString()) {
            failure = QStringLiteral("release data has no tag name");
        }
    }

    if (!failure.isEmpty()) {
        telog(QStringLiteral("update check failed (%1): %2")
                  .arg(viaProxy ? QStringLiteral("proxy") : QStringLiteral("direct"),
                       failure));
        if (retry == UpdateRetry::Direct && status != 404) {
            // A configured wiki proxy may be stale or temporarily down; one
            // direct attempt still goes through the normal error handling.
            sendUpdateAttempt(session, QString(), false, UpdateRetry::None);
            return;
        }
        if (retry == UpdateRetry::DetectProxy && status != 404) {
            const QString configuredNow = configuredWikiProxy();
            if (!configuredNow.isEmpty()) {
                // The tag download may have detected and remembered a proxy
                // while this request was in flight.
                sendUpdateAttempt(session, configuredNow, true, UpdateRetry::None);
            } else {
                scanLocalProxyForUpdate(session);
            }
        }
        return;
    }

    if (!commitProxy.isEmpty()) {
        const QString committed = rememberDetectedWikiProxy(commitProxy);
        if (!committed.isEmpty())
            telog(QStringLiteral("[update] local proxy verified: %1").arg(committed));
    }

    const QJsonObject json = doc.object();
    if (json.value(QStringLiteral("draft")).toBool()
        || json.value(QStringLiteral("prerelease")).toBool()) {
        telog(QStringLiteral("update check: latest release is not stable"));
        return;
    }
    if (!session->window)
        return;
    const QString rawTag = json.value(QStringLiteral("tag_name")).toString().trimmed();
    QString versionText = rawTag;
    if (versionText.startsWith(QLatin1Char('v'), Qt::CaseInsensitive))
        versionText.remove(0, 1);
    const QVersionNumber latestVersion = QVersionNumber::fromString(versionText);
    if (latestVersion.isNull()) {
        telog(QStringLiteral("update check: unrecognised release version: %1").arg(rawTag));
        return;
    }
    if (!(latestVersion > session->currentVersion))
        return;

    const QUrl downloadUrl = updateDownloadUrl(json);
    if (downloadUrl.isEmpty()) {
        telog(QStringLiteral("update check: release %1 has no tag_quick_editor_windows.zip")
                  .arg(rawTag));
        return;
    }
    session->latestVersion = latestVersion;
    session->downloadUrl = downloadUrl;
    session->promptPending = true;
    showUpdatePromptWhenFree(session);
}

void sendUpdateAttempt(const std::shared_ptr<UpdateCheckSession>& session,
                       const QString& proxyText, bool viaProxy, UpdateRetry retry,
                       const QString& commitProxy)
{
    if (!session->window)
        return;
    auto* manager = new QNetworkAccessManager(session->window);
    // Explicit proxy, like the wiki and tag-download clients: an empty value
    // means a direct connection independent of the system proxy setting.
    manager->setProxy(networkProxyFromText(proxyText));

    QNetworkRequest request{QUrl(QStringLiteral(
        "https://api.github.com/repos/Antision/tag_quick_editor/releases/latest"))};
    request.setRawHeader("User-Agent", "TagQuickEditor/" +
                           QCoreApplication::applicationVersion().toUtf8());
    request.setRawHeader("Accept", "application/vnd.github+json");
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    // No reply is worth a stuck request: the socket is given one idle timeout.
    request.setTransferTimeout(8000);

    QNetworkReply* reply = manager->get(request);
    QObject::connect(reply, &QNetworkReply::finished, manager,
                     [session, reply, manager, viaProxy, retry, commitProxy] {
        handleUpdateReply(session, reply, manager, viaProxy, retry, commitProxy);
    });
}
} // namespace

void MainWindow::checkForUpdate() {
    // Asynchronous on purpose: running a nested QEventLoop before a.exec()
    // would leave the visible window unable to close for as long as the request
    // lasts (on a slow answer, seconds), because quit() would only end the nested
    // loop.
    auto session = std::make_shared<UpdateCheckSession>();
    session->window = this;
    session->currentVersion =
        QVersionNumber::fromString(QCoreApplication::applicationVersion());

    // Shared with wiki/tag download: use an explicitly configured proxy first,
    // otherwise go direct and probe local proxy ports only after that fails.
    const QString configuredProxy = configuredWikiProxy();
    if (!configuredProxy.isEmpty())
        sendUpdateAttempt(session, configuredProxy, true, UpdateRetry::Direct);
    else
        sendUpdateAttempt(session, QString(), false, UpdateRetry::DetectProxy);
}
double getWindowScale(HWND hwnd)
{
    // Dynamically obtain GetDpiForWindow (Windows 10/1607+), compatible with lower versions
    typedef UINT(WINAPI *GetDpiForWindow_t)(HWND);
    static GetDpiForWindow_t pGetDpiForWindow = reinterpret_cast<GetDpiForWindow_t>(
        GetProcAddress(GetModuleHandleW(L"user32"), "GetDpiForWindow"));

    UINT dpi = 96; // fallback
    if (pGetDpiForWindow) {
        dpi = pGetDpiForWindow(hwnd);
    } else {
        // fallback: Read DPI from device context (old method)
        HDC hdc = GetDC(hwnd);
        if (hdc) {
            dpi = GetDeviceCaps(hdc, LOGPIXELSX);
            ReleaseDC(hwnd, hdc);
        }
    }
    return static_cast<double>(dpi) / 96.0;
}
