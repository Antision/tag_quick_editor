#include "mergesession.h"

#include "func.h"
#include "teeditorhelpers.h"     // extern bool MergeSwitch
#include "mergefileops.h"
#include "tepicturefile.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

#include <algorithm>

namespace {

QString separatorAfter(bool previousWasSentence,bool currentIsSentence)
{
    // The same rule serializePieces() uses: tags are comma separated, a sentence
    // starts on its own line, and two sentences are one space apart.
    if (!previousWasSentence && !currentIsSentence)
        return QStringLiteral(", ");
    if (!previousWasSentence && currentIsSentence)
        return QStringLiteral("\n");
    if (previousWasSentence && !currentIsSentence)
        return QStringLiteral("\n");
    return QStringLiteral(" ");
}

QString sentenceText(QString text)
{
    text = text.trimmed();
    if (!text.isEmpty() && !text.endsWith(QLatin1Char('.')))
        text += QLatin1Char('.');
    return text;
}

} // namespace

void MergeSession::setPlan(const MergePlan& plan)
{
    clear();
    m_plan = plan;
    m_states.clear();
    for (const MergePair& pair : m_plan.pairs) {
        PictureState state;
        state.aPath = mergeAbsolutePath(m_plan.aRoot, pair.aRel);
        state.bPath = mergeAbsolutePath(m_plan.bRoot, pair.bRel);
        state.decision = pair.decision;
        m_states.insert(keyFor(state.aPath), state);
    }
}

void MergeSession::clear()
{
    m_plan = MergePlan();
    m_states.clear();
    m_applied.clear();
}

QString MergeSession::keyFor(const QString& path)
{
    return QDir::cleanPath(QDir::fromNativeSeparators(path)).toLower();
}

MergeSession::PictureState* MergeSession::stateFor(const QString& aPath)
{
    const auto hit = m_states.find(keyFor(aPath));
    return hit == m_states.end() ? nullptr : &hit.value();
}

const MergeSession::PictureState* MergeSession::stateFor(const QString& aPath) const
{
    const auto hit = m_states.constFind(keyFor(aPath));
    return hit == m_states.constEnd() ? nullptr : &hit.value();
}

bool MergeSession::isMergePicture(const QString& aPath) const
{
    const PictureState* state = stateFor(aPath);
    if (!state)
        return false;
    // Only RemoveB merges tags in the normal flow. RemoveA copies B's image + its
    // own txt unchanged, so appending B's tags to A's list would be wasted and
    // misleading. A caption-only plan has no B image to copy, so both decisions
    // mean "merge the captions" there.
    if (state->decision == MergeDecision::RemoveB)
        return true;
    return m_plan.captionOnly && state->decision == MergeDecision::RemoveA;
}

MergeDecision MergeSession::decisionFor(const QString& aPath) const
{
    const PictureState* state = stateFor(aPath);
    return state ? state->decision : MergeDecision::Pending;
}

bool MergeSession::isPrepared(const QString& aPath) const
{
    const PictureState* state = stateFor(aPath);
    return state && state->prepared;
}

int MergeSession::preparedCount() const
{
    int count = 0;
    for (const PictureState& state : m_states)
        if (state.prepared)
            ++count;
    return count;
}

bool MergeSession::anyDirty() const
{
    for (const PictureState& state : m_states)
        if (state.prepared && !state.written)
            return true;
    // RemoveA / RemoveBoth only change files on "Save all"; they must keep the
    // save prompt alive even though no tag list is dirty.
    for (const MergePair& pair : m_plan.pairs) {
        if (pair.decision == MergeDecision::RemoveA
            || pair.decision == MergeDecision::RemoveB
            || pair.decision == MergeDecision::RemoveBoth) {
            if (!m_applied.contains(pair.aRel))
                return true;
        }
    }
    return false;
}

