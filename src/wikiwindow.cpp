#include "wikiwindow.h"
#include "animations.h"
#include "danbooruclient.h"
#include "fonts.h"
#include "func.h"
#include "litemessage.h"
#include "litewidget.h"
#include "log.h"
#include "mainwindow.h"
#include "menustyle.h"
#include "svgicon.h"
#include "testyle.h"
#include "wikiservice.h"
#include "wikitext.h"

#include <QAction>
#include <QAbstractItemDelegate>
#include <QCheckBox>
#include <QClipboard>
#include <QCloseEvent>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QScreen>
#include <QScrollBar>
#include <QShortcut>
#include <QSignalBlocker>
#include <QSplitter>
#include <QTabWidget>
#include <QTextDocument>
#include <QTextCursor>
#include <QTextImageFormat>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <algorithm>
#include <memory>

// ---------------------------------------------------------------- render view

WikiRenderView::WikiRenderView(QWidget* parent)
    :QTextBrowser(parent)
{
    setOpenLinks(false);
    setOpenExternalLinks(false);
    setFrameShape(QFrame::NoFrame);
    setStyleSheet(QStringLiteral(
        "QTextBrowser{background-color:rgb(14,14,14);color:#f0f0f0;"
        "border:none;padding:6px;}"));
    QPalette pal=palette();
    pal.setColor(QPalette::Base,QColor(14,14,14));
    pal.setColor(QPalette::Text,QColor(240,240,240));
    pal.setColor(QPalette::Link,QColor(125,220,159));
    setPalette(pal);
    setFont(QFont(appFontFamily(),12));
    connect(this,&QTextBrowser::anchorClicked,this,[this](const QUrl& url){
        if(m_linkHandler)
            m_linkHandler(url);
    });
}

void WikiRenderView::setPage(const WikiCachedPage& page,bool keepScroll)
{
    const int scroll=verticalScrollBar()->value();
    m_images=page.images;
    m_tokenPostUrls=page.tokenPostUrls;
    // A page snapshot can be older than the last alias click: async image and
    // fetch callbacks keep the WikiCachedPage they captured before the user
    // toggled a chip. The header must always show the store's live alias state
    // for this tab, otherwise a late callback repaints a freshly toggled chip in
    // its old colour (the bug reproduced 2026-12-30: store ON, document grey).
    QStringList aliases=page.aliases;
    QStringList shownAliases=page.shownAliases;
    const QString tag=property("wikiTagName").toString();
    if(!tag.isEmpty()){
        if(const WikiRecord* record=WikiStore::instance().record(tag)){
            aliases=record->aliases;
            shownAliases=record->shownAliases;
        }
    }
    QString header;
    if(!page.title.isEmpty()){
        header+=QStringLiteral("<h1 style=\"color:#56c8ff;\">%1</h1>")
                    .arg(page.title.toHtmlEscaped());
        if(!aliases.isEmpty()){
            header+=QStringLiteral("<p>");
            for(const QString& alias:aliases){
                // Clicking an alias shows/hides it on the tag rows: green = shown,
                // grey = hidden. The scheme is handled by
                // WikiBrowserWindow::toggleAliasShown().
                const bool shown=shownAliases.contains(alias);
                const QString href=QStringLiteral("wikialias:")
                    +QString::fromLatin1(QUrl::toPercentEncoding(alias));
                // A span inside the link: QTextDocument paints the span background,
                // not the one of the <a>.
                header+=QStringLiteral("<a href=\"%1\" style=\"text-decoration:none;\">"
                                      "<span style=\"%2\">&nbsp;%3&nbsp;</span></a>&nbsp;")
                    .arg(href.toHtmlEscaped(),
                         shown?QStringLiteral("background-color:#173d3e;color:#9dfda7;")
                              :QStringLiteral("background-color:#2a2a2a;color:#8a8a8a;"),
                         alias.toHtmlEscaped());
            }
            header+=QStringLiteral("<span style=\"color:#7a7a7a;\">click an alias to show/hide "
                                   "it on the tag rows</span></p>");
        }
    }
    setHtml(wikitools::wrapPageHtml(header+page.html));
    document()->setBaseUrl(QUrl(page.baseUrl.isEmpty()
                                    ?QStringLiteral("https://danbooru.donmai.us/")
                                    :page.baseUrl));
    verticalScrollBar()->setValue(keepScroll?scroll:0);
}

void WikiRenderView::setMessage(const QString& message)
{
    m_images.clear();
    m_tokenPostUrls.clear();
    setHtml(wikitools::wrapPageHtml(
        QStringLiteral("<p>%1</p>").arg(message.toHtmlEscaped())));
}

void WikiRenderView::setLinkHandler(std::function<void(const QUrl&)> handler)
{
    m_linkHandler=std::move(handler);
}

void WikiRenderView::setImageContextHandler(
    std::function<void(const QImage&,const QString&,const QPoint&)> handler)
{
    m_imageContextHandler=std::move(handler);
}

QVariant WikiRenderView::loadResource(int type,const QUrl& name)
{
    if(type==QTextDocument::ImageResource&&name.scheme()==QStringLiteral("wikiimg")){
        QString file=name.path();
        if(file.startsWith(QLatin1Char('/')))
            file.remove(0,1);
        if(file.isEmpty())
            file=name.host();
        if(file.isEmpty())
            return QVariant();
        const QImage image=m_images.value(file);
        if(image.isNull())
            return QVariant();
        constexpr int maxWidth=560;
        if(image.width()>maxWidth)
            return QVariant(image.scaledToWidth(maxWidth,Qt::SmoothTransformation));
        return QVariant(image);
    }
    return QTextBrowser::loadResource(type,name);
}

bool WikiRenderView::imageAt(const QPoint& viewportPos,QImage* image,
                             QString* postUrl) const
{
    QTextDocument* doc=document();
    if(!doc)
        return false;

    // QTextCursor::charFormat() answers with the character *before* the cursor
    // (and the first character's format at position 0), so the character at
    // `position` is read by selecting exactly that character.
    const auto imageNameAt=[doc](int position)->QString{
        if(position<0||position>=doc->characterCount()-1)
            return QString();
        QTextCursor cursor(doc);
        cursor.setPosition(position);
        cursor.setPosition(position+1,QTextCursor::KeepAnchor);
        const QTextCharFormat format=cursor.charFormat();
        if(!format.isImageFormat())
            return QString();
        return format.toImageFormat().name();
    };
    // The box of one character cell in viewport coordinates: selecting exactly
    // that character makes cursorRect() return its rect.
    const auto cellRect=[this,doc](int position)->QRect{
        QTextCursor cursor(doc);
        cursor.setPosition(position);
        cursor.setPosition(position+1,QTextCursor::KeepAnchor);
        return cursorRect(cursor);
    };

    // cursorForPosition() answers with the nearest caret, and two adjacent
    // images share the caret between them: the right half of the first and the
    // left half of the second both map to it. Match the click against the cell
    // boxes instead; the nearest box is only the fallback for a click outside
    // every image cell (padding, or text beside a thumbnail).
    const int position=cursorForPosition(viewportPos).position();
    QString name;
    int bestDistance=-1;
    for(int index : {position-1,position,position+1}){
        const QString candidate=imageNameAt(index);
        if(candidate.isEmpty())
            continue;
        const QRect rect=cellRect(index);
        if(rect.contains(viewportPos)){
            name=candidate;
            break;
        }
        const int dx=qMax(0,qMax(rect.left()-viewportPos.x(),viewportPos.x()-rect.right()));
        const int dy=qMax(0,qMax(rect.top()-viewportPos.y(),viewportPos.y()-rect.bottom()));
        const int distance=dx+dy;
        if(bestDistance<0||distance<bestDistance){
            bestDistance=distance;
            name=candidate;
        }
    }
    if(name.isEmpty())
        return false;
    QString token;
    const QUrl source(name);
    if(source.scheme()==QStringLiteral("wikiimg")){
        token=source.path();
        if(token.startsWith(QLatin1Char('/')))
            token.remove(0,1);
        if(token.isEmpty())
            token=source.host();
    }else{
        token=WikiStore::instance().imageTokenForUrl(name);
    }
    QImage loaded=m_images.value(token);
    if(loaded.isNull())
        loaded=WikiStore::instance().loadImage(token);
    if(loaded.isNull())
        return false;
    QString post=m_tokenPostUrls.value(token);
    if(post.isEmpty()){
        const QString anchor=anchorAt(viewportPos);
        if(!anchor.isEmpty()){
            QUrl target(anchor);
            if(target.isRelative())
                target=document()->baseUrl().resolved(target);
            post=target.toString();
        }
    }
    if(image)
        *image=loaded;
    if(postUrl)
        *postUrl=post;
    return true;
}

void WikiRenderView::contextMenuEvent(QContextMenuEvent* event)
{
    if(!event)
        return;
    if(m_imageContextHandler){
        QImage image;
        QString postUrl;
        if(imageAt(event->pos(),&image,&postUrl)){
            m_imageContextHandler(image,postUrl,event->globalPos());
            event->accept();
            return;
        }
    }
    // QTextBrowser's own context menu is the platform's light standard menu,
    // whose white labels are unreadable under the app's dark text colour. Build
    // the same standard menu here with the app's dark popup sheet; the link
    // entries QTextBrowser adds stay.
    QMenu* menu=createStandardContextMenu(event->pos());
    if(!menu){
        QTextBrowser::contextMenuEvent(event);
        return;
    }
    const QString anchor=anchorAt(event->pos());
    if(!anchor.isEmpty()){
        QUrl target(anchor);
        if(target.isRelative())
            target=document()->baseUrl().resolved(target);
        QAction* openLink=menu->addAction(QStringLiteral("Open link"));
        connect(openLink,&QAction::triggered,this,[this,target]{
            if(m_linkHandler)
                m_linkHandler(target);
            else
                QDesktopServices::openUrl(target);
        });
        QAction* copyLink=menu->addAction(QStringLiteral("Copy link location"));
        connect(copyLink,&QAction::triggered,this,[anchor]{
            QGuiApplication::clipboard()->setText(anchor);
        });
    }
    menu->setStyleSheet(commonui::menuSheet());
    menu->exec(event->globalPos());
    delete menu;
    event->accept();
}

