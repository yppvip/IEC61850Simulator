#include <QDir>
#include "AppSettings.hpp"
#include "SimulationView.hpp"
#include "TypedValueEditor.hpp"
#include "SclInspector.hpp"
#include "SclTableInteraction.hpp"
#include "iedsim/IedSimWorkbench.hpp"
#include <QCheckBox>
#include <QApplication>
#include <QMenu>
#include <QComboBox>
#include <QEvent>
#include <QFile>
#include <QFileDialog>
#include <QFormLayout>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTabWidget>
#include <QTableWidget>
#include <QTextBrowser>
#include <QVBoxLayout>
#include <QtConcurrentRun>
namespace iec61850sim {
namespace {
class SimulationModeStack final : public QStackedWidget {
public:
    using QStackedWidget::QStackedWidget;
    QSize minimumSizeHint() const override { return {0,0}; }
    QSize sizeHint() const override { return currentWidget()?currentWidget()->sizeHint():QSize(0,0); }
};
QLabel* Note(const char* text) {
    auto* label=new QLabel(SimulationText(text));label->setProperty("SimulationText",text);label->setWordWrap(true);label->setTextFormat(Qt::PlainText);label->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);return label;
}
QPushButton* Button(const char* name,const char* text){auto* b=new QPushButton(SimulationText(text));b->setProperty("SimulationText",text);b->setObjectName(name);b->setMinimumHeight(28);return b;}
QWidget* Scroll(QWidget* page){auto* scroll=new QScrollArea;scroll->setWidgetResizable(true);scroll->setFrameShape(QFrame::NoFrame);scroll->setMinimumSize(0,0);scroll->setWidget(page);return scroll;}
void Configure(QTableWidget* table,const char* name){table->setObjectName(name);table->setEditTriggers(QAbstractItemView::NoEditTriggers);table->setTextElideMode(Qt::ElideNone);table->setWordWrap(true);table->setSelectionMode(QAbstractItemView::SingleSelection);table->setMinimumSize(0,120);table->horizontalHeader()->setStretchLastSection(true);auto* i=new SclTableInteraction(table);i->SetModel(table->model());i->SetEnabled(true);}
void Cell(QTableWidget* table,int row,int col,const QString& value){auto* item=new QTableWidgetItem(value);item->setData(SclTableInteraction::FullValueRole,value);table->setItem(row,col,item);}
QLabel* FormLabel(const char* text){auto* label=Note(text);label->setSizePolicy(QSizePolicy::Preferred,QSizePolicy::Preferred);label->setMinimumWidth(140);label->setMaximumWidth(240);return label;}
QCheckBox* Check(const char* name,const char* text){auto* c=new QCheckBox(SimulationText(text));c->setProperty("SimulationText",text);c->setObjectName(name);c->setMinimumHeight(28);return c;}
QSpinBox* Spin(const QString& name,int minimum,int maximum){auto* s=new QSpinBox;s->setObjectName(name);s->setRange(minimum,maximum);s->setMinimumHeight(28);return s;}
}
SimulationView::SimulationView(SimulationService* service,QWidget* parent):QWidget(parent),m_service(service) {
    setObjectName("SimulationView");
    auto* modeLayout=new QVBoxLayout(this);modeLayout->setContentsMargins(0,0,0,0);modeLayout->setSpacing(2);
    m_mode=new QComboBox;m_mode->setObjectName("SimulationMode");m_mode->setMinimumHeight(28);
    m_mode->addItem("DEMO");m_mode->addItem(SimulationText("MMS 实验工作台"));modeLayout->addWidget(m_mode);
    m_modePages=new SimulationModeStack;m_modePages->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Ignored);modeLayout->addWidget(m_modePages,1);
    auto* demo=new QWidget;m_modePages->addWidget(demo);
    auto* outer=new QVBoxLayout(demo);outer->setContentsMargins(8,6,8,6);
    outer->addWidget(Note("DEMO · SIM · 仅本地内存仿真；没有协议服务、socket 或以太帧发布。"));
    auto* lifecycle=new QHBoxLayout;outer->addLayout(lifecycle);
    auto* create=Button("SimCreate","新建演示");auto* copy=Button("SimCopy","复制");auto* start=Button("SimStart","启动");auto* stop=Button("SimStop","停止");auto* restart=Button("SimRestart","重启");auto* remove=Button("SimRemove","删除停止实例");
    for(auto* b:{create,copy,start,stop,restart,remove})lifecycle->addWidget(b);
    m_status=Note("尚无实例");m_status->setObjectName("SimStatus");outer->addWidget(m_status);
    m_feedback=Note("");m_feedback->setObjectName("SimFeedback");outer->addWidget(m_feedback);
    m_bindingNotice=Note("尚无绑定");m_bindingNotice->setObjectName("SimBindings");outer->addWidget(m_bindingNotice);
    connect(create,&QPushButton::clicked,this,[this]{CreateDemo();});
    connect(copy,&QPushButton::clicked,this,[this]{const auto id=m_service->Duplicate(m_selected);if(!id.isNull())Select(id);else SetFeedback("复制失败：无选择或已达到 8 个实例。");});
    connect(start,&QPushButton::clicked,this,[this]{m_service->Start(m_selected);});
    connect(stop,&QPushButton::clicked,this,[this]{const auto s=m_service->Find(m_selected);if(ConfirmBindings(s))m_service->Stop(m_selected,s->bindingCount);});
    connect(restart,&QPushButton::clicked,this,[this]{const auto s=m_service->Find(m_selected);if(ConfirmBindings(s))m_service->Restart(m_selected,s->bindingCount);});
    connect(remove,&QPushButton::clicked,this,[this]{const auto s=m_service->Find(m_selected);if(ConfirmBindings(s)&&m_service->Remove(m_selected,s->bindingCount)){m_selected=QUuid{};m_field.clear();Refresh();}});
    m_pages=new QTabWidget;m_pages->setObjectName("SimulationPages");m_pages->setMinimumSize(0,0);outer->addWidget(m_pages,1);
    auto* dataPage=new QWidget;auto* dataLayout=new QVBoxLayout(dataPage);dataLayout->setSizeConstraint(QLayout::SetMinimumSize);
    auto* seedRow=new QHBoxLayout;m_ieds=new QComboBox;m_ieds->setObjectName("SimIedSource");m_ieds->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);m_createScl=Button("SimCreateScl","从指定 SCL IED 建演示壳");seedRow->addWidget(m_ieds,1);seedRow->addWidget(m_createScl);dataLayout->addLayout(seedRow);
    dataLayout->addWidget(Note("文件只提供已交付的对象描述；未取得叶类型和运行值的项只读、未初始化。"));
    connect(m_createScl,&QPushButton::clicked,this,&SimulationView::CreateFromScl);
    m_createScl->setEnabled(false);m_createScl->setToolTip(SimulationText("请先打开有效 SCL，再显式选择 IED；来源变化时暂停导入。"));
    m_filter=new QLineEdit;m_filter->setObjectName("SimFilter");m_filter->setPlaceholderText(SimulationText("引用 / 描述 / 类型筛选"));dataLayout->addWidget(m_filter);
    m_data=new QTableWidget(0,11);Configure(m_data,"SimData");dataLayout->addWidget(m_data,1);
    m_data->setColumnWidth(2,140);m_data->setColumnWidth(0,260);m_data->setColumnWidth(1,240);m_data->setColumnWidth(3,180);m_data->setColumnWidth(5,220);
    auto* pagination=new QHBoxLayout;auto* previous=Button("SimPrevious","上一页");auto* next=Button("SimNext","下一页");m_pageInfo=Note("");pagination->addWidget(previous);pagination->addWidget(m_pageInfo,1);pagination->addWidget(next);dataLayout->addLayout(pagination);
    connect(previous,&QPushButton::clicked,this,[this]{if(m_page>0)--m_page;ClearField();RefreshData();});connect(next,&QPushButton::clicked,this,[this]{++m_page;ClearField();RefreshData();});
    connect(m_filter,&QLineEdit::textChanged,this,[this]{m_page=0;ClearField();RefreshData();});
    connect(m_data,&QTableWidget::currentCellChanged,this,[this](int row,int,int,int){if(row>=0&&m_data->item(row,0))SelectField(m_data->item(row,0)->text());});
    auto* batchPanel=new QWidget;auto* batchLayout=new QVBoxLayout(batchPanel);batchLayout->setContentsMargins(0,0,0,0);
    batchLayout->addWidget(Note("批量格式：每行 key=value，最多 200 行；先预览，再明确提交，逐行返回成功或失败。"));
    m_batchText=new QPlainTextEdit;m_batchText->setObjectName("SimBatchText");m_batchText->setMinimumHeight(80);m_batchText->setMaximumHeight(100);batchLayout->addWidget(m_batchText);
    auto* batchFlags=new QHBoxLayout;m_batchSoft=Check("SimBatchSoft","确认软阈值");m_batchPrecision=Check("SimBatchPrecision","确认预览精度");m_batchOverride=Check("SimBatchOverride","本批手动替换强制值");for(auto* flag:{m_batchSoft,m_batchPrecision,m_batchOverride})batchFlags->addWidget(flag);batchLayout->addLayout(batchFlags);
    auto* batchButtons=new QHBoxLayout;auto* preview=Button("SimBatchPreview","预览批量");m_batchApply=Button("SimBatchApply","提交已预览批量");m_batchApply->setEnabled(false);batchButtons->addWidget(preview);batchButtons->addWidget(m_batchApply);batchLayout->addLayout(batchButtons);
    m_batchResults=new QTableWidget(0,4);Configure(m_batchResults,"SimBatchResults");m_batchResults->setMaximumHeight(160);batchLayout->addWidget(m_batchResults);
    connect(m_batchText,&QPlainTextEdit::textChanged,this,[this]{m_batchCommands.clear();m_batchApply->setEnabled(false);m_batchSoft->setChecked(false);m_batchPrecision->setChecked(false);m_batchOverride->setChecked(false);});
    connect(preview,&QPushButton::clicked,this,&SimulationView::PreviewBatch);connect(m_batchApply,&QPushButton::clicked,this,&SimulationView::ApplyBatch);
    auto* batchToggle=Check("SimShowBatch","展开批量编辑");dataLayout->addWidget(batchToggle);dataLayout->addWidget(batchPanel);batchPanel->hide();connect(batchToggle,&QCheckBox::toggled,batchPanel,&QWidget::setVisible);
    auto* dataScroll=Scroll(dataPage);dataScroll->setObjectName("SimDataScroll");m_pages->addTab(dataScroll,{});m_pages->addTab(StreamPage(false),{});m_pages->addTab(StreamPage(true),{});

    auto* sources=new QWidget;auto* sourceLayout=new QVBoxLayout(sources);
    m_source=new QComboBox;m_source->setObjectName("SimValueSource");sourceLayout->addWidget(m_source);
    sourceLayout->addWidget(Note("扫描与回放只改本地演示值；强制锁阻止它们覆盖。回放为有界 DEMO JSON，不执行脚本或保护逻辑。"));
    connect(m_source,&QComboBox::activated,this,[this](int index){if(!m_service->SetSource(m_selected,SimulationValueSource(index)))SetFeedback("值源未应用：请先选择实例或载入有效回放。");});
    m_replay=new QPlainTextEdit;m_replay->setObjectName("SimReplayText");m_replay->setMinimumHeight(120);m_replay->setPlainText("{\"schemaVersion\":1,\"source\":\"DEMO\",\"points\":[{\"offsetMs\":0,\"key\":\"DEMO_BOOL\",\"value\":\"false\"},{\"offsetMs\":500,\"key\":\"DEMO_COUNTER\",\"value\":\"10\"}]}");sourceLayout->addWidget(m_replay);
    auto* load=Button("SimReplayLoad","验证并载入回放");auto* browse=Button("SimReplayBrowse","打开 DEMO 回放 JSON");sourceLayout->addWidget(load,0,Qt::AlignLeft);sourceLayout->addWidget(browse,0,Qt::AlignLeft);
    connect(load,&QPushButton::clicked,this,[this]{QString error;const bool ok=m_service->LoadReplay(m_selected,m_replay->toPlainText().toUtf8(),&error);SetFeedback(ok?QString("已载入；请显式选择回放值源。"):error);});
    connect(browse,&QPushButton::clicked,this,[this]{const auto path=QFileDialog::getOpenFileName(this,SimulationText("打开 DEMO 回放 JSON"),{},"JSON (*.json)");if(path.isEmpty())return;QFile f(path);if(!f.open(QIODevice::ReadOnly)||f.size()>65536){SetFeedback("回放文件不可读或超过 64KiB。");return;}m_replay->setPlainText(QString::fromUtf8(f.readAll()));});
    m_conflict=Check("SimPortConflict","下次启动注入模拟端口冲突（不实际 bind）");sourceLayout->addWidget(m_conflict);
    connect(m_conflict,&QCheckBox::toggled,this,[this](bool on){if(!m_service->SetFaultScenario(m_selected,on))Refresh();});
    m_acceptClient=Check("SimAcceptClient","允许本地模拟客户端请求（默认拒绝）");sourceLayout->addWidget(m_acceptClient);
    connect(m_acceptClient,&QCheckBox::toggled,this,[this](bool on){m_service->SetClientWrites(m_selected,on);});
    m_clientField=new QComboBox;m_clientField->setObjectName("SimClientField");auto* clientValue=new QLineEdit;clientValue->setObjectName("SimClientValue");clientValue->setMaxLength(2048);auto* send=Button("SimClientSend","提交模拟客户端请求");sourceLayout->addWidget(m_clientField);sourceLayout->addWidget(clientValue);sourceLayout->addWidget(send,0,Qt::AlignLeft);
    sourceLayout->addWidget(Note("模拟请求不绕过类型、软阈值、精度与强制锁；不表示真实 MMS 客户端。"));sourceLayout->addStretch();
    connect(send,&QPushButton::clicked,this,[this,clientValue]{const auto s=m_service->Find(m_selected);if(!s)return;for(const auto& field:s->seed.fields)if(field.key==m_clientField->currentText()){SimulationCommit c{field.key,clientValue->text(),field.revision};const auto r=m_service->Commit(m_selected,c,true);SetFeedback(r.reason);break;}});
    m_pages->addTab(Scroll(sources),{});
    auto* logs=new QWidget;auto* logLayout=new QVBoxLayout(logs);m_logFilter=new QLineEdit;m_logFilter->setObjectName("SimLogFilter");logLayout->addWidget(m_logFilter);
    m_log=new QTableWidget(0,5);Configure(m_log,"SimLog");m_log->setColumnWidth(0,210);m_log->setColumnWidth(2,240);logLayout->addWidget(m_log,1);m_logInfo=Note("");logLayout->addWidget(m_logInfo);
    auto* logButtons=new QHBoxLayout;auto* logPrevious=Button("SimLogPrevious","上一页");auto* logNext=Button("SimLogNext","下一页");auto* exportLog=Button("SimExportLog","导出演示日志");for(auto* b:{logPrevious,logNext,exportLog})logButtons->addWidget(b);logLayout->addLayout(logButtons);
    connect(m_logFilter,&QLineEdit::textChanged,this,[this]{m_logPage=0;RefreshLog();});connect(logPrevious,&QPushButton::clicked,this,[this]{if(m_logPage>0)--m_logPage;RefreshLog();});connect(logNext,&QPushButton::clicked,this,[this]{++m_logPage;RefreshLog();});
    connect(exportLog,&QPushButton::clicked,this,[this]{const auto bytes=m_service->ExportEvents(m_selected,m_logFilter->text());const auto path=QFileDialog::getSaveFileName(this,SimulationText("导出演示日志"),QDir(UiOption("storage.exportDirectory").toString()).filePath("DEMO.Simulation.json"),"JSON (*.json)",nullptr,QFileDialog::DontConfirmOverwrite);if(path.isEmpty())return;QFile f(path);if(!f.open(QIODevice::WriteOnly|QIODevice::NewOnly)){SetFeedback(f.errorString());return;}if(f.write(bytes)!=bytes.size()||!f.flush()){f.close();f.remove();SetFeedback("导出失败，原文件未覆盖。");return;}SetFeedback("已导出 DEMO 日志：",path);});
    m_pages->addTab(logs,{});connect(m_pages,&QTabWidget::currentChanged,this,[this]{Refresh();});

    m_navigation=new QListWidget;m_navigation->setObjectName("SimInstances");m_navigation->setWordWrap(true);m_navigation->setTextElideMode(Qt::ElideNone);m_navigation->setMinimumSize(0,0);
    connect(m_navigation,&QListWidget::currentItemChanged,this,[this](QListWidgetItem* item){if(item)Select(item->data(Qt::UserRole).toUuid());});
    m_inspectorPane=new QWidget;auto* inspectorLayout=new QVBoxLayout(m_inspectorPane);inspectorLayout->setContentsMargins(4,4,4,4);inspectorLayout->addWidget(Note("DEMO · SIM · 所选实例与字段"));
    auto* inspector=new SclInspector;inspector->setObjectName("SimInspector");inspectorLayout->addWidget(inspector,1);
    auto* editPage=new QWidget;auto* editLayout=new QVBoxLayout(editPage);m_editor=new TypedValueEditor;editLayout->addWidget(m_editor);
    auto* force=Button("SimForce","强制锁 / 解除");auto* reload=Button("SimReloadField","重载当前值并丢弃草稿");editLayout->addWidget(force);editLayout->addWidget(reload);editLayout->addStretch();inspector->ShowContent(InspectorPage::Properties,Scroll(editPage));
    connect(force,&QPushButton::clicked,this,[this]{const auto s=m_service->Find(m_selected);if(!s)return;for(const auto& f:s->seed.fields)if(f.key==m_field){m_service->SetForce(m_selected,m_field,!f.forced);SelectField(m_field);break;}});
    connect(reload,&QPushButton::clicked,this,[this]{SelectField(m_field);});
    connect(m_editor,&TypedValueEditor::Submit,this,[this](const SimulationCommit& c){const auto r=m_service->Commit(m_selected,c);SetFeedback(r.reason,r.actual);if(r.applied)SelectField(c.key);});
    m_evidence=Note("尚无选择");m_evidence->setProperty("SimulationText",QVariant());m_evidence->setTextInteractionFlags(Qt::TextSelectableByMouse);inspector->ShowContent(InspectorPage::Evidence,Scroll(m_evidence));
    auto* sourceNote=Note("运行演示值没有设备原文；SCL 演示壳只保留来源指纹与对象描述，不伪造原文行号。");inspector->ShowContent(InspectorPage::Source,Scroll(sourceNote));
    m_units=Note("单位未取得或不适用；不根据相邻字段猜测或自动换算。");m_units->setProperty("SimulationText",QVariant());inspector->ShowContent(InspectorPage::Units,Scroll(m_units));inspector->SetPage(InspectorPage::Properties);
    connect(m_service,&SimulationService::Changed,this,[this]{emit ContextChanged();if(isVisible())Refresh();});
    connect(&m_import,&QFutureWatcher<SimulationSeed>::finished,this,[this]{
        const auto seed=m_import.result();m_createScl->setEnabled(bool(m_scl)&&!m_sourceChanged);
        if(m_importGeneration!=m_contextGeneration||!isVisible()||seed.ied.isEmpty())return;
        const auto id=m_service->Create(seed.ied+" DEMO",seed);if(!id.isNull())Select(id);
        else SetFeedback("创建失败：达到实例上限或种子无效。");
    });
    m_navigationPages=new SimulationModeStack;m_navigationPages->setMinimumSize(0,0);m_navigationPages->addWidget(m_navigation);
    m_inspectorPages=new SimulationModeStack;m_inspectorPages->setMinimumSize(0,0);m_inspectorPages->addWidget(m_inspectorPane);
    connect(m_mode,&QComboBox::currentIndexChanged,this,[this](int index){
        if(index==1&&!m_experiment){
            m_experiment=new IedSimWorkbench;
            m_experiment->ObserveFavorites(m_observation);
            m_modePages->addWidget(m_experiment);m_navigationPages->addWidget(m_experiment->Navigation());m_inspectorPages->addWidget(m_experiment->Inspector());
            connect(m_experiment,&IedSimWorkbench::ContextChanged,this,&SimulationView::ContextChanged);
            connect(m_experiment,&IedSimWorkbench::RequestInspector,this,&SimulationView::RequestInspector);
        }
        m_modePages->setCurrentIndex(index);m_navigationPages->setCurrentIndex(index);m_inspectorPages->setCurrentIndex(index);
        emit ContextChanged();
        if(index==0)Refresh();
    });
    Retranslate();Refresh();
}
SimulationView::~SimulationView(){if(m_experiment)m_experiment->Shutdown();if(m_cancelImport)m_cancelImport->store(true);m_import.waitForFinished();}
QWidget* SimulationView::NavigationContent() const {return m_navigationPages;}
QWidget* SimulationView::Inspector() const {return m_inspectorPages;}
void SimulationView::ShutdownExperiment(){if(m_experiment)m_experiment->Shutdown();}
bool SimulationView::ExperimentSelected() const {return m_experiment&&m_mode->currentIndex()==1;}
void SimulationView::FocusSearch(){if(ExperimentSelected())m_experiment->FocusSearch();else{m_pages->setCurrentIndex(0);m_filter->setFocus();m_filter->selectAll();}}
QWidget* SimulationView::StreamPage(bool sv) {
    const int index=sv?1:0;auto& ui=m_streams[index];auto* page=new QWidget;auto* layout=new QVBoxLayout(page);auto* form=new QFormLayout;form->setRowWrapPolicy(QFormLayout::WrapLongRows);layout->addLayout(form);
    const auto prefix=sv?QString("SimSv"):QString("SimGoose");
    const auto line=[&](const char* suffix){auto* l=new QLineEdit;l->setObjectName(prefix+suffix);l->setMaxLength(128);l->setMinimumHeight(28);return l;};
    ui.controlBlock=line("ControlBlock");ui.identifier=line("Identifier");ui.mac=line("Mac");ui.dataSet=line("DataSet");ui.appId=Spin(prefix+"AppId",0,65535);ui.vlan=Spin(prefix+"Vlan",0,4094);ui.priority=Spin(prefix+"Priority",0,7);ui.period=Spin(prefix+"Period",1,10000);ui.rate=Spin(prefix+"Rate",1,100000);ui.channels=Spin(prefix+"Channels",1,256);
    ui.quality=new QComboBox;ui.quality->setObjectName(prefix+"Quality");ui.quality->addItems({"good","questionable","invalid","reserved"});
    form->addRow(FormLabel(sv?"原始 smvID":"原始 appID"),ui.identifier);form->addRow(FormLabel("数值 APPID"),ui.appId);form->addRow(FormLabel("多播 MAC"),ui.mac);form->addRow(FormLabel("VLAN ID"),ui.vlan);form->addRow(FormLabel("VLAN 优先级"),ui.priority);form->addRow(FormLabel("演示控制块"),ui.controlBlock);form->addRow(FormLabel("演示 DataSet"),ui.dataSet);
    if(sv){form->addRow(FormLabel("采样率配置（不实际采样）"),ui.rate);form->addRow(FormLabel("通道数"),ui.channels);form->addRow(FormLabel("演示质量"),ui.quality);ui.period->setParent(page);ui.period->hide();}else {form->addRow(FormLabel("周期 ms（不实际定时发布）"),ui.period);ui.rate->setParent(page);ui.channels->setParent(page);ui.quality->setParent(page);ui.rate->hide();ui.channels->hide();ui.quality->hide();}
    ui.enabled=Check(qPrintable(prefix+"Enabled"),"启用本地模拟计数");layout->addWidget(ui.enabled);auto* apply=Button(qPrintable(prefix+"Apply"),"应用演示配置");layout->addWidget(apply,0,Qt::AlignLeft);connect(apply,&QPushButton::clicked,this,[this,sv]{ApplyStream(sv);});
    ui.counter=Note("");ui.counter->setObjectName(prefix+"Counter");layout->addWidget(ui.counter);layout->addWidget(Note("计数来自本地 250ms 演示节拍；不是以太帧、实际采样率或协议发布结果。"));layout->addStretch();return Scroll(page);
}
void SimulationView::LoadStreamForms() {
    const auto s=m_service->Find(m_selected);if(!s)return;
    for(int i=0;i<2;++i){auto& u=m_streams[i];const auto& c=i?s->sv:s->goose;u.controlBlock->setText(c.controlBlock);u.identifier->setText(c.identifier);u.mac->setText(c.mac);u.dataSet->setText(c.dataSet);u.appId->setValue(c.appId);u.vlan->setValue(c.vlan);u.priority->setValue(c.priority);u.period->setValue(c.periodMs);u.rate->setValue(c.sampleRate);u.channels->setValue(c.channels);u.quality->setCurrentText(c.quality);u.enabled->setChecked(c.enabled);}
}
void SimulationView::ApplyStream(bool sv) {
    const auto& u=m_streams[sv?1:0];SimulationStreamConfig c;c.controlBlock=u.controlBlock->text();c.identifier=u.identifier->text();c.mac=u.mac->text();c.dataSet=u.dataSet->text();c.appId=u.appId->value();c.vlan=u.vlan->value();c.priority=u.priority->value();c.periodMs=u.period->value();c.sampleRate=u.rate->value();c.channels=u.channels->value();c.quality=u.quality->currentText();c.enabled=u.enabled->isChecked();QString error;
    SetFeedback(m_service->ConfigureStream(m_selected,sv,c,&error)?QString("已应用 DEMO 配置；未发布协议帧。"):error);
}
bool SimulationView::ConfirmBindings(const SimulationSnapshot& s) {
    return s&&(s->bindingCount==0||QMessageBox::question(this,SimulationText("影响演示窗口"),SimulationText("此操作影响已绑定的演示窗口，停止后保留旧值并标停止/过期。数量：")+QString::number(s->bindingCount),QMessageBox::Yes|QMessageBox::No,QMessageBox::No)==QMessageBox::Yes);
}
void SimulationView::CreateDemo(const QString& name){m_mode->setCurrentIndex(0);const auto id=m_service->Create(name.isEmpty()?"DEMO IED "+QString::number(m_service->Instances().size()+1):name,SimulationService::DemoSeed());if(!id.isNull())Select(id);else SetFeedback("创建失败：达到实例上限或种子无效。");}
void SimulationView::Select(const QUuid& id) {
    if(id!=m_selected){m_feedbackKey.clear();m_feedbackDetail.clear();m_feedback->clear();m_selected=id;m_field.clear();m_page=0;m_logPage=0;m_batchCommands.clear();m_batchApply->setEnabled(false);m_batchText->clear();m_batchResults->setRowCount(0);ClearField();LoadStreamForms();
        const QSignalBlocker block(m_clientField);m_clientField->clear();if(const auto s=m_service->Find(id))for(const auto& f:s->seed.fields)m_clientField->addItem(f.key);
    }Refresh();emit ContextChanged();
}
void SimulationView::ClearField() {
    const QSignalBlocker block(m_data);m_data->setRowCount(0);m_data->setCurrentCell(-1,-1);m_data->clearSelection();m_data->verticalScrollBar()->setValue(0);m_data->horizontalScrollBar()->setValue(0);
    m_field.clear();m_editor->SetField({});m_evidence->setText(SimulationText("尚无选择"));m_units->setText(SimulationText("单位未取得或不适用；不根据相邻字段猜测或自动换算。"));
}
void SimulationView::SelectField(const QString& key) {
    const auto s=m_service->Find(m_selected);if(!s)return;
    for(const auto& field:s->seed.fields)if(field.key==key){m_field=key;m_editor->SetField(field);
        m_evidence->setText("DEMO · SIM\n"+s->id.toString()+'\n'+s->seed.source+'\n'+s->seed.fingerprint+'\n'+s->seed.limitation+'\n'+field.description+'\n'+field.spec.bType);
        m_units->setText(field.unit.isEmpty()?SimulationText("单位未取得或不适用；不根据相邻字段猜测或自动换算。"):"DEMO · "+field.unit);return;}
}
QString SimulationView::Context() const {if(m_experiment&&m_mode->currentIndex()==1)return m_experiment->Context();const auto s=m_service->Find(m_selected);return s?"DEMO · SIM · "+s->name+" · "+SimulationService::StateKey(s->state)+" · "+s->id.toString():SimulationText("DEMO · SIM · 尚无实例");}
void SimulationView::Refresh() {
    // Keep context-menu hit rows stable while the local source continues running.
    if(qobject_cast<QMenu*>(QApplication::activePopupWidget())) {
        if(!m_popupRefreshPending){m_popupRefreshPending=true;QTimer::singleShot(50,this,[this]{m_popupRefreshPending=false;if(isVisible())Refresh();});}
        return;
    }
    const auto s=m_service->Find(m_selected);const QSignalBlocker navBlock(m_navigation);m_navigation->clear();
    for(const auto& item:m_service->Instances()){auto* row=new QListWidgetItem(item->name+" · DEMO · "+SimulationService::StateKey(item->state),m_navigation);row->setData(Qt::UserRole,item->id);row->setToolTip(item->id.toString());if(item->id==m_selected)m_navigation->setCurrentItem(row);}
    m_status->setText(Context());m_bindingNotice->setText(SimulationText("已绑定演示窗口数：")+QString::number(s?s->bindingCount:0)+'\n'+SimulationText("停止后保留值和原品质，另标停止/过期；观测台绑定由后续阶段接入。"));
    for(const auto* name:{"SimCopy","SimStart","SimStop","SimRestart","SimRemove"})findChild<QPushButton*>(name)->setEnabled(bool(s));
    if(s){const QSignalBlocker sourceBlock(m_source),conflictBlock(m_conflict),clientBlock(m_acceptClient);m_source->setCurrentIndex(int(s->valueSource));m_conflict->setChecked(s->portConflict);m_acceptClient->setChecked(s->acceptClientWrites);
        m_streams[0].counter->setText("DEMO · "+QString::number(s->gooseCount));m_streams[1].counter->setText("DEMO · "+QString::number(s->svCount));
    } else {m_editor->SetField({});m_field.clear();m_evidence->setText(SimulationText("尚无选择"));for(auto& stream:m_streams)stream.counter->setText(SimulationText("DEMO · 未选择实例"));}
    if(m_pages->currentIndex()==0)RefreshData();if(m_pages->currentIndex()==4)RefreshLog();
}
void SimulationView::RefreshData() {
    const auto s=m_service->Find(m_selected);QVector<SimulationField> rows;
    if(s)for(const auto& field:s->seed.fields)if(m_filter->text().isEmpty()||(field.key+' '+field.description+' '+field.spec.bType).contains(m_filter->text(),Qt::CaseInsensitive))rows.append(field);
    const int pages=qMax(1,int((rows.size()+49)/50));m_page=qBound(0,m_page,pages-1);const QSignalBlocker block(m_data);const int begin=m_page*50,end=qMin(begin+50,int(rows.size()));m_data->setRowCount(end-begin);
    for(int i=begin;i<end;++i){const auto& f=rows[i];const QStringList cells{f.key,f.description,f.spec.bType,f.initialized?f.value:SimulationText("未初始化"),f.quality,f.timestampUtc.isValid()?DisplayDateTime(f.timestampUtc):SimulationText("未取得"),f.unit,f.lastSource,f.forced?"FORCED":"—",QString::number(f.revision),s->state==SimulationState::Running?"DEMO running":"DEMO stopped / stale"};for(int c=0;c<cells.size();++c)Cell(m_data,i-begin,c,cells[c]);if(f.key==m_field)m_data->setCurrentCell(i-begin,0);}
    if(m_field.isEmpty()){m_data->setCurrentCell(-1,-1);m_data->clearSelection();}
    m_pageInfo->setText(QStringLiteral("DEMO · %1 / %2 · %3").arg(m_page+1).arg(pages).arg(rows.size()));
}
void SimulationView::PreviewBatch() {
    m_batchCommands.clear();m_batchInstance=m_selected;const auto s=m_service->Find(m_selected);if(!s)return;
    const auto lines=m_batchText->toPlainText().split('\n',Qt::SkipEmptyParts);if(lines.size()>200){SetFeedback("批量超过 200 行。");return;}
    m_batchResults->setRowCount(lines.size());int row=0;
    for(const auto& line:lines){const int separator=line.indexOf('=');SimulationCommit c;c.key=separator<0?line:line.left(separator).trimmed();c.draft=separator<0?QString():line.mid(separator+1);TypedValueValidation v;v.reason="instance-or-field-missing";bool forced=false;
        for(const auto& field:s->seed.fields)if(field.key==c.key){c.expectedRevision=field.revision;v=ValidateTypedValue(field.spec,c.draft);forced=field.forced;break;}
        m_batchCommands.append(c);Cell(m_batchResults,row,0,c.key);Cell(m_batchResults,row,1,c.draft);Cell(m_batchResults,row,2,v.normalized);Cell(m_batchResults,row++,3,v.valid?(v.softExceeded||v.precisionChanged||forced?"confirmation-required":"ready"):v.reason);
    }m_batchApply->setEnabled(!m_batchCommands.isEmpty());
}
void SimulationView::ApplyBatch() {
    if(m_batchCommands.isEmpty()||m_batchInstance!=m_selected)return;
    for(auto& c:m_batchCommands){c.confirmSoft=m_batchSoft->isChecked();c.confirmPrecision=m_batchPrecision->isChecked();c.overrideForced=m_batchOverride->isChecked();}
    const auto results=m_service->CommitBatch(m_selected,m_batchCommands);m_batchResults->setRowCount(results.size());int row=0;
    for(const auto& r:results){Cell(m_batchResults,row,0,r.key);Cell(m_batchResults,row,1,r.applied?"APPLIED":"REJECTED");Cell(m_batchResults,row,2,r.actual);Cell(m_batchResults,row++,3,r.reason);}m_batchCommands.clear();m_batchApply->setEnabled(false);
}
void SimulationView::RefreshLog(){const auto rows=m_service->Events(m_selected,m_logFilter->text(),m_logPage);const QSignalBlocker block(m_log);m_log->setRowCount(rows.size());for(int i=0;i<rows.size();++i){const auto& e=rows[i];const QStringList cells{DisplayDateTime(e.utc),"DEMO",e.action,e.key,e.detail};for(int c=0;c<cells.size();++c)Cell(m_log,i,c,cells[c]);}m_logInfo->setText(QStringLiteral("DEMO · page %1 · %2 · dropped %3 / capacity 5000").arg(m_logPage+1).arg(rows.size()).arg(m_service->DroppedEvents()));}
void SimulationView::SetSclContext(std::shared_ptr<const SclSnapshot> snapshot,bool changed) {
    if(m_scl==snapshot&&m_sourceChanged==changed)return;++m_contextGeneration;if(m_cancelImport)m_cancelImport->store(true);m_scl=std::move(snapshot);m_sourceChanged=changed;
    const QSignalBlocker block(m_ieds);m_ieds->clear();if(m_scl)for(const auto ied:m_scl->browse.ieds){if(m_ieds->count()>=200)break;m_ieds->addItem(m_scl->analysis.document->attribute(ied,"name"),ied);}
    m_ieds->setToolTip(SimulationText("本期最多列出 200 个已交付 IED；不对真实工程写入。"));m_createScl->setEnabled(bool(m_scl)&&!changed&&!m_import.isRunning());
}
void SimulationView::CreateFromScl() {
    if(!m_scl||m_sourceChanged||m_import.isRunning()||m_ieds->currentIndex()<0)return;
    m_cancelImport=std::make_shared<std::atomic_bool>(false);m_importGeneration=++m_contextGeneration;m_createScl->setEnabled(false);
    const auto snapshot=m_scl;const auto canceled=m_cancelImport;const auto ied=m_ieds->currentData().toInt();
    m_import.setFuture(QtConcurrent::run([snapshot,ied,canceled]{return BuildSclSimulationSeed(snapshot,ied,canceled);}));
}
void SimulationView::SetFeedback(const QString& key,const QString& detail) {
    m_feedbackKey=key;m_feedbackDetail=detail;const auto reason=SimulationReason(key);
    const auto translated=reason==key?SimulationText(key.toUtf8().constData()):reason;
    m_feedback->setText(key.isEmpty()?QString():"DEMO · "+translated+(detail.isEmpty()?QString():" · "+detail));
}
void SimulationView::Retranslate() {
    if(m_mode)m_mode->setItemText(1,SimulationText("MMS 实验工作台"));
    SetFeedback(m_feedbackKey,m_feedbackDetail);
    for(auto* widget:findChildren<QWidget*>()+m_inspectorPane->findChildren<QWidget*>()){const auto text=widget->property("SimulationText").toByteArray();if(text.isEmpty())continue;if(auto* label=qobject_cast<QLabel*>(widget))label->setText(SimulationText(text.constData()));if(auto* b=qobject_cast<QAbstractButton*>(widget))b->setText(SimulationText(text.constData()));}
    const char* titles[]={"数据模型","GOOSE 发布演示","SV 发布演示","值源与回放","运行日志"};for(int i=0;i<5;++i)m_pages->setTabText(i,SimulationText(titles[i]));
    const QSignalBlocker block(m_source);const auto source=m_source->currentIndex();m_source->clear();for(const auto* text:{"手动值源","定时扫描（DEMO）","合成回放（DEMO）"})m_source->addItem(SimulationText(text));m_source->setCurrentIndex(qMax(0,source));
    m_data->setHorizontalHeaderLabels({SimulationText("引用"),SimulationText("描述"),"bType",SimulationText("值"),SimulationText("品质"),SimulationText("UTC+08:00 时标"),SimulationText("单位"),SimulationText("值源"),"FORCED","revision",SimulationText("新鲜度")});
    m_filter->setPlaceholderText(SimulationText("引用 / 描述 / 类型筛选"));m_logFilter->setPlaceholderText(SimulationText("筛选演示日志"));
    QString unit; if(const auto s=m_service->Find(m_selected))for(const auto& field:s->seed.fields)if(field.key==m_field)unit=field.unit;
    m_units->setText(unit.isEmpty()?SimulationText("单位未取得或不适用；不根据相邻字段猜测或自动换算。"):"DEMO · "+unit);
    m_batchResults->setHorizontalHeaderLabels({"key","draft / result","actual","reason"});m_log->setHorizontalHeaderLabels({"UTC+08:00",SimulationText("来源"),SimulationText("动作"),"key",SimulationText("详情")});Refresh();
}
void SimulationView::showEvent(QShowEvent* e){QWidget::showEvent(e);Refresh();}
void SimulationView::hideEvent(QHideEvent* e){++m_contextGeneration;if(m_cancelImport)m_cancelImport->store(true);QWidget::hideEvent(e);}
void SimulationView::changeEvent(QEvent* e){QWidget::changeEvent(e);if(e->type()==QEvent::LanguageChange)Retranslate();}
}
