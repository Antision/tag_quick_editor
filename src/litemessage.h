#ifndef LITEMESSAGE_H
#define LITEMESSAGE_H

/**
 * @file litemessage.h
 * @brief LiteWindow based prompts (MERGE-04 / UX).
 *
 * QMessageBox on this dark UI paints white text on a white native window on some
 * machines. Merge mode uses these helpers instead: a LiteWindow with the same
 * chrome as the rest of the program, a lucide icon and explicitly styled text.
 */

#include <QString>
#include <QVector>
#include <QPair>

class QWidget;

enum class LiteMessageIcon {
    Info,
    Warning,
    Error,
    Question
};

/**
 * @brief Shows a modal prompt and returns the `result` of the clicked button.
 *
 * `buttons` is `{text, result}` in left-to-right order. Esc / closing the window
 * returns 0, so give Cancel/Close the result 0. `defaultIndex` gets focus and is
 * the Enter button.
 */
int liteMessage(QWidget* owner, const QString& title, const QString& text,
                const QVector<QPair<QString,int>>& buttons,
                LiteMessageIcon icon = LiteMessageIcon::Info,
                int defaultIndex = 0);

/// Number of liteMessage prompts currently open (each runs a nested loop).
/// Used to defer lower-priority prompts until an unsaved-changes prompt closes.
int liteActivePromptCount();

void liteInfo(QWidget* owner, const QString& title, const QString& text);
void liteWarning(QWidget* owner, const QString& title, const QString& text);
void liteError(QWidget* owner, const QString& title, const QString& text);

/// OK / Cancel prompt; returns true for OK.
bool liteConfirm(QWidget* owner, const QString& title, const QString& text,
                 const QString& okText = QStringLiteral("OK"),
                 const QString& cancelText = QStringLiteral("Cancel"),
                 LiteMessageIcon icon = LiteMessageIcon::Warning);

/// Short non-modal floating hint (e.g. "undo: ~ \"a\" > \"b\"") shown at the
/// bottom-centre of `anchor`. Never takes focus or blocks input.
void liteToast(QWidget* anchor, const QString& text, int durationMs = 1900);

#endif // LITEMESSAGE_H
