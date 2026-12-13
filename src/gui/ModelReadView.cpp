#include "ModelReadView.hpp"

#include "AppSettings.hpp"
#include "SclInspector.hpp"
#include "ThemeTokens.hpp"
#include "UiTaskJournal.hpp"
#include "UiText.hpp"
#include "modelread/ModelReadP3Views.hpp"
#include "modelread/ModelReadResultView.hpp"
#include "modelread/ModelReadSettingsView.hpp"

#include <QComboBox>
#include <QFrame>
#include <QGridLayout>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPointer>
#include <QProgressBar>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStackedWidget>
#include <QStyle>
#include <QTextBrowser>
#include <QTimer>
#include <QTreeWidget>
#include <QVariantAnimation>
#include <QVBoxLayout>

namespace iec61850sim {
namespace {
constexpr auto GroupTitles = std::array{"设备与连接", "在线结果", "工程对照"};
constexpr auto RouteTitles = std::array{"已知地址", "装置发现", "MMS 模型", "定值", "数据集", "报告", "GOOSE", "SV", "SCL 对照"};
constexpr auto RouteIds = std::array{"known-address", "discovery", "mms-model", "settings", "data-sets", "reports", "goose", "sv", "scl-comparison"};
constexpr auto PhaseTitles = std::array{"建立关联", "模型目录与分类", "类型查询", "定值与元数据", "关闭关联"};

QLabel* Label(const char* name = "")
{
    auto* label = new QLabel;
    label->setObjectName(name);
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    label->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    return label;
}

QPushButton* Button(const char* name)
{
    auto* button = new QPushButton;
    button->setObjectName(name);
    button->setMinimumHeight(28);
    return button;
}

QString ConnectionStatus(ModelReadConnectState state)
{
    using State = ModelReadConnectState;
    switch (state) {
    case State::TestingTcp: return UiText("正在测试 TCP");
    case State::TestingMms: return UiText("正在建立 MMS 关联");
    case State::Canceling: return UiText("正在取消");
    case State::ConnectedAndClosed: return UiText("MMS 关联成功，会话已关闭。");
    case State::InvalidRoute: return UiText("所选源地址没有到目标的有效专用路由。");
    case State::TcpRefused: return UiText("TCP 连接被拒绝。");
    case State::TcpTimeout: return UiText("TCP 连接超时。");
    case State::TcpFailed: return UiText("TCP 连接失败。");
    case State::MmsTimeout: return UiText("MMS 握手超时。");
    case State::MmsFailed: return UiText("MMS 关联未建立，可能被拒绝或对端提前关闭。");
    case State::Canceled: return UiText("已取消");
    case State::ReadingModel: return UiText("正在读取在线模型");
    }
    return {};
}

QString ReadingStatus(OnlineStatus status)
{
    switch (status) {
    case OnlineStatus::Available: return UiText("✓ 读取完成");
    case OnlineStatus::Canceled: return UiText("已取消");
    case OnlineStatus::Limited: return UiText("⚠ 部分完成 · 读取预算已用尽");
    case OnlineStatus::Disconnected: return UiText("⚠ 部分完成 · 关联中断");
    case OnlineStatus::Timeout: return UiText("⚠ 部分完成 · 读取超时");
    default: return UiText("⚠ 部分完成 · 有项目未取得");
    }
}

QString StopLabel(ReadStop reason)
{
    switch (reason) {
    case ReadStop::Requests: return UiText("请求额度已用尽");
    case ReadStop::Pages: return UiText("目录页额度已用尽");
    case ReadStop::Records: return UiText("记录额度已用尽");
    case ReadStop::Bytes: return UiText("值字节额度已用尽");
    case ReadStop::Time: return UiText("采集时限已到");
    case ReadStop::Batches: return UiText("采集批次额度已用尽");
    case ReadStop::Identity: return UiText("模型身份无法确认");
    case ReadStop::Directory: return UiText("目录范围无法确认");
    case ReadStop::Plan: return UiText("定值计划容量已用尽");
    default: return {};
    }
}
}

class ModelReadProgressBar final : public QProgressBar {
public:
    ModelReadProgressBar()
    {
        setTextVisible(false);
        setFixedHeight(8);
        m_motion.setStartValue(0.0);
        m_motion.setEndValue(1.0);
        m_motion.setDuration(1500);
        m_motion.setLoopCount(-1);
        connect(&m_motion, &QVariantAnimation::valueChanged, this, [this] { update(); });
    }

