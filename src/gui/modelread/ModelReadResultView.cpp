#include "ModelReadResultView.hpp"
#include "ModelReadEvidenceUi.hpp"
#include "ModelReadExportUi.hpp"
#include "ModelReadTableUi.hpp"

#include "AppSettings.hpp"
#include "SclTableInteraction.hpp"
#include "UiText.hpp"

#include <QDir>
#include <QEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTableWidget>
#include <QVBoxLayout>
#include <QtConcurrentRun>
#include <algorithm>

namespace iec61850sim {
namespace {
constexpr int PageSize = 100;
constexpr int DataSetNameColumn = 5;
const char* Titles[] = {"MMS 模型", "数据集", "报告", "GOOSE", "SV"};

QString StatusText(OnlineStatus status)
{
    switch (status) {
    case OnlineStatus::Unread: return UiText("未读取");
    case OnlineStatus::Available: return UiText("已读取");
    case OnlineStatus::Partial: return UiText("部分完成");
    case OnlineStatus::Denied: return UiText("访问被拒绝");
    case OnlineStatus::Unsupported: return UiText("不支持");
    case OnlineStatus::Missing: return UiText("对象不存在");
    case OnlineStatus::Timeout: return UiText("读取超时");
    case OnlineStatus::Disconnected: return UiText("会话断开");
    case OnlineStatus::Limited: return UiText("读取预算已用尽");
    case OnlineStatus::Unknown: return UiText("未知");
    case OnlineStatus::Canceled: return UiText("已取消");
    }
    return {};
}

QString ServiceText(const QString& service)
{
    if (service == "domains") return UiText("MMS 域目录");
    if (service == "variable-names") return UiText("变量目录");
    if (service == "data-set-names") return UiText("数据集目录");
    if (service == "data-set-members") return UiText("数据集成员");
    if (service == "control-type" || service == "variable-type") return UiText("MMS 类型");
    if (service == "control-fields") return UiText("控制块字段");
    if (service == "read-scope") return UiText("读取范围");
    return UiText("类型展开");
}

QString MemberReference(const OnlineRecord& row)
{
    QString reference = row.memberDomain + '/' + row.memberItem;
    if (row.arrayIndex >= 0)
        reference += QStringLiteral("[%1]").arg(row.arrayIndex);
    if (!row.component.isEmpty())
        reference += '$' + row.component;
    return QStringLiteral("%1 · %2").arg(row.memberOrdinal).arg(reference);
}

const OnlineRecord* Sample(const OnlineSettingsResult& settings, int index)
{
    return index >= 0 ? &settings.samples[index] : nullptr;
}

const QString* SampleText(const OnlineRecord* sample)
{
    return sample && sample->status == OnlineStatus::Available && sample->fields.size() == 1
        && sample->fields.front().name.isEmpty() ? &sample->fields.front().value : nullptr;
}

const SclDescriptionField* DeclaredTitle(const SclDescription& declared)
{
    for (const auto& field : declared.fields) {
        if (field.source != SclDescriptionSource::InstanceAttribute && field.source != SclDescriptionSource::TemplateAttribute)
            continue;
        if (field.state == SclDescriptionState::Present)
            return &field;
        if (field.state != SclDescriptionState::Missing)
            break;
    }
    return declared.ObjectTitle();
}

QString OnlineDescriptionStatus(int index, const OnlineRecord* sample)
{
    if (const auto* text = SampleText(sample))
        return text->trimmed().isEmpty() ? UiText("已读取空值") : *text;
    if (sample)
        return StatusText(sample->status);
    if (index == OnlineSetting::Ambiguous)
        return UiText("匹配歧义");
    return UiText(index == OnlineSetting::Unconfirmed ? "未确认" : "未采集在线描述");
}

QString FileDescriptionStatus(const ModelReadDescription& description, ModelReadFileStatus file)
{
    if (description.state == ModelDescriptionState::NotApplicable)
        return UiText("此目录层级无描述映射");
    if (description.state == ModelDescriptionState::Array)
        return UiText("数组身份未确认");
    switch (file) {
    case ModelReadFileStatus::NoFile: return UiText("未选用 SCL 工程");
    case ModelReadFileStatus::Stale: return UiText("SCL 文件已变化");
    case ModelReadFileStatus::Unmatched: return UiText("SCL 与在线范围未匹配");
    case ModelReadFileStatus::Ambiguous: return UiText("SCL 范围存在歧义");
    case ModelReadFileStatus::Limited: return UiText("SCL 字段核对受限");
    case ModelReadFileStatus::Matched: break;
    }
    switch (description.state) {
    case ModelDescriptionState::Limited: return UiText("SCL 字段核对受限");
    case ModelDescriptionState::Ambiguous: return UiText("匹配歧义");
    case ModelDescriptionState::Matched:
        for (const auto state : {SclDescriptionState::Ambiguous, SclDescriptionState::Unresolved,
                 SclDescriptionState::Array, SclDescriptionState::SettingGroup, SclDescriptionState::Empty})
            for (const auto& field : description.declared.fields)
                if (field.state == state)
                    return UiText(SclDescriptionText(field).toUtf8().constData());
        return UiText("未声明描述");
    default: return UiText("SCL 完整引用未确认");
    }
}

QString DescriptionText(const ModelReadDescription& description, const OnlineSettingsResult& settings,
    ModelReadFileStatus file)
{
    if (!description.name.text.isEmpty())
        return description.name.text;
    if (description.standardName.contextRequired)
        return UiText("术语上下文待确认");
    const int available = description.unicodeDescription >= 0 ? description.unicodeDescription : description.description;
    const auto fileStatus = FileDescriptionStatus(description, file);
    return available >= 0 ? OnlineDescriptionStatus(available, Sample(settings, available)) + " · " + fileStatus : fileStatus;
}

QString ModelCollectionStatus(const OnlineRecord& record)
{
    if (record.status == OnlineStatus::Available && !record.type.isEmpty())
        return UiText("类型已读取");
    if (record.service == "domains" || record.service == "variable-names")
        return UiText("目录已读取");
    return StatusText(record.status);
}

QString Reference(const OnlineRecord& record)
{
    return record.domain + (record.item.isEmpty() ? QString() : '/' + record.item);
}

QString DataSetIdentifier(const OnlineRecord& record)
{
    const auto& item = record.item;
    if (item.contains('/') || item.count('$') > 1 || item.startsWith('$'))
        return {};
    return item.section('$', -1);
}

QString DataSetDescription(const SclSnapshot* file, Scl::NodeId node)
{
    if (!file || node == Scl::NoNode)
        return {};
    const auto value = file->analysis.document->attribute(node, QStringLiteral("desc"));
    return value.trimmed().isEmpty() ? QString() : value;
}

QLabel* TextLabel()
{
    auto* label = new QLabel;
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    label->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    return label;
}

QPushButton* Action(QLayout* layout, const char* name)
{
    auto* button = new QPushButton;
    button->setObjectName(name);
    button->setMinimumHeight(28);
    layout->addWidget(button);
    return button;
}
}

ModelReadResultView::ModelReadResultView(QWidget* parent) : QWidget(parent)
{
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(4, 4, 4, 4);
    m_summary = TextLabel();
    m_summary->setObjectName("OnlineModelSummary");
    layout->addWidget(m_summary);
    auto* query = new QHBoxLayout;
    m_find = new QLineEdit;
    m_find->setObjectName("OnlineModelFilter");
    m_find->setMaxLength(256);
    m_find->setClearButtonEnabled(true);
    m_find->setMinimumHeight(28);
    query->addWidget(m_find, 1);
    m_findButton = Action(query, "OnlineModelApplyFilter");
    layout->addLayout(query);

    m_table = new QTableWidget(0, DataSetNameColumn + 1);
    m_table->setObjectName("OnlineModelRecords");
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setWordWrap(true);
    m_table->setTextElideMode(Qt::ElideNone);
    m_table->setMinimumSize(0, 100);
    m_table->verticalHeader()->setMinimumSectionSize(26);
    m_table->horizontalHeader()->setStretchLastSection(true);
    m_table->horizontalHeader()->moveSection(DataSetNameColumn, 1);
    m_table->setColumnWidth(DataSetNameColumn, 155);
    m_table->setColumnWidth(0, 135);
    m_table->setColumnWidth(1, 260);
    m_table->setColumnWidth(2, 55);
    m_table->setColumnWidth(3, 110);
    m_table->setColumnWidth(4, 105);
    auto* interaction = new SclTableInteraction(m_table);
    interaction->SetModel(m_table->model());
    interaction->SetEnabled(true);
    interaction->EnableReferenceMenus();
    interaction->SetSourceMenuEnabled(false);
    connect(interaction, &SclTableInteraction::PopulateContextMenu, this, [this](QMenu& menu, const QModelIndex& index) {
        const auto* bucket = Category();
        const auto row = m_rows.value(m_page * PageSize + index.row(), -1);
        if ((m_category != OnlineCategory::Model && m_category != OnlineCategory::DataSets) || !bucket || row < 0)
            return;
        const auto& record = bucket->records[row];
        const auto dataSet = m_dataSets.value({record.domain, record.item}, Scl::NoNode);
        const auto desc = m_descriptions.records.constFind(row);
        const bool hasSource = m_snapshot && !m_stale && m_snapshot->analysis.source
            && (!DataSetDescription(m_snapshot.get(), dataSet).isEmpty()
                || (desc != m_descriptions.records.cend() && desc->state == ModelDescriptionState::Matched
                && std::any_of(desc->declared.fields.cbegin(), desc->declared.fields.cend(), [](const auto& field) {
                return field.state == SclDescriptionState::Present && field.node != Scl::NoNode;
            })));
        const auto epoch = m_epoch;
        AddModelReadRowActions(menu, m_table, index, Reference(bucket->records[row]), hasSource,
            [this, epoch] { return isVisible() && m_epoch == epoch; }, [this](InspectorPage page) {
                InspectSelection();
                emit InspectPageRequested(page);
            });
    });
    connect(interaction, &SclTableInteraction::OpenSource, this, [this] {
        if (m_category == OnlineCategory::Model && !m_table->selectionModel()->selectedRows().isEmpty())
            emit InspectPageRequested(InspectorPage::Properties);
    });
    layout->addWidget(m_table, 1);

    auto* actions = new QHBoxLayout;
    m_previous = Action(actions, "OnlineModelPrevious");
    m_next = Action(actions, "OnlineModelNext");
    m_pageLabel = TextLabel();
    actions->addWidget(m_pageLabel, 1);
    m_save = Action(actions, "OnlineModelExportJson");
    m_saveCsv = Action(actions, "OnlineModelExportCsv");
    layout->addLayout(actions);
    m_exportNotice = TextLabel();
    m_exportNotice->setObjectName("OnlineModelExportStatus");
    m_exportNotice->hide();
    layout->addWidget(m_exportNotice);

    connect(m_find, &QLineEdit::returnPressed, this, &ModelReadResultView::RequestRows);
    connect(m_find, &QLineEdit::textChanged, this, [this](const QString& value) {
        if (value.isEmpty())
            RequestRows();
    });
    connect(m_findButton, &QPushButton::clicked, this, &ModelReadResultView::RequestRows);
    connect(m_previous, &QPushButton::clicked, this, [this] { --m_page; RequestPage(); });
    connect(m_next, &QPushButton::clicked, this, [this] { ++m_page; RequestPage(); });
    connect(m_save, &QPushButton::clicked, this, [this] { Export(false); });
    connect(m_saveCsv, &QPushButton::clicked, this, [this] { Export(true); });
    connect(m_table, &QTableWidget::itemSelectionChanged, this, &ModelReadResultView::InspectSelection);
    connect(&m_filter, &QFutureWatcher<QueryResult>::finished, this, [this] {
        m_filterActive = false;
        m_filterTask.reset();
        if (m_epoch == m_filterEpoch) {
            m_filterPending = false;
            auto result = m_filter.result();
            m_rows = std::move(result.rows);
            m_descriptions = std::move(result.descriptions);
            m_dataSets = std::move(result.dataSets);
            if (isVisible())
                Render();
        } else {
            StartFilter();
        }
    });
    connect(&m_export, &QFutureWatcher<QString>::finished, this, [this] {
        m_exportActive = false;
        const auto reason = m_export.result();
        m_exportNotice->setText(ModelReadExportMessage(reason));
        m_exportNotice->show();
        m_save->setEnabled(bool(m_evidence.model) && !m_reading);
        m_saveCsv->setEnabled(m_save->isEnabled());
    });
    Retranslate();
    Render();
}

ModelReadResultView::~ModelReadResultView()
{
    if (m_filterTask)
        m_filterTask->cancelled.store(true);
}

const OnlineCategoryResult* ModelReadResultView::Category() const
{
    return m_evidence.model ? &m_evidence.model->categories[int(m_category)] : nullptr;
}

void ModelReadResultView::SetEvidence(const ModelReadConnectionEvidence& evidence)
{
    if (m_evidence.id == evidence.id && m_evidence.model == evidence.model)
        return;
    m_evidence = evidence;
    m_exportNotice->hide();
    RequestRows();
}

void ModelReadResultView::SetFile(std::shared_ptr<const SclSnapshot> snapshot, bool stale, std::optional<ModelReadSclScope> scope)
{
    if (m_snapshot == snapshot && m_stale == stale && SameModelReadScope(m_scope, scope))
        return;
    m_snapshot = std::move(snapshot);
    m_scope = std::move(scope);
    m_stale = stale;
    if (m_category == OnlineCategory::DataSets && m_evidence.model)
        RequestRows();
    else if (m_category == OnlineCategory::Model && m_evidence.model)
        RequestPage();
}

void ModelReadResultView::SetCategory(OnlineCategory category)
{
    if (m_category == category)
        return;
    m_category = category;
    Retranslate();
    m_exportNotice->hide();
    RequestRows();
}

void ModelReadResultView::SetReading(bool reading)
{
    m_reading = reading;
    m_save->setEnabled(Category() && !m_exportActive && !m_reading);
    m_saveCsv->setEnabled(m_save->isEnabled());
}

void ModelReadResultView::RequestRows()
{
    m_page = 0;
    m_query = m_find->text().trimmed();
    RequestPage();
}

void ModelReadResultView::RequestPage()
{
    ++m_epoch;
    m_rows.clear();
    m_descriptions = {};
    m_dataSets.clear();
    m_filterPending = bool(m_evidence.model);
    if (m_filterTask)
        m_filterTask->cancelled.store(true);
    StartFilter();
    Render();
}

void ModelReadResultView::StartFilter()
{
    const auto snapshot = m_evidence.model;
    if (m_filterActive || !m_filterPending || !snapshot || !isVisible())
        return;
    const auto category = int(m_category);
    m_filterEpoch = m_epoch;
    m_filterActive = true;
    m_filterTask = std::make_shared<Scl::TaskControl>();
    m_filter.setFuture(QtConcurrent::run([snapshot, category, query = m_query, task = m_filterTask,
        page = m_page, online = m_evidence, file = m_snapshot, scope = m_scope, stale = m_stale] {
        const auto& bucket = snapshot->categories[category];
        QueryResult result;
        auto& rows = result.rows;
        rows.reserve(bucket.records.size() + bucket.issues.size());
        ModelReadDescriptionPage searchable;
        const bool searchNames = category == int(OnlineCategory::Model) && !query.isEmpty();
        const bool dataSets = category == int(OnlineCategory::DataSets);
        if (dataSets && file && !stale && file->analysis.document) {
            const auto matched = ResolveModelReadFileScope(*file, online.endpoint.target, scope, task->cancelled);
            if (matched.scope) {
                QSet<ModelReadDataSetKey> wanted;
                for (const auto& record : bucket.records) {
                    if (task->cancelled.load())
                        return QueryResult{};
                    wanted.insert({record.domain, record.item});
                }
                result.dataSets = FindModelReadDataSetDeclarations(*file, *matched.scope, wanted, task->cancelled);
            }
        }
        if (searchNames) {
            QVector<int> indexes;
            indexes.reserve(bucket.records.size());
            for (int i = 0; i < bucket.records.size(); ++i)
                indexes.append(i);
            searchable = ProjectModelReadDescriptions(online, file, stale, scope, indexes, *task);
        }
        const auto match = [&query](const QString& value) { return value.contains(query, Qt::CaseInsensitive); };
        for (int i = 0; i < bucket.records.size() && !task->cancelled.load(); ++i) {
            const auto& row = bucket.records[i];
            const auto name = searchable.records.constFind(i);
            if (query.isEmpty() || match(row.domain + '/' + row.item) || match(row.fc) || match(row.type)
                || (name != searchable.records.cend() && match(name->name.text))
                || (dataSets && match(DataSetDescription(file.get(), result.dataSets.value({row.domain, row.item}, Scl::NoNode))))
                || (row.memberOrdinal > 0 && match(MemberReference(row))))
                rows.append(i);
        }
        for (int i = 0; i < bucket.issues.size() && !task->cancelled.load(); ++i) {
            const auto& issue = bucket.issues[i];
            if (query.isEmpty() || match(issue.domain + '/' + issue.item) || match(issue.service))
                rows.append(-1 - i);
        }
        if (category == int(OnlineCategory::Model) && !task->cancelled.load()) {
            const auto visible = rows.mid(page * PageSize, PageSize);
            if (searchNames) {
                result.descriptions.fileStatus = searchable.fileStatus;
                result.descriptions.scope = searchable.scope;
                for (const auto index : visible) {
                    if (const auto found = searchable.records.constFind(index); found != searchable.records.cend())
                        result.descriptions.records.insert(index, *found);
                }
            } else {
                result.descriptions = ProjectModelReadDescriptions(online, file, stale, scope, visible, *task);
            }
        }
        return result;
    }));
}

void ModelReadResultView::Render()
{
    const auto* bucket = Category();
    if (bucket) {
        const auto& endpoint = m_evidence.endpoint;
        m_summary->setText(QStringLiteral("%1:%2 · %3 · %4\n%5")
            .arg(endpoint.target).arg(endpoint.port).arg(StatusText(m_evidence.model->status))
            .arg(DisplayDateTime(m_evidence.finishedUtc))
            .arg(UiText("%1 · %2 · %3 条记录").arg(UiText(Titles[int(m_category)]), StatusText(bucket->status)).arg(bucket->records.size())));
    } else {
        m_summary->setText(UiText("暂无在线读取结果。"));
    }

    const QSignalBlocker tableBlock(m_table);
    const int first = m_page * PageSize;
    const int count = qMax(0, qMin(PageSize, int(m_rows.size()) - first));
    m_table->clearSelection();
    m_table->clearContents();
    m_table->setRowCount(count);
    for (int row = 0; row < count; ++row) {
        const int index = m_rows[first + row];
        QStringList columns;
        QString titleTip;
        QString datasetTip;
        if (index >= 0) {
            const auto& record = bucket->records[index];
            const auto key = record.memberOrdinal > 0 ? MemberReference(record) : record.item;
            if (m_category == OnlineCategory::Model) {
                const auto description = m_descriptions.records.constFind(index);
                columns = {Reference(record),
                    description == m_descriptions.records.cend() || description->name.text.isEmpty()
                        ? QStringLiteral("—") : description->name.text, record.fc, record.type, ModelCollectionStatus(record)};
                if (description != m_descriptions.records.cend())
                    titleTip = DescriptionText(*description, m_evidence.model->settings, m_descriptions.fileStatus);
            } else {
                columns = {record.domain, key, record.fc, record.type, StatusText(record.status)};
                if (m_category == OnlineCategory::DataSets) {
                    const auto decl = m_dataSets.value({record.domain, record.item}, Scl::NoNode);
                    const auto description = DataSetDescription(m_snapshot.get(), decl);
                    const auto identifier = DataSetIdentifier(record);
                    const auto name = description.isEmpty() ? identifier : description;
                    columns += name.isEmpty() ? QStringLiteral("—") : name;
                    if (!description.isEmpty())
                        datasetTip = UiText("工程声明") + '\n' + identifier;
                }
            }
        } else {
            const auto& issue = bucket->issues[-1 - index];
            columns = m_category == OnlineCategory::Model
                ? QStringList{issue.domain + (issue.item.isEmpty() ? QString() : '/' + issue.item), QStringLiteral("—"),
                    {}, ServiceText(issue.service), StatusText(issue.status)}
                : QStringList{issue.domain, issue.item, {}, ServiceText(issue.service), StatusText(issue.status)};
        }
        for (int column = 0; column < columns.size(); ++column) {
            auto* item = new QTableWidgetItem(columns[column]);
            item->setData(SclTableInteraction::FullValueRole, columns[column]);
            const auto tip = column == 1 ? titleTip : column == DataSetNameColumn ? datasetTip : QString();
            item->setToolTip(ModelReadToolTip(tip.isEmpty() ? columns[column] : tip));
            m_table->setItem(row, column, item);
        }
    }
    m_find->setEnabled(bucket != nullptr);
    m_findButton->setEnabled(bucket != nullptr);
    m_previous->setEnabled(m_page > 0 && !m_filterPending);
    m_next->setEnabled(first + count < m_rows.size());
    m_save->setEnabled(bucket && !m_exportActive && !m_reading);
    m_saveCsv->setEnabled(m_save->isEnabled());
    m_pageLabel->setText(count ? UiText("第 %1–%2 条 · 共 %3 条").arg(first + 1).arg(first + count).arg(m_rows.size())
        : m_filterPending ? UiText("正在筛选") : UiText("没有匹配记录"));
    if (!m_query.isEmpty() && m_descriptions.fileStatus == ModelReadFileStatus::Limited)
        m_pageLabel->setText(m_pageLabel->text() + " · " + UiText("SCL 字段核对受限"));
    InspectSelection();
}

void ModelReadResultView::InspectSelection()
{
    const auto* bucket = Category();
    const auto defaultSource = UiText("在线读取记录使用 MMS 对象引用。");
    const auto selection = m_table->selectionModel()->selectedRows();
    if (!bucket || selection.isEmpty()) {
        const auto details = m_evidence.model ? ModelReadEvidenceTable({
            {UiText("关联"), UiText("关联已关闭")},
            {UiText("MMS 请求"), QString::number(m_evidence.model->requests)},
            {UiText("目录页"), QString::number(m_evidence.model->pages)}}) : QString();
        emit Detail(UiText("在线读取结果"), m_summary->text(), details, defaultSource);
        return;
    }
    const int index = m_rows.value(m_page * PageSize + selection.constFirst().row());
    if (index < 0) {
        const auto& issue = bucket->issues[-1 - index];
        ModelReadEvidenceRow request{UiText("服务"), ServiceText(issue.service)};
        if (issue.serviceError >= 0)
            request.Add(QStringLiteral("MmsError"), QString::number(issue.serviceError));
        const auto evidence = ModelReadEvidenceTable({{UiText("读取状态"), StatusText(issue.status)}, request});
        emit Detail(ServiceText(issue.service), issue.domain + '/' + issue.item, evidence, defaultSource);
        return;
    }
    const auto& record = bucket->records[index];
    const auto identity = Reference(record);
    QStringList properties;
    if (record.memberOrdinal > 0)
        properties.append(MemberReference(record));
    if (!record.fc.isEmpty())
        properties.append("FC = " + record.fc);
    if (!record.type.isEmpty())
        properties.append(record.typeSize < 0 ? record.type : QStringLiteral("%1 (%2)").arg(record.type).arg(record.typeSize));
    for (const auto& field : record.fields) {
        auto name = field.name;
        auto value = field.value;
        if (m_category == OnlineCategory::Goose && name == "GoID")
            name = UiText("GOOSE 标识（appID / goID）") + " [GoID]";
        if (name.endsWith("$APPID", Qt::CaseInsensitive)) {
            bool ok = false;
            const auto appid = value.toUInt(&ok);
            if (ok)
                value = "0x" + QString("%1").arg(appid, 4, 16, QChar('0')).toUpper();
            name = UiText("网络 APPID（十六进制）") + " [" + name + ']';
        }
        if (field.status != OnlineStatus::Available)
            value = StatusText(field.status) + (field.accessError >= 0
                ? QStringLiteral(" (%1)").arg(field.accessError) : QString());
        properties.append(name + " = " + value);
    }
    QList<ModelReadEvidenceRow> evidence{{UiText("读取状态"), StatusText(record.status)},
        {UiText("服务"), ServiceText(record.service)},
        {UiText("采集时间"), DisplayDateTime(record.observedUtc.isValid() ? record.observedUtc : m_evidence.model->sampledUtc)}};
    if (record.serviceError >= 0)
        evidence[1].Add(QStringLiteral("MmsError"), QString::number(record.serviceError));
    if (!record.association.isNull())
        evidence.append({UiText("关联"), record.association.toString(QUuid::WithoutBraces)});
    QStringList original;
    if (m_category == OnlineCategory::DataSets) {
        const auto node = m_dataSets.value({record.domain, record.item}, Scl::NoNode);
        const auto description = DataSetDescription(m_snapshot.get(), node);
        const auto identifier = DataSetIdentifier(record);
        if (!identifier.isEmpty())
            evidence.append({UiText("数据集名称"), identifier, {{UiText("MMS 引用"), identity}}});
        if (!description.isEmpty()) {
            const auto line = m_snapshot->analysis.document->nodes[node].source.line;
            evidence.append({UiText("工程声明"), description,
                {{UiText("文件"), m_snapshot->path}, {QStringLiteral("SCL"), UiText("第 %1 行").arg(line)}}});
            if (line > 0 && m_snapshot->analysis.source)
                original.append(QString::number(line) + "  " + m_snapshot->analysis.source->line(line).text);
        }
        const auto name = description.isEmpty() ? identifier : description;
        if (!name.isEmpty())
            properties.prepend(UiText("数据集名称") + '\n' + name);
    }
    const auto desc = m_descriptions.records.constFind(index);
    if (m_category == OnlineCategory::Model && desc != m_descriptions.records.cend()) {
        if (!desc->standardName.evidence.isEmpty())
            evidence.append({UiText("术语出处"), desc->standardName.evidence});
        const auto& settings = m_evidence.model->settings;
        properties.prepend(UiText("业务名称") + " · " + DescriptionText(*desc, settings, m_descriptions.fileStatus));
        evidence.append({UiText("会话"), m_evidence.id.toString(QUuid::WithoutBraces)});
        const auto appendSample = [&](const char* label, int sampleIndex) {
            const auto* sample = Sample(settings, sampleIndex);
            auto& item = evidence.emplaceBack(ModelReadEvidenceRow{UiText(label), OnlineDescriptionStatus(sampleIndex, sample)});
            if (sample) {
                item.Add(UiText("MMS 引用"), Reference(*sample));
                item.Add(UiText("服务"), sample->service);
                if (sample->observedUtc.isValid())
                    item.Add(UiText("采集时间"), DisplayDateTime(sample->observedUtc));
                if (sample->serviceError > 0)
                    item.Add(UiText("诊断码"), QString::number(sample->serviceError));
                if (!sample->fields.isEmpty() && sample->fields.front().accessError >= 0)
                    item.Add(UiText("数据访问错误"), QString::number(sample->fields.front().accessError));
            }
        };
        if (desc->state != ModelDescriptionState::NotApplicable) {
            appendSample("在线描述", desc->description);
            appendSample("Unicode 描述", desc->unicodeDescription);
        }
        if (desc->state != ModelDescriptionState::Matched || !DeclaredTitle(desc->declared))
            evidence.append({QStringLiteral("FILE"), FileDescriptionStatus(*desc, m_descriptions.fileStatus)});
        if (m_snapshot && desc->state == ModelDescriptionState::Matched) {
            const auto& file = m_snapshot->path;
            evidence.append({QStringLiteral("FILE"), file, {{UiText("范围"), m_descriptions.scope},
                {QStringLiteral("SHA-256"), QString::fromLatin1(m_snapshot->analysis.sha256)}}});
            for (const auto& field : desc->declared.fields) {
                if (field.state == SclDescriptionState::Missing)
                    continue;
                evidence.append({UiText(SclDescriptionLabel(field.source).toUtf8().constData()),
                    field.state == SclDescriptionState::Present ? field.value : UiText(SclDescriptionText(field).toUtf8().constData())});
                if (field.node == Scl::NoNode)
                    continue;
                const auto line = m_snapshot->analysis.document->nodes[field.node].source.line;
                evidence.back().Add(QStringLiteral("SCL"), UiText("第 %1 行").arg(line));
                if (line > 0 && m_snapshot->analysis.source && field.state == SclDescriptionState::Present) {
                    const auto excerpt = QString::number(line) + "  " + m_snapshot->analysis.source->line(line).text;
                    if (!original.contains(excerpt))
                        original.append(excerpt);
                }
            }
        }
    }
    emit Detail(identity, properties.join('\n'), ModelReadEvidenceTable(evidence),
        original.isEmpty() ? defaultSource : original.join('\n'));
}

void ModelReadResultView::Retranslate()
{
    m_find->setPlaceholderText(UiText(m_category == OnlineCategory::Model ? "对象引用、业务名称、FC 或类型"
        : m_category == OnlineCategory::DataSets ? "数据集名称、引用或类型" : "筛选当前分类的引用或类型"));
    m_findButton->setText(UiText("筛选"));
    m_previous->setText(UiText("上一页"));
    m_next->setText(UiText("下一页"));
    m_save->setText(UiText("导出读取报告"));
    m_saveCsv->setText(UiText("导出本类 CSV"));
    auto* header = m_table->horizontalHeader();
    m_table->setColumnHidden(DataSetNameColumn, m_category != OnlineCategory::DataSets);
    if (m_category == OnlineCategory::Model) {
        m_table->setHorizontalHeaderLabels({UiText("对象引用"), UiText("业务名称"), "FC", UiText("MMS 类型"), UiText("采集状态")});
        header->setStretchLastSection(false);
        header->setSectionResizeMode(1, QHeaderView::Stretch);
        m_table->setColumnWidth(0, 235);
        m_table->setColumnWidth(4, 108);
    } else {
        m_table->setHorizontalHeaderLabels({UiText("MMS 域"), UiText("对象或成员"), "FC", UiText("MMS 类型"),
            UiText("读取状态"), UiText("数据集名称")});
        header->setSectionResizeMode(1, QHeaderView::Interactive);
        header->setStretchLastSection(true);
        m_table->setColumnWidth(0, 135);
        m_table->setColumnWidth(1, 260);
    }
}

void ModelReadResultView::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::LanguageChange) {
        const auto selected = m_table->selectionModel()->selectedRows();
        Retranslate();
        Render();
        if (!selected.isEmpty())
            m_table->selectRow(selected.constFirst().row());
    }
}

