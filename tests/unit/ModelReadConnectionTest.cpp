#include "modelread/ModelReadConnectionService.hpp"
#include "modelread/ModelReadDiscovery.hpp"
#include "iec61850_dynamic_model.h"
#include "iec61850_server.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTest>
#include <QTextStream>
#include <cstring>

using namespace iec61850sim;
using State = ModelReadConnectState;

namespace {
ModelReadEndpoint LocalPeer(quint16 port)
{
    for (const auto& adapter : ModelReadConnectionService::Interfaces()) {
        if (adapter.ipv4 == "127.0.0.1")
            return {adapter.index, adapter.ipv4, adapter.ipv4, port, 300};
    }
    return {};
}

struct SyntheticIed {
    IedModel* model = IedModel_create("P1LAB");
    IedServer server = nullptr;
    std::atomic_int changes{0};
    explicit SyntheticIed(bool rich = false, bool paged = false)
    {
        auto* device = LogicalDevice_create("LD0", model);
        auto* root = LogicalNode_create("LLN0", device);
        if (rich) {
            auto* node = LogicalNode_create("GGIO1", device);
            auto* signal = DataObject_create("Ind1", reinterpret_cast<ModelNode*>(node), 0);
            DataAttribute_create("state", reinterpret_cast<ModelNode*>(signal), IEC61850_BOOLEAN, IEC61850_FC_ST, 0, 0, 0);
            DataAttribute_create("state", reinterpret_cast<ModelNode*>(signal), IEC61850_INT32, IEC61850_FC_MX, 0, 0, 0);
            auto* array = DataObject_create("Measurements", reinterpret_cast<ModelNode*>(node), 0);
            DataAttribute_create("points", reinterpret_cast<ModelNode*>(array), IEC61850_INT32, IEC61850_FC_MX, 0, 3, 0);
            auto* events = DataSet_create("Events", root);
            DataSetEntry_create(events, "GGIO1$ST$Ind1$state", -1, nullptr);
            DataSetEntry_create(events, "GGIO1$ST$Ind1$state", -1, nullptr);
            DataSetEntry_create(events, "GGIO1$MX$Measurements$points", 1, nullptr);
            auto* denied = DataSet_create("Denied", root);
            DataSetEntry_create(denied, "GGIO1$MX$Ind1$state", -1, nullptr);
            ReportControlBlock_create("Events01", root, "P2_RPT", false, "Events", 1, 0, 0, 0, 0);
            ReportControlBlock_create("Buffer01", root, "P2_BRP", true, "Events", 1, 0, 0, 0, 0);
            GSEControlBlock_create("EventsGo", root, "P2_GO", "Events", 1, false, 20, 1000);
            SVControlBlock_create("Samples", root, "P2_SV", "Events", 1, 0, 80, 0, false);
        }
        if (paged) {
            for (int ln = 0; ln < 36; ++ln) {
                auto* node = LogicalNode_create(qPrintable(QString("GGIO%1").arg(ln + 2)), device);
                for (int i = 0; i < 45; ++i) {
                    auto* object = DataObject_create(qPrintable(QString("IndicationLongName%1").arg(i)),
                        reinterpret_cast<ModelNode*>(node), 0);
                    DataAttribute_create("BooleanStatus", reinterpret_cast<ModelNode*>(object),
                        IEC61850_BOOLEAN, IEC61850_FC_ST, 0, 0, 0);
                }
            }
        }
        server = IedServer_create(model);
        IedServer_setLocalIpAddress(server, "127.0.0.1");
        IedServer_setDataSetAccessHandler(server, [](void* context, ClientConnection,
                IedServer_DataSetOperation operation, const char* reference) {
            if (operation == DATASET_WRITE || operation == DATASET_CREATE || operation == DATASET_DELETE)
                ++*static_cast<std::atomic_int*>(context);
            return operation != DATASET_GET_DIRECTORY || !reference || !std::strstr(reference, "Denied");
        }, &changes);
        IedServer_setControlBlockAccessHandler(server, [](void* context, ClientConnection, ACSIClass,
                LogicalDevice*, LogicalNode*, const char*, const char*, IedServer_ControlBlockAccessType access) {
            if (access == IEC61850_CB_ACCESS_TYPE_WRITE)
                ++*static_cast<std::atomic_int*>(context);
            return true;
        }, &changes);
    }
    ~SyntheticIed()
    {
        IedServer_stop(server);
        IedServer_destroy(server);
        IedModel_destroy(model);
    }
};

int AuthorizedLabCheck(const QStringList& args)
{
    QTextStream output(stdout);
    const bool full = args.value(1) == "--authorized-lab-full";
    const bool read = full || args.value(1) == "--authorized-lab-read";
    if (args.size() != (read ? 6 : 5)) {
        output << "Usage: --authorized-lab-check SOURCE_IPV4 TARGET_IPV4 PORT\n"
               << "       --authorized-lab-read SOURCE_IPV4 TARGET_IPV4 PORT REPORT_JSON\n"
               << "       --authorized-lab-full SOURCE_IPV4 TARGET_IPV4 PORT REPORT_JSON\n";
        return 2;
    }
    ModelReadEndpoint endpoint;
    for (const auto& adapter : ModelReadConnectionService::Interfaces()) {
        if (adapter.ipv4 != args[2])
            continue;
        if (endpoint.interfaceIndex != 0) {
            output << "Source IPv4 is present on multiple interfaces.\n";
            return 2;
        }
        endpoint = {adapter.index, adapter.ipv4, args[3], args[4].toInt(), 2500};
    }
    ModelReadConnectionService service;
    QObject::connect(&service, &ModelReadConnectionService::Changed, &service, [&] {
        if (service.Active())
            return;
        const auto result = service.Current();
        output << "source=" << result.endpoint.source << " interface=" << result.endpoint.interfaceIndex
               << " target=" << result.endpoint.target << ':' << result.endpoint.port
               << " UTC=" << result.finishedUtc.toString(Qt::ISODateWithMs)
               << " tcp_ms=" << result.tcpMs << " mms_ms=" << result.mmsMs
               << " state=" << int(result.state) << " diagnostic=" << result.errorCode << '\n';
        if (result.model) {
            output << "model_status=" << OnlineStatusKey(result.model->status)
                   << " requests=" << result.model->requests << " pages=" << result.model->pages << '\n';
            for (int i = 0; i < int(OnlineCategory::Count); ++i) {
                const auto& category = result.model->categories[i];
                output << OnlineCategoryKey(OnlineCategory(i)) << ": status=" << OnlineStatusKey(category.status)
                       << " records=" << category.records.size() << " issues=" << category.issues.size() << '\n';
            }
            if (full) {
                const auto& p = result.progress;
                output << "batches=" << p.batches << " planned=" << p.settingsPlanned << " attempted="
                       << p.settingsProcessed << " succeeded=" << p.settingsSucceeded << " stop="
                       << ReadStopKey(result.model->stop) << '\n';
            }
            const auto error = full ? service.ExportCollectionReport(result, args[5]) : service.ExportReadingReport(result, args[5]);
            if (!error.isEmpty()) {
                output << "export_error=" << error << '\n';
                output.flush();
                QCoreApplication::exit(3);
                return;
            }
        }
        output.flush();
        QCoreApplication::exit(result.state == State::ConnectedAndClosed ? 0 : 1);
    });
    if (!(full ? service.ReadFull(endpoint) : read ? service.ReadModel(endpoint) : service.Start(endpoint))) {
        output << "Invalid source or exact endpoint. No network request started.\n";
        return 2;
    }
    return QCoreApplication::exec();
}
} // namespace

