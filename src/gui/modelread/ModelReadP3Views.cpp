#include "ModelReadP3Views.hpp"

#include "SclTableInteraction.hpp"
#include "UiTaskJournal.hpp"
#include "UiText.hpp"
#include <QCheckBox>
#include <QComboBox>
#include <QEvent>
#include <QFileInfo>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTableWidget>
#include <QVBoxLayout>
#include <QtConcurrentRun>
#include <tuple>

namespace iec61850sim {
namespace {

constexpr int PageSize = 100;
const char* Categories[] = {"MMS 模型", "数据集", "报告", "GOOSE", "SV"};

QLabel* Caption(QLayout* layout)
{
    auto* label = new QLabel;
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    label->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    layout->addWidget(label);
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

QTableWidget* Table(QVBoxLayout* layout, const char* name, int columns)
{
    auto* table = new QTableWidget(0, columns);
    table->setObjectName(name);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setTextElideMode(Qt::ElideNone);
    table->setWordWrap(true);
    table->horizontalHeader()->setStretchLastSection(true);
    table->verticalHeader()->setMinimumSectionSize(26);
    auto* interaction = new SclTableInteraction(table);
    interaction->SetModel(table->model());
    interaction->SetEnabled(true);
    layout->addWidget(table, 1);
    return table;
}

void Populate(QTableWidget* table, int row, const QStringList& cells)
{
    for (int column = 0; column < cells.size(); ++column) {
        auto* item = new QTableWidgetItem(cells[column]);
        item->setData(SclTableInteraction::FullValueRole, cells[column]);
        table->setItem(row, column, item);
    }
}

QString Verdict(ModelReadDifference difference)
{
    switch (difference) {
    case ModelReadDifference::Same: return UiText("相同");
    case ModelReadDifference::Different: return UiText("不同");
    case ModelReadDifference::OnlineOnly: return UiText("仅在线");
    case ModelReadDifference::FileOnly: return UiText("仅文件");
    case ModelReadDifference::Incomparable: return UiText("不可比较");
    }
    return {};
}

QString Explanation(ModelReadComparisonReason reason)
{
    switch (reason) {
    case ModelReadComparisonReason::None: return {};
    case ModelReadComparisonReason::Scope: return UiText("文件与在线范围未建立唯一对应");
    case ModelReadComparisonReason::Identity: return UiText("完整引用或字段身份存在歧义");
    case ModelReadComparisonReason::FileCoverage: return UiText("SCL 投影未证明此对象的完整范围");
    case ModelReadComparisonReason::OnlineCoverage: return UiText("在线服务或字段缺少完整读取证据");
    case ModelReadComparisonReason::InvalidValue: return UiText("字段格式不足以进行等值比较");
    case ModelReadComparisonReason::UnpairedField: return UiText("SCL 没有可对应的显式字段");
    }
    return {};
}

} // namespace

ModelReadDiscoveryView::ModelReadDiscoveryView(QWidget* parent) : QWidget(parent)
{
    auto* layout = new QVBoxLayout(this);
    m_guide = Caption(layout);
    m_source = Caption(layout);
    auto* range = new QHBoxLayout;
    m_low = new QLineEdit;
    m_high = new QLineEdit;
    m_low->setObjectName("ModelReadDiscoveryFirst");
    m_high->setObjectName("ModelReadDiscoveryLast");
    for (auto* edit : {m_low, m_high}) {
        edit->setMinimumHeight(28);
        edit->setMaxLength(15);
        range->addWidget(edit, 1);
        connect(edit, &QLineEdit::textChanged, this, [this] {
            m_preview.clear();
            m_started = m_invalid = false;
            Render();
        });
    }
    m_check = Action(range, "ModelReadDiscoveryPreview");
    layout->addLayout(range);
    auto* actions = new QHBoxLayout;
    m_start = Action(actions, "ModelReadDiscoveryStart");
    m_cancel = Action(actions, "ModelReadDiscoveryCancel");
    m_select = Action(actions, "ModelReadDiscoverySelect");
    actions->addStretch();
    layout->addLayout(actions);
    m_status = Caption(layout);
    m_status->setObjectName("ModelReadDiscoveryStatus");
    m_table = Table(layout, "ModelReadDiscoveryResults", 5);
    m_table->setColumnWidth(0, 130);
    m_table->setColumnWidth(1, 70);
    m_table->setColumnWidth(2, 105);
    m_table->setColumnWidth(3, 115);

    connect(m_table, &QTableWidget::itemSelectionChanged, this, [this] {
        m_select->setEnabled(!m_busy && !Active() && m_table->currentRow() >= 0);
    });
    connect(m_check, &QPushButton::clicked, this, [this] {
        m_preview = ModelReadDiscovery::Preview(m_draft, m_low->text().trimmed(), m_high->text().trimmed());
        m_invalid = m_preview.isEmpty();
        m_started = false;
        Render();
    });
    connect(m_start, &QPushButton::clicked, this, [this] {
        if (m_busy || m_preview.isEmpty())
            return;
        m_started = true;
        if (!m_service.Start(m_draft, m_low->text().trimmed(), m_high->text().trimmed())) {
            m_started = false;
            m_invalid = true;
            m_preview.clear();
            Render();
        }
    });
    connect(m_cancel, &QPushButton::clicked, &m_service, &ModelReadDiscovery::Cancel);
    connect(m_select, &QPushButton::clicked, this, [this] {
        const auto* ip = m_table->item(m_table->currentRow(), 0);
        if (ip && !Active() && !m_busy)
            emit TargetSelected(ip->text());
    });
    connect(&m_service, &ModelReadDiscovery::Changed, this, [this] {
        const bool active = Active();
        ReportUiTask(&m_service, "MMS discovery", active ? "Reading"
            : m_service.Canceled() ? "Cancelled" : m_service.Limited() ? "Partial" : "Completed",
            active ? std::function<void()>([this] { m_service.Cancel(); }) : std::function<void()>());
        if (isVisible())
            Render();
        emit ActivityChanged();
    });
    Retranslate();
}

void ModelReadDiscoveryView::SetContext(const ModelReadEndpoint& draft, bool busy)
{
    if (std::tie(draft.interfaceIndex, draft.source, draft.port, draft.timeoutMs)
        == std::tie(m_draft.interfaceIndex, m_draft.source, m_draft.port, m_draft.timeoutMs) && m_busy == busy)
        return;
    const bool changed = draft.interfaceIndex != m_draft.interfaceIndex || draft.source != m_draft.source
        || draft.port != m_draft.port || draft.timeoutMs != m_draft.timeoutMs;
    m_draft = draft;
    m_busy = busy;
    if (changed) {
        m_preview.clear();
        m_invalid = m_started = false;
    }
    if (isVisible())
        Render();
}

void ModelReadDiscoveryView::Render()
{
    const bool active = Active();
    const auto& rows = m_started ? m_service.Results() : m_preview;
    const int selection = m_table->currentRow();
    const QSignalBlocker blocked(m_table);
    m_table->clearContents();
    m_table->setRowCount(rows.size());
    int completed = 0;
    for (int index = 0; index < rows.size(); ++index) {
        const auto& row = rows[index];
        const auto& evidence = row.evidence;
        const bool tested = !evidence.id.isNull();
        completed += tested;
        const bool associated = evidence.state == ModelReadConnectState::ConnectedAndClosed;
        const auto pending = UiText("未探测");
        Populate(m_table, index, {row.endpoint.target, QString::number(row.endpoint.port),
            !tested ? pending : evidence.tcpMs >= 0 ? UiText("可达") : UiText("未确认"),
            !tested ? pending : associated ? UiText("已关联") : UiText("未确认"),
            !tested ? pending : evidence.directoryConfirmed ? UiText("IEC 61850 目录已确认") : UiText("未确认")});
        if (tested)
            m_table->item(index, 4)->setToolTip(QStringLiteral("%1 · %2 · %3")
                .arg(evidence.tcpMs).arg(evidence.mmsMs).arg(evidence.errorCode));
    }
    if (selection >= 0 && selection < rows.size())
        m_table->selectRow(selection);
    m_select->setEnabled(!active && !m_busy && selection >= 0 && selection < rows.size());
    const bool editing = !active && !m_busy;
    m_low->setEnabled(editing);
    m_high->setEnabled(editing);
    m_check->setEnabled(editing && m_draft.interfaceIndex > 0 && !m_low->text().trimmed().isEmpty());
    m_start->setEnabled(editing && !m_started && !m_preview.isEmpty());
    m_cancel->setEnabled(active);
    m_source->setText(m_draft.source.isEmpty() ? UiText("请先在已知地址选定实验网卡和源 IPv4。")
        : UiText("源 %1 · 端口 %2").arg(m_draft.source).arg(m_draft.port));
    if (m_started) {
        const QString status = active ? UiText("正在探测") : m_service.Canceled() ? UiText("已取消")
            : m_service.Limited() ? UiText("读取预算已用尽") : UiText("已完成");
        m_status->setText(status + QStringLiteral(" · %1 / %2").arg(completed).arg(rows.size()));
    } else if (m_invalid)
        m_status->setText(UiText("范围无效。请检查端点顺序、所选源网段与 32 个地址的上限。"));
    else if (!rows.isEmpty())
        m_status->setText(UiText("已预览 %1 个地址 · 每阶段最多 %2 ms · 总预算 60 秒").arg(rows.size()).arg(rows[0].endpoint.timeoutMs));
    else
        m_status->setText(UiText("等待预览"));
}

void ModelReadDiscoveryView::Retranslate()
{
    m_guide->setText(UiText("预览后仅对获准范围启动探测。每次最多 32 个地址，顺序执行。"));
    m_low->setAccessibleName(UiText("起始 IPv4"));
    m_high->setAccessibleName(UiText("结束 IPv4"));
    m_low->setPlaceholderText(UiText("起始 IPv4，例如 %1").arg(QStringLiteral("192.0.2.10")));
    m_high->setPlaceholderText(UiText("结束 IPv4，例如 %1（可留空）").arg(QStringLiteral("192.0.2.20")));
    m_low->setToolTip(UiText("填写所选网段的点分十进制 IPv4 地址。端口在「已知地址」设置，网段由网卡决定。"));
    m_high->setToolTip(UiText("填写同一网段内的结束地址。仅探测一个地址时留空。"));
    m_low->setAccessibleDescription(m_low->toolTip());
    m_high->setAccessibleDescription(m_high->toolTip());
    m_check->setText(UiText("预览范围"));
    m_start->setText(UiText("开始探测"));
    m_cancel->setText(UiText("取消"));
    m_select->setText(UiText("设为读取目标"));
    m_table->setHorizontalHeaderLabels({UiText("目标 IPv4"), UiText("端口"), UiText("TCP"),
        UiText("MMS"), UiText("目录证据")});
    Render();
}

void ModelReadDiscoveryView::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::LanguageChange)
        Retranslate();
}

