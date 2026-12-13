#include "MmsModelReader.hpp"
#include "../../core/modelread/ModelReadSettings.hpp"
#include <cmath>
#include <limits>

#include "mms_client_connection.h"
#include "mms_type_spec.h"

#include <QElapsedTimer>
#include <QCryptographicHash>
#include <QHash>
#include <QSet>
#include <QThread>
#include <algorithm>

namespace iec61850sim {
namespace {

using Category = OnlineCategory;
using Status = OnlineStatus;

QString TypeName(MmsType type)
{
    static const char* names[] = {"ARRAY", "STRUCTURE", "BOOLEAN", "BIT STRING", "INTEGER", "UNSIGNED",
        "FLOAT", "OCTET STRING", "VISIBLE STRING", "GENERALIZED TIME", "BINARY TIME", "BCD",
        "OBJECT IDENTIFIER", "MMS STRING", "UTC TIME", "DATA ACCESS ERROR"};
    const auto index = int(type);
    return index >= 0 && index < int(std::size(names)) ? QString::fromLatin1(names[index]) : QString();
}

Status ServiceStatus(MmsError error)
{
    switch (error) {
    case MMS_ERROR_NONE: return Status::Available;
    case MMS_ERROR_SERVICE_TIMEOUT: return Status::Timeout;
    case MMS_ERROR_CONNECTION_LOST: return Status::Disconnected;
    case MMS_ERROR_ACCESS_OBJECT_ACCESS_DENIED: return Status::Denied;
    case MMS_ERROR_ACCESS_OBJECT_ACCESS_UNSUPPORTED:
    case MMS_ERROR_DEFINITION_TYPE_UNSUPPORTED: return Status::Unsupported;
    case MMS_ERROR_ACCESS_OBJECT_NON_EXISTENT:
    case MMS_ERROR_DEFINITION_OBJECT_UNDEFINED: return Status::Missing;
    default: return Status::Unknown;
    }
}

Status DataStatus(MmsDataAccessError error)
{
    switch (error) {
    case DATA_ACCESS_ERROR_OBJECT_ACCESS_DENIED: return Status::Denied;
    case DATA_ACCESS_ERROR_OBJECT_ACCESS_UNSUPPORTED:
    case DATA_ACCESS_ERROR_TYPE_UNSUPPORTED: return Status::Unsupported;
    case DATA_ACCESS_ERROR_OBJECT_NONE_EXISTENT:
    case DATA_ACCESS_ERROR_OBJECT_UNDEFINED: return Status::Missing;
    default: return Status::Unknown;
    }
}

Category ControlCategory(const QString& fc)
{
    if (fc == "BR" || fc == "RP")
        return Category::Reports;
    if (fc == "GO" || fc == "GS")
        return Category::Goose;
    if (fc == "MS" || fc == "US")
        return Category::Sv;
    return Category::Model;
}

QString Fc(const QString& item)
{
    return item.section('$', 1, 1);
}

struct Pending {
    bool done = false;
    bool more = false;
    bool deletable = false;
    bool memberList = false;
    MmsError error = MMS_ERROR_NONE;
    LinkedList names = nullptr;
    MmsVariableSpecification* spec = nullptr;
    MmsValue* value = nullptr;

    void Reset()
    {
        if (names && memberList)
            LinkedList_destroyDeep(names, [](void* item) {
                MmsVariableAccessSpecification_destroy(static_cast<MmsVariableAccessSpecification*>(item));
            });
        else if (names)
            LinkedList_destroy(names);
        if (spec)
            MmsVariableSpecification_destroy(spec);
        if (value)
            MmsValue_delete(value);
        *this = {};
    }
};

void OnNames(uint32_t, void* context, MmsError error, LinkedList names, bool more)
{
    auto& call = *static_cast<Pending*>(context);
    call.error = error;
    call.names = names;
    call.more = more;
    call.done = true;
}

void OnMembers(uint32_t, void* context, MmsError error, LinkedList names, bool deletable)
{
    auto& call = *static_cast<Pending*>(context);
    call.memberList = true;
    call.deletable = deletable;
    OnNames(0, context, error, names, false);
}

void OnType(uint32_t, void* context, MmsError error, MmsVariableSpecification* spec)
{
    auto& call = *static_cast<Pending*>(context);
    call.error = error;
    call.spec = spec;
    call.done = true;
}

void OnValue(uint32_t, void* context, MmsError error, MmsValue* value)
{
    auto& call = *static_cast<Pending*>(context);
    call.error = error;
    call.value = value;
    call.done = true;
}

class Reader {
public:
    Reader(MmsReadClient client, const std::atomic_bool& canceled, int requestTimeout, const OnlineReadLimits& limits,
        std::function<void(const ModelReadProgress&)> progress = {})
        : m_client(std::move(client)), m_mms(m_client ? IedConnection_getMmsConnection(m_client.get()) : nullptr),
          m_canceled(&canceled), m_requestTimeout(requestTimeout), m_progress(std::move(progress))
    {
        m_result.limits = limits;
        m_result.sampledUtc = QDateTime::currentDateTimeUtc();
        m_clock.start();
    }

    Reader(QString domain, const OnlineReadLimits& limits)
        : m_client(nullptr, IedConnection_destroy), m_mms(nullptr), m_canceled(nullptr),
          m_requestTimeout(0), m_full(true), m_scope(std::move(domain))
    {
        m_result.limits = limits;
    }

    ~Reader()
    {
        // Library shutdown can deliver an outstanding callback.
        m_client.reset();
        m_call.Reset();
    }

