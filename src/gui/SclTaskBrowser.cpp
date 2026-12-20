#include "UiText.hpp"
#include "SclTaskBrowser.hpp"
#include "SclReferenceMenu.hpp"
#include "SclTableInteraction.hpp"
#include "SclUnitPresentation.hpp"
#include <QEvent>

#include <QAbstractTableModel>
#include <QFutureWatcher>
#include <QHeaderView>
#include <QScrollBar>
#include <QTableView>
#include <QtConcurrentRun>
#include <algorithm>
#include <utility>

namespace iec61850sim
{
namespace
{
QStringList Headers(SclTaskKind kind)
{
    switch (kind)
    {
    case SclTaskKind::Signal:
        return {UiText("对象名称"), UiText("对象描述（来源）"), UiText("对象引用"),
                UiText("类别"), QStringLiteral("CDC"), UiText("状态"),UiText("单位")};
    case SclTaskKind::Input:
    case SclTaskKind::GooseInput:
    case SclTaskKind::SvInput:
        return {UiText("内部地址"), UiText("接收证据"), UiText("声明来源"),
                QStringLiteral("serviceType"), UiText("接收装置"), UiText("APPID / 通信端点（候选单列）")};
    case SclTaskKind::Goose:
    case SclTaskKind::Sv:
        return {UiText("控制块"), UiText("发送装置 / 路径"),
                kind == SclTaskKind::Goose ? UiText("GOOSE 标识（appID / goID）") : QStringLiteral("smvID"),
                UiText("数据集"), UiText("成员数"), UiText("端点数"), UiText("明确接收声明"),
                QStringLiteral("APPID / MAC / VLAN")};
    case SclTaskKind::Finding:
        return {UiText("规则"), UiText("发现"), UiText("对象"), UiText("原文行")};
    }
    return {};
}
}

class SclTaskTableModel final : public QAbstractTableModel
{
public:
    using QAbstractTableModel::QAbstractTableModel;

    void Reset(std::shared_ptr<const SclSnapshot> snapshot, SclTaskKind kind, std::vector<SclTaskRow> rows = {})
    {
        beginResetModel();
        m_snapshot = std::move(snapshot);
        m_rows = std::move(rows);
        m_headers = Headers(kind);
        m_units.clear(); ++m_revision;
        m_cachedRow = -1;
        m_cells.clear();
        endResetModel();
    }

    int rowCount(const QModelIndex& parent = {}) const override { return parent.isValid() ? 0 : int(m_rows.size()); }
    int columnCount(const QModelIndex& parent = {}) const override { return parent.isValid() ? 0 : m_headers.size(); }
    QVariant headerData(int section, Qt::Orientation orientation, int role) const override
    {
        return orientation == Qt::Horizontal && role == Qt::DisplayRole ? UiHuman(m_headers.value(section)) : QVariant{};
    }
    QVariant data(const QModelIndex& index, int role) const override
    {
        if (!m_snapshot || !index.isValid() || (role != Qt::DisplayRole && role != Qt::ToolTipRole
            && role != SclTableInteraction::FullValueRole))
            return {};
        if (index.column() == 6 && m_rows[index.row()].kind == SclTaskKind::Signal) {
            const auto units = m_units.value(m_rows[index.row()].index);
            const auto value = m_units.contains(m_rows[index.row()].index) ? units.first : UiText("单位待查（可见行后台）");
            return role == Qt::ToolTipRole ? (value + '\n'+units.second).toHtmlEscaped() : value;
        }
        if (m_cachedRow != index.row())
        {
            m_cachedRow = index.row();
            const auto row = m_rows[index.row()];
            m_cells = SclTaskCells(*m_snapshot, row, true);
            m_descriptionLabel.clear();
            if (row.kind == SclTaskKind::Signal)
            {
                const auto& tasks = m_snapshot->tasks;
                const auto& definition = tasks.catalog.definitions[tasks.catalog.instances[row.index].definition];
                const auto source = tasks.signalDescriptionNodes[row.index];
                if (source != Scl::NoNode)
                    m_descriptionLabel = m_snapshot->analysis.document->nodes[source].name == "Val"
                        ? UiText("实例 dU") : source == definition.declaration
                            ? UiText("模板") : UiText("实例 desc");
                m_cells = {definition.path, source == Scl::NoNode ? QString{} : m_cells[0], m_cells[2],
                    m_cells[1], m_cells[3], m_cells[4].isEmpty() ? UiText("类型已解析") : m_cells[4]};
            }
        }
        auto cell = m_cells.value(index.column());
        if (role == SclTableInteraction::FullValueRole)
            return cell;
        if (m_rows[index.row()].kind == SclTaskKind::Signal && cell.size() > SclTableInteraction::PreviewLimit)
            cell = UiText("完整值 %1 字符（右键查看）").arg(cell.size());
        else if (index.column() == 1 && m_rows[index.row()].kind == SclTaskKind::Signal)
            cell = m_descriptionLabel.isEmpty() ? UiText("未声明描述")
                : cell + QStringLiteral("（%1）").arg(m_descriptionLabel);
        return role == Qt::ToolTipRole ? cell.toHtmlEscaped() : UiDisplayCell(m_headers.value(index.column()),cell);
    }

