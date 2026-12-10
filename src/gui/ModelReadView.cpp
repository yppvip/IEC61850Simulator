#include <QDir>
#include "AppSettings.hpp"
#include "ModelReadView.hpp"
#include "modelread/ModelReadResultView.hpp"
#include "modelread/ModelReadP3Views.hpp"
#include "SclInspector.hpp"
#include "SclTableInteraction.hpp"
#include "UiTaskJournal.hpp"
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QTableWidget>
#include <QTabWidget>
#include <QTextBrowser>
#include <QTreeWidget>
#include <QVBoxLayout>
namespace iec61850sim {
namespace {
QString T(const char* source) {return UiTimeCaption(QCoreApplication::translate("iec61850sim::UiModelRead",source));}
template<class Widget> Widget* Caption(Widget* widget,const char* source) {
    widget->setProperty("ModelReadText",source);widget->setText(T(source));return widget;
}
QLabel* Label(const char* source) {
    auto* label=Caption(new QLabel,source);label->setWordWrap(true);label->setTextFormat(Qt::PlainText);
    label->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);return label;
}
QLabel* FormLabel(const char* source) {
    auto* label=Label(source);label->setSizePolicy(QSizePolicy::Preferred,QSizePolicy::Preferred);
    label->setMinimumWidth(176);label->setMaximumWidth(220);return label;
}
QPushButton* Button(const char* name,const char* source) {
    auto* button=Caption(new QPushButton,source);button->setObjectName(name);button->setMinimumHeight(28);return button;
}
QWidget* Scroll(QWidget* content) {
    auto* scroll=new QScrollArea;scroll->setFrameShape(QFrame::NoFrame);scroll->setWidgetResizable(true);
    scroll->setMinimumSize(0,0);scroll->setWidget(content);return scroll;
}
void Configure(QTableWidget* table,const char* name) {
    table->setObjectName(name);table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionMode(QAbstractItemView::SingleSelection);table->setWordWrap(true);
    table->setTextElideMode(Qt::ElideNone);table->verticalHeader()->setMinimumSectionSize(26);
    table->horizontalHeader()->setStretchLastSection(true);table->setMinimumSize(0,100);
    auto* interaction=new SclTableInteraction(table);interaction->SetModel(table->model());interaction->SetEnabled(true);
}
void Cell(QTableWidget* table,int row,int column,const QString& text) {
    auto* item=new QTableWidgetItem(text);item->setData(SclTableInteraction::FullValueRole,text);table->setItem(row,column,item);
}
QString Reason(const QString& reason) {
    if(reason=="demo-connecting-no-network")return T("正在准备本地演示会话，不执行网络连接。");
    if(reason=="demo-reading")return T("正在执行本地演示步骤。");
    if(reason=="demo-paused")return T("已暂停；继续或取消本次演示。");
    if(reason=="demo-cancelling")return T("正在取消本次演示。");
    if(reason=="demo-complete-disconnecting")return T("演示读取完成，正在断开短会话。");
    if(reason=="demo-scripted-evidence")return T("本地合成步骤证据，无设备响应。");
    if(reason=="demo-partial-script")return T("演示场景未取得此项。");
    if(reason=="demo-rejected")return T("演示拒绝：由场景指定，不是网络诊断。");
    if(reason=="demo-timeout")return T("演示超时：由场景指定，不等待或连接输入地址。");
    if(reason=="demo-partial-no-scl-publication")return T("部分结果：未取得项保留，不发布 SCL 快照。");
    if(reason=="demo-canceled-partial-retained")return T("已取消：保留本次演示的步骤与部分结果。");
    if(reason=="demo-completed-disconnected")return T("读取完成，演示短会话已断开；结果只读保留。");
    if(reason=="demo-option-combination-not-reviewed")return T("此选项组合没有已验证样例；可预览选项，禁止 ICD 导出。");
    if(reason=="demo-incomplete-no-icd")return T("结果尚不完整；只能导出带 DEMO 来源的报告。");
    if(reason=="demo-frozen-sample-not-device-readback")return T("冻结自建 ICD 样例；不是输入地址读回的工程。");
    return reason;
}

QString ConnectionStatus(ModelReadConnectState state)
{
    switch (state) {
    case ModelReadConnectState::TestingTcp: return T("正在测试 TCP");
    case ModelReadConnectState::TestingMms: return T("正在建立 MMS 关联");
    case ModelReadConnectState::Canceling: return T("正在取消连接测试");
    case ModelReadConnectState::ConnectedAndClosed: return T("MMS 关联成功，会话已关闭。");
    case ModelReadConnectState::InvalidRoute: return T("所选源地址没有到目标的有效专用路由。");
    case ModelReadConnectState::TcpRefused: return T("TCP 连接被拒绝。");
    case ModelReadConnectState::TcpTimeout: return T("TCP 连接超时。");
    case ModelReadConnectState::TcpFailed: return T("TCP 连接失败。");
    case ModelReadConnectState::MmsTimeout: return T("MMS 握手超时。");
    case ModelReadConnectState::MmsFailed: return T("MMS 关联未建立，可能被拒绝或对端提前关闭。");
    case ModelReadConnectState::Canceled: return T("连接测试已取消。");
    case ModelReadConnectState::ReadingModel: return T("正在读取在线模型");
    }
    return {};
}
}
ModelReadView::ModelReadView(QWidget* parent,ConnectionProfileStore* profiles):QWidget(parent),m_service(new ModelReadService(this)),m_connection(new ModelReadConnectionService(this)),m_profileStore(profiles?profiles:new ConnectionProfileStore(this)) {
    setObjectName("ModelReadView");setMinimumSize(0,0);
    auto* outer=new QVBoxLayout(this);outer->setContentsMargins(8,6,8,6);
    m_demoBanner=Label("DEMO · 本地模型读取演示，不连接输入地址。");
    outer->addWidget(m_demoBanner);
    auto* pageButtons=new QHBoxLayout;outer->addLayout(pageButtons);
    m_pages=new QStackedWidget(this);m_pages->setObjectName("ModelReadPages");
    const char* pageTitles[]={"1 · 连接档案","2 · 演示读取","3 · 差异与导出"};
    for(int i=0;i<3;++i) {
        auto* button=Button(qPrintable("ModelReadPage"+QString::number(i+1)),pageTitles[i]);
        pageButtons->addWidget(button);connect(button,&QPushButton::clicked,this,[this,i]{m_pages->setCurrentIndex(i);});
    }
    m_status=new QLabel;m_status->setObjectName("ModelReadStatus");m_status->setWordWrap(true);m_status->setTextFormat(Qt::PlainText);
    m_status->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);outer->addWidget(m_status);outer->addWidget(m_pages,1);
    auto* formPage=new QWidget;auto* formColumn=new QVBoxLayout(formPage);auto* form=new QFormLayout;formColumn->addLayout(form);
    form->setFormAlignment(Qt::AlignTop);form->setLabelAlignment(Qt::AlignLeft|Qt::AlignVCenter);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);form->setRowWrapPolicy(QFormLayout::WrapLongRows);
    m_profiles=new QComboBox;m_profiles->setObjectName("ModelReadProfiles");
    m_profileData=m_profileStore->Profiles();
    for(const auto& item:m_profileData)m_profiles->addItem(item.name);
    m_name=new QLineEdit;m_name->setObjectName("ModelReadProfileName");m_name->setMaxLength(128);
    m_host=new QLineEdit;m_host->setObjectName("ModelReadHost");m_host->setMaxLength(253);
    m_port=new QSpinBox;m_port->setObjectName("ModelReadPort");m_port->setRange(1,65535);m_port->setValue(102);
    m_timeout=new QSpinBox;m_timeout->setObjectName("ModelReadTimeout");m_timeout->setRange(100,60000);m_timeout->setValue(UiOption("network.timeoutMs").toInt());m_timeout->setSuffix(" ms");
    m_scenario=new QComboBox;m_scenario->setObjectName("ModelReadScenario");
    m_comparison=new QLineEdit;m_comparison->setObjectName("ModelReadComparison");m_comparison->setReadOnly(true);
    auto* comparisonRow=new QWidget;auto* comparisonLayout=new QHBoxLayout(comparisonRow);comparisonLayout->setContentsMargins(0,0,0,0);
    auto* browse=Button("ModelReadBrowse","选择本地文件");auto* clear=Button("ModelReadClearComparison","清除");
    comparisonLayout->addWidget(m_comparison,1);comparisonLayout->addWidget(browse);comparisonLayout->addWidget(clear);
    form->addRow(FormLabel("档案（仅本次运行）"),m_profiles);form->addRow(FormLabel("档案名称"),m_name);
    form->addRow(FormLabel("IP / 主机（不连接）"),m_host);form->addRow(FormLabel("端口（不连接）"),m_port);
    form->addRow(FormLabel("超时配置（不执行网络计时）"),m_timeout);form->addRow(FormLabel("演示场景"),m_scenario);
    form->addRow(FormLabel("可选本地比较文件"),comparisonRow);
    formColumn->addWidget(Label("比较文件仅保留本地引用；差异为合成场景，不执行真实工程匹配算法。"));
    auto* save=Button("ModelReadSaveProfile","保存为新档案");formColumn->addWidget(save,0,Qt::AlignLeft);
    m_start=Button("ModelReadStart","开始演示读取");formColumn->addWidget(m_start,0,Qt::AlignLeft);
    auto* openScl=Button("ModuleOpenScl","打开 SCL 文件");formColumn->addWidget(openScl,0,Qt::AlignLeft);formColumn->addStretch();
    connect(openScl,&QPushButton::clicked,this,&ModelReadView::OpenScl);
    const auto chooseProfile=[this](int i){if(i<0||i>=m_profileData.size())return;const auto& p=m_profileData[i];m_name->setText(p.name);m_host->setText(p.host);m_port->setValue(p.port);m_timeout->setValue(p.timeoutMs);};
    connect(m_profiles,&QComboBox::currentIndexChanged,this,chooseProfile);chooseProfile(0);
    connect(m_profileStore,&ConnectionProfileStore::Changed,this,[this]{const QSignalBlocker block(m_profiles);const int selected=m_profiles->currentIndex();m_profileData=m_profileStore->Profiles();m_profiles->clear();for(const auto& p:m_profileData)m_profiles->addItem(p.name);m_profiles->setCurrentIndex(selected);});
    connect(save,&QPushButton::clicked,this,[this]{
        if(m_profileData.size()>=16 || m_name->text().trimmed().isEmpty() || m_host->text().trimmed().isEmpty()) {
            m_status->setText(T("档案需名称与主机，最多保留 16 个档案。"));return;
        }
        ConnectionProfile p;p.name=m_name->text().trimmed();p.host=m_host->text().trimmed();p.port=m_port->value();p.timeoutMs=m_timeout->value();
        if(m_profileStore->Add(p).isNull()){m_status->setText(T("档案需名称与主机，最多保留 16 个档案。"));return;}m_profiles->setCurrentIndex(m_profileData.size()-1);
    });
    connect(browse,&QPushButton::clicked,this,[this]{const auto file=QFileDialog::getOpenFileName(this,T("选择本地文件"),{},"SCL (*.icd *.scd *.cid *.ccd)");if(!file.isEmpty())m_comparison->setText(file);});
    connect(clear,&QPushButton::clicked,m_comparison,&QLineEdit::clear);
    connect(m_start,&QPushButton::clicked,this,&ModelReadView::Start);
    m_pages->addWidget(Scroll(formPage));

    auto* progressPage=new QWidget;auto* progressLayout=new QVBoxLayout(progressPage);
    m_progress=new QProgressBar;m_progress->setObjectName("ModelReadProgress");m_progress->setRange(0,7);progressLayout->addWidget(m_progress);
    m_steps=new QTableWidget(7,4);Configure(m_steps,"ModelReadSteps");progressLayout->addWidget(m_steps,1);
    auto* controls=new QHBoxLayout;
    m_pause=Button("ModelReadPause","暂停");m_resume=Button("ModelReadResume","继续");m_cancel=Button("ModelReadCancel","取消");m_retry=Button("ModelReadRetry","重试同一场景");
    for(auto* button:{m_pause,m_resume,m_cancel,m_retry})controls->addWidget(button);progressLayout->addLayout(controls);
    connect(m_pause,&QPushButton::clicked,m_service,&ModelReadService::Pause);connect(m_resume,&QPushButton::clicked,m_service,&ModelReadService::Resume);
    connect(m_cancel,&QPushButton::clicked,m_service,&ModelReadService::Cancel);
    connect(m_retry,&QPushButton::clicked,this,[this]{m_viewedHistory=QUuid{};m_rendered.reset();m_inspection.clear();if(m_service->Retry())m_pages->setCurrentIndex(1);});
    m_pages->addWidget(progressPage);

    auto* resultPage=new QWidget;auto* resultLayout=new QVBoxLayout(resultPage);
    resultLayout->addWidget(Label("合成目录与差异 · 未取得项不能作为完整工程证据。"));
    m_catalogue=new QTreeWidget;m_catalogue->setObjectName("ModelReadCatalogue");m_catalogue->setColumnCount(3);
    m_catalogue->setTextElideMode(Qt::ElideNone);m_catalogue->setMinimumSize(0,120);m_catalogue->setUniformRowHeights(false);
    auto* treeInteraction=new SclTableInteraction(m_catalogue);treeInteraction->SetModel(m_catalogue->model());treeInteraction->SetEnabled(true);
    m_catalogue->setMaximumHeight(240);resultLayout->addWidget(m_catalogue);
    m_differences=new QTableWidget(0,4);Configure(m_differences,"ModelReadDifferences");m_differences->setMaximumHeight(180);resultLayout->addWidget(m_differences);
    m_diffEmpty=Label("本场景没有合成差异；不表示真实工程一致。");resultLayout->addWidget(m_diffEmpty);
    auto* exportForm=new QFormLayout;exportForm->setRowWrapPolicy(QFormLayout::WrapLongRows);resultLayout->addLayout(exportForm);
    m_edition=new QComboBox;m_edition->setObjectName("ModelReadEdition");m_edition->addItems({"2007/B/4","2003/A"});
    m_namespace=new QComboBox;m_namespace->setObjectName("ModelReadNamespace");m_namespace->addItems({"http://www.iec.ch/61850/2003/SCL","urn:demo:unsupported"});
    exportForm->addRow(FormLabel("样例版本"),m_edition);exportForm->addRow(FormLabel("样例 namespace"),m_namespace);
    auto* flags=new QHBoxLayout;m_structure=Caption(new QCheckBox,"结构");m_dataSets=Caption(new QCheckBox,"数据集");m_reports=Caption(new QCheckBox,"报告");
    for(auto* flag:{m_structure,m_dataSets,m_reports}){flag->setChecked(true);flag->setMinimumHeight(28);flags->addWidget(flag);connect(flag,&QCheckBox::toggled,this,&ModelReadView::RefreshPreview);}
    m_structure->setObjectName("ModelReadStructure");m_dataSets->setObjectName("ModelReadDataSets");m_reports->setObjectName("ModelReadReports");resultLayout->addLayout(flags);
    connect(m_edition,&QComboBox::currentIndexChanged,this,&ModelReadView::RefreshPreview);connect(m_namespace,&QComboBox::currentIndexChanged,this,&ModelReadView::RefreshPreview);
    m_exportState=new QLabel;m_exportState->setObjectName("ModelReadExportStatus");m_exportState->setWordWrap(true);m_exportState->setTextFormat(Qt::PlainText);
    m_exportState->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);resultLayout->addWidget(m_exportState);
    m_preview=new QPlainTextEdit;m_preview->setObjectName("ModelReadExportPreview");m_preview->setReadOnly(true);m_preview->setMinimumSize(0,160);
    auto codeFont=qApp->font();codeFont.setFamily(QFontDatabase::systemFont(QFontDatabase::FixedFont).family());codeFont.setFixedPitch(true);
    m_preview->setFont(codeFont);resultLayout->addWidget(m_preview);
    m_export=Button("ModelReadExportSample","导出演示 ICD 样例");m_report=Button("ModelReadExportReport","导出演示报告");
    resultLayout->addWidget(m_export,0,Qt::AlignLeft);resultLayout->addWidget(m_report,0,Qt::AlignLeft);
    const auto exportFile=[this](bool sample) {
        const auto selected=Viewed(); const auto options=Options();
        const auto path=QFileDialog::getSaveFileName(this,sample ? T("导出演示 ICD 样例") : T("导出演示报告"),
            QDir(UiOption("storage.exportDirectory").toString()).filePath(sample ? "DEMO.ModelRead.icd" : "DEMO.ModelRead.json"),sample ? "ICD (*.icd)" : "JSON (*.json)",nullptr,QFileDialog::DontConfirmOverwrite);
        if(path.isEmpty())return;QString error;
        const bool ok=sample ? ModelReadService::ExportSample(selected,options,path,&error) : ModelReadService::ExportReport(selected,path,&error);
        m_exportState->setText(ok ? T("已导出演示文件（未覆盖已有文件）。")+'\n'+path : T("导出失败；原文件保持。")+'\n'+Reason(error));
    };
    connect(m_export,&QPushButton::clicked,this,[exportFile]{exportFile(true);});connect(m_report,&QPushButton::clicked,this,[exportFile]{exportFile(false);});
    m_pages->addWidget(Scroll(resultPage));
    if (m_connection->Available()) {
        AddConnectionPage();
        auto* online = Button("ModelReadOnlinePage", "实验网只读");
        pageButtons->addWidget(online);
        connect(online, &QPushButton::clicked, this, [this] {
            m_pages->setCurrentWidget(m_connectionPage);
        });
    }

    m_navigation=new QListWidget;m_navigation->setObjectName("ModelReadResults");m_navigation->setMinimumSize(0,0);
    connect(m_navigation,&QListWidget::currentRowChanged,this,[this](int row){
        if (row >= 0 && m_navigation->item(row)->data(Qt::UserRole + 1).toBool()) {
            const int tab = m_navigation->item(row)->data(Qt::UserRole + 1).toInt() - 1;
            m_pages->setCurrentWidget(m_connectionPage);
            m_onlineTabs->setCurrentIndex(tab);
            return;
        }
        if(row<0)return;m_viewedHistory=m_navigation->item(row)->data(Qt::UserRole).toUuid();m_rendered.reset();m_inspection.clear();
        m_pages->setCurrentIndex(m_viewedHistory.isNull() ? 0 : 2);Refresh();
    });
    m_inspectorPane=new QWidget;auto* inspectorLayout=new QVBoxLayout(m_inspectorPane);inspectorLayout->setContentsMargins(4,4,4,4);
    m_identity=Label("DEMO · 尚无选择");m_identity->setObjectName("ModelReadIdentity");inspectorLayout->addWidget(m_identity);
    m_scope=Label("仅本地演示会话；不适用于真实设备。");inspectorLayout->addWidget(m_scope);
    m_inspector=new SclInspector;m_inspector->setObjectName("ModelReadInspector");inspectorLayout->addWidget(m_inspector,1);
    m_properties=new QTextBrowser;m_evidence=new QTextBrowser;m_units=new QTextBrowser;m_source=new QPlainTextEdit;m_source->setReadOnly(true);
    for(auto* browser:{m_properties,m_evidence,m_units})browser->setOpenLinks(false);
    m_inspector->ShowContent(InspectorPage::Properties,m_properties);m_inspector->ShowContent(InspectorPage::Evidence,m_evidence);
    m_inspector->ShowContent(InspectorPage::Source,m_source);m_inspector->ShowContent(InspectorPage::Units,m_units);
    m_inspector->SetPage(InspectorPage::Properties);
    connect(m_steps,&QTableWidget::currentCellChanged,this,[this](int row,int,int,int){
        const auto s=Viewed();if(!s || row<0 || row>=s->steps.size())return;const auto& step=s->steps[row];
        m_inspection="step:"+step.key;
        Inspect(step.key,step.state+" / "+QString::number(step.elapsedMs)+" ms",Reason(step.reason));
    });
    connect(m_catalogue,&QTreeWidget::currentItemChanged,this,[this](QTreeWidgetItem* item){if(item){m_inspection="node:"+item->text(0);Inspect(item->text(0),item->text(1)+'\n'+item->text(2),T("来自冻结合成目录，未连接输入设备。"));}});
    connect(m_differences,&QTableWidget::currentCellChanged,this,[this](int row,int,int,int){const auto s=Viewed();if(!s || row<0 || row>=s->differences.size())return;const auto& diff=s->differences[row];m_inspection="diff:"+diff.key;Inspect(diff.key,diff.kind+'\n'+diff.before+" → "+diff.after,T("合成差异；没有执行本地文件匹配。"));});
    connect(m_service,&ModelReadService::Changed,this,[this]{emit ContextChanged();if(isVisible())Refresh();});
    connect(m_pages, &QStackedWidget::currentChanged, this, [this] {
        const bool online = ShowingConnection();
        m_demoBanner->setVisible(!online);
        m_status->setVisible(!online);
        m_rendered.reset();
        Refresh();
        emit ContextChanged();
    });
    Retranslate();Refresh();
}

