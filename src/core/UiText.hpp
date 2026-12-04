#pragma once
#include <QString>
#include <QCoreApplication>
#include "AppSettings.hpp"
namespace iec61850sim {
inline QString UiText(const char* source){return UiTimeCaption(QCoreApplication::translate("iec61850sim::UiLegacy",source));}
// Only call for application-authored human presentation, never source values,
// protocol references, identifiers, editing buffers or raw document contents.
QString UiHuman(const QString&);
QString UiHumanLines(const QString&);
QString UiHumanMarkup(const QString&);
QString UiRawHtml(const QString&);
QString UiDisplayCell(const QString& header,const QString& rawValue);
}