class ModelReadConnectionTest final : public QObject {
    Q_OBJECT
private slots:
    void InvalidTarget()
    {
        auto endpoint = LocalPeer(102);
        QVERIFY(ModelReadConnectionService::Valid(endpoint));
        ModelReadConnectionService service;
        for (const auto* target : {"localhost", "127.0.0.1/24", "127.1", "255.255.255.255", "239.0.0.1"}) {
            endpoint.target = target;
            QVERIFY(!service.Start(endpoint));
        }
        endpoint.target = "127.0.0.1";
        endpoint.interfaceIndex = 99999;
        QVERIFY(service.Start(endpoint));
        QTRY_VERIFY_WITH_TIMEOUT(!service.Active(), 2000);
        QCOMPARE(service.Current().state, State::InvalidRoute);
        QCOMPARE(service.Current().tcpMs, -1);
    }

    void TcpRefusal()
    {
        QTcpServer reservation;
        QVERIFY(reservation.listen(QHostAddress::LocalHost));
        auto endpoint = LocalPeer(reservation.serverPort());
        endpoint.timeoutMs = 2500; // Windows may report a loopback refusal after retrying the SYN.
        reservation.close();
        ModelReadConnectionService service;
        QVERIFY(service.Start(endpoint));
        QTRY_VERIFY_WITH_TIMEOUT(!service.Active(), 3500);
        QCOMPARE(service.Current().state, State::TcpRefused);
        QCOMPARE(service.Current().mmsMs, -1);
    }

    void SilentTcpPeer()
    {
        QTcpServer peer;
        QVERIFY(peer.listen(QHostAddress::LocalHost));
        ModelReadConnectionService service;
        QVERIFY(service.Start(LocalPeer(peer.serverPort())));
        QTRY_VERIFY_WITH_TIMEOUT(!service.Active(), 2000);
        QCOMPARE(service.Current().state, State::MmsTimeout);
        QVERIFY(service.Current().tcpMs >= 0);
        QVERIFY(service.Current().mmsMs >= 300);
    }

    void ClosedTcpPeer()
    {
        QTcpServer peer;
        QVERIFY(peer.listen(QHostAddress::LocalHost));
        connect(&peer, &QTcpServer::newConnection, &peer, [&] {
            auto* socket = peer.nextPendingConnection();
            socket->abort();
            socket->deleteLater();
        });
        ModelReadConnectionService service;
        QVERIFY(service.Start(LocalPeer(peer.serverPort())));
        QTRY_VERIFY_WITH_TIMEOUT(!service.Active(), 2000);
        QCOMPARE(service.Current().state, State::MmsFailed);
        QVERIFY(service.Current().tcpMs >= 0);
    }

    void CancelAndDestroy()
    {
        QTcpServer peer;
        QVERIFY(peer.listen(QHostAddress::LocalHost));
        auto endpoint = LocalPeer(peer.serverPort());
        endpoint.timeoutMs = 60000;
        auto service = std::make_unique<ModelReadConnectionService>();
        QVERIFY(service->Start(endpoint));
        QTRY_COMPARE_WITH_TIMEOUT(service->Current().state, State::TestingMms, 1500);
        QVERIFY(!service->Start(endpoint));
        service->Cancel();
        QTRY_VERIFY_WITH_TIMEOUT(!service->Active(), 1500);
        QCOMPARE(service->Current().state, State::Canceled);
        QVERIFY(service->Start(endpoint));
        QTRY_COMPARE_WITH_TIMEOUT(service->Current().state, State::TestingMms, 1500);
        QElapsedTimer clock;
        clock.start();
        service.reset();
        QVERIFY(clock.elapsed() < 1500);
    }