    ModelReadOnlineResult Read()
    {
        SetPhase(ModelReadPhase::Directory);
        const auto domains = Names(List::Domains, {});
        for (int i = 0; i < int(Category::Count); ++i)
            Note(Category(i), {}, {}, "domains", domains.status, domains.error);

        for (const auto& name : domains.names) {
            if (!Consume(true))
                break;
            const auto domain = QString::fromLatin1(name);
            OnlineRecord row{domain, {}, "logical-device"};
            row.service = "domains";
            row.observedUtc = QDateTime::currentDateTimeUtc();
            CategoryResult(Category::Model).records.append(std::move(row));
            if (Continue())
                ReadDomain(domain);
        }
        m_directoriesDone = m_stop == Status::Available && domains.status == Status::Available;
        if (!m_types.isEmpty() && Continue()) {
            m_progressState.typesPlanned = int(m_types.size());
            SetPhase(ModelReadPhase::Types);
            for (const auto& job : m_types) {
                if (!Continue())
                    break;
                ReadNodeType(job.first, job.second);
                if (m_stop == Status::Available)
                    ++m_progressState.typesProcessed;
            }
        }
        Finalize();
        ReadSettings();
        SetPhase(ModelReadPhase::Closing);
        return std::move(m_result);
    }

    bool ConfirmDirectory()
    {
        // Discovery reads the first domain page and at most two first variable pages.
        const auto domains = Names(List::Domains, {}, false);
        for (int i = 0; i < qMin(2, int(domains.names.size())) && Continue(); ++i) {
            const auto names = Names(List::Variables, QString::fromLatin1(domains.names[i]), false);
            if (names.status != Status::Available)
                continue;
            for (const auto& name : names.names)
                if (name == "LLN0" || name.startsWith("LLN0$"))
                    return true;
        }
        return false;
    }

    std::shared_ptr<const ModelReadOnlineResult> Batch(MmsReadClient client, const std::atomic_bool& canceled,
        int timeout, int elapsedBudget, const std::function<void(const ModelReadProgress&)>& progress, bool& advance)
    {
        m_client = std::move(client);
        m_mms = IedConnection_getMmsConnection(m_client.get());
        m_requestTimeout = timeout;
        m_canceled = &canceled;
        m_progress = progress;
        m_elapsedBudget = elapsedBudget;
        m_stop = Status::Available;
        m_reason = ReadStop::None;
        m_partialDomain = {};
        m_verified.clear();
        m_progressAt = 0;
        m_clock.start();
        ModelReadBatch batch;
        batch.id = m_association = QUuid::createUuid();
        batch.startedUtc = QDateTime::currentDateTimeUtc();
        if (!m_result.sampledUtc.isValid())
            m_result.sampledUtc = batch.startedUtc;
        m_requestBase = m_result.requests;
        m_pageBase = m_result.pages;
        m_progressState.batches = int(m_result.batches.size()) + 1;
        const auto before = WorkPosition();

        SetPhase(!m_directoriesDone ? ModelReadPhase::Directory
            : !m_result.planFrozen ? ModelReadPhase::Types : ModelReadPhase::Settings);
        if (CheckDomains() && ReadTaskDirectories() && ReadTaskTypes())
            ReadTaskSettings();
        if (Canceled())
            Stop(Status::Canceled, ReadStop::Canceled);

        m_client.reset();
        m_call.Reset();
        m_mms = nullptr;
        batch.finishedUtc = QDateTime::currentDateTimeUtc();
        batch.requests = m_result.requests - m_requestBase;
        batch.pages = m_result.pages - m_pageBase;
        batch.stop = m_reason;
        m_result.batches.append(std::move(batch));
        const bool budget = m_reason == ReadStop::Requests || m_reason == ReadStop::Pages || m_reason == ReadStop::Time;
        const bool pending = !m_result.planFrozen || m_settingCursor < m_result.settings.samples.size();
        advance = pending && budget && WorkPosition() != before;
        m_result.resumable = pending && (advance || m_reason == ReadStop::Canceled
            || m_reason == ReadStop::Disconnected || m_reason == ReadStop::Timeout);
        m_result.stop = m_reason;
        if (m_reason == ReadStop::None && m_result.settings.planLimited)
            m_result.stop = ReadStop::Plan;
        m_result.retainedRecords = m_records;
        m_result.retainedValueBytes = m_valueBytes;
        m_result.settings.status = m_stop != Status::Available ? m_stop :
            m_result.settings.planLimited ? Status::Limited :
            !m_result.settings.directoryComplete || m_result.settings.untypedCandidates
                || m_progressState.settingsSucceeded != m_progressState.settingsPlanned ? Status::Partial : Status::Available;
        SetPhase(ModelReadPhase::Closing);
        m_progress = {};
        auto snapshot = std::make_shared<ModelReadOnlineResult>(m_result);
        for (int i = 0; i < int(Category::Count); ++i) {
            snapshot->categories[i].records += m_partialDomain[i].records;
            snapshot->categories[i].issues += m_partialDomain[i].issues;
        }
        SetCategoryStatus(*snapshot);
        return snapshot;
    }

private:
    bool Canceled() const { return m_canceled->load(); }

    void Stop(Status status, ReadStop reason)
    {
        m_stop = status;
        m_reason = reason;
    }

    auto WorkPosition() const -> std::array<int, 4>
    {
        return {m_domainCursor, m_typeCursor, m_settingCursor, int(m_result.planFrozen)};
    }

    void SetPhase(ModelReadPhase phase)
    {
        m_progressState.phase = phase;
        PublishProgress(true);
    }

    void PublishProgress(bool force = false)
    {
        constexpr int UpdateIntervalMs = 125;
        if (!m_progress || (!force && m_clock.elapsed() - m_progressAt < UpdateIntervalMs))
            return;
        m_progressAt = m_clock.elapsed();
        m_progressState.requests = m_result.requests;
        m_progressState.modelRecords = int(CategoryResult(Category::Model).records.size()
            + m_partialDomain[int(Category::Model)].records.size());
        m_progress(m_progressState);
    }

    enum class List { Domains, Variables, DataSets };
    struct NameResult {
        QVector<QByteArray> names;
        Status status = Status::Available;
        int error = 0;
    };

    OnlineCategoryResult& CategoryResult(Category category) { return m_result.categories[int(category)]; }

