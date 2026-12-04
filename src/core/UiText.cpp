#include "UiText.hpp"
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QReadWriteLock>
#include <QHash>
#include <QVariant>
#include <algorithm>
namespace iec61850sim {
namespace {
struct Format {QString prefix,source,target;QRegularExpression expression;QVector<int> arguments;int literalSize=0;};
struct Catalog {QHash<QString,QString> en,zh;QVector<Format> forward,reverse;bool loaded=false;};
Catalog Data;QReadWriteLock Lock;
Format Compile(const QString& source,const QString& target){Format result;result.source=source;result.target=target;QString pattern="\\A";QRegularExpression placeholders("%([1-9][0-9]?)");int offset=0;auto matches=placeholders.globalMatch(source);while(matches.hasNext()){const auto m=matches.next();const auto literal=source.mid(offset,m.capturedStart()-offset);if(offset==0)result.prefix=literal;result.literalSize+=literal.size();pattern+=QRegularExpression::escape(literal)+"(.*?)";result.arguments.append(m.captured(1).toInt());offset=m.capturedEnd();}pattern+=QRegularExpression::escape(source.mid(offset))+"\\z";result.literalSize+=source.size()-offset;result.expression=QRegularExpression(pattern,QRegularExpression::DotMatchesEverythingOption);return result;}
void Load(){QWriteLocker guard(&Lock);if(Data.loaded)return;for(const auto* path:{":/ui/Ui_en.json",":/ui/Legacy_en.json"}){QFile file(path);if(!file.open(QIODevice::ReadOnly))continue;const auto object=QJsonDocument::fromJson(file.readAll()).object();for(auto it=object.begin();it!=object.end();++it){const auto english=it.value().toString();Data.en[it.key()]=english;if(!Data.zh.contains(english))Data.zh[english]=it.key();if(it.key().contains(QRegularExpression("%[1-9]"))){Data.forward.append(Compile(it.key(),english));Data.reverse.append(Compile(english,it.key()));}}}const auto order=[](const Format& a,const Format& b){return a.literalSize>b.literalSize;};std::stable_sort(Data.forward.begin(),Data.forward.end(),order);std::stable_sort(Data.reverse.begin(),Data.reverse.end(),order);Data.loaded=!Data.en.isEmpty();}
QString FormatText(const QString& input,const QVector<Format>& formats){if(input.size()>131072)return input;for(const auto& f:formats){if(f.literalSize<2||!input.startsWith(f.prefix))continue;const auto match=f.expression.match(input);if(!match.hasMatch())continue;QHash<int,QString> arguments;bool consistent=true;for(int i=0;i<f.arguments.size();++i){const auto id=f.arguments[i];const auto value=match.captured(i+1);if(arguments.contains(id)&&arguments[id]!=value){consistent=false;break;}arguments[id]=value;}if(!consistent)continue;QString output;QRegularExpression placeholder("%([1-9][0-9]?)");int offset=0;auto tokens=placeholder.globalMatch(f.target);while(tokens.hasNext()){const auto token=tokens.next();output+=f.target.mid(offset,token.capturedStart()-offset)+arguments.value(token.captured(1).toInt(),token.captured());offset=token.capturedEnd();}return output+f.target.mid(offset);}return input;}
}
QString UiHuman(const QString& text){
    if(text.isEmpty())return text;const bool english=QCoreApplication::instance()&&QCoreApplication::instance()->property("UiLanguage")=="en";static const QRegularExpression cjk("[\\x{4e00}-\\x{9fff}]");if(english&&!text.contains(cjk))return text;
    struct Cache{QHash<QString,QString> values;qsizetype bytes=0;};static thread_local Cache caches[2];auto& cache=caches[english?1:0];if(cache.values.contains(text))return cache.values.value(text);
    Load();QString result;{QReadLocker guard(&Lock);const auto& exact=english?Data.en:Data.zh;result=exact.contains(text)?exact.value(text):FormatText(text,english?Data.forward:Data.reverse);}
    if(Data.loaded&&text.size()<=4096){const auto bytes=(text.size()+result.size())*2;if(cache.bytes+bytes>1024*1024||cache.values.size()>=2048){cache.values.clear();cache.bytes=0;}cache.values.insert(text,result);cache.bytes+=bytes;}return result;
}
QString UiRawHtml(const QString& value){return "<span data-ui-raw='1'>"+value.toHtmlEscaped()+"</span>";}
QString UiHumanLines(const QString& text){auto lines=text.split('\n');for(auto& line:lines)line=UiHuman(line);return lines.join('\n');}
QString UiDisplayCell(const QString& header,const QString& rawValue){static const QStringList human{"状态","解析状态","引用状态","来源","来源与原因","依据","覆盖","建议分类","关联","解析结果","限制","诊断","成员层级","来源与说明","规则说明","执行状态"};for(const auto& caption:human)if(header==caption||header==UiHuman(caption))return UiHuman(rawValue);return rawValue;}
QString UiHumanMarkup(const QString& html){
    // Translate authored text nodes, preserving tags, hrefs and explicitly raw spans.
    QString result;int position=0,rawDepth=0;const QRegularExpression tokens("(<[^>]*>|[^<]+)");auto matches=tokens.globalMatch(html);while(matches.hasNext()){const auto token=matches.next();result+=html.mid(position,token.capturedStart()-position);const auto part=token.captured();if(part.startsWith('<')){if(part.startsWith("<span")&&part.contains("data-ui-raw"))++rawDepth;else if(rawDepth&&part.startsWith("</span"))--rawDepth;result+=part;}else result+=rawDepth?part:UiHuman(part);position=token.capturedEnd();}return result+html.mid(position);
}
}