bool MergeSession::prepare(tePictureFile* file)
{
    if (!file || !hasPlan())
        return false;
    PictureState* state = stateFor(file->filepath.qstring);
    if (!state)
        return false;
    if (state->decision != MergeDecision::RemoveB
        && !(m_plan.captionOnly && state->decision == MergeDecision::RemoveA))
        return false;
    if (state->prepared)
        return true;

    teTagList& list = file->taglist;
    state->aTexts.clear();
    state->aKeys.clear();
    for (const std::shared_ptr<teTag>& tag : list.getTags()) {
        if (!tag || tag->retired)
            continue;
        const QString text = static_cast<QString>(*tag);
        state->aTexts.append(text);
        state->aKeys.insert(mergeTagKey(text));
        // A merge review starts from A as it is on disk: whatever a previous
        // normalisation pass recorded is not a B-triggered change.
        tag->mergeOrigin = QStringLiteral("A");
        tag->mergeState = TagMergeState::None;
        tag->mergeActive = true;
        tag->mergeRecord.clear();
    }

    state->bTexts.clear();
    state->bKeys.clear();
    // state->bPath was resolved by setPlan(); passing it through
    // mergeAbsolutePath() again would treat an absolute path as if it were
    // relative (and the hardened helper refuses those).
    const QString bImage = state->bPath;
    const QList<ParsedPiece> pieces = readMergeCaption(bImage);
    for (const ParsedPiece& piece : pieces) {
        state->bTexts.append(piece.text);
        state->bKeys.insert(mergeTagKey(piece.text));
    }

    // The view must not be showing this list while rows are appended by hand:
    // the window closes the caption first; this loop is the "before" case.
    // The append goes through insert(ifSendSignal=true), *not*
    // initialize_push_back(): the global multi tag list links lists through
    // tagInserted, so a silent append made every B-added tag invisible in the
    // "all tags" tab until the picture was reselected. The ChangeSuppressor
    // keeps the append out of the undo history; the announcement only reaches
    // whatever listens (no view is showing the list here).
    QSet<QString> seen = state->aKeys;
    bool appended = false;
    // insert() marks the list dirty on every announcement; the B rows are the
    // plan's own work, so the dirty flag goes back to what it was. A user edit
    // after preparation re-dirties the list, and that is what applyOpened()
    // (via touched) and the normal save path act on.
    const bool wasSaved = list.isSaved;
    teTagList::ChangeSuppressor suppressor(&list);
    for (const ParsedPiece& piece : pieces) {
        const QString key = mergeTagKey(piece.text);
        if (key.isEmpty() || seen.contains(key))
            continue;
        auto tag = std::make_shared<teTag>(piece.text, piece.sentence);
        tag->mergeOrigin = QStringLiteral("B");
        tag->mergeState = TagMergeState::Added;
        tag->mergeActive = true;
        if (list.insert(int(list.size()), tag, 0) < 0)
            continue;
        seen.insert(key);
        appended = true;
    }
    list.syncUndoBaseline();
    // The B rows are the plan's own work, not a user edit: eager preparation
    // (enterMergeMode prepares every pair) must leave `isSaved` alone, or the
    // normal save path and the runtime autosave would write/serialize every
    // caption the user never reviewed. Only an actual user edit (typing, chips,
    // multi-selection writes) makes a list dirty; whether the plan was applied
    // to disk is what applyAll()/applyOpened() decide.
    if (appended)
        list.isSaved = wasSaved;
    state->prepared = true;
    return true;
}

bool MergeSession::ensurePrepared(tePictureFile* file)
{
    return prepare(file);
}

bool MergeSession::isInternalBMerge(const teTag& tag)
{
    if (tag.mergeOrigin != QLatin1String("B"))
        return false;
    if (tag.mergeRecord.absorbedTexts.isEmpty())
        return false;
    for (const QString& from : tag.mergeRecord.absorbedFrom)
        if (from != QLatin1String("B"))
            return false;
    return true;
}