    void SetActivity(bool active, bool animate, int processed = 0, int planned = 0)
    {
        setRange(0, active ? planned : 1);
        if (planned > 0)
            setValue(processed);
        setVisible(active);
        if (animate && m_motion.state() != QAbstractAnimation::Running)
            m_motion.start();
        else if (!animate && m_motion.state() != QAbstractAnimation::Stopped) {
            m_motion.stop();
            update();
        }
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const auto theme = ThemeTokens::Current();
        const QRectF track = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        painter.setPen(theme.border);
        painter.setBrush(theme.sunken);
        painter.drawRoundedRect(track, 3, 3);
        const auto inside = track.adjusted(1, 1, -1, -1);
        const qreal fraction = m_motion.state() == QAbstractAnimation::Running
            ? 1 - qAbs(2 * m_motion.currentValue().toDouble() - 1) : 0.5;
        const bool determinate = maximum() > 0;
        const qreal markerWidth = inside.width() * (determinate ? qreal(value()) / maximum() : 0.25);
        const qreal left = inside.left() + (determinate ? 0 : fraction * (inside.width() - markerWidth));
        painter.setPen(Qt::NoPen);
        painter.setBrush(theme.accent);
        painter.drawRoundedRect(QRectF(left, inside.top(), markerWidth, inside.height()), 2, 2);
    }

private:
    QVariantAnimation m_motion;
};

ModelReadView::ModelReadView(QWidget* parent)
    : QWidget(parent), m_connection(new ModelReadConnectionService(this))
{
    setObjectName("ModelReadView");
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(8, 6, 8, 6);
    m_connectionForm = BuildConnectionForm();
    outer->addWidget(m_connectionForm);
    BuildProgress(outer);
    m_pages = new QStackedWidget;
    m_pages->setObjectName("ModelReadPages");
    outer->addWidget(m_pages, 1);
    m_addressPage = new QWidget;
    m_onlineResults = new ModelReadResultView;
    m_discovery = new ModelReadDiscoveryView;
    m_onlineScl = new ModelReadSclView;
    m_settingsPage = new ModelReadSettingsView;
    for (auto* page : QList<QWidget*>{m_addressPage, m_discovery, m_onlineResults, m_settingsPage, m_onlineScl})
        m_pages->addWidget(page);
    BuildInspector();
    BuildNavigation();

    const auto selectTarget = [this](const QString& address) {
        if (m_connection->Active() || m_discovery->Active())
            return;
        m_target->setText(address);
        SelectRoute(Route::Address);
        m_target->setFocus();
    };
    connect(m_discovery, &ModelReadDiscoveryView::TargetSelected, this, selectTarget);
    connect(m_discovery, &ModelReadDiscoveryView::ActivityChanged, this, &ModelReadView::RefreshConnection);
    connect(m_onlineScl, &ModelReadSclView::TargetSelected, this, selectTarget);
    connect(m_onlineScl, &ModelReadSclView::OpenScl, this, &ModelReadView::OpenScl);
    connect(m_onlineScl, &ModelReadSclView::ScopeChanged, this, [this] {
        const auto scope = m_onlineScl->SelectedScope();
        m_settingsPage->SetScope(scope);
        m_onlineResults->SetScope(scope);
    });
    connect(m_onlineScl, &ModelReadSclView::Detail, this,
        [this](const QString& identity, const QString& properties, const QString& evidence, const QString& source) {
            if (m_route == Route::Scl)
                Inspect(identity, properties, evidence, source);
        });
    connect(m_onlineResults, &ModelReadResultView::Detail, this,
        [this](const QString& identity, const QString& properties, const QString& evidence, const QString& source) {
            if (m_pages->currentWidget() == m_onlineResults)
                Inspect(identity, properties, evidence, source, true);
        });
    connect(m_settingsPage, &ModelReadSettingsView::Detail, this,
        [this](const QString& identity, const QString& properties, const QString& evidence, const QString& source, const QString& units) {
            if (m_route != Route::Settings)
                return;
            Inspect(identity, properties, evidence, source, true);
            m_units->setHtml(units);
        });
    const auto openInspector = [this](InspectorPage page) {
        m_inspector->SetPage(page);
        emit RequestInspector();
    };
    connect(m_onlineResults, &ModelReadResultView::InspectPageRequested, this, openInspector);
    connect(m_settingsPage, &ModelReadSettingsView::InspectPageRequested, this, openInspector);
    connect(m_connection, &ModelReadConnectionService::Changed, this, &ModelReadView::ConnectionChanged);
    Retranslate();
    SelectRoute(Route::Address);
    RefreshInterfaces();
}

void ModelReadView::BuildNavigation()
{
    m_navigation = new QTreeWidget;
    m_navigation->setObjectName("ModelReadNavigation");
    m_navigation->setHeaderHidden(true);
    m_navigation->setIndentation(16);
    m_navigation->setUniformRowHeights(true);
    m_navigation->setEditTriggers(QAbstractItemView::NoEditTriggers);
    for (auto*& group : m_groups) {
        group = new QTreeWidgetItem(m_navigation);
        group->setFlags(group->flags() & ~Qt::ItemIsSelectable);
        group->setSizeHint(0, {0, 26});
        auto font = m_navigation->font();
        font.setBold(true);
        group->setFont(0, font);
    }
    for (int i = 0; i < int(Route::Count); ++i) {
        auto* group = m_groups[i < int(Route::Model) ? 0 : i == int(Route::Scl) ? 2 : 1];
        auto* item = new QTreeWidgetItem(group);
        item->setData(0, Qt::UserRole, i);
        item->setData(0, Qt::UserRole + 1, QString::fromLatin1(RouteIds[i]));
        item->setSizeHint(0, {0, 26});
        m_routes[i] = item;
    }
    m_navigation->expandAll();
    connect(m_navigation, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem* item) {
        if (!item || !item->data(0, Qt::UserRole).isValid())
            return;
        m_route = Route(item->data(0, Qt::UserRole).toInt());
        m_connectionForm->setVisible(m_route == Route::Address);
        switch (m_route) {
        case Route::Address: m_pages->setCurrentWidget(m_addressPage); break;
        case Route::Discovery: m_pages->setCurrentWidget(m_discovery); break;
        case Route::Settings: m_pages->setCurrentWidget(m_settingsPage); break;
        case Route::Scl: m_pages->setCurrentWidget(m_onlineScl); break;
        default:
            constexpr auto categories = std::array{OnlineCategory::Model, OnlineCategory::Count,
                OnlineCategory::DataSets, OnlineCategory::Reports, OnlineCategory::Goose, OnlineCategory::Sv};
            m_onlineResults->SetCategory(categories[int(m_route) - int(Route::Model)]);
            m_pages->setCurrentWidget(m_onlineResults);
            break;
        }
        RefreshConnection();
        emit ContextChanged();
    });
}

