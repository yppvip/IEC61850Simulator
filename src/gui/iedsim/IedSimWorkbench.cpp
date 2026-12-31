#include "IedSimWorkbench.hpp"
#include "UiText.hpp"
#include "ObservationService.hpp"
#include "SclTableInteraction.hpp"
#include <QApplication>
#include <QAbstractItemModel>
#include <QCheckBox>
#include <QComboBox>
#include <QFileDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTabWidget>
#include <QTableView>
#include <QTreeView>
#include <QTimer>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <algorithm>
#include <limits>
#include <type_traits>

namespace iec61850sim {
using namespace iedsim;
namespace {
QString ValueText(const Value& value)
{
    return std::visit([](const auto& item) -> QString {
        using T = std::decay_t<decltype(item)>;
        if constexpr (std::is_same_v<T, std::monostate>) return {};
        else if constexpr (std::is_same_v<T, bool>) return item ? QStringLiteral("true") : QStringLiteral("false");
        else if constexpr (std::is_same_v<T, QString>) return item;
        else if constexpr (std::is_same_v<T, QDateTime>) return item.toUTC().toString(Qt::ISODateWithMs);
        else if constexpr (std::is_same_v<T, Quality>) return QString::number(item.bits);
        else if constexpr (std::is_floating_point_v<T>) return QString::number(item, 'g', std::numeric_limits<T>::max_digits10);
        else return QString::number(item);
    }, value);
}
QString SourceText(ValueSource source)
{
    switch (source) {
    case ValueSource::Missing: return UiText("未初始化");
    case ValueSource::Instance: return UiText("实例");
    case ValueSource::Template: return UiText("模板");
    case ValueSource::Scenario: return UiText("场景");
    case ValueSource::Manual: return UiText("手动");
    case ValueSource::Fixed: return UiText("固定值");
    case ValueSource::Mms: return "MMS";
    case ValueSource::Control: return UiText("控制反馈");
    case ValueSource::Generator: return UiText("生成器");
    }
    return {};
}
QString YesNo(bool value) { return value ? UiText("是") : UiText("否"); }
QLabel* Label(const char* text = "")
{
    auto* label = new QLabel(UiText(text));
    label->setProperty("IedSimText", text); label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true); label->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    return label;
}
QLabel* FormLabel(const char* text)
{
    auto* label = Label(text);
    label->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);
    label->setMinimumWidth(65);
    label->setMaximumWidth(150);
    return label;
}
QPushButton* Button(const char* name, const char* text)
{
    auto* button = new QPushButton(UiText(text)); button->setObjectName(name);
    button->setProperty("IedSimText", text); button->setMinimumHeight(28); return button;
}
QCheckBox* Check(const char* name, const char* text)
{
    auto* check = new QCheckBox(UiText(text)); check->setObjectName(name);
    check->setProperty("IedSimText", text); check->setMinimumHeight(28); return check;
}
QLineEdit* Line(const char* name, int limit = 2048)
{
    auto* line = new QLineEdit; line->setObjectName(name); line->setMaxLength(limit);
    line->setMinimumHeight(28); line->setMinimumWidth(0); return line;
}
QScrollArea* Scroll(QWidget* content)
{
    auto* area = new QScrollArea; area->setFrameShape(QFrame::NoFrame);
    area->setWidgetResizable(true); area->setWidget(content); area->setMinimumSize(0, 0); return area;
}
void Actions(QVBoxLayout* layout, std::initializer_list<QWidget*> widgets)
{
    auto* row = new QHBoxLayout;
    for (auto* widget : widgets) row->addWidget(widget);
    row->addStretch(); layout->addLayout(row);
}
}

// Bounded result pages, preserving selection on value-only changes.
class IedSimRows final : public QAbstractTableModel {
public:
    explicit IedSimRows(QObject* parent) : QAbstractTableModel(parent) {}
    int rowCount(const QModelIndex& parent = {}) const override { return parent.isValid() ? 0 : int(m_rows.size()); }
    int columnCount(const QModelIndex& parent = {}) const override { return parent.isValid() ? 0 : int(m_headers.size()); }
    QVariant data(const QModelIndex& index, int role) const override {
        if (!index.isValid() || index.row() >= m_rows.size()) return {};
        const auto value = m_rows[index.row()].value(index.column());
        if (role == Qt::DisplayRole) return value.size() > SclTableInteraction::PreviewLimit ? value.left(SclTableInteraction::PreviewLimit) + QChar(0x2026) : value;
        if (role == Qt::ToolTipRole || role == SclTableInteraction::FullValueRole) return value;
        return {};
    }
    QVariant headerData(int section, Qt::Orientation orientation, int role) const override {
        if (orientation == Qt::Horizontal && role == Qt::DisplayRole) return m_headers.value(section);
        return {};
    }
    void Headers(QStringList headers) {
        if (m_headers.size() != headers.size()) { beginResetModel(); m_headers = std::move(headers); endResetModel(); }
        else { m_headers = std::move(headers); emit headerDataChanged(Qt::Horizontal, 0, m_headers.size() - 1); }
    }
    void Rows(QVector<QStringList> rows) {
        if (rows == m_rows) return;
        bool sameKeys = rows.size() == m_rows.size();
        for (int i = 0; sameKeys && i < rows.size(); ++i) sameKeys = rows[i].value(0) == m_rows[i].value(0);
        if (!sameKeys) { beginResetModel(); m_rows = std::move(rows); endResetModel(); }
        else { m_rows = std::move(rows); if (!m_rows.isEmpty()) emit dataChanged(index(0, 0), index(m_rows.size() - 1, m_headers.size() - 1)); }
    }
private:
    QStringList m_headers;
    QVector<QStringList> m_rows;
};

class IedSimTree final : public QAbstractItemModel {
public:
    explicit IedSimTree(QObject* parent) : QAbstractItemModel(parent) {}
    void Set(std::shared_ptr<const Model> model) { beginResetModel(); m_model = std::move(model); endResetModel(); }
    int Node(const QModelIndex& index) const { return index.isValid() ? int(index.internalId()) - 1 : -1; }
    QModelIndex index(int row, int column, const QModelIndex& parent = {}) const override {
        if (!m_model || column || row < 0) return {};
        const auto& children = parent.isValid() ? m_model->tree[Node(parent)].children : m_model->roots;
        return row < children.size() ? createIndex(row, column, quintptr(children[row] + 1)) : QModelIndex{};
    }
    QModelIndex parent(const QModelIndex& child) const override {
        if (!m_model || !child.isValid()) return {};
        const int parent = m_model->tree[Node(child)].parent;
        if (parent < 0) return {};
        const int grandparent = m_model->tree[parent].parent;
        const auto& siblings = grandparent < 0 ? m_model->roots : m_model->tree[grandparent].children;
        return createIndex(int(siblings.indexOf(parent)), 0, quintptr(parent + 1));
    }
    int rowCount(const QModelIndex& parent = {}) const override {
        if (!m_model || parent.column() > 0) return 0;
        return parent.isValid() ? m_model->tree[Node(parent)].children.size() : m_model->roots.size();
    }
    int columnCount(const QModelIndex& = {}) const override { return 1; }
    QVariant data(const QModelIndex& index, int role) const override {
        if (!m_model || !index.isValid()) return {};
        const auto& node = m_model->tree[Node(index)];
        if (role == Qt::DisplayRole) return node.name;
        if (role == Qt::ToolTipRole || role == SclTableInteraction::FullValueRole)
            return node.slot >= 0 ? m_model->fields[node.slot].key : node.name;
        return {};
    }
private:
    std::shared_ptr<const Model> m_model;
};

namespace {
QTableView* Table(const char* name, IedSimRows*& rows)
{
    auto* table = new QTableView; table->setObjectName(name); rows = new IedSimRows(table); table->setModel(rows);
    table->setSelectionBehavior(QAbstractItemView::SelectRows); table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers); table->setAlternatingRowColors(true);
    table->setWordWrap(true); table->setTextElideMode(Qt::ElideNone);
    table->verticalHeader()->setDefaultSectionSize(26); table->verticalHeader()->setMinimumSectionSize(26);
    table->horizontalHeader()->setStretchLastSection(true); table->setMinimumSize(0, 90);
    auto* interaction = new SclTableInteraction(table); interaction->SetModel(rows); interaction->SetEnabled(true);
    return table;
}
}

