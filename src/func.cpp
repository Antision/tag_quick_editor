#include "func.h"

#include <QFile>
#include <QTextStream>
#include "pch.h"
#include"mainwindow.h"
#include "wikistore.h"

/// The merge pairing window's last two folders, persisted in config.json.
QString mergeARoot;
QString mergeBRoot;
bool datasetAutoPaste = true;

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
        // The nsfw editor occupies the second column alone: it is not the same workflow as the regular tag editor. Putting it into the first column will
        // That column is squeezed to the point where it overflows horizontally (this is the default layout you get when you start it for the first time after passing adult authentication).
        // Users who already have a configuration are not affected - only editors "not at all in the configuration" are processed here.
        if(editorNames[i]==QStringLiteral("nsfw") && nsfwMode>0){
            if(layout.editors.size()<2)
                layout.editors.push_back({});
            layout.editors[1].push_back(editorNames[i]);
            continue;
        }
        // Decoration (and later the wiki page) lives in the second column even
        // without NSFW: the default is two columns from the first start.
        if(editorNames[i]==QStringLiteral("decorations")){
            while(layout.editors.size()<2)
                layout.editors.push_back({});
            layout.editors[1].push_back(editorNames[i]);
            continue;
        }
        if(editorNames[i]==QStringLiteral("wiki")){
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
QString wikiProxyFromConfigFile()
{
    QFile f(QStringLiteral("./config.json"));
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
    QFile f("./config.json");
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
        if(wikiSettings.userId.trimmed().isEmpty())
            wikiSettings.userId=QStringLiteral("1229128");
        if(configObj.contains("danbooruApiKey"))
            wikiSettings.apiKey=configObj.value("danbooruApiKey").toString();
        if(configObj.contains("wikiProxy"))
            wikiSettings.proxy=configObj.value("wikiProxy").toString();

        QJsonArray customTagsArray = configObj.value("customTags").toArray();
        for(QJsonValue v:customTagsArray){
            custom_tags.push_back(v.toString());
        }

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

        // In the maximized state, x()/y()/width()/height() is the rectangle covering the work area, save it for next time
        // Upon startup, it becomes a normal window that fills the screen: a rectangle that stores the normal state.
        const QRect windowGeom = global_window->isMaximized() ? global_window->normalGeometry()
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

    {
        QFile previous("./config.json");
        if (previous.open(QFile::ReadOnly | QFile::Text)) {
            const QJsonDocument previousDoc = QJsonDocument::fromJson(previous.readAll());
            previous.close();
            if (previousDoc.isObject() && previousDoc.object().contains("foo1"))
                configObj.insert("foo1", previousDoc.object().value("foo1"));
        }
    }

    doc.setObject(configObj);
    QFile f("./config.json");
    if (f.open(QFile::WriteOnly | QFile::Text)) {
        QTextStream stream(&f);
        stream.setEncoding(QStringConverter::Utf8);
        stream << doc.toJson();
        f.close();
        return 0;
    }
    return -1;
}

void MainWindow::checkForUpdate() {
    // Asynchronous on purpose: running a nested QEventLoop before a.exec()
    // would leave the visible window unable to close for as long as the request
    // lasts (on a slow answer, seconds), because quit() would only end the nested
    // loop.
    QNetworkAccessManager *manager = new QNetworkAccessManager(this);
    const QVersionNumber currentVersion = QVersionNumber::fromString(qApp->applicationVersion());

    QNetworkRequest request(QUrl("https://api.github.com/repos/Antision/tag_quick_editor/releases/latest"));
    request.setRawHeader("User-Agent", "TagQuickEditor/"+qApp->applicationVersion().toUtf8());
    // No reply is worth a stuck request: the socket is given one idle timeout.
    request.setTransferTimeout(8000);

    QNetworkReply *reply = manager->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply, currentVersion]{
        reply->deleteLater();

        if (reply->error()) {
            telog(QStringLiteral("update check failed: %1").arg(reply->errorString()));
            return;
        }

        QJsonParseError parseError{};
        QJsonDocument doc = QJsonDocument::fromJson(reply->readAll(), &parseError);
        if (parseError.error != QJsonParseError::NoError) {
            telog(QStringLiteral("update check: invalid JSON: %1").arg(parseError.errorString()));
            return;
        }

        QJsonObject json = doc.object();
        if (!json.contains("tag_name") || !json["tag_name"].isString()) {
            telog(QStringLiteral("update check: release data has no tag name"));
            return;
        }

        const QVersionNumber latestVersion = QVersionNumber::fromString(json["tag_name"].toString().remove('v'));
        if (!(latestVersion > currentVersion))
            return;

        QJsonArray assets = json["assets"].toArray();
        if (assets.isEmpty())
            return;
        QUrl downloadUrl = assets[0].toObject()["browser_download_url"].toString();
        QMessageBox::StandardButton answer = QMessageBox::question(
            this,
            tr("Update Available"),
            tr("New version %1 is available. Download now?").arg(latestVersion.toString()),
            QMessageBox::Yes|QMessageBox::No
            );
        if (answer == QMessageBox::Yes)
            QDesktopServices::openUrl(downloadUrl);
    });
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
