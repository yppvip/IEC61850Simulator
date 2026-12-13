#include "ModelReadTerminology.hpp"
#include "../../SclObjectEvidence.hpp"

#include <QCoreApplication>
#include <QFileInfo>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QRegularExpression>
#include <QStringList>
#include <QUuid>
#include <QVariant>

namespace iec61850sim {

bool IsModelReadSpecificName(const QString& item, const QString& name)
{
    const auto objectCode = item.section('$', 2, 2);
    const auto component = item.section('$', -1);
    static const QRegularExpression acronym(QStringLiteral("^[A-Z][A-Z0-9]{1,7}$"));
    const auto title = name.trimmed();
    return !title.isEmpty() && title.compare(objectCode, Qt::CaseInsensitive) != 0
        && title.compare(component, Qt::CaseInsensitive) != 0 && !acronym.match(title).hasMatch();
}

ModelReadName SelectModelReadName(const QString& item, const QString& attribute, const QString& object,
    const QString& online, const ModelReadTerm& standard)
{
    static const QRegularExpression han(QStringLiteral("[\\p{Han}]"));
    if (IsModelReadSpecificName(item, attribute))
        return {attribute, ModelReadNameSource::Attribute};
    if (IsModelReadSpecificName(item, object) && han.match(object).hasMatch())
        return {object, ModelReadNameSource::Object};
    if (IsModelReadSpecificName(item, online))
        return {online, ModelReadNameSource::Online};
    if (IsModelReadSpecificName(item, object))
        return {object, ModelReadNameSource::Object};
    if (!standard.name.isEmpty())
        return {standard.name, ModelReadNameSource::Standard};
    return {};
}

ModelReadTerminology::ModelReadTerminology(const QString& path)
{
    const auto database = path.isEmpty()
        ? QCoreApplication::applicationDirPath() + QStringLiteral("/modelread/Terminology.sqlite") : path;
    if (!QFileInfo::exists(database) || !QSqlDatabase::isDriverAvailable("QSQLITE"))
        return;
    m_connection = QUuid::createUuid().toString();
    auto db = QSqlDatabase::addDatabase("QSQLITE", m_connection);
    db.setConnectOptions("QSQLITE_OPEN_READONLY");
    db.setDatabaseName(database);
    if (!db.open())
        return;
    QSqlQuery query(db);
    if (!query.exec("PRAGMA user_version") || !query.next() || query.value(0).toInt() != 1)
        return;
    if (!query.exec("SELECT name,value FROM metadata WHERE name IN ('standard_id','edition','data_version')"))
        return;
    QHash<QString, QString> metadata;
    while (query.next())
        metadata.insert(query.value(0).toString(), query.value(1).toString());
    if (!metadata.value("standard_id").isEmpty() && !metadata.value("edition").isEmpty()
        && !metadata.value("data_version").isEmpty())
        m_standard = metadata.value("standard_id") + QStringLiteral("—") + metadata.value("edition");
}

ModelReadTerminology::~ModelReadTerminology()
{
    if (!m_connection.isEmpty())
        QSqlDatabase::removeDatabase(m_connection);
}

ModelReadTerm ModelReadTerminology::Lookup(const ModelReadTermKey& key)
{
    if (m_standard.isEmpty() || key.code.isEmpty())
        return {};
    const QStringList parts{key.kind, key.code, key.nameSpace, key.ln, key.object, key.attribute, key.fc, key.cdc};
    QString cacheKey;
    for (const auto& part : parts)
        cacheKey += QString::number(part.size()) + ':' + part;
    const auto cached = m_cache.constFind(cacheKey);
    if (cached != m_cache.cend())
        return *cached;
    QSqlQuery query(QSqlDatabase::database(m_connection, false));
    ModelReadTerm result;
    if (query.prepare("SELECT t.name_zh,l.section,l.print_page,l.pdf_page,l.applicability FROM term t "
            "JOIN term_location x ON x.term=t.id JOIN location l ON l.reference=x.reference "
            "WHERE t.kind=? AND t.code=? AND t.namespace=? AND t.ln=? AND t.do_name=? AND t.da=? AND t.fc=? AND t.cdc=? "
            "AND t.review='verified' ORDER BY l.pdf_page,l.section")) {
        for (const auto& part : parts)
            query.addBindValue(part.isNull() ? QStringLiteral("") : part);
        if (query.exec()) {
            QStringList sources;
            while (sources.size() < 16 && query.next()) {
                result.name = query.value(0).toString();
                auto source = QStringLiteral("%1 %2 · p.%3 / PDF %4").arg(m_standard,
                    query.value(1).toString(), query.value(2).toString(), query.value(3).toString());
                const auto scope = query.value(4).toString();
                if (!scope.isEmpty())
                    source += QStringLiteral(" · ") + scope;
                sources.append(source);
            }
            result.evidence = sources.join('\n');
        }
    }
    if (m_cache.size() < 4096)
        m_cache.insert(cacheKey, result);
    return result;
}

ModelReadTerm ModelReadTerminology::LogicalNodeName(const QString& instance, const QString& declaredClass)
{
    const auto instanceOf = [&](const QString& code) {
        if (!declaredClass.isEmpty())
            return declaredClass == code;
        if (!instance.startsWith(code) || instance.size() <= code.size())
            return false;
        for (qsizetype i = code.size(); i < instance.size(); ++i)
            if (instance[i] < u'0' || instance[i] > u'9')
                return false;
        return true;
    };
    if (declaredClass == "LLN0" || (declaredClass.isEmpty() && instance == "LLN0"))
        return Lookup({"ln", "LLN0"});
    if (instanceOf(QStringLiteral("TCTR")))
        return {QStringLiteral("电流互感器"), QStringLiteral("IEC 61850-7-4:2010 §5.15.4 (TCTR)")};
    if (instanceOf(QStringLiteral("TVTR")))
        return {QStringLiteral("电压互感器"), QStringLiteral("IEC 61850-7-4:2010 §5.15.20 (TVTR)")};
    return {};
}

ModelReadTerm ModelReadTerminology::BusinessName(const QString& item, const SclObjectEvidence* object)
{
    // LLN0 is a complete standard identifier. Other LN classes and CDCs require exact SCL evidence.
    if (item == "LLN0")
        return Lookup({"ln", item});
    const auto objectCode = item.section('$', 2, 2);
    if (!object || !object->document || object->logicalNode == Scl::NoNode || object->cdc.isEmpty()
        || object->objectCdcs.size() > 1 || item.contains("[]"))
        return {{}, {}, HasScopedObject(objectCode)};
    const auto ln = object->document->attribute(object->logicalNode, QStringLiteral("lnClass"));
    const auto objectTerm = Lookup({"do", item.section('$', 2, 2), {}, ln, {}, {}, {}, object->cdc});
    const auto attribute = item.count('$') == 3 ? item.section('$', 3, 3) : QString{};
    auto attributeTerm = Lookup({"da", attribute, {}, {}, {}, {}, object->fc, object->cdc});
    if (attributeTerm.name.isEmpty() && !objectTerm.name.isEmpty() && objectCode == "Mod"
        && object->cdc == "INC" && object->fc == "ST" && object->attributePath == attribute
        && object->basicTypeEvidence.location.line > 0) {
        // The annex supplies the DO title. Only a resolved leaf with matching SCL type supplies the suffix.
        if (attribute == "stVal" && object->basicType == "Enum")
            attributeTerm.name = QStringLiteral("状态值");
        else if (attribute == "q" && object->basicType == "Quality")
            attributeTerm.name = QStringLiteral("品质");
        else if (attribute == "t" && object->basicType == "Timestamp")
            attributeTerm.name = QStringLiteral("时间戳");
        if (!attributeTerm.name.isEmpty())
            attributeTerm.evidence = QStringLiteral("SCL p.%1 · %2 · %3")
                .arg(object->basicTypeEvidence.location.line).arg(attribute, object->basicType);
    }
    if (objectTerm.name.isEmpty())
        return attributeTerm.name.isEmpty() ? ModelReadTerm{{}, {}, HasScopedObject(objectCode)} : attributeTerm;
    if (attributeTerm.name.isEmpty())
        return objectTerm;
    return {objectTerm.name + QStringLiteral(" · ") + attributeTerm.name,
        objectTerm.evidence + '\n' + attributeTerm.evidence};
}

bool ModelReadTerminology::HasScopedObject(const QString& code)
{
    if (m_standard.isEmpty() || code.isEmpty())
        return false;
    const auto found = m_scopedObjects.constFind(code);
    if (found != m_scopedObjects.cend())
        return *found;
    QSqlQuery query(QSqlDatabase::database(m_connection, false));
    query.prepare("SELECT 1 FROM term WHERE kind='do' AND code=? AND review='verified' LIMIT 1");
    query.addBindValue(code);
    const bool exists = query.exec() && query.next();
    if (m_scopedObjects.size() < 4096)
        m_scopedObjects.insert(code, exists);
    return exists;
}

} // namespace iec61850sim