    bool Continue()
    {
        if (Canceled())
            Stop(Status::Canceled, ReadStop::Canceled);
        else if (m_stop == Status::Available && m_clock.elapsed() >= (m_full ? m_elapsedBudget : m_result.limits.totalTimeoutMs))
            Stop(Status::Limited, ReadStop::Time);
        else if (m_stop == Status::Available && IedConnection_getState(m_client.get()) != IED_STATE_CONNECTED)
            Stop(Status::Disconnected, ReadStop::Disconnected);
        return m_stop == Status::Available;
    }

    bool Consume(bool obtained = false)
    {
        if (Canceled() || (!obtained && !Continue()))
            return false;
        if (m_records >= m_result.limits.records) {
            Stop(Status::Limited, ReadStop::Records);
            return false;
        }
        ++m_records;
        return true;
    }

    template<class Request>
    Status Call(Request request)
    {
        if (!Continue())
            return m_stop;
        if (m_result.requests - m_requestBase >= m_result.limits.requests) {
            Stop(Status::Limited, ReadStop::Requests);
            return m_stop;
        }
        m_call.Reset();
        ++m_result.requests;
        request();
        PublishProgress();
        if (m_call.error != MMS_ERROR_NONE)
            return CallStatus();
        QElapsedTimer elapsed;
        elapsed.start();
        while (!m_call.done && Continue() && elapsed.elapsed() <= m_requestTimeout) {
            IedConnection_tick(m_client.get());
            PublishProgress();
            if (!m_call.done)
                QThread::msleep(2);
        }
        if (m_call.done)
            return CallStatus();
        if (m_stop == Status::Available)
            Stop(Status::Timeout, ReadStop::Timeout);
        return m_stop;
    }

    Status CallStatus()
    {
        const auto status = ServiceStatus(m_call.error);
        if (m_full && status == Status::Disconnected)
            Stop(status, ReadStop::Disconnected);
        else if (m_full && status == Status::Timeout)
            Stop(status, ReadStop::Timeout);
        return status;
    }

    NameResult Names(List list, const QString& domain, bool follow = true)
    {
        NameResult result;
        const auto rawDomain = domain.toLatin1();
        QByteArray continuation;
        QSet<QByteArray> seen;
        for (;;) {
            if (m_result.pages - m_pageBase >= m_result.limits.pages) {
                Stop(Status::Limited, ReadStop::Pages);
                result.status = m_stop;
                return result;
            }
            result.status = Call([&] {
                const auto* after = continuation.isEmpty() ? nullptr : continuation.constData();
                ++m_result.pages;
                if (list == List::Domains)
                    MmsConnection_getDomainNamesAsync(m_mms, nullptr, &m_call.error, after, nullptr, OnNames, &m_call);
                else if (list == List::Variables)
                    MmsConnection_getDomainVariableNamesAsync(m_mms, nullptr, &m_call.error, rawDomain.constData(),
                        after, nullptr, OnNames, &m_call);
                else
                    MmsConnection_getDomainVariableListNamesAsync(m_mms, nullptr, &m_call.error, rawDomain.constData(),
                        after, nullptr, OnNames, &m_call);
            });
            if (result.status != Status::Available) {
                result.error = m_call.error;
                return result;
            }
            ++m_progressState.pagesReceived;
            PublishProgress();
            QByteArray last;
            bool advanced = false;
            for (auto entry = m_call.names ? LinkedList_getNext(m_call.names) : nullptr; entry; entry = LinkedList_getNext(entry)) {
                last = QByteArray(static_cast<const char*>(LinkedList_getData(entry)));
                if (last.isEmpty() || seen.contains(last))
                    continue;
                if (result.names.size() >= m_result.limits.records) {
                    result.status = Status::Limited;
                    if (m_full)
                        Stop(Status::Limited, ReadStop::Records);
                    return result;
                }
                seen.insert(last);
                result.names.append(last);
                advanced = true;
            }
            if (!m_call.more || !follow)
                return result;
            if (!advanced || last.isEmpty() || last == continuation) {
                result.status = Status::Unknown;
                return result;
            }
            continuation = last;
        }
    }

    void Note(Category category, const QString& domain, const QString& item, const char* service,
        Status status, int error = -1)
    {
        if (status != Status::Available)
            CategoryResult(category).issues.append({domain, item, QString::fromLatin1(service), status, error});
    }

    static QByteArray DirectoryFingerprint(const QVector<QByteArray>& names)
    {
        auto sorted = names;
        std::sort(sorted.begin(), sorted.end());
        QCryptographicHash hash(QCryptographicHash::Sha256);
        for (const auto& name : sorted) {
            hash.addData(name);
            hash.addData(QByteArrayLiteral("\0"));
        }
        return hash.result();
    }

    bool CheckDomains()
    {
        auto names = Names(List::Domains, {});
        if (names.status != Status::Available) {
            if (m_stop == Status::Available)
                Stop(names.status, ReadStop::Directory);
            return false;
        }
        std::sort(names.names.begin(), names.names.end());
        if (m_domainListKnown) {
            if (m_domainList == names.names)
                return true;
            Stop(Status::Unknown, ReadStop::Identity);
            return false;
        }
        for (const auto& name : names.names) {
            const auto domain = QString::fromLatin1(name);
            if (m_scope.isEmpty() || domain == m_scope)
                m_taskDomains.append(domain);
        }
        if (!m_scope.isEmpty() && m_taskDomains.isEmpty()) {
            Stop(Status::Missing, ReadStop::Directory);
            return false;
        }
        m_domainList = std::move(names.names);
        m_domainListKnown = true;
        return true;
    }

    bool VerifyDomain(const QString& domain)
    {
        if (m_verified.contains(domain))
            return true;
        const auto names = Names(List::Variables, domain);
        if (names.status == Status::Available && m_domainFingerprints.value(domain) == DirectoryFingerprint(names.names)) {
            m_verified.insert(domain);
            return true;
        }
        if (m_stop == Status::Available)
            Stop(Status::Unknown, ReadStop::Identity);
        return false;
    }

