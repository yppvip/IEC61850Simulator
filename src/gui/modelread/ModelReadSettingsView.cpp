#include "ModelReadSettingsView.hpp"
#include "ModelReadExportUi.hpp"
#include "ModelReadTableUi.hpp"

#include "AppSettings.hpp"
#include "SclTableInteraction.hpp"
#include "ThemeTokens.hpp"
#include "UiText.hpp"
#include "modelread/ModelReadSettingFields.hpp"

#include <QComboBox>
#include <QFileInfo>
#include <QGridLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QSet>
#include <QSignalBlocker>
#include <QTableWidget>
#include <QVBoxLayout>
#include <QtConcurrentRun>

namespace iec61850sim {
namespace {
constexpr int PageSize = 100;
enum Column { Business, Value, Unit, Lower, Upper, RawReference, Type, Collection, ColumnCount };
const auto Dash = QStringLiteral("—");

QString Status(OnlineStatus status)
{
    switch (status) {
    case OnlineStatus::Available: return UiText("已读取");
    case OnlineStatus::Unread: return UiText("未读取");
    case OnlineStatus::Partial: return UiText("部分完成");
    case OnlineStatus::Denied: return UiText("访问拒绝");
    case OnlineStatus::Unsupported: return UiText("不支持");
    case OnlineStatus::Missing: return UiText("设备报告对象不存在");
    case OnlineStatus::Timeout: return UiText("读取超时");
    case OnlineStatus::Disconnected: return UiText("关联中断");
    case OnlineStatus::Limited: return UiText("读取预算已用尽");
    case OnlineStatus::Canceled: return UiText("已取消");
    case OnlineStatus::Unknown: return UiText("未确认");
    }
    return {};
}

QString Reference(const OnlineRecord& sample) { return sample.domain + '/' + sample.item; }

void SetChoices(QComboBox* box, const char* all, const QStringList& values = {})
{
    const QSignalBlocker block(box);
    const auto selected = box->currentData();
    box->clear();
    box->addItem(UiText(all));
    for (const auto& value : values)
        box->addItem(value, value);
    box->setCurrentIndex(qMax(0, box->findData(selected)));
}

struct Row : SettingRow {
    bool HasStatus(bool pending) const
    {
        for (const auto index : {entry.value, entry.description, entry.unicodeDescription, entry.siUnit, entry.multiplier,
                 entry.lower, entry.upper, entry.activeGroup, entry.groupCount}) {
            if (const auto* sample = Sample(index); sample && sample->status != OnlineStatus::Available
                && (sample->status == OnlineStatus::Unread) == pending)
                return true;
        }
        return false;
    }