void ModelReadDiscoveryView::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    Render();
}

ModelReadSclView::ModelReadSclView(QWidget* parent) : QWidget(parent)
{
    auto* layout = new QVBoxLayout(this);
    m_file = Caption(layout);
    auto* scope = new QHBoxLayout;
    m_scopes = new QComboBox;
    m_scopes->setObjectName("ModelReadSclScope");
    m_scopes->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_scopes->setMinimumHeight(28);
    scope->addWidget(m_scopes, 1);
    m_open = Action(scope, "ModelReadSclOpen");
    m_target = Action(scope, "ModelReadSclUseTarget");
    layout->addLayout(scope);
    auto* actions = new QHBoxLayout;
    m_category = new QComboBox;
    m_category->setObjectName("ModelReadSclCategory");
    m_category->setMinimumHeight(28);
    for (const auto* label : Categories)
        m_category->addItem(UiText(label));
    actions->addWidget(m_category);
    m_onlyDifferences = new QCheckBox;
    m_onlyDifferences->setObjectName("ModelReadSclDifferencesOnly");
    actions->addWidget(m_onlyDifferences, 1);
    m_compare = Action(actions, "ModelReadSclCompare");
    m_cancel = Action(actions, "ModelReadSclCancel");
    layout->addLayout(actions);
    m_status = Caption(layout);
    m_status->setObjectName("ModelReadSclStatus");
    m_table = Table(layout, "ModelReadSclRows", 4);
    m_table->setColumnWidth(0, 125);
    m_table->setColumnWidth(1, 260);
    m_table->setColumnWidth(2, 160);
    auto* pages = new QHBoxLayout;
    m_previous = Action(pages, "ModelReadSclPrev");
    m_next = Action(pages, "ModelReadSclNext");
    m_pageLabel = Caption(pages);
    layout->addLayout(pages);

    connect(m_open, &QPushButton::clicked, this, &ModelReadSclView::OpenScl);
    connect(m_target, &QPushButton::clicked, this, [this] {
        const auto* candidate = Scope();
        if (candidate && candidate->unique && !m_stale && !m_busy)
            emit TargetSelected(candidate->address);
    });
    connect(m_scopes, &QComboBox::currentIndexChanged, this, [this] { ClearComparison(); Render(); emit ScopeChanged(); });
    connect(m_category, &QComboBox::currentIndexChanged, this, [this] { m_page = 0; Render(); });
    connect(m_onlyDifferences, &QCheckBox::toggled, this, [this] { m_page = 0; Render(); });
    connect(m_previous, &QPushButton::clicked, this, [this] { --m_page; Render(); });
    connect(m_next, &QPushButton::clicked, this, [this] { ++m_page; Render(); });
    connect(m_compare, &QPushButton::clicked, this, &ModelReadSclView::Compare);
    connect(m_cancel, &QPushButton::clicked, this, [this] {
        if (m_compareCancel) {
            m_compareCancel->store(true);
            m_userCanceled = true;
            Render();
        }
    });
    connect(m_table, &QTableWidget::itemSelectionChanged, this, &ModelReadSclView::InspectSelection);
    connect(&m_scopeWorker, &QFutureWatcher<ModelReadSclCandidates>::finished, this, [this] {
        const bool current = m_scopeCancel && !m_scopeCancel->load();
        m_scopeCancel.reset();
        if (current && isVisible() && m_snapshot && !m_stale) {
            m_candidates = m_scopeWorker.result();
            m_loaded = true;
            Retranslate();
        } else if (isVisible()) {
            LoadCandidates();
        }
    });
    connect(&m_compareWorker, &QFutureWatcher<IndexedResult>::finished, this, [this] {
        const bool current = m_compareCancel && !m_compareCancel->load();
        m_compareCancel.reset();
        if (current && isVisible()) {
            m_result = m_compareWorker.result();
            m_compared = true;
        }
        if (isVisible())
            Render();
    });
    Retranslate();
}