void MergeSession::classify(teTag& tag, const PictureState& state)
{
    if (!tag.mergeRecord.absorbedTexts.isEmpty()) {
        // A merge inside B produced a tag A never had: that is `+`, not `M`.
        if (isInternalBMerge(tag)) {
            tag.mergeState = TagMergeState::Added;
            tag.mergeActive = true;
        } else {
            tag.mergeState = TagMergeState::Modified;
            tag.mergeActive = true;
        }
        return;
    }
    const QString key = mergeTagKey(static_cast<QString>(tag));
    const bool inA = state.aKeys.contains(key);
    const bool inB = state.bKeys.contains(key);
    if (!inA && inB) {
        tag.mergeState = TagMergeState::Added;
        tag.mergeActive = true;
    } else if (inA && !inB) {
        // A has it, B does not: it stays unless the user activates `−`.
        tag.mergeState = TagMergeState::Removed;
        tag.mergeActive = false;
    } else {
        tag.mergeState = TagMergeState::None;
        tag.mergeActive = true;
    }
}

void MergeSession::computeStates(tePictureFile* file)
{
    if (!file)
        return;
    PictureState* state = stateFor(file->filepath.qstring);
    if (!state || !state->prepared || state->statesComputed)
        return;

    for (const std::shared_ptr<teTag>& tag : file->taglist.getTags())
        if (tag && !tag->retired)
            classify(*tag, *state);
    state->statesComputed = true;
    // The states travel in the undo snapshots. An open step (the editor scan
    // that may have merged rows) keeps its own "before" state; otherwise the
    // classification must not be replayed as an undo step of its own.
    file->taglist.refreshUndoBaseline();
}

bool MergeSession::reclassifyMergedRows(tePictureFile* file)
{
    if (!file)
        return false;
    PictureState* state = stateFor(file->filepath.qstring);
    if (!state || !state->prepared)
        return false;
    bool changed = false;
    for (const std::shared_ptr<teTag>& tag : file->taglist.getTags()) {
        if (!tag || tag->retired)
            continue;
        if (tag->mergeState != TagMergeState::None || tag->mergeRecord.isEmpty())
            continue;
        // A merge the classification never saw: B swallowing B is a new tag,
        // anything that involves A is a modification of an A row.
        classify(*tag, *state);
        changed = true;
    }
    if (changed)
        file->taglist.refreshUndoBaseline();
    return changed;
}

std::shared_ptr<teTag> MergeSession::sharedTag(teTagList* list, teTag* core)
{
    if (!list || !core)
        return {};
    for (const std::shared_ptr<teTag>& tag : list->getTags())
        if (tag.get() == core)
            return tag;
    return {};
}

MergeSession::ChipResult MergeSession::activateChip(tePictureFile* file, teTag* core,
                                                    const QString& chipId)
{
    if (!file || !core)
        return ChipResult::Ignored;
    PictureState* state = stateFor(file->filepath.qstring);
    if (!state || !state->prepared)
        return ChipResult::Ignored;

    if (chipId == QLatin1String("merge:added") || chipId == QLatin1String("merge:removed")) {
        core->mergeActive = !core->mergeActive;
        // The click is a state change, not an edit: it must not become an undo
        // step, but the next step has to start from it (or an unrelated undo
        // would put the chip back).
        file->taglist.refreshUndoBaseline();
        return ChipResult::Changed;
    }
    if (chipId == QLatin1String("merge:modified")) {
        return dissolve(file, core) ? ChipResult::Dissolved : ChipResult::Ignored;
    }
    return ChipResult::Ignored;
}