    quint64 Revision() const { return m_revision; }
    bool HasUnit(int record) const { return m_units.contains(record); }
    void SetUnit(int record,std::shared_ptr<const SclUnitPresentation> units) {
        const auto index = Locate({SclTaskKind::Signal,record}); if (!index.isValid()) return;
        if (m_units.size() >= 2000) {
            m_units.clear();
            if (rowCount()) emit dataChanged(this->index(0,6),this->index(rowCount()-1,6));
        }
        m_units.insert(record,{units ? units->summary : UiText("无单位证据"),units ? units->status : QString()});
        emit dataChanged(index.siblingAtColumn(6),index.siblingAtColumn(6));
    }
    std::optional<SclTaskRow> Row(const QModelIndex& index) const
    {
        return index.isValid() && index.row() < int(m_rows.size()) ? std::optional(m_rows[index.row()]) : std::nullopt;
    }

    QModelIndex Locate(SclTaskRow row) const
    {
        const auto found = std::lower_bound(m_rows.begin(), m_rows.end(), row.index,
            [](const auto& candidate, int id) { return candidate.index < id; });
        return found != m_rows.end() && found->kind == row.kind && found->index == row.index
            ? index(int(found - m_rows.begin()), 0) : QModelIndex{};
    }

private:
    QHash<int,QPair<QString,QString>> m_units;
    quint64 m_revision = 0;
    std::shared_ptr<const SclSnapshot> m_snapshot;
    QStringList m_headers;
    std::vector<SclTaskRow> m_rows;
    mutable int m_cachedRow = -1;
    mutable QStringList m_cells;
    mutable QString m_descriptionLabel;
};

SclTaskBrowser::SclTaskBrowser(QWidget* parent)
    : QObject(parent), m_view(new SclTaskPages(parent)), m_model(new SclTaskTableModel(this))
{
    m_view->SetModel(m_model);
    m_unitDelay.setSingleShot(true); m_unitDelay.setInterval(80);
    m_view->Table()->viewport()->installEventFilter(this);
    connect(&m_unitDelay,&QTimer::timeout,this,&SclTaskBrowser::QueryVisibleUnits);
    connect(m_view->Table()->verticalScrollBar(),&QScrollBar::valueChanged,this,[this] { ScheduleUnits(); });
    ConnectSclReferenceMenu(m_view->Table()->findChild<SclTableInteraction*>(), [this](const QModelIndex& index) {
        const auto row = m_model->Row(index);
        if (!m_snapshot || !row) return SclReferenceMenuContext{};
        SclReferenceRequest request;
        switch (row->kind) {
        case SclTaskKind::Signal:
            request.anchor = SclReferenceAnchor::Signal;
            request.record = row->index;
            break;
        case SclTaskKind::Goose: request.node = m_snapshot->tasks.goose[row->index].control; break;
        case SclTaskKind::Sv: request.node = m_snapshot->tasks.sv[row->index].control; break;
        case SclTaskKind::Finding: request.node = m_snapshot->analysis.findings[row->index].node; break;
        default:
            request.node = m_snapshot->tasks.inputs[row->index].node;
            request.control = m_snapshot->tasks.inputs[row->index].matchedStream;
            break;
        }
        return SclReferenceMenuContext{m_snapshot, std::move(request)};
    });
    m_delay.setInterval(160);
    m_delay.setSingleShot(true);
    connect(&m_delay, &QTimer::timeout, this, &SclTaskBrowser::RunFilter);
    connect(m_view, &SclTaskPages::ScopeChanged, this, &SclTaskBrowser::ScopeChanged);
    connect(m_view->VirtualView(),&SclVirtualCircuitView::FocusRequested,this,&SclTaskBrowser::ScopeChanged);
    connect(m_view, &SclTaskPages::PageChanged, this, [this](SclTaskPages::Page page) {
        m_page = page;
        m_signal.reset();
        Schedule();
        emit SignalPageChanged();
    });
    connect(m_view,&SclTaskPages::OpenVirtualRequested,this,[this]{
        SclVirtualRequest request;request.focus.ied=m_ied;request.direction=SclVirtualDirection::Incoming;
        if(m_page==SclTaskPages::Goose || m_page==SclTaskPages::SampledValues){
            request.service=m_page==SclTaskPages::Goose?SclVirtualService::Goose:SclVirtualService::Sv;
            request.kind=m_inputs?SclVirtualPageKind::Inputs:SclVirtualPageKind::Outputs;
            request.direction=m_inputs?SclVirtualDirection::Incoming:SclVirtualDirection::Outgoing;
        } else if(m_page==SclTaskPages::Connections){request.kind=SclVirtualPageKind::Relations;request.direction=SclVirtualDirection::Either;
            const auto loc=m_view->ConnectionsView()->CurrentLocation(); request.key.control=loc.control; request.key.input=loc.input;request.receiver.ied=loc.receiver;
            if(m_ied!=Scl::NoNode && loc.receiver==m_ied)request.direction=SclVirtualDirection::Incoming;
            else if(m_snapshot && loc.control!=Scl::NoNode && m_snapshot->browse.iedOwners[loc.control]==m_ied)request.direction=SclVirtualDirection::Outgoing;
            if(loc.service=="GOOSE") request.service=SclVirtualService::Goose; else if(loc.service=="SV") request.service=SclVirtualService::Sv;
        }
        if(m_snapshot) if(const auto row=m_model->Row(m_view->Table()->currentIndex())) {
            if(row->kind==SclTaskKind::Goose) request.key.control=m_snapshot->tasks.goose[row->index].control;
            else if(row->kind==SclTaskKind::Sv) request.key.control=m_snapshot->tasks.sv[row->index].control;
            else if(row->kind==SclTaskKind::Input || row->kind==SclTaskKind::GooseInput || row->kind==SclTaskKind::SvInput)
                request.key.input=m_snapshot->tasks.inputs[row->index].node;
        }
        emit OpenVirtualRequested(request);
    });
    connect(m_view, &SclTaskPages::DirectionChanged, this, [this](bool inputs) {
        m_inputs = inputs;
        m_signal.reset();
        Schedule();
        emit SignalPageChanged();
    });
    connect(m_view, &SclTaskPages::FilterChanged, this, [this](const QString& text) {
        m_filter = text.trimmed();
        Schedule();
    });
    connect(m_view, &SclTaskPages::Selected, this, &SclTaskBrowser::SelectRow);
    connect(m_view->ConnectionsView(), &SclConnectionView::ScopeChanged, this, &SclTaskBrowser::ScopeChanged);
    connect(m_view->ConnectionsView(), &SclConnectionView::OpenEvidence, this, [this](int node) {
        emit OpenEvidence(node, -1);
    });
    connect(m_view->PublicationView(), &SclConnectionView::OpenEvidence, this, [this](int node) {
        emit OpenEvidence(node, -1);
    });
    connect(m_view, &SclTaskPages::OpenSource, this, [this] {
        if (IsSignalPage())
        {
            OpenSignalEvidence(0);
            return;
        }
        const int item = m_view->EvidenceIndex();
        if (item < 0 || item >= int(m_detail.evidence.size()))
            return;
        const auto row = m_model->Row(m_view->Table()->currentIndex());
        emit OpenEvidence(m_detail.evidence[item].node,
            row && row->kind == SclTaskKind::Finding ? row->index : -1);
    });
}

SclTaskBrowser::~SclTaskBrowser()
{
    Cancel();
}

void SclTaskBrowser::Cancel()
{
    m_unitDelay.stop(); m_unitPending = false;
    if (m_unitControl) m_unitControl->cancelled = true;
    m_unitControl.reset();
    m_delay.stop();
    if (m_query)
        m_query->cancelled = true;
    if (m_selection)
        m_selection->cancelled = true;
    m_query.reset();
    m_selection.reset();
}

void SclTaskBrowser::SetSnapshot(std::shared_ptr<const SclSnapshot> snapshot)
{
    m_resumeLocation.reset();
    Cancel();
    m_snapshot = std::move(snapshot);
    m_signal.reset();
    m_ied = Scl::NoNode;
    m_filter.clear();
    m_inputs = false;
    m_restore.reset();
    QList<QPair<int, QString>> options{{Scl::NoNode, UiText("整个工程")}};
    if (m_snapshot)
    {
        const auto& doc = *m_snapshot->analysis.document;
        for (auto ied : m_snapshot->browse.ieds)
        {
            auto label = doc.attribute(ied, QStringLiteral("name")).left(256);
            const auto desc = doc.attribute(ied, QStringLiteral("desc")).left(128);
            if (!desc.isEmpty())
                label += QStringLiteral(" · ") + desc;
            options.push_back({ied, label});
        }
        const auto& analysis = m_snapshot->analysis;
        QStringList rules;
        rules << UiText("规则集 %1 · SHA-256 %2").arg(analysis.ruleSetVersion, QString::fromLatin1(analysis.sha256));
        for (const auto& coverage : analysis.coverage)
        {
            QString state;
            switch (coverage.state)
            {
            case Scl::Coverage::Executed: state = UiText("已执行"); break;
            case Scl::Coverage::NotApplicable: state = UiText("不适用"); break;
            case Scl::Coverage::Blocked: state = UiText("受前置检查阻断"); break;
            case Scl::Coverage::NotImplemented: state = UiText("未执行"); break;
            }
            rules << UiText("%1 · %2 · 检查 %3 · 覆盖受限 %4")
                .arg(coverage.id, state).arg(coverage.evaluated).arg(coverage.limited);
        }
        rules << UiText("工程点表完整性 · 未执行（需要外部基准）");
        m_view->SetCoverage(UiText("XML 已读取 · 内部一致性按规则集 %1 检查\n"
            "全工程 %2 条发现 · 完整 XSD 未执行 · 工程点表完整性未执行")
            .arg(analysis.ruleSetVersion).arg(analysis.findings.size()), rules.join('\n'));
    }
    else
        m_view->SetCoverage(UiText("尚无可检查的快照。"), {});
    m_view->SetScopeOptions(options, m_ied);
    m_view->SetFilterText({});
    m_view->SetInputDirection(false);
    m_view->SetPage(SclTaskPages::Overview);
    m_view->ConnectionsView()->SetContext(m_snapshot, m_ied);
    m_view->PublicationView()->SetContext(m_snapshot, m_ied);
    m_view->MmsView()->SetContext(m_snapshot, m_ied);
    m_view->VirtualView()->SetContext(m_snapshot,m_ied);
    UpdateOverview();
    Schedule();
}

void SclTaskBrowser::SetScope(Scl::NodeId ied)
{
    if (m_ied == ied)
        return;
    m_ied = ied;
    m_signal.reset();
    m_view->SetScope(ied);
    m_view->ConnectionsView()->SetContext(m_snapshot, m_ied);
    m_view->PublicationView()->SetContext(m_snapshot, m_ied);
    m_view->MmsView()->SetContext(m_snapshot, m_ied);
    m_view->VirtualView()->SetContext(m_snapshot,m_ied);
    UpdateOverview();
    Schedule();
}

SclTaskBrowser::Location SclTaskBrowser::CurrentLocation() const
{
    auto* table = m_view->Table();
    const int top = table->rowAt(0);
    return {m_page, m_filter, m_inputs, IsSignalPage() ? m_signal : m_model->Row(table->currentIndex()),
        table->verticalScrollBar()->value(), m_view->ConnectionsView()->CurrentLocation(),
        m_model->Row(m_model->index(top, 0)), top < 0 ? 0 : -table->rowViewportPosition(top),
        m_view->PublicationView()->CurrentLocation(), m_view->MmsView()->CurrentLocation(),m_view->VirtualView()->CurrentLocation()};
}

void SclTaskBrowser::Suspend()
{
    if(m_snapshot && (m_query || m_selection || m_delay.isActive()))
        m_resumeLocation=m_restore ? m_restore : std::optional(CurrentLocation());
    Cancel();
    m_view->VirtualView()->Cancel();
}
void SclTaskBrowser::Resume()
{
    if(IsVirtualPage()) m_view->VirtualView()->Resume();
    if(m_resumeLocation && m_snapshot && m_view->isVisible()) {
        const auto location=std::exchange(m_resumeLocation,std::nullopt);
        RestoreLocation(*location);
    }
}

void SclTaskBrowser::RestoreLocation(const Location& location)
{
    m_resumeLocation.reset();
    m_filter = location.filter;
    m_inputs = location.inputs;
    m_view->SetFilterText(m_filter);
    m_view->SetInputDirection(m_inputs);
    m_view->SetPage(location.page);
    Schedule();
    m_restore = location;
    m_signal = IsSignalPage() ? location.row : std::nullopt;
    PresentSignal(m_signal ? UiText("正在恢复信号…") : QString{});
    emit SignalPageChanged();
    if (location.page == SclTaskPages::Connections)
        m_view->ConnectionsView()->RestoreLocation(location.connection);
    if (location.page == SclTaskPages::Mms) m_view->MmsView()->RestoreLocation(location.mms);
    if (location.page == SclTaskPages::VirtualCircuits) m_view->VirtualView()->RestoreLocation(location.virtualCircuit);
}

bool SclTaskBrowser::IsSignalPage() const
{
    return m_page == SclTaskPages::Signals && !m_inputs;
}

bool SclTaskBrowser::IsPublicationPage() const
{
    return !m_inputs && (m_page == SclTaskPages::Goose || m_page == SclTaskPages::SampledValues);
}

QString SclTaskBrowser::SignalPath() const
{
    return m_snapshot && IsSignalPage() && m_signal ? SclTaskCells(*m_snapshot, *m_signal, true).value(2) : QString{};
}

void SclTaskBrowser::LocateSignal()
{
    if (!IsSignalPage() || !m_signal)
        return;
    const auto index = m_model->Locate(*m_signal);
    if (index.isValid())
    {
        m_view->Table()->setCurrentIndex(index);
        m_view->Table()->scrollTo(index, QAbstractItemView::PositionAtCenter);
        m_view->Table()->setFocus();
    }
    else if (!m_filter.isEmpty())
    {
        m_filter.clear();
        m_view->SetFilterText({});
        Schedule();
    }
}

void SclTaskBrowser::OpenSignalEvidence(int index)
{
    if (IsSignalPage() && m_signal && index >= 0 && index < int(m_detail.evidence.size()))
    {
        const auto& evidence = m_detail.evidence[index];
        emit OpenSignalSource(evidence.node, evidence.label);
    }
}

void SclTaskBrowser::PresentSignal(const QString& message)
{
    if (!IsSignalPage())
        return;
    auto html = message.toHtmlEscaped();
    if (html.isEmpty() && m_signal)
    {
        const auto field = [](const QString& text) { return UiHumanLines(text).toHtmlEscaped().replace('\n', QStringLiteral("<br>")); };
        const auto link = [](int index) { return UiText(" <a href='%1'>原文</a>").arg(index); };
        html += UiText("<h4>对象信息</h4>");
        for (const auto& group : m_detail.descriptions)
        {
            if (!group.label.isEmpty())
                html += QStringLiteral("<b>%1</b><br>").arg(field(group.label));
            for (const auto& item : group.projection.fields)
            {
                const auto label = group.label + SclDescriptionLabel(item.source);
                const auto value = SclDescriptionText(item);
                html += field(SclDescriptionLabel(item.source))+"  "+(value.size()>4096?UiText("完整值 %1 字符，请查看原文").arg(value.size()):UiRawHtml(value));
                const auto found = std::find_if(m_detail.evidence.cbegin(), m_detail.evidence.cend(),
                    [&](const auto& entry) { return entry.node == item.node && entry.label == label; });
                if (found != m_detail.evidence.cend())
                    html += link(int(found - m_detail.evidence.cbegin()));
                html += QStringLiteral("<br>");
            }
        }
        html += UiText("<h4>技术字段</h4>") + field(m_detail.signalFields.join('\n').left(12000));
        html += UiText("<h4>通信使用</h4>") + field(m_detail.signalUsage.join('\n').left(12000));
        if (!m_detail.evidence.empty())
        {
            html += UiText("<h4>文件依据</h4>");
            for (int i = 0; i < int(m_detail.evidence.size()); ++i)
                html += field(m_detail.evidence[i].label) + link(i) + QStringLiteral("<br>");
        }
    }
    emit SignalDetailChanged(SignalPath(), html);
}

SclTaskKind SclTaskBrowser::Kind() const
{
    switch (m_page)
    {
    case SclTaskPages::Goose: return m_inputs ? SclTaskKind::GooseInput : SclTaskKind::Goose;
    case SclTaskPages::SampledValues: return m_inputs ? SclTaskKind::SvInput : SclTaskKind::Sv;
    case SclTaskPages::Checks: return SclTaskKind::Finding;
    default: return m_inputs ? SclTaskKind::Input : SclTaskKind::Signal;
    }
}

void SclTaskBrowser::Schedule()
{
    Cancel();
    m_restore.reset();
    m_view->PublicationView()->SetPublication(Scl::NoNode);
    m_detail = {};
    m_model->Reset({}, Kind());
    m_view->SetEvidence({});
    m_view->SetDetail({}, false);
    PresentSignal(m_signal ? UiText("正在检查筛选范围…") : QString{});
    if (!m_snapshot || m_page == SclTaskPages::Overview || m_page == SclTaskPages::Connections || m_page == SclTaskPages::Mms || m_page == SclTaskPages::VirtualCircuits)
        return;
    m_view->SetStatus(UiText("正在准备当前范围…"));
    m_delay.start();
}

void SclTaskBrowser::RunFilter()
{
    if(!m_view->isVisible()) { m_resumeLocation=m_restore ? m_restore : std::optional(CurrentLocation()); return; }
    const auto snapshot = m_snapshot;
    const auto kind = Kind();
    const auto ied = m_ied;
    const auto filter = m_filter;
    const auto task = m_query = std::make_shared<Scl::TaskControl>();
    auto* watcher = new QFutureWatcher<std::optional<std::vector<SclTaskRow>>>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher, snapshot, kind, task] {
        watcher->deleteLater();
        if (m_query != task || m_snapshot != snapshot)
            return;
        m_query.reset();
        auto rows = watcher->future().takeResult();
        if (!rows)
        {
            m_view->SetStatus(UiText("无法完成当前范围查询。"));
            PresentSignal(UiText("无法完成当前范围查询。"));
            return;
        }
        const auto count = rows->size();
        m_model->Reset(snapshot, kind, std::move(*rows));
        ScheduleUnits();
        auto* header = m_view->Table()->horizontalHeader();
        header->setSectionResizeMode(QHeaderView::Interactive);
        const bool signalOrInput = kind == SclTaskKind::Signal || kind == SclTaskKind::Input
            || kind == SclTaskKind::GooseInput || kind == SclTaskKind::SvInput;
        const int flexible = kind == SclTaskKind::Signal ? 1 : signalOrInput ? 2 : 1;
        header->setSectionResizeMode(flexible, QHeaderView::Stretch);
        if (kind == SclTaskKind::Signal)
        {
            header->resizeSection(0, 105);
            header->resizeSection(2, 235);
            header->resizeSection(3, 120);
            header->resizeSection(4, 60);
            header->resizeSection(5, 90);
            header->resizeSection(6, 135);
        }
        m_view->SetStatus(count ? UiText("%1 条").arg(count)
            : m_filter.isEmpty() ? (kind == SclTaskKind::Finding
                ? UiText("当前范围没有已执行规则的发现。")
                : UiText("当前范围没有可展示的条目。"))
                : UiText("筛选结果为空，可清除筛选。"));
        if (!m_restore && IsSignalPage() && m_signal)
        {
            const auto index = m_model->Locate(*m_signal);
            if (index.isValid())
                m_view->Table()->setCurrentIndex(index);
            else
                PresentSignal(UiText("所选信号被当前筛选遮挡。可清除筛选并定位。"));
        }
        if (m_restore)
        {
            const auto location = std::exchange(m_restore, std::nullopt);
            if (location->row)
            {
                const auto index = m_model->Locate(*location->row);
                if (index.isValid())
                {
                    m_view->Table()->setCurrentIndex(index);
                    if (location->publication.control != Scl::NoNode
                        && m_view->PublicationView()->CurrentLocation().control == location->publication.control)
                        m_view->PublicationView()->SetPublication(location->publication.control, location->publication);
                }
                else
                {
                    m_view->SetStatus(UiText("当前范围或筛选条件遮挡了原条目。"));
                    PresentSignal(UiText("所选信号被当前筛选遮挡。可清除筛选并定位。"));
                }
            }
            auto* table = m_view->Table();
            const auto top = location->top ? m_model->Locate(*location->top) : QModelIndex{};
            if (kind == SclTaskKind::Signal && top.isValid())
            {
                table->scrollTo(top, QAbstractItemView::PositionAtTop);
                table->verticalScrollBar()->setValue(table->verticalScrollBar()->value()
                    + qMin(location->topOffset, table->rowHeight(top.row()) - 1));
            }
            else
                table->verticalScrollBar()->setValue(location->scroll);
        }
    });
    watcher->setFuture(QtConcurrent::run([snapshot, kind, ied, filter, task]
        () -> std::optional<std::vector<SclTaskRow>> {
        try { return FilterSclTaskRows(*snapshot, kind, ied, filter, task.get()); }
        catch (const Scl::TaskCancelled&) { return std::nullopt; }
        catch (const std::exception&) { return std::nullopt; }
    }));
}