ModelReadSclView::~ModelReadSclView()
{
    if (m_scopeCancel)
        m_scopeCancel->store(true);
    if (m_compareCancel)
        m_compareCancel->store(true);
}

const ModelReadSclScope* ModelReadSclView::Scope() const
{
    const int index = m_scopes->currentIndex() - 1;
    return index >= 0 && index < m_candidates.scopes.size() ? &m_candidates.scopes[index] : nullptr;
}

std::optional<ModelReadSclScope> ModelReadSclView::SelectedScope() const
{
    const auto* scope = Scope();
    return scope && !m_stale ? std::optional{*scope} : std::nullopt;
}

void ModelReadSclView::SetSnapshot(std::shared_ptr<const SclSnapshot> snapshot, bool stale)
{
    if (m_snapshot == snapshot && m_stale == stale)
        return;
    if (m_scopeCancel)
        m_scopeCancel->store(true);
    m_snapshot = std::move(snapshot);
    m_stale = stale;
    m_loaded = false;
    m_candidates = {};
    ClearComparison();
    {
        const QSignalBlocker block(m_scopes);
        m_scopes->setCurrentIndex(0);
    }
    Retranslate();
    if (isVisible())
        LoadCandidates();
}

void ModelReadSclView::SetOnline(const ModelReadConnectionEvidence& online, bool busy)
{
    if (m_online.id == online.id && m_online.model == online.model && m_busy == busy)
        return;
    if (m_online.id != online.id || m_online.model != online.model) {
        m_online = online;
        ClearComparison();
    }
    m_busy = busy;
    if (isVisible())
        Render();
}

