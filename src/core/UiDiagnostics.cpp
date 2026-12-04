#include "UiDiagnostics.hpp"
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QTextStream>
namespace iec61850sim {
UiLogResult ReadApplicationLog(const QString& path,const QString& search,const QString& level,int rows,bool fullSearch,const std::shared_ptr<std::atomic_bool>& cancel){
    UiLogResult result;QFile file(path);if(!file.open(QIODevice::ReadOnly)){result.error="log-unavailable";return result;}rows=qBound(100,rows,5000);const qint64 budget=fullSearch?64*1024*1024:1024*1024;
    if(!fullSearch&&file.size()>budget){file.seek(file.size()-budget);file.readLine();result.limited=true;}qint64 read=0;
    while(!file.atEnd()){if(cancel&&cancel->load()){result.cancelled=true;return result;}if(read>=budget){result.limited=true;break;}const auto bytes=file.readLine(qMin<qint64>(65537,budget-read+1));read+=bytes.size();if(!bytes.endsWith('\n')&&!file.atEnd()&&read>=budget){result.limited=true;break;}if(bytes.size()>65536){result.limited=true;while(!file.atEnd()&&!bytes.endsWith('\n')){const auto remainder=file.readLine(qMin<qint64>(65537,budget-read+1));read+=remainder.size();if(remainder.endsWith('\n')||read>=budget)break;}continue;}const auto line=QString::fromUtf8(bytes).trimmed();if(!search.isEmpty()&&!line.contains(search,Qt::CaseInsensitive))continue;if(level!="all"&&!line.contains('['+level+']'))continue;result.lines.append(line);if(result.lines.size()>rows){result.lines.removeFirst();result.limited=true;}}
    return result;
}
bool ExportApplicationLog(const QString& source,const QString& target,QString* error){
    if(error)error->clear();const auto fail=[error](const char* reason){if(error)*error=QString::fromLatin1(reason);return false;};
    QFile input(source);if(input.size()>64*1024*1024||!input.open(QIODevice::ReadOnly))return fail("log-read-or-64MiB-budget");
    const auto sourceInfo=QFileInfo(source),targetInfo=QFileInfo(target);
#ifdef Q_OS_WIN
    constexpr auto pathCase=Qt::CaseInsensitive;
#else
    constexpr auto pathCase=Qt::CaseSensitive;
#endif
    if(sourceInfo.absoluteFilePath().compare(targetInfo.absoluteFilePath(),pathCase)==0||(!targetInfo.canonicalFilePath().isEmpty()&&sourceInfo.canonicalFilePath().compare(targetInfo.canonicalFilePath(),pathCase)==0))return fail("source-equals-target");
    QSaveFile output(target);output.setDirectWriteFallback(false);if(!output.open(QIODevice::WriteOnly))return fail("export-open-failed");
    qint64 written=0;while(!input.atEnd()){const auto bytes=input.read(65536);written+=bytes.size();if(written>64*1024*1024)return fail("log-read-or-64MiB-budget");if(bytes.isEmpty()&&input.error()!=QFileDevice::NoError)return fail("export-read-failed");if(output.write(bytes)!=bytes.size())return fail("export-write-failed");}
    if(!output.commit())return fail("export-commit-failed");return true;
}
}