    bool ReadTaskDirectories()
    {
        while (m_domainCursor < m_taskDomains.size() && Continue()) {
            const auto& domain = m_taskDomains[m_domainCursor];
            std::array<std::pair<qsizetype, qsizetype>, int(Category::Count)> sizes;
            for (int i = 0; i < int(Category::Count); ++i) {
                const auto& category = m_result.categories[i];
                sizes[i] = {category.records.size(), category.issues.size()};
            }
            const auto records = m_records;
            const auto bytes = m_valueBytes;
            const auto types = m_types.size();
            if (!Consume())
                return false;
            OnlineRecord row{domain, {}, "logical-device"};
            row.service = "domains";
            row.association = m_association;
            row.observedUtc = QDateTime::currentDateTimeUtc();
            CategoryResult(Category::Model).records.append(std::move(row));
            ReadDomain(domain);
            if (!Continue()) {
                // This domain must be restarted from its first directory request.
                if (m_reason != ReadStop::Records && m_reason != ReadStop::Bytes) {
                    for (int i = 0; i < int(Category::Count); ++i) {
                        auto& category = m_result.categories[i];
                        m_partialDomain[i].records = category.records.mid(sizes[i].first);
                        m_partialDomain[i].issues = category.issues.mid(sizes[i].second);
                        m_result.categories[i].records.resize(sizes[i].first);
                        m_result.categories[i].issues.resize(sizes[i].second);
                    }
                    m_types.resize(types);
                    m_modelIndex.remove(domain);
                    m_domainFingerprints.remove(domain);
                    m_verified.remove(domain);
                    m_records = records;
                    m_valueBytes = bytes;
                }
                return false;
            }
            ++m_domainCursor;
        }
        m_directoriesDone = m_domainCursor == m_taskDomains.size();
        return m_directoriesDone && Continue();
    }

    bool ReadTaskTypes()
    {
        if (m_result.planFrozen)
            return true;
        m_progressState.typesPlanned = int(m_types.size());
        SetPhase(ModelReadPhase::Types);
        while (m_typeCursor < m_types.size() && Continue()) {
            const auto& job = m_types[m_typeCursor];
            if (!VerifyDomain(job.first))
                return false;
            const int before = m_result.requests;
            ReadNodeType(job.first, job.second);
            if (m_result.requests == before)
                return false;
            ++m_typeCursor;
            ++m_progressState.typesProcessed;
        }
        if (!Continue())
            return false;
        auto& model = CategoryResult(Category::Model);
        if (std::any_of(model.records.cbegin(), model.records.cend(), [](const OnlineRecord& row) {
                return row.status == Status::Unread;
            }))
            Note(Category::Model, {}, {}, "variable-type", Status::Unknown);
        model.status = model.issues.isEmpty() ? Status::Available : Status::Partial;
        auto& settings = m_result.settings;
        settings = PlanModelReadSettings(model, m_modelIndex, m_result.limits.records - m_records, *m_canceled);
        if (!Continue())
            return false;
        QVector<int> values;
        QSet<int> seen;
        for (const auto& row : settings.rows) {
            if (!seen.contains(row.value)) {
                values.append(row.value);
                seen.insert(row.value);
            }
            if (row.activeGroup >= 0)
                m_groupFields.insert(settings.samples[row.value].domain, row.activeGroup);
            if (row.groupCount >= 0)
                m_groupCounts.insert(settings.samples[row.value].domain, row.groupCount);
        }
        std::stable_sort(values.begin(), values.end(), [&](int a, int b) {
            const auto& left = settings.samples[a];
            const auto& right = settings.samples[b];
            if (left.domain != right.domain)
                return left.domain < right.domain;
            return (left.fc == "SG") < (right.fc == "SG");
        });
        m_valueCount = int(values.size());
        m_settingOrder = std::move(values);
        for (int i = 0; i < settings.samples.size(); ++i) {
            if (!seen.contains(i))
                m_settingOrder.append(i);
        }
        m_progressState.settingsPlanned = int(settings.samples.size());
        m_result.planFrozen = true;
        return true;
    }

    bool ReadSample(OnlineRecord& sample, bool planned)
    {
        if (planned && !Consume())
            return false;
        const auto domain = sample.domain.toLatin1(), item = sample.item.toLatin1();
        const auto sent = m_result.requests;
        const auto status = Call([&] {
            MmsConnection_readVariableAsync(m_mms, nullptr, &m_call.error,
                domain.constData(), item.constData(), OnValue, &m_call);
        });
        if (m_result.requests == sent)
            return false;
        sample.status = status;
        sample.service = planned ? "setting-read" : "setting-context";
        sample.serviceError = m_call.error;
        sample.observedUtc = QDateTime::currentDateTimeUtc();
        sample.association = m_association;
        if (status == Status::Available)
            StoreValue(sample, {}, m_call.value, nullptr, 0, sample.item);
        if (planned) {
            ++m_progressState.settingsProcessed;
            m_progressState.settingsSucceeded += sample.status == Status::Available;
            m_progressState.settingsDenied += sample.status == Status::Denied;
        }
        PublishProgress();
        return true;
    }

    uint ReadGroup(const QString& domain, int index, const QString& item)
    {
        if (index < 0)
            return 0;
        auto& stored = m_result.settings.samples[index];
        OnlineRecord observed{domain, item, "setting-field", "SP", stored.type, stored.typeSize, Status::Unread};
        const bool pending = stored.status == Status::Unread;
        auto& sample = pending ? stored : observed;
        if (!ReadSample(sample, pending) || sample.status != Status::Available || sample.fields.size() != 1)
            return 0;
        bool ok = false;
        const auto value = sample.fields.front().value.toUInt(&ok);
        return ok ? value : 0;
    }

    int RequestsRemaining() const { return m_result.limits.requests - (m_result.requests - m_requestBase); }

