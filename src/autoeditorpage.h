#ifndef AUTOEDITORPAGE_H
#define AUTOEDITORPAGE_H

#include "teeditor.h"
#include <QString>
#include <QVector>

class QJsonObject;

/// One automatic rule: an exact tag text replaced by `to`; an empty `to`
/// deletes the tag. `enabled` lets a row be kept while switched off.
struct AutoEditRule {
    QString from;
    QString to;
    bool enabled = true;
};

/// Master switch of the page ("打开后"). Rules only run when this is true.
extern bool autoEditEnabled;
extern QVector<AutoEditRule> autoEditRules;

/// config.json ("autoEditEnabled" / "autoEditRules").
void loadAutoEditSettings(const QJsonObject& config);
void saveAutoEditSettings(QJsonObject& config);

constexpr const char* kAutoEditJsonKey = "autoEditRules";

/**
 * @brief "Auto convert / delete": always-on rules applied when a tag list loads.
 *
 * Like the wiki and decoration pages it has only a small title button; clicking
 * it opens the rule editor. The invisible control applies the enabled rules to
 * the shown teTagList after the normal editors have read it: a matching tag is
 * renamed to its target, or erased when the target is empty.
 */
class AutoEditEditorPage : public teEditor_standard
{
public:
    AutoEditEditorPage(TagListView* list,const QString& name);
};

#endif // AUTOEDITORPAGE_H