void ModelReadView::SelectRoute(Route route)
{
    auto* item = m_routes[int(route)];
    item->parent()->setExpanded(true);
    m_navigation->setCurrentItem(item);
}

void ModelReadView::BuildInspector()
{
    m_inspectorPane = new QWidget;
    auto* layout = new QVBoxLayout(m_inspectorPane);
    layout->setContentsMargins(4, 4, 4, 4);
    m_identity = Label("ModelReadIdentity");
    layout->addWidget(m_identity);
    auto* inspector = m_inspector = new SclInspector;
    inspector->setObjectName("ModelReadInspector");
    layout->addWidget(inspector, 1);
    m_properties = new QTextBrowser;
    m_evidence = new QTextBrowser;
    m_evidence->setObjectName("ModelReadEvidence");
    m_units = new QTextBrowser;
    m_source = new QPlainTextEdit;
    m_source->setReadOnly(true);
    for (auto* browser : {m_properties, m_evidence, m_units}) {
        browser->setOpenLinks(false);
        browser->setWordWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    }
    inspector->ShowContent(InspectorPage::Properties, m_properties);
    inspector->ShowContent(InspectorPage::Evidence, m_evidence);
    inspector->ShowContent(InspectorPage::Source, m_source);
    inspector->ShowContent(InspectorPage::Units, m_units);
    inspector->SetPage(InspectorPage::Properties);
}

