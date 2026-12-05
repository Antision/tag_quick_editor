#include "mergeplan.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

namespace {

QString normalizedRoot(QString path)
{
    if (path.isEmpty())
        return path;
    path = QDir::cleanPath(QDir::fromNativeSeparators(path));
    return path;
}

/// A plan is a hand-editable data file: every path in it must stay inside the
/// A/B roots. Absolute paths and `..` are refused instead of escaping the root.
bool isSafeRelativePath(const QString& rel)
{
    if (rel.isEmpty())
        return false;
    if (QFileInfo(rel).isAbsolute())
        return false;
    QString text = QDir::fromNativeSeparators(rel);
    // ':' is illegal in a Windows file name; a drive prefix must never slip
    // through as "relative".
    if (text.startsWith(QLatin1Char('/')) || text.contains(QLatin1Char(':')))
        return false;
    const QString cleaned = QDir::cleanPath(text);
    if (cleaned == QLatin1String(".")
        || cleaned == QLatin1String("..")
        || cleaned.startsWith(QLatin1String("../"))) {
        return false;
    }
    return true;
}

} // namespace

int MergePlan::pendingCount() const
{
    int count = 0;
    for (const MergePair& pair : pairs)
        if (pair.decision == MergeDecision::Pending)
            ++count;
    return count;
}

int MergePlan::mergeableCount() const
{
    int count = 0;
    for (const MergePair& pair : pairs)
        if (pair.decision == MergeDecision::RemoveA
            || pair.decision == MergeDecision::RemoveB
            || pair.decision == MergeDecision::RemoveBoth)
            ++count;
    return count;
}

QString mergeDecisionName(MergeDecision decision)
{
    switch (decision) {
    case MergeDecision::RemoveA:    return QStringLiteral("remove_a");
    case MergeDecision::RemoveB:    return QStringLiteral("remove_b");
    case MergeDecision::Jump:       return QStringLiteral("jump");
    case MergeDecision::RemoveBoth: return QStringLiteral("remove_both");
    case MergeDecision::Pending:
    default:                        return QStringLiteral("pending");
    }
}

MergeDecision mergeDecisionFromName(const QString& name)
{
    const QString lower = name.trimmed().toLower();
    if (lower == QLatin1String("remove_a"))    return MergeDecision::RemoveA;
    if (lower == QLatin1String("remove_b"))    return MergeDecision::RemoveB;
    if (lower == QLatin1String("jump"))        return MergeDecision::Jump;
    if (lower == QLatin1String("remove_both")) return MergeDecision::RemoveBoth;
    return MergeDecision::Pending;
}

QString mergePlanPath(const QString& aRoot)
{
    return QDir(normalizedRoot(aRoot)).filePath(QStringLiteral("mergeplan.json"));
}

bool writeMergePlan(const MergePlan& plan, const QString& filePath, QString* error)
{
    QJsonArray pairs;
    for (const MergePair& pair : plan.pairs) {
        QJsonObject one;
        one.insert(QStringLiteral("a"), pair.aRel);
        one.insert(QStringLiteral("b"), pair.bRel);
        one.insert(QStringLiteral("match"), pair.match);
        if (pair.pHashDistance >= 0)
            one.insert(QStringLiteral("pHashDistance"), pair.pHashDistance);
        if (pair.dHashDistance >= 0)
            one.insert(QStringLiteral("dHashDistance"), pair.dHashDistance);
        if (pair.orbSimilarity > 0.0)
            one.insert(QStringLiteral("orbSimilarity"), pair.orbSimilarity);
        one.insert(QStringLiteral("decision"), mergeDecisionName(pair.decision));
        pairs.append(one);
    }

    QJsonObject root;
    root.insert(QStringLiteral("version"), plan.version);
    root.insert(QStringLiteral("aRoot"), normalizedRoot(plan.aRoot));
    root.insert(QStringLiteral("bRoot"), normalizedRoot(plan.bRoot));
    if (plan.captionOnly)
        root.insert(QStringLiteral("captionOnly"), true);
    root.insert(QStringLiteral("createdAt"), plan.createdAt);
    root.insert(QStringLiteral("pairs"), pairs);
    root.insert(QStringLiteral("bOnly"), QJsonArray::fromStringList(plan.bOnly));
    root.insert(QStringLiteral("imported"), QJsonArray::fromStringList(plan.imported));

    QSaveFile file(filePath);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error)
            *error = file.errorString();
        return false;
    }
    file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    if (!file.commit()) {
        if (error)
            *error = file.errorString();
        return false;
    }
    return true;
}