void ModelReadView::AddConnectionPage()
{
    auto* body = new QWidget;
    auto* layout = new QVBoxLayout(body);
    layout->addWidget(Label("实验网只读 · 已知地址"));
    layout->addWidget(Label("确认所选网卡和地址属于获准的实验网。连接测试使用明文 MMS，完成后关闭会话。"));
    auto* form = new QFormLayout;
    form->setRowWrapPolicy(QFormLayout::WrapLongRows);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    layout->addLayout(form);
    m_interfaces = new QComboBox;
    m_interfaces->setObjectName("ModelReadOnlineInterface");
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
    for (auto* widget : QList<QWidget*>{m_interfaces, m_target, m_targetPort, m_connectionTimeout})
        widget->setMinimumHeight(28);
    const auto row = [form](const char* title, QWidget* input) {
        auto* label = FormLabel(title);
        label->setBuddy(input);
        form->addRow(label, input);
    };
    row("实验网卡及源 IPv4", m_interfaces);
    row("目标 IPv4", m_target);
    row("端口", m_targetPort);
    row("每阶段超时", m_connectionTimeout);

    auto* tools = new QHBoxLayout;
    auto* reload = Button("ModelReadOnlineRefreshInterfaces", "刷新网卡");
    auto* useProfile = Button("ModelReadOnlineUseProfile", "带入当前档案");
    tools->addWidget(reload);
    tools->addWidget(useProfile);
    tools->addStretch();
    layout->addLayout(tools);
    auto* actions = new QHBoxLayout;
    m_testConnection = Button("ModelReadOnlineStart", "测试 MMS 连接");
    m_readOnline = Button("ModelReadOnlineRead", "读取装置模型");
    m_cancelConnection = Button("ModelReadOnlineCancel", "取消");
    actions->addWidget(m_testConnection);
    actions->addWidget(m_readOnline);
    actions->addWidget(m_cancelConnection);
    actions->addStretch();
    layout->addLayout(actions);
    m_connectionStatus = Label("未测试");
    m_connectionStatus->setObjectName("ModelReadOnlineStatus");
    layout->addWidget(m_connectionStatus);
    layout->addWidget(Label("连接测试只验证服务关联。使用读取装置模型获取目录和控制块。"));
    layout->addStretch();

    m_onlineTabs = new QTabWidget;
    m_onlineTabs->setObjectName("ModelReadOnlineTabs");
    m_onlineTabs->addTab(Scroll(body), T("已知地址"));
    m_onlineResults = new ModelReadResultView;
    m_onlineTabs->addTab(m_onlineResults, T("在线读取结果"));
    m_discovery = new ModelReadDiscoveryView;
    m_onlineTabs->addTab(m_discovery, T("装置发现"));
    m_onlineScl = new ModelReadSclView;
    m_onlineTabs->addTab(m_onlineScl, T("SCL 对照"));
    const auto selectTarget = [this](const QString& address) {
        if (m_connection->Active() || m_discovery->Active())
            return;
        m_target->setText(address);
        m_onlineTabs->setCurrentIndex(0);
        m_target->setFocus();
    };
    connect(m_discovery, &ModelReadDiscoveryView::TargetSelected, this, selectTarget);
    connect(m_onlineScl, &ModelReadSclView::TargetSelected, this, selectTarget);
    connect(m_onlineScl, &ModelReadSclView::OpenScl, this, &ModelReadView::OpenScl);
    connect(m_discovery, &ModelReadDiscoveryView::ActivityChanged, this, &ModelReadView::RefreshConnection);
    connect(m_onlineScl, &ModelReadSclView::Detail, this,
        [this](const QString& identity, const QString& properties, const QString& evidence, const QString& source) {
            if (!ShowingConnection() || m_onlineTabs->currentIndex() != 3)
                return;
            m_identity->setText(identity);
            m_properties->setPlainText(properties);
            m_evidence->setPlainText(evidence);
            m_source->setPlainText(source);
            m_units->setPlainText(T("不适用"));
        });
    m_connectionPage = m_onlineTabs;
    m_pages->addWidget(m_connectionPage);
    RefreshInterfaces();
    connect(reload, &QPushButton::clicked, this, [this] {
        if (!m_connection->Active() && !m_discovery->Active())
            RefreshInterfaces();
    });
    connect(useProfile, &QPushButton::clicked, this, [this] {
        if (!m_connection->Active() && !m_discovery->Active()) {
            m_target->setText(m_host->text().trimmed());
            m_targetPort->setValue(m_port->value());
            m_connectionTimeout->setValue(m_timeout->value());
        }
    });
    connect(m_interfaces, &QComboBox::currentIndexChanged, this, &ModelReadView::RefreshConnection);
    connect(m_target, &QLineEdit::textChanged, this, &ModelReadView::RefreshConnection);
    connect(m_targetPort, &QSpinBox::valueChanged, this, &ModelReadView::RefreshConnection);
    connect(m_connectionTimeout, &QSpinBox::valueChanged, this, &ModelReadView::RefreshConnection);
    connect(m_testConnection, &QPushButton::clicked, this, [this] {
        if (!m_discovery->Active())
            m_connection->Start(ConnectionDraft());
    });
    connect(m_readOnline, &QPushButton::clicked, this, [this] {
        if (!m_discovery->Active() && m_connection->ReadModel(ConnectionDraft()))
            m_onlineTabs->setCurrentIndex(1);
    });
    connect(m_cancelConnection, &QPushButton::clicked, m_connection, &ModelReadConnectionService::Cancel);
    connect(m_onlineResults, &ModelReadResultView::CancelRequested, m_connection, &ModelReadConnectionService::Cancel);
    connect(m_onlineTabs, &QTabWidget::currentChanged, this, [this](int) {
        m_rendered.reset();
        Refresh();
        emit ContextChanged();
    });
    connect(m_onlineResults, &ModelReadResultView::Detail, this,
        [this](const QString& identity, const QString& properties, const QString& evidence) {
            if (!ShowingConnection() || m_onlineTabs->currentIndex() != 1)
                return;
            m_identity->setText(identity);
            m_properties->setPlainText(properties);
            m_evidence->setPlainText(evidence);
            m_source->setPlainText(T("在线读取记录使用 MMS 对象引用。"));
            m_units->setPlainText(T("不适用"));
        });
    connect(m_connection, &ModelReadConnectionService::Changed, this, [this] {
        const auto state = m_connection->Current().state;
        const auto& result = m_connection->Current();
        const auto taskState = m_connection->Active()
            ? (state == ModelReadConnectState::Canceling ? "Cancelling"
                : state == ModelReadConnectState::ReadingModel ? "Reading" : "Connecting")
            : result.model && result.model->status != OnlineStatus::Available && state != ModelReadConnectState::Canceled ? "Partial"
            : state == ModelReadConnectState::ConnectedAndClosed ? "Completed"
            : state == ModelReadConnectState::Canceled ? "Cancelled" : "Failed";
        ReportUiTask(m_connection, result.readModel ? "MMS model read" : "MMS connection test", taskState,
            m_connection->Active() ? std::function<void()>([service = m_connection]{ service->Cancel(); }) : std::function<void()>());
        if (isVisible() && ShowingConnection())
            RefreshConnection();
        emit ContextChanged();
    });
}