void ModelReadView::BuildProgress(QVBoxLayout* outer)
{
    m_progressPanel = new QFrame;
    m_progressPanel->setObjectName("ModelReadProgressPanel");
    auto* layout = new QVBoxLayout(m_progressPanel);
    layout->setContentsMargins(8, 6, 8, 6);
    layout->setSpacing(4);
    m_progressBar = new ModelReadProgressBar;
    m_progressBar->setObjectName("ModelReadOnlineProgress");
    layout->addWidget(m_progressBar);

    auto* header = new QHBoxLayout;
    m_progressTitle = Label("ModelReadOnlinePhase");
    auto font = m_progressTitle->font();
    font.setBold(true);
    m_progressTitle->setFont(font);
    m_elapsedLabel = Label("ModelReadOnlineElapsed");
    m_elapsedLabel->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);
    m_cancelConnection = Button("ModelReadOnlineCancel");
    m_continueRead = Button("ModelReadOnlineContinue");
    header->addWidget(m_progressTitle, 1);
    header->addWidget(m_elapsedLabel);
    header->addWidget(m_cancelConnection);
    header->addWidget(m_continueRead);
    layout->addLayout(header);
    m_counts = Label("ModelReadOnlineCounts");
    layout->addWidget(m_counts);

    m_stepList = new QWidget;
    auto* steps = new QGridLayout(m_stepList);
    steps->setContentsMargins(0, 2, 0, 0);
    steps->setColumnStretch(0, 1);
    steps->setVerticalSpacing(1);
    for (int i = 0; i < int(PhaseTitles.size()); ++i) {
        m_stepTitles[i] = Label();
        m_stepStates[i] = Label();
        m_stepStates[i]->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);
        steps->addWidget(m_stepTitles[i], i, 0);
        steps->addWidget(m_stepStates[i], i, 1);
    }
    layout->addWidget(m_stepList);
    outer->addWidget(m_progressPanel);
    m_progressPanel->hide();
    m_elapsedTimer = new QTimer(this);
    m_elapsedTimer->setInterval(250);
    connect(m_elapsedTimer, &QTimer::timeout, this, &ModelReadView::RefreshElapsed);
    connect(m_cancelConnection, &QPushButton::clicked, m_connection, &ModelReadConnectionService::Cancel);
    connect(m_continueRead, &QPushButton::clicked, this, [this] {
        if (!m_discovery->Active())
            m_connection->ContinueRead(ConnectionDraft());
    });
}

