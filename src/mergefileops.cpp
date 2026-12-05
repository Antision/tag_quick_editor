#include "mergefileops.h"

#include "cacheio.h"
#include "dedupenv.h"
#include "dedupworker.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>

#include <algorithm>

namespace {

bool moveFile(const QString& source, const QString& target, QStringList* errors)
{
    if (source.isEmpty() || target.isEmpty())
        return false;
    if (!QFileInfo::exists(source))
        return false;
    if (QFileInfo::exists(target)) {
        if (errors)
            errors->append(QStringLiteral("target exists: %1").arg(target));
        return false;
    }
    if (QFile::rename(source, target))
        return true;
    // Across volumes QFile::rename fails; copy + remove, and undo the copy when
    // the source cannot be removed (two copies are worse than a failed move).
    if (!QFile::copy(source, target))
        return false;
    if (QFile::remove(source))
        return true;
    QFile::remove(target);
    return false;
}

bool trashFile(const QString& path, QStringList* errors)
{
    if (path.isEmpty() || !QFileInfo::exists(path))
        return true;                       // already gone is success
    if (dedupenv::moveToTrash(path))
        return true;
    if (errors)
        errors->append(QStringLiteral("could not move to the recycle bin: %1").arg(path));
    return false;
}

QString captionFor(const QString& imagePath)
{
    const QFileInfo info(imagePath);
    return info.absolutePath() + QLatin1Char('/') + info.completeBaseName()
           + QStringLiteral(".txt");
}

/// The nearest tscch that actually exists, from `dir` up to `root` inclusive.
QString cacheDirFor(const QString& dir, const QString& root)
{
    QString current = QDir::cleanPath(QDir::fromNativeSeparators(dir));
    const QString top = QDir::cleanPath(QDir::fromNativeSeparators(root));
    for (int guard = 0; !current.isEmpty() && guard < 256; ++guard) {
        const QString cache = cacheio::cacheFilePathForFolder(current);
        if (QFileInfo::exists(cache))
            return current;
        if (current.compare(top, Qt::CaseInsensitive) == 0)
            break;
        const QString parent = QFileInfo(current).absolutePath();
        if (parent.isEmpty() || parent.compare(current, Qt::CaseInsensitive) == 0)
            break;
        current = parent;
    }
    return {};
}

void loadCachePaths(const QString& dir, QVector<FileEntry>* out)
{
    out->clear();
    if (dir.isEmpty())
        return;
    QString error;
    cacheio::CacheMeta meta;
    *out = cacheio::loadFileEntryCache(cacheio::cacheFilePathForFolder(dir), &error, &meta);
    if (!meta.exists || !meta.readable)
        out->clear();
}

void writeCache(const QString& dir, const QVector<FileEntry>& entries,
                const QSet<QString>& dropped)
{
    if (dir.isEmpty())
        return;
    cacheio::WriteOptions options;
    options.mergeOnly = true;              // only the entries we know changed
    options.dropPaths = dropped;
    QString error;
    if (cacheio::writeFileEntryCache(cacheio::cacheFilePathForFolder(dir), entries,
                                     options, &error) < 0) {
        telog(QStringLiteral("[merge] could not update %1: %2")
                  .arg(cacheio::cacheFilePathForFolder(dir), error));
    }
}

} // namespace

QString uniqueMergeFileName(const QString& dir, const QString& fileName)
{
    QFileInfo info(fileName);
    const QString base = info.completeBaseName();
    const QString suffix = info.suffix();
    const QString cleanDir = QDir::cleanPath(QDir::fromNativeSeparators(dir));
    for (int index = 0; index < 10000; ++index) {
        const QString candidateBase = index == 0
                                          ? base
                                          : QStringLiteral("%1_%2").arg(base).arg(index);
        const QString candidate = suffix.isEmpty()
                                      ? candidateBase
                                      : candidateBase + QLatin1Char('.') + suffix;
        const QString imagePath = cleanDir + QLatin1Char('/') + candidate;
        // The caption shares the base name, so both have to be free - copying an
        // image whose txt would overwrite another image's caption is data loss.
        if (!QFileInfo::exists(imagePath)
            && !QFileInfo::exists(cleanDir + QLatin1Char('/') + candidateBase
                                  + QStringLiteral(".txt"))) {
            return candidate;
        }
    }
    return {};
}