bool MergeSession::dissolve(tePictureFile* file, teTag* core)
{
    teTagList* list = &file->taglist;
    const std::shared_ptr<teTag> survivor = sharedTag(list, core);
    if (!survivor)
        return false;
    const TagMergeRecord record = survivor->mergeRecord;
    if (record.isEmpty()) {
        survivor->mergeState = TagMergeState::None;
        return false;
    }

    // MERGE-09: survivor back to its own text, absorbed tags restored at their
    // recorded rows, every side marked so the scan that follows cannot merge
    // them again. `MergeSwitch` is off for the whole restore, because a merge
    // triggered halfway through would restore a state nobody had.
    //
    // No ChangeSuppressor here: a dissolution is a user gesture and has to be
    // one undo step (the edit and the inserts happen in the same event, so the
    // history joins them). MERGE-13 accepts that undo then loses the provenance
    // - snapshots do not carry merge records, so the row degrades to Unchanged.
    const bool previousSwitch = MergeSwitch;
    MergeSwitch = false;
    list->setNextGestureKind(QStringLiteral("dissolve"));
    survivor->mergeSuppressed = true;
    survivor->mergeRecord.clear();
    survivor->mergeState = TagMergeState::None;
    survivor->mergeActive = true;
    // 0 = do not erase an identical tag: the pre-merge state may well have
    // two tags with the same text, and dissolving must bring that back.
    // edit() treats a user gesture as "the user took it back" and clears
    // mergeSuppressed, so the mark is written again right after.
    list->edit(survivor, record.survivorText, 0, true);
    survivor->mergeSuppressed = true;

    struct RestoreItem {
        int position;
        QString text;
        QString from;
    };
    QVector<RestoreItem> restore;
    restore.reserve(record.absorbedTexts.size());
    for (int i = 0; i < record.absorbedTexts.size(); ++i) {
        const int position = record.absorbedPositions.value(i, int(list->size()));
        restore.append({position, record.absorbedTexts[i], record.absorbedFrom.value(i)});
    }
    // Insert from the bottom up: each insert shifts everything below it, so an
    // ascending pass would put the second restored tag one slot too early
    // (absorbed positions were recorded in the pre-merge list).
    std::stable_sort(restore.begin(), restore.end(),
                     [](const RestoreItem& left, const RestoreItem& right) {
                         return left.position > right.position;
                     });
    for (const RestoreItem& item : restore) {
        auto tag = std::make_shared<teTag>(item.text,
                                           item.text.trimmed().endsWith(QLatin1Char('.')));
        tag->mergeSuppressed = true;
        tag->mergeOrigin = item.from;
        tag->mergeState = TagMergeState::None;
        tag->mergeActive = true;
        const int position = std::clamp(item.position, 0, int(list->size()));
        list->insert(position, tag, 0, true);
        tag->mergeSuppressed = true;
    }
    MergeSwitch = previousSwitch;

    // The restored rows take their diff state from the same A/B sets: a `−`
    // survivor that came back from a merge depends on a chip click to go away.
    PictureState* state = stateFor(file->filepath.qstring);
    if (state) {
        for (const std::shared_ptr<teTag>& tag : list->getTags()) {
            if (!tag || tag->retired || tag->mergeState != TagMergeState::None)
                continue;
            classify(*tag, *state);
        }
    }
    return true;
}

QString MergeSession::filteredText(teTagList* list)
{
    if (!list)
        return {};
    QString out;
    bool havePrevious = false;
    bool previousSentence = false;
    for (const std::shared_ptr<teTag>& tag : list->getTags()) {
        if (!tag || tag->retired)
            continue;
        if (!mergeKeepsTag(tag->mergeState, tag->mergeActive))
            continue;
        const bool sentence = (tag->type == teTag::sentence);
        QString text = static_cast<QString>(*tag);
        if (sentence)
            text = sentenceText(text);
        if (havePrevious)
            out += separatorAfter(previousSentence, sentence);
        out += text;
        havePrevious = true;
        previousSentence = sentence;
    }
    return out;
}

QVector<QPair<QString, QString>> MergeSession::previewTexts(const QList<tePictureFile*>& files) const
{
    QHash<QString, tePictureFile*> byKey;
    for (tePictureFile* file : files)
        if (file)
            byKey.insert(keyFor(file->filepath.qstring), file);

    QVector<QPair<QString, QString>> out;
    for (const MergePair& pair : m_plan.pairs) {
        const bool merged = pair.decision == MergeDecision::RemoveB
                            || (m_plan.captionOnly && pair.decision == MergeDecision::RemoveA);
        if (!merged)
            continue;
        const QString aPath = mergeAbsolutePath(m_plan.aRoot, pair.aRel);
        const PictureState* state = stateFor(aPath);
        tePictureFile* file = byKey.value(keyFor(aPath));
        if (!state || !state->prepared || !file)
            continue;
        out.append({pair.aRel, filteredText(&file->taglist)});
    }
    return out;
}