QWidget* ModelReadView::BuildConnectionForm()
{
    auto* body = new QWidget;
    auto* layout = new QVBoxLayout(body);
    layout->setContentsMargins(8, 4, 8, 4);
    auto* form = new QGridLayout;
    form->setColumnStretch(1, 1);
    form->setColumnStretch(3, 1);
    layout->addLayout(form);

    m_interfaces = new QComboBox;
    m_interfaces->setObjectName("ModelReadOnlineInterface");
    m_interfaces->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_interfaces->setMinimumContentsLength(12);
    m_target = new QLineEdit;
    m_target->setObjectName("ModelReadOnlineTarget");
    m_target->setMaxLength(253);
    m_targetPort = new QSpinBox;
    m_targetPort->setObjectName("ModelReadOnlinePort");
    m_targetPort->setRange(1, 65535);
    m_targetPort->setValue(102);
    m_connectionTimeout = new QSpinBox;
    m_connectionTimeout->setObjectName("ModelReadOnlineTimeout");
    m_connectionTimeout->setRange(100, 60000);
    m_connectionTimeout->setValue(UiOption("network.timeoutMs").toInt());
    m_connectionTimeout->setSuffix(" ms");
    m_domainScope = new QLineEdit;
    m_domainScope->setObjectName("ModelReadOnlineDomain");
    m_domainScope->setMaxLength(129);
    for (auto* widget : QList<QWidget*>{m_interfaces, m_target, m_targetPort, m_connectionTimeout, m_domainScope})
        widget->setMinimumHeight(28);
    const auto field = [form](int row, int column, const char* caption, QWidget* input) {
        auto* label = new QLabel;
        label->setWordWrap(true);
        label->setProperty("modelReadCaption", caption);
        label->setBuddy(input);
        form->addWidget(label, row, column);
        form->addWidget(input, row, column + 1);
    };
    field(0, 0, "实验网卡及源 IPv4", m_interfaces);
    field(0, 2, "目标 IPv4", m_target);
    field(1, 0, "每阶段超时", m_connectionTimeout);
    field(1, 2, "端口", m_targetPort);
    field(2, 0, "MMS 域（可选）", m_domainScope);

    auto* actions = new QGridLayout;
    m_reload = Button("ModelReadOnlineRefreshInterfaces");
    m_testConnection = Button("ModelReadOnlineStart");
    m_readOnline = Button("ModelReadOnlineRead");
    m_openScl = Button("ModuleOpenScl");
    actions->addWidget(m_testConnection, 0, 0);
    actions->addWidget(m_readOnline, 0, 1);
    actions->addWidget(m_reload, 1, 0, Qt::AlignLeft);
    actions->addWidget(m_openScl, 1, 1, Qt::AlignLeft);
    actions->setColumnStretch(2, 1);
    layout->addLayout(actions);
    m_connectionStatus = Label("ModelReadOnlineStatus");
    layout->addWidget(m_connectionStatus);
    connect(m_openScl, &QPushButton::clicked, this, &ModelReadView::OpenScl);
    connect(m_reload, &QPushButton::clicked, this, &ModelReadView::RefreshInterfaces);
    connect(m_interfaces, &QComboBox::currentIndexChanged, this, &ModelReadView::RefreshConnection);
    connect(m_target, &QLineEdit::textChanged, this, &ModelReadView::RefreshConnection);
    connect(m_domainScope, &QLineEdit::textChanged, this, &ModelReadView::RefreshConnection);
    connect(m_targetPort, &QSpinBox::valueChanged, this, &ModelReadView::RefreshConnection);
    connect(m_connectionTimeout, &QSpinBox::valueChanged, this, &ModelReadView::RefreshConnection);
    connect(m_testConnection, &QPushButton::clicked, this, [this] {
        if (!m_discovery->Active())
            m_connection->Start(ConnectionDraft());
    });
    connect(m_readOnline, &QPushButton::clicked, this, [this] {
        if (!m_discovery->Active() && m_connection->ReadFull(ConnectionDraft(), m_domainScope->text().trimmed()))
            m_reviewAfterRead = m_connection->Current().id;
    });
    return body;
}

ModelReadEndpoint ModelReadView::ConnectionDraft() const
{
    ModelReadEndpoint endpoint;
    const int row = m_interfaces->currentIndex() - 1;
    if (row >= 0 && row < m_interfaceRows.size()) {
        endpoint.interfaceIndex = m_interfaceRows[row].index;
        endpoint.source = m_interfaceRows[row].ipv4;
    }
    endpoint.target = m_target->text().trimmed();
    endpoint.port = m_targetPort->value();
    endpoint.timeoutMs = m_connectionTimeout->value();
    return endpoint;
}

void ModelReadView::RefreshInterfaces()
{
    if (m_connection->Active() || m_discovery->Active())
        return;
    const auto previous = ConnectionDraft();
    {
        const QSignalBlocker blocker(m_interfaces);
        m_interfaces->clear();
        m_interfaces->addItem(UiText("选择实验网卡"));
        m_interfaceRows = m_connection->Interfaces();
        for (const auto& row : m_interfaceRows) {
            m_interfaces->addItem(row.name + " · " + row.ipv4);
            if (previous.interfaceIndex == row.index && previous.source == row.ipv4)
                m_interfaces->setCurrentIndex(m_interfaces->count() - 1);
        }
    }
    RefreshConnection();
}