    void AssociateAndClose()
    {
        QTcpServer reservation;
        QVERIFY(reservation.listen(QHostAddress::LocalHost));
        const auto endpoint = LocalPeer(reservation.serverPort());
        reservation.close();
        SyntheticIed peer;
        IedServer_start(peer.server, endpoint.port);
        QVERIFY(IedServer_isRunning(peer.server));
        ModelReadConnectionService service;
        QVERIFY(service.Start(endpoint));
        QTRY_VERIFY_WITH_TIMEOUT(!service.Active(), 2000);
        QCOMPARE(service.Current().state, State::ConnectedAndClosed);
        QVERIFY(service.Current().tcpMs >= 0);
        QVERIFY(service.Current().mmsMs >= 0);
        QVERIFY(service.Current().finishedUtc.isValid());
        QTRY_COMPARE_WITH_TIMEOUT(IedServer_getNumberOfOpenConnections(peer.server), 0, 1500);
    }

    void ReadModelAndExport()
    {
        QTcpServer reservation;
        QVERIFY(reservation.listen(QHostAddress::LocalHost));
        auto endpoint = LocalPeer(reservation.serverPort());
        endpoint.timeoutMs = 1000;
        reservation.close();
        SyntheticIed peer(true);
        IedServer_start(peer.server, endpoint.port);
        QVERIFY(IedServer_isRunning(peer.server));
        ModelReadConnectionService service;
        QVector<ModelReadPhase> phases;
        ModelReadProgress previous;
        QUuid progressSession;
        connect(&service, &ModelReadConnectionService::Changed, this, [&] {
            if (!service.Active())
                return;
            const auto& state = service.Current();
            if (progressSession.isNull())
                progressSession = state.id;
            QCOMPARE(state.id, progressSession);
            const auto& progress = state.progress;
            QVERIFY(progress.pagesReceived >= previous.pagesReceived);
            QVERIFY(progress.requests >= previous.requests);
            QVERIFY(progress.modelRecords >= previous.modelRecords);
            if (phases.isEmpty() || phases.back() != progress.phase)
                phases.append(progress.phase);
            previous = progress;
        });
        QVERIFY(service.ReadModel(endpoint));
        QTRY_VERIFY_WITH_TIMEOUT(!service.Active(), 6000);
        const auto& evidence = service.Current();
        QVERIFY(evidence.model);
        const auto& result = *evidence.model;
        const auto& model = result.categories[int(OnlineCategory::Model)];
        QCOMPARE(phases, (QVector<ModelReadPhase>{ModelReadPhase::Association, ModelReadPhase::Directory,
            ModelReadPhase::Types, ModelReadPhase::Closing}));
        QCOMPARE(evidence.progress.requests, result.requests);
        QCOMPARE(evidence.progress.pagesReceived, result.pages);
        QCOMPARE(evidence.progress.modelRecords, model.records.size());
        QVERIFY(evidence.progress.typesPlanned > 0);
        QCOMPARE(evidence.progress.typesProcessed, evidence.progress.typesPlanned);
        const auto type = [&](const QString& item) {
            for (const auto& row : model.records)
                if (row.item == item)
                    return row.type;
            return QString();
        };
        QCOMPARE(type("GGIO1$ST$Ind1$state"), QString("BOOLEAN"));
        QCOMPARE(type("GGIO1$MX$Ind1$state"), QString("INTEGER"));
        QCOMPARE(type("GGIO1$MX$Measurements$points"), QString("ARRAY"));
        QCOMPARE(type("GGIO1$MX$Measurements$points[]"), QString("INTEGER"));

        const auto& sets = result.categories[int(OnlineCategory::DataSets)];
        QVector<OnlineRecord> members;
        bool denied = false;
        for (const auto& row : sets.records) {
            if (row.memberOrdinal > 0)
                members.append(row);
            if (row.item == "LLN0$Denied")
                denied = row.status == OnlineStatus::Denied;
        }
        QVERIFY(denied);
        QCOMPARE(members.size(), 3);
        QCOMPARE(members[0].memberOrdinal, 1);
        QCOMPARE(members[1].memberOrdinal, 2);
        QCOMPARE(members[0].memberItem, members[1].memberItem);
        QCOMPARE(members[2].arrayIndex, 1);
        QCOMPARE(members[2].fc, QString("MX"));
        const auto controlField = [&](OnlineCategory category, const QString& fc, const QString& name) {
            for (const auto& row : result.categories[int(category)].records)
                if (row.fc == fc)
                    for (const auto& field : row.fields)
                        if (field.name == name && field.status == OnlineStatus::Available)
                            return field.value;
            return QString();
        };
        QCOMPARE(controlField(OnlineCategory::Reports, "RP", "RptID"), QString("P2_RPT"));
        QCOMPARE(controlField(OnlineCategory::Reports, "BR", "RptID"), QString("P2_BRP"));
        QCOMPARE(controlField(OnlineCategory::Goose, "GO", "GoID"), QString("P2_GO"));
        QCOMPARE(controlField(OnlineCategory::Sv, "MS", "MsvID"), QString("P2_SV"));
        QCOMPARE(peer.changes.load(), 0);
        QTRY_COMPARE_WITH_TIMEOUT(IedServer_getNumberOfOpenConnections(peer.server), 0, 1500);
        QTemporaryDir temporary;
        QVERIFY(temporary.isValid());
        const auto report = temporary.filePath("read.json");
        QCOMPARE(service.ExportReadingReport(evidence, report), QString());
        QCOMPARE(service.ExportReadingReport(evidence, report), QString("destination-exists"));
        QFile file(report);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const auto json = QJsonDocument::fromJson(file.readAll()).object();
        QCOMPARE(json["schemaVersion"].toInt(), 1);
        QCOMPARE(json["source"].toString(), QString("MMS_ONLINE_READ_ONLY"));
        QCOMPARE(json["categories"].toObject()["dataSets"].toObject()["status"].toString(), QString("partial"));
    }