bool MergeSession::applyAll(const QList<tePictureFile*>& files, QStringList* log,
                            QString* error)
{
    QHash<QString, tePictureFile*> byKey;
    for (tePictureFile* file : files)
        if (file)
            byKey.insert(keyFor(file->filepath.qstring), file);

    QJsonArray actions;
    bool allOk = true;
    for (const MergePair& pair : m_plan.pairs) {
        if (pair.decision == MergeDecision::Pending
            || pair.decision == MergeDecision::Jump)
            continue;
        const QString aPath = mergeAbsolutePath(m_plan.aRoot, pair.aRel);
        const QString bPath = mergeAbsolutePath(m_plan.bRoot, pair.bRel);
        PictureState* state = stateFor(aPath);
        tePictureFile* file = byKey.value(keyFor(aPath));
        if (m_applied.contains(pair.aRel)) {
            // A previous "Apply all" already wrote this pair and then failed on a
            // later one; the mode stays open and the retry must not move B again.
            QJsonObject already;
            already.insert(QStringLiteral("a"), pair.aRel);
            already.insert(QStringLiteral("b"), pair.bRel);
            already.insert(QStringLiteral("ok"), true);
            already.insert(QStringLiteral("skipped"), QStringLiteral("already applied"));
            actions.append(already);
            continue;
        }
        QJsonObject one;
        one.insert(QStringLiteral("a"), pair.aRel);
        one.insert(QStringLiteral("b"), pair.bRel);
        one.insert(QStringLiteral("decision"), mergeDecisionName(pair.decision));

        // Only RemoveB needs the tag list (and therefore a prepared picture) in
        // the normal flow; with a caption-only B, RemoveA merges the captions too.
        // A regular RemoveA copies B's own image/txt untouched, RemoveBoth just
        // recycles A.
        const bool needsTags = pair.decision == MergeDecision::RemoveB
                               || (m_plan.captionOnly
                                   && pair.decision == MergeDecision::RemoveA);
        if (needsTags && (!state || !state->prepared)) {
            one.insert(QStringLiteral("ok"), false);
            one.insert(QStringLiteral("errors"),
                       QJsonArray::fromStringList(QStringList{QStringLiteral("pair was not prepared")}));
            actions.append(one);
            allOk = false;
            if (log)
                log->append(QStringLiteral("%1: not prepared").arg(pair.aRel));
            continue;
        }
        if (needsTags && !file) {
            // The A picture is not in the model (renamed/deleted since the plan
            // was written). Refuse the pair instead of guessing a path.
            one.insert(QStringLiteral("ok"), false);
            one.insert(QStringLiteral("errors"),
                       QJsonArray::fromStringList(QStringList{QStringLiteral("A picture is not loaded")}));
            actions.append(one);
            allOk = false;
            if (log)
                log->append(QStringLiteral("%1: A picture is not loaded").arg(pair.aRel));
            continue;
        }

        const QString text = needsTags && file ? filteredText(&file->taglist) : QString();
        const MergeActionReport report =
            executeMergeAction(pair.decision, aPath, bPath, text, m_plan.captionOnly);
        // Only a written caption counts as saved: a failed move/write has to
        // keep the prompt alive so the user can retry instead of losing the
        // merged tags silently.
        if (needsTags && state)
            state->written = report.ok;
        if (needsTags && file)
            file->taglist.isSaved = report.ok;
        if (report.ok)
            m_applied.insert(pair.aRel);

        one.insert(QStringLiteral("ok"), report.ok);
        one.insert(QStringLiteral("aImage"), report.aImage);
        one.insert(QStringLiteral("caption"), report.caption);
        one.insert(QStringLiteral("trashed"), QJsonArray::fromStringList(report.trashed));
        one.insert(QStringLiteral("moved"), QJsonArray::fromStringList(report.moved));
        one.insert(QStringLiteral("errors"), QJsonArray::fromStringList(report.errors));
        actions.append(one);

        // A caption-only plan never moves images: RemoveA/RemoveB only write A's
        // txt, so only RemoveBoth leaves A's cache entry behind.
        const bool removesA = pair.decision == MergeDecision::RemoveBoth
                              || (pair.decision == MergeDecision::RemoveA
                                  && !m_plan.captionOnly);
        const QString removedA = removesA ? aPath : QString();
        // RemoveA copies B into A; B's own cache record must survive. With no B
        // image at all there is no record to move.
        const QString sourceB = (pair.decision == MergeDecision::RemoveA
                                 && !m_plan.captionOnly)
                                    ? bPath : QString();
        QString newPath;
        if (pair.decision == MergeDecision::RemoveA && !m_plan.captionOnly
            && keyFor(report.aImage) != keyFor(aPath))
            newPath = report.aImage;
        if (report.ok) {
            // Cache entries point at files. A failed action may have left them
            // where they were (or rolled a copy back), and dropping the record
            // anyway loses the rating/tags of a file that still exists.
            updateMergeCaches(m_plan.aRoot, m_plan.bRoot, removedA, sourceB, newPath,
                              pair.decision == MergeDecision::RemoveA);
        }

        if (!report.ok) {
            allOk = false;
            if (log)
                for (const QString& line : report.errors)
                    log->append(QStringLiteral("%1: %2").arg(pair.aRel, line));
        } else if (log) {
            log->append(QStringLiteral("%1: %2 -> %3")
                            .arg(pair.aRel, mergeDecisionName(pair.decision),
                                 report.aImage.isEmpty() ? QStringLiteral("(removed)")
                                                         : report.aImage));
        }
    }

    // Nothing was planned -> nothing to audit. Writing an empty manifest would
    // overwrite the previous run's record with "no actions".
    if (actions.isEmpty())
        return allOk;

    // The manifest is the audit trail: one file per A folder, overwritten by the
    // next run, listing every action and its verification.
    QJsonObject manifest;
    manifest.insert(QStringLiteral("time"),
                    QDateTime::currentDateTime().toString(Qt::ISODate));
    manifest.insert(QStringLiteral("aRoot"), m_plan.aRoot);
    manifest.insert(QStringLiteral("bRoot"), m_plan.bRoot);
    manifest.insert(QStringLiteral("actions"), actions);
    const QString manifestPath = QDir(m_plan.aRoot).filePath(QStringLiteral("merge_manifest.json"));
    QSaveFile manifestFile(manifestPath);
    if (!manifestFile.open(QIODevice::WriteOnly)) {
        if (error)
            *error = manifestFile.errorString();
        allOk = false;
    } else {
        manifestFile.write(QJsonDocument(manifest).toJson(QJsonDocument::Indented));
        if (!manifestFile.commit()) {
            if (error)
                *error = manifestFile.errorString();
            allOk = false;
        }
    }
    return allOk;
}