    void ReadGroupedValues(const QString& domain)
    {
        const auto active = m_groupFields.value(domain, -1);
        const auto count = m_groupCounts.value(domain, -1);
        const int overhead = (active >= 0 ? 2 : 0) + (count >= 0 ? 1 : 0);
        if (RequestsRemaining() <= overhead) {
            Stop(Status::Limited, ReadStop::Requests);
            return;
        }
        ModelReadGroupObservation group{m_association, domain, QDateTime::currentDateTimeUtc()};
        group.before = ReadGroup(domain, active, QStringLiteral("LLN0$SP$SGCB$ActSG"));
        group.count = ReadGroup(domain, count, QStringLiteral("LLN0$SP$SGCB$NumOfSG"));
        const auto start = m_settingCursor;
        auto& samples = m_result.settings.samples;
        while (m_settingCursor < m_valueCount && RequestsRemaining() > (active >= 0 ? 1 : 0) && Continue()) {
            auto& sample = samples[m_settingOrder[m_settingCursor]];
            if (sample.domain != domain || sample.fc != "SG" || !ReadSample(sample, true))
                break;
            ++m_settingCursor;
        }
        group.after = ReadGroup(domain, active, QStringLiteral("LLN0$SP$SGCB$ActSG"));
        group.finishedUtc = QDateTime::currentDateTimeUtc();
        if (active >= 0 || count >= 0)
            m_result.groups.append(group);
        if (group.before > 0 && group.after == group.before && (group.count == 0 || group.before <= group.count)) {
            for (int i = start; i < m_settingCursor; ++i) {
                auto& sample = samples[m_settingOrder[i]];
                if (sample.status == Status::Available) {
                    sample.sampledGroup = group.before;
                    sample.sampledGroupCount = group.count;
                }
            }
        }
    }

    void ReadTaskSettings()
    {
        SetPhase(ModelReadPhase::Settings);
        while (m_settingCursor < m_settingOrder.size() && Continue()) {
            auto& sample = m_result.settings.samples[m_settingOrder[m_settingCursor]];
            if (sample.status != Status::Unread) {
                ++m_settingCursor;
                continue;
            }
            if (!VerifyDomain(sample.domain))
                return;
            if (m_settingCursor < m_valueCount && sample.fc == "SG")
                ReadGroupedValues(sample.domain);
            else if (ReadSample(sample, true))
                ++m_settingCursor;
            else
                return;
        }
    }

    void SetCategoryStatus(ModelReadOnlineResult& snapshot) const
    {
        snapshot.status = m_stop;
        for (int i = 0; i < int(Category::Count); ++i) {
            auto& category = snapshot.categories[i];
            if (m_stop != Status::Available && (!m_directoriesDone || i == int(Category::Model) && !snapshot.planFrozen))
                category.issues.append({{}, {}, "read-scope", m_stop});
            category.status = category.issues.isEmpty() ? Status::Available
                : category.records.isEmpty() ? category.issues.constFirst().status : Status::Partial;
            if (snapshot.status == Status::Available && category.status != Status::Available)
                snapshot.status = Status::Partial;
        }
    }

    void ReadDomain(const QString& domain)
    {
        const auto variables = Names(List::Variables, domain);
        if (m_full && variables.status == Status::Available) {
            m_domainFingerprints.insert(domain, DirectoryFingerprint(variables.names));
            m_verified.insert(domain);
        }
        for (auto category : {Category::Model, Category::Reports, Category::Goose, Category::Sv})
            Note(category, domain, {}, "variable-names", variables.status, variables.error);

        QSet<QString> nodes, controls;
        QVector<QPair<Category, QString>> blocks;
        for (const auto& bytes : variables.names) {
            if (Canceled() || m_records >= m_result.limits.records)
                break;
            const auto item = QString::fromLatin1(bytes);
            const auto node = item.section('$', 0, 0);
            if (!nodes.contains(node)) {
                nodes.insert(node);
                m_types.append({domain, node});
            }
            const auto category = ControlCategory(Fc(item));
            if (category == Category::Model) {
                StoreModel(domain, item, {});
            } else if (item.count('$') >= 2) {
                const auto block = item.section('$', 0, 2);
                if (!controls.contains(block)) {
                    controls.insert(block);
                    blocks.append({category, block});
                }
            }
        }

        if (m_records >= m_result.limits.records)
            Stop(Status::Limited, ReadStop::Records);
        if (!Continue())
            return;
        const auto dataSets = Names(List::DataSets, domain);
        Note(Category::DataSets, domain, {}, "data-set-names", dataSets.status, dataSets.error);
        for (const auto& dataSet : dataSets.names) {
            if (!Continue())
                break;
            ReadDataSet(domain, QString::fromLatin1(dataSet));
        }
        for (const auto& block : blocks) {
            if (!Continue())
                break;
            ReadControl(block.first, domain, block.second);
        }
    }

    void StoreModel(const QString& domain, const QString& item, MmsVariableSpecification* spec)
    {
        auto& records = CategoryResult(Category::Model).records;
        auto& index = m_modelIndex[domain];
        auto found = index.constFind(item);
        if (found == index.cend()) {
            if (!Consume(!spec))
                return;
            const auto count = item.count('$');
            const auto kind = item.contains("[]") ? "array-element-type"
                : count == 0 ? "logical-node" : count == 1 ? "functional-constraint"
                : count == 2 ? "data-object" : "data-component";
            OnlineRecord row{domain, item, QString::fromLatin1(kind), Fc(item)};
            row.status = Status::Unread;
            row.service = "variable-names";
            row.observedUtc = QDateTime::currentDateTimeUtc();
            row.association = m_association;
            index.insert(item, records.size());
            records.append(std::move(row));
            found = index.constFind(item);
        }
        auto& row = records[*found];
        if (spec) {
            row.type = TypeName(MmsVariableSpecification_getType(spec));
            row.typeSize = MmsVariableSpecification_getSize(spec);
            row.status = Status::Available;
            row.serviceError = 0;
            row.service = "variable-type";
            row.observedUtc = QDateTime::currentDateTimeUtc();
            row.association = m_association;
        }
    }

