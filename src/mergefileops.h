#ifndef MERGEFILEOPS_H
#define MERGEFILEOPS_H

/**
 * @file mergefileops.h
 * @brief The four decisions' file actions (MERGE-11) and the tscch upkeep
 *        (MERGE-12).
 *
 * Everything here is plain file work with a report: the caller shows the
 * report, the manifest records it, and nothing is ever overwritten - a name
 * that is already taken gets `_1`, `_2`, ... like the dedup import does.
 */

#include "mergeplan.h"

#include <QString>
#include <QStringList>
#include <QVector>

struct MergeActionReport {
    bool ok = true;
    /// Image that ended up in A (empty when neither survives).
    QString aImage;
    /// Caption that was written (empty when no tag text was saved).
    QString caption;
    QStringList trashed;
    QStringList moved;
    QStringList errors;
    void fail(const QString& message){ ok = false; errors.append(message); }
};

/**
 * @brief Executes one pair's decision.
 *
 * `mergedText` is the already-filtered caption of the surviving picture. It is
 * written to A's caption for RemoveB. For RemoveA, B's image and its own txt are
 * **copied** into A and A's old pair is recycled; B is never modified. Recycle-bin
 * deletions go through `dedupenv::moveToTrash` (the same path the dedup window
 * uses), so they are recoverable.
 *
 * `captionOnly` is set when B holds no images at all (only `<name>.txt`). There
 * is nothing to copy, so RemoveA means the same as RemoveB: write the merged
 * caption into A. RemoveBoth still recycles A's image and caption.
 */
MergeActionReport executeMergeAction(MergeDecision decision,
                                     const QString& aImage,
                                     const QString& bImage,
                                     const QString& mergedText,
                                     bool captionOnly = false);

/// Writes `text` as UTF-8 without BOM through QSaveFile.
bool writeCaptionText(const QString& path, const QString& text, QString* error = nullptr);

/**
 * @brief Keeps both image_features.tscch files in step with a file action.
 *
 * `aOld` is A's path that stopped existing (empty = untouched), `bOld` is B's
 * source record, `newPath` is the copy created in A. `bStays` is true for
 * RemoveA (B's own file and its cache record must survive). A missing or
 * unreadable cache is skipped: never overwrite a file we could not parse.
 */
void updateMergeCaches(const QString& aRoot, const QString& bRoot,
                       const QString& aOld, const QString& bOld,
                       const QString& newPath, bool bStays = false);

/// Chooses a file name in `dir` whose image and `.txt` are both free.
QString uniqueMergeFileName(const QString& dir, const QString& fileName);

/// Moves `source` to `target`; refuses to overwrite. Falls back to copy+remove
/// for a move across volumes.
bool moveMergeFile(const QString& source, const QString& target, QString* error = nullptr);

/// Copies `source` to `target`; refuses to overwrite. B-only import uses this:
/// a merge session must not modify B.
bool copyMergeFile(const QString& source, const QString& target, QString* error = nullptr);

/// Recycle bin; a path that is already gone counts as success.
bool trashMergeFile(const QString& path, QString* error = nullptr);

#endif // MERGEFILEOPS_H