bool MergeSession::applyOpened(const QList<tePictureFile*>& files, QStringList* log,
                               QString* error)
{
    QHash<QString, tePictureFile*> byKey;
    for (tePictureFile* file : files)
        if (file)
            byKey.insert(keyFor(file->filepath.qstring), file);

    bool allOk = true;
    for (const MergePair& pair : m_plan.pairs) {
        const bool merged = pair.decision == MergeDecision::RemoveB
                            || (m_plan.captionOnly && pair.decision == MergeDecision::RemoveA);
        if (!merged)
            continue;
        const QString aPath = mergeAbsolutePath(m_plan.aRoot, pair.aRel);
        PictureState* state = stateFor(aPath);
        tePictureFile* file = byKey.value(keyFor(aPath));
        // "Save opened" is a caption write only: a picture the user never
        // touched - never opened in the merge view, never edited through a
        // multi selection - has nothing reviewed to write, and the file
        // actions stay with "Save all" / "Exit merge mode". Eager preparation
        // makes `prepared` true everywhere; `touched` (or a list that a real
        // edit made dirty) is what separates reviewed work from the rest.
        const bool touched = state && state->touched
                             || (file && !file->taglist.isSaved);
        if (!state || !file || !touched) {
            if (log)
                log->append(QStringLiteral("%1: not touched, skipped").arg(pair.aRel));
            continue;
        }
        state->touched = true;
        const QString text = filteredText(&file->taglist);
        QString writeError;
        if (!writeCaptionText(mergeCaptionPath(aPath), text, &writeError)) {
            allOk = false;
            if (log)
                log->append(QStringLiteral("%1: %2").arg(pair.aRel, writeError));
            continue;
        }
        state->written = true;
        file->taglist.isSaved = true;
        if (log)
            log->append(QStringLiteral("%1: caption written (%2 tags)")
                            .arg(pair.aRel).arg(text.isEmpty()?0:text.count(QLatin1Char(','))+1));
    }
    Q_UNUSED(error);
    return allOk;
}