void ModelReadResultView::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    if (m_filterPending)
        StartFilter();
}

void ModelReadResultView::hideEvent(QHideEvent* event)
{
    if (m_filterTask) {
        ++m_epoch;
        m_filterTask->cancelled.store(true);
    }
    QWidget::hideEvent(event);
}

void ModelReadResultView::Export(bool csv)
{
    if (!m_evidence.model || m_exportActive || m_reading)
        return;
    const auto category = m_category;
    const ModelReadExportContext context{m_evidence, m_snapshot, m_scope, {}, m_stale,
        DisplayLocale(), DisplayTimeZone(), DisplayOffsetMetadata()};
    auto format = csv ? ModelReadExportFormat::CategoryCsv : ModelReadExportFormat::Report;
    const auto path = ChooseModelReadExport(this, format, category, m_evidence.fullRead);
    if (path.isEmpty())
        return;
    if (m_evidence.id != context.online.id || m_evidence.model != context.online.model || m_reading || category != m_category
        || (format == ModelReadExportFormat::Report && (m_snapshot != context.snapshot || m_stale != context.stale
            || !SameModelReadScope(m_scope, context.scope)))) {
        m_exportNotice->setText(ModelReadExportMessage("snapshot-changed"));
        m_exportNotice->show();
        return;
    }
    m_exportActive = true;
    m_save->setEnabled(false);
    m_saveCsv->setEnabled(false);
    m_exportNotice->hide();
    m_export.setFuture(QtConcurrent::run([context, path, format, category] {
        return ExportModelRead(context, format, category, path);
    }));
}

} // namespace iec61850sim
