#pragma once

#include "AppSettings.hpp"
#include "UiText.hpp"
#include "modelread/ModelReadExport.hpp"

#include <QDir>
#include <QFileDialog>
#include <QFileInfo>

namespace iec61850sim {

inline QString ChooseModelReadExport(QWidget* parent, ModelReadExportFormat& format, OnlineCategory category, bool full = false)
{
    const auto v2 = UiText("JSON 报告 v2 (*.json)");
    const auto v3 = UiText("JSON 报告 v3 (*.json)");
    const auto v1 = UiText("兼容 JSON 报告 v1 (*.json)");
    const bool json = format == ModelReadExportFormat::Report;
    const bool settings = format == ModelReadExportFormat::SettingsCsv;
    const auto title = UiText(json ? "导出读取报告" : settings ? "导出定值 CSV" : "导出本类 CSV");
    const auto name = json ? QStringLiteral("Online.ModelRead.json") : settings ? QStringLiteral("Online.Settings.csv")
        : QStringLiteral("Online.%1.csv").arg(QString::fromLatin1(OnlineCategoryKey(category)));
    auto selected = v2;
    const auto filters = v2 + (full ? ";;" + v3 : QString()) + ";;" + v1;
    auto path = QFileDialog::getSaveFileName(parent, title, QDir(UiOption("storage.exportDirectory").toString()).filePath(name),
        json ? filters : QStringLiteral("CSV (*.csv)"), json ? &selected : nullptr,
        QFileDialog::DontConfirmOverwrite | QFileDialog::DontUseNativeDialog);
    if (!path.isEmpty() && QFileInfo(path).suffix().isEmpty())
        path += json ? ".json" : ".csv";
    if (json && selected == v1)
        format = ModelReadExportFormat::LegacyReport;
    else if (json && full && selected == v2)
        format = ModelReadExportFormat::ReportV2;
    return path;
}

inline QString ModelReadExportMessage(const QString& reason)
{
    return reason.isEmpty() ? UiText("读取报告已保存。")
        : reason == "destination-exists" ? UiText("目标文件已存在。")
        : reason == "snapshot-changed" ? UiText("当前读取快照或文件范围已变化，请重新导出。")
        : UiText("读取报告保存失败。");
}

} // namespace iec61850sim