namespace {
class WikiImagePreview : public LiteWidget
{
public:
    explicit WikiImagePreview(QWidget* parent=nullptr)
        :LiteWidget(parent)
    {
        takeContentWidget();
        setWindowFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint
                       | Qt::NoDropShadowWindowHint);
        setObjectName(QStringLiteral("wikiImagePreview"));
        setAttribute(Qt::WA_DeleteOnClose, true);
        setMouseTracking(true);
        setFocusPolicy(Qt::StrongFocus);
    }

    void setOpenPostHandler(std::function<void(const QString&)> handler)
    {
        m_openPost=std::move(handler);
    }

    void open(const QImage& image,const QString& postUrl,const QPoint& globalPos)
    {
        m_image=image;
        m_postUrl=postUrl;
        m_zoom=1.0;
        if(!image.isNull()){
            QScreen* screen=QGuiApplication::screenAt(globalPos);
            if(!screen)
                screen=QGuiApplication::primaryScreen();
            if(screen){
                const QRect available=screen->availableGeometry();
                const qreal fit=qMin(qreal(available.width()-8)/image.width(),
                                     qreal(available.height()-8)/image.height());
                if(fit<1.0)
                    m_zoom=qMax(0.05,fit);
            }
        }
        updateGeometryFor(globalPos);
        show();
        raise();
        activateWindow();
        setFocus(Qt::ActiveWindowFocusReason);
    }

protected:
    void paintEvent(QPaintEvent* event) override
    {
        LiteWidget::paintEvent(event);
        if(m_image.isNull())
            return;
        QPainter painter(this);
        painter.setRenderHint(QPainter::SmoothPixmapTransform,true);
        painter.drawImage(rect().adjusted(1,1,-1,-1),m_image);
    }

    void wheelEvent(QWheelEvent* event) override
    {
        const int delta=event->angleDelta().y();
        if(delta==0){
            event->ignore();
            return;
        }
        m_zoom=qBound(0.05,m_zoom*(delta>0?1.15:1.0/1.15),8.0);
        updateGeometryFor(event->globalPosition().toPoint());
        event->accept();
    }

    void mousePressEvent(QMouseEvent* event) override
    {
        if(event->button()==Qt::LeftButton){
            if((event->modifiers()&Qt::ShiftModifier)
               &&!m_postUrl.isEmpty()&&m_openPost)
                m_openPost(m_postUrl);
            close();
            event->accept();
            return;
        }
        LiteWidget::mousePressEvent(event);
    }

    void leaveEvent(QEvent* event) override
    {
        QWidget::leaveEvent(event);
        close();
    }

    void keyPressEvent(QKeyEvent* event) override
    {
        if(event->key()==Qt::Key_Escape){
            close();
            event->accept();
            return;
        }
        LiteWidget::keyPressEvent(event);
    }

private:
    void updateGeometryFor(const QPoint& globalPos)
    {
        if(m_image.isNull())
            return;
        const QSize imageSize(qMax(1,qRound(m_image.width()*m_zoom)),
                              qMax(1,qRound(m_image.height()*m_zoom)));
        QRect frame(QPoint(0,0),imageSize+QSize(2,2));
        frame.moveCenter(globalPos);
        QScreen* screen=QGuiApplication::screenAt(globalPos);
        if(!screen)
            screen=QGuiApplication::primaryScreen();
        if(screen){
            const QRect available=screen->availableGeometry();
            frame.moveLeft(qBound(available.left(),frame.left(),
                                  qMax(available.left(),
                                       available.right()-frame.width()+1)));
            frame.moveTop(qBound(available.top(),frame.top(),
                                 qMax(available.top(),
                                      available.bottom()-frame.height()+1)));
        }
        setGeometry(frame);
        update();
    }

    QImage m_image;
    QString m_postUrl;
    qreal m_zoom=1.0;
    std::function<void(const QString&)> m_openPost;
};

void showWikiImagePreview(QPointer<QWidget>& slot,QWidget* owner,const QImage& image,
                          const QString& postUrl,const QPoint& globalPos,
                          std::function<void(const QString&)> openPost)
{
    if(slot)
        slot->close();
    auto* preview=new WikiImagePreview(owner);
    preview->setOpenPostHandler(std::move(openPost));
    slot=preview;
    preview->open(image,postUrl,globalPos);
}
} // namespace

// ---------------------------------------------------------------- browser

WikiBrowserWindow::WikiBrowserWindow(QWidget* parent)
    :LiteWindow(parent)
{
    setWindowTitle(QStringLiteral("Tag Wiki"));
    setGeometryKey(QStringLiteral("wikiBrowser"));
    resize(680,760);
    auto* content=new QWidget;
    content->setObjectName(QStringLiteral("litewindowContent"));
    auto* layout=new QVBoxLayout(content);
    layout->setContentsMargins(4,4,4,4);
    layout->setSpacing(3);

    setTitleBarHeight(48);
    setCornerRadius(10);
    m_refreshButton=new QPushButton(QString(),this);
    m_refreshButton->setObjectName(QStringLiteral("wikiRefresh"));
    m_refreshButton->setIcon(svgicon::menuIcon(QStringLiteral(":/icons/refresh-cw.svg"),QSize(14,14)));
    m_refreshButton->setToolTip(QStringLiteral("Refresh the current wiki tab (F5)"));
    m_refreshButton->setAccessibleName(QStringLiteral("Refresh"));
    m_refreshButton->setIconSize(QSize(16,16));
    m_refreshButton->setFixedSize(30,28);
    setTitleBarLeadingWidget(m_refreshButton);

    m_tabs=new QTabWidget(content);
    m_tabs->setTabsClosable(true);
    m_tabs->setMovable(true);
    m_tabs->setDocumentMode(true);
    m_tabs->setStyleSheet(QStringLiteral(
        "QTabWidget::pane{border:1px solid #3a3a3a;background:rgb(14,14,14);}"
        "QTabBar{background:rgb(18,18,18);}"
        "QTabBar::tab{background:rgb(28,28,28);color:#d0d0d0;padding:5px 14px;"
        "border:1px solid #3a3a3a;border-bottom:none;margin-right:1px;}"
        "QTabBar::tab:selected{background:rgb(14,14,14);color:white;"
        "border-top:1px solid #00b059;}"
        "QTabBar::tab:hover{color:white;}"));
    layout->addWidget(m_tabs,1);
    setContentWidget(content);
    setStyleSheet(QStringLiteral(
        "QWidget#litewindowContent{background-color:rgb(14,14,14);}"
        "QPushButton{color:white;border:1px solid #4c399e;background:transparent;"
        "padding:3px 12px;border-radius:3px;}"
        "QPushButton:hover{background:rgba(177,100,255,60);}"
        "QPushButton#wikiRefresh{padding:0px;border-radius:4px;}"
        "QToolTip{background-color:rgb(27,27,27);color:white;border:1px solid #4c399e;}"));

    connect(m_refreshButton,&QPushButton::clicked,this,&WikiBrowserWindow::refreshCurrent);
    connect(m_tabs,&QTabWidget::tabCloseRequested,this,[this](int index){
        QWidget* page=m_tabs->widget(index);
        m_tabs->removeTab(index);
        if(page)
            page->deleteLater();
        if(m_tabs->count()==0)
            close();
    });
    connect(m_tabs,&QTabWidget::currentChanged,this,[this](int index){
        QWidget* page=m_tabs->widget(index);
        const QString tag=page?page->property("wikiTagName").toString():QString();
        const QString post=page?page->property("wikiPostId").toString():QString();
        if(!tag.isEmpty())
            setWindowTitle(QStringLiteral("Tag Wiki - ")+tag);
        else if(!post.isEmpty())
            setWindowTitle(QStringLiteral("Tag Wiki - post ")+post);
        else
            setWindowTitle(QStringLiteral("Tag Wiki"));
        updateMainImage();
    });
    connect(this,&LiteWindow::closed,this,&WikiBrowserWindow::clearTabs);
    auto* refreshShortcut=new QShortcut(QKeySequence(Qt::Key_F5),this);
    refreshShortcut->setContext(Qt::WindowShortcut);
    connect(refreshShortcut,&QShortcut::activated,this,&WikiBrowserWindow::refreshCurrent);
}

void WikiBrowserWindow::clearTabs()
{
    while(m_tabs->count()>0){
        QWidget* page=m_tabs->widget(0);
        m_tabs->removeTab(0);
        if(page)
            page->deleteLater();
    }
    updateMainImage();
}

int WikiBrowserWindow::tabForTag(const QString& tag) const
{
    const QString key=wikiKey(tag);
    for(int i=0;i<m_tabs->count();++i)
        if(m_tabs->widget(i)&&m_tabs->widget(i)->property("wikiTagKey").toString()==key)
            return i;
    return -1;
}

int WikiBrowserWindow::addTab(const QString& label,QWidget* page,const QString& tag)
{
    if(page){
        page->setProperty("wikiTagKey",wikiKey(tag));
        page->setProperty("wikiTagName",tag);
    }
    const int index=m_tabs->addTab(page,label);
    m_tabs->setCurrentIndex(index);
    return index;
}

void WikiBrowserWindow::raiseWindow()
{
    show();
    raise();
    activateWindow();
}

void WikiBrowserWindow::configureView(WikiRenderView* view)
{
    if(!view)
        return;
    view->setLinkHandler([this, view](const QUrl& url){
        if(url.scheme()==QStringLiteral("wikialias")){
            QString raw=QString::fromUtf8(url.toEncoded());
            const int colon=raw.indexOf(QLatin1Char(':'));
            if(colon>=0)
                raw.remove(0,colon+1);
            toggleAliasShown(view,QUrl::fromPercentEncoding(raw.toUtf8()));
            return;
        }
        openUrl(url);
    });
    view->setImageContextHandler(
        [this](const QImage& image,const QString& postUrl,const QPoint& globalPos){
        showImagePreview(image,postUrl,globalPos);
    });
}