    void SettingSnapshotOnce()
    {
        QTcpServer reservation;
        QVERIFY(reservation.listen(QHostAddress::LocalHost));
        auto endpoint = LocalPeer(reservation.serverPort());
        endpoint.timeoutMs = 1000;
        reservation.close();
        auto model = std::unique_ptr<IedModel, decltype(&IedModel_destroy)>(IedModel_create("P2SET"), IedModel_destroy);
        auto* device = LogicalDevice_create("LD0", model.get());
        auto* root = LogicalNode_create("LLN0", device);
        SettingGroupControlBlock_create(root, 1, 2);
        auto* node = LogicalNode_create("GGIO1", device);
        const auto asNode = [](auto* pointer) { return reinterpret_cast<ModelNode*>(pointer); };
        const auto attr = [&](const char* name, ModelNode* parent, DataAttributeType type, FunctionalConstraint fc, int count = 0) {
            return DataAttribute_create(name, parent, type, fc, 0, count, 0);
        };
        auto* pickup = DataObject_create("Pickup", asNode(node), 0);
        auto* magnitude = attr("setMag", asNode(pickup), IEC61850_CONSTRUCTED, IEC61850_FC_SG);
        auto* setting = attr("f", asNode(magnitude), IEC61850_FLOAT32, IEC61850_FC_SG);
        auto* bound = attr("maxVal", asNode(pickup), IEC61850_CONSTRUCTED, IEC61850_FC_CF);
        auto* upper = attr("f", asNode(bound), IEC61850_FLOAT32, IEC61850_FC_CF);
        auto* units = attr("units", asNode(pickup), IEC61850_CONSTRUCTED, IEC61850_FC_CF);
        auto* unit = attr("SIUnit", asNode(units), IEC61850_ENUMERATED, IEC61850_FC_CF);
        auto* multiplier = attr("multiplier", asNode(units), IEC61850_ENUMERATED, IEC61850_FC_CF);
        auto* desc = attr("d", asNode(pickup), IEC61850_VISIBLE_STRING_255, IEC61850_FC_DC);
        auto* precision = DataObject_create("Precision", asNode(node), 0);
        auto* base = attr("setVal", asNode(precision), IEC61850_INT64, IEC61850_FC_SG);
        attr("setVal", asNode(precision), IEC61850_INT64, IEC61850_FC_SE);
        attr("minVal", asNode(precision), IEC61850_INT64, IEC61850_FC_CF);
        attr("minVal", asNode(precision), IEC61850_INT64, IEC61850_FC_SP);
        auto* array = DataObject_create("Points", asNode(node), 0);
        attr("setVal", asNode(array), IEC61850_INT32, IEC61850_FC_SP, 3);
        auto* denied = DataObject_create("Denied", asNode(node), 0);
        attr("setVal", asNode(denied), IEC61850_BOOLEAN, IEC61850_FC_SP);
        auto* boolean = DataObject_create("Enable", asNode(node), 0);
        attr("setVal", asNode(boolean), IEC61850_BOOLEAN, IEC61850_FC_SP);
        struct Counts {
            std::atomic_int value{0}, description{0}, config{0}, edit{0};
            std::atomic_bool slowPickup{false};
        } counts;
        auto server = std::unique_ptr<sIedServer, decltype(&IedServer_destroy)>(IedServer_create(model.get()), IedServer_destroy);
        IedServer_setLocalIpAddress(server.get(), "127.0.0.1");
        IedServer_setReadAccessHandler(server.get(), [](LogicalDevice*, LogicalNode*, DataObject* object,
            FunctionalConstraint fc, ClientConnection, void* data) {
            auto& c = *static_cast<Counts*>(data);
            if (fc == IEC61850_FC_SE)
                ++c.edit;
            if (object && QByteArray(object->name) == "Pickup") {
                c.value += fc == IEC61850_FC_SG;
                c.description += fc == IEC61850_FC_DC;
                c.config += fc == IEC61850_FC_CF;
                if (fc == IEC61850_FC_SG && c.slowPickup.load())
                    QThread::msleep(300);
            }
            return object && QByteArray(object->name) == "Denied" ? DATA_ACCESS_ERROR_OBJECT_ACCESS_DENIED
                : DATA_ACCESS_ERROR_SUCCESS;
        }, &counts);
        IedServer_updateFloatAttributeValue(server.get(), setting, 0.125000119f);
        IedServer_updateFloatAttributeValue(server.get(), upper, 0.0f);
        IedServer_updateInt32AttributeValue(server.get(), unit, 5);
        IedServer_updateInt32AttributeValue(server.get(), multiplier, 0);
        IedServer_updateInt64AttributeValue(server.get(), base, 9007199254740993LL);
        char caption[] = "Online pickup";
        IedServer_updateVisibleStringAttributeValue(server.get(), desc, caption);
        IedServer_start(server.get(), endpoint.port);
        QVERIFY(IedServer_isRunning(server.get()));
        ModelReadConnectionService service;
        bool planned = false;
        connect(&service, &ModelReadConnectionService::Changed, this, [&] {
            const auto& progress = service.Current().progress;
            if (service.Active() && progress.phase == ModelReadPhase::Settings) {
                QVERIFY(progress.settingsPlanned > 0);
                planned = true;
            }
        });
        QVERIFY(service.ReadModel(endpoint));
        QTRY_VERIFY_WITH_TIMEOUT(!service.Active(), 6000);
        QVERIFY(planned && service.Current().model);
        const auto result = service.Current().model;
        const auto& settings = result->settings;
        QCOMPARE(settings.status, OnlineStatus::Partial);
        QCOMPARE(settings.rows.size(), 5);
        QCOMPARE(counts.value.load(), 1);
        QCOMPARE(counts.description.load(), 1);
        QCOMPARE(counts.config.load(), 3);
        QCOMPARE(counts.edit.load(), 0);
        QSet<QString> references;
        for (const auto& sample : settings.samples) {
            QVERIFY(sample.observedUtc.isValid());
            QVERIFY(!references.contains(sample.domain + '/' + sample.item));
            references.insert(sample.domain + '/' + sample.item);
        }
        QCOMPARE(service.Current().progress.settingsProcessed, settings.samples.size());
        QCOMPARE(service.Current().progress.settingsDenied, 1);
        const auto row = [&](const QString& item) {
            return std::find_if(settings.rows.cbegin(), settings.rows.cend(), [&](const OnlineSetting& candidate) {
                return settings.samples[candidate.value].item == item;
            });
        };
        const auto measured = row("GGIO1$SG$Pickup$setMag$f");
        QVERIFY(measured != settings.rows.cend());
        QCOMPARE(settings.samples[measured->value].fields.front().value, QString("0.125000119"));
        QCOMPARE(measured->lower, OnlineSetting::Missing);
        QCOMPARE(settings.samples[measured->upper].fields.front().value, QString("0"));
        QVERIFY(measured->activeGroup >= 0);
        const auto integral = row("GGIO1$SG$Precision$setVal");
        QVERIFY(integral != settings.rows.cend());
        QCOMPARE(settings.samples[integral->value].fields.front().value, QString("9007199254740993"));
        QCOMPARE(integral->activeGroup, measured->activeGroup);
        QCOMPARE(integral->lower, OnlineSetting::Ambiguous);
        QVERIFY(!references.contains("P2SETLD0/GGIO1$CF$Precision$minVal"));
        QVERIFY(!references.contains("P2SETLD0/GGIO1$SP$Precision$minVal"));
        const auto arrayRow = row("GGIO1$SP$Points$setVal");
        QVERIFY(arrayRow != settings.rows.cend());
        const auto& points = settings.samples[arrayRow->value];
        QCOMPARE(points.fields.size(), 3);
        QCOMPARE(points.fields[1].name, QString("[1]"));
        const auto switchRow = row("GGIO1$SP$Enable$setVal");
        QVERIFY(switchRow != settings.rows.cend());
        QCOMPARE(settings.samples[switchRow->value].fields.front().value, QString("false"));
        QTRY_COMPARE_WITH_TIMEOUT(IedServer_getNumberOfOpenConnections(server.get()), 0, 1500);

        auto limits = result->limits;
        limits.requests = result->requests - 2;
        QVERIFY(service.ReadModel(endpoint, limits));
        QTRY_VERIFY_WITH_TIMEOUT(!service.Active(), 6000);
        QVERIFY(service.Current().model);
        const auto& partial = *service.Current().model;
        QCOMPARE(partial.requests, limits.requests);
        QCOMPARE(partial.settings.status, OnlineStatus::Limited);
        QVERIFY(service.Current().progress.settingsProcessed < service.Current().progress.settingsPlanned);
        QVERIFY(std::any_of(partial.settings.samples.cbegin(), partial.settings.samples.cend(),
            [](const OnlineRecord& sample) { return sample.status == OnlineStatus::Unread && !sample.observedUtc.isValid(); }));

        counts.slowPickup.store(true);
        const auto cancel = connect(&service, &ModelReadConnectionService::Changed, this, [&] {
            if (service.Active() && service.Current().progress.phase == ModelReadPhase::Settings)
                service.Cancel();
        });
        QVERIFY(service.ReadModel(endpoint));
        QTRY_VERIFY_WITH_TIMEOUT(!service.Active(), 6000);
        disconnect(cancel);
        QCOMPARE(service.Current().state, State::Canceled);
        QVERIFY(service.Current().model);
        QCOMPARE(service.Current().model->settings.status, OnlineStatus::Canceled);
        QVERIFY(service.Current().progress.settingsProcessed < service.Current().progress.settingsPlanned);
        QTRY_COMPARE_WITH_TIMEOUT(IedServer_getNumberOfOpenConnections(server.get()), 0, 1500);
        IedServer_stop(server.get());
    }

