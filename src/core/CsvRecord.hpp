#pragma once
#include <QStringList>

namespace iec61850sim {

inline QByteArray CsvRecord(QStringList cells)
{
    for (auto& cell : cells) {
        bool prefix = false;
        for (const auto ch : cell) {
            if (ch == '\t' || ch == '\r' || ch == '\n')
                prefix = true;
            if (ch.isSpace() || ch.category() == QChar::Other_Control || ch.category() == QChar::Other_Format)
                continue;
            prefix |= QStringLiteral("=+-@＝＋－＠").contains(ch);
            break;
        }
        if (prefix)
            cell.prepend('\'');
        cell.replace(QStringLiteral("\""), QStringLiteral("\"\""));
        cell = '"' + cell + '"';
    }
    return cells.join(',').toUtf8() + "\r\n";
}

} // namespace iec61850sim