    void StoreType(const QString& domain, const QString& item, MmsVariableSpecification* spec, int depth)
    {
        if (!spec || !Continue())
            return;
        if (depth > m_result.limits.depth) {
            Note(Category::Model, domain, item, "type-depth", Status::Limited);
            return;
        }
        if (ControlCategory(Fc(item)) != Category::Model)
            return;
        StoreModel(domain, item, spec);
        const auto type = MmsVariableSpecification_getType(spec);
        if (type == MMS_ARRAY) {
            StoreType(domain, item + "[]", MmsVariableSpecification_getArrayElementSpecification(spec), depth + 1);
        } else if (type == MMS_STRUCTURE) {
            const auto fc = Fc(item);
            const bool setting = (fc == "SG" || fc == "SP")
                && (item.endsWith("$setVal") || item.contains("$setVal$") || item.contains("$setVal[]")
                    || item.contains("$setMag[]"));
            QStringList members;
            for (int i = 0; i < MmsVariableSpecification_getSize(spec) && Continue(); ++i) {
                auto* child = MmsVariableSpecification_getChildSpecificationByIndex(spec, i);
                const auto name = child ? QString::fromLatin1(MmsVariableSpecification_getName(child)) : QString();
                if (setting)
                    members.append(name);
                if (!name.isEmpty())
                    StoreType(domain, item + '$' + name, child, depth + 1);
            }
            if (setting)
                m_settingMembers[domain].insert(item, std::move(members));
        }
    }

    Status RequestType(const QString& domain, const QString& item)
    {
        const auto rawDomain = domain.toLatin1(), rawItem = item.toLatin1();
        const auto status = Call([&] {
            MmsConnection_getVariableAccessAttributesAsync(m_mms, nullptr, &m_call.error,
                rawDomain.constData(), rawItem.constData(), OnType, &m_call);
        });
        return status == Status::Available && !m_call.spec ? Status::Unknown : status;
    }

    void ReadNodeType(const QString& domain, const QString& item)
    {
        const auto status = RequestType(domain, item);
        if (status == Status::Available) {
            StoreType(domain, item, m_call.spec, 0);
        } else {
            Note(Category::Model, domain, item, "variable-type", status, m_call.error);
            const auto& index = m_modelIndex[domain];
            const auto found = index.constFind(item);
            if (found != index.cend()) {
                auto& row = CategoryResult(Category::Model).records[*found];
                row.status = status;
                row.serviceError = m_call.error;
                row.service = "variable-type";
                row.observedUtc = QDateTime::currentDateTimeUtc();
                row.association = m_association;
            }
        }
    }

    void ReadDataSet(const QString& domain, const QString& item)
    {
        if (!Consume())
            return;
        const auto rawDomain = domain.toLatin1(), rawItem = item.toLatin1();
        auto& records = CategoryResult(Category::DataSets).records;
        OnlineRecord set{domain, item, "data-set"};
        set.status = Call([&] {
            MmsConnection_readNamedVariableListDirectoryAsync(m_mms, nullptr, &m_call.error,
                rawDomain.constData(), rawItem.constData(), OnMembers, &m_call);
        });
        set.serviceError = m_call.error;
        set.service = "data-set-members";
        set.observedUtc = QDateTime::currentDateTimeUtc();
        set.association = m_association;
        if (set.status == Status::Available && m_call.names)
            set.fields.append({"deletable", "BOOLEAN", m_call.deletable ? "true" : "false"});
        else if (set.status == Status::Available)
            set.status = Status::Unknown;
        Note(Category::DataSets, domain, item, "data-set-members", set.status, set.serviceError);
        const int setIndex = records.size();
        records.append(set);
        if (set.status != Status::Available)
            return;
        int ordinal = 0;
        for (auto entry = LinkedList_getNext(m_call.names); entry; entry = LinkedList_getNext(entry)) {
            if (!Consume()) {
                records[setIndex].status = Status::Partial;
                break;
            }
            const auto* spec = static_cast<const MmsVariableAccessSpecification*>(LinkedList_getData(entry));
            OnlineRecord member{domain, item, "data-set-member"};
            member.memberOrdinal = ++ordinal;
            member.service = set.service;
            member.observedUtc = set.observedUtc;
            member.association = m_association;
            if (spec) {
                member.memberDomain = QString::fromLatin1(spec->domainId);
                member.memberItem = QString::fromLatin1(spec->itemId);
                member.fc = Fc(member.memberItem);
                member.arrayIndex = spec->arrayIndex;
                member.component = QString::fromLatin1(spec->componentName);
            } else {
                member.status = Status::Unknown;
                records[setIndex].status = Status::Partial;
            }
            records.append(std::move(member));
        }
        if (records[setIndex].status == Status::Partial)
            Note(Category::DataSets, domain, item, "data-set-members", Continue() ? Status::Unknown : m_stop);
    }

    const OnlineRecord* Catalog(const QString& domain, const QString& item) const
    {
        const auto scoped = m_modelIndex.constFind(domain);
        if (scoped == m_modelIndex.cend())
            return nullptr;
        const auto hit = scoped->constFind(item);
        return hit == scoped->cend() ? nullptr : &m_result.categories[int(Category::Model)].records[*hit];
    }

    void EncodeSettingScalar(OnlineField& field, MmsValue* value, int size)
    {
        const auto type = MmsValue_getType(value);
        if (type == MMS_FLOAT) {
            const double number = MmsValue_toDouble(value);
            field.value = number == 0.0 && std::signbit(number) ? QStringLiteral("-0") : QString::number(number, 'g',
                size == 32 ? std::numeric_limits<float>::max_digits10 : std::numeric_limits<double>::max_digits10);
            if (!std::isfinite(number))
                field.status = Status::Unsupported;
        } else if (type == MMS_INTEGER || type == MMS_UNSIGNED) {
            const int encoded = MmsValue_encodeMmsData(value, nullptr, 0, false);
            if (type == MMS_UNSIGNED && size >= 0 && size <= 32 && encoded <= 7) {
                field.value = QString::number(MmsValue_toUint32(value));
            } else if (encoded > 2 && encoded <= 10) {
                const auto number = MmsValue_toInt64(value);
                if (type == MMS_INTEGER || number >= 0)
                    field.value = QString::number(number);
            }
            if (field.value.isEmpty()) {
                field.status = Status::Unsupported;
                if (encoded > 0 && encoded <= 64) {
                    QByteArray data(encoded, '\0');
                    MmsValue_encodeMmsData(value, reinterpret_cast<uint8_t*>(data.data()), 0, true);
                    field.value = QStringLiteral("BER 0x") + QString::fromLatin1(data.toHex().toUpper());
                }
            }
        }
    }