    void BoundedDiscovery()
    {
        QTcpServer reservation;
        QVERIFY(reservation.listen(QHostAddress::LocalHost));
        auto endpoint = LocalPeer(reservation.serverPort());
        endpoint.timeoutMs = 5000;
        for (const auto& range : {qMakePair("127.0.0.1", "127.0.0.33"), qMakePair("127.0.0.2", "127.0.0.1"),
                 qMakePair("127.0.0.0", "127.0.0.2"), qMakePair("127.0.0.1", "128.0.0.1"),
                 qMakePair("127.1", ""), qMakePair("127.255.255.255", "")})
            QVERIFY(ModelReadDiscovery::Preview(endpoint, range.first, range.second).isEmpty());
        const auto cap = ModelReadDiscovery::Preview(endpoint, "127.0.0.1", "127.0.0.32");
        QCOMPARE(cap.size(), 32);
        QCOMPARE(cap.constLast().endpoint.target, "127.0.0.32");
        QCOMPARE(cap.constFirst().endpoint.timeoutMs, 2000);
        QVERIFY(!reservation.hasPendingConnections());

        ModelReadDiscovery discovery;
        const auto address = endpoint.target;
        QVERIFY(discovery.Start(endpoint, address, {}));
        QVERIFY(!discovery.Start(endpoint, address, {}));
        QTRY_VERIFY_WITH_TIMEOUT(reservation.hasPendingConnections(), 1500);
        discovery.Cancel();
        QTRY_VERIFY_WITH_TIMEOUT(!discovery.Active(), 1500);
        QVERIFY(discovery.Canceled());
        QVERIFY(!discovery.Results()[0].evidence.model);

        QVERIFY(discovery.Start(endpoint, address, {}));
        QTRY_VERIFY_WITH_TIMEOUT(!discovery.Active(), 3500);
        const auto tcpOnly = discovery.Results()[0].evidence;
        QVERIFY(tcpOnly.tcpMs >= 0);
        QVERIFY(tcpOnly.state != State::ConnectedAndClosed);
        QVERIFY(!tcpOnly.directoryConfirmed);
        reservation.close();

        SyntheticIed peer(true);
        IedServer_start(peer.server, endpoint.port);
        QVERIFY(IedServer_isRunning(peer.server));
        QVERIFY(discovery.Start(endpoint, address, {}));
        QTRY_VERIFY_WITH_TIMEOUT(!discovery.Active(), 3500);
        const auto confirmed = discovery.Results()[0].evidence;
        QCOMPARE(confirmed.state, State::ConnectedAndClosed);
        QVERIFY(confirmed.directoryConfirmed);
        QVERIFY(!confirmed.model);
        QCOMPARE(peer.changes.load(), 0);
        QTRY_COMPARE_WITH_TIMEOUT(IedServer_getNumberOfOpenConnections(peer.server), 0, 1500);
    }