void ModelReadSclView::LoadCandidates()
{
    if (!m_loaded && !m_scopeCancel && m_snapshot && !m_stale) {
        const auto canceled = std::make_shared<std::atomic_bool>(false);
        m_scopeCancel = canceled;
        m_scopeWorker.setFuture(QtConcurrent::run([snapshot = m_snapshot, canceled] {
            return ListModelReadSclScopes(*snapshot, *canceled);
        }));
        Render();
    }
}

void ModelReadSclView::Compare()
{
    const auto* scope = Scope();
    if (!scope || !scope->unique || !m_snapshot || m_stale || !m_online.model || m_compareCancel)
        return;
    ClearComparison();
    const auto canceled = std::make_shared<std::atomic_bool>(false);
    m_compareCancel = canceled;
    m_compareWorker.setFuture(QtConcurrent::run([snapshot = m_snapshot, online = m_online, selected = *scope, canceled] {
        IndexedResult result;
        result.model = CompareModelRead(*snapshot, online, selected, *canceled);
        for (int index = 0; index < result.model.rows.size() && !canceled->load(); ++index) {
            const auto& row = result.model.rows[index];
            result.all[int(row.category)].append(index);
            if (row.difference != ModelReadDifference::Same)
                result.differences[int(row.category)].append(index);
        }
        return result;
    }));
    Render();
}