IedSimWorkbench::IedSimWorkbench(QWidget* parent) : QWidget(parent), m_session(new WorkbenchSession(this))
{
    setObjectName("IedSimWorkbench"); setMinimumSize(0, 0); setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    auto* outer = new QVBoxLayout(this); outer->setContentsMargins(6, 4, 6, 4); outer->setSpacing(4);
    m_state = Label(); m_state->setObjectName("IedSimState"); outer->addWidget(m_state);
    m_check = Button("IedSimCheck", "启动预检"); m_start = Button("IedSimStart", "启动 MMS");
    m_stop = Button("IedSimStop", "全停"); m_cancel = Button("IedSimCancel", "取消任务");
    m_stopMms = Button("IedSimStopMms", "停止 MMS");
    Actions(outer, {m_check, m_start, m_stopMms, m_stop, m_cancel});
    m_message = Label(); m_message->setObjectName("IedSimFeedback"); m_message->setProperty("UiRawValue", true); outer->addWidget(m_message);
    m_tabs = new QTabWidget; m_tabs->setObjectName("IedSimPages"); m_tabs->setMinimumSize(0, 0); outer->addWidget(m_tabs, 1);

    auto* setup = new QWidget; auto* setupLayout = new QVBoxLayout(setup);
    m_open = Button("IedSimOpenScl", "打开 SCL"); m_openScene = Button("IedSimOpenScene", "打开场景"); Actions(setupLayout, {m_open, m_openScene});
    m_candidateInfo = Label(); m_candidateInfo->setProperty("UiRawValue", true); setupLayout->addWidget(m_candidateInfo);
    m_targets = new QComboBox; m_targets->setObjectName("IedSimTargets"); m_targets->setProperty("UiRawChoices", true); m_targets->setMinimumHeight(28); m_targets->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    m_targets->addItem(UiText("请选择 IED / AP / Server"));
    m_compile = Button("IedSimCompile", "编译所选 Server");
    auto* targetRow = new QHBoxLayout; targetRow->addWidget(m_targets, 1); targetRow->addWidget(m_compile); setupLayout->addLayout(targetRow);
    m_modelInfo = Label(); m_modelInfo->setObjectName("IedSimModelInfo"); m_modelInfo->setProperty("UiRawValue", true); m_modelInfo->setTextInteractionFlags(Qt::TextSelectableByMouse); setupLayout->addWidget(m_modelInfo);
    auto* form = new QFormLayout; form->setRowWrapPolicy(QFormLayout::WrapLongRows);
    m_name = Line("IedSimSceneName", 128); m_port = new QSpinBox; m_port->setObjectName("IedSimPort"); m_port->setRange(1024, 65535); m_port->setValue(18102); m_port->setMinimumHeight(28);
    form->addRow(FormLabel("场景名称"), m_name); form->addRow(FormLabel("回环端口"), m_port); setupLayout->addLayout(form);
    m_clients = new QSpinBox; m_clients->setRange(1,2); m_clients->setMinimumHeight(28);
    m_clients->setObjectName("IedSimMaxClients"); form->addRow(FormLabel("客户端上限"), m_clients);
    m_applyScene = Button("IedSimApplyScene", "应用场景配置"); m_save = Button("IedSimSave", "保存场景"); m_saveAs = Button("IedSimSaveAs", "另存场景"); Actions(setupLayout, {m_applyScene, m_save, m_saveAs});
    setupLayout->addWidget(Label("仅 127.0.0.1 · BRCB 限单客户端 · SP 写和报告单独授权"));
    m_planInfo = Label(); setupLayout->addWidget(m_planInfo);
    setupLayout->addWidget(Label("GOOSE 仅内存预演，场景重开为停止态。")); setupLayout->addStretch(); m_tabs->addTab(Scroll(setup), {});

    auto* variables = new QWidget; auto* variableLayout = new QVBoxLayout(variables);
    m_filter = Line("IedSimFilter", 256); m_fc = new QComboBox; m_fc->setObjectName("IedSimFc"); m_fc->setMinimumHeight(28); m_fc->addItem("", "");
    for (const auto* fc : {"ST", "MX", "SP", "CF", "DC", "SG", "SE", "CO"}) m_fc->addItem(fc, fc);
    m_scope = new QComboBox; m_scope->setObjectName("IedSimScope"); m_scope->setProperty("UiRawChoices", true); m_scope->setMinimumHeight(28); m_scope->setMaximumWidth(140);
    m_scope->addItem(UiText("全部变量")); m_scope->addItem(UiText("收藏"));
    auto* filters = new QHBoxLayout; filters->addWidget(m_filter, 1); filters->addWidget(m_fc); filters->addWidget(m_scope); variableLayout->addLayout(filters);
    m_values = Table("IedSimValues", m_valuesModel); m_values->setSelectionMode(QAbstractItemView::ExtendedSelection); variableLayout->addWidget(m_values, 1);
    m_prev = Button("IedSimPrevious", "上一页"); m_next = Button("IedSimNext", "下一页"); m_pageInfo = Label();
    auto* paging = new QHBoxLayout; paging->addWidget(m_prev); paging->addWidget(m_pageInfo, 1); paging->addWidget(m_next); variableLayout->addLayout(paging);
    m_batch = Button("IedSimBatch", "预览批量改值"); m_fixedStep = Button("IedSimFixed", "执行固定值（每批 200）"); Actions(variableLayout, {m_batch, m_fixedStep});
    m_resultInfo = Label(); variableLayout->addWidget(m_resultInfo);
    m_results = Table("IedSimResults", m_resultsModel); m_results->setMaximumHeight(100); m_results->hide(); variableLayout->addWidget(m_results); m_tabs->addTab(variables, {});

    auto* reports = new QWidget; auto* reportLayout = new QVBoxLayout(reports);
    m_reportInfo = Label(); reportLayout->addWidget(m_reportInfo);
    m_reports = Table("IedSimReports", m_reportsModel); reportLayout->addWidget(m_reports, 1);
    m_reportPermit = Button("IedSimReportPermit", "切换所选报告授权"); Actions(reportLayout, {m_reportPermit});
    m_sets = new QComboBox; m_sets->setObjectName("IedSimDataSets"); m_sets->setProperty("UiRawChoices", true); m_sets->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed); reportLayout->addWidget(m_sets);
    m_sets->addItem(UiText("请选择静态数据集"));
    m_members = Table("IedSimMembers", m_membersModel); reportLayout->addWidget(m_members, 1);
    m_publications = new QTabWidget;
    m_publications->setObjectName("IedSimPublications");
    m_publications->addTab(reports, {});
    auto* preview = new QWidget;
    auto* previewLayout = new QVBoxLayout(preview);
    previewLayout->addWidget(Label("GOOSE 内存预演 · 二层发送未启用"));
    m_goose = Table("IedSimGoose", m_gooseModel);
    previewLayout->addWidget(m_goose, 2);
    m_gooseTest = Check("IedSimGooseTest", "测试标志");
    m_gooseSimulation = Check("IedSimGooseSimulation", "仿真标志");
    Actions(previewLayout, {m_gooseTest, m_gooseSimulation});
    m_gooseCheck = Button("IedSimGooseCheck", "预检所选块");
    m_gooseStart = Button("IedSimGooseStart", "启动预演");
    m_gooseStop = Button("IedSimGooseStop", "停止预演");
    Actions(previewLayout, {m_gooseCheck, m_gooseStart, m_gooseStop});
    m_gooseInfo = Label();
    m_gooseInfo->setObjectName("IedSimGooseInfo");
    m_gooseInfo->setProperty("UiRawValue", true);
    m_gooseInfo->setTextInteractionFlags(Qt::TextSelectableByMouse);
    previewLayout->addWidget(Scroll(m_gooseInfo), 1);
    m_publications->addTab(preview, {});
    auto* svPage = new QWidget;
    auto* svLayout = new QVBoxLayout(svPage);
    svLayout->addWidget(Label("SV 内存预演 · 未同步 · 虚拟时钟"));
    svLayout->addWidget(Label("50 Hz · 4,000 samples/s · 1 ASDU/frame · 4,000 frames/s"));
    m_sv = Table("IedSimSv", m_svModel);
    m_svChannels = Table("IedSimSvChannels", m_svChannelsModel);
    svLayout->addWidget(m_sv, 1);
    svLayout->addWidget(m_svChannels, 2);
    m_svConfigure = Button("IedSimSvConfigure", "配置 SV 通道");
    m_svCheck = Button("IedSimSvCheck", "预检所选块");
    m_svStart = Button("IedSimSvStart", "启动预演");
    m_svStep = Button("IedSimSvStep", "推进一帧");
    m_svCycle = Button("IedSimSvCycle", "推进一周期");
    m_svStop = Button("IedSimSvStop", "停止预演");
    Actions(svLayout, {m_svConfigure, m_svCheck, m_svStart});
    Actions(svLayout, {m_svStep, m_svCycle, m_svStop});
    m_svInfo = Label();
    m_svInfo->setObjectName("IedSimSvInfo");
    m_svInfo->setProperty("UiRawValue", true);
    m_svInfo->setTextInteractionFlags(Qt::TextSelectableByMouse);
    svLayout->addWidget(Scroll(m_svInfo), 1);
    m_publications->addTab(Scroll(svPage), {});
    m_tabs->addTab(m_publications, {});

    auto* diagnostics = new QWidget; auto* diagLayout = new QVBoxLayout(diagnostics);
    m_diagnostics = Table("IedSimDiagnostics", m_diagnosticsModel); diagLayout->addWidget(m_diagnostics, 1);
    m_auditFilter = Line("IedSimAuditFilter", 256); m_auditFrozen = Check("IedSimAuditFrozen", "冻结审计显示");
    auto* auditFilters = new QHBoxLayout; auditFilters->addWidget(m_auditFilter, 1); auditFilters->addWidget(m_auditFrozen); diagLayout->addLayout(auditFilters);
    m_audit = Table("IedSimAudit", m_auditModel); diagLayout->addWidget(m_audit, 2);
    m_export = Button("IedSimExportAudit", "导出审计 JSON"); Actions(diagLayout, {m_export}); m_tabs->addTab(diagnostics, {});

    m_navigation = new QWidget; auto* navLayout = new QVBoxLayout(m_navigation); navLayout->setContentsMargins(4, 4, 4, 4);
    navLayout->addWidget(Label("实验 MMS 模型")); m_tree = new QTreeView; m_tree->setObjectName("IedSimTree");
    m_tree->setHeaderHidden(true); m_tree->setMinimumSize(0, 0); m_tree->setUniformRowHeights(true);
    m_treeModel = new IedSimTree(m_tree); m_tree->setModel(m_treeModel); navLayout->addWidget(m_tree, 1); navLayout->addWidget(Label("选择叶属性定位变量表。"));

    m_inspector = new QWidget; m_inspector->setObjectName("IedSimInspector");
    auto* inspectorLayout = new QVBoxLayout(m_inspector); inspectorLayout->setContentsMargins(4, 4, 4, 4);
    m_selectionSummary = Label(); m_selectionSummary->setProperty("UiRawValue", true); m_selectionSummary->setMaximumHeight(48); inspectorLayout->addWidget(m_selectionSummary);
    m_selectedInfo = Label(); m_selectedInfo->setObjectName("IedSimSelected"); m_selectedInfo->setProperty("UiRawValue", true); m_selectedInfo->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_inspectorTabs = new QTabWidget; m_inspectorTabs->setObjectName("IedSimInspectorPages"); inspectorLayout->addWidget(m_inspectorTabs, 1);
    auto* object = new QWidget; auto* objectLayout = new QVBoxLayout(object);
    objectLayout->addWidget(m_selectedInfo); objectLayout->addStretch();
    m_inspectorTabs->addTab(Scroll(object), {});
    auto* details = new QWidget; auto* detailsLayout = new QVBoxLayout(details); detailsLayout->setContentsMargins(4, 4, 4, 4);
    auto* editForm = new QFormLayout; editForm->setRowWrapPolicy(QFormLayout::WrapLongRows);
    m_value = Line("IedSimValue"); m_quality = Line("IedSimQuality", 5); m_time = Line("IedSimTime", 64);
    editForm->addRow(FormLabel("运行值"), m_value); editForm->addRow(FormLabel("记录品质位（可选）"), m_quality); editForm->addRow(FormLabel("记录 UTC 时标（可选）"), m_time);
    detailsLayout->addWidget(Label("记录元数据独立于 SCL 的 q/t 属性；修改 q/t 请选择对应叶。"));
    m_force = Check("IedSimForce", "强制锁"); m_override = Check("IedSimOverride", "确认替换强制值"); m_precision = Check("IedSimPrecision", "确认精度预览");
    editForm->addRow(m_force); editForm->addRow(m_override); detailsLayout->addLayout(editForm);
    m_submit = Button("IedSimSubmit", "提交运行值"); m_forceCommit = Button("IedSimForceCommit", "提交强制状态"); m_reload = Button("IedSimReloadValue", "重载当前值");
    for (auto* button : {m_submit, m_forceCommit, m_reload}) detailsLayout->addWidget(button);
    m_generate = Button("IedSimGenerate", "推进生成器");
    detailsLayout->addWidget(m_generate);
    detailsLayout->addStretch(); m_inspectorTabs->addTab(Scroll(details), {});
    auto* policies = new QWidget; auto* policiesLayout = new QVBoxLayout(policies);
    auto* policyForm = new QFormLayout; policyForm->setRowWrapPolicy(QFormLayout::WrapLongRows);
    m_initialUse = Check("IedSimUseInitial", "覆盖初值"); m_initial = Line("IedSimInitial");
    m_fixedUse = Check("IedSimUseFixed", "启用固定值"); m_fixed = Line("IedSimFixedValue");
    m_allowWrite = Check("IedSimAllowWrite", "允许 MMS 写入此 SP"); m_favorite = Check("IedSimFavorite", "收藏此字段"); m_group = Line("IedSimGroup", 128);
    m_groupRemove = Check("IedSimGroupRemove", "从分组移除");
    policyForm->addRow(m_initialUse, m_initial); policyForm->addRow(m_fixedUse, m_fixed); policyForm->addRow(m_allowWrite); policyForm->addRow(m_favorite); policyForm->addRow(FormLabel("分组"), m_group); policyForm->addRow(m_groupRemove); policiesLayout->addLayout(policyForm);
    m_policy = Button("IedSimPolicy", "应用字段场景策略"); policiesLayout->addWidget(m_policy); policiesLayout->addStretch(); m_inspectorTabs->addTab(Scroll(policies), {});
    m_controlMapping = Button("IedSimControlMapping", "配置控制反馈映射"); policiesLayout->insertWidget(policiesLayout->count()-1, m_controlMapping);
    m_generator = Button("IedSimGenerator", "配置生成器");
    policiesLayout->insertWidget(policiesLayout->count() - 1, m_generator);
    connect(m_generator, &QPushButton::clicked, this, &IedSimWorkbench::ConfigureGenerator);
    connect(m_generate, &QPushButton::clicked, this, [this] {
        if (!m_shownModel || !(m_shownPage.revision.run == m_session->status().revision.run)) return;
        const auto slot = m_shownModel->slotsByKey.value(m_selectedKey, NoSlot);
        for (const auto& row : m_shownPage.rows) {
            if (row.slot != slot) continue;
            m_session->Generate(m_shownPage.revision.run, m_selectedKey, row.value.revision);
            break;
        }
    });
    auto* impact = new QWidget; auto* impactLayout = new QVBoxLayout(impact); m_impactInfo = Label(); m_impactInfo->setProperty("UiRawValue", true); m_impactInfo->setTextInteractionFlags(Qt::TextSelectableByMouse); impactLayout->addWidget(m_impactInfo); impactLayout->addStretch(); m_inspectorTabs->addTab(Scroll(impact), {});
    m_preview = Label(); m_preview->setObjectName("IedSimPreview"); m_preview->setProperty("UiRawValue", true); m_preview->setMaximumHeight(60);
    inspectorLayout->addWidget(m_preview); inspectorLayout->addWidget(m_precision);
    m_validation = new QTimer(this); m_validation->setSingleShot(true); m_validation->setInterval(150);
    connect(m_validation, &QTimer::timeout, this, &IedSimWorkbench::PreviewDraft);
    for (auto* line : {m_value, m_initial, m_fixed}) connect(line, &QLineEdit::textChanged, this, [this] { m_validation->start(); });
    for (auto* check : {m_initialUse, m_fixedUse}) connect(check, &QCheckBox::toggled, this, [this] { m_validation->start(); });
    m_inspectorTabs->setCurrentIndex(2);

    connect(m_open, &QPushButton::clicked, this, [this] { m_session->OpenScl(QFileDialog::getOpenFileName(this, UiText("打开 SCL 文件"), {}, "SCL (*.scd *.icd *.cid *.ccd *.iid)")); });
    connect(m_openScene, &QPushButton::clicked, this, [this] { m_session->OpenScene(QFileDialog::getOpenFileName(this, UiText("打开场景"), {}, "IED SIM (*.iedsim.json)")); });
    connect(m_compile, &QPushButton::clicked, this, [this] { m_session->ChooseTarget(m_targets->currentIndex() - 1); });
    connect(m_targets, &QComboBox::currentIndexChanged, this, &IedSimWorkbench::UpdateControls);
    connect(m_applyScene, &QPushButton::clicked, this, [this] { auto scene = m_session->scenario(); scene.name = m_name->text(); scene.loopbackPort = quint16(m_port->value()); scene.maxClients = m_clients->value(); m_session->UpdateScenario(std::move(scene)); });
    connect(m_name, &QLineEdit::textChanged, this, &IedSimWorkbench::UpdateControls);
    connect(m_port, &QSpinBox::valueChanged, this, &IedSimWorkbench::UpdateControls);
    connect(m_clients, &QSpinBox::valueChanged, this, &IedSimWorkbench::UpdateControls);
    connect(m_controlMapping, &QPushButton::clicked, this, [this] {
        const auto key = m_selectedKey;
        auto scene = m_session->scenario();
        bool ok = false;
        const auto feedback = QInputDialog::getText(this, UiText("配置控制反馈映射"),
            UiText("输入完整布尔 ST 反馈键，留空撤销授权"), QLineEdit::Normal, scene.controls.value(key), &ok);
        if (!ok) return;
        if (feedback.isEmpty()) scene.controls.remove(key); else scene.controls.insert(key, feedback);
        m_session->UpdateScenario(std::move(scene));
    });
    connect(m_save, &QPushButton::clicked, this, [this] { if (m_session->sceneRevision()) m_session->SaveScene(m_session->sceneRevision()->path, true); });
    connect(m_saveAs, &QPushButton::clicked, this, [this] {
        auto path = QFileDialog::getSaveFileName(this, UiText("另存场景"), "Scenario.iedsim.json", "IED SIM (*.iedsim.json)", nullptr, QFileDialog::DontConfirmOverwrite);
        if (!path.isEmpty() && !path.endsWith(SceneSuffix, Qt::CaseInsensitive)) path += SceneSuffix;
        m_session->SaveScene(path, false);
    });
    connect(m_check, &QPushButton::clicked, m_session, &WorkbenchSession::CheckStart);
    connect(m_start, &QPushButton::clicked, m_session, &WorkbenchSession::Start);
    connect(m_stop, &QPushButton::clicked, m_session, &WorkbenchSession::Stop);
    connect(m_cancel, &QPushButton::clicked, m_session, &WorkbenchSession::Cancel);
    connect(m_filter, &QLineEdit::textChanged, this, [this] { m_exactKey.clear(); Query(true); });
    connect(m_fc, &QComboBox::currentIndexChanged, this, [this] { Query(true); });
    connect(m_scope, &QComboBox::currentIndexChanged, this, [this] { Query(true); });
    connect(m_prev, &QPushButton::clicked, this, [this] { if (m_cursorIndex > 0) { --m_cursorIndex; Query(false); } });
    connect(m_next, &QPushButton::clicked, this, [this] {
        if (m_shownPage.exhausted || m_shownPage.next <= m_cursors[m_cursorIndex]) return;
        m_cursors.resize(m_cursorIndex + 1); m_cursors.append(m_shownPage.next); ++m_cursorIndex; Query(false);
    });
    connect(m_values->selectionModel(), &QItemSelectionModel::currentChanged, this, [this](const QModelIndex& current) {
        if (!m_refreshing) { SelectRow(current.row()); if (current.isValid()) emit RequestInspector(); }
    });
    connect(m_tree, &QTreeView::activated, this, [this](const QModelIndex& index) {
        if (!m_shownModel || !index.isValid()) return;
        const auto slot = m_shownModel->tree[m_treeModel->Node(index)].slot;
        if (slot >= 0) LocateKey(m_shownModel->fields[slot].key);
    });
    connect(m_submit, &QPushButton::clicked, this, [this] { SubmitValue(); });
    connect(m_forceCommit, &QPushButton::clicked, this, [this] { SubmitValue(true); });
    connect(m_reload, &QPushButton::clicked, this, [this] { SelectRow(m_values->currentIndex().row(), true); });
    connect(m_policy, &QPushButton::clicked, this, &IedSimWorkbench::ApplyPolicy);
    for (auto* line : {m_value, m_initial, m_fixed})
        connect(line, &QLineEdit::textEdited, this, [this] { m_precision->setChecked(false); });
    connect(m_batch, &QPushButton::clicked, this, &IedSimWorkbench::PreviewBatch);
    connect(m_fixedStep, &QPushButton::clicked, this, [this] { m_session->ApplyFixed(m_shownPage.revision.run); });
    connect(m_sets, &QComboBox::currentIndexChanged, this, &IedSimWorkbench::UpdateMembers);
    connect(m_members, &QTableView::doubleClicked, this, [this](const QModelIndex& index) {
        const int set = m_sets->currentIndex() - 1;
        if (!m_shownModel || set < 0 || !index.isValid()) return;
        const auto& member = m_shownModel->dataSets[set].members[index.row()];
        if (member.fields.size() == 1) LocateKey(m_shownModel->fields[member.fields.front()].key);
    });
    connect(m_diagnostics, &QTableView::doubleClicked, this, [this](const QModelIndex& index) {
        const auto key = m_diagnosticsModel->index(index.row(), 1).data().toString();
        if (m_shownModel && m_shownModel->slotsByKey.contains(key)) LocateKey(key);
    });
    connect(m_reports->selectionModel(), &QItemSelectionModel::currentChanged, this, &IedSimWorkbench::UpdateControls);
    connect(m_reportPermit, &QPushButton::clicked, this, [this] {
        const auto index = m_reports->currentIndex(); if (!index.isValid()) return;
        const auto key = m_reportsModel->data(m_reportsModel->index(index.row(), 0), Qt::DisplayRole).toString();
        auto scene = m_session->scenario(); scene.reports[key] = !scene.reports.value(key, false); m_session->UpdateScenario(std::move(scene));
    });
    connect(m_export, &QPushButton::clicked, this, [this] { m_session->ExportAudit(QFileDialog::getSaveFileName(this, UiText("导出审计 JSON"), "IED-SIM.Audit.json", "JSON (*.json)", nullptr, QFileDialog::DontConfirmOverwrite)); });
    connect(m_auditFilter, &QLineEdit::textChanged, this, &IedSimWorkbench::UpdateDiagnostics);
    connect(m_auditFrozen, &QCheckBox::toggled, this, &IedSimWorkbench::UpdateDiagnostics);
    connect(m_stopMms, &QPushButton::clicked, m_session, &WorkbenchSession::StopMms);
    connect(m_publications, &QTabWidget::currentChanged, this, [this] { Refresh(); });
    connect(m_goose->selectionModel(), &QItemSelectionModel::currentChanged, this, [this] { Refresh(); });
    connect(m_gooseTest, &QCheckBox::toggled, this, &IedSimWorkbench::UpdateControls);
    connect(m_gooseSimulation, &QCheckBox::toggled, this, &IedSimWorkbench::UpdateControls);
    connect(m_gooseCheck, &QPushButton::clicked, this, [this] {
        if (const auto* state = SelectedGoose())
            m_session->CheckGoose(state->plan.key, m_gooseTest->isChecked(), m_gooseSimulation->isChecked());
    });
    connect(m_gooseStart, &QPushButton::clicked, this, [this] {
        if (const auto* state = SelectedGoose()) m_session->StartGoose(state->plan.key, state->generation);
    });
    connect(m_gooseStop, &QPushButton::clicked, this, [this] {
        if (const auto* state = SelectedGoose()) m_session->StopGoose(state->plan.key, state->generation);
    });
    connect(m_sv->selectionModel(), &QItemSelectionModel::currentChanged, this, [this] { Refresh(); });
    connect(m_svChannels->selectionModel(), &QItemSelectionModel::currentChanged, this, &IedSimWorkbench::UpdateControls);
    connect(m_svConfigure, &QPushButton::clicked, this, &IedSimWorkbench::ConfigureSv);
    connect(m_svCheck, &QPushButton::clicked, this, [this] {
        if (const auto* state = SelectedSv()) m_session->CheckSv(state->plan.key);
    });
    connect(m_svStart, &QPushButton::clicked, this, [this] {
        if (const auto* state = SelectedSv()) m_session->StartSv(state->plan.key, state->generation);
    });
    connect(m_svStep, &QPushButton::clicked, this, [this] {
        if (const auto* state = SelectedSv()) m_session->AdvanceSv(state->plan.key, state->generation, 1);
    });
    connect(m_svCycle, &QPushButton::clicked, this, [this] {
        if (const auto* state = SelectedSv()) m_session->AdvanceSv(state->plan.key, state->generation, SvScheduler::SamplesPerCycle);
    });
    connect(m_svStop, &QPushButton::clicked, this, [this] {
        if (const auto* state = SelectedSv()) m_session->StopSv(state->plan.key, state->generation);
    });
    connect(m_session, &WorkbenchSession::Changed, this, &IedSimWorkbench::Refresh);
    connect(m_tabs, &QTabWidget::currentChanged, this, [this] { Refresh(); });
    Retranslate();
    m_values->setColumnWidth(0, 225); m_values->setColumnWidth(1, 160); m_values->setColumnWidth(4, 100); m_values->setColumnWidth(5, 82);
    m_values->horizontalHeader()->setSectionsMovable(true);
    m_values->horizontalHeader()->moveSection(m_values->horizontalHeader()->visualIndex(4), 1);
    m_values->horizontalHeader()->moveSection(m_values->horizontalHeader()->visualIndex(5), 2);
    m_reports->setColumnWidth(0, 235); m_reports->setColumnWidth(1, 180); m_audit->setColumnWidth(0, 180);
    m_results->setColumnWidth(0, 270);
    Refresh();
}