    void CategoryCsvEvidence()
    {
        QTemporaryDir folder;
        QVERIFY(folder.isValid());
        ModelReadConnectionEvidence evidence;
        evidence.id = QUuid::createUuid();
        evidence.endpoint = LocalPeer(102);
        evidence.finishedUtc = QDateTime::currentDateTimeUtc();
        auto model = std::make_shared<ModelReadOnlineResult>();
        model->status = OnlineStatus::Partial;
        auto& reports = model->categories[int(OnlineCategory::Reports)];
        reports.status = OnlineStatus::Partial;
        OnlineRecord record{"LAB", "LLN0$BR$R", "control-block", "BR"};
        record.fields = {{"RptID", "VISIBLE_STRING", "  =test,\"report\""},
            {"ConfRev", "UNSIGNED", {}, OnlineStatus::Denied, 3}};
        reports.records.append(record);
        reports.issues.append({"LAB", "LLN0$BR$T", "control-type", OnlineStatus::Timeout, 2});
        evidence.model = model;
        const auto path = folder.filePath("reports.csv");
        QCOMPARE(ModelReadConnectionService::ExportCategoryCsv(evidence, OnlineCategory::Reports, path), QString());
        QCOMPARE(ModelReadConnectionService::ExportCategoryCsv(evidence, OnlineCategory::Reports, path), "destination-exists");
        QCOMPARE(ModelReadConnectionService::ExportCategoryCsv(evidence, OnlineCategory::Reports, folder.filePath("wrong.json")),
            "csv-extension-required");
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const auto bytes = file.readAll();
        QVERIFY(bytes.startsWith(QByteArray::fromHex("efbbbf")));
        QVERIFY(bytes.contains("\"'  =test,\"\"report\"\"\""));
        QVERIFY(bytes.contains("\"denied\""));
        QVERIFY(bytes.contains("\"timeout\""));
        const auto empty = folder.filePath("sv.csv");
        QCOMPARE(ModelReadConnectionService::ExportCategoryCsv(evidence, OnlineCategory::Sv, empty), QString());
        QFile sv(empty);
        QVERIFY(sv.open(QIODevice::ReadOnly));
        const auto scopeOnly = sv.readAll();
        QVERIFY(scopeOnly.contains("\"sv\",\"unread\",\"scope\""));
        QVERIFY(!scopeOnly.contains("LLN0"));
    }

    void EmptyAndPaginatedDirectories()
    {
        QTcpServer reservation;
        QVERIFY(reservation.listen(QHostAddress::LocalHost));
        auto endpoint = LocalPeer(reservation.serverPort());
        endpoint.timeoutMs = 1200;
        reservation.close();
        SyntheticIed peer(false, true);
        IedServer_start(peer.server, endpoint.port);
        QVERIFY(IedServer_isRunning(peer.server));
        ModelReadConnectionService service;
        QVERIFY(service.ReadModel(endpoint));
        QTRY_VERIFY_WITH_TIMEOUT(!service.Active(), 12000);
        QVERIFY(service.Current().model);
        const auto& result = *service.Current().model;
        QVERIFY(result.pages > 3);
        QCOMPARE(result.categories[int(OnlineCategory::DataSets)].status, OnlineStatus::Available);
        QVERIFY(result.categories[int(OnlineCategory::DataSets)].records.isEmpty());
        QVERIFY(result.categories[int(OnlineCategory::Model)].records.size() > 3200);

        OnlineReadLimits budget;
        budget.pages = 2;
        QVERIFY(service.ReadModel(endpoint, budget));
        QTRY_VERIFY_WITH_TIMEOUT(!service.Active(), 5000);
        QVERIFY(service.Current().model);
        QCOMPARE(service.Current().model->status, OnlineStatus::Limited);
        QVERIFY(service.Current().model->categories[int(OnlineCategory::Model)].records.size() > 1);
        QVERIFY(service.Current().model->categories[int(OnlineCategory::DataSets)].status != OnlineStatus::Available);
    }