int WikiBrowserWindow::tabForPost(const QString& postId) const
{
    const QString key=postId.trimmed();
    for(int i=0;i<m_tabs->count();++i)
        if(m_tabs->widget(i)
           &&m_tabs->widget(i)->property("wikiPostId").toString()==key)
            return i;
    return -1;
}

void WikiBrowserWindow::openPost(const QString& postId,bool forceFetch)
{
    const QString clean=postId.trimmed();
    if(clean.isEmpty())
        return;
    const int existing=tabForPost(clean);
    if(existing>=0){
        m_tabs->setCurrentIndex(existing);
        raiseWindow();
        if(forceFetch)
            loadPostForView(clean,qobject_cast<WikiRenderView*>(m_tabs->widget(existing)),
                            true);
        return;
    }
    auto* view=new WikiRenderView;
    configureView(view);
    view->setProperty("wikiPostId",clean);
    view->setProperty("wikiPostUrl",
                      QStringLiteral("https://danbooru.donmai.us/posts/")+clean);
    addTab(QStringLiteral("post ")+clean,view,QString());
    raiseWindow();
    loadPostForView(clean,view,forceFetch);
}

void WikiBrowserWindow::loadPostForView(const QString& postId,
                                        QPointer<WikiRenderView> view,bool forceFetch)
{
    if(!view)
        return;
    if(!forceFetch){
        if(const WikiRecord* record=WikiStore::instance().postRecord(postId)){
            WikiCachedPage page=WikiStore::instance().makePage(*record);
            if(page.isValid()&&!page.images.isEmpty()){
                showPage(view,page);
                return;
            }
        }
    }
    view->setMessage(QStringLiteral("Loading post %1...").arg(postId));
    QPointer<WikiBrowserWindow> self(this);
    WikiService::instance().fetchPost(postId,
        [self,view](bool ok,const WikiFetchResult& result,const QString& error){
        if(!self||!view)
            return;
        if(ok){
            self->showPage(view,result.page);
        }else{
            view->setMessage(QStringLiteral("Could not load post: %1").arg(error));
            if(global_window)
                createFloatingLabel(global_window,
                                    QStringLiteral("Post fetch failed: %1").arg(error));
        }
    });
}

void WikiBrowserWindow::loadPostOriginal(const QString& postId)
{
    const QString clean=postId.trimmed();
    if(clean.isEmpty())
        return;
    const int index=tabForPost(clean);
    if(index<0){
        openPost(clean);
        return;
    }
    auto* view=qobject_cast<WikiRenderView*>(m_tabs->widget(index));
    if(!view)
        return;
    QPointer<WikiBrowserWindow> self(this);
    QPointer<WikiRenderView> guard(view);
    WikiService::instance().fetchPostOriginal(clean,
        [self,guard](bool ok,const WikiFetchResult& result,const QString& error){
        if(!self||!guard)
            return;
        if(ok){
            self->showPage(guard,result.page);
        }else{
            guard->setMessage(QStringLiteral("Could not load the original image: %1")
                                  .arg(error));
            if(global_window)
                createFloatingLabel(global_window,
                                    QStringLiteral("Original fetch failed: %1").arg(error));
        }
    });
}

void WikiBrowserWindow::showImagePreview(const QImage& image,const QString& postUrl,
                                         const QPoint& globalPos)
{
    if(image.isNull())
        return;
    showWikiImagePreview(m_imagePreview,this,image,postUrl,globalPos,
        [this](const QString& url){
        if(!url.isEmpty())
            openUrl(QUrl(url));
    });
}

void WikiBrowserWindow::openTag(const QString& tag,bool forceFetch)
{
    const QString clean=tag.trimmed();
    if(clean.isEmpty())
        return;
    WikiStore::instance().pruneMissingImages();
    const int existing=tabForTag(clean);
    if(existing>=0){
        m_tabs->setCurrentIndex(existing);
        raiseWindow();
        if(forceFetch)
            refreshCurrent();
        return;
    }
    auto* view=new WikiRenderView;
    configureView(view);
    if(!forceFetch&&WikiStore::instance().hasCachedPage(clean)){
        WikiCachedPage page;
        if(WikiStore::instance().loadCachedPage(clean,&page)){
            addTab(clean,view,clean);
            showPage(view,page);
            raiseWindow();
            return;
        }
    }
    view->setMessage(QStringLiteral("Loading the wiki page for \"%1\"...").arg(clean));
    addTab(clean,view,clean);
    raiseWindow();
    fetchForView(clean,view,{},false);
}

void WikiBrowserWindow::fetchForView(const QString& tag,QPointer<WikiRenderView> view,
                                     const QHash<QString,QImage>& knownImages,bool keepOnError)
{
    QPointer<WikiBrowserWindow> self(this);
    WikiService::instance().fetch(tag,true,
        [self,view,tag,keepOnError](bool ok,const WikiFetchResult& result,const QString& error){
        if(!self||!view)
            return;
        if(ok){
            if(result.hasPage)
                self->showPage(view,result.page);
            else if(!result.record.pageHtml.isEmpty()){
                WikiCachedPage page=WikiStore::instance().makePage(result.record);
                if(page.isValid())
                    self->showPage(view,page);
                else
                    view->setMessage(QStringLiteral("Danbooru has no wiki page for \"%1\".").arg(tag));
            }else{
                view->setMessage(QStringLiteral("Danbooru has no wiki page for \"%1\".").arg(tag));
            }
            refreshWikiTagChips();
        }else if(!keepOnError){
            view->setMessage(QStringLiteral("Could not load the wiki page for \"%1\":\n%2")
                                 .arg(tag,error));
        }else if(global_window){
            createFloatingLabel(global_window,
                                QStringLiteral("Wiki refresh failed: %1").arg(error));
            telog(QStringLiteral("[wiki] refresh failed for %1: %2").arg(tag,error));
        }
    },knownImages);
}

void WikiBrowserWindow::showPage(QPointer<WikiRenderView> view,const WikiCachedPage& page)
{
    if(!view)
        return;
    view->setPage(page);
    loadMissingImages(view,page);
    updateMainImage();
}

void WikiBrowserWindow::updateMainImage()
{
    QWidget* page=m_tabs?m_tabs->currentWidget():nullptr;
    const QString postId=page?page->property("wikiPostId").toString():QString();
    if(postId.isEmpty()){
        emit postImageCleared();
        return;
    }
    QImage image;
    if(auto* view=qobject_cast<WikiRenderView*>(page))
        if(!view->images().isEmpty())
            image=view->images().constBegin().value();
    if(image.isNull()){
        if(const WikiRecord* record=WikiStore::instance().postRecord(postId)){
            const WikiCachedPage cached=WikiStore::instance().makePage(*record);
            if(!cached.images.isEmpty())
                image=cached.images.constBegin().value();
        }
    }
    if(image.isNull()){
        emit postImageCleared();
        return;
    }
    emit postImageChanged(image,QStringLiteral("Post ")+postId);
}

void WikiBrowserWindow::loadMissingImages(QPointer<WikiRenderView> view,WikiCachedPage page)
{
    if(!view||!wikiSettings.fetchImages)
        return;
    QStringList missing;
    for(auto it=page.tokenUrls.constBegin();it!=page.tokenUrls.constEnd();++it)
        if(!page.images.contains(it.key()))
            missing.append(it.key());
    if(missing.isEmpty())
        return;
    struct State {
        int remaining=0;
        WikiCachedPage page;
    };
    auto state=std::make_shared<State>();
    state->page=page;
    state->remaining=int(missing.size());
    QPointer<WikiBrowserWindow> self(this);
    for(const QString& token:missing){
        WikiService::instance().ensureImage(token,page.tokenUrls.value(token),
            [self,view,state,token](const QImage& image){
            if(!image.isNull())
                state->page.images.insert(token,image);
            if(--state->remaining==0&&self&&view){
                view->setPage(state->page,true);
                self->updateMainImage();
            }
        });
    }
}

void WikiBrowserWindow::refreshCurrent()
{
    const int index=m_tabs->currentIndex();
    if(index<0)
        return;
    QWidget* page=m_tabs->widget(index);
    if(!page)
        return;
    const QString tag=page->property("wikiTagName").toString();
    if(tag.isEmpty()){
        const QString postId=page->property("wikiPostId").toString();
        if(!postId.isEmpty()){
            loadPostForView(postId,qobject_cast<WikiRenderView*>(page),true);
            return;
        }
        const QString webUrl=page->property("wikiWebUrl").toString();
        if(!webUrl.isEmpty())
            if(auto* webView=qobject_cast<WikiRenderView*>(page))
                loadWebTab(webView,QUrl(webUrl),true);
        return;
    }
    auto* view=qobject_cast<WikiRenderView*>(page);
    if(!view)
        return;
    const QHash<QString,QImage> known=view->images();
    fetchForView(tag,view,known,true);
}

void WikiBrowserWindow::openUrl(const QUrl& url)
{
    if(!url.isValid())
        return;
    if(url.scheme()==QStringLiteral("wiki-original")){
        QString postId=url.path();
        if(postId.startsWith(QLatin1Char('/')))
            postId.remove(0,1);
        if(postId.isEmpty())
            postId=url.host();
        if(!postId.isEmpty())
            loadPostOriginal(postId);
        return;
    }
    if(url.scheme()==QStringLiteral("wikiimg"))
        return;
    const QString tag=wikitools::wikiTagFromUrl(url);
    if(!tag.isEmpty()){
        openWikiUrl(tag);
        return;
    }
    const QString postId=wikitools::wikiPostIdFromUrl(url);
    if(!postId.isEmpty()){
        openPost(postId);
        return;
    }
    addWebTab(url);
}