bool readMergePlan(const QString& filePath, MergePlan* out, QString* error)
{
    if (!out)
        return false;
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error)
            *error = file.errorString();
        return false;
    }
    QJsonParseError parseError{};
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error)
            *error = parseError.errorString();
        return false;
    }
    const QJsonObject root = doc.object();
    MergePlan plan;
    plan.version = root.value(QStringLiteral("version")).toInt(1);
    plan.aRoot = normalizedRoot(root.value(QStringLiteral("aRoot")).toString());
    plan.bRoot = normalizedRoot(root.value(QStringLiteral("bRoot")).toString());
    plan.captionOnly = root.value(QStringLiteral("captionOnly")).toBool(false);
    plan.createdAt = root.value(QStringLiteral("createdAt")).toString();
    for (const QJsonValue& value : root.value(QStringLiteral("pairs")).toArray()) {
        const QJsonObject one = value.toObject();
        MergePair pair;
        pair.aRel = one.value(QStringLiteral("a")).toString();
        pair.bRel = one.value(QStringLiteral("b")).toString();
        pair.match = one.value(QStringLiteral("match")).toString();
        pair.pHashDistance = one.value(QStringLiteral("pHashDistance")).toInt(-1);
        pair.dHashDistance = one.value(QStringLiteral("dHashDistance")).toInt(-1);
        pair.orbSimilarity = one.value(QStringLiteral("orbSimilarity")).toDouble(0.0);
        pair.decision = mergeDecisionFromName(one.value(QStringLiteral("decision")).toString());
        if (pair.aRel.isEmpty() || pair.bRel.isEmpty())
            continue;
        if (!isSafeRelativePath(pair.aRel) || !isSafeRelativePath(pair.bRel)) {
            if (error)
                *error = QStringLiteral("merge plan contains a path outside A/B: %1")
                             .arg(QDir::toNativeSeparators(pair.aRel.isEmpty()
                                                               ? pair.bRel
                                                               : pair.aRel));
            return false;
        }
        plan.pairs.append(pair);
    }
    for (const QJsonValue& value : root.value(QStringLiteral("bOnly")).toArray()) {
        const QString rel = value.toString();
        if (!rel.isEmpty() && !isSafeRelativePath(rel)) {
            if (error)
                *error = QStringLiteral("merge plan contains a path outside A/B: %1")
                             .arg(QDir::toNativeSeparators(rel));
            return false;
        }
        plan.bOnly.append(rel);
    }
    for (const QJsonValue& value : root.value(QStringLiteral("imported")).toArray()) {
        const QString rel = value.toString();
        if (!rel.isEmpty() && !isSafeRelativePath(rel)) {
            if (error)
                *error = QStringLiteral("merge plan contains a path outside A/B: %1")
                             .arg(QDir::toNativeSeparators(rel));
            return false;
        }
        plan.imported.append(rel);
    }
    if (!plan.isValid()) {
        if (error)
            *error = QStringLiteral("merge plan has no A/B root");
        return false;
    }
    *out = plan;
    return true;
}

QString mergeAbsolutePath(const QString& root, const QString& rel)
{
    if (!isSafeRelativePath(rel))
        return {};
    QString cleaned = QDir::fromNativeSeparators(rel);
    while (cleaned.startsWith(QLatin1String("./")))
        cleaned.remove(0, 2);
    cleaned = cleaned.replace(QLatin1Char('/'), QDir::separator());
    return QDir::cleanPath(QDir(normalizedRoot(root)).filePath(cleaned));
}

QString mergeRelativePath(const QString& root, const QString& path)
{
    const QString cleanRoot = normalizedRoot(root);
    const QString cleanPath = QDir::cleanPath(QDir::fromNativeSeparators(path));
    if (cleanRoot.isEmpty())
        return {};
    // Case-insensitive on Windows: the model and the plan may disagree about the
    // drive letter or the folder's spelling.
    const QString prefix = cleanRoot.endsWith(QLatin1Char('/')) ? cleanRoot : cleanRoot + QLatin1Char('/');
    if (cleanPath.compare(cleanRoot, Qt::CaseInsensitive) == 0)
        return QStringLiteral(".");
    if (!cleanPath.startsWith(prefix, Qt::CaseInsensitive))
        return {};
    return cleanPath.mid(prefix.size());
}

QString mergeTagKey(const QString& text)
{
    QString key = text.simplified();          // trims and collapses inner runs
    return key.toLower();
}

QString mergeCaptionPath(const QString& imagePath)
{
    const QFileInfo info(imagePath);
    return info.absolutePath() + QLatin1Char('/') + info.completeBaseName()
           + QStringLiteral(".txt");
}

QList<ParsedPiece> readMergeCaption(const QString& imagePath)
{
    QList<ParsedPiece> pieces;
    const QString path = imagePath.endsWith(QLatin1String(".txt"), Qt::CaseInsensitive)
                             ? imagePath
                             : mergeCaptionPath(imagePath);
    QFile file(path);
    if (!file.exists() || !file.open(QIODevice::ReadOnly | QIODevice::Text))
        return pieces;
    QTextStream in(&file);
    in.setEncoding(QStringConverter::Utf8);
    const QString content = in.readAll();
    file.close();
    for (const ParsedPiece& piece : splitTextToPieces(content))
        if (!piece.text.trimmed().isEmpty())
            pieces.append(piece);
    return pieces;
}

QSet<QString> mergeCaptionKeys(const QString& imagePath)
{
    QSet<QString> keys;
    for (const ParsedPiece& piece : readMergeCaption(imagePath))
        keys.insert(mergeTagKey(piece.text));
    return keys;
}

bool mergeKeepsTag(TagMergeState state, bool active)
{
    // Same rule the list delegate uses to decide which rows are struck through
    // (common/tagview/tag.h): one definition, or the picture and the file drift.
    return tagSurvivesMerge(state, active);
}

QString mergeDecisionDescription(MergeDecision decision)
{
    switch (decision) {
    case MergeDecision::RemoveA:    return QStringLiteral("Remove A (B replaces it)");
    case MergeDecision::RemoveB:    return QStringLiteral("Remove B (keep A)");
    case MergeDecision::Jump:       return QStringLiteral("Jump (change nothing)");
    case MergeDecision::RemoveBoth: return QStringLiteral("Remove both");
    case MergeDecision::Pending:
    default:                        return QStringLiteral("Pending");
    }
}