    void CancelDuringRead()
    {
        QTcpServer reservation;
        QVERIFY(reservation.listen(QHostAddress::LocalHost));
        const auto endpoint = LocalPeer(reservation.serverPort());
        reservation.close();
        SyntheticIed peer(true, true);
        IedServer_start(peer.server, endpoint.port);
        QVERIFY(IedServer_isRunning(peer.server));
        ModelReadConnectionService service;
        connect(&service, &ModelReadConnectionService::Changed, &service, [&] {
            if (service.Current().state == State::ReadingModel)
                service.Cancel();
        });
        QVERIFY(service.ReadModel(endpoint));
        QTRY_VERIFY_WITH_TIMEOUT(!service.Active(), 5000);
        QCOMPARE(service.Current().state, State::Canceled);
        QVERIFY(service.LastRead().model);
        QCOMPARE(service.LastRead().model->status, OnlineStatus::Canceled);
        QTRY_COMPARE_WITH_TIMEOUT(IedServer_getNumberOfOpenConnections(peer.server), 0, 1500);
    }

    void DisconnectDuringRead()
    {
        QTcpServer reservation;
        QVERIFY(reservation.listen(QHostAddress::LocalHost));
        const auto endpoint = LocalPeer(reservation.serverPort());
        reservation.close();
        SyntheticIed peer(true, true);
        IedServer_start(peer.server, endpoint.port);
        QVERIFY(IedServer_isRunning(peer.server));
        ModelReadConnectionService service;
        connect(&service, &ModelReadConnectionService::Changed, &service, [&] {
            if (service.Current().state == State::ReadingModel && IedServer_isRunning(peer.server))
                IedServer_stop(peer.server);
        });
        QVERIFY(service.ReadModel(endpoint));
        QTRY_VERIFY_WITH_TIMEOUT(!service.Active(), 5000);
        QVERIFY(service.Current().model);
        QCOMPARE(service.Current().model->status, OnlineStatus::Disconnected);
    }

    void FullReadBeyondSingleAssociation()
    {
        QTcpServer reservation;
        QVERIFY(reservation.listen(QHostAddress::LocalHost));
        const auto endpoint = LocalPeer(reservation.serverPort());
        reservation.close();
        auto model = std::unique_ptr<IedModel, decltype(&IedModel_destroy)>(IedModel_create("TASK3"), IedModel_destroy);
        auto* device = LogicalDevice_create("LD0", model.get());
        for (int node = 1; node <= 24; ++node) {
            auto* ln = LogicalNode_create(qPrintable(QString("GGIO%1").arg(node)), device);
            for (int n = 0; n < 35; ++n) {
                auto* setting = DataObject_create(qPrintable(QString("Set%1").arg(n)),
                    reinterpret_cast<ModelNode*>(ln), 0);
                auto* parent = reinterpret_cast<ModelNode*>(setting);
                DataAttribute_create("setVal", parent, IEC61850_INT32, IEC61850_FC_SP, 0, 0, 0);
                DataAttribute_create("minVal", parent, IEC61850_INT32, IEC61850_FC_CF, 0, 0, 0);
                DataAttribute_create("maxVal", parent, IEC61850_INT32, IEC61850_FC_CF, 0, 0, 0);
            }
        }
        using Server = std::unique_ptr<std::remove_pointer_t<IedServer>, decltype(&IedServer_destroy)>;
        Server server(IedServer_create(model.get()), IedServer_destroy);
        IedServer_setLocalIpAddress(server.get(), "127.0.0.1");
        IedServer_start(server.get(), endpoint.port);
        QVERIFY(IedServer_isRunning(server.get()));
        ModelReadConnectionService service;
        std::shared_ptr<const ModelReadOnlineResult> first;
        connect(&service, &ModelReadConnectionService::Changed, &service, [&] {
            if (service.Active() && !first)
                first = service.LastRead().model;
        });
        QVERIFY(service.ReadFull(endpoint));
        const auto id = service.Current().id;
        QTRY_VERIFY_WITH_TIMEOUT(!service.Active(), 20000);
        const auto& result = service.LastRead();
        QCOMPARE(result.id, id);
        QVERIFY(result.model && first);
        QVERIFY(result.model != first);
        QVERIFY(result.model->requests > 2400);
        QCOMPARE(first->batches.size(), 1);
        QCOMPARE(first->batches.front().requests, 2400);
        QVERIFY(result.model->batches.size() >= 2);
        QCOMPARE(result.progress.settingsPlanned, 2520);
        QCOMPARE(result.progress.settingsProcessed, result.progress.settingsPlanned);
        QCOMPARE(result.progress.settingsSucceeded, result.progress.settingsPlanned);
        QCOMPARE(result.model->stop, ReadStop::None);
        QVERIFY(!service.CanContinue(endpoint));
        QSet<QPair<QString, QString>> keys;
        for (const auto& sample : result.model->settings.samples) {
            QVERIFY(!sample.association.isNull());
            keys.insert({sample.domain, sample.item});
        }
        QCOMPARE(keys.size(), result.progress.settingsPlanned);
        qInfo("task requests=%d batches=%lld fields=%d", result.model->requests,
            static_cast<long long>(result.model->batches.size()), result.progress.settingsProcessed);
        IedServer_stop(server.get());
    }