void WikiBrowserWindow::toggleAliasShown(WikiRenderView* view,const QString& alias)
{
    if(!view||alias.isEmpty())
        return;
    const QString tag=view->property("wikiTagName").toString();
    if(tag.isEmpty())
        return;
    const WikiRecord* record=WikiStore::instance().record(tag);
    if(!record||!record->aliases.contains(alias))
        return;
    QStringList shown=record->shownAliases;
    if(shown.contains(alias))
        shown.removeAll(alias);
    else
        shown.append(alias);
    WikiStore::instance().setShownAliases(tag,shown);
    // Re-render the page header (the chip's colour) and the alias pills of the
    // tag rows, and keep the manager in step when it is open and clean.
    if(const WikiRecord* updated=WikiStore::instance().record(tag)){
        const WikiCachedPage page=WikiStore::instance().makePage(*updated);
        if(page.isValid()){
            view->setPage(page,true);
            // Clicking an anchor leaves Qt's link focus indicator (the dashed
            // outline) selected around the chip. Drop it so the chip shows only
            // its active/inactive fill.
            QTextCursor cursor=view->textCursor();
            if(cursor.hasSelection()){
                cursor.clearSelection();
                view->setTextCursor(cursor);
            }
        }
    }
    refreshWikiTagChips();
    if(auto* window=dynamic_cast<MainWindow*>(global_window))
        window->notifyWikiAliasesChanged();
}

void WikiBrowserWindow::openWikiUrl(const QString& title)
{
    bool numeric=false;
    title.toLongLong(&numeric);
    if(!numeric){
        openTag(title);
        return;
    }
    const QUrl url=DanbooruClient::instance().apiUrl(
        QStringLiteral("/wiki_pages/%1.json").arg(title));
    QPointer<WikiBrowserWindow> self(this);
    DanbooruClient::instance().get(url,
        [self,title](bool ok,const QByteArray& body,const QString&){
        if(!self)
            return;
        if(ok){
            const QJsonDocument doc=QJsonDocument::fromJson(body);
            const QString resolved=doc.object().value(QStringLiteral("title")).toString();
            if(!resolved.isEmpty()){
                self->openTag(resolved);
                return;
            }
        }
        self->openTag(title);
    });
}

void WikiBrowserWindow::addWebTab(const QUrl& url)
{
    auto* view=new WikiRenderView;
    configureView(view);
    const QString label=url.host().isEmpty()?url.toString():url.host();
    addTab(label,view,QString());
    view->setProperty("wikiWebUrl",url.toString());
    raiseWindow();
    loadWebTab(view,url,false);
}

void WikiBrowserWindow::loadWebTab(QPointer<WikiRenderView> view,const QUrl& url,
                                   bool keepOnError)
{
    if(!view)
        return;
    if(!url.isValid()||url.scheme().isEmpty()){
        view->setMessage(QStringLiteral("Cannot open link: %1").arg(url.toString()));
        return;
    }
    if(url.scheme()!=QStringLiteral("http")&&url.scheme()!=QStringLiteral("https")){
        QDesktopServices::openUrl(url);
        return;
    }
    if(!keepOnError)
        view->setMessage(QStringLiteral("Loading %1...").arg(url.toString()));
    QPointer<WikiBrowserWindow> self(this);
    DanbooruClient::instance().get(url,
        [self,view,url,keepOnError](bool ok,const QByteArray& body,const QString& error){
        if(!self||!view)
            return;
        if(!ok){
            if(!keepOnError)
                view->setMessage(QStringLiteral("Could not load %1:\n%2")
                                     .arg(url.toString(),error));
            else if(global_window)
                createFloatingLabel(global_window,
                                    QStringLiteral("Page refresh failed: %1").arg(error));
            return;
        }
        QString html=QString::fromUtf8(body);
        if(html.contains(QStringLiteral("<body"),Qt::CaseInsensitive))
            html=wikitools::bodyInnerHtml(html);
        html=wikitools::sanitizeHtml(html);
        WikiCachedPage page;
        page.html=html;
        page.baseUrl=url.toString();
        view->setPage(page);
    });
}

// ---------------------------------------------------------------- manager

