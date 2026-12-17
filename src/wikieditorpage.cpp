#include "wikieditorpage.h"
#include "taglistview.h"
#include "wikistore.h"
#include "teeditorcontrol.h"
#include "mainwindow.h"
#include "fonts.h"

#include <algorithm>
#include <cmath>
#include <QTimer>
#include <QFontMetrics>

class WikiControl : public EditorControl
{
public:
    bool filter(std::shared_ptr<teTag> tag) const override
    {
        return tag&&!tag->retired;
    }

    TagHandling read(std::shared_ptr<teTag> tag) override
    {
        const TagHandling result=EditorControl::read(tag);
        applyChips(tag);
        return result;
    }

    TagHandling re_read(std::shared_ptr<teTag> tag) override
    {
        const TagHandling result=EditorControl::re_read(tag);
        applyChips(tag);
        return result;
    }

    void reset() override
    {
        clear();
    }

    void clear() override
    {
        for(const std::shared_ptr<teTag>& tag:linked_tags)
            if(tag)
                tag->tailChips.clear();
        clearLinks();
    }

    void applyChips(const std::shared_ptr<teTag>& tag) const
    {
        if(!tag)
            return;
        const QString text=static_cast<QString>(*tag);
        const QStringList shown=WikiStore::instance().shownAliasesFor(text);
        QVector<TagIconSpec> chips;
        constexpr int kMaxShown=3;
        // Keep the pills from pushing the tag text out of a narrow column: the
        // full alias is still in the manager.
        QFont chipFont(appFontFamily());
        chipFont.setPixelSize(13);
        const QFontMetrics chipMetrics(chipFont);
        // An alias is what the user asked to see, so do not squeeze it into
        // "five characters and an ellipsis": reserve the width of eleven Han
        // characters plus the ellipsis before eliding, so even a truncated alias
        // still shows eleven characters. The tag text yields to the pills; if it
        // becomes elided, the tag-list popup preview still opens for it.
        const int aliasTextWidth=chipMetrics.horizontalAdvance(
            QStringLiteral("一二三四五六七八九十十"))
            +chipMetrics.horizontalAdvance(QStringLiteral("…"))+2;
        const int shownCount=std::min(kMaxShown,int(shown.size()));
        for(int i=0;i<shownCount;++i){
            TagIconSpec chip;
            chip.value=chipMetrics.elidedText(shown[i],Qt::ElideRight,aliasTextWidth);
            chip.id=QStringLiteral("wiki:alias:%1").arg(i);
            chip.pill=true;
            chip.tooltip=QStringLiteral("Open the wiki for \"%1\"").arg(text);
            chips.append(chip);
        }
        if(shown.size()>kMaxShown){
            TagIconSpec more;
            more.value=QStringLiteral("+%1").arg(shown.size()-kMaxShown);
            more.id=QStringLiteral("wiki:more");
            more.pill=true;
            more.tooltip=QStringLiteral("Choose the aliases shown for this tag");
            chips.append(more);
        }
        tag->tailChips=chips;
    }

    void refreshAll()
    {
        for(const std::shared_ptr<teTag>& tag:linked_tags)
            applyChips(tag);
        if(taglistwidget){
            if(taglistwidget->tagModel())
                taglistwidget->tagModel()->refreshAll();
            else
                taglistwidget->viewport()->update();
        }
    }
};

WikiEditorPage::WikiEditorPage(TagListView* list,const QString& name)
    :teEditor_standard(list,name,QStringLiteral("wiki"))
{
    m_list=list;
    m_control=new WikiControl;
    addControl(m_control);

    content->setVisible(false);
    content->setFixedHeight(0);
    mainLayout->setContentsMargins(0,0,0,0);
    editor_switch->setProperty("small",true);
    editor_switch->setFixedHeight(20);
    editor_switch->setCheckable(false);
    // No tooltip here on purpose: the title is the button's own label, and a
    // hover tooltip on the decoration page was reported as an empty box.
    disconnect(editor_switch,&QPushButton::clicked,this,&teEditor_standard::onSwitchToggled);
    connect(editor_switch,&QPushButton::clicked,this,[this]{
        // While a fetch is running the breathing title is the stop button: a
        // click ends the whole batch instead of opening the manager.
        if(m_fetching){
            if(auto* window=m_list?qobject_cast<MainWindow*>(m_list->window()):nullptr)
                window->cancelWikiFetch();
            setFetching(false);
            return;
        }
        openTagWikiManager(this,QString());
    });
    m_pulseTimer=new QTimer(this);
    m_pulseTimer->setInterval(60);
    connect(m_pulseTimer,&QTimer::timeout,this,[this]{
        if(!m_fetching)
            return;
        m_pulsePhase+=0.22;
        const double s=0.5-0.5*std::cos(m_pulsePhase);
        const int r=int(30+90*s);
        const int g=int(90+130*s);
        const int b=255;
        const int alpha=int(24+80*s);
        editor_switch->setStyleSheet(QStringLiteral(
            "font-size:9pt;padding:0px;color:rgb(%1,%2,%3);"
            "border:2px solid rgb(%1,%2,%3);"
            "background-color:rgba(20,120,255,%4);")
            .arg(r).arg(g).arg(b).arg(alpha));
    });
}

void WikiEditorPage::refreshChips()
{
    if(m_control)
        m_control->refreshAll();
}

void WikiEditorPage::setFetching(bool fetching)
{
    if(m_fetching==fetching)
        return;
    m_fetching=fetching;
    if(fetching){
        m_pulsePhase=0.0;
        m_pulseTimer->start();
    }else{
        m_pulseTimer->stop();
        editor_switch->setStyleSheet(QString());
    }
}