void ModelReadView::ConnectionChanged()
{
    using State = ModelReadConnectState;
    const auto& result = m_connection->Current();
    const bool active = m_connection->Active();
    if (m_reportedSession == result.id && m_reportedState == result.state) {
        RenderProgress();
        return;
    }
    if (m_reportedSession != result.id) {
        delete m_taskOwner;
        m_taskOwner = new QObject(m_connection);
    }
    m_reportedSession = result.id;
    m_reportedState = result.state;
    const auto state = active ? (result.state == State::Canceling ? "Cancelling"
        : result.state == State::ReadingModel ? "Reading" : "Connecting")
        : result.state == State::Canceled ? "Cancelled"
        : result.model && (result.model->status != OnlineStatus::Available
            || result.model->settings.status != OnlineStatus::Available) ? "Partial"
        : result.state == State::ConnectedAndClosed ? "Completed" : "Failed";
    std::function<void()> cancel;
    if (active && result.state != State::Canceling) {
        cancel = [service = QPointer<ModelReadConnectionService>(m_connection), id = result.id] {
            if (service && service->Active() && service->Current().id == id)
                service->Cancel();
        };
    }
    ReportUiTask(m_taskOwner, result.readModel ? "MMS model read" : "MMS connection test", state, std::move(cancel));

    if (!active && m_reviewAfterRead == result.id) {
        m_reviewAfterRead = QUuid{};
        if (result.state == State::ConnectedAndClosed && result.model && m_route == Route::Address) {
            SelectRoute(result.model->settings.rows.isEmpty() ? Route::Model : Route::Settings);
            return;
        }
    }
    RefreshConnection();
}

void ModelReadView::RefreshConnection()
{
    const auto draft = ConnectionDraft();
    const auto domain = m_domainScope->text().trimmed();
    m_connection->InvalidateContinuation(draft, domain);
    const bool available = m_connection->Available();
    const bool active = m_connection->Active();
    const bool busy = active || m_discovery->Active();
    m_testConnection->setEnabled(!busy && m_connection->Valid(draft));
    m_readOnline->setEnabled(m_testConnection->isEnabled());
    for (auto* widget : QList<QWidget*>{m_interfaces, m_target, m_targetPort, m_connectionTimeout, m_reload, m_domainScope})
        widget->setEnabled(available && !busy);

    const auto& result = m_connection->Current();
    const bool same = m_connection->HasResult() && result.endpoint == draft;
    QString summary = UiText("未测试");
    if (m_connection->HasResult()) {
        summary = result.tcpMs >= 0 ? UiText("TCP 可达（%1 ms）").arg(result.tcpMs) + '\n' : QString();
        summary += ConnectionStatus(result.state);
        if (result.mmsMs >= 0)
            summary += '\n' + UiText("MMS 阶段用时 %1 ms").arg(result.mmsMs);
        if (result.finishedUtc.isValid())
            summary += '\n' + UiText("最近测试 %1").arg(DisplayDateTime(result.finishedUtc));
        if (result.errorCode != 0)
            summary += '\n' + UiText("诊断码 %1").arg(result.errorCode);
    }
    m_connectionStatus->setText(!available ? UiText("当前构建未启用在线模型读取。")
        : same ? summary : UiText("未测试"));
    m_connectionStatus->setVisible(!(same && result.readModel) && !active);
    RenderProgress();

    const auto& lastRead = m_connection->LastRead();
    const bool displayRead = lastRead.model && lastRead.endpoint == draft && lastRead.domainScope == domain
        && (result.fullRead || !result.readModel || result.id == lastRead.id);
    const auto evidence = displayRead ? lastRead : ModelReadConnectionEvidence{};
    m_onlineResults->SetReading(active && result.readModel);
    m_onlineResults->SetEvidence(evidence);
    m_settingsPage->SetOnline(evidence);
    m_discovery->SetContext(draft, active || !available);
    m_onlineScl->SetOnline(evidence, busy);

    if (m_pages->currentWidget() == m_onlineResults)
        m_onlineResults->InspectSelection();
    else if (m_route == Route::Scl)
        m_onlineScl->InspectSelection();
    else if (m_route == Route::Settings)
        m_settingsPage->InspectSelection();
    else if (m_route == Route::Address) {
        Inspect(UiText("已知地址"), m_connection->HasResult() ? QStringLiteral("%1 → %2:%3\n%4")
            .arg(result.endpoint.source, result.endpoint.target).arg(result.endpoint.port)
            .arg(DisplayDateTime(result.finishedUtc.isValid() ? result.finishedUtc : result.startedUtc)) : QString(),
            !same && m_connection->HasResult() ? UiText("上一次测试") + '\n' + summary : m_connectionStatus->text());
    } else {
        Inspect(UiText(RouteTitles[int(m_route)]));
    }
}