    QString ReadStatus(const OnlineRecord& sample) const
    {
        const auto status = Status(sample.status);
        if (sample.status == OnlineStatus::Unread && (result.status == OnlineStatus::Limited || result.status == OnlineStatus::Canceled
                || result.status == OnlineStatus::Timeout || result.status == OnlineStatus::Disconnected))
            return status + " · " + Status(result.status);
        return status;
    }
    QString Field(int i) const
    {
        const auto* sample = Sample(i);
        if (!sample) {
            if (i == OnlineSetting::Ambiguous)
                return UiText("匹配歧义");
            if (i == OnlineSetting::Unconfirmed || !result.directoryComplete)
                return UiText("未确认");
            return UiText("未声明");
        }
        auto text = ReadStatus(*sample);
        if (sample->fields.size() == 1 && sample->fields.front().name.isEmpty()) {
            const auto& raw = sample->fields.front().value;
            if (!raw.isEmpty())
                text = sample->status == OnlineStatus::Available ? raw : raw + " · " + text;
            else if (sample->status == OnlineStatus::Available)
                text = UiText("已读取空值");
        }
        return text;
    }
    QString SourceField(const char* label, int i) const
    {
        const auto* sample = Sample(i);
        auto text = UiText(label) + " · " + Field(i);
        if (!sample)
            return text;
        text += " · MMS · " + Reference(*sample);
        if (!sample->service.isEmpty())
            text += " · " + sample->service;
        if (sample->observedUtc.isValid())
            text += " · " + DisplayDateTime(sample->observedUtc);
        if (sample->serviceError > 0)
            text += " · " + UiText("诊断码 %1").arg(sample->serviceError);
        if (!sample->fields.isEmpty() && sample->fields.front().accessError >= 0)
            text += " · " + UiText("数据访问错误 %1").arg(sample->fields.front().accessError);
        return text;
    }
};

QString Reason(const SettingChoice& choice)
{
    const auto reason = QLatin1StringView(choice.reason);
    if (reason == "mixed-sources" || reason == "limit-source-conflict")
        return UiText("限值来源冲突");
    if (reason == "range-order-unconfirmed")
        return UiText("上下限顺序或相等范围未确认");
    if (reason == "limit-association-mismatch")
        return UiText("上下限来自不同关联");
    if (reason == "unit-conflict")
        return UiText("单位声明冲突");
    if (reason == "incompatible-limit")
        return UiText("限值类型或数值不匹配");
    if (reason == "multiple-declarations")
        return UiText("匹配歧义");
    if (reason == "term-context-required")
        return UiText("术语上下文待确认");
    const auto status = QLatin1StringView(choice.status);
    if (status == "not-applicable")
        return UiText("不适用");
    if (status == "missing")
        return UiText("未声明");
    if (status != "available")
        return UiText("未确认");
    if (choice.source == SettingSource::File || choice.source == SettingSource::FileAndDefault)
        return UiText("工程声明");
    if (choice.source == SettingSource::OnlineAndFile)
        return UiText("在线值与文件枚举");
    return UiText("在线");
}

QString SettingValue(const Row& row)
{
    if (row.Type() == SettingType::Composite && !row.Value().fields.isEmpty())
        return UiText("%1 个值叶").arg(row.Value().fields.size());
    const auto value = row.Text(row.entry.value);
    if (value.isNull())
        return Dash;
    if (value.isEmpty())
        return QStringLiteral("\"\"");
    if (row.file.enumValue)
        return row.file.enumValue->value + QStringLiteral(" (%1)").arg(value);
    return value;
}

QString DisplayChoice(const SettingChoice& choice)
{
    return choice.value.isNull() ? Dash : choice.value;
}

bool HasConflict(const Row& row, const SettingBounds& bounds)
{
    const auto reason = QLatin1StringView(bounds.reason);
    return reason == "limit-source-conflict" || reason == "mixed-sources"
        || QLatin1StringView(row.Unit().reason) == "unit-conflict";
}

QString TypeLabel(const Row& row)
{
    const auto& value = row.Value();
    auto type = value.type;
    if ((row.Type() == SettingType::Numeric || row.Type() == SettingType::Enumeration) && value.typeSize > 0)
        type += QStringLiteral(" (%1)").arg(value.typeSize);
    if (row.Type() == SettingType::Enumeration)
        type += " · " + UiText("工程枚举");
    return type;
}

QString ObservationStatus(ModelReadFileStatus status)
{
    switch (status) {
    case ModelReadFileStatus::NoFile: return UiText("未选用 SCL 工程");
    case ModelReadFileStatus::Stale: return UiText("SCL 文件已变化");
    case ModelReadFileStatus::Unmatched: return UiText("SCL 与在线范围未匹配");
    case ModelReadFileStatus::Ambiguous: return UiText("SCL 范围存在歧义");
    case ModelReadFileStatus::Limited: return UiText("SCL 字段核对受限");
    case ModelReadFileStatus::Matched: return UiText("SCL 范围已核对");
    }
    return {};
}
}

ModelReadSettingsView::ModelReadSettingsView(QWidget* parent) : QWidget(parent)
{
    setObjectName("ModelReadSettingsView");
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(4, 4, 4, 4);
    m_summary = new QLabel;
    m_summary->setObjectName("ModelReadSettingsSummary");
    m_group = new QLabel;
    for (auto* label : {m_summary, m_group}) {
        label->setWordWrap(true);
        label->setTextFormat(Qt::PlainText);
        label->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        layout->addWidget(label);
    }
    auto* filters = new QGridLayout;
    m_type = new QComboBox;
    m_type->setObjectName("ModelReadSettingsType");
    m_domain = new QComboBox;
    m_domain->setObjectName("ModelReadSettingsDomain");
    m_node = new QComboBox;
    m_node->setObjectName("ModelReadSettingsNode");
    m_constraint = new QComboBox;
    m_constraint->setObjectName("ModelReadSettingsConstraint");
    m_status = new QComboBox;
    m_status->setObjectName("ModelReadSettingsStatus");
    m_find = new QLineEdit;
    m_find->setObjectName("ModelReadSettingsSearch");
    m_find->setClearButtonEnabled(true);
    m_find->setMaxLength(256);
    for (auto* control : QList<QWidget*>{m_type, m_domain, m_node, m_constraint, m_status, m_find})
        control->setMinimumHeight(28);
    for (auto* box : {m_domain, m_node, m_constraint}) {
        box->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        box->setMinimumContentsLength(9);
    }
    filters->addWidget(m_type, 0, 0);
    filters->addWidget(m_domain, 0, 1);
    filters->addWidget(m_node, 0, 2);
    filters->addWidget(m_constraint, 0, 3);
    filters->addWidget(m_status, 0, 4);
    filters->addWidget(m_find, 0, 5);
    filters->setColumnStretch(5, 1);
    layout->addLayout(filters);

    m_table = new QTableWidget(0, ColumnCount);
    m_table->setObjectName("ModelReadSettingsRecords");
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setWordWrap(true);
    m_table->setTextElideMode(Qt::ElideNone);
    m_table->verticalHeader()->setMinimumSectionSize(26);
    auto* header = m_table->horizontalHeader();
    header->setSectionResizeMode(Business, QHeaderView::Stretch);
    const std::array<int, ColumnCount> widths{0, 100, 72, 88, 88, 240, 125, 126};
    for (int column = Value; column < ColumnCount; ++column)
        m_table->setColumnWidth(column, widths[column]);
    for (const auto column : {RawReference, Type, Collection})
        m_table->setColumnHidden(column, true);
    header->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(header, &QHeaderView::customContextMenuRequested, this, [this, header](const QPoint& point) {
        QMenu columns;
        for (int i = RawReference; i < m_table->columnCount(); ++i) {
            auto* action = columns.addAction(m_table->horizontalHeaderItem(i)->text());
            action->setCheckable(true);
            action->setChecked(!m_table->isColumnHidden(i));
            connect(action, &QAction::toggled, this, [this, i](bool shown) { m_table->setColumnHidden(i, !shown); });
        }
        columns.exec(header->viewport()->mapToGlobal(point));
    });
    auto* interaction = new SclTableInteraction(m_table);
    interaction->SetModel(m_table->model());
    interaction->SetEnabled(true);
    interaction->EnableReferenceMenus();
    interaction->SetSourceMenuEnabled(false);
    connect(interaction, &SclTableInteraction::PopulateContextMenu, this, [this](QMenu& menu, const QModelIndex& index) {
        const auto row = m_rows.value(m_page * PageSize + index.row(), -1);
        if (!m_online.model || row < 0)
            return;
        const auto& settings = m_online.model->settings;
        const auto& file = SettingFileAt(m_file.get(), row);
        const auto hasSource = m_snapshot && !m_stale && m_snapshot->analysis.source && file.matched
            && (file.description || file.objectDescription || file.value || file.lower || file.upper || file.enumValue);
        const auto generation = m_generation;
        const auto pageNumber = m_page;
        AddModelReadRowActions(menu, m_table, index, Reference(settings.samples[settings.rows[row].value]), hasSource,
            [this, generation, pageNumber] { return isVisible() && m_generation == generation && m_page == pageNumber; }, [this](InspectorPage page) {
                InspectSelection();
                emit InspectPageRequested(page);
            });
    });
    connect(interaction, &SclTableInteraction::OpenSource, this, [this] {
        if (m_selected >= 0)
            emit InspectPageRequested(InspectorPage::Properties);
    });
    layout->addWidget(m_table, 1);

    auto* pages = new QHBoxLayout;
    m_previous = new QPushButton;
    m_next = new QPushButton;
    m_pageLabel = new QLabel;
    pages->addWidget(m_previous);
    pages->addWidget(m_next);
    pages->addWidget(m_pageLabel, 1);
    m_save = new QPushButton;
    m_save->setObjectName("ModelReadSettingsExportJson");
    m_saveCsv = new QPushButton;
    m_saveCsv->setObjectName("ModelReadSettingsExportCsv");
    for (auto* button : {m_save, m_saveCsv}) {
        button->setMinimumHeight(28);
        pages->addWidget(button);
    }
    layout->addLayout(pages);
    m_exportNotice = new QLabel;
    m_exportNotice->setObjectName("ModelReadSettingsExportStatus");
    m_exportNotice->setTextFormat(Qt::PlainText);
    m_exportNotice->hide();
    layout->addWidget(m_exportNotice);
    for (auto* box : {m_type, m_domain, m_node, m_constraint, m_status})
        connect(box, &QComboBox::currentIndexChanged, this, &ModelReadSettingsView::RequestRows);
    connect(m_find, &QLineEdit::returnPressed, this, &ModelReadSettingsView::RequestRows);
    connect(m_find, &QLineEdit::textChanged, this, [this](const QString& text) {
        if (text.isEmpty())
            RequestRows();
    });
    connect(m_previous, &QPushButton::clicked, this, [this] { --m_page; Render(); });
    connect(m_next, &QPushButton::clicked, this, [this] { ++m_page; Render(); });
    connect(m_save, &QPushButton::clicked, this, [this] { Export(false); });
    connect(m_saveCsv, &QPushButton::clicked, this, [this] { Export(true); });
    connect(&m_export, &QFutureWatcher<QString>::finished, this, [this] {
        m_exportActive = false;
        m_exportNotice->setText(ModelReadExportMessage(m_export.result()));
        m_exportNotice->show();
        m_save->setEnabled(bool(m_file));
        m_saveCsv->setEnabled(m_save->isEnabled());
    });
    connect(m_table, &QTableWidget::itemSelectionChanged, this, [this] {
        const auto selected = m_table->selectionModel()->selectedRows();
        m_selected = selected.isEmpty() ? -1 : m_rows[m_page * PageSize + selected.front().row()];
        InspectSelection();
    });
    connect(&m_query, &QFutureWatcher<QueryResult>::finished, this, [this] {
        m_control.reset();
        if (m_generation == m_runningGeneration && isVisible()) {
            auto result = m_query.result();
            m_file = std::move(result.file);
            m_rows = std::move(result.rows);
            SetChoices(m_domain, "全部逻辑设备", result.domains);
            SetChoices(m_node, "全部逻辑节点", result.nodes);
            SetChoices(m_constraint, "全部 FC", result.constraints);
            Render();
        }
        StartQuery();
    });
    Retranslate();
    Render();
}

ModelReadSettingsView::~ModelReadSettingsView()
{
    if (m_control)
        m_control->cancelled.store(true);
}

void ModelReadSettingsView::SetOnline(const ModelReadConnectionEvidence& evidence)
{
    if (m_online.id == evidence.id && m_online.model == evidence.model)
        return;
    const bool sameTask = m_online.id == evidence.id;
    m_online = evidence;
    if (!sameTask) {
        SetChoices(m_domain, "全部逻辑设备");
        SetChoices(m_node, "全部逻辑节点");
        SetChoices(m_constraint, "全部 FC");
    }
    Invalidate();
}

void ModelReadSettingsView::SetFile(std::shared_ptr<const SclSnapshot> snapshot, bool stale,
    std::optional<ModelReadSclScope> scope)
{
    if (m_snapshot == snapshot && m_stale == stale && SameModelReadScope(m_scope, scope))
        return;
    m_snapshot = std::move(snapshot);
    m_stale = stale;
    m_scope = std::move(scope);
    Invalidate();
}

void ModelReadSettingsView::Invalidate()
{
    m_file.reset();
    m_exportNotice->hide();
    RequestRows();
}

void ModelReadSettingsView::RequestRows()
{
    ++m_generation;
    if (m_control)
        m_control->cancelled.store(true);
    m_rows.clear();
    m_page = 0;
    m_selected = -1;
    m_pending = bool(m_online.model);
    StartQuery();
    if (isVisible())
        Render();
}

void ModelReadSettingsView::StartQuery()
{
    if (m_control || !m_pending || !isVisible())
        return;
    m_pending = false;
    m_runningGeneration = m_generation;
    const auto task = m_control = std::make_shared<Scl::TaskControl>();
    const auto type = m_type->currentIndex() - 1;
    const auto domain = m_domain->currentData().toString();
    const auto node = m_node->currentData().toString();
    const auto constraint = m_constraint->currentData().toString();
    const auto status = m_status->currentIndex();
    const auto text = m_find->text().trimmed();
    m_query.setFuture(QtConcurrent::run([online = m_online, snapshot = m_snapshot, stale = m_stale,
        scope = m_scope, file = m_file, task, type, domain, node, constraint, status, text] {
        QueryResult result;
        if (file)
            result.file = file;
        else if (snapshot && !stale)
            result.file = std::make_shared<const SettingFileEvidence>(ProjectSettingFileEvidence(*snapshot, online, scope, *task));
        else {
            auto missing = std::make_shared<SettingFileEvidence>();
            missing->status = stale ? ModelReadFileStatus::Stale : ModelReadFileStatus::NoFile;
            result.file = missing;
        }
        const auto& settings = online.model->settings;
        QSet<QString> domains, nodes, constraints;
        for (int i = 0; i < settings.rows.size() && !task->cancelled.load(); ++i) {
            const Row row{{settings, settings.rows[i], SettingFileAt(result.file.get(), i)}};
            const auto& value = row.Value();
            const auto ln = value.item.section('$', 0, 0);
            domains.insert(value.domain);
            nodes.insert(ln);
            constraints.insert(value.fc);
            if ((type >= 0 && int(row.Type()) != type) || (!domain.isEmpty() && value.domain != domain)
                || (!node.isEmpty() && ln != node) || (!constraint.isEmpty() && value.fc != constraint))
                continue;
            const bool received = value.status == OnlineStatus::Available;
            if ((status == 1 && !received) || (status == 2 && !row.HasStatus(true))
                || (status == 3 && !row.HasStatus(false)) || (status == 4 && !HasConflict(row, row.Bounds())))
                continue;
            if (text.isEmpty() || Reference(value).contains(text, Qt::CaseInsensitive)
                || row.Description().value.contains(text, Qt::CaseInsensitive))
                result.rows.append(i);
        }
        result.domains = domains.values();
        result.domains.sort();
        result.nodes = nodes.values();
        result.nodes.sort();
        result.constraints = constraints.values();
        result.constraints.sort();
        return result;
    }));
}

void ModelReadSettingsView::Render()
{
    if (m_online.model) {
        const auto& settings = m_online.model->settings;
        const auto& endpoint = m_online.endpoint;
        auto text = UiText("%1:%2 · %3 · %4 项定值 · 关联已关闭").arg(endpoint.target).arg(endpoint.port)
            .arg(DisplayDateTime(m_online.finishedUtc)).arg(settings.rows.size());
        text += "\n" + Status(settings.status) + " · " + (m_file ? ObservationStatus(m_file->status) : UiText("正在核对 SCL 字段"));
        if (m_file && !m_file->scope.isEmpty())
            text += " · " + m_file->scope;
        m_summary->setText(text);
    } else {
        m_summary->setText(UiText(ModelReadConnectionService::Available()
            ? "暂无定值快照。请从已知地址读取装置模型。" : "当前构建未启用在线模型读取。"));
    }

    const int start = m_page * PageSize;
    const int count = qBound(0, int(m_rows.size()) - start, PageSize);
    int selectedRow = -1;
    const auto theme = ThemeTokens::Current();
    {
        const QSignalBlocker block(m_table);
        m_table->clearContents();
        m_table->setRowCount(count);
        for (int i = 0; i < count; ++i) {
            const auto index = m_rows[start + i];
            const auto& settings = m_online.model->settings;
            const Row row{{settings, settings.rows[index], SettingFileAt(m_file.get(), index)}};
            const auto& sample = row.Value();
            const auto description = row.Description();
            const auto bounds = row.Bounds();
            const auto unit = row.Unit();
            const auto reference = Reference(sample);
            const auto status = HasConflict(row, bounds) ? UiText("有证据冲突") : sample.status != OnlineStatus::Available
                ? row.ReadStatus(sample) : row.HasStatus(false) ? UiText("部分完成")
                : row.HasStatus(true) ? UiText("待处理") : Status(sample.status);
            const QStringList columns{description.value.isEmpty() ? sample.item : description.value,
                SettingValue(row), DisplayChoice(unit), DisplayChoice(bounds.lower), DisplayChoice(bounds.upper),
                reference, TypeLabel(row), (status == Status(OnlineStatus::Available) ? QString() : QStringLiteral("⚠ ")) + status};
            const QStringList tips{(description.value.isEmpty() ? Reason(description) : description.value) + '\n' + reference,
                row.Field(row.entry.value), Reason(unit), Reason(bounds.lower), Reason(bounds.upper), reference, TypeLabel(row), status};
            for (int column = 0; column < columns.size(); ++column) {
                auto* cell = new QTableWidgetItem(columns[column]);
                cell->setData(SclTableInteraction::FullValueRole, columns[column]);
                cell->setToolTip(ModelReadToolTip(tips[column]));
                if (column == Lower || column == Upper || (column == Value && row.Type() == SettingType::Numeric))
                    cell->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
                if (column == Collection && status != Status(OnlineStatus::Available))
                    cell->setForeground(ThemeTokens::ReadableInk(theme.warning, theme.panel));
                m_table->setItem(i, column, cell);
            }
            if (index == m_selected)
                selectedRow = i;
        }
        if (selectedRow >= 0)
            m_table->selectRow(selectedRow);
        else
            m_table->clearSelection();
    }
    m_previous->setEnabled(start > 0);
    m_next->setEnabled(start + count < m_rows.size());
    m_save->setEnabled(m_online.model && m_file && !m_exportActive);
    m_saveCsv->setEnabled(m_save->isEnabled());
    m_pageLabel->setText(count ? UiText("第 %1–%2 条 · 共 %3 条").arg(start + 1).arg(start + count).arg(m_rows.size())
        : m_pending || m_control ? UiText("正在筛选")
        : m_online.model && m_online.model->settings.rows.isEmpty() ? UiText("本次没有已确认的定值项") : UiText("没有匹配记录"));
    InspectSelection();
}

void ModelReadSettingsView::InspectSelection()
{
    m_group->hide();
    if (!m_online.model || m_selected < 0 || m_table->selectionModel()->selectedRows().isEmpty()) {
        emit Detail(UiText("定值"), UiText("请选择定值查看来源"), {}, {}, {});
        return;
    }
    const auto& settings = m_online.model->settings;
    const Row row{{settings, settings.rows[m_selected], SettingFileAt(m_file.get(), m_selected)}};
    const auto& value = row.Value();
    const auto identity = Reference(value);
    const auto bounds = row.Bounds();
    const auto unit = row.Unit();
    const auto name = row.Description();
    QStringList properties{UiText("业务名称") + " · " + (name.value.isEmpty() ? value.item : name.value),
        UiText("值") + " · " + SettingValue(row), UiText("数据类型") + " · " + TypeLabel(row), "FC=" + value.fc,
        UiText("下限") + " · " + DisplayChoice(bounds.lower), UiText("上限") + " · " + DisplayChoice(bounds.upper)};
    if (value.observedUtc.isValid())
        properties += UiText("采集时间") + " · " + DisplayDateTime(value.observedUtc);
    if (value.fields.size() == 1 && value.fields.front().name.isEmpty()
        && value.fields.front().accessError < 0 && value.fields.front().type != value.type)
        properties += UiText("响应类型") + " · " + value.fields.front().type;
    if (row.file.matched)
        properties += "FILE · " + row.file.cdc + " / " + row.file.basicType;
    if (row.Type() == SettingType::Composite)
        for (const auto& field : value.fields) {
            if (properties.size() >= 205) {
                properties += UiText("组件预览受限");
                break;
            }
            properties += field.name + " · " + field.type + " · " + field.value + " · " + Status(field.status);
        }

    QStringList evidence{UiText("会话") + " · " + m_online.id.toString(QUuid::WithoutBraces),
        row.SourceField("值", row.entry.value), row.SourceField("描述", row.entry.description),
        row.SourceField("Unicode 描述", row.entry.unicodeDescription), row.SourceField("下限", row.entry.lower),
        row.SourceField("上限", row.entry.upper)};
    if (!value.association.isNull())
        evidence += UiText("关联") + " · " + value.association.toString(QUuid::WithoutBraces);
    if (!row.file.standardName.evidence.isEmpty())
        evidence += row.file.standardName.evidence;
    evidence += UiText("下限") + " · " + Reason(bounds.lower);
    evidence += UiText("上限") + " · " + Reason(bounds.upper);
    if (value.fc == "SG") {
        const auto group = row.Group();
        m_group->setText(value.domain + " · " + (group.active
            ? UiText("读取时活动组 %1").arg(*group.active) + (group.count ? QStringLiteral(" / %1").arg(*group.count) : QString())
            : UiText("组未确认")));
        m_group->show();
        evidence += row.SourceField("活动组", row.entry.activeGroup);
        evidence += row.SourceField("组总数", row.entry.groupCount);
    }
    QStringList excerpts;
    auto fileField = [&](QStringList& target, const char* label, const std::optional<SettingFileField>& field) {
        if (!field)
            return;
        target += UiText(label) + " · " + field->value + " · FILE · "
            + UiText(field->fromTemplate ? "模板" : "实例") + " · " + UiText("第 %1 行").arg(field->line);
        if (m_snapshot && m_snapshot->analysis.source && field->line > 0) {
            const auto line = m_snapshot->analysis.source->line(field->line);
            const auto excerpt = QString::number(field->line) + "  " + line.text;
            if (!excerpts.contains(excerpt))
                excerpts += excerpt;
        }
    };
    if (row.file.matched && m_snapshot && m_file)
        evidence += "FILE · " + m_snapshot->path + " · " + m_file->scope
            + " · SHA-256 " + QString::fromLatin1(m_snapshot->analysis.sha256);
    fileField(evidence, "属性描述", row.file.description);
    fileField(evidence, "对象描述", row.file.objectDescription);
    fileField(evidence, "文件值", row.file.value);
    fileField(evidence, "下限", row.file.lower);
    fileField(evidence, "上限", row.file.upper);
    fileField(evidence, "工程枚举", row.file.enumValue);
    QStringList units{DisplayChoice(unit) + " · " + Reason(unit), row.SourceField("单位原码", row.entry.siUnit),
        row.SourceField("倍率原码", row.entry.multiplier)};
    fileField(units, "单位枚举", row.file.unitLiteral);
    fileField(units, "倍率枚举", row.file.multiplierLiteral);
    fileField(units, "文件单位", row.file.fileUnit);
    if (row.file.multiplierLine > 0)
        units += UiText("文件倍率 · 第 %1 行").arg(row.file.multiplierLine);
    emit Detail(identity, properties.join('\n'), evidence.join('\n'), excerpts.join('\n'), units.join('\n'));
}

void ModelReadSettingsView::Retranslate()
{
    const auto choices = [](QComboBox* combo, std::initializer_list<const char*> options) {
        const QSignalBlocker block(combo);
        const auto index = qMax(0, combo->currentIndex());
        combo->clear();
        for (const auto* option : options)
            combo->addItem(UiText(option));
        combo->setCurrentIndex(index);
    };
    choices(m_type, {"全部类型", "数值", "枚举", "布尔", "结构或数组", "其他类型"});
    choices(m_status, {"全部状态", "已读取", "待处理", "读取失败", "有证据冲突"});
    if (m_domain->count())
        m_domain->setItemText(0, UiText("全部逻辑设备"));
    if (m_node->count())
        m_node->setItemText(0, UiText("全部逻辑节点"));
    if (m_constraint->count())
        m_constraint->setItemText(0, UiText("全部 FC"));
    m_type->setAccessibleName(UiText("数据类型"));
    m_domain->setAccessibleName(UiText("逻辑设备"));
    m_node->setAccessibleName(UiText("逻辑节点"));
    m_constraint->setAccessibleName(UiText("功能约束"));
    m_status->setAccessibleName(UiText("读取状态"));
    m_find->setPlaceholderText(UiText("引用或描述"));
    m_find->setAccessibleName(m_find->placeholderText());
    m_table->setHorizontalHeaderLabels({UiText("业务名称"), UiText("值"), UiText("单位"), UiText("下限"), UiText("上限"),
        UiText("对象引用"), UiText("数据类型"), UiText("采集状态")});
    for (const auto column : {Lower, Upper})
        m_table->horizontalHeaderItem(column)->setToolTip(UiText("限值可来自在线值或工程声明，依据见检查器。"));
    m_previous->setText(UiText("上一页"));
    m_next->setText(UiText("下一页"));
    m_save->setText(UiText("导出读取报告"));
    m_saveCsv->setText(UiText("导出定值 CSV"));
}

void ModelReadSettingsView::Export(bool csv)
{
    if (!m_online.model || !m_file || m_exportActive)
        return;
    const ModelReadExportContext context{m_online, m_snapshot, m_scope, m_file, m_stale,
        DisplayLocale(), DisplayTimeZone(), DisplayOffsetMetadata()};
    auto format = csv ? ModelReadExportFormat::SettingsCsv : ModelReadExportFormat::Report;
    const auto path = ChooseModelReadExport(this, format, OnlineCategory::Model, m_online.fullRead);
    if (path.isEmpty())
        return;
    if (m_online.id != context.online.id || m_online.model != context.online.model || m_file != context.projected) {
        m_exportNotice->setText(ModelReadExportMessage("snapshot-changed"));
        m_exportNotice->show();
        return;
    }
    m_exportActive = true;
    m_save->setEnabled(false);
    m_saveCsv->setEnabled(false);
    m_exportNotice->hide();
    m_export.setFuture(QtConcurrent::run([context, path, format] {
        return ExportModelRead(context, format, OnlineCategory::Model, path);
    }));
}

void ModelReadSettingsView::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::LanguageChange) {
        Retranslate();
        if (isVisible())
            Render();
    }
}

void ModelReadSettingsView::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    StartQuery();
    Render();
}

void ModelReadSettingsView::hideEvent(QHideEvent* event)
{
    QWidget::hideEvent(event);
    if (m_control) {
        ++m_generation;
        m_control->cancelled.store(true);
        m_pending = bool(m_online.model);
    }
}

} // namespace iec61850sim
