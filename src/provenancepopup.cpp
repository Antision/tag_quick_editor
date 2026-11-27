#include "provenancepopup.h"

#include <QGuiApplication>
#include <QLabel>
#include <QScreen>
#include <QVBoxLayout>

namespace {

QString escape(const QString& text)
{
    return text.toHtmlEscaped();
}

} // namespace

ProvenancePopup::ProvenancePopup(QWidget* parent)
    : QWidget(parent, Qt::ToolTip | Qt::FramelessWindowHint)
{
    setAttribute(Qt::WA_ShowWithoutActivating, true);
    setAttribute(Qt::WA_StyledBackground, true);
    setStyleSheet(QStringLiteral(
        "ProvenancePopup{background:#161616;border:1px solid #5a5a5a;border-radius:4px;}"
        "QLabel{color:#e8e8e8;font-size:12px;}"));
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(9, 7, 9, 7);
    m_label = new QLabel(this);
    m_label->setTextFormat(Qt::RichText);
    m_label->setWordWrap(false);
    layout->addWidget(m_label);
    hide();
}

void ProvenancePopup::showFor(const QString& survivorText, const QStringList& absorbedTexts,
                              const QStringList& absorbedFrom, const QPoint& globalAnchor)
{
    QStringList fromA;
    QStringList fromB;
    for (int i = 0; i < absorbedTexts.size(); ++i) {
        const QString side = absorbedFrom.value(i);
        if (side == QLatin1String("B"))
            fromB.append(absorbedTexts[i]);
        else
            fromA.append(absorbedTexts[i]);
    }

    QString html = QStringLiteral("<b>Merged from</b><br>");
    if (!survivorText.isEmpty())
        html += QStringLiteral("<span style='color:#9a9a9a'>survivor:</span> %1<br>")
                    .arg(escape(survivorText));
    if (!fromA.isEmpty()) {
        html += QStringLiteral("<span style='color:#00d96d'>A:</span> ");
        QStringList escaped;
        for (const QString& text : fromA)
            escaped.append(escape(text));
        html += escaped.join(QStringLiteral(", "));
        html += QStringLiteral("<br>");
    }
    if (!fromB.isEmpty()) {
        html += QStringLiteral("<span style='color:#ff5d5d'>B:</span> ");
        QStringList escaped;
        for (const QString& text : fromB)
            escaped.append(escape(text));
        html += escaped.join(QStringLiteral(", "));
    }
    m_label->setText(html);
    adjustSize();

    // Next to the chip, folded back inside the screen it is on. The popup must
    // never cover the chip itself - the pointer has to be able to leave it.
    QRect work = QGuiApplication::primaryScreen()
                     ? QGuiApplication::primaryScreen()->availableGeometry()
                     : QRect(0, 0, 1920, 1080);
    if (QScreen* screen = QGuiApplication::screenAt(globalAnchor))
        work = screen->availableGeometry();

    QPoint position = globalAnchor + QPoint(18, 8);
    if (position.x() + width() > work.right())
        position.setX(globalAnchor.x() - width() - 18);
    if (position.y() + height() > work.bottom())
        position.setY(work.bottom() - height());
    if (position.x() < work.left())
        position.setX(work.left());
    if (position.y() < work.top())
        position.setY(work.top());
    move(position);
    show();
    raise();
}

void ProvenancePopup::dismiss()
{
    hide();
}