void ModelReadSclView::ClearComparison()
{
    if (m_compareCancel)
        m_compareCancel->store(true);
    m_result = {};
    m_compared = m_userCanceled = false;
    m_page = 0;
}

const QVector<int>& ModelReadSclView::RowIndices() const
{
    const int index = qMax(0, m_category->currentIndex());
    return m_onlyDifferences->isChecked() ? m_result.differences[index] : m_result.all[index];
}

void ModelReadSclView::Render()
{
    const auto* scope = Scope();
    m_target->setEnabled(scope && scope->unique && !m_busy && !m_stale);
    const bool sameIp = scope && m_online.model && scope->address == m_online.endpoint.target;
    m_compare->setEnabled(sameIp && scope->unique && !m_stale && !m_busy && !m_compareCancel);
    m_cancel->setEnabled(m_compareCancel && !m_compareCancel->load());
    m_file->setText(m_snapshot ? UiText("当前文件 %1").arg(QFileInfo(m_snapshot->path).fileName())
        : UiText("请先打开要对照的 SCL 工程。"));
    if (m_stale)
        m_status->setText(UiText("SCL 文件已变更，请重新加载。"));
    else if (m_userCanceled)
        m_status->setText(UiText("已取消"));
    else if (m_compareCancel && !m_compareCancel->load())
        m_status->setText(UiText("正在对照"));
    else if (m_compared)
        m_status->setText((m_result.model.scopeMatched ? UiText("范围已匹配") : Explanation(ModelReadComparisonReason::Scope))
            + (m_result.model.limited ? QStringLiteral(" · ") + UiText("对照结果已达到行数上限") : QString{}));
    else if (m_scopeCancel && !m_scopeCancel->load())
        m_status->setText(UiText("正在提取 SCL 候选"));
    else if (m_loaded && m_candidates.scopes.isEmpty())
        m_status->setText(m_candidates.limited ? UiText("SCL 候选受到投影预算限制") : UiText("当前 SCL 没有可用的 IPv4 候选"));
    else if (scope && !scope->unique)
        m_status->setText(Explanation(ModelReadComparisonReason::Identity));
    else if (scope && !sameIp)
        m_status->setText(UiText("请先读取所选候选地址，再执行对照。"));
    else
        m_status->setText(m_candidates.limited ? UiText("SCL 候选受到投影预算限制") : UiText("选择 IED、访问点及服务器范围。"));

    const auto& rows = RowIndices();
    const int pageCount = qMax(1, int((rows.size() + PageSize - 1) / PageSize));
    m_page = qBound(0, m_page, pageCount - 1);
    const QSignalBlocker blocked(m_table);
    m_table->clearSelection();
    m_table->setCurrentCell(-1, -1);
    m_table->clearContents();
    const int first = m_page * PageSize;
    const int count = qMin(PageSize, int(rows.size()) - first);
    m_table->setRowCount(count);
    for (int index = 0; index < count; ++index) {
        const auto& row = m_result.model.rows[rows[first + index]];
        Populate(m_table, index, {Verdict(row.difference), row.reference
            + (row.field.isEmpty() ? QString{} : QStringLiteral("\n") + row.field), row.declared, row.observed});
    }
    m_previous->setEnabled(m_page > 0);
    m_next->setEnabled(m_page + 1 < pageCount);
    m_pageLabel->setText(QStringLiteral("%1 / %2 · %3").arg(m_page + 1).arg(pageCount).arg(rows.size()));
    InspectSelection();
}