    void StoreValue(OnlineRecord& row, const QString& path, MmsValue* value, MmsVariableSpecification* spec, int depth,
        const QString& settingPath = {})
    {
        if (depth > m_result.limits.depth || !Consume()) {
            row.status = Status::Partial;
            return;
        }
        if (!value) {
            row.fields.append({path, {}, {}, Status::Unknown});
            row.status = Status::Partial;
            return;
        }
        const auto type = MmsValue_getType(value);
        const auto* catalog = settingPath.isEmpty() ? nullptr : Catalog(row.domain, settingPath);
        const bool mismatch = catalog && type != MMS_DATA_ACCESS_ERROR && catalog->type != TypeName(type);
        if (type == MMS_STRUCTURE || type == MMS_ARRAY) {
            const bool sameType = spec && MmsVariableSpecification_getType(spec) == type;
            const auto size = MmsValue_getArraySize(value);
            const QStringList* members = nullptr;
            if (type == MMS_STRUCTURE && !settingPath.isEmpty()) {
                const auto domain = m_settingMembers.constFind(row.domain);
                if (domain != m_settingMembers.cend()) {
                    const auto names = domain->constFind(settingPath);
                    if (names != domain->cend() && names->size() == size && !mismatch)
                        members = &*names;
                }
            }
            if (mismatch || (catalog && catalog->typeSize >= 0 && catalog->typeSize != size)
                || (type == MMS_STRUCTURE && !members && (!sameType || MmsVariableSpecification_getSize(spec) != size)))
                row.status = Status::Partial;
            for (int i = 0; i < size && Continue(); ++i) {
                auto* child = !sameType ? nullptr : type == MMS_ARRAY ? MmsVariableSpecification_getArrayElementSpecification(spec)
                    : i < MmsVariableSpecification_getSize(spec) ? MmsVariableSpecification_getChildSpecificationByIndex(spec, i) : nullptr;
                const auto name = members ? members->at(i)
                    : type == MMS_STRUCTURE && child ? QString::fromLatin1(MmsVariableSpecification_getName(child)) : QString();
                const auto next = name.isEmpty() ? path + QStringLiteral("[%1]").arg(i)
                    : path.isEmpty() ? name : path + '$' + name;
                QString nextTypePath;
                if (!settingPath.isEmpty() && !mismatch) {
                    if (type == MMS_ARRAY)
                        nextTypePath = settingPath + "[]";
                    else if (!name.isEmpty())
                        nextTypePath = settingPath + '$' + name;
                }
                // A positional child can still be displayed even without a named type.
                if (nextTypePath.isEmpty() && !settingPath.isEmpty())
                    nextTypePath = QStringLiteral("?");
                StoreValue(row, next, MmsValue_getElement(value, i), child, depth + 1, nextTypePath);
            }
            if (!Continue())
                row.status = Status::Partial;
            return;
        }
        OnlineField field{path, TypeName(type)};
        if (type == MMS_DATA_ACCESS_ERROR) {
            const auto error = MmsValue_getDataAccessError(value);
            field.status = DataStatus(error);
            field.accessError = error;
            row.status = depth == 0 ? field.status : Status::Partial;
        } else if (type == MMS_VISIBLE_STRING || type == MMS_STRING) {
            const auto* str = MmsValue_toString(value);
            field.value = type == MMS_STRING ? QString::fromUtf8(str) : QString::fromLatin1(str);
            if (!settingPath.isEmpty() && type == MMS_STRING && field.value.toUtf8() != QByteArray(str)) {
                field.value = QStringLiteral("0x") + QString::fromLatin1(QByteArray(str).toHex().toUpper());
                field.status = Status::Unknown;
            }
        } else if (!settingPath.isEmpty() && (type == MMS_FLOAT || type == MMS_INTEGER || type == MMS_UNSIGNED)) {
            EncodeSettingScalar(field, value, catalog && !mismatch ? catalog->typeSize : -1);
        } else if (type == MMS_OCTET_STRING) {
            const auto size = MmsValue_getOctetStringSize(value);
            const auto* bytes = reinterpret_cast<const char*>(MmsValue_getOctetStringBuffer(value));
            field.value = QString::fromLatin1(QByteArray(bytes, size).toHex(':').toUpper());
        } else {
            char text[513] = {};
            MmsValue_printToBuffer(value, text, sizeof(text));
            field.value = QString::fromLatin1(text);
            if (field.value.size() >= 512) {
                field.status = Status::Limited;
                row.status = Status::Partial;
            }
        }
        if (mismatch)
            field.status = Status::Unknown;
        const auto valueBytes = field.value.size() * qsizetype(sizeof(QChar));
        if (valueBytes > m_result.limits.valueBytes - m_valueBytes) {
            field.value.clear();
            field.status = Status::Limited;
            row.status = Status::Partial;
            Stop(Status::Limited, ReadStop::Bytes);
        } else {
            m_valueBytes += valueBytes;
        }
        if (field.status != Status::Available && type != MMS_DATA_ACCESS_ERROR)
            row.status = depth == 0 ? field.status : Status::Partial;
        row.fields.append(std::move(field));
    }