WikiManagerWindow::WikiManagerWindow(QWidget* parent,const QString& seedTag)
    :LiteWindow(parent)
{
    setWindowTitle(QStringLiteral("Tag Wiki"));
    setGeometryKey(QStringLiteral("wikiManager"));
    resize(940,760);
    auto* content=new QWidget;
    content->setObjectName(QStringLiteral("wikiManagerContent"));
    auto* layout=new QVBoxLayout(content);
    layout->setContentsMargins(10,10,10,10);
    layout->setSpacing(8);

    auto* cacheGroup=new QGroupBox(QStringLiteral("Thumbnail cache"),content);
    auto* cacheForm=new QFormLayout(cacheGroup);
    auto* hint=new QLabel(
        QStringLiteral("Only thumbnails are stored here (under <folder>/wiki/thumbs). "
                       "Aliases, definitions, the full page HTML and post metadata always "
                       "live in wiki.json next to tag.tag."),cacheGroup);
    hint->setWordWrap(true);
    cacheForm->addRow(hint);
    m_cacheMode=new QComboBox(cacheGroup);
    m_cacheMode->addItem(QStringLiteral("Save thumbnails to disk"));
    m_cacheMode->addItem(QStringLiteral("Keep thumbnails in memory only"));
    m_cacheMode->addItem(QStringLiteral("Fetch thumbnails every time"));
    cacheForm->addRow(QStringLiteral("Thumbnails"),m_cacheMode);
    auto* dirRow=new QHBoxLayout;
    m_cacheDir=new QLineEdit(cacheGroup);
    m_browse=new QPushButton(QStringLiteral("Browse…"),cacheGroup);
    dirRow->addWidget(m_cacheDir,1);
    dirRow->addWidget(m_browse);
    cacheForm->addRow(QStringLiteral("Thumbnail cache folder"),dirRow);
    m_fetchImages=new QCheckBox(QStringLiteral("Don't fetch thumbnails"),cacheGroup);
    m_fetchImages->setToolTip(QStringLiteral(
        "Fetch wiki still gets the page and aliases, but skips example thumbnails."));
    m_clearOnExit=new QCheckBox(QStringLiteral("Clear the disk thumbnail cache on exit"),cacheGroup);
    cacheForm->addRow(m_fetchImages);
    cacheForm->addRow(m_clearOnExit);
    auto* danbooruRow=new QHBoxLayout;
    m_userId=new QLineEdit(cacheGroup);
    m_userId->setPlaceholderText(QStringLiteral("Danbooru user id"));
    m_apiKey=new QLineEdit(cacheGroup);
    m_apiKey->setPlaceholderText(QStringLiteral("API key (optional)"));
    m_apiKey->setEchoMode(QLineEdit::Password);
    danbooruRow->addWidget(new QLabel(QStringLiteral("User id"),cacheGroup));
    danbooruRow->addWidget(m_userId,1);
    danbooruRow->addWidget(new QLabel(QStringLiteral("API key"),cacheGroup));
    danbooruRow->addWidget(m_apiKey,2);
    cacheForm->addRow(danbooruRow);
    m_proxy=new QLineEdit(cacheGroup);
    m_proxy->setPlaceholderText(QStringLiteral("http://host:port  (empty = direct connection)"));
    cacheForm->addRow(QStringLiteral("Proxy"),m_proxy);
    auto* authHint=new QLabel(
        QStringLiteral("No login or browser cookies are needed for public Danbooru reads. "
                       "The user id is only part of the required User-Agent; the API key is optional."),
        cacheGroup);
    authHint->setWordWrap(true);
    cacheForm->addRow(authHint);
    auto* clearButton=new QPushButton(QStringLiteral("Clear cached thumbnails"),cacheGroup);
    cacheForm->addRow(clearButton);
    layout->addWidget(cacheGroup);

    auto* addRow=new QHBoxLayout;
    m_addInput=new QLineEdit(content);
    m_addInput->setPlaceholderText(QStringLiteral("Tag, Danbooru wiki URL or web page URL to cache…"));
    m_addButton=new QPushButton(QStringLiteral("Cache wiki"),content);
    addRow->addWidget(m_addInput,1);
    addRow->addWidget(m_addButton);
    layout->addLayout(addRow);

    m_filter=new QLineEdit(content);
    m_filter->setPlaceholderText(QStringLiteral("Filter stored tags or aliases…"));
    layout->addWidget(m_filter);

    auto* splitter=new QSplitter(Qt::Horizontal,content);
    auto* tagPanel=new QWidget(splitter);
    auto* tagLayout=new QVBoxLayout(tagPanel);
    tagLayout->setContentsMargins(0,0,0,0);
    tagLayout->addWidget(new QLabel(QStringLiteral("Tags — Del / F5 / Ctrl+A / Ctrl/Shift+W"),
                                    tagPanel));
    m_tagList=new QListWidget(tagPanel);
    m_tagList->setObjectName(QStringLiteral("wikiTagList"));
    // The item view is not a text field: Shift+A/D/S must reach the shortcuts
    // instead of opening the IME (see InputMethodGuard).
    m_tagList->setAttribute(Qt::WA_InputMethodEnabled,false);
    m_tagList->setStyleSheet(teStyle::scrollbar());
    tagLayout->addWidget(m_tagList,1);

    auto* aliasPanel=new QWidget(splitter);
    auto* aliasLayout=new QVBoxLayout(aliasPanel);
    aliasLayout->setContentsMargins(0,0,0,0);
    aliasLayout->addWidget(new QLabel(QStringLiteral("Aliases — Del, double-click/F2, Ctrl/Shift+W, "
                                               "Shift+A/D check/uncheck, Shift+S invert"),
                                      aliasPanel));
    m_aliasList=new QListWidget(aliasPanel);
    m_aliasList->setObjectName(QStringLiteral("wikiAliasList"));
    m_aliasList->setAttribute(Qt::WA_InputMethodEnabled,false);
    m_aliasList->setStyleSheet(teStyle::scrollbar());
    aliasLayout->addWidget(m_aliasList,1);
    splitter->addWidget(tagPanel);
    splitter->addWidget(aliasPanel);
    splitter->setStretchFactor(0,1);
    splitter->setStretchFactor(1,1);
    splitter->setSizes({300,520});
    splitter->setHandleWidth(3);
    splitter->setStyleSheet(QStringLiteral(
        "QSplitter::handle{background-color:#2b2b2b;}"
        "QSplitter::handle:hover{background-color:#4c399e;}"));
    layout->addWidget(splitter,1);

    auto* bottom=new QHBoxLayout;
    m_status=new QLabel(content);
    m_status->setWordWrap(true);
    bottom->addWidget(m_status,1);
    m_saveCloseButton=new QPushButton(QStringLiteral("Save and Close"),content);
    m_closeButton=new QPushButton(QStringLiteral("Close"),content);
    m_saveCloseButton->setToolTip(QStringLiteral("Save alias and cache changes, then close"));
    m_closeButton->setToolTip(QStringLiteral("Close without saving"));
    bottom->addWidget(m_saveCloseButton);
    bottom->addWidget(m_closeButton);
    layout->addLayout(bottom);
    setContentWidget(content);

    setStyleSheet(QStringLiteral(
        "QWidget#wikiManagerContent{background-color:rgb(14,14,14);}"
        "QWidget{color:#f0f0f0;}"
        "QLabel{color:#f0f0f0;background:transparent;}"
        "QGroupBox{color:white;border:1px solid #4c399e;border-radius:4px;"
        "margin-top:9px;padding-top:6px;}"
        "QGroupBox::title{subcontrol-origin:margin;left:8px;padding:0 4px;}"
        "QLineEdit{background-color:rgb(35,35,35);color:white;"
        "border:1px solid #4c399e;border-radius:3px;padding:3px 6px;}"
        "QComboBox{background-color:rgb(35,35,35);color:white;"
        "border:1px solid #4c399e;border-radius:3px;padding:3px 6px;}"
        "QComboBox QAbstractItemView{background-color:rgb(35,35,35);color:white;"
        "selection-background-color:#3d258f;}"
        "QPushButton{color:white;border:1px solid #4c399e;background:transparent;"
        "padding:4px 14px;border-radius:3px;}"
        "QPushButton:hover{background:rgba(177,100,255,60);}"
        "QPushButton:disabled{color:#777;border-color:#555;}"
        "QListWidget#wikiTagList{background-color:#000;color:white;"
        "border:1px solid #4c399e;outline:none;}"
        "QListWidget#wikiTagList::item{background-color:#000;color:white;"
        "border:1px solid #43367b;padding:3px 5px;margin:0px;}"
        "QListWidget#wikiTagList::item:hover{border:1px solid #b288ff;}"
        "QListWidget#wikiTagList::item:selected{background-color:#1a5759;"
        "border:1px solid #109452;color:white;}"
        "QListWidget#wikiTagList::item:selected:!active{background-color:#173d3e;"
        "border:1px solid #2a6b45;color:white;}"
        "QListWidget#wikiAliasList{background-color:rgb(16,16,16);color:white;"
        "border:1px solid #4c399e;outline:none;alternate-background-color:rgb(21,21,21);}"
        "QListWidget#wikiAliasList::item{padding:4px 6px;border-bottom:1px solid #252525;}"
        "QListWidget#wikiAliasList::item:hover{background-color:#173d3e;}"
        "QListWidget#wikiAliasList::item:selected{background-color:#1a5759;"
        "border:1px solid #109452;color:white;}"
        "QCheckBox{color:#f0f0f0;}"));

    m_tagList->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_tagList->setEditTriggers(QAbstractItemView::EditKeyPressed);
    m_tagList->setMouseTracking(true);
    m_tagList->viewport()->setMouseTracking(true);
    m_tagList->setContextMenuPolicy(Qt::CustomContextMenu);
    m_aliasList->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_aliasList->setEditTriggers(QAbstractItemView::DoubleClicked|QAbstractItemView::EditKeyPressed);
    m_aliasList->setMouseTracking(true);
    m_aliasList->viewport()->setMouseTracking(true);
    m_aliasList->setContextMenuPolicy(Qt::CustomContextMenu);

    // Connect before fillTags()/selectTag(): the seed selection happens in the
    // constructor, and the alias panel must follow it on the very first open.
    connect(m_tagList,&QListWidget::currentRowChanged,this,[this](int){ loadAliases(); });
    m_settings=wikiSettings;
    fillSettingsUi();
    m_records=WikiStore::instance().records();
    m_editedKeys.clear();
    fillTags();
    if(!seedTag.trimmed().isEmpty())
        selectTag(seedTag);

    connect(m_filter,&QLineEdit::textChanged,this,[this]{ fillTags(); });
    connect(m_tagList,&QListWidget::itemDoubleClicked,this,[this](QListWidgetItem*){ openCurrentWiki(); });
    connect(m_tagList,&QListWidget::itemChanged,this,[this](QListWidgetItem* item){
        if(m_filling)
            return;
        handleTagItemChanged(item);
    });
    connect(m_aliasList,&QListWidget::itemChanged,this,[this](QListWidgetItem* item){
        if(m_filling)
            return;
        updateAliasItemColor(item);
        syncCurrentRecordFromAliases();
    });
    connect(m_tagList->itemDelegate(),&QAbstractItemDelegate::closeEditor,this,
            [this](QWidget*,QAbstractItemDelegate::EndEditHint){
        QTimer::singleShot(0,this,&WikiManagerWindow::cleanupEmptyTagItems);
    });
    connect(m_aliasList->itemDelegate(),&QAbstractItemDelegate::closeEditor,this,
            [this](QWidget*,QAbstractItemDelegate::EndEditHint){
        QTimer::singleShot(0,this,&WikiManagerWindow::cleanupEmptyAliasItems);
    });
    connect(m_addButton,&QPushButton::clicked,this,&WikiManagerWindow::cacheInput);
    connect(m_addInput,&QLineEdit::returnPressed,this,&WikiManagerWindow::cacheInput);
    connect(m_saveCloseButton,&QPushButton::clicked,this,&WikiManagerWindow::saveAndClose);
    connect(m_closeButton,&QPushButton::clicked,this,&QWidget::close);
    connect(this,&LiteWindow::closed,this,&WikiManagerWindow::handleClosed);

    connect(m_tagList,&QWidget::customContextMenuRequested,this,&WikiManagerWindow::showTagMenu);
    connect(m_aliasList,&QWidget::customContextMenuRequested,this,&WikiManagerWindow::showAliasMenu);

    auto* delTags=new QShortcut(QKeySequence::Delete,m_tagList);
    delTags->setContext(Qt::WidgetShortcut);
    connect(delTags,&QShortcut::activated,this,&WikiManagerWindow::deleteSelectedTags);
    auto* allTags=new QShortcut(QKeySequence::SelectAll,m_tagList);
    allTags->setContext(Qt::WidgetShortcut);
    connect(allTags,&QShortcut::activated,m_tagList,&QListWidget::selectAll);
    auto* refetch=new QShortcut(QKeySequence(Qt::Key_F5),this);
    connect(refetch,&QShortcut::activated,this,&WikiManagerWindow::refetchSelectedTags);
    auto* delAliases=new QShortcut(QKeySequence::Delete,m_aliasList);
    delAliases->setContext(Qt::WidgetShortcut);
    connect(delAliases,&QShortcut::activated,this,&WikiManagerWindow::deleteSelectedAliases);
    auto* allAliases=new QShortcut(QKeySequence::SelectAll,m_aliasList);
    allAliases->setContext(Qt::WidgetShortcut);
    connect(allAliases,&QShortcut::activated,m_aliasList,&QListWidget::selectAll);
    auto addShortcut=[this](QListWidget* list,const QString& key,
                            void (WikiManagerWindow::*slot)()){
        auto* shortcut=new QShortcut(QKeySequence(key),list);
        shortcut->setContext(Qt::WidgetShortcut);
        connect(shortcut,&QShortcut::activated,this,slot);
    };
    addShortcut(m_tagList,QStringLiteral("Ctrl+W"),&WikiManagerWindow::addCustomTag);
    addShortcut(m_tagList,QStringLiteral("Shift+W"),&WikiManagerWindow::addCustomTag);
    addShortcut(m_aliasList,QStringLiteral("Ctrl+W"),&WikiManagerWindow::addAliasItem);
    addShortcut(m_aliasList,QStringLiteral("Shift+W"),&WikiManagerWindow::addAliasItem);
    // Alias list: Shift+A / Shift+D check / uncheck the selected aliases, Shift+S
    // inverts every selected one (checked -> unchecked, unchecked -> checked).
    auto addAliasKey=[this](const QKeySequence& key,const std::function<void()>& fn){
        auto* shortcut=new QShortcut(key,m_aliasList);
        shortcut->setContext(Qt::WidgetShortcut);
        connect(shortcut,&QShortcut::activated,this,fn);
    };
    addAliasKey(QKeySequence(QStringLiteral("Shift+A")),[this]{ setSelectedAliasesChecked(true); });
    addAliasKey(QKeySequence(QStringLiteral("Shift+D")),[this]{ setSelectedAliasesChecked(false); });
    auto toggleAliases=[this]{
        const QList<QListWidgetItem*> items=selectedAliasItems();
        if(items.isEmpty())
            return;
        // Invert each selected alias: selected-but-unchecked becomes checked and
        // the other way round (multi selection: all of them inverted).
        m_filling=true;
        for(QListWidgetItem* item:items)
            if(item->flags()&Qt::ItemIsUserCheckable)
                item->setCheckState(item->checkState()==Qt::Checked
                                        ?Qt::Unchecked:Qt::Checked);
        m_filling=false;
        syncCurrentRecordFromAliases();
        m_status->setText(QStringLiteral("Inverted %1 alias(es).").arg(items.size()));
    };
    addAliasKey(QKeySequence(QStringLiteral("Shift+S")),toggleAliases);
    // Space / Enter are toggles too (no letter involved).
    addAliasKey(QKeySequence(Qt::Key_Space),toggleAliases);
    addAliasKey(QKeySequence(Qt::Key_Return),toggleAliases);
    addAliasKey(QKeySequence(Qt::Key_Enter),toggleAliases);

    connect(m_cacheMode,QOverload<int>::of(&QComboBox::currentIndexChanged),this,[this](int){
        if(m_filling)
            return;
        m_settings.cacheMode=static_cast<WikiCacheMode>(m_cacheMode->currentIndex());
        updateSettingsEnabled();
    });
    connect(m_cacheDir,&QLineEdit::textEdited,this,[this](const QString& text){
        if(m_filling)
            return;
        m_settings.cacheDir=text.trimmed().isEmpty()?QString():QDir::cleanPath(text.trimmed());
    });
    connect(m_browse,&QPushButton::clicked,this,[this]{
        const QString start=m_cacheDir->text().trimmed().isEmpty()
            ?effectiveWikiCacheDir():m_cacheDir->text().trimmed();
        const QString dir=QFileDialog::getExistingDirectory(
            this,QStringLiteral("Thumbnail cache folder"),start);
        if(dir.isEmpty())
            return;
        m_cacheDir->setText(QDir::cleanPath(dir));
        m_settings.cacheDir=QDir::cleanPath(dir);
    });
    connect(m_fetchImages,&QCheckBox::toggled,this,[this](bool on){
        if(!m_filling)
            m_settings.fetchImages=!on;
    });
    connect(m_clearOnExit,&QCheckBox::toggled,this,[this](bool on){
        if(!m_filling)
            m_settings.clearCacheOnExit=on;
    });
    connect(m_userId,&QLineEdit::textEdited,this,[this](const QString& text){
        if(!m_filling)
            m_settings.userId=text.trimmed();
    });
    connect(m_apiKey,&QLineEdit::textEdited,this,[this](const QString& text){
        if(!m_filling)
            m_settings.apiKey=text.trimmed();
    });
    connect(m_proxy,&QLineEdit::textEdited,this,[this](const QString& text){
        if(!m_filling)
            m_settings.proxy=text.trimmed();
    });
    connect(clearButton,&QPushButton::clicked,this,&WikiManagerWindow::clearCache);
}

