#pragma once

#include <QHash>
#include <QString>

namespace iec61850sim {

struct ModelReadTerm {
    QString name;
    QString evidence;
    bool contextRequired = false;
};

enum class ModelReadNameSource { None, Online, Attribute, Object, Standard };
struct ModelReadName {
    QString text;
    ModelReadNameSource source = ModelReadNameSource::None;
};
bool IsModelReadSpecificName(const QString& item, const QString& name);
ModelReadName SelectModelReadName(const QString& item, const QString& attribute, const QString& object,
    const QString& online, const ModelReadTerm& standard);

struct ModelReadTermKey {
    QString kind, code, nameSpace, ln, object, attribute, fc, cdc;
};

struct SclObjectEvidence;

// Construct and use on the background thread owning this connection.
class ModelReadTerminology {
public:
    explicit ModelReadTerminology(const QString& path = {});
    ~ModelReadTerminology();
    ModelReadTerminology(const ModelReadTerminology&) = delete;
    ModelReadTerminology& operator=(const ModelReadTerminology&) = delete;

    ModelReadTerm Lookup(const ModelReadTermKey& key);
    ModelReadTerm LogicalNodeName(const QString& instance, const QString& declaredClass);
    ModelReadTerm BusinessName(const QString& item, const SclObjectEvidence* object);

private:
    bool HasScopedObject(const QString& code);
    QString m_connection;
    QHash<QString, ModelReadTerm> m_cache;
    QHash<QString, bool> m_scopedObjects;
    QString m_standard;
};

} // namespace iec61850sim
