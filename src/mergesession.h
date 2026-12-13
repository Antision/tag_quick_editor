#ifndef MERGESESSION_H
#define MERGESESSION_H

/**
 * @file mergesession.h
 * @brief The tag half of the merge mode (MERGE-04..09).
 *
 * One session lives in the main window while a plan is open. It knows, per A
 * picture, what B contributed and what the editor scan made of it:
 *
 *   prepare()      appends B's tags to A's list (before the view runs the scan)
 *   computeStates()classifies the rows afterwards (+ − M, MERGE-06)
 *   activateChip() flips a row / dissolves a merge (MERGE-07/09)
 *   apply...()     writes the filtered captions and executes the file actions
 *
 * It deliberately owns no widget: the window drives it, so the same code can be
 * checked without a merge window.
 */

#include "mergeplan.h"

#include <QHash>
#include <QJsonObject>
#include <QPair>
#include <QSet>
#include <QStringList>
#include <QVector>

class tePictureFile;
class teTag;
class teTagList;

class MergeSession {
public:
    enum class ChipResult {
        Ignored,    ///< not a merge chip / nothing changed
        Changed,    ///< a `+` or `−` row was flipped; repaint the rows
        Dissolved   ///< an `M` row was taken apart; re-read the editors
    };

    MergeSession() = default;

    void setPlan(const MergePlan& plan);
    void clear();
    const MergePlan& plan() const { return m_plan; }
    bool hasPlan() const { return m_plan.isValid() && !m_plan.pairs.isEmpty(); }
    QString aRoot() const { return m_plan.aRoot; }

    bool isMergePicture(const QString& aPath) const;
    MergeDecision decisionFor(const QString& aPath) const;

    /**
     * @brief Appends B's tags to the picture's list (MERGE-05 steps 1-2).
     *
     * Idempotent per picture. Returns true when the list is ready for the
     * editors to scan - including the already-prepared case.
     */
    bool prepare(tePictureFile* file);
    bool isPrepared(const QString& aPath) const;
    /// The user saw this picture in the merge view (or edited it through a
    /// multi selection): its reviewed rows are what "Save opened" writes.
    void markTouched(const QString& aPath){
        if (PictureState* state = stateFor(aPath))
            state->touched = true;
    }
    bool isTouched(const QString& aPath) const {
        const PictureState* state = stateFor(aPath);
        return state && state->touched;
    }

    /// Classifies the rows after the editors read the list. Once per picture:
    /// the user's chip toggles must survive later repaints.
    void computeStates(tePictureFile* file);

    /**
     * @brief Classifies rows a merge reached *after* computeStates().
     *
     * An editor merge the user triggers later (an edit, a Tab merge) writes a
     * merge record but never goes through computeStates() again, so the row
     * kept no chip. Only rows whose state is still None and that carry a
     * record are touched: an internal-B merge is `+`, everything else `M`.
     * Returns true when at least one row changed state.
     */
    bool reclassifyMergedRows(tePictureFile* file);

    /// MERGE-07: `+`/`−` toggles; `M` dissolves (MERGE-09).
    ChipResult activateChip(tePictureFile* file, teTag* core, const QString& chipId);

    /// How many pictures the merge has prepared.
    int preparedCount() const;
    /// True when any prepared list holds changes that were not written yet.
    bool anyDirty() const;

    /// The caption text after the active/inactive filter (MERGE-07).
    static QString filteredText(teTagList* list);

    /**
     * @brief What "Save all" is about to write, one entry per pair.
     *
     * Only pairs with a tag merge (RemoveA / RemoveB) appear; the entry is the
     * plan-relative A path and the filtered caption. Used by the pre-save
     * preview (MERGE-11) and by the regression check.
     */
    QVector<QPair<QString,QString>> previewTexts(const QList<tePictureFile*>& files) const;

    /**
     * @brief Merged tag list for one picture, ready for the save filter.
     *
     * Used by saveAll(): it prepares the list (when the user never opened the
     * picture) and lets the caller run the editor scan.
     */
    bool ensurePrepared(tePictureFile* file);

    /**
     * @brief Writes every caption and performs the four decisions' file actions.
     *
     * `files` are the A pictures currently in the model; a pair whose A picture
     * is missing is reported, not guessed. Writes `<A>/merge_manifest.json`
     * and maintains both tscch files (MERGE-11/12).
     */
    bool applyAll(const QList<tePictureFile*>& files, QStringList* log, QString* error = nullptr);

    /**
     * @brief Writes only the captions of the pictures the user already opened.
     *
     * The mid-session save: no file actions (B is never moved, nothing is
     * recycled), no manifest - the rows the user reviewed are written to A's
     * txt and marked `written` so the exit prompt stops asking. Pairs whose
     * picture was never opened stay untouched.
     */
    bool applyOpened(const QList<tePictureFile*>& files, QStringList* log,
                     QString* error = nullptr);

    /**
     * @brief The whole session (plan path, prepared rows, merge metadata) as
     *        one JSON object for runtime_state.json. Pure with respect to the
     *        tag lists: rows are read, nothing written.
     */
    QJsonObject serializeState(const QList<tePictureFile*>& files) const;
    /**
     * @brief Restores a session saved by serializeState().
     *
     * `files` are the pictures the runtime-state recovery rebuilt; every
     * prepared picture's tag list is replaced with the serialized rows (merge
     * metadata included). Returns true when the session is usable again
     * (plan readable, at least the states restored).
     */
    bool restoreState(const QJsonObject& obj,const QList<tePictureFile*>& files);

private:
    struct PictureState {
        QString aPath;
        QString bPath;
        MergeDecision decision = MergeDecision::Pending;
        QStringList aTexts;
        QStringList bTexts;
        QSet<QString> aKeys;
        QSet<QString> bKeys;
        bool prepared = false;
        bool statesComputed = false;
        bool written = false;
        /// The user actually saw or edited this picture: opened in the merge
        /// view, or modified through a multi selection. Eager preparation makes
        /// `prepared` true for every pair, so "Save opened" and the touched
        /// bookkeeping are driven by this flag instead.
        bool touched = false;
    };

    static QString keyFor(const QString& path);
    PictureState* stateFor(const QString& aPath);
    const PictureState* stateFor(const QString& aPath) const;
    /// Restores a survivor and its absorbed tags (MERGE-09).
    bool dissolve(tePictureFile* file, teTag* core);
    /// Finds the shared_ptr behind a raw core.
    static std::shared_ptr<teTag> sharedTag(teTagList* list, teTag* core);
    /// The `+ − M` state of one row, from the A/B key sets and the provenance.
    static void classify(teTag& tag, const PictureState& state);
    /**
     * @brief A merge that happened entirely inside B.
     *
     * B's own caption can hold two tags that the editor merges (`red` + `skirt`
     * -> `red skirt`). The row is new to A, so it is an Added tag - not an `M`
     * modification of something A never had. The survivor and every absorbed tag
     * have to come from B for this to hold.
     */
    static bool isInternalBMerge(const teTag& tag);

    MergePlan m_plan;
    QHash<QString, PictureState> m_states;
    /// Pairs whose file action already completed in this session. A RemoveA /
    /// RemoveBoth pair has no dirty tag list, so "unsaved work" cannot be
    /// derived from the tag states alone.
    QSet<QString> m_applied;
};

#endif // MERGESESSION_H