void WikiManagerWindow::fillSettingsUi()
{
    m_filling=true;
    m_cacheMode->setCurrentIndex(int(m_settings.cacheMode));
    m_cacheDir->setText(m_settings.cacheDir.trimmed().isEmpty()
                            ?effectiveWikiCacheDir():m_settings.cacheDir.trimmed());
    m_fetchImages->setChecked(!m_settings.fetchImages);
    m_clearOnExit->setChecked(m_settings.clearCacheOnExit);
    m_userId->setText(m_settings.userId);
    m_apiKey->setText(m_settings.apiKey);
    m_proxy->setText(m_settings.proxy);
    m_filling=false;
    updateSettingsEnabled();
}

void WikiManagerWindow::updateSettingsEnabled()
{
    const bool disk=static_cast<WikiCacheMode>(m_cacheMode->currentIndex())==WikiCacheMode::Disk;
    m_cacheDir->setEnabled(disk);
    m_browse->setEnabled(disk);
    m_clearOnExit->setEnabled(disk);
}

bool WikiManagerWindow::settingsDiffer() const
{
    const QString cacheDir=m_settings.cacheDir.trimmed().isEmpty()
        ?effectiveWikiCacheDir():QDir::cleanPath(m_settings.cacheDir.trimmed());
    const QString storedCacheDir=wikiSettings.cacheDir.trimmed().isEmpty()
        ?effectiveWikiCacheDir():QDir::cleanPath(wikiSettings.cacheDir.trimmed());
    return m_settings.cacheMode!=wikiSettings.cacheMode
        || cacheDir!=storedCacheDir
        || m_settings.fetchImages!=wikiSettings.fetchImages
        || m_settings.clearCacheOnExit!=wikiSettings.clearCacheOnExit
        || m_settings.userId!=wikiSettings.userId
        || m_settings.apiKey!=wikiSettings.apiKey
        || m_settings.proxy!=wikiSettings.proxy;
}

bool WikiManagerWindow::isDirty() const
{
    return !m_editedKeys.isEmpty()||!m_deletedKeys.isEmpty()||settingsDiffer();
}

QString WikiManagerWindow::currentTag() const
{
    const QListWidgetItem* item=m_tagList->currentItem();
    return item?item->data(Qt::UserRole).toString():QString();
}

QStringList WikiManagerWindow::selectedTags() const
{
    QStringList tags;
    for(QListWidgetItem* item:selectedTagItems()){
        const QString tag=item->data(Qt::UserRole).toString();
        if(!tag.isEmpty()&&!tags.contains(tag))
            tags.append(tag);
    }
    return tags;
}

QList<QListWidgetItem*> WikiManagerWindow::selectedTagItems() const
{
    QList<QListWidgetItem*> items=m_tagList->selectedItems();
    if(items.isEmpty()&&m_tagList->currentItem())
        items.append(m_tagList->currentItem());
    return items;
}

QList<QListWidgetItem*> WikiManagerWindow::selectedAliasItems() const
{
    QList<QListWidgetItem*> out;
    for(QListWidgetItem* item:m_aliasList->selectedItems())
        if(item&&(item->flags()&Qt::ItemIsEnabled))
            out.append(item);
    if(out.isEmpty()&&m_aliasList->currentItem()
       &&(m_aliasList->currentItem()->flags()&Qt::ItemIsEnabled))
        out.append(m_aliasList->currentItem());
    return out;
}

WikiRecord* WikiManagerWindow::workingRecord(const QString& tag)
{
    const QString key=wikiKey(tag);
    for(WikiRecord& record:m_records)
        if(wikiKey(record.tag)==key)
            return &record;
    return nullptr;
}

const WikiRecord* WikiManagerWindow::workingRecord(const QString& tag) const
{
    const QString key=wikiKey(tag);
    for(const WikiRecord& record:m_records)
        if(wikiKey(record.tag)==key)
            return &record;
    return nullptr;
}

void WikiManagerWindow::replaceWorkingRecord(const WikiRecord& record,const QString& preferredTag)
{
    const QString key=wikiKey(record.tag);
    const QString preferredKey=wikiKey(preferredTag);
    for(WikiRecord& existing:m_records){
        const QString existingKey=wikiKey(existing.tag);
        if(existingKey==key||(!preferredKey.isEmpty()&&existingKey==preferredKey)){
            existing=record;
            return;
        }
    }
    m_records.append(record);
}

void WikiManagerWindow::reload()
{
    WikiStore::instance().pruneMissingImages();
    WikiStore::instance().clearPinnedImages();
    WikiStore::instance().collectGarbage();
    m_records=WikiStore::instance().records();
    m_editedKeys.clear();
    m_deletedKeys.clear();
    m_settings=wikiSettings;
    fillSettingsUi();
    fillTags();
}

void WikiManagerWindow::syncProxyFromSettings()
{
    const QString current=wikiSettings.proxy.trimmed();
    if(current.isEmpty()||!m_proxy)
        return;
    if(!m_settings.proxy.trimmed().isEmpty())
        return;
    m_settings.proxy=current;
    m_proxy->setText(current);
}

void WikiManagerWindow::selectTag(const QString& tag)
{
    for(int i=0;i<m_tagList->count();++i){
        if(m_tagList->item(i)->data(Qt::UserRole).toString().compare(tag,Qt::CaseInsensitive)==0){
            m_tagList->setCurrentRow(i);
            return;
        }
    }
    m_filter->clear();
    for(int i=0;i<m_tagList->count();++i){
        if(m_tagList->item(i)->data(Qt::UserRole).toString().compare(tag,Qt::CaseInsensitive)==0){
            m_tagList->setCurrentRow(i);
            return;
        }
    }
}

void WikiManagerWindow::fillTags()
{
    const QString pending=m_tagSelectAfterFill;
    m_tagSelectAfterFill.clear();
    const QString current=pending.isEmpty()?currentTag():pending;
    const QString filter=m_filter->text().trimmed().toLower();
    int selectRow=-1;
    {
        QSignalBlocker blocker(m_tagList);
        m_tagList->clear();
        for(const WikiRecord& record:m_records){
            if(!filter.isEmpty()){
                // Search the canonical tag and every stored alias, case-insensitively.
                // Typing an alias must find the record whose tag owns it.
                bool matches=record.tag.toLower().contains(filter);
                for(const QString& alias:record.aliases)
                    if(alias.toLower().contains(filter)){
                        matches=true;
                        break;
                    }
                if(!matches)
                    continue;
            }
            auto* item=new QListWidgetItem(record.tag,m_tagList);
            item->setFlags(Qt::ItemIsEnabled|Qt::ItemIsSelectable|Qt::ItemIsEditable);
            item->setData(Qt::UserRole,record.tag);
            item->setData(Qt::UserRole+1,record.tag);
            item->setToolTip(QStringLiteral("%1 aliases · %2 definition characters · %3 images")
                                 .arg(record.aliases.size())
                                 .arg(record.definitionDtext.size())
                                 .arg(record.images.size()));
        }
        if(!current.isEmpty()){
            for(int i=0;i<m_tagList->count();++i)
                if(m_tagList->item(i)->data(Qt::UserRole).toString()
                       .compare(current,Qt::CaseInsensitive)==0){
                    selectRow=i;
                    break;
                }
        }
        m_tagList->setCurrentRow(selectRow>=0?selectRow:(m_tagList->count()>0?0:-1));
    }
    loadAliases();
}

void WikiManagerWindow::loadAliases()
{
    m_filling=true;
    m_aliasList->clear();
    const QString tag=currentTag();
    WikiRecord* record=tag.isEmpty()?nullptr:workingRecord(tag);
    if(record){
        for(const QString& alias:record->aliases){
            auto* item=new QListWidgetItem(alias,m_aliasList);
            item->setFlags(Qt::ItemIsEnabled|Qt::ItemIsSelectable
                           |Qt::ItemIsEditable|Qt::ItemIsUserCheckable);
            item->setCheckState(record->shownAliases.contains(alias)?Qt::Checked:Qt::Unchecked);
            updateAliasItemColor(item);
        }
        if(record->aliases.isEmpty()){
            auto* item=new QListWidgetItem(QStringLiteral("(no aliases)"),m_aliasList);
            item->setFlags(Qt::NoItemFlags);
        }
        m_status->setText(QStringLiteral("%1  ·  %2 aliases  ·  definition %3 chars  ·  "
                                         "%4 images  ·  fetched %5")
                              .arg(record->tag)
                              .arg(record->aliases.size())
                              .arg(record->definitionDtext.size())
                              .arg(record->images.size())
                              .arg(record->fetchedAt));
    }else{
        m_status->setText(QStringLiteral("Select a stored tag to edit its aliases."));
    }
    m_filling=false;
}

