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
#include <QSet>
#include <QTextBrowser>
#include <QUrl>

#include <functional>

class QCheckBox;
class QCloseEvent;
class QComboBox;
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
    QHash<QString,QImage> images() const { return m_images; }

protected:
    QVariant loadResource(int type,const QUrl& name) override;

private:
    QHash<QString,QImage> m_images;
    std::function<void(const QUrl&)> m_linkHandler;
};

class WikiBrowserWindow : public LiteWindow
{
    Q_OBJECT
public:
    explicit WikiBrowserWindow(QWidget* parent=nullptr);
    /// Shows the local page cache when there is one; otherwise fetches it.
    void openTag(const QString& tag,bool forceFetch=false);
    void openUrl(const QUrl& url);
    void raiseWindow();
    void refreshCurrent();

private:
    void openWikiUrl(const QString& title);
    void addWebTab(const QUrl& url);
    int tabForTag(const QString& tag) const;
    int addTab(const QString& label,QWidget* page,const QString& tag);
    void clearTabs();
    void fetchForView(const QString& tag,QPointer<WikiRenderView> view,
                      const QHash<QString,QImage>& knownImages,bool keepOnError);
    void loadWebTab(QPointer<WikiRenderView> view,const QUrl& url,bool keepOnError);
    void showPage(QPointer<WikiRenderView> view,const WikiCachedPage& page);
    void loadMissingImages(QPointer<WikiRenderView> view,WikiCachedPage page);

    QTabWidget* m_tabs=nullptr;
    QPushButton* m_refreshButton=nullptr;
};

class WikiManagerWindow : public LiteWindow
{
    Q_OBJECT
public:
    explicit WikiManagerWindow(QWidget* parent=nullptr,const QString& seedTag=QString());
    void reload();
    void selectTag(const QString& tag);
    bool isDirty() const;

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
    void replaceWorkingRecord(const WikiRecord& record);

    QVector<WikiRecord> m_records;
    QSet<QString> m_editedKeys;
    QSet<QString> m_deletedKeys;
    WikiSettings m_settings;
    bool m_filling=false;

    QLineEdit* m_filter=nullptr;
    QLineEdit* m_addInput=nullptr;
    QPushButton* m_addButton=nullptr;
    QListWidget* m_tagList=nullptr;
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
