#ifndef MERGEPLAN_H
#define MERGEPLAN_H

/**
 * @file mergeplan.h
 * @brief The A/B review result: which images pair up, what to do with them, and
 *        the pure helpers the merge mode uses (MERGE-02/03, MERGE-05/06).
 *
 * The plan is written by the pairing window into `A/mergeplan.json` and read
 * back by the main window when the merge mode starts. It is deliberately a plain
 * data file: the decisions can be reviewed, edited by hand, or produced by a
 * later version of the pairing window without touching the merge code.
 */

#include "tag.h"

#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVector>

/// What happens to one A/B pair (MERGE-02/11).
enum class MergeDecision {
    Pending = 0,    ///< not reviewed yet - written as Jump (changes nothing)
    RemoveA,        ///< B replaces A: A's pair is recycled, B's pair is copied into A
    RemoveB,        ///< A stays, B's tags are merged into A's caption
    Jump,           ///< look at it, change nothing
    RemoveBoth      ///< A's pair is recycled; B is read-only and stays
};

struct MergePair {
    QString aRel;                 ///< relative to MergePlan::aRoot, '/' separators
    QString bRel;                 ///< relative to MergePlan::bRoot
    QString match;                ///< "exact" (same SHA-256) or "similar"
    int pHashDistance = -1;
    int dHashDistance = -1;
    double orbSimilarity = 0.0;
    MergeDecision decision = MergeDecision::Pending;
};

struct MergePlan {
    int version = 1;
    QString aRoot;
    QString bRoot;
    /**
     * @brief B held no images, only `<name>.txt` captions.
     *
     * Then there is nothing to compare visually: A images pair with the caption
     * of the same relative path + base name, and both Remove A and Remove B mean
     * "merge B's tags into A's caption". Remove both still recycles A's image.
     */
    bool captionOnly = false;
    QVector<MergePair> pairs;
    /// B images that had no A counterpart (MERGE-03), relative to bRoot.
    QStringList bOnly;
    /// B-only images already moved into A (relative to bRoot); they are shown
    /// for the record and must not be imported twice.
    QStringList imported;
    QString createdAt;

    int pendingCount() const;
    /// Decisions that need the tag merge + a file action.
    int mergeableCount() const;
    bool isValid() const { return version > 0 && !aRoot.isEmpty() && !bRoot.isEmpty(); }
};

/**
 * @brief One decision exported by ImageDeduplicateWindow.
 *
 * `state` is PairState's integer value, `removedMask` its SideBit mask. The pair
 * window maps them back to MergeDecision; decoupling the types keeps the dedup
 * window out of the merge headers.
 */
struct MergeCompareResult {
    QString aPath;
    QString bPath;
    int state = 0;
    int removedMask = 0;
};

QString mergeDecisionName(MergeDecision decision);
MergeDecision mergeDecisionFromName(const QString& name);

/// Where the plan lives for an A root (`<A>/mergeplan.json`).
QString mergePlanPath(const QString& aRoot);

bool writeMergePlan(const MergePlan& plan, const QString& filePath, QString* error = nullptr);
bool readMergePlan(const QString& filePath, MergePlan* out, QString* error = nullptr);

/// `root/rel` with native separators; an absolute `rel` is returned unchanged.
QString mergeAbsolutePath(const QString& root, const QString& rel);
/// Inverse of mergeAbsolutePath(): relative to `root`, '/' separators. Returns
/// an empty string when `path` is not under `root`.
QString mergeRelativePath(const QString& root, const QString& path);

/**
 * @brief The key two tag texts are compared by (MERGE-05).
 *
 * Case-insensitive, trimmed, inner whitespace collapsed. This is the rule B's
 * tags are de-duplicated against A with, and the rule the diff states use.
 */
QString mergeTagKey(const QString& text);

/// Caption file belonging to an image (`<base>.txt`, same folder).
QString mergeCaptionPath(const QString& imagePath);

/// The pieces of an image's caption file; empty when it has none.
QList<ParsedPiece> readMergeCaption(const QString& imagePath);

/// The keys of a caption file's tag pieces (sentences included).
QSet<QString> mergeCaptionKeys(const QString& imagePath);

/**
 * @brief Will this row be written?
 *
 * MERGE-07: an Added row is dropped when deactivated, a Removed row is dropped
 * when activated. Everything else stays. Modified rows never reach the save
 * filter inactive - deactivating one dissolves it immediately.
 */
bool mergeKeepsTag(TagMergeState state, bool active);

/// A single line for the log / mode bar.
QString mergeDecisionDescription(MergeDecision decision);

#endif // MERGEPLAN_H