QJsonObject MergeSession::serializeState(const QList<tePictureFile*>& files) const
{
    QJsonObject out;
    if (!hasPlan())
        return out;
    out.insert(QStringLiteral("planPath"), mergePlanPath(m_plan.aRoot));
    out.insert(QStringLiteral("aRoot"), m_plan.aRoot);
    QJsonArray appliedArr;
    for (const QString& rel : m_applied)
        appliedArr.append(rel);
    out.insert(QStringLiteral("applied"), appliedArr);

    QHash<QString, tePictureFile*> byKey;
    for (tePictureFile* file : files)
        if (file)
            byKey.insert(keyFor(file->filepath.qstring), file);

    QJsonArray pictures;
    for (const MergePair& pair : m_plan.pairs) {
        const QString aPath = mergeAbsolutePath(m_plan.aRoot, pair.aRel);
        const PictureState* state = stateFor(aPath);
        if (!state || !state->prepared)
            continue;
        QJsonObject entry;
        entry.insert(QStringLiteral("a"), pair.aRel);
        entry.insert(QStringLiteral("written"), state->written);
        entry.insert(QStringLiteral("touched"), state->touched);
        tePictureFile* file = byKey.value(keyFor(aPath));
        if (!file)
            continue;                   // rows are gone: only the flag survives
        QJsonArray rows;
        for (const std::shared_ptr<teTag>& tag : file->taglist.getTags()) {
            if (!tag || tag->retired)
                continue;
            QJsonObject row;
            row.insert(QStringLiteral("t"), static_cast<QString>(*tag));
            row.insert(QStringLiteral("sent"), tag->type == teTag::sentence);
            row.insert(QStringLiteral("o"), tag->mergeOrigin);
            row.insert(QStringLiteral("s"), int(tag->mergeState));
            row.insert(QStringLiteral("act"), tag->mergeActive);
            row.insert(QStringLiteral("sup"), tag->mergeSuppressed);
            if (!tag->mergeRecord.isEmpty()) {
                row.insert(QStringLiteral("rst"), tag->mergeRecord.survivorText);
                // QJsonObject has no QStringList overload: serialize the two
                // lists as arrays explicitly (restoreState reads them back).
                QJsonArray absorbedArr;
                for (const QString& text : tag->mergeRecord.absorbedTexts)
                    absorbedArr.append(text);
                row.insert(QStringLiteral("rat"), absorbedArr);
                QJsonArray fromArr;
                for (const QString& text : tag->mergeRecord.absorbedFrom)
                    fromArr.append(text);
                row.insert(QStringLiteral("raf"), fromArr);
                QJsonArray positions;
                for (int pos : tag->mergeRecord.absorbedPositions)
                    positions.append(pos);
                row.insert(QStringLiteral("rap"), positions);
            }
            rows.append(row);
        }
        entry.insert(QStringLiteral("rows"), rows);
        pictures.append(entry);
    }
    out.insert(QStringLiteral("pictures"), pictures);
    return out;
}

