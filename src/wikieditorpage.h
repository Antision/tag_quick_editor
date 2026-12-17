#ifndef WIKIEDITORPAGE_H
#define WIKIEDITORPAGE_H

#include "teeditor.h"

class WikiControl;
class QTimer;

/**
 * @brief The wiki page of the editor column (WIKI-01/WIKI-06).
 *
 * The page itself shows no controls: its invisible WikiControl writes the
 * alias pills onto every tag row and its title opens the local wiki manager.
 */
class WikiEditorPage : public teEditor_standard
{
public:
    WikiEditorPage(TagListView* list,const QString& name);
    /// Recompute the alias pills of every tag the control has linked.
    void refreshChips();
    /// Blue breathing title while a wiki page request is in flight.
    void setFetching(bool fetching);

private:
    TagListView* m_list=nullptr;
    WikiControl* m_control=nullptr;
    QTimer* m_pulseTimer=nullptr;
    double m_pulsePhase=0.0;
    bool m_fetching=false;
};

#endif // WIKIEDITORPAGE_H
