#pragma once

#include "UiText.hpp"

#include <QList>
#include <QPair>
#include <QString>
#include <utility>

namespace iec61850sim {

struct ModelReadEvidenceRow {
    QString label, value;
    QList<QPair<QString, QString>> fields;

    void Add(QString name, QString text)
    {
        if (!text.isEmpty())
            fields.append({std::move(name), std::move(text)});
    }
};

inline QString ModelReadEvidenceTable(const QList<ModelReadEvidenceRow>& rows)
{
    if (rows.isEmpty())
        return {};
    const auto escape = [](const QString& text) {
        return text.toHtmlEscaped().replace('\n', QStringLiteral("<br>"));
    };
    auto html = QStringLiteral("<table width='100%' cellspacing='0' cellpadding='5' border='1' style='border-color:#808080'>");
    for (const auto& row : rows) {
        html += QStringLiteral("<tr><td width='27%' valign='top'><b>%1</b></td><td valign='top'>%2")
            .arg(escape(row.label), escape(row.value));
        bool needsBreak = !row.value.isEmpty();
        for (const auto& [label, value] : row.fields) {
            if (needsBreak)
                html += QStringLiteral("<br>");
            html += QStringLiteral("<b>%1</b> %2").arg(escape(label), escape(value));
            needsBreak = true;
        }
        html += QStringLiteral("</td></tr>");
    }
    return html + QStringLiteral("</table>");
}

} // namespace iec61850sim