bool MergeSession::restoreState(const QJsonObject& obj, const QList<tePictureFile*>& files)
{
    const QString planPath = obj.value(QStringLiteral("planPath")).toString();
    if (planPath.isEmpty())
        return false;
    MergePlan plan;
    QString planError;
    if (!readMergePlan(planPath, &plan, &planError))
        return false;
    setPlan(plan);

    QHash<QString, tePictureFile*> byKey;
    for (tePictureFile* file : files)
        if (file)
            byKey.insert(keyFor(file->filepath.qstring), file);

    const QJsonArray pictures = obj.value(QStringLiteral("pictures")).toArray();
    for (const QJsonValue& value : pictures) {
        const QJsonObject entry = value.toObject();
        const QString aPath = mergeAbsolutePath(m_plan.aRoot,
                                                entry.value(QStringLiteral("a")).toString());
        PictureState* state = stateFor(aPath);
        tePictureFile* file = byKey.value(keyFor(aPath));
        if (!state || !file)
            continue;
        state->written = entry.value(QStringLiteral("written")).toBool();
        state->touched = entry.value(QStringLiteral("touched")).toBool();

        // The A baseline (what the diff states compare against) is rebuilt from
        // the rows themselves: an A row's own text, or the survivor text a merge
        // recorded - that is the spelling A had before the merge touched it.
        state->aTexts.clear();
        state->aKeys.clear();
        state->bTexts.clear();
        state->bKeys.clear();
        // B never changes: its caption is read from disk like prepare() does.
        const QList<ParsedPiece> pieces = readMergeCaption(state->bPath);
        for (const ParsedPiece& piece : pieces) {
            state->bTexts.append(piece.text);
            state->bKeys.insert(mergeTagKey(piece.text));
        }

        teTagList& list = file->taglist;
        list.clear();
        const QJsonArray rows = entry.value(QStringLiteral("rows")).toArray();
        for (const QJsonValue& rowValue : rows) {
            const QJsonObject row = rowValue.toObject();
            const QString text = row.value(QStringLiteral("t")).toString();
            if (text.isEmpty())
                continue;
            auto tag = std::make_shared<teTag>(text,
                                               row.value(QStringLiteral("sent")).toBool());
            tag->mergeOrigin = row.value(QStringLiteral("o")).toString();
            tag->mergeState = TagMergeState(row.value(QStringLiteral("s")).toInt());
            tag->mergeActive = row.value(QStringLiteral("act")).toBool();
            tag->mergeSuppressed = row.value(QStringLiteral("sup")).toBool();
            const QString survivorText = row.value(QStringLiteral("rst")).toString();
            if (!survivorText.isEmpty()) {
                TagMergeRecord record;
                record.survivorText = survivorText;
                record.absorbedTexts = row.value(QStringLiteral("rat")).toVariant().toStringList();
                record.absorbedFrom = row.value(QStringLiteral("raf")).toVariant().toStringList();
                const QJsonArray positions = row.value(QStringLiteral("rap")).toArray();
                for (const QJsonValue& pos : positions)
                    record.absorbedPositions.append(pos.toInt());
                tag->mergeRecord = record;
            }
            list.initialize_push_back(tag);
        }
        // The A baseline is rebuilt from the rows themselves: the pre-merge
        // spelling of an A row (its own text, or the survivor text a merge
        // recorded) is what the diff states compare against.
        for (const std::shared_ptr<teTag>& tag : list.getTags()) {
            if (!tag || tag->retired)
                continue;
            const bool fromA = tag->mergeOrigin.isEmpty()
                               || tag->mergeOrigin == QLatin1String("A");
            const QString base = fromA && !tag->mergeRecord.isEmpty()
                                     ? tag->mergeRecord.survivorText
                                     : static_cast<QString>(*tag);
            if (base.isEmpty())
                continue;
            state->aTexts.append(base);
            state->aKeys.insert(mergeTagKey(base));
        }
        state->prepared = true;
        state->statesComputed = true;
        list.isSaved = false;
        list.syncUndoBaseline();
    }

    const QJsonArray appliedArr = obj.value(QStringLiteral("applied")).toArray();
    for (const QJsonValue& value : appliedArr)
        m_applied.insert(value.toString());
    return true;
}