    void FullReadContinuesAfterCancelAndDisconnect()
    {
        QTcpServer reservation;
        QVERIFY(reservation.listen(QHostAddress::LocalHost));
        auto endpoint = LocalPeer(reservation.serverPort());
        endpoint.timeoutMs = 1000;
        reservation.close();
        auto model = std::unique_ptr<IedModel, decltype(&IedModel_destroy)>(IedModel_create("RESUME"), IedModel_destroy);
        auto* device = LogicalDevice_create("LD0", model.get());
        auto* group = SettingGroupControlBlock_create(LogicalNode_create("LLN0", device), 1, 2);
        auto* ln = LogicalNode_create("GGIO1", device);
        for (int i = 0; i < 44; ++i) {
            auto* object = DataObject_create(qPrintable(QString("Set%1").arg(i)), reinterpret_cast<ModelNode*>(ln), 0);
            auto* parent = reinterpret_cast<ModelNode*>(object);
            DataAttribute_create("setVal", parent, IEC61850_INT32, IEC61850_FC_SG, 0, 0, 0);
            DataAttribute_create("minVal", parent, IEC61850_INT32, IEC61850_FC_CF, 0, 0, 0);
        }
        auto server = std::unique_ptr<sIedServer, decltype(&IedServer_destroy)>(IedServer_create(model.get()), IedServer_destroy);
        IedServer_setLocalIpAddress(server.get(), "127.0.0.1");
        IedServer_setReadAccessHandler(server.get(), [](LogicalDevice*, LogicalNode*, DataObject* object,
            FunctionalConstraint fc, ClientConnection, void*) {
            return object && fc == IEC61850_FC_CF && QByteArray(object->name) == "Set0"
                ? DATA_ACCESS_ERROR_OBJECT_ACCESS_DENIED : DATA_ACCESS_ERROR_SUCCESS;
        }, nullptr);
        IedServer_start(server.get(), endpoint.port);
        QVERIFY(IedServer_isRunning(server.get()));
        ModelReadConnectionService service;
        enum Action { CancelFirst, DisconnectNext, Observe } action = CancelFirst;
        connect(&service, &ModelReadConnectionService::Changed, this, [&] {
            const auto& current = service.Current();
            if (action == CancelFirst && service.Active() && current.model && current.finishedUtc.isValid()) {
                action = Observe;
                service.Cancel();
            } else if (action == DisconnectNext && service.Active() && current.state == State::ReadingModel
                && current.progress.phase == ModelReadPhase::Settings && current.progress.batches > 1) {
                action = Observe;
                IedServer_stop(server.get());
            }
        });
        OnlineReadLimits limits;
        limits.requests = 28;
        QVERIFY(service.ReadFull(endpoint, "RESUMELD0", limits));
        const auto id = service.Current().id;
        QTRY_VERIFY_WITH_TIMEOUT(!service.Active(), 5500);
        QCOMPARE(service.Current().state, State::Canceled);
        QVERIFY(service.CanContinue(endpoint));
        const auto first = service.LastRead().model;
        QVERIFY(first);
        QCOMPARE(first->batches.size(), 1);
        QHash<QString, QUuid> attempted;
        for (const auto& sample : first->settings.samples) {
            if (sample.status != OnlineStatus::Unread)
                attempted.insert(sample.item, sample.association);
        }
        QVERIFY(!attempted.isEmpty());
        auto different = endpoint;
        ++different.port;
        QVERIFY(!service.ContinueRead(different));
        IedServer_changeActiveSettingGroup(server.get(), group, 2);
        action = DisconnectNext;
        QVERIFY(service.ContinueRead(endpoint));
        QTRY_VERIFY_WITH_TIMEOUT(!service.Active(), 5500);
        QVERIFY(service.LastRead().model);
        QVERIFY(!IedServer_isRunning(server.get()));
        const auto interrupted = service.LastRead().model->stop;
        QVERIFY(interrupted == ReadStop::Disconnected || interrupted == ReadStop::Timeout);
        QVERIFY(service.CanContinue(endpoint));
        IedServer_start(server.get(), endpoint.port);
        QVERIFY(IedServer_isRunning(server.get()));
        IedServer_changeActiveSettingGroup(server.get(), group, 2);
        QVERIFY(service.ContinueRead(endpoint));
        QTRY_VERIFY_WITH_TIMEOUT(!service.Active(), 5500);
        const auto& final = service.LastRead();
        QCOMPARE(final.id, id);
        QVERIFY(final.model);
        QCOMPARE(final.progress.settingsProcessed, final.progress.settingsPlanned);
        QCOMPARE(final.progress.settingsDenied, 1);
        QVERIFY(!service.CanContinue(endpoint));
        bool groupOne = false, groupTwo = false;
        for (const auto& sample : final.model->settings.samples) {
            if (attempted.contains(sample.item))
                QCOMPARE(sample.association, attempted.value(sample.item));
            groupOne |= sample.sampledGroup == 1;
            groupTwo |= sample.sampledGroup == 2;
        }
        QVERIFY(groupOne && groupTwo);
        IedServer_stop(server.get());
    }
};

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    const auto args = app.arguments();
    if (args.value(1) == "--authorized-lab-check" || args.value(1) == "--authorized-lab-read"
        || args.value(1) == "--authorized-lab-full")
        return AuthorizedLabCheck(args);
    ModelReadConnectionTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "ModelReadConnectionTest.moc"
