#pragma once

#include "SclInspector.hpp"
#include "UiText.hpp"
#include <QApplication>
#include <QClipboard>
#include <QMenu>
#include <QPersistentModelIndex>
#include <QTableWidget>
#include <functional>

namespace iec61850sim {

inline QString ModelReadToolTip(const QString& text)
{
    return QStringLiteral("<qt>%1</qt>").arg(text.toHtmlEscaped().replace('\n', QStringLiteral("<br>")));
}

inline void AddModelReadRowActions(QMenu& menu, QTableWidget* table, const QModelIndex& index,
    QString reference, bool hasSource, std::function<bool()> current, std::function<void(InspectorPage)> inspect)
{
    const QPersistentModelIndex selected(index);
    const auto open = [table, selected, current, inspect](InspectorPage page) {
        if (!selected.isValid() || !current())
            return;
        table->selectRow(selected.row());
        inspect(page);
    };
    menu.addSeparator();
    menu.addAction(UiText("查看含义"), table, [open] { open(InspectorPage::Properties); });
    menu.addAction(UiText("查看依据"), table, [open] { open(InspectorPage::Evidence); });
    menu.addAction(UiText("复制对象引用"), table, [selected, current, reference] {
        if (selected.isValid() && current())
            QApplication::clipboard()->setText(reference);
    });
    if (hasSource)
        menu.addAction(UiText("查看原文"), table, [open] { open(InspectorPage::Source); });
}

} // namespace iec61850sim