bool moveMergeFile(const QString& source, const QString& target, QString* error)
{
    QStringList errors;
    const bool ok = moveFile(source, target, &errors);
    if (!ok && error)
        *error = errors.join(QStringLiteral("; "));
    return ok;
}

bool trashMergeFile(const QString& path, QString* error)
{
    QStringList errors;
    const bool ok = trashFile(path, &errors);
    if (!ok && error)
        *error = errors.join(QStringLiteral("; "));
    return ok;
}

bool copyMergeFile(const QString& source, const QString& target, QString* error)
{
    if (source.isEmpty() || target.isEmpty() || !QFileInfo::exists(source)) {
        if (error)
            *error = QStringLiteral("source does not exist");
        return false;
    }
    if (QFileInfo::exists(target)) {
        if (error)
            *error = QStringLiteral("target exists");
        return false;
    }
    if (QFile::copy(source, target))
        return true;
    if (error)
        *error = QStringLiteral("copy failed");
    return false;
}

bool writeCaptionText(const QString& path, const QString& text, QString* error)
{
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error)
            *error = file.errorString();
        return false;
    }
    file.write(text.toUtf8());            // UTF-8, no BOM
    if (!file.commit()) {
        if (error)
            *error = file.errorString();
        return false;
    }
    return true;
}

MergeActionReport executeMergeAction(MergeDecision decision,
                                     const QString& aImage,
                                     const QString& bImage,
                                     const QString& mergedText,
                                     bool captionOnly)
{
    MergeActionReport report;
    report.aImage = aImage;

    switch (decision) {
    case MergeDecision::Jump:
        return report;                     // nothing at all, by definition

    case MergeDecision::RemoveB: {
        // MERGE-11: B is read-only in a merge session. Keep A's image and write
        // the merged tags to A's caption; B's image and txt stay untouched.
        const QString target = captionFor(aImage);
        // An empty merge into an image that never had a caption must not create
        // an empty .txt (that would make A look "captioned" with no text).
        if (!QFileInfo::exists(target) && mergedText.trimmed().isEmpty()) {
            report.ok = true;
            return report;
        }
        if (!writeCaptionText(target, mergedText, nullptr)) {
            report.fail(QStringLiteral("could not write %1").arg(target));
        } else {
            report.caption = target;
        }
        report.ok = report.errors.isEmpty();
        return report;
    }

    case MergeDecision::RemoveA: {
        // A caption-only B has no picture to bring over: the decision collapses
        // into "merge the captions into A" (the pair window says so as well).
        if (captionOnly) {
            const QString target = captionFor(aImage);
            if (!QFileInfo::exists(target) && mergedText.trimmed().isEmpty()) {
                report.ok = true;
                return report;
            }
            if (!writeCaptionText(target, mergedText, nullptr)) {
                report.fail(QStringLiteral("could not write %1").arg(target));
            } else {
                report.caption = target;
            }
            report.ok = report.errors.isEmpty();
            return report;
        }
        // B wins, but B is read-only: *copy* its image and its own txt into A,
        // then recycle A's old pair. Moving B was wrong (the user lost the
        // source picture in the old build).
        const QFileInfo aInfo(aImage);
        const QFileInfo bInfo(bImage);
        const QString aDir = aInfo.absolutePath();
        const QString name = uniqueMergeFileName(aDir, bInfo.fileName());
        if (name.isEmpty()) {
            report.fail(QStringLiteral("no free name for B in %1").arg(aDir));
            return report;
        }
        const QString targetImage = aDir + QLatin1Char('/') + name;
        QString copyError;
        if (!copyMergeFile(bImage, targetImage, &copyError)) {
            report.fail(QStringLiteral("could not copy B into A: %1").arg(copyError));
            return report;
        }
        report.aImage = targetImage;

        const QString bCaption = captionFor(bImage);
        const QString targetCaption = captionFor(targetImage);
        if (QFileInfo::exists(bCaption)) {
            QString captionError;
            if (!copyMergeFile(bCaption, targetCaption, &captionError)) {
                QFile::remove(targetImage);
                report.fail(QStringLiteral("could not copy B's caption: %1").arg(captionError));
                return report;          // A is untouched: no half-finished pair
            }
            report.caption = targetCaption;
        }

        if (!trashFile(aImage, &report.errors))
            report.fail(QStringLiteral("could not remove A"));
        else if (!aImage.isEmpty())
            report.trashed.append(aImage);
        const QString aCaption = captionFor(aImage);
        if (!aCaption.isEmpty() && aCaption != targetCaption) {
            if (trashFile(aCaption, &report.errors))
                report.trashed.append(aCaption);
            else
                report.fail(QStringLiteral("could not remove A's caption"));
        }
        report.ok = report.errors.isEmpty();
        return report;
    }

    case MergeDecision::RemoveBoth: {
        if (!trashFile(aImage, &report.errors))
            report.fail(QStringLiteral("could not remove A"));
        else if (!aImage.isEmpty())
            report.trashed.append(aImage);
        const QString aCaption = captionFor(aImage);
        if (!aCaption.isEmpty()) {
            if (trashFile(aCaption, &report.errors))
                report.trashed.append(aCaption);
            else
                report.fail(QStringLiteral("could not remove A's caption"));
        }
        report.aImage.clear();
        report.ok = report.errors.isEmpty();
        return report;
    }

    case MergeDecision::Pending:
    default:
        report.fail(QStringLiteral("undecided pair"));
        return report;
    }
}