bool ModelReadView::ShowingConnection() const
{
    return m_connectionPage && m_pages->currentWidget() == m_connectionPage;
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
    if (m_connection->Active())
        return;
    const auto previous = ConnectionDraft();
    {
        const QSignalBlocker block(m_interfaces);
        m_interfaces->clear();
        m_interfaces->addItem(T("选择实验网卡"));
        m_interfaceRows = m_connection->Interfaces();
        for (const auto& row : m_interfaceRows) {
            m_interfaces->addItem(row.name + " · " + row.ipv4);
            if (previous.interfaceIndex == row.index && previous.source == row.ipv4)
                m_interfaces->setCurrentIndex(m_interfaces->count() - 1);
        }
    }
    RefreshConnection();
}

void ModelReadView::RefreshConnection()
{
    if (!ShowingConnection())
        return;
    const auto draft = ConnectionDraft();
    const bool active = m_connection->Active();
    const bool discovering = m_discovery->Active();
    m_testConnection->setEnabled(!active && !discovering && m_connection->Valid(draft));
    m_readOnline->setEnabled(m_testConnection->isEnabled());
    m_cancelConnection->setEnabled(active && m_connection->Current().state != ModelReadConnectState::Canceling);
    for (auto* widget : QList<QWidget*>{m_interfaces, m_target, m_targetPort, m_connectionTimeout})
        widget->setEnabled(!active && !discovering);
    const auto& result = m_connection->Current();
    QString summary = T("未测试");
    if (m_connection->HasResult()) {
        summary = result.tcpMs >= 0 ? T("TCP 可达（%1 ms）").arg(result.tcpMs) + '\n' : QString();
        summary += ConnectionStatus(result.state);
        if (result.mmsMs >= 0)
            summary += '\n' + T("MMS 阶段用时 %1 ms").arg(result.mmsMs);
        if (result.finishedUtc.isValid())
            summary += '\n' + T("最近测试 %1").arg(DisplayDateTime(result.finishedUtc));
        if (result.errorCode != 0)
            summary += '\n' + T("诊断码 %1").arg(result.errorCode);
    }
    const bool same = m_connection->HasResult() && result.endpoint == draft;
    m_connectionStatus->setText(same ? summary : T("未测试"));
    m_scope->setText(Context());
    const auto& lastRead = m_connection->LastRead();
    const bool displayRead = lastRead.model && lastRead.endpoint == draft && (!result.readModel || result.id == lastRead.id);
    m_onlineResults->SetEvidence(displayRead ? lastRead : ModelReadConnectionEvidence{});
    m_onlineResults->SetActivity(active && result.readModel, active && result.state != ModelReadConnectState::Canceling,
        same && result.readModel ? summary : QString());
    m_discovery->SetContext(draft, active);
    m_onlineScl->SetOnline(displayRead ? lastRead : ModelReadConnectionEvidence{}, active || discovering);
    if (m_onlineTabs->currentIndex() == 1) {
        m_onlineResults->InspectSelection();
        return;
    }
    if (m_onlineTabs->currentIndex() == 3) {
        m_onlineScl->InspectSelection();
        return;
    }
    if (m_onlineTabs->currentIndex() == 2) {
        m_identity->setText(T("装置发现"));
        m_properties->clear();
        m_evidence->clear();
        m_source->clear();
        m_units->setPlainText(T("不适用"));
        return;
    }
    m_identity->setText(T("MMS 连接测试"));
    m_properties->setPlainText(m_connection->HasResult() ? QStringLiteral("%1 → %2:%3\n%4")
        .arg(result.endpoint.source).arg(result.endpoint.target).arg(result.endpoint.port)
        .arg(DisplayDateTime(result.finishedUtc.isValid() ? result.finishedUtc : result.startedUtc)) : QString());
    m_evidence->setPlainText(!same && m_connection->HasResult() ? T("上一次测试") + '\n' + summary : summary);
    m_source->setPlainText(T("连接测试未读取装置模型或文件。"));
    m_units->setPlainText(T("不适用"));
}
QWidget* ModelReadView::Navigation() const {return m_navigation;}
void ModelReadView::SetSclContext(std::shared_ptr<const SclSnapshot> snapshot, bool stale)
{
    if (m_onlineScl)
        m_onlineScl->SetSnapshot(std::move(snapshot), stale);
}
ModelReadResult ModelReadView::Viewed() const {
    for(const auto& result:m_service->History())if(result->id==m_viewedHistory)return result;
    return m_service->Current();
}
QString ModelReadView::Context() const {
    if (ShowingConnection()) {
        switch (m_onlineTabs->currentIndex()) {
        case 1: return T("实验网只读 · 在线读取结果");
        case 2: return T("实验网只读 · 装置发现");
        case 3: return T("实验网只读 · SCL 对照");
        default: return T("实验网只读 · 已知地址");
        }
    }
    const auto s=m_service->Current();return "DEMO · "+ModelReadService::StateKey(s->state)
        +(s->id.isNull()? QString() : " · "+s->profile.name+" · "+s->id.toString(QUuid::WithoutBraces));
}
void ModelReadView::Start() {
    auto profile=m_profileData[m_profiles->currentIndex()];profile.name=m_name->text().trimmed();profile.host=m_host->text().trimmed();profile.port=m_port->value();profile.timeoutMs=m_timeout->value();
    m_viewedHistory=QUuid{};m_rendered.reset();m_inspection.clear();
    if(!m_service->Start(profile,ModelReadScenario(m_scenario->currentIndex()),m_comparison->text())) {
        m_status->setText(T("无法开始：检查档案、本地文件或当前活动任务。"));return;
    }
    m_pages->setCurrentIndex(1);
}
ModelReadExportOptions ModelReadView::Options() const {
    ModelReadExportOptions options;options.edition=m_edition->currentText();options.namespaceUri=m_namespace->currentText();
    options.structure=m_structure->isChecked();options.dataSets=m_dataSets->isChecked();options.reports=m_reports->isChecked();return options;
}
void ModelReadView::RefreshPreview() {
    if(!m_export)return;
    const auto result=Viewed();const auto options=Options();const auto preview=ModelReadService::Preview(result,options);
    m_export->setEnabled(preview.allowed);m_report->setEnabled(result && !result->id.isNull());
    m_exportState->setText("DEMO · "+Reason(preview.reason)+QStringLiteral("\n%1 · %2 · %3 / %4 / %5\n%6: %7 · SHA-256: %8").arg(options.edition,options.namespaceUri)
        .arg(options.structure).arg(options.dataSets).arg(options.reports).arg(T("样例节点数")).arg(preview.nodes).arg(QString::fromLatin1(preview.sha256)));
    m_preview->setPlainText(preview.allowed ? QString::fromUtf8(preview.bytes) : QString::fromUtf8(ModelReadService::Report(result)));
}
void ModelReadView::Refresh() {
    const auto session=Viewed();const auto current=m_service->Current();const bool active=m_service->Active();
    m_start->setEnabled(!active);m_retry->setEnabled(!active&&!current->id.isNull());
    m_pause->setEnabled(current->state==ModelReadState::Reading);m_resume->setEnabled(current->state==ModelReadState::Paused);
    m_cancel->setEnabled(active&&current->state!=ModelReadState::Completed&&current->state!=ModelReadState::Cancelling);
    for(auto* widget:QList<QWidget*>{m_profiles,m_name,m_host,m_port,m_timeout,m_scenario,m_comparison})widget->setEnabled(!active);
    m_status->setText("DEMO · "+ModelReadService::StateKey(session->state)+" · "+Reason(session->reason)
        +(session->startedUtc.isValid() ? '\n'+DisplayDateTime(session->startedUtc)+" · "+session->id.toString(QUuid::WithoutBraces) : QString()));
    if(m_rendered==session) {
        RefreshConnection();
        return;
    }
    m_rendered=session;
    const QSignalBlocker stepsBlock(m_steps);
    int done=0;
    for(int i=0;i<7;++i) {
        const ModelReadStep step=i<session->steps.size()?session->steps[i]:ModelReadStep{};
        Cell(m_steps,i,0,step.key);Cell(m_steps,i,1,step.state);Cell(m_steps,i,2,step.state=="done" ? QString::number(step.elapsedMs)+" ms" : "—");Cell(m_steps,i,3,"DEMO · "+Reason(step.reason));
        if(step.state=="done")++done;
    }
    m_progress->setValue(done);m_progress->setFormat("DEMO · %v / %m");
    const QSignalBlocker catalogueBlock(m_catalogue),diffBlock(m_differences),navigationBlock(m_navigation);
    const auto selectedNode=m_catalogue->currentItem()?m_catalogue->currentItem()->text(0):QString();
    m_catalogue->clear();QHash<QString,QTreeWidgetItem*> parents;
    for(const auto& node:session->nodes) {
        auto* item=parents.contains(node.parent)?new QTreeWidgetItem(parents[node.parent]):new QTreeWidgetItem(m_catalogue);
        item->setText(0,node.key);item->setText(1,node.kind);item->setText(2,"DEMO · "+node.value);
        for(int c=0;c<3;++c)item->setData(c,SclTableInteraction::FullValueRole,item->text(c));
        parents[node.key]=item;if(node.key==selectedNode)m_catalogue->setCurrentItem(item);
    }
    m_catalogue->expandAll();m_catalogue->setColumnWidth(0,260);m_catalogue->setColumnWidth(1,120);
    m_differences->setRowCount(session->differences.size());
    m_differences->setVisible(!session->differences.isEmpty());m_diffEmpty->setVisible(session->differences.isEmpty());
    for(int i=0;i<session->differences.size();++i){const auto& d=session->differences[i];Cell(m_differences,i,0,d.key);Cell(m_differences,i,1,d.kind);Cell(m_differences,i,2,d.before);Cell(m_differences,i,3,d.after);}
    m_navigation->clear();auto* profileItem=new QListWidgetItem(T("档案与新建读取"),m_navigation);profileItem->setData(Qt::UserRole,QUuid{});
    QVector<QListWidgetItem*> online;
    if (m_connectionPage) {
        for (int tab = 0; tab < m_onlineTabs->count(); ++tab) {
            auto* item = new QListWidgetItem(tab == 0 ? T("实验网只读 · 已知地址") : m_onlineTabs->tabText(tab), m_navigation);
            item->setData(Qt::UserRole + 1, tab + 1);
            online.append(item);
        }
    }
    for(const auto& history:m_service->History()) {
        auto* item=new QListWidgetItem("DEMO · "+history->profile.name+'\n'+ModelReadService::StateKey(history->state),m_navigation);
        item->setData(Qt::UserRole,history->id);item->setToolTip(history->id.toString());
        if(history->id==m_viewedHistory)m_navigation->setCurrentItem(item);
    }
    if (!online.isEmpty() && ShowingConnection())
        m_navigation->setCurrentItem(online[m_onlineTabs->currentIndex()]);
    bool inspected=false;
    for(const auto& step:session->steps)if(m_inspection=="step:"+step.key){Inspect(step.key,step.state+" / "+QString::number(step.elapsedMs)+" ms",Reason(step.reason));inspected=true;}
    for(const auto& node:session->nodes)if(m_inspection=="node:"+node.key){Inspect(node.key,node.kind+'\n'+node.value,T("来自冻结合成目录，未连接输入设备。"));inspected=true;}
    for(const auto& diff:session->differences)if(m_inspection=="diff:"+diff.key){Inspect(diff.key,diff.kind+'\n'+diff.before+" → "+diff.after,T("合成差异；没有执行本地文件匹配。"));inspected=true;}
    if(!inspected)Inspect(T("DEMO · 会话"),session->profile.name+'\n'+ModelReadService::StateKey(session->state),Reason(session->reason));RefreshPreview();
    m_scope->setText(T("仅本地演示会话；不适用于真实设备。"));
    RefreshConnection();
}
void ModelReadView::Inspect(const QString& identity,const QString& properties,const QString& evidence) {
    const auto s=Viewed();m_identity->setText("DEMO · "+identity);m_properties->setPlainText(properties);
    m_evidence->setPlainText("DEMO · "+evidence+'\n'+s->id.toString(QUuid::WithoutBraces)+'\n'+T("所有节点、差异与失败原因来自演示脚本，不代表设备响应。"));
    m_source->setPlainText(T("未取得设备原文。导出预览只展示冻结自建样例，不提供假原文行号。"));
    m_units->setPlainText(T("不适用：本期读取演示不交付信号单位证据。"));
}
void ModelReadView::Retranslate() {
    m_scope->setText(T("仅本地演示会话；不适用于真实设备。"));
    for(auto* widget:findChildren<QWidget*>()) {
        const auto source=widget->property("ModelReadText").toByteArray();if(source.isEmpty())continue;
        if(auto* label=qobject_cast<QLabel*>(widget))label->setText(T(source.constData()));
        if(auto* button=qobject_cast<QAbstractButton*>(widget))button->setText(T(source.constData()));
    }
    const QSignalBlocker block(m_scenario);const int scenario=qMax(0,m_scenario->currentIndex());m_scenario->clear();
    for(const auto* title:{"成功","拒绝","超时","部分结果","差异"})m_scenario->addItem(T(title));m_scenario->setCurrentIndex(scenario);
    m_steps->setHorizontalHeaderLabels({T("步骤"),T("状态"),T("阶段耗时"),T("来源与原因")});
    m_catalogue->setHeaderLabels({T("合成引用"),T("类型"),T("值与来源")});
    m_differences->setHorizontalHeaderLabels({T("合成引用"),T("差异类型"),T("比较前（合成）"),T("比较后（合成）")});
    if (m_connectionPage) {
        m_interfaces->setItemText(0, T("选择实验网卡"));
        m_onlineTabs->setTabText(0, T("已知地址"));
        m_onlineTabs->setTabText(1, T("在线读取结果"));
        m_onlineTabs->setTabText(2, T("装置发现"));
        m_onlineTabs->setTabText(3, T("SCL 对照"));
    }
    m_rendered.reset();Refresh();
}
void ModelReadView::changeEvent(QEvent* event){QWidget::changeEvent(event);if(event->type()==QEvent::LanguageChange){Retranslate();emit ContextChanged();}}
void ModelReadView::showEvent(QShowEvent* event){QWidget::showEvent(event);Refresh();}
}