void IedSimWorkbench::Feedback(const QString& message) { m_feedback = message; Refresh(); }

void IedSimWorkbench::Query(bool reset)
{
    if (reset) { m_cursors = {0}; m_cursorIndex = 0; }
    m_selectedKey.clear(); m_values->clearSelection(); m_values->setCurrentIndex({});
    iedsim::Query query{m_exactKey.isEmpty() ? m_filter->text() : QString(), m_fc->currentData().toString(), m_cursors[m_cursorIndex]};
    query.exactKey = m_exactKey;
    query.favoritesOnly = m_scope->currentIndex() == 1;
    if (m_scope->currentIndex() > 1) query.group = m_scope->currentData().toString();
    m_session->SetQuery(std::move(query));
    SelectRow(-1, true);
}

void IedSimWorkbench::LocateKey(const QString& key)
{
    m_tabs->setCurrentIndex(1); m_exactKey = key;
    { QSignalBlocker filter(m_filter), fc(m_fc), scope(m_scope); m_filter->setText(key.left(256)); m_fc->setCurrentIndex(0); m_scope->setCurrentIndex(0); }
    Query(true);
}

void IedSimWorkbench::SelectRow(int row, bool force)
{
    if (!m_shownModel || row < 0 || row >= m_shownPage.rows.size()) {
        m_selectedKey.clear(); m_selectedInfo->setText(UiText("尚无选择")); m_selectionSummary->setText(UiText("尚无选择")); m_impactInfo->clear(); m_preview->clear(); UpdateControls(); return;
    }
    const auto& record = m_shownPage.rows[row]; const auto& field = m_shownModel->fields[record.slot];
    if (!force && m_selectedKey == field.key) return;
    m_selectedKey = field.key; m_editRun = m_shownPage.revision.run; m_editRevision = record.value.revision;
    m_selectionSummary->setText(field.key.left(160)); m_selectionSummary->setToolTip(field.key);
    const auto& document = *m_shownModel->snapshot->analysis.document;
    const auto line = field.declaration >= 0 && field.declaration < int(document.nodes.size()) ? document.nodes[field.declaration].source.line : 0;
    m_selectedInfo->setText(field.key + '\n' + field.description + '\n' + field.basicType + " · " + field.fc + " · revision " + QString::number(m_editRevision) + " · line " + QString::number(line));
    UpdateImpact(record.slot);
    m_value->setText(ValueText(record.value.value)); m_quality->clear(); m_time->clear();
    m_force->setChecked(record.value.forced); m_override->setChecked(false); m_precision->setChecked(false);
    const auto policy = m_session->scenario().fields.value(field.key);
    m_initialUse->setChecked(policy.initial.has_value()); m_initial->setText(policy.initial.value_or(QString()));
    m_fixedUse->setChecked(policy.fixedEnabled); m_fixed->setText(policy.fixed.value_or(QString()));
    m_allowWrite->setChecked(policy.allowWrite); m_favorite->setChecked(m_session->scenario().favorites.contains(field.key)); m_group->clear(); m_groupRemove->setChecked(false);
    UpdateControls();
    m_validation->start();
}