void SclTaskBrowser::SelectRow(const QModelIndex& row)
{
    if (m_selection)
        m_selection->cancelled = true;
    m_selection.reset();
    m_detail = {};
    m_view->SetEvidence({});
    const auto item = m_model->Row(row);
    const auto snapshot = m_snapshot;
    if (!item || !snapshot)
    {
        m_view->SetDetail({}, false);
        return;
    }
    if (item->kind == SclTaskKind::Goose || item->kind == SclTaskKind::Sv)
    {
        const auto& streams = item->kind == SclTaskKind::Goose ? snapshot->tasks.goose : snapshot->tasks.sv;
        m_view->SetDetail({}, false);
        m_view->PublicationView()->SetPublication(streams[item->index].control);
        return;
    }
    if (IsSignalPage())
    {
        const bool changed = !m_signal || m_signal->index != item->index;
        m_signal = item;
        PresentSignal(UiText("正在加载所选信号…"));
        if (changed && !m_restore)
            emit SignalSelectionChanged();
    }
    m_view->SetDetail(UiText("正在查找文件依据…"), false);
    const auto task = m_selection = std::make_shared<Scl::TaskControl>();
    auto* watcher = new QFutureWatcher<std::optional<SclTaskDetail>>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher, snapshot, task] {
        watcher->deleteLater();
        if (m_selection != task || m_snapshot != snapshot)
            return;
        m_selection.reset();
        auto result = watcher->future().takeResult();
        if (!result)
        {
            m_view->SetDetail(UiText("无法展开当前条目的文件依据。"), false);
            PresentSignal(UiText("无法加载所选信号详情。"));
            return;
        }
        m_detail = std::move(*result);
        QStringList labels;
        for (const auto& entry : m_detail.evidence)
            labels << entry.label;
        m_view->SetEvidence(labels);
        m_view->SetDetail(m_detail.text, !labels.empty());
        PresentSignal();
    });
    watcher->setFuture(QtConcurrent::run([snapshot, item, task]() -> std::optional<SclTaskDetail> {
        try { return DescribeSclTaskRow(*snapshot, *item, task.get()); }
        catch (const Scl::TaskCancelled&) { return std::nullopt; }
        catch (const std::exception&) { return std::nullopt; }
    }));
}