void updateMergeCaches(const QString& aRoot, const QString& bRoot,
                       const QString& aOld, const QString& bOld,
                       const QString& newPath, bool bStays)
{
    const bool hasB = !bRoot.isEmpty() && !bOld.isEmpty();
    FileEntry movedEntry;
    bool haveMoved = false;
    if (hasB) {
        // B's record: it either moved into A or was recycled.
        QVector<FileEntry> bEntries;
        const QString bDir = cacheDirFor(QFileInfo(bOld).absolutePath(), bRoot);
        loadCachePaths(bDir, &bEntries);
        if (!bEntries.isEmpty()) {
            const QString bClean = QDir::cleanPath(QDir::fromNativeSeparators(bOld));
            for (int i = 0; i < bEntries.size();) {
                const QString path = QDir::cleanPath(QDir::fromNativeSeparators(bEntries[i].currentPath));
                if (path.compare(bClean, Qt::CaseInsensitive) == 0) {
                    movedEntry = bEntries[i];
                    haveMoved = true;
                    if (!bStays)
                        bEntries.remove(i);
                    break;
                }
                ++i;
            }
            // RemoveA copies B: its record must stay in B's cache.
            if (!bStays)
                writeCache(bDir, bEntries, {bOld});
        }
    }

    // A's record: the old entry is gone; a moved B may take its place. A
    // RemoveBoth has neither, but still has to drop A's entry.
    if (aOld.isEmpty() && newPath.isEmpty())
        return;

    QVector<FileEntry> aEntries;
    const QString aLookup = !aOld.isEmpty() ? aOld : newPath;
    const QString aDir = cacheDirFor(QFileInfo(aLookup).absolutePath(), aRoot);
    loadCachePaths(aDir, &aEntries);
    if (aEntries.isEmpty())
        return;                            // no cache for A: the next scan adds it

    QSet<QString> dropped;
    if (!aOld.isEmpty()) {
        const QString aClean = QDir::cleanPath(QDir::fromNativeSeparators(aOld));
        for (int i = 0; i < aEntries.size();) {
            const QString path = QDir::cleanPath(QDir::fromNativeSeparators(aEntries[i].currentPath));
            if (path.compare(aClean, Qt::CaseInsensitive) == 0) {
                aEntries.remove(i);
                dropped.insert(aOld);
                continue;
            }
            ++i;
        }
    }
    if (!newPath.isEmpty() && haveMoved) {
        const QFileInfo info(newPath);
        movedEntry.currentPath = QDir::cleanPath(QDir::fromNativeSeparators(newPath));
        movedEntry.originalPath = movedEntry.currentPath;
        movedEntry.folder = info.absolutePath();
        movedEntry.rootInputFolder = QDir::cleanPath(QDir::fromNativeSeparators(aRoot));
        movedEntry.filename = info.fileName();
        movedEntry.filesize = info.size();
        movedEntry.modTime = info.lastModified().toMSecsSinceEpoch();
        aEntries.append(movedEntry);
    }
    writeCache(aDir, aEntries, dropped);
}