void WikiManagerWindow::updateAliasItemColor(QListWidgetItem* item)
{
    if(!item||!(item->flags()&Qt::ItemIsEnabled))
        return;
    item->setForeground(item->checkState()==Qt::Checked
                            ?QBrush(QColor(0x00,0xe0,0x7a))
                            :QBrush(Qt::white));
}

void WikiManagerWindow::syncCurrentRecordFromAliases()
{
    if(m_filling)
        return;
    const QString tag=currentTag();
    if(tag.isEmpty())
        return;
    WikiRecord* record=workingRecord(tag);
    if(!record)
        return;
    QStringList aliases;
    QStringList shown;
    for(int i=0;i<m_aliasList->count();++i){
        QListWidgetItem* item=m_aliasList->item(i);
        updateAliasItemColor(item);
        if(!(item->flags()&Qt::ItemIsEnabled))
            continue;
        const QString text=item->text().trimmed();
        if(text.isEmpty()||aliases.contains(text))
            continue;
        aliases.append(text);
        if(item->checkState()==Qt::Checked)
            shown.append(text);
    }
    record->aliases=aliases;
    record->shownAliases=shown;
    m_editedKeys.insert(wikiKey(tag));
}

void WikiManagerWindow::setSelectedAliasesChecked(bool checked)
{
    const QList<QListWidgetItem*> items=selectedAliasItems();
    if(items.isEmpty())
        return;
    m_filling=true;
    for(QListWidgetItem* item:items)
        if(item->flags()&Qt::ItemIsUserCheckable)
            item->setCheckState(checked?Qt::Checked:Qt::Unchecked);
    m_filling=false;
    syncCurrentRecordFromAliases();
    m_status->setText(QStringLiteral("%1 %2 alias(es).")
                          .arg(checked?QStringLiteral("Checked"):QStringLiteral("Unchecked"))
                          .arg(items.size()));
}

void WikiManagerWindow::addCustomTag()
{
    if(!m_filter->text().isEmpty())
        m_filter->clear();
    m_filling=true;
    auto* item=new QListWidgetItem(QString(),m_tagList);
    item->setFlags(Qt::ItemIsEnabled|Qt::ItemIsSelectable|Qt::ItemIsEditable);
    item->setData(Qt::UserRole,QString());
    item->setData(Qt::UserRole+1,QString());
    m_tagList->setCurrentItem(item);
    m_filling=false;
    m_tagList->editItem(item);
    m_status->setText(QStringLiteral("Enter the tag name."));
}

void WikiManagerWindow::addAliasItem()
{
    const QString tag=currentTag();
    WikiRecord* record=tag.isEmpty()?nullptr:workingRecord(tag);
    if(!record)
        return;
    if(m_aliasList->count()==1&&m_aliasList->item(0)
       &&!(m_aliasList->item(0)->flags()&Qt::ItemIsEnabled))
        delete m_aliasList->takeItem(0);
    m_filling=true;
    auto* item=new QListWidgetItem(QString(),m_aliasList);
    item->setFlags(Qt::ItemIsEnabled|Qt::ItemIsSelectable
                   |Qt::ItemIsEditable|Qt::ItemIsUserCheckable);
    item->setCheckState(Qt::Checked);
    m_aliasList->setCurrentItem(item);
    m_filling=false;
    updateAliasItemColor(item);
    m_aliasList->editItem(item);
    m_status->setText(QStringLiteral("Enter the alias."));
}

void WikiManagerWindow::handleTagItemChanged(QListWidgetItem* item)
{
    if(!item)
        return;
    const QString oldTag=item->data(Qt::UserRole+1).toString();
    const QString newTag=item->text().trimmed();
    if(newTag==oldTag)
        return;
    if(newTag.isEmpty()){
        if(!oldTag.isEmpty()){
            QSignalBlocker blocker(m_tagList);
            item->setText(oldTag);
        }
        return;
    }
    for(const WikiRecord& record:m_records){
        if(wikiKey(record.tag)==wikiKey(newTag)&&wikiKey(record.tag)!=wikiKey(oldTag)){
            {
                QSignalBlocker blocker(m_tagList);
                if(oldTag.isEmpty()){
                    const int row=m_tagList->row(item);
                    delete m_tagList->takeItem(row);
                }else{
                    item->setText(oldTag);
                }
            }
            m_status->setText(QStringLiteral("A wiki record for \"%1\" already exists.").arg(newTag));
            return;
        }
    }
    if(oldTag.isEmpty()){
        WikiRecord record;
        record.tag=newTag;
        record.fetchedAt=QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
        record.category=QStringLiteral("custom");
        m_records.append(record);
        m_editedKeys.insert(wikiKey(newTag));
        m_deletedKeys.remove(wikiKey(newTag));
        item->setData(Qt::UserRole,newTag);
        item->setData(Qt::UserRole+1,newTag);
        item->setToolTip(QStringLiteral("0 aliases · custom tag"));
        loadAliases();
        m_status->setText(QStringLiteral("Added tag \"%1\"; Save and Close to apply.").arg(newTag));
        return;
    }
    WikiRecord* record=workingRecord(oldTag);
    if(!record)
        return;
    if(WikiStore::instance().hasRecord(oldTag))
        m_deletedKeys.insert(wikiKey(oldTag));
    m_editedKeys.remove(wikiKey(oldTag));
    record->tag=newTag;
    m_editedKeys.insert(wikiKey(newTag));
    m_deletedKeys.remove(wikiKey(newTag));
    item->setData(Qt::UserRole,newTag);
    item->setData(Qt::UserRole+1,newTag);
    loadAliases();
    m_status->setText(QStringLiteral("Renamed to \"%1\"; Save and Close to apply.").arg(newTag));
}

void WikiManagerWindow::cleanupEmptyTagItems()
{
    if(m_filling)
        return;
    bool changed=false;
    m_filling=true;
    for(int i=m_tagList->count()-1;i>=0;--i){
        QListWidgetItem* item=m_tagList->item(i);
        if(item->text().trimmed().isEmpty()
           &&item->data(Qt::UserRole+1).toString().isEmpty()){
            delete m_tagList->takeItem(i);
            changed=true;
        }
    }
    m_filling=false;
    if(changed)
        loadAliases();
}

void WikiManagerWindow::cleanupEmptyAliasItems()
{
    if(m_filling)
        return;
    bool changed=false;
    m_filling=true;
    for(int i=m_aliasList->count()-1;i>=0;--i){
        QListWidgetItem* item=m_aliasList->item(i);
        if((item->flags()&Qt::ItemIsEnabled)&&item->text().trimmed().isEmpty()){
            delete m_aliasList->takeItem(i);
            changed=true;
        }
    }
    m_filling=false;
    if(changed){
        syncCurrentRecordFromAliases();
        loadAliases();
    }
}

void WikiManagerWindow::deleteSelectedAliases()
{
    QList<QListWidgetItem*> items=selectedAliasItems();
    if(items.isEmpty())
        return;
    // Where the selection lands after the rebuild: the next alias, or the one
    // above when the deleted block reaches the bottom.
    const int total=m_aliasList->count();
    QList<int> deletedRows;
    for(QListWidgetItem* item:items)
        deletedRows.append(m_aliasList->row(item));
    std::sort(deletedRows.begin(),deletedRows.end());
    deletedRows.erase(std::unique(deletedRows.begin(),deletedRows.end()),deletedRows.end());
    const auto wasDeleted=[&](int row){ return deletedRows.contains(row); };
    const auto usable=[this](int row){
        if(row<0||row>=m_aliasList->count())
            return false;
        const QListWidgetItem* item=m_aliasList->item(row);
        return item&&(item->flags()&Qt::ItemIsEnabled)&&!item->text().trimmed().isEmpty();
    };
    QString nextAlias;
    if(!deletedRows.isEmpty()){
        int row=deletedRows.first();
        while(row<total&&(wasDeleted(row)||!usable(row)))
            ++row;
        if(row>=total){
            row=deletedRows.first()-1;
            while(row>=0&&(wasDeleted(row)||!usable(row)))
                --row;
        }
        if(usable(row))
            nextAlias=m_aliasList->item(row)->text();
    }
    m_filling=true;
    for(int i=int(deletedRows.size())-1;i>=0;--i)
        delete m_aliasList->takeItem(deletedRows.at(i));
    m_filling=false;
    syncCurrentRecordFromAliases();
    loadAliases();
    if(!nextAlias.isEmpty()){
        for(int i=0;i<m_aliasList->count();++i)
            if(m_aliasList->item(i)->text()==nextAlias){
                m_aliasList->setCurrentRow(i);
                break;
            }
    }
}

