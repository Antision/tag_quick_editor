#include "tagviewhost.h"
#include "tetagdisplaywidget.h"
#include "tesignalwidget.h"

#include <QPointer>

TqeTagViewHost::TqeTagViewHost(QObject* parent)
    : QObject(parent)
{
}

TagDisplay* TqeTagViewHost::createTagDisplay(TagDisplayOwner* owner)
{
    // No QWidget parent on purpose: the popup is a top-level tool window, and
    // the view owns it through TagDisplay::widget().
    return new teTagDisplayWidget(owner);
}

void TqeTagViewHost::editLongText(TagListView* view,std::shared_ptr<teTag> core)
{
    if(!view||!core)
        return;
    // One double click reaches this three times: once from edit(), once from
    // the doubleClicked signal and once more when Qt retries edit() after the
    // handler returned. Each call used to build its own window, so editing a
    // sentence tag popped up three windows (2026-12-14). There is one sentence
    // window: the second request just brings the open one forward (or replaces
    // it when the user went on to another tag).
    if(m_sentenceEditor&&m_sentenceEditor->isVisible()){
        if(m_sentenceCore==core){
            m_sentenceEditor->raise();
            m_sentenceEditor->activateWindow();
            return;
        }
        m_sentenceEditor->hide();
        m_sentenceEditor->deleteLater();
        m_sentenceEditor=nullptr;
    }
    auto* editor=new teInputWidget;
    m_sentenceEditor=editor;
    m_sentenceCore=core;
    editor->start(static_cast<QString>(*core));
    editor->show();
    // Direct connections: the window emits from the GUI thread and the view has
    // to apply the edit before the window disappears.
    connect(editor,&teInputWidget::stringSignal,view,
            [view,editor,core](const QString& text,bool ifadd){
        Q_UNUSED(ifadd);
        editor->hide();
        editor->deleteLater();
        view->tagEdit(core,text);
    },Qt::DirectConnection);
    connect(editor,&teInputWidget::cancelSignal,view,[editor]{
        editor->hide();
        editor->deleteLater();
    },Qt::DirectConnection);
}