    void ReadSettings()
    {
        auto& settings = m_result.settings;
        if (!Continue()) {
            settings.status = m_stop;
            return;
        }
        settings = PlanModelReadSettings(CategoryResult(Category::Model), m_modelIndex,
            m_result.limits.records - m_records, *m_canceled);
        m_progressState.settingsPlanned = int(settings.samples.size());
        if (m_progressState.settingsPlanned > 0)
            SetPhase(ModelReadPhase::Settings);
        for (auto& sample : settings.samples) {
            if (!Continue() || !ReadSample(sample, true))
                break;
        }
        settings.status = Canceled() ? Status::Canceled : m_stop != Status::Available ? m_stop
            : settings.planLimited ? Status::Limited
            : !settings.directoryComplete || settings.untypedCandidates
                || m_progressState.settingsSucceeded != m_progressState.settingsPlanned ? Status::Partial : Status::Available;
    }

    void ReadControl(Category category, const QString& domain, const QString& item)
    {
        if (!Consume())
            return;
        OnlineRecord row{domain, item, "control-block", Fc(item)};
        const auto typeStatus = RequestType(domain, item);
        Note(category, domain, item, "control-type", typeStatus, m_call.error);
        auto* spec = m_call.spec;
        m_call.spec = nullptr;
        const std::unique_ptr<MmsVariableSpecification, decltype(&MmsVariableSpecification_destroy)>
            specOwner(spec, MmsVariableSpecification_destroy);
        const auto rawDomain = domain.toLatin1(), rawItem = item.toLatin1();
        row.status = Call([&] {
            MmsConnection_readVariableAsync(m_mms, nullptr, &m_call.error,
                rawDomain.constData(), rawItem.constData(), OnValue, &m_call);
        });
        row.serviceError = m_call.error;
        row.service = "control-fields";
        row.observedUtc = QDateTime::currentDateTimeUtc();
        row.association = m_association;
        if (row.status == Status::Available)
            StoreValue(row, {}, m_call.value, spec, 0);
        Note(category, domain, item, "control-fields", row.status, row.serviceError);
        CategoryResult(category).records.append(std::move(row));
    }

    void Finalize()
    {
        auto& model = CategoryResult(Category::Model);
        if (m_stop == Status::Available && std::any_of(model.records.cbegin(), model.records.cend(),
                [](const OnlineRecord& row) { return row.status == Status::Unread; }))
            Note(Category::Model, {}, {}, "variable-type", Status::Unknown);
        if (Canceled())
            m_stop = Status::Canceled;
        m_result.status = m_stop;
        for (int i = 0; i < int(Category::Count); ++i) {
            auto& category = m_result.categories[i];
            if (m_stop != Status::Available && (!m_directoriesDone || Category(i) == Category::Model))
                Note(Category(i), {}, {}, "read-scope", m_stop);
            if (category.issues.isEmpty())
                category.status = Status::Available; // A fully enumerated empty scope is valid evidence.
            else if (!category.records.isEmpty())
                category.status = Status::Partial;
            else
                category.status = category.issues.constFirst().status;
            if (m_result.status == Status::Available && category.status != Status::Available)
                m_result.status = Status::Partial;
        }
    }

    MmsReadClient m_client;
    MmsConnection m_mms;
    const std::atomic_bool* m_canceled;
    int m_requestTimeout;
    std::function<void(const ModelReadProgress&)> m_progress;
    ModelReadProgress m_progressState;
    qint64 m_progressAt = 0;
    ModelReadOnlineResult m_result;
    QElapsedTimer m_clock;
    Status m_stop = Status::Available;
    Pending m_call;
    int m_records = 0;
    qsizetype m_valueBytes = 0;
    bool m_directoriesDone = false;
    QVector<QPair<QString, QString>> m_types;
    OnlineModelIndex m_modelIndex;
    QHash<QString, QHash<QString, QStringList>> m_settingMembers;
    bool m_full = false;
    QString m_scope;
    int m_elapsedBudget = 0, m_requestBase = 0, m_pageBase = 0;
    int m_domainCursor = 0, m_typeCursor = 0, m_settingCursor = 0;
    ReadStop m_reason = ReadStop::None;
    QUuid m_association;
    bool m_domainListKnown = false;
    QVector<QByteArray> m_domainList;
    QStringList m_taskDomains;
    QHash<QString, QByteArray> m_domainFingerprints;
    QSet<QString> m_verified;
    int m_valueCount = 0;
    QVector<int> m_settingOrder;
    QHash<QString, int> m_groupFields, m_groupCounts;
    std::array<OnlineCategoryResult, int(Category::Count)> m_partialDomain;
};
} // namespace

class MmsReadTask {
public:
    MmsReadTask(QString domain, const OnlineReadLimits& limits) : reader(std::move(domain), limits) {}
    Reader reader;
};

std::shared_ptr<MmsReadTask> CreateMmsReadTask(QString domain, const OnlineReadLimits& limits)
{
    return std::make_shared<MmsReadTask>(std::move(domain), limits);
}

std::shared_ptr<const ModelReadOnlineResult> ReadMmsBatch(MmsReadTask& task, MmsReadClient client,
    const std::atomic_bool& canceled, int timeout, int elapsedBudget,
    const std::function<void(const ModelReadProgress&)>& progress, bool& advance)
{
    return task.reader.Batch(std::move(client), canceled, timeout, elapsedBudget, progress, advance);
}

ModelReadOnlineResult ReadMmsModel(MmsReadClient client, const std::atomic_bool& canceled,
    int requestTimeoutMs, const OnlineReadLimits& limits,
    const std::function<void(const ModelReadProgress&)>& progress)
{
    return Reader(std::move(client), canceled, requestTimeoutMs, limits, progress).Read();
}

bool ConfirmIecDirectory(MmsReadClient client, const std::atomic_bool& canceled, int requestTimeoutMs)
{
    OnlineReadLimits limits;
    limits.pages = limits.requests = 3;
    limits.totalTimeoutMs = requestTimeoutMs;
    return Reader(std::move(client), canceled, requestTimeoutMs, limits).ConfirmDirectory();
}

} // namespace iec61850sim
