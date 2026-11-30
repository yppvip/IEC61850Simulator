#include "SclSourcePatch.hpp"
#include <QCryptographicHash>
#include <QStringList>
#include <algorithm>
#include <stdexcept>

namespace Scl {
namespace {
void Require(bool yes,const char* why) { if (!yes) throw std::runtime_error(why); }
bool Space(char c) { return c==' ' || c=='\t' || c=='\r' || c=='\n'; }
QByteArray XmlText(const QString& literal)
{
    Require(literal.size()<=1024 && !literal.contains(QChar(0)),"Replacement literal exceeds edit subset");
    auto text=literal; text.replace('&',"&amp;"); text.replace('<',"&lt;"); text.replace('>',"&gt;"); return text.toUtf8();
}
void InstanceUnit(const Document& doc,NodeId dai)
{
    Require(dai>=0 && dai<int(doc.nodes.size()),"Missing DAI identity");
    const auto& node=doc.nodes[dai];
    Require(node.isScl() && node.name=="DAI" && (doc.attribute(dai,"name")=="SIUnit" || doc.attribute(dai,"name")=="multiplier"),
        "Not an instance unit field");
    const auto units=node.parent;
    Require(units!=NoNode && doc.nodes[units].isScl() && doc.nodes[units].name=="SDI" && doc.attribute(units,"name")=="units",
        "Not an ordinary instance units structure");
    for(const auto id:{dai,units}) {
        const auto& n=doc.nodes[id];
        for(int i=n.firstAttribute;i<n.firstAttribute+n.attributeCount;++i) {
            const auto& a=doc.attributes[i];
            const QStringList allowed=id==dai ? QStringList{"name","desc","sAddr","valKind","valImport"} : QStringList{"name","desc","sAddr"};
            Require(a.namespaceUri.isEmpty() && allowed.contains(a.name),"Unknown unit instance attribute or array selector");
        }
    }
}
}
SourcePatch MakeUnitValPatch(const Document& doc,const SourceIndex& source,NodeId val,
                             const QString& literal,TaskControl* task)
{
    checkpoint(task);
    Require(source.encoding()==SourceIndex::Encoding::Utf8,"Only UTF-8 source patches are supported");
    Require(doc.xmlEncoding.isEmpty() || doc.xmlEncoding.compare("UTF-8",Qt::CaseInsensitive)==0,"Unknown XML encoding");
    Require(val>=0 && val<int(doc.nodes.size()),"Missing Val identity");
    const auto& node=doc.nodes[val];
    Require(node.isScl() && node.name=="Val" && node.firstChild==NoNode,"Not a simple SCL Val");
    Require(node.attributeCount==0,"Val attributes are outside the write subset");
    const auto parent=node.parent;
    Require(parent!=NoNode && doc.nodes[parent].isScl() && doc.nodes[parent].name=="DAI"
        && (doc.attribute(parent,"name")=="SIUnit" || doc.attribute(parent,"name")=="multiplier"),"Not an instance unit field");
    const auto units=doc.nodes[parent].parent;
    Require(units!=NoNode && doc.nodes[units].isScl() && doc.nodes[units].name=="SDI" && doc.attribute(units,"name")=="units",
        "Not an ordinary instance units structure");
    for(const auto id:{parent,units}) {
        const auto& n=doc.nodes[id];
        for(int i=n.firstAttribute;i<n.firstAttribute+n.attributeCount;++i) {
            const auto& a=doc.attributes[i];
            const QStringList allowed=id==parent ? QStringList{"name","desc","sAddr","valKind","valImport"} : QStringList{"name","desc","sAddr"};
            Require(a.namespaceUri.isEmpty() && allowed.contains(a.name),"Unknown unit instance attribute or array selector");
        }
    }
    Require(doc.attribute(val,"sGroup").isNull(),"Setting groups are read-only");
    const auto& bytes=source.bytes(); const int start=node.source.byteOffset;
    Require(start>=0 && start<bytes.size() && bytes[start]=='<',"Untrusted byte anchor");
    int p=start+1;
    while (p<bytes.size() && !Space(bytes[p]) && bytes[p]!='>' && bytes[p]!='/') ++p;
    const auto qname=bytes.mid(start+1,p-start-1);
    Require(!qname.isEmpty() && qname.split(':').last()=="Val","Opening token disagrees with parsed Val");
    char quote=0;
    for (;p<bytes.size() && p-start<4096;++p) {
        checkpoint(task); const char c=bytes[p];
        if (quote) { if (c==quote) quote=0; }
        else if (c=='\'' || c=='"') quote=c;
        else if (c=='>') break;
    }
    Require(p<bytes.size() && bytes[p]=='>' && p>start && bytes[p-1]!='/',"Self-closing or oversized Val is read-only");
    SourcePatch patch; patch.node=val; patch.begin=++p;
    for (;p<bytes.size() && p-patch.begin<=16384 && bytes[p]!='<';++p) {
        checkpoint(task); Require(bytes[p]!='&',"Entity-bearing Val is read-only");
    }
    Require(p<bytes.size() && p-patch.begin<=16384,"Unbounded Val text");
    patch.end=p; patch.expected=bytes.mid(patch.begin,patch.end-patch.begin);
    Require(bytes.mid(p,2)=="</","CDATA, comments and mixed content are read-only");
    p+=2; Require(bytes.mid(p,qname.size())==qname,"Closing token mismatch"); p+=qname.size();
    while (p<bytes.size() && Space(bytes[p]) && p-patch.end<4096) ++p;
    Require(p<bytes.size() && bytes[p]=='>',"Closing token mismatch");
    auto normalized=QString::fromUtf8(patch.expected); normalized.replace("\r\n","\n"); normalized.replace('\r','\n');
    Require(normalized==node.text,"Lexical text disagrees with parsed Val");
    patch.replacement=XmlText(literal); return patch;
}
SourcePatch MakeUnitValInsertion(const Document& doc,const SourceIndex& source,NodeId dai,const QString& literal,TaskControl* task)
{
    checkpoint(task); InstanceUnit(doc,dai);
    Require(source.encoding()==SourceIndex::Encoding::Utf8,"Only UTF-8 source patches are supported");
    Require(doc.xmlEncoding.isEmpty() || doc.xmlEncoding.compare("UTF-8",Qt::CaseInsensitive)==0,"Unknown XML encoding");
    const auto& node=doc.nodes[dai];
    Require(node.firstChild==NoNode && node.text.trimmed().isEmpty(),"Only an empty, childless existing DAI can receive Val");
    const auto& bytes=source.bytes(); const int start=node.source.byteOffset;
    Require(start>=0 && start<bytes.size() && bytes[start]=='<',"Untrusted DAI byte anchor");
    int p=start+1;
    while(p<bytes.size() && p-start<4096 && !Space(bytes[p]) && bytes[p]!='>' && bytes[p]!='/') { checkpoint(task); ++p; }
    const auto qname=bytes.mid(start+1,p-start-1);
    Require(!qname.isEmpty() && qname.split(':').last()=="DAI","Opening token disagrees with parsed DAI");
    const auto colon=qname.indexOf(':'); const auto valName=(colon<0 ? QByteArray{} : qname.left(colon+1))+"Val";
    const auto value='<'+valName+'>'+XmlText(literal)+"</"+valName+'>';
    char quote=0;
    for(;p<bytes.size() && p-start<4096;++p) {
        checkpoint(task); const char c=bytes[p];
        if(quote) { if(c==quote) quote=0; }
        else if(c=='\'' || c=='"') quote=c;
        else if(c=='>') break;
    }
    Require(p<bytes.size() && bytes[p]=='>' && !quote,"Oversized or invalid DAI opening token");
    SourcePatch patch; patch.node=dai; patch.insertsVal=true;
    if(bytes[p-1]=='/') {
        patch.begin=p-1; patch.end=p+1; patch.expected="/>";
        patch.replacement='>'+value+"</"+qname+'>';
    } else {
        ++p;
        while(p<bytes.size() && p-start<=16384 && Space(bytes[p])) { checkpoint(task); ++p; }
        Require(p-start<=16384 && bytes.mid(p,2)=="</","DAI contains comments, entities or mixed content; insertion is read-only");
        const int close=p; p+=2;
        Require(bytes.mid(p,qname.size())==qname,"DAI closing token mismatch"); p+=qname.size();
        while(p<bytes.size() && p-start<=16384 && Space(bytes[p])) { checkpoint(task); ++p; }
        Require(p<bytes.size() && p-start<=16384 && bytes[p]=='>',"DAI closing token mismatch");
        patch.begin=patch.end=close; patch.replacement=value;
    }
    return patch;
}
QByteArray ApplySourcePatches(const SourceIndex& source,const QByteArray& sha,std::vector<SourcePatch> patches,TaskControl* task)
{
    Require(QCryptographicHash::hash(source.bytes(),QCryptographicHash::Sha256).toHex()==sha,"Source fingerprint mismatch");
    Require(!patches.empty() && patches.size()<=2,"A transaction requires one or two Val patches");
    std::sort(patches.begin(),patches.end(),[](const auto& a,const auto& b) { return a.begin<b.begin; });
    int previous=-1;
    for (const auto& p:patches) {
        checkpoint(task);
        Require(p.begin>=0 && p.end>=p.begin && p.end<=source.bytes().size() && p.begin>previous,"Overlapping or invalid patches");
        Require(source.bytes().mid(p.begin,p.end-p.begin)==p.expected,"Expected source bytes mismatch"); previous=p.end;
    }
    auto out=source.bytes();
    for (auto it=patches.rbegin();it!=patches.rend();++it) { checkpoint(task); out.replace(it->begin,it->end-it->begin,it->replacement); }
    return out;
}
}