void ModelReadView::RenderProgress()
{
    const auto& evidence = m_connection->Current();
    const bool active = m_connection->Active();
    const bool currentRead = evidence.readModel && evidence.endpoint == ConnectionDraft()
        && evidence.domainScope == m_domainScope->text().trimmed();
    const bool resumable = !m_discovery->Active() && m_connection->CanContinue(ConnectionDraft());
    m_continueRead->setText(UiText("继续读取"));
    m_continueRead->setVisible(resumable);
    m_progressPanel->setVisible(active || currentRead);
    if (!active || !isVisible())
        m_elapsedTimer->stop();
    if (!active && !currentRead) {
        m_progressBar->SetActivity(false, false);
        return;
    }

    const auto& progress = evidence.progress;
    const auto phase = int(progress.phase);
    const bool canceling = evidence.state == ModelReadConnectState::Canceling;
    const bool determinate = active && progress.phase == ModelReadPhase::Settings && progress.settingsPlanned > 0;
    const bool animated = active && !canceling && isVisible()
        && !determinate && style()->styleHint(QStyle::SH_Widget_Animation_Duration, nullptr, m_progressBar) > 0;
    m_progressBar->SetActivity(active, animated, progress.settingsProcessed, determinate ? progress.settingsPlanned : 0);
    m_cancelConnection->setVisible(active);
    m_cancelConnection->setEnabled(active && !canceling);
    m_cancelConnection->setText(UiText(currentRead ? "取消读取" : "取消测试"));
    m_stepList->setVisible(active && currentRead);
    m_counts->setVisible(currentRead);

    auto title = ConnectionStatus(evidence.state);
    const auto outcome = !evidence.model ? OnlineStatus::Unread : evidence.model->settings.status != OnlineStatus::Available
        && evidence.model->status == OnlineStatus::Available ? evidence.model->settings.status : evidence.model->status;
    if (active && !canceling && progress.phase != ModelReadPhase::Association)
        title = UiText("正在读取 · %1").arg(UiText(PhaseTitles[phase]));
    else if (!active && evidence.model) {
        const bool processed = evidence.model->planFrozen && progress.settingsProcessed == progress.settingsPlanned
            && outcome == OnlineStatus::Partial;
        title = (processed ? UiText("处理完毕，有失败") : ReadingStatus(outcome)) + " · " + UiText("关联已关闭");
    }
    else if (!active && evidence.state == ModelReadConnectState::Canceled)
        title = UiText("读取已取消");
    else if (!active)
        title = UiText("⚠ 读取失败") + " · " + title;
    m_progressTitle->setText(title);
    m_progressBar->setAccessibleName(title);
    const auto theme = ThemeTokens::Current();
    const QColor color = active ? theme.accent : !evidence.model ? theme.error
        : outcome == OnlineStatus::Available ? theme.live : theme.warning;
    const auto panelStyle = QStringLiteral("#ModelReadProgressPanel { background: %1; border: 1px solid %2; }"
            "#ModelReadProgressPanel QLabel { color: %3; }")
        .arg(theme.raised.name(), color.name(), theme.text.name());
    if (m_progressPanel->styleSheet() != panelStyle)
        m_progressPanel->setStyleSheet(panelStyle);

    const QLocale locale;
    QString counts = UiText("目录页 %1 · 模型记录 %2 · 请求 %3").arg(locale.toString(progress.pagesReceived),
        locale.toString(progress.modelRecords), locale.toString(progress.requests));
    if (evidence.fullRead && progress.batches > 0)
        counts += " · " + UiText("采集批次 %1").arg(locale.toString(progress.batches));
    if (!active && evidence.fullRead && evidence.model) {
        const auto stop = StopLabel(evidence.model->stop);
        if (!stop.isEmpty())
            counts += " · " + stop;
    }
    if (progress.typesPlanned > 0)
        counts += " · " + UiText("类型 %1 / %2").arg(locale.toString(progress.typesProcessed), locale.toString(progress.typesPlanned));
    if (progress.settingsPlanned > 0) {
        const auto failed = progress.settingsProcessed - progress.settingsSucceeded - progress.settingsDenied;
        counts += '\n' + UiText("定值字段 %1 / %2 · 成功 %3 · 拒绝 %4 · 其他失败 %5 · 未执行 %6")
            .arg(locale.toString(progress.settingsProcessed), locale.toString(progress.settingsPlanned),
                locale.toString(progress.settingsSucceeded), locale.toString(progress.settingsDenied), locale.toString(failed),
                locale.toString(progress.settingsPlanned - progress.settingsProcessed));
    }
    if (active && phase == int(ModelReadPhase::Directory))
        counts += " · " + UiText("总量待确认");
    m_counts->setText(counts);
    for (int i = 0; i < int(PhaseTitles.size()); ++i) {
        const bool skipped = (i == int(ModelReadPhase::Types) && progress.typesPlanned == 0)
            || (i == int(ModelReadPhase::Settings) && progress.settingsPlanned == 0);
        const bool current = i == phase;
        const bool passed = i < phase && !skipped;
        m_stepTitles[i]->setText((current ? QStringLiteral("●  ") : passed ? QStringLiteral("✓  ") : QStringLiteral("○  "))
            + UiText(PhaseTitles[i]));
        m_stepStates[i]->setText(current ? UiText(canceling ? "正在取消" : "进行中")
            : passed ? UiText("已结束") : UiText(phase == int(ModelReadPhase::Closing) ? "未执行" : "等待中"));
    }
    RefreshElapsed();
    if (active && isVisible() && !m_elapsedTimer->isActive())
        m_elapsedTimer->start();
}

