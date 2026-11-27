#ifndef PROVENANCEPOPUP_H
#define PROVENANCEPOPUP_H

/**
 * @file provenancepopup.h
 * @brief The little window that explains an `M` row (MERGE-10).
 *
 * Hovering the merge chip of a rewritten tag shows what the merge absorbed,
 * grouped by the folder the tags came from:
 *
 *     Merged from
 *     A: dress
 *     B: red dress
 *
 * It follows the pointer from row to row, folds back inside the screen when the
 * chip is near an edge, and closes as soon as the pointer leaves the chip.
 */

#include <QWidget>

class QLabel;

class ProvenancePopup : public QWidget
{
    Q_OBJECT
public:
    explicit ProvenancePopup(QWidget* parent = nullptr);

    /// Shows the record of `tag` next to `globalAnchor` (the chip's centre).
    void showFor(const QString& survivorText,const QStringList& absorbedTexts,
                 const QStringList& absorbedFrom,const QPoint& globalAnchor);
    /// Hides without touching the record.
    void dismiss();

private:
    QLabel* m_label = nullptr;
};

#endif // PROVENANCEPOPUP_H
