#pragma once

#include <QJsonObject>

namespace iec61850sim {
struct ModelReadConnectionEvidence;

QJsonObject LegacyModelReadReport(const ModelReadConnectionEvidence& evidence, bool includeAssociations = false);
QJsonObject ModelReadCollection(const ModelReadConnectionEvidence& evidence);
QString WriteOnlineExport(const QString& path, const QByteArray& bytes, const QString& suffix);
}