bool SclTaskBrowser::eventFilter(QObject* object, QEvent* event)
{
    if (object == m_view->Table()->viewport()) {
        if (event->type() == QEvent::Hide) {
            if (m_unitControl) m_unitControl->cancelled = true;
            m_unitDelay.stop();
        } else if (event->type() == QEvent::Show || event->type() == QEvent::Resize || event->type() == QEvent::Paint)
            ScheduleUnits();
    }
    return QObject::eventFilter(object,event);
}
void SclTaskBrowser::ScheduleUnits()
{
    if (IsSignalPage() && m_snapshot && m_view->Table()->isVisible() && !m_unitDelay.isActive()) m_unitDelay.start();
}
void SclTaskBrowser::QueryVisibleUnits()
{
    if (!IsSignalPage() || !m_snapshot || !m_view->Table()->isVisible()) return;
    if (m_unitRunning) { m_unitPending = true; return; }
    std::vector<int> records;
    auto* table = m_view->Table();
    int first = table->rowAt(0); if (first < 0) first = 0;
    for (int row = first; row < m_model->rowCount() && records.size() < 200; ++row) {
        if (table->rowViewportPosition(row) > table->viewport()->height()) break;
        const auto identity = m_model->Row(m_model->index(row,0));
        if (identity && !m_model->HasUnit(identity->index)) records.push_back(identity->index);
    }
    if (records.empty()) return;
    const auto snapshot = m_snapshot; const auto revision = m_model->Revision(); const auto ied = m_ied;
    const auto control = m_unitControl = std::make_shared<Scl::TaskControl>(); m_unitRunning = true;
    using Results = std::vector<std::pair<int,std::shared_ptr<const SclUnitPresentation>>>;
    auto* watcher = new QFutureWatcher<Results>(this);
    connect(watcher,&QFutureWatcherBase::finished,this,[this,watcher,snapshot,revision,ied,control] {
        auto values = watcher->result(); watcher->deleteLater(); m_unitRunning = false;
        if (m_unitControl == control && !control->cancelled && m_snapshot == snapshot && m_ied == ied
            && m_model->Revision() == revision && IsSignalPage() && m_view->Table()->isVisible())
            for (auto& [record,value] : values) m_model->SetUnit(record,std::move(value));
        if (m_unitPending) { m_unitPending = false; ScheduleUnits(); }
    });
    watcher->setFuture(QtConcurrent::run([snapshot,records,control]() -> Results {
        Results out;
        try {
            int budget = 100000;
            for (const auto record : records) {
                Scl::checkpoint(control.get()); const auto& instance = snapshot->tasks.catalog.instances[record];
                SclMmsRequest target; target.kind = SclMmsQueryKind::ObjectEvidence;
                target.key.kind = SclMmsRecordKind::Signal; target.key.record = record; target.key.node = instance.logicalNode;
                target.key.field = snapshot->tasks.catalog.definitions[instance.definition].path;
                out.emplace_back(record,DescribeSclUnits(*snapshot,target,control.get(),budget));
            }
        } catch (const Scl::TaskCancelled&) { return {}; }
        catch (const std::exception&) { return {}; }
        return out;
    }));
}

void SclTaskBrowser::UpdateOverview()
{
    if (!m_snapshot)
    {
        m_view->SetOverview(UiText("打开 SCL 文件以查阅装置信号及通信声明。"));
        return;
    }
    const auto& index = m_snapshot->tasks;
    const auto scope = index.signalsByIed.constFind(m_ied);
    const auto count = m_ied == Scl::NoNode ? index.catalog.instances.size()
        : scope == index.signalsByIed.cend() ? 0 : scope->size();
    QString overview = UiText("当前范围 · %1 个对象路径\n"
        "信号查阅提供对象分类建议及数据集用法。GOOSE 和 SV 提供发送配置、原始成员和有证据的接收关系。"
        "\n文件检查提供现有规则的发现和原文位置。").arg(count);
    if (index.catalog.limited || index.relationsLimited)
        overview += UiText("\n部分目录达到资源上限，当前结果覆盖受限。");
    if (index.catalog.unresolvedLogicalNodes)
        overview += UiText("\n全工程 %1 个逻辑节点未解析到唯一类型。").arg(index.catalog.unresolvedLogicalNodes);
    m_view->SetOverview(overview);
}
}