void IedSimWorkbench::PreviewDraft()
{
    if (!isVisible() || !m_shownModel || m_selectedKey.isEmpty()) { m_preview->clear(); return; }
    const auto slot = m_shownModel->slotsByKey.value(m_selectedKey, NoSlot);
    if (slot < 0) { m_preview->clear(); return; }
    QStringList previews;
    const auto inspect = [&](const QString& title, const QString& raw) {
        const auto parsed = ParseValue(m_shownModel->fields[slot].type, raw);
        const auto detail = parsed.error.isEmpty() ? (parsed.precisionChanged ? UiText("精度预览") + " · " : UiText("预览") + " · ") + ValueText(parsed.value) : parsed.error;
        previews.append(title + ": " + detail);
    };
    if (m_session->runtimeRunning()) inspect(UiText("运行值"), m_value->text());
    else {
        if (m_initialUse->isChecked()) inspect(UiText("覆盖初值"), m_initial->text());
        if (m_fixedUse->isChecked()) inspect(UiText("固定值"), m_fixed->text());
    }
    const auto text = previews.join('\n'); m_preview->setText(text.left(256)); m_preview->setToolTip(text);
}

void IedSimWorkbench::ApplyPolicy()
{
    if (m_selectedKey.isEmpty() || !m_shownModel || !m_session->canConfigure()) return;
    auto scene = m_session->scenario(); FieldPolicy policy;
    if (m_initialUse->isChecked()) policy.initial = m_initial->text();
    if (m_fixedUse->isChecked()) policy.fixed = m_fixed->text();
    policy.fixedEnabled = m_fixedUse->isChecked(); policy.allowWrite = m_allowWrite->isChecked(); policy.confirmPrecision = m_precision->isChecked();
    const auto& field = m_shownModel->fields[m_shownModel->slotsByKey.value(m_selectedKey)];
    for (const auto& raw : {policy.initial, policy.fixed}) if (raw) {
        const auto parsed = ParseValue(field.type, *raw);
        if (!parsed.error.isEmpty()) { Feedback(parsed.error); return; }
        if (parsed.precisionChanged && !policy.confirmPrecision) { Feedback(UiText("精度预览") + " · " + ValueText(parsed.value)); return; }
    }
    scene.fields[m_selectedKey] = policy;
    scene.favorites.removeAll(m_selectedKey); if (m_favorite->isChecked()) scene.favorites.append(m_selectedKey);
    const auto groupName = m_group->text().trimmed();
    if (!groupName.isEmpty()) {
        if (m_groupRemove->isChecked()) {
            if (scene.groups.contains(groupName)) { scene.groups[groupName].removeAll(m_selectedKey); if (scene.groups[groupName].isEmpty()) scene.groups.remove(groupName); }
        } else if (!scene.groups[groupName].contains(m_selectedKey)) scene.groups[groupName].append(m_selectedKey);
    }
    m_feedback.clear(); m_session->UpdateScenario(std::move(scene));
}

