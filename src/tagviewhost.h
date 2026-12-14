#ifndef TAGVIEWHOST_H
#define TAGVIEWHOST_H

#include "tagviewcontracts.h"

#include <QObject>
#include <QPointer>

class teInputWidget;

/**
 * @brief tqe's TagViewHost: the magnified popup and the sentence window.
 *
 * Both are tqe-specific (the popup drags a tag widget, the sentence window is a
 * LiteWidget2), so they stay here while the view itself is shared. The view asks
 * for them through TagViewHost and never names either class.
 */
class TqeTagViewHost : public QObject, public TagViewHost
{
    Q_OBJECT
public:
    explicit TqeTagViewHost(QObject* parent=nullptr);
    TagDisplay* createTagDisplay(TagDisplayOwner* owner) override;
    void editLongText(TagListView* view,std::shared_ptr<teTag> core) override;

private:
    /// The sentence window that is open, if any: one double click asks for it
    /// several times, and it must stay one window (2026-12-14).
    QPointer<teInputWidget> m_sentenceEditor;
    std::shared_ptr<teTag> m_sentenceCore;
};

#endif // TAGVIEWHOST_H