void ModelReadSclView::InspectSelection()
{
    const auto* scope = Scope();
    const auto& rows = RowIndices();
    const int index = m_page * PageSize + m_table->currentRow();
    const auto* row = m_table->currentRow() >= 0 && index < rows.size() ? &m_result.model.rows[rows[index]] : nullptr;
    const auto identity = row ? row->reference : UiText("SCL 对照");
    QString evidence = scope ? QStringLiteral("%1 · %2 · %3\n%4\nSHA-256 %5")
        .arg(scope->iedName, scope->apName, scope->serverPath, scope->address, QString::fromLatin1(m_snapshot->analysis.sha256))
        : QString{};
    QString properties, source;
    if (row) {
        properties = Verdict(row->difference) + QStringLiteral("\n") + row->field + QStringLiteral("\n")
            + UiText("文件声明") + QStringLiteral("\n") + row->declared + QStringLiteral("\n")
            + UiText("在线观测") + QStringLiteral("\n") + row->observed;
        evidence += QStringLiteral("\n%1\n%2 · %3").arg(Explanation(row->reason),
            QString::fromLatin1(OnlineStatusKey(row->onlineStatus)), m_online.id.toString(QUuid::WithoutBraces));
    }
    const auto node = row ? row->node : scope ? scope->connectedAp : Scl::NoNode;
    if (node != Scl::NoNode && m_snapshot->analysis.source) {
        const int line = m_snapshot->analysis.document->nodes[node].source.line;
        const auto excerpt = m_snapshot->analysis.source->line(line);
        source = UiText("SCL 第 %1 行").arg(line) + QStringLiteral("\n") + excerpt.text;
        if (excerpt.truncated)
            source += UiText("原文预览已截断");
    }
    emit Detail(identity, properties, evidence, source);
}

void ModelReadSclView::Retranslate()
{
    m_scopes->setAccessibleName(UiText("SCL 范围"));
    const int current = m_scopes->currentIndex();
    const QSignalBlocker blocked(m_scopes);
    m_scopes->clear();
    m_scopes->addItem(UiText("选择 SCL 范围"));
    for (const auto& scope : m_candidates.scopes) {
        auto label = QStringLiteral("%1 / %2 · %3 · %4").arg(scope.iedName, scope.apName, scope.address, scope.subnet);
        if (!scope.unique)
            label += QStringLiteral(" · ") + UiText("歧义");
        m_scopes->addItem(label);
        m_scopes->setItemData(m_scopes->count() - 1, scope.serverPath, Qt::ToolTipRole);
    }
    m_scopes->setCurrentIndex(qBound(0, current, int(m_scopes->count()) - 1));
    m_category->setAccessibleName(UiText("分类"));
    for (int index = 0; index < int(OnlineCategory::Count); ++index)
        m_category->setItemText(index, UiText(Categories[index]));
    m_open->setText(UiText("打开 SCL 文件"));
    m_target->setText(UiText("设为读取目标"));
    m_compare->setText(UiText("执行对照"));
    m_cancel->setText(UiText("取消"));
    m_onlyDifferences->setText(UiText("隐藏相同项"));
    m_previous->setText(UiText("上一页"));
    m_next->setText(UiText("下一页"));
    m_table->setHorizontalHeaderLabels({UiText("状态"), UiText("完整引用及字段"), UiText("文件声明"), UiText("在线观测")});
    const int row = m_table->currentRow();
    Render();
    if (row >= 0 && row < m_table->rowCount())
        m_table->selectRow(row);
}

void ModelReadSclView::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    LoadCandidates();
    Render();
}

void ModelReadSclView::hideEvent(QHideEvent* event)
{
    if (m_scopeCancel)
        m_scopeCancel->store(true);
    if (m_compareCancel)
        m_compareCancel->store(true);
    QWidget::hideEvent(event);
}

void ModelReadSclView::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::LanguageChange)
        Retranslate();
}

} // namespace iec61850sim