void ModelReadView::RefreshElapsed()
{
    const auto seconds = m_connection->ElapsedMs() / 1000;
    const auto minutes = QString::number(seconds / 60).rightJustified(2, '0');
    const auto remainder = QString::number(seconds % 60).rightJustified(2, '0');
    m_elapsedLabel->setText(UiText("已用时间 %1").arg(minutes + ':' + remainder));
}

void ModelReadView::Inspect(const QString& identity, const QString& properties, const QString& evidence,
    const QString& source, bool evidenceTable)
{
    m_identity->setText(identity);
    m_properties->setPlainText(properties);
    if (evidenceTable)
        m_evidence->setHtml(evidence);
    else
        m_evidence->setPlainText(evidence);
    m_source->setPlainText(source);
    m_units->setPlainText(UiText("不适用"));
}

void ModelReadView::Retranslate()
{
    for (int i = 0; i < int(GroupTitles.size()); ++i)
        m_groups[i]->setText(0, UiText(GroupTitles[i]));
    for (int i = 0; i < int(Route::Count); ++i)
        m_routes[i]->setText(0, UiText(RouteTitles[i]));
    for (auto* label : m_connectionForm->findChildren<QLabel*>()) {
        const auto caption = label->property("modelReadCaption").toByteArray();
        if (!caption.isEmpty())
            label->setText(UiText(caption.constData()));
    }
    if (m_interfaces->count())
        m_interfaces->setItemText(0, UiText("选择实验网卡"));
    m_target->setPlaceholderText(UiText("目标 IPv4，例如 192.0.2.25"));
    m_reload->setText(UiText("刷新网卡"));
    m_testConnection->setText(UiText("测试 MMS 连接"));
    m_readOnline->setText(UiText("读取装置模型"));
    m_openScl->setText(UiText("打开 SCL 文件"));
    RefreshConnection();
}

QWidget* ModelReadView::Navigation() const { return m_navigation; }

QString ModelReadView::Context() const
{
    return UiText(m_connection->Available() ? "实验网只读" : "在线读取未启用") + " · " + UiText(RouteTitles[int(m_route)]);
}

void ModelReadView::SetSclContext(std::shared_ptr<const SclSnapshot> snapshot, bool stale)
{
    m_onlineScl->SetSnapshot(snapshot, stale);
    const auto scope = m_onlineScl->SelectedScope();
    m_settingsPage->SetFile(snapshot, stale, scope);
    m_onlineResults->SetFile(std::move(snapshot), stale, scope);
}

void ModelReadView::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::LanguageChange) {
        Retranslate();
        emit ContextChanged();
    } else if (event->type() == QEvent::PaletteChange || event->type() == QEvent::StyleChange) {
        RenderProgress();
    }
}

void ModelReadView::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    RefreshConnection();
}

void ModelReadView::hideEvent(QHideEvent* event)
{
    QWidget::hideEvent(event);
    m_elapsedTimer->stop();
    m_progressBar->SetActivity(false, false);
}
}
