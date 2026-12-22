#ifndef WIKIWINDOW_H
#define WIKIWINDOW_H

/**
 * @brief The wiki browser (tabbed render window) and the local wiki manager.
 *
 * The browser is a LiteWindow so it can be dragged like every other real
 * window; the manager edits aliases and the thumbnail cache settings in a
 * working copy and only writes it back through Save and Close.
 */

#include "wikistore.h"
#include "litewindow.h"

#include <QPointer>
#include <QPoint>
#include <QSet>
#include <QTextBrowser>
#include <QUrl>

#include <functional>

class QCheckBox;
class QCloseEvent;
class QComboBox;
class QContextMenuEvent;
class QLabel;
class QLineEdit;
class QListWidget;
class QListWidgetItem;
class QPushButton;
class QTabWidget;

class WikiRenderView : public QTextBrowser
{
    Q_OBJECT
public:
    explicit WikiRenderView(QWidget* parent=nullptr);
    void setPage(const WikiCachedPage& page,bool keepScroll=false);
    void setMessage(const QString& message);
    void setLinkHandler(std::function<void(const QUrl&)> handler);
    /// Right-click on a cached image: image, owning post URL, global cursor.
    void setImageContextHandler(
        std::function<void(const QImage&,const QString&,const QPoint&)> handler);
    QHash<QString,QImage> images() const { return m_images; }

protected:
    QVariant loadResource(int type,const QUrl& name) override;
    void contextMenuEvent(QContextMenuEvent* event) override;

private:
    bool imageAt(const QPoint& viewportPos,QImage* image,QString* postUrl) const;
    QHash<QString,QImage> m_images;
    QHash<QString,QString> m_tokenPostUrls;
    std::function<void(const QUrl&)> m_linkHandler;
    std::function<void(const QImage&,const QString&,const QPoint&)> m_imageContextHandler;
};

class WikiBrowserWindow : public LiteWindow
{
    Q_OBJECT
public:
    explicit WikiBrowserWindow(QWidget* parent=nullptr);
    /// Shows the local page cache when there is one; otherwise fetches it.
    void openTag(const QString& tag,bool forceFetch=false);
    /// Opens a Danbooru post page in its own tab, using the local cache first.
    void openPost(const QString& postId,bool forceFetch=false);
    void openUrl(const QUrl& url);
    void raiseWindow();
    void refreshCurrent();
    /// Shows/hides one alias of `view`'s tag on the tag rows (the click on an
    /// alias chip of the wiki page header).
    void toggleAliasShown(WikiRenderView* view,const QString& alias);

signals:
    /// The current wiki tab is a post page whose image should be shown in the
    /// main image display window while that tab stays current.
    void postImageChanged(const QImage& image,const QString& title);
    /// The current tab is no longer a post, or the browser closed: restore the
    /// picture list image.
    void postImageCleared();

private:
    void openWikiUrl(const QString& title);
    void loadPostOriginal(const QString& postId);
    void addWebTab(const QUrl& url);
    int tabForTag(const QString& tag) const;
    int tabForPost(const QString& postId) const;
    int addTab(const QString& label,QWidget* page,const QString& tag);
    void clearTabs();
    void fetchForView(const QString& tag,QPointer<WikiRenderView> view,
                      const QHash<QString,QImage>& knownImages,bool keepOnError);
    void loadWebTab(QPointer<WikiRenderView> view,const QUrl& url,bool keepOnError);
    void showPage(QPointer<WikiRenderView> view,const WikiCachedPage& page);
    void loadMissingImages(QPointer<WikiRenderView> view,WikiCachedPage page);
    void loadPostForView(const QString& postId,QPointer<WikiRenderView> view,bool forceFetch);
    void configureView(WikiRenderView* view);
    void showImagePreview(const QImage& image,const QString& postUrl,const QPoint& globalPos);
    void updateMainImage();

    QTabWidget* m_tabs=nullptr;
    QPushButton* m_refreshButton=nullptr;
    QPointer<QWidget> m_imagePreview;
};

class WikiManagerWindow : public LiteWindow
{
    Q_OBJECT
public:
    explicit WikiManagerWindow(QWidget* parent=nullptr,const QString& seedTag=QString());
    void reload();
    void selectTag(const QString& tag);
    bool isDirty() const;
    /// Reflects a proxy detected and saved by update check / wiki / tag fetch
    /// into the Proxy line edit when this window has no pending edit of its own.
    void syncProxyFromSettings();

protected:
    void closeEvent(QCloseEvent* event) override;

private:
    void fillSettingsUi();
    void updateSettingsEnabled();
    bool settingsDiffer() const;
    void fillTags();
    void loadAliases();
    void syncCurrentRecordFromAliases();
    void addCustomTag();
    void addAliasItem();
    void handleTagItemChanged(QListWidgetItem* item);
    void cleanupEmptyTagItems();
    void cleanupEmptyAliasItems();
    void updateAliasItemColor(QListWidgetItem* item);
    void setSelectedAliasesChecked(bool checked);
    void deleteSelectedAliases();
    void deleteSelectedTags();
    void refetchSelectedTags();
    void openCurrentWiki();
    void saveAndClose();
    void handleClosed();
    bool confirmDiscardIfDirty();
    bool commitWorkingCopy();
    void showTagMenu(const QPoint& pos);
    void showAliasMenu(const QPoint& pos);
    void clearCache();
    void cacheInput();
    QString currentTag() const;
    QStringList selectedTags() const;
    WikiRecord* workingRecord(const QString& tag);
    const WikiRecord* workingRecord(const QString& tag) const;
    QList<QListWidgetItem*> selectedTagItems() const;
    QList<QListWidgetItem*> selectedAliasItems() const;
    void replaceWorkingRecord(const WikiRecord& record,const QString& preferredTag=QString());

    QVector<WikiRecord> m_records;
    QSet<QString> m_editedKeys;
    QSet<QString> m_deletedKeys;
    WikiSettings m_settings;
    bool m_filling=false;

    QLineEdit* m_filter=nullptr;
    QLineEdit* m_addInput=nullptr;
    QPushButton* m_addButton=nullptr;
    QListWidget* m_tagList=nullptr;
    /// Tag to select after the next fillTags() (the neighbour of a deleted tag).
    QString m_tagSelectAfterFill;
    QListWidget* m_aliasList=nullptr;
    QLabel* m_status=nullptr;
    QComboBox* m_cacheMode=nullptr;
    QLineEdit* m_cacheDir=nullptr;
    QPushButton* m_browse=nullptr;
    QCheckBox* m_fetchImages=nullptr;
    QCheckBox* m_clearOnExit=nullptr;
    QLineEdit* m_userId=nullptr;
    QLineEdit* m_apiKey=nullptr;
    QLineEdit* m_proxy=nullptr;
    QPushButton* m_saveCloseButton=nullptr;
    QPushButton* m_closeButton=nullptr;
};

#endif // WIKIWINDOW_H