void IedSimWorkbench::SubmitValue(bool forceOnly)
{
    if (!m_shownModel || m_selectedKey.isEmpty() || !m_session->runtimeRunning()) return;
    const auto slot = m_shownModel->slotsByKey.value(m_selectedKey, NoSlot);
    if (slot < 0) return;
    Edit edit; edit.key = m_selectedKey; edit.expectedRevision = m_editRevision;
    edit.forced = m_force->isChecked(); edit.confirmPrecision = m_precision->isChecked(); edit.overrideForced = m_override->isChecked();
    if (!forceOnly) {
        const auto parsed = ParseValue(m_shownModel->fields[slot].type, m_value->text());
        if (!parsed.error.isEmpty()) { Feedback(parsed.error); return; }
        if (parsed.precisionChanged && !edit.confirmPrecision) { Feedback(UiText("精度预览") + " · " + ValueText(parsed.value)); return; }
        edit.value = m_value->text();
        if (!m_quality->text().isEmpty()) {
            bool ok = false; const uint bits = m_quality->text().toUInt(&ok);
            if (!ok || bits > 8191) { Feedback("quality-bits-range"); return; }
            edit.quality = Quality{quint16(bits)};
        }
        if (!m_time->text().isEmpty()) {
            const auto time = QDateTime::fromString(m_time->text(), Qt::ISODateWithMs);
            if (!time.isValid() || time.timeSpec() == Qt::LocalTime) { Feedback("utc-time-required"); return; }
            edit.sourceTime = time.toUTC();
        }
    }
    m_feedback.clear(); m_session->Submit(m_editRun, {edit});
}