void WikiManagerWindow::deleteSelectedTags()
{
    const QList<QListWidgetItem*> items=selectedTagItems();
    if(items.isEmpty())
        return;
    if(items.size()>1){
        if(!liteConfirm(this,QStringLiteral("Tag wiki"),
                        QStringLiteral("Delete %1 stored wiki records? Their unreferenced "
                                       "thumbnails are removed too.").arg(items.size()),
                        QStringLiteral("Delete"),QStringLiteral("Cancel")))
            return;
    }
    int count=0;
    for(QListWidgetItem* item:items){
        const QString tag=item->data(Qt::UserRole).toString();
        if(tag.isEmpty())
            continue;
        const QString key=wikiKey(tag);
        if(WikiStore::instance().hasRecord(tag))
            m_deletedKeys.insert(key);
        m_editedKeys.remove(key);
        for(int i=m_records.size()-1;i>=0;--i)
            if(wikiKey(m_records[i].tag)==wikiKey(tag))
                m_records.removeAt(i);
        ++count;
    }
    // The selection goes to the next tag, or to the one above when the deleted
    // block reaches the bottom.
    const int total=m_tagList->count();
    QList<int> deletedRows;
    for(QListWidgetItem* item:items)
        deletedRows.append(m_tagList->row(item));
    std::sort(deletedRows.begin(),deletedRows.end());
    deletedRows.erase(std::unique(deletedRows.begin(),deletedRows.end()),deletedRows.end());
    const auto wasDeleted=[&](int row){ return deletedRows.contains(row); };
    QString nextTag;
    if(!deletedRows.isEmpty()){
        int row=deletedRows.first();
        while(row<total&&wasDeleted(row))
            ++row;
        if(row>=total){
            row=deletedRows.first()-1;
            while(row>=0&&wasDeleted(row))
                --row;
        }
        if(row>=0&&row<total)
            nextTag=m_tagList->item(row)->data(Qt::UserRole).toString();
    }
    m_tagSelectAfterFill=nextTag;
    fillTags();
    m_status->setText(QStringLiteral("Removed %1 tag(s); Save and Close to apply.").arg(count));
}

void WikiManagerWindow::refetchSelectedTags()
{
    const QStringList tags=selectedTags();
    if(tags.isEmpty())
        return;
    m_status->setText(QStringLiteral("Refetching %1 wiki page(s) from Danbooru…")
                          .arg(tags.size()));
    auto remaining=std::make_shared<int>(int(tags.size()));
    auto anyOk=std::make_shared<bool>(false);
    auto lastError=std::make_shared<QString>();
    const int total=int(tags.size());
    QPointer<WikiManagerWindow> self(this);
    for(const QString& tag:tags){
        // A refetch is a cache update, not an unsaved alias edit: persist the
        // fetched page immediately so closing the manager cannot throw it away.
        WikiService::instance().fetch(tag,true,
            [self,tag,remaining,anyOk,lastError,total]
            (bool ok,const WikiFetchResult& result,const QString& error){
            if(!self)
                return;
            if(ok){
                *anyOk=true;
                const QString resultKey=wikiKey(result.record.tag);
                const QString requestedKey=wikiKey(tag);
                self->replaceWorkingRecord(result.record,tag);
                // The service already stored the result under its record key.
                // Keep fetched cache data separate from unsaved manual edits;
                // a spelling mismatch must never turn into a delete of key.
                self->m_editedKeys.remove(resultKey);
                self->m_editedKeys.remove(requestedKey);
                self->m_deletedKeys.remove(resultKey);
                self->m_deletedKeys.remove(requestedKey);
                if(requestedKey!=resultKey)
                    WikiStore::instance().removeRecord(tag); // new canonical key was saved first
                if(self->currentTag().compare(tag,Qt::CaseInsensitive)==0)
                    self->loadAliases();
            }else{
                *lastError=error;
                telog(QStringLiteral("[wiki] refetch failed for %1: %2").arg(tag,error));
            }
            if(--*remaining==0){
                self->fillTags();
                self->m_status->setText(*anyOk
                    ?QStringLiteral("Refetched %1 wiki page(s) and saved them to the local cache.").arg(total)
                    :QStringLiteral("Refetch failed: %1").arg(*lastError));
            }
        },{},true);
    }
}

void WikiManagerWindow::openCurrentWiki()
{
    const QString tag=currentTag();
    if(tag.isEmpty())
        return;
    if(auto* window=dynamic_cast<MainWindow*>(global_window)){
        window->openWikiForTag(tag);
        window->raise();
    }
}

bool WikiManagerWindow::commitWorkingCopy()
{
    for(const QString& key:m_deletedKeys)
        WikiStore::instance().removeRecord(key);
    m_deletedKeys.clear();
    for(const QString& key:m_editedKeys){
        WikiRecord* record=nullptr;
        for(WikiRecord& candidate:m_records)
            if(wikiKey(candidate.tag)==key){
                record=&candidate;
                break;
            }
        if(record)
            WikiStore::instance().storeRecord(*record);
        else
            // Only m_deletedKeys may delete a record. A missing working copy is
            // a bookkeeping mismatch, never permission to erase the stored one.
            tewarn(QStringLiteral("[wiki] working copy missing for edited key %1; kept stored record")
                       .arg(key));
    }
    m_editedKeys.clear();
    if(settingsDiffer()){
        wikiSettings=m_settings;
        save_config();
    }
    WikiStore::instance().clearPinnedImages();
    WikiStore::instance().collectGarbage();
    refreshWikiTagChips();
    return true;
}

void WikiManagerWindow::saveAndClose()
{
    if(!commitWorkingCopy())
        return;
    close();
}

bool WikiManagerWindow::confirmDiscardIfDirty()
{
    if(!isDirty())
        return true;
    show();
    raise();
    activateWindow();
    return liteConfirm(this,QStringLiteral("Tag Wiki"),
                       QStringLiteral("You have unsaved changes. Close without saving?"),
                       QStringLiteral("Close without saving"),QStringLiteral("Cancel"));
}

void WikiManagerWindow::handleClosed()
{
    if(!isDirty())
        return;
    if(confirmDiscardIfDirty()){
        reload();
        hide();
    }
}

void WikiManagerWindow::closeEvent(QCloseEvent* event)
{
    if(isDirty()){
        event->ignore();
        if(confirmDiscardIfDirty()){
            reload();
            hide();
        }
        return;
    }
    event->accept();
    emit closed();
}

void WikiManagerWindow::showTagMenu(const QPoint& pos)
{
    QListWidgetItem* clicked=m_tagList->itemAt(pos);
    if(clicked&&!clicked->isSelected())
        m_tagList->setCurrentItem(clicked);
    QMenu menu(this);
    menu.setStyleSheet(commonui::menuSheet());
    QAction* add=menu.addAction(QStringLiteral("Add tag (Ctrl+W/Shift+W)"));
    menu.addSeparator();
    QAction* open=menu.addAction(QStringLiteral("Open wiki"));
    open->setEnabled(clicked!=nullptr);
    QAction* refetch=menu.addAction(QStringLiteral("Refetch (F5)"));
    refetch->setEnabled(!m_tagList->selectedItems().isEmpty());
    menu.addSeparator();
    const int count=m_tagList->selectedItems().size();
    QAction* remove=menu.addAction(count>1?QStringLiteral("Delete %1 wikis").arg(count)
                                         :QStringLiteral("Delete (Del)"));
    remove->setEnabled(count>0);
    QAction* chosen=menu.exec(m_tagList->viewport()->mapToGlobal(pos));
    if(chosen==add)
        addCustomTag();
    else if(chosen==open)
        openCurrentWiki();
    else if(chosen==refetch)
        refetchSelectedTags();
    else if(chosen==remove)
        deleteSelectedTags();
}

void WikiManagerWindow::showAliasMenu(const QPoint& pos)
{
    QListWidgetItem* clicked=m_aliasList->itemAt(pos);
    if(clicked&&(clicked->flags()&Qt::ItemIsEnabled)&&!clicked->isSelected()){
        m_aliasList->clearSelection();
        clicked->setSelected(true);
        m_aliasList->setCurrentItem(clicked);
    }
    QMenu menu(this);
    menu.setStyleSheet(commonui::menuSheet());
    QAction* add=menu.addAction(QStringLiteral("Add alias (Ctrl+W/Shift+W)"));
    QAction* edit=menu.addAction(QStringLiteral("Edit alias"));
    edit->setEnabled(clicked&&(clicked->flags()&Qt::ItemIsEditable));
    QAction* check=menu.addAction(QStringLiteral("Check selected (Shift+A)"));
    QAction* uncheck=menu.addAction(QStringLiteral("Uncheck selected (Shift+D)"));
    const int count=selectedAliasItems().size();
    check->setEnabled(count>0);
    uncheck->setEnabled(count>0);
    menu.addSeparator();
    QAction* remove=menu.addAction(count>1?QStringLiteral("Delete %1 aliases").arg(count)
                                         :QStringLiteral("Delete alias"));
    remove->setEnabled(count>0);
    QAction* chosen=menu.exec(m_aliasList->viewport()->mapToGlobal(pos));
    if(chosen==add){
        addAliasItem();
    }else if(chosen==edit&&clicked){
        m_aliasList->editItem(clicked);
    }else if(chosen==check){
        setSelectedAliasesChecked(true);
    }else if(chosen==uncheck){
        setSelectedAliasesChecked(false);
    }else if(chosen==remove){
        deleteSelectedAliases();
    }
}

void WikiManagerWindow::cacheInput()
{
    const QString input=m_addInput->text().trimmed();
    if(input.isEmpty())
        return;
    m_status->setText(QStringLiteral("Fetching \"%1\" from Danbooru…").arg(input));
    QPointer<WikiManagerWindow> self(this);
    // A manager lookup is cached immediately. Manual alias edits remain in the
    // working copy until Save and Close; fetched data no longer depends on it.
    WikiService::instance().fetchSource(input,true,
        [self](bool ok,const WikiFetchResult& result,const QString& error){
        if(!self)
            return;
        if(ok){
            self->m_addInput->clear();
            self->replaceWorkingRecord(result.record);
            const QString key=wikiKey(result.record.tag);
            self->m_editedKeys.remove(key);
            self->m_deletedKeys.remove(key);
            self->m_filter->clear();
            self->fillTags();
            self->selectTag(result.record.tag);
            self->m_status->setText(
                QStringLiteral("Cached and saved \"%1\" to the local wiki cache.").arg(result.record.tag));
        }else{
            self->m_status->setText(QStringLiteral("Fetch failed: %1").arg(error));
        }
    },true);
}

void WikiManagerWindow::clearCache()
{
    if(!liteConfirm(this,QStringLiteral("Tag wiki"),
                    QStringLiteral("Delete every cached wiki thumbnail?"),
                    QStringLiteral("Delete"),QStringLiteral("Cancel")))
        return;
    WikiStore::instance().clearPageCache();
    m_status->setText(QStringLiteral("Thumbnail cache cleared."));
}