void IedSimWorkbench::PreviewBatch()
{
    if (!m_shownModel || !m_session->runtimeRunning()) return;
    const auto selection = m_values->selectionModel()->selectedRows();
    if (selection.isEmpty()) return;
    const auto page = m_shownPage;
    const auto model = m_shownModel;
    bool ok = false;
    const auto value = QInputDialog::getText(this, UiText("预览批量改值"), UiText("所选字段的新值"), QLineEdit::Normal, {}, &ok);
    if (!ok) return;
    QVector<Edit> edits; QStringList preview;
    for (const auto& index : selection) {
        const auto& row = page.rows[index.row()]; const auto& field = model->fields[row.slot];
        const auto parsed = ParseValue(field.type, value);
        preview.append(field.key + " = " + (parsed.error.isEmpty() ? ValueText(parsed.value) : parsed.error));
        Edit edit; edit.key = field.key; edit.expectedRevision = row.value.revision; edit.value = value;
        edits.append(std::move(edit));
    }
    if (QMessageBox::question(this, UiText("确认批量提交"), preview.join('\n'), QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes)
        m_session->Submit(page.revision.run, std::move(edits));
}

void IedSimWorkbench::UpdateReports()
{
    QVector<QStringList> rows;
    if (m_shownModel) for (const auto& block : m_shownModel->blocks) {
        if (block.kind != ControlBlock::Kind::Report || !block.instanceOrdinal) continue;
        const auto& states = m_session->status().reports;
        const auto found = std::find_if(states.cbegin(), states.cend(), [&](const auto& state) { return state.key == block.key; });
        const bool live = found != states.cend();
        rows.append({block.key, block.dataSet >= 0 ? m_shownModel->dataSets[block.dataSet].key : QString(), YesNo(block.eligible),
            YesNo(m_session->scenario().reports.value(block.key, false)), live ? YesNo(found->reserved) : QString(), live ? YesNo(found->enabled) : QString(),
            live ? QString::number(found->created) : QString(), live ? QString::number(found->gi) : QString(),
            block.report.fields.value("rptID").raw, block.report.fields.value("confRev").raw, block.report.fields.value("bufTime").raw,
            block.report.fields.value("buffered").value.toBool() ? "BRCB" : "URCB",
            block.report.fields.value("intgPd").raw, live ? found->owner : QString(),
            live ? QString::number(found->overflow) : QString(), live ? QString::number(found->purged) : QString()});
        if (rows.size() == 512) break;
    }
    m_reportsModel->Rows(std::move(rows));
    m_reportInfo->setText(UiText("URCB：Resv / RptEna / GI；BRCB：EntryID / PurgeBuf / RptEna / GI。") +
        QStringLiteral("\n%1 %2 · %3 %4 · %5 %6 · %7 %8")
            .arg(UiText("读回调")).arg(m_session->status().readCallbacks).arg(UiText("写入接受")).arg(m_session->status().acceptedWrites)
            .arg(UiText("写入拒绝")).arg(m_session->status().rejectedCallbacks).arg(UiText("审计淘汰")).arg(m_session->status().droppedAudit) +
            '\n' + UiText("客户端") + " · " + m_session->status().client);
}

const GooseStatus* IedSimWorkbench::SelectedGoose() const
{
    const auto index = m_goose->currentIndex();
    const auto& states = m_session->status().goose;
    if (!index.isValid() || index.row() >= states.size()) return nullptr;
    const auto& state = states[index.row()];
    return state.plan.key == m_gooseModel->index(index.row(), 0).data(SclTableInteraction::FullValueRole).toString()
        ? &state : nullptr;
}

void IedSimWorkbench::UpdateGoose()
{
    const auto& status = m_session->status();
    QVector<QStringList> rows;
    for (const auto& state : status.goose) {
        const auto& p = state.plan;
        const auto& f = state.frame;
        const auto reason = !p.error.isEmpty() ? p.error : state.fault;
        const auto mode = !reason.isEmpty() ? UiText("故障") : state.active ? UiText("预演中") :
            state.checked ? UiText("预检通过") : UiText("已停止");
        const auto number = [&](quint64 value) { return state.frames ? QString::number(value) : QString(); };
        rows.append({p.key, mode, p.goId, p.destination.isEmpty() ? QString() : QString::number(p.appId, 16).rightJustified(4, '0').toUpper(),
            p.destination.toHex('-').toUpper(), p.vlan < 0 ? QString() : QString::number(p.vlan),
            p.priority < 0 ? QString() : QString::number(p.priority), QString::number(p.minMs), QString::number(p.maxMs),
            number(f.stNum), number(f.sqNum), number(f.ttl), QString::number(state.frames),
            QString::number(state.late), QString::number(state.failures), number(state.commit), reason});
    }
    m_gooseModel->Rows(std::move(rows));
    const auto* state = SelectedGoose();
    const auto key = state ? state->plan.key : QString();
    if (key != m_gooseKey) {
        m_gooseKey = key;
        m_gooseTest->setChecked(state && (state->checked ? state->checkedTest : state->frame.test));
        m_gooseSimulation->setChecked(state && (state->checked ? state->checkedSimulation : state->frame.simulation));
    }
    if (!state) {
        m_gooseInfo->setText(status.gooseLimited ? QStringLiteral("goose-plan-budget") :
            status.goose.isEmpty() ? UiText("当前模型没有 GOOSE 控制块") : UiText("请选择 GOOSE 控制块"));
    } else {
        const auto& p = state->plan;
        m_gooseInfo->setText(p.reference + '\n' + p.dataSet + " · ConfRev " + QString::number(p.confRev) +
            '\n' + p.members.join('\n') + '\n' + state->frame.changedUtc.toString(Qt::ISODateWithMs) +
            '\n' + QString::fromLatin1(state->latest.toHex(' ')));
    }
    UpdateControls();
}

const SvStatus* IedSimWorkbench::SelectedSv() const
{
    const auto index = m_sv->currentIndex();
    const auto& states = m_session->status().sv;
    if (!index.isValid() || index.row() >= states.size()) return nullptr;
    const auto& state = states[index.row()];
    return state.plan.key == m_svModel->index(index.row(), 0).data(SclTableInteraction::FullValueRole).toString()
        ? &state : nullptr;
}

void IedSimWorkbench::UpdateSv()
{
    const auto& status = m_session->status();
    QVector<QStringList> rows;
    for (const auto& state : status.sv) {
        const auto& p = state.plan;
        const auto& link = p.layout;
        const auto reason = !p.error.isEmpty() ? p.error : state.fault;
        const bool configured = std::all_of(p.channels.begin(), p.channels.end(), [](const auto& c) { return c.waveform.valid(); });
        const auto mode = !reason.isEmpty() ? UiText("故障") : state.active ? UiText("预演中") :
            state.checked ? UiText("预检通过") : configured ? UiText("已停止") : UiText("未配置");
        rows.append({p.key, mode, QString::fromLatin1(link.svId),
            link.destination.isEmpty() ? QString() : QString::number(link.appId, 16).rightJustified(4, '0').toUpper(),
            link.destination.toHex('-').toUpper(), link.vlan < 0 ? QString() : QString::number(link.vlan),
            link.priority < 0 ? QString() : QString::number(link.priority), QString::number(link.confRev),
            state.frames ? QString::number(state.sampleIndex % SvScheduler::SamplesPerSecond) : QString(),
            QString::number(state.frames), QString::number(state.late), QString::number(state.missed),
            QString::number(state.saturated), QString::number(state.failures), reason});
    }
    m_svModel->Rows(std::move(rows));
    const auto* state = SelectedSv();
    const auto key = state ? state->plan.key : QString();
    if (key != m_svKey) {
        m_svKey = key;
        m_svChannelsModel->Rows({});
    }
    QVector<QStringList> channels;
    if (!state) {
        m_svInfo->setText(status.svLimited ? QStringLiteral("sv-plan-budget") :
            status.sv.isEmpty() ? UiText("当前模型没有 SV 控制块") : UiText("请选择 SV 控制块"));
    } else {
        for (int i = 0; i < state->plan.channels.size(); ++i) {
            const auto& channel = state->plan.channels[i];
            const auto& wave = channel.waveform;
            const auto mode = wave.mode == SvWaveform::Mode::Fixed ? UiText("固定值") :
                wave.mode == SvWaveform::Mode::Rms ? UiText("有效值") : UiText("峰值");
            const auto number = [&](double value) { return wave.valid() ? QString::number(value, 'g', 12) : QString(); };
            channels.append({channel.key, channel.qualityKey, wave.unit, number(wave.unitsPerCode),
                wave.valid() ? mode : UiText("未配置"), number(wave.amplitude), number(wave.peak()),
                number(wave.phaseDegrees), wave.valid() ? QString::number(wave.quality) : QString(),
                state->frames ? QString::number(state->codes[i].value) : QString(),
                state->frames ? QString::number(state->codes[i].quality) : QString()});
        }
        m_svInfo->setText(state->plan.dataSet + " · smpSynch=0 · " + UiText("未同步") +
            '\n' + QString::fromLatin1(state->latest.toHex(' ')));
    }
    m_svChannelsModel->Rows(std::move(channels));
    UpdateControls();
}

void IedSimWorkbench::ObserveFavorites(ObservationService* observation)
{
    if (!observation) return;
    connect(m_session, &QObject::destroyed, observation, [observation] {
        observation->SetLabSource({}, {}, {}, false);
    });
    connect(m_session, &WorkbenchSession::Changed, observation, [this, observation] {
        const auto model = m_session->model();
        const auto& status = m_session->status();
        if (!model || m_session->sourceChanged() || status.observedFavorites.isEmpty()) {
            observation->SetLabSource({}, {}, {}, false);
            return;
        }
        const ObservationSource source{status.revision.run.instance, "LAB", m_session->scenario().name,
                                       QString::fromLatin1(model->identity.sha256.toHex())};
        QVector<ObservationVariable> variables;
        QHash<QString, ObservationPoint> points;
        for (const auto& row : status.observedFavorites) {
            const auto& field = model->fields[row.slot];
            if (field.fc == "CO" || field.protocolOwned) continue;
            variables.append({source.id, source.kind, source.fingerprint, model->identity.target.ied,
                              field.key, field.description, {}});
            const auto& value = row.value;
            ObservationPoint point;
            point.value = ValueText(value.value);
            if (value.quality) point.quality = QString::number(value.quality->bits);
            point.hasSourceTime = value.sourceUtc.isValid();
            if (point.hasSourceTime) point.sourceMs = value.sourceUtc.toMSecsSinceEpoch();
            points.insert(field.key, point);
        }
        observation->SetLabSource(source, std::move(variables), std::move(points), m_session->runtimeRunning());
    });
}

void IedSimWorkbench::ConfigureGenerator()
{
    if (!m_session->canConfigure() || m_selectedKey.isEmpty()) return;
    const auto key = m_selectedKey;
    const auto run = m_session->status().revision.run;
    const auto& generators = m_session->scenario().generators;
    const auto current = generators.value(key);
    QDialog dialog(this);
    dialog.setWindowTitle(UiText("配置生成器"));
    auto* form = new QFormLayout(&dialog);
    auto* enabled = Check("IedSimGeneratorEnabled", "启用生成器");
    enabled->setChecked(true);
    auto* mode = new QComboBox;
    mode->setObjectName("IedSimGeneratorMode");
    mode->setMinimumHeight(28);
    mode->addItems({UiText("周期"), UiText("阶跃"), UiText("递增"), UiText("递减"), UiText("种子随机")});
    mode->setCurrentIndex(int(current.mode));
    auto spin = [](const char* name, int minimum, int maximum, int value) {
        auto* box = new QSpinBox;
        box->setObjectName(name);
        box->setMinimumHeight(28);
        box->setRange(minimum, maximum);
        box->setValue(value);
        return box;
    };
    auto* low = spin("IedSimGeneratorLow", INT32_MIN, INT32_MAX, current.low);
    auto* high = spin("IedSimGeneratorHigh", INT32_MIN, INT32_MAX, current.high);
    auto* steps = spin("IedSimGeneratorSteps", 2, 10000, current.steps);
    auto* seed = spin("IedSimGeneratorSeed", 0, INT32_MAX, int(current.seed));
    form->addRow(enabled);
    form->addRow(FormLabel("生成方式"), mode);
    form->addRow(FormLabel("下限"), low);
    form->addRow(FormLabel("上限"), high);
    form->addRow(FormLabel("步数"), steps);
    form->addRow(FormLabel("随机种子"), seed);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    form->addRow(buttons);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    if (dialog.exec() != QDialog::Accepted || !m_session->canConfigure() || m_selectedKey != key ||
        !(run == m_session->status().revision.run)) return;
    auto scene = m_session->scenario();
    if (enabled->isChecked()) {
        const Generator generator{Generator::Mode(mode->currentIndex()), low->value(), high->value(),
                                  steps->value(), quint32(seed->value())};
        if (!generator.valid()) {
            Feedback(UiText("生成器下限须小于上限。"));
            return;
        }
        scene.generators.insert(key, generator);
    } else {
        scene.generators.remove(key);
    }
    m_session->UpdateScenario(std::move(scene));
}

void IedSimWorkbench::ConfigureSv()
{
    const auto* state = SelectedSv();
    const auto row = m_svChannels->currentIndex().row();
    if (!state || !m_session->canConfigure() || row < 0 || row >= state->plan.channels.size()) return;
    const auto run = m_session->status().revision.run;
    const auto key = state->plan.key;
    const auto channel = state->plan.channels[row];
    const auto& wave = channel.waveform;
    QDialog dialog(this);
    dialog.setWindowTitle(UiText("配置 SV 通道"));
    auto* form = new QFormLayout(&dialog);
    auto* name = Label();
    name->setProperty("UiRawValue", true);
    name->setText(channel.key);
    form->addRow(name);
    auto* unit = new QComboBox;
    unit->setObjectName("IedSimSvUnit");
    unit->addItems({"A", "V"});
    unit->setCurrentIndex(unit->findText(wave.unit));
    auto* mode = new QComboBox;
    mode->setObjectName("IedSimSvMode");
    mode->addItems({UiText("固定值"), UiText("峰值"), UiText("有效值")});
    mode->setCurrentIndex(int(wave.mode));
    auto* scale = Line("IedSimSvScale", 32);
    auto* amplitude = Line("IedSimSvAmplitude", 32);
    auto* phase = Line("IedSimSvPhase", 32);
    auto* quality = new QSpinBox;
    quality->setRange(0, 8191);
    quality->setValue(wave.quality);
    for (auto* control : {static_cast<QWidget*>(unit), static_cast<QWidget*>(mode), static_cast<QWidget*>(quality)})
        control->setMinimumHeight(28);
    if (wave.valid()) {
        scale->setText(QString::number(wave.unitsPerCode, 'g', 17));
        amplitude->setText(QString::number(wave.amplitude, 'g', 17));
    }
    phase->setText(QString::number(wave.phaseDegrees, 'g', 17));
    form->addRow(FormLabel("单位"), unit);
    form->addRow(FormLabel("波形"), mode);
    form->addRow(FormLabel("每码物理量"), scale);
    form->addRow(FormLabel("固定值或幅值"), amplitude);
    form->addRow(FormLabel("相位（度）"), phase);
    form->addRow(FormLabel("质量码"), quality);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    form->addRow(buttons);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    const auto phaseMode = [phase](int index) {
        phase->setEnabled(index != 0);
        if (index == 0) phase->setText("0");
    };
    connect(mode, &QComboBox::currentIndexChanged, &dialog, phaseMode);
    phaseMode(mode->currentIndex());
    if (dialog.exec() != QDialog::Accepted || !(run == m_session->status().revision.run) || !m_session->canConfigure()) return;
    bool scaleOk = false, amplitudeOk = false, phaseOk = false;
    const SvWaveform value{SvWaveform::Mode(mode->currentIndex()), unit->currentText(),
        scale->text().toDouble(&scaleOk), amplitude->text().toDouble(&amplitudeOk),
        phase->text().toDouble(&phaseOk), quality->value()};
    if (!scaleOk || !amplitudeOk || !phaseOk || !value.valid()) {
        Feedback(UiText("请核对单位、比例、幅值、相位和质量码。"));
        return;
    }
    auto scene = m_session->scenario();
    scene.sv[key][channel.key] = value;
    m_session->UpdateScenario(std::move(scene));
}

void IedSimWorkbench::UpdateMembers()
{
    QVector<QStringList> rows;
    const int index = m_sets->currentIndex() - 1;
    if (m_shownModel && index >= 0 && index < m_shownModel->dataSets.size()) {
        for (const auto& member : m_shownModel->dataSets[index].members) {
            rows.append({QString::number(member.ordinal), member.domain + '/' + member.item, member.fc, member.component, QString::number(member.fields.size()),
                member.declared, member.arrayIndex >= 0 ? QString::number(member.arrayIndex) : QString(), member.state == Scl::LinkState::Resolved ? UiText("已解析") : UiText("未解析")});
            if (rows.size() == 256) break;
        }
    }
    m_membersModel->Rows(std::move(rows));
}

void IedSimWorkbench::UpdateDiagnostics()
{
    QVector<QStringList> diagnostics, audit;
    const auto& status = m_session->status();
    if (!status.error.isEmpty()) diagnostics.append(QStringList{status.error, status.errorKey, QString()});
    if (!m_session->preflight().error.isEmpty()) diagnostics.append(QStringList{m_session->preflight().error, m_session->preflight().key, YesNo(true)});
    const auto snapshot = m_session->diagnosticSnapshot();
    for (const auto& diagnostic : m_session->diagnostics()) {
        QString location;
        if (snapshot && snapshot->analysis.document && diagnostic.node >= 0 && diagnostic.node < int(snapshot->analysis.document->nodes.size()))
            location = snapshot->path + ':' + QString::number(snapshot->analysis.document->nodes[diagnostic.node].source.line);
        diagnostics.append({diagnostic.code, location, YesNo(diagnostic.blocking)});
        if (diagnostics.size() >= 200) break;
    }
    m_diagnosticsModel->Rows(std::move(diagnostics));
    if (m_auditFrozen->isChecked()) return;
    const auto filter = m_auditFilter->text();
    for (const auto& event : status.audit) {
        if (!filter.isEmpty() && !event.action.contains(filter, Qt::CaseInsensitive) && !event.key.contains(filter, Qt::CaseInsensitive) && !event.reason.contains(filter, Qt::CaseInsensitive)) continue;
        audit.append({event.utc.toString(Qt::ISODateWithMs), event.action, event.key, event.reason, QString::number(event.revision.commit)});
    }
    m_auditModel->Rows(std::move(audit));
}

void IedSimWorkbench::UpdateModelInfo()
{
    if (!m_shownModel) { m_modelInfo->setText(UiText("尚无模型")); m_planInfo->clear(); return; }
    const auto& identity = m_shownModel->identity;
    m_modelInfo->setText(m_shownModel->snapshot->path + '\n' + identity.target.ied + '/' + identity.target.accessPoint + '\n' + identity.target.serverPath + '\n' +
        QStringLiteral("SHA-256 %1\n%2 %3 · DataSet %4 · RCB %5").arg(QString::fromLatin1(identity.sha256), UiText("叶属性")).arg(m_shownModel->fields.size()).arg(m_shownModel->dataSets.size()).arg(m_shownModel->blocks.size()));
    const auto& scene = m_session->scenario();
    const auto writes = std::count_if(scene.fields.cbegin(), scene.fields.cend(), [](const FieldPolicy& field) { return field.allowWrite; });
    const auto reports = std::count(scene.reports.cbegin(), scene.reports.cend(), true);
    m_planInfo->setText(QStringLiteral("%1 %2 · RCB %3 · %4 %5").arg(UiText("SP 白名单")).arg(writes).arg(reports).arg(UiText("控制反馈映射")).arg(scene.controls.size()));
}

void IedSimWorkbench::UpdateImpact(int slot)
{
    if (!m_shownModel || slot < 0) { m_impactInfo->clear(); return; }
    QStringList impacts;
    const auto& uses = m_shownModel->memberUses[slot];
    for (const auto& use : uses) {
        if (impacts.size() >= 32) break;
        const auto& set = m_shownModel->dataSets[use.dataSet];
        impacts.append(set.key + " #" + QString::number(set.members[use.memberIndex].ordinal));
    }
    m_impactInfo->setText(UiText("数据集成员出现次数") + QStringLiteral(" %1\n").arg(uses.size()) + impacts.join('\n'));
}

void IedSimWorkbench::UpdateControls()
{
    const bool configurable = m_session->canConfigure(), model = bool(m_session->model()), running = m_session->runtimeRunning(), idle = !m_session->busy();
    m_open->setEnabled(configurable); m_openScene->setEnabled(configurable); m_targets->setEnabled(configurable);
    m_compile->setEnabled(configurable && m_targets->currentIndex() > 0);
    for (auto* control : {m_applyScene, m_saveAs}) control->setEnabled(configurable && model);
    m_save->setEnabled(configurable && model && m_session->sceneRevision().has_value());
    m_name->setEnabled(configurable && model); m_port->setEnabled(configurable && model);
    m_clients->setEnabled(configurable && model);
    const bool applied = m_name->text() == m_session->scenario().name && m_port->value() == m_session->scenario().loopbackPort && m_clients->value() == m_session->scenario().maxClients;
    m_check->setEnabled(idle && !m_session->mmsRunning() && model && applied && m_session->available() && !m_session->sourceChanged());
    m_stopMms->setEnabled(idle && m_session->mmsRunning());
    const auto* goose = SelectedGoose();
    const bool ready = idle && applied && goose && !goose->active && goose->plan.error.isEmpty() && !m_session->sourceChanged();
    m_gooseTest->setEnabled(ready);
    m_gooseSimulation->setEnabled(ready);
    m_gooseCheck->setEnabled(ready);
    m_gooseStart->setEnabled(ready && goose->checked && goose->checkedTest == m_gooseTest->isChecked() &&
        goose->checkedSimulation == m_gooseSimulation->isChecked());
    m_gooseStop->setEnabled(idle && goose && goose->active);
    const auto* sv = SelectedSv();
    const bool canCheck = idle && applied && sv && !sv->active && sv->plan.error.isEmpty() && !m_session->sourceChanged();
    m_svConfigure->setEnabled(canCheck && configurable && m_svChannels->currentIndex().isValid());
    m_svCheck->setEnabled(canCheck);
    m_svStart->setEnabled(canCheck && sv->checked);
    m_svStep->setEnabled(idle && sv && sv->active && !m_session->sourceChanged());
    m_svCycle->setEnabled(m_svStep->isEnabled());
    m_svStop->setEnabled(idle && sv && sv->active);
    m_start->setEnabled(m_check->isEnabled() && m_session->checked());
    m_stop->setEnabled(m_session->running() || m_session->busy()); m_cancel->setEnabled(m_session->busy() || m_session->exporting());
    m_prev->setEnabled(model && m_cursorIndex > 0); m_next->setEnabled(model && !m_shownPage.exhausted && m_shownPage.next > m_cursors[m_cursorIndex]);
    const bool selected = model && !m_selectedKey.isEmpty();
    const auto slot = selected ? m_shownModel->slotsByKey.value(m_selectedKey, NoSlot) : NoSlot;
    const bool controlModel = slot >= 0 && m_shownModel->fields[slot].cdc == "SPC" &&
        m_shownModel->fields[slot].fc == "CF" && m_shownModel->fields[slot].attributePath == "ctlModel";
    m_controlMapping->setEnabled(configurable && controlModel);
    const bool generator = slot >= 0 && m_shownModel->fields[slot].basicType == "INT32" &&
        QStringList{"SP","ST","MX"}.contains(m_shownModel->fields[slot].fc);
    m_generator->setEnabled(configurable && generator);
    m_generator->setText(m_session->scenario().generators.contains(m_selectedKey)
                         ? UiText("修改生成器") : UiText("配置生成器"));
    m_generate->setEnabled(running && idle && generator && m_session->scenario().generators.contains(m_selectedKey));
    const bool typed = slot >= 0 && m_shownModel->fields[slot].type.kind != ValueKind::Unsupported &&
        !m_shownModel->fields[slot].protocolOwned && !(m_shownModel->fields[slot].cdc == "SPC" && m_shownModel->fields[slot].fc == "CF");
    const bool edit = selected && running && idle && typed;
    for (auto* line : {m_value, m_quality, m_time}) line->setEnabled(edit);
    for (auto* button : {m_submit, m_forceCommit}) button->setEnabled(edit);
    m_force->setEnabled(edit); m_override->setEnabled(edit); m_reload->setEnabled(selected);
    const bool policy = selected && typed && configurable;
    m_precision->setEnabled(policy || edit); m_policy->setEnabled(policy);
    for (auto* line : {m_initial, m_fixed, m_group}) line->setEnabled(policy);
    for (auto* check : {m_initialUse, m_fixedUse, m_favorite, m_groupRemove}) check->setEnabled(policy);
    m_allowWrite->setEnabled(policy && m_shownModel->fields[slot].fc == "SP");
    m_batch->setEnabled(running && idle && selected); m_fixedStep->setEnabled(running && idle && model);
    m_export->setEnabled(model && !m_session->exporting());
    m_reportPermit->setEnabled(configurable && m_reports->currentIndex().isValid() &&
        m_reportsModel->data(m_reportsModel->index(m_reports->currentIndex().row(), 2), Qt::DisplayRole).toString() == YesNo(true));
}

void IedSimWorkbench::Refresh()
{
    if (m_refreshing) return;
    m_refreshing = true;
    const auto previousState = m_state->text();
    const auto& status = m_session->status();
    const auto state = m_session->busy() ? UiText("后台任务进行中") : status.state == MmsServiceState::Running ? UiText("运行中") :
        status.state == MmsServiceState::Unavailable ? UiText("MMS 构建未启用") : status.state == MmsServiceState::Faulted ? UiText("故障") : UiText("已停止");
    m_state->setText(QStringLiteral("MMS · %1 · 127.0.0.1:%2 · %3 %4/%5 · %6 %7").arg(state).arg(m_session->scenario().loopbackPort)
        .arg(UiText("客户端")).arg(status.connections).arg(m_session->scenario().maxClients).arg(UiText("监听核验")).arg(YesNo(status.listenerVerified)));
    if (status.svActive) m_state->setText(m_state->text() + " · " + UiText("SV 预演中"));
    if (status.gooseActive) m_state->setText(m_state->text() + " · " + UiText("GOOSE 预演中"));
    if (m_lastSessionMessage != m_session->message()) { m_lastSessionMessage = m_session->message(); m_feedback.clear(); }
    auto message = m_feedback.isEmpty() ? m_session->message() : m_feedback;
    if (message == "loading-scl") message = UiText("正在读取 SCL");
    else if (message == "loading-scene-source") message = UiText("正在读取场景关联的 SCL");
    else if (message == "reading-scene") message = UiText("正在读取场景");
    else if (message == "compiling-model") message = UiText("正在编译模型");
    else if (message == "applying-scenario") message = UiText("正在应用场景");
    else if (message == "saving-scenario") message = UiText("正在保存场景");
    else if (message == "checking-preflight") message = UiText("正在启动预检");
    else if (message == "starting-mms") message = UiText("正在启动 MMS");
    else if (message == "stopping-mms") message = UiText("正在停止 MMS");
    else if (message == "exporting-audit") message = UiText("正在导出审计");
    else if (message == "select-target") message = UiText("请选择 IED / AP / Server");
    else if (message == "model-loaded-stopped") message = UiText("模型已加载，服务停止。");
    else if (message == "scenario-applied-stopped") message = UiText("场景配置已应用，服务停止。");
    else if (message == "scenario-saved") message = UiText("场景已保存");
    else if (message == "preflight-ready") message.clear();
    else if (message == "started") message = UiText("回环服务已启动");
    else if (message == "stopped") message = UiText("已停止");
    else if (message == "cancelled") message = UiText("已取消");
    else if (message == "audit-exported") message = UiText("审计已导出");
    else if (message == "commit-result" || message == "fixed-result") message = UiText("已返回提交结果");
    if (status.releaseVerified) message += " · " + UiText("资源释放已核验");
    if (m_session->sourceChanged()) message += " · " + UiText("源文件已变化，重新打开后方可启动。");
    if (m_session->checked()) message += " · " + UiText("预检通过，请确认启动回环服务。");
    if (m_session->loadingScl()) {
        const char* stage = "读取文件";
        switch (m_session->sclStage()) {
        case Scl::TaskStage::Reading: break;
        case Scl::TaskStage::SourceIndex: stage = "原文索引"; break;
        case Scl::TaskStage::Xml: stage = "XML 解析"; break;
        case Scl::TaskStage::ReferenceIndex: stage = "引用索引"; break;
        case Scl::TaskStage::Validation: stage = "校验"; break;
        case Scl::TaskStage::BrowseIndex: stage = "浏览索引"; break;
        }
        message += " · " + UiText(stage);
    }
    m_message->setText(message);
    if (m_shownCandidate != m_session->candidate()) {
        m_shownCandidate = m_session->candidate();
        QSignalBlocker block(m_targets); m_targets->clear(); m_targets->addItem(UiText("请选择 IED / AP / Server"));
        for (const auto& choice : m_session->targets()) m_targets->addItem(choice.target.ied + " / " + choice.target.accessPoint + " / " + choice.target.serverPath +
            (choice.state == Scl::LinkState::Resolved ? QString() : " · " + UiText("未解析")));
        m_targets->setCurrentIndex(0);
        m_candidateInfo->setText(m_shownCandidate ? m_shownCandidate->path : QString());
    }
    if (m_shownModel != m_session->model()) {
        m_shownModel = m_session->model(); m_treeModel->Set(m_shownModel);
        m_gooseModel->Rows({});
        m_gooseKey.clear();
        m_svModel->Rows({});
        m_svChannelsModel->Rows({});
        m_svKey.clear();
        m_selectedKey.clear(); m_cursors = {0}; m_cursorIndex = 0;
        m_exactKey.clear();
        { QSignalBlocker text(m_filter), fc(m_fc), scope(m_scope); m_filter->clear(); m_fc->setCurrentIndex(0); m_scope->setCurrentIndex(0); }
        QSignalBlocker block(m_sets); m_sets->clear(); m_sets->addItem(UiText("请选择静态数据集"));
        if (m_shownModel) {
            for (const auto& set : m_shownModel->dataSets) { if (m_sets->count() > 512) break; m_sets->addItem(set.key); }
        }
        UpdateMembers(); UpdateModelInfo();
    }
    if (!(m_shownRun == status.revision.run)) {
        const bool newInstance = m_shownRun.instance != status.revision.run.instance;
        m_shownRun = status.revision.run;
        if (newInstance) {
            m_gooseModel->Rows({});
            m_gooseKey.clear();
            m_name->setText(m_session->scenario().name); m_port->setValue(m_session->scenario().loopbackPort);
            m_clients->setValue(m_session->scenario().maxClients);
            const auto old = m_scope->currentData(); const int oldIndex = m_scope->currentIndex();
            QSignalBlocker block(m_scope); m_scope->clear(); m_scope->addItem(UiText("全部变量")); m_scope->addItem(UiText("收藏"));
            for (auto it = m_session->scenario().groups.cbegin(); it != m_session->scenario().groups.cend(); ++it) m_scope->addItem(it.key(), it.key());
            m_scope->setCurrentIndex(oldIndex > 1 ? qMax(0, m_scope->findData(old)) : qMax(0, oldIndex));
            UpdateModelInfo();
        }
        m_selectedKey.clear(); m_selectedInfo->setText(UiText("尚无选择")); m_selectionSummary->setText(UiText("尚无选择")); m_impactInfo->clear(); m_preview->clear(); m_values->clearSelection(); m_values->setCurrentIndex({});
        m_inspectorTabs->setCurrentIndex(m_session->runtimeRunning() ? 1 : 2);
    }
    if (isVisible() && !qobject_cast<QMenu*>(QApplication::activePopupWidget())) {
        if (m_shownModel && (m_session->page().revision.run == status.revision.run)) m_shownPage = m_session->page(); else m_shownPage = {};
        QVector<QStringList> rows;
        for (const auto& row : m_shownPage.rows) {
            const auto& field = m_shownModel->fields[row.slot]; const auto& value = row.value;
            rows.append({field.key, field.description, field.basicType, field.fc, ValueText(value.value), SourceText(value.source),
                value.quality ? QString::number(value.quality->bits) : QString(), value.sourceUtc.toString(Qt::ISODateWithMs), YesNo(value.forced),
                QString::number(value.revision), YesNo(m_session->scenario().fields.value(field.key).allowWrite)});
        }
        m_valuesModel->Rows(std::move(rows));
        if (!m_selectedKey.isEmpty() && !m_values->currentIndex().isValid()) { m_selectedKey.clear(); m_selectedInfo->setText(UiText("尚无选择")); m_selectionSummary->setText(UiText("尚无选择")); m_impactInfo->clear(); }
        m_pageInfo->setText(QStringLiteral("%1 · %2 %3 · commit %4 · %5").arg(m_cursorIndex + 1).arg(UiText("本页")).arg(m_shownPage.rows.size()).arg(m_shownPage.revision.commit).arg(m_shownPage.stale ? UiText("已停止 / 过期") : UiText("运行值")));
        if (m_tabs->currentIndex() == 2) {
            if (m_publications->currentIndex() == 0) UpdateReports();
            else if (m_publications->currentIndex() == 1) UpdateGoose();
            else UpdateSv();
        }
        if (m_tabs->currentIndex() == 3) UpdateDiagnostics();
        QVector<QStringList> results;
        for (const auto& item : m_session->result().items) results.append({item.key, item.error.isEmpty() ? UiText("成功") : item.error});
        m_resultsModel->Rows(std::move(results)); m_results->setVisible(!m_session->result().items.isEmpty());
        const auto& result = m_session->result();
        m_resultInfo->setText(result.revision.run.instance.isNull() ? QString() : result.error.isEmpty() ?
            UiText("提交变更") + QStringLiteral(" %1 · commit %2").arg(result.changes.size()).arg(result.revision.commit) : result.error);
    }
    UpdateControls(); m_refreshing = false;
    if (previousState != m_state->text()) emit ContextChanged();
}

void IedSimWorkbench::Retranslate()
{
    for (auto* root : {static_cast<QWidget*>(this), m_navigation, m_inspector}) {
        for (auto* widget : root->findChildren<QWidget*>()) {
            const auto text = widget->property("IedSimText").toByteArray(); if (text.isEmpty()) continue;
            if (auto* label = qobject_cast<QLabel*>(widget)) label->setText(UiText(text.constData()));
            if (auto* button = qobject_cast<QAbstractButton*>(widget)) button->setText(UiText(text.constData()));
        }
    }
    const char* pages[] = {"模型与场景", "运行变量", "报告与数据集", "诊断与审计"};
    for (int i = 0; i < 4; ++i) m_tabs->setTabText(i, UiText(pages[i]));
    m_publications->setTabText(0, UiText("报告与数据集"));
    m_publications->setTabText(1, UiText("GOOSE 预演"));
    m_publications->setTabText(2, UiText("SV 预演"));
    m_svModel->Headers({"SVCB", UiText("状态"), "svID", UiText("网络 APPID（十六进制）"), "MAC", "VLAN-ID", "PCP", "ConfRev",
        "smpCnt", UiText("帧数"), UiText("晚发"), UiText("漏样"), UiText("饱和"), UiText("失败"), UiText("原因")});
    m_svChannelsModel->Headers({UiText("引用"), UiText("质量引用"), UiText("单位"), UiText("每码物理量"), UiText("波形"),
        UiText("固定值或幅值"), UiText("峰值"), UiText("相位（度）"), UiText("质量码"), "INT32", UiText("实际质量码")});
    m_gooseModel->Headers({"GoCB", UiText("状态"), UiText("GOOSE 标识（appID / goID）"), UiText("网络 APPID（十六进制）"),
        "MAC", "VLAN-ID", "PCP", "MinTime (ms)", "MaxTime (ms)", "stNum", "sqNum", "TTL (ms)",
        UiText("帧数"), UiText("晚发"), UiText("失败"), "commit", UiText("原因")});
    const char* inspectorPages[] = {"对象", "值与品质", "策略", "影响"};
    for (int i = 0; i < 4; ++i) m_inspectorTabs->setTabText(i, UiText(inspectorPages[i]));
    m_filter->setPlaceholderText(UiText("引用 / 描述筛选")); m_fc->setItemText(0, UiText("全部 FC"));
    m_auditFilter->setPlaceholderText(UiText("筛选动作 / 引用 / 原因"));
    m_scope->setItemText(0, UiText("全部变量")); m_scope->setItemText(1, UiText("收藏"));
    if (m_targets->count()) m_targets->setItemText(0, UiText("请选择 IED / AP / Server"));
    if (m_sets->count()) m_sets->setItemText(0, UiText("请选择静态数据集"));
    m_valuesModel->Headers({UiText("引用"), UiText("描述"), "bType", "FC", UiText("值"), UiText("值源"), UiText("品质"), "UTC", "FORCED", "revision", UiText("MMS 白名单")});
    m_reportsModel->Headers({"RCB", "DataSet", UiText("有资格"), UiText("授权"), "Resv", "RptEna", UiText("生成"), "GI", "RptID", "ConfRev", "BufTm", UiText("类型"), "IntgPd", "Owner", UiText("溢出"), "PurgeBuf"});
    m_membersModel->Headers({UiText("序号"), UiText("引用"), "FC", UiText("组件"), UiText("叶属性"), "FCDA", UiText("数组索引"), UiText("解析状态")});
    m_diagnosticsModel->Headers({UiText("原因"), UiText("字段 / 来源节点"), UiText("阻断")});
    m_auditModel->Headers({"UTC", UiText("动作"), UiText("引用"), UiText("原因"), "commit"});
    m_resultsModel->Headers({UiText("引用"), UiText("结果")});
    UpdateModelInfo();
    if (m_shownModel) UpdateImpact(m_shownModel->slotsByKey.value(m_selectedKey, NoSlot));
    PreviewDraft();
}

QString IedSimWorkbench::Context() const { return m_state->text(); }
void IedSimWorkbench::FocusSearch() { m_tabs->setCurrentIndex(1); m_filter->setFocus(); m_filter->selectAll(); }
void IedSimWorkbench::Shutdown() { m_validation->stop(); disconnect(m_session, nullptr, this, nullptr); m_session->Shutdown(); }
void IedSimWorkbench::showEvent(QShowEvent* event) { QWidget::showEvent(event); m_session->SetVisible(true); Refresh(); }
void IedSimWorkbench::hideEvent(QHideEvent* event) { m_validation->stop(); m_session->SetVisible(false); QWidget::hideEvent(event); }
void IedSimWorkbench::changeEvent(QEvent* event) { QWidget::changeEvent(event); if (event->type() == QEvent::LanguageChange) { Retranslate(); Refresh(); } }
}
