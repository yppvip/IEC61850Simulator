#include "UiText.hpp"
#include <QDir>
#include "AppSettings.hpp"
#include "MonitoringView.hpp"
#include "ObservationService.hpp"
#include "ObservationView.hpp"
#include "SclInspector.hpp"
#include "SclTableInteraction.hpp"
#include <QApplication>
#include <algorithm>
#include <QCheckBox>
#include <QComboBox>
#include <QEvent>
#include <QFile>
#include <QFileDialog>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QTabWidget>
#include <QTableWidget>
#include <QVBoxLayout>
namespace iec61850sim {
QString MonitoringText(const char* text){return UiTimeCaption(QCoreApplication::translate("iec61850sim::UiMonitoring",text));}
namespace {
QLabel* Label(const char* text){auto* l=new QLabel(MonitoringText(text));l->setProperty("MonitoringText",text);l->setWordWrap(true);l->setTextFormat(Qt::PlainText);l->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);return l;}
QPushButton* Button(const char* name,const char* text){auto* b=new QPushButton(MonitoringText(text));b->setProperty("MonitoringText",text);b->setObjectName(name);b->setMinimumHeight(28);return b;}
QCheckBox* Check(const char* name,const char* text){auto* b=new QCheckBox(MonitoringText(text));b->setProperty("MonitoringText",text);b->setObjectName(name);b->setMinimumHeight(28);return b;}
QWidget* Scroll(QWidget* child){auto* s=new QScrollArea;s->setWidgetResizable(true);s->setFrameShape(QFrame::NoFrame);s->setMinimumSize(0,0);s->setWidget(child);return s;}
SclTableInteraction* Table(QTableWidget* t,const char* name){t->setObjectName(name);t->setEditTriggers(QAbstractItemView::NoEditTriggers);t->setSelectionMode(QAbstractItemView::SingleSelection);t->setWordWrap(true);t->setTextElideMode(Qt::ElideNone);t->setMinimumSize(0,150);t->horizontalHeader()->setStretchLastSection(true);auto* i=new SclTableInteraction(t);i->SetModel(t->model());i->SetEnabled(true);return i;}
void Cell(QTableWidget* t,int r,int c,const QString& text,const QString& full={}){auto* i=new QTableWidgetItem(text);i->setData(SclTableInteraction::FullValueRole,full.isNull()?text:full);t->setItem(r,c,i);}
QString Time(const QDateTime& t){return t.isValid()?DisplayDateTime(t):MonitoringText("未初始化");}
QString Numbers(const QVector<double>& numbers){QStringList result;for(const auto n:numbers)result.append(QString::number(n,'g',8));return result.join(", ");}
class Sparkline final:public QWidget {
public:
    explicit Sparkline(const QVector<double>& values,QWidget* parent):QWidget(parent),m_values(values){setAttribute(Qt::WA_TransparentForMouseEvents);setAccessibleName("DEMO trend: "+Numbers(values));setToolTip(accessibleName());}
protected:
    void paintEvent(QPaintEvent*) override {if(m_values.size()<2)return;const auto bounds=std::minmax_element(m_values.cbegin(),m_values.cend());const double low=*bounds.first,span=qMax(0.1,*bounds.second-low);QPolygonF line;for(int i=0;i<m_values.size();++i)line<<QPointF(5+(width()-10.)*i/(m_values.size()-1),height()-5-(height()-10.)*(m_values[i]-low)/span);QPainter painter(this);painter.setRenderHint(QPainter::Antialiasing);painter.setPen(QPen(palette().color(QPalette::Highlight),2));painter.drawPolyline(line);}
private:QVector<double> m_values;
};
}
MonitoringView::MonitoringView(MonitoringService* service,ConnectionProfileStore* profiles,QWidget* parent):QWidget(parent),m_service(service),m_profilesStore(profiles),m_query(new MonitoringQuery(this)) {
    setObjectName("MonitoringView");auto* outer=new QVBoxLayout(this);outer->setContentsMargins(8,6,8,6);
    outer->addWidget(Label("DEMO · 只读监控示例；地址不连接，目录、值、报告与流均为本地合成。"));
    auto* actions=new QHBoxLayout;outer->addLayout(actions);
    auto* create=Button("MonCreate","新建会话");auto* start=Button("MonStart","开始演示");auto* stop=Button("MonDisconnect","断开");auto* reconnect=Button("MonReconnect","重连演示");auto* remove=Button("MonRemove","移除非活动会话");
    for(auto* b:{create,start,stop,reconnect,remove})actions->addWidget(b);
    connect(create,&QPushButton::clicked,this,[this]{CreateDemo();});connect(start,&QPushButton::clicked,this,[this]{m_service->Start(m_session);});connect(stop,&QPushButton::clicked,this,[this]{m_service->Disconnect(m_session);});connect(reconnect,&QPushButton::clicked,this,[this]{m_service->Reconnect(m_session);});
    connect(remove,&QPushButton::clicked,this,[this]{if(m_service->Remove(m_session))Select({});else Feedback("请先断开会话；原绑定草案保留并标记源不可用。");});
    m_status=Label("");m_status->setObjectName("MonStatus");outer->addWidget(m_status);
    m_feedback=Label("");m_feedback->setObjectName("MonFeedback");outer->addWidget(m_feedback);
    auto* profileRow=new QHBoxLayout;auto* profileLabel=Label("新会话使用档案（只共享配置）");profileLabel->setSizePolicy(QSizePolicy::Preferred,QSizePolicy::Preferred);profileLabel->setMinimumWidth(160);profileLabel->setMaximumWidth(240);profileRow->addWidget(profileLabel);m_profiles=new QComboBox;m_profiles->setObjectName("MonProfiles");m_profiles->setMinimumHeight(28);profileRow->addWidget(m_profiles,1);outer->addLayout(profileRow);
    connect(m_profilesStore,&ConnectionProfileStore::Changed,this,&MonitoringView::RefreshProfiles);RefreshProfiles();
    m_pages=new QTabWidget;m_pages->setObjectName("MonitoringPages");m_pages->setMinimumSize(0,0);outer->addWidget(m_pages,1);
    auto* realtime=new QWidget;auto* live=new QVBoxLayout(realtime);live->setSizeConstraint(QLayout::SetMinimumSize);
    auto* liveActions=new QHBoxLayout;m_frozen=Check("MonFrozen","冻结当前表（采集继续）");auto* drafts=Button("MonDrafts","查看交接草案");auto* observation=Button("MonObservation","查看已建观测卡片");auto* simulation=Button("MonSimulation","前往自有仿真改值");auto* write=Button("MonWrite","监控来源只读");write->setEnabled(false);write->setToolTip(MonitoringText("监控和真实设备写值不可用；自有仿真须在独立入口选择实例与字段。"));for(auto* b:{drafts,observation,simulation,write})liveActions->addWidget(b);live->addWidget(m_frozen);live->addLayout(liveActions);
    connect(m_frozen,&QCheckBox::toggled,this,[this](bool on){m_query->Cancel();m_requested.reset();m_service->SetFrozen(m_session,on);});connect(simulation,&QPushButton::clicked,this,&MonitoringView::OpenSimulation);
    connect(observation,&QPushButton::clicked,this,[this]{if(m_observation&&m_observation->Card(m_lastObservationCard))emit OpenObservation(m_lastObservationCard);else Feedback("当前没有可打开的已建观测卡片。");});
    connect(drafts,&QPushButton::clicked,this,[this]{m_inspector->SetPage(InspectorPage::Evidence);emit RequestInspector();Inspect();});
    m_stats=Label("");m_stats->setObjectName("MonStats");live->addWidget(m_stats);
    m_age=Label("");m_age->setObjectName("MonAge");live->addWidget(m_age);
    auto* ageTimer=new QTimer(this);ageTimer->setInterval(1000);connect(ageTimer,&QTimer::timeout,this,[this]{if(isVisible())RefreshAge();});ageTimer->start();
    m_filter=new QLineEdit;m_filter->setObjectName("MonFilter");m_filter->setMaxLength(256);m_filter->setMinimumHeight(28);live->addWidget(m_filter);
    m_data=new QTableWidget(0,11);auto* interaction=Table(m_data,"MonData");interaction->EnableReferenceMenus();live->addWidget(m_data,1);
    m_data->setColumnWidth(0,300);m_data->setColumnWidth(1,240);m_data->setColumnWidth(2,120);m_data->setColumnWidth(4,220);m_data->setColumnWidth(5,220);m_data->setColumnWidth(10,220);
    connect(interaction,&SclTableInteraction::PopulateContextMenu,this,&MonitoringView::DraftMenu);
    connect(m_data,&QTableWidget::currentCellChanged,this,[this](int row,int,int,int){if(row>=0&&m_data->item(row,0)){m_key=m_data->item(row,0)->text();Inspect();}});
    connect(m_filter,&QLineEdit::textChanged,this,[this]{++m_viewGeneration;m_query->Cancel();m_requested.reset();m_page=0;m_data->setRowCount(0);RequestPage();});
    auto* pages=new QHBoxLayout;auto* previous=Button("MonPrevious","上一页");auto* next=Button("MonNext","下一页");m_pageInfo=Label("");pages->addWidget(previous);pages->addWidget(m_pageInfo,1);pages->addWidget(next);live->addLayout(pages);
    connect(previous,&QPushButton::clicked,this,[this]{if(m_page>0)--m_page;++m_viewGeneration;m_requested.reset();m_data->setRowCount(0);RequestPage();});
    connect(next,&QPushButton::clicked,this,[this]{if(!m_rendered)return;if((m_page+1)*50>=m_data->property("Total").toInt())return;++m_page;++m_viewGeneration;m_requested.reset();m_data->setRowCount(0);RequestPage();});
    auto* scroll=Scroll(realtime);scroll->setObjectName("MonRealtimeScroll");m_pages->addTab(scroll,{});

    auto* reportPage=new QWidget;auto* reportLayout=new QVBoxLayout(reportPage);reportLayout->setSizeConstraint(QLayout::SetMinimumSize);reportLayout->addWidget(Label("文件声明、演示订阅状态分别显示；未执行真实 RCB 操作。缓冲最多 16 个通知帧。"));
    m_reports=new QTableWidget(0,7);Table(m_reports,"MonReports");m_reports->setColumnWidth(0,360);reportLayout->addWidget(m_reports,1);
    m_reportChoice=new QComboBox;m_reportChoice->setObjectName("MonReportChoice");for(int i=0;i<3;++i)m_reportChoice->addItem("DEMO RCB"+QString::number(i));reportLayout->addWidget(m_reportChoice);
    auto* reportActions=new QHBoxLayout;auto* subscribe=Button("MonSubscribe","模拟订阅");auto* unsubscribe=Button("MonUnsubscribe","取消演示订阅");auto* reject=Button("MonRejectReport","模拟订阅拒绝");auto* overflow=Button("MonOverflow","注入缓冲溢出");for(auto* b:{subscribe,unsubscribe,reject,overflow})reportActions->addWidget(b);reportLayout->addLayout(reportActions);
    connect(subscribe,&QPushButton::clicked,this,[this]{m_service->Subscribe(m_session,m_reportChoice->currentIndex(),true);});connect(unsubscribe,&QPushButton::clicked,this,[this]{m_service->Subscribe(m_session,m_reportChoice->currentIndex(),false);});connect(reject,&QPushButton::clicked,this,[this]{m_service->Subscribe(m_session,m_reportChoice->currentIndex(),true,true);});connect(overflow,&QPushButton::clicked,this,[this]{m_service->Overflow(m_session);});m_pages->addTab(Scroll(reportPage),{});

    auto* streamPage=new QWidget;auto* streamLayout=new QVBoxLayout(streamPage);streamLayout->setSizeConstraint(QLayout::SetMinimumSize);streamLayout->addWidget(Label("流标识与数值 APPID 分列。序号、丢失与断流均为 DEMO，未抓包或订阅以太帧。"));
    m_streams=new QTableWidget(0,8);Table(m_streams,"MonStreams");streamLayout->addWidget(m_streams,1);m_streamChoice=new QComboBox;m_streamChoice->setObjectName("MonStreamChoice");m_streamChoice->addItems({"GOOSE","SV"});streamLayout->addWidget(m_streamChoice);
    auto* streamActions=new QHBoxLayout;auto* outage=Button("MonStreamOutage","模拟断流");auto* resume=Button("MonStreamResume","恢复演示流");streamActions->addWidget(outage);streamActions->addWidget(resume);streamLayout->addLayout(streamActions);connect(outage,&QPushButton::clicked,this,[this]{m_service->StreamOutage(m_session,m_streamChoice->currentIndex(),true);});connect(resume,&QPushButton::clicked,this,[this]{m_service->StreamOutage(m_session,m_streamChoice->currentIndex(),false);});m_pages->addTab(Scroll(streamPage),{});

    auto* eventPage=new QWidget;auto* eventLayout=new QVBoxLayout(eventPage);eventLayout->setSizeConstraint(QLayout::SetMinimumSize);m_eventFilter=new QLineEdit;m_eventFilter->setObjectName("MonEventFilter");m_eventFilter->setMaxLength(256);eventLayout->addWidget(m_eventFilter);m_events=new QTableWidget(0,4);Table(m_events,"MonEvents");m_events->setColumnWidth(0,220);m_events->setColumnWidth(1,260);eventLayout->addWidget(m_events,1);m_eventInfo=Label("");eventLayout->addWidget(m_eventInfo);
    auto* eventActions=new QHBoxLayout;auto* eventPrevious=Button("MonEventPrevious","上一页");auto* eventNext=Button("MonEventNext","下一页");auto* exportEvents=Button("MonExport","导出事件与绑定草案");for(auto* b:{eventPrevious,eventNext,exportEvents})eventActions->addWidget(b);eventLayout->addLayout(eventActions);
    connect(m_eventFilter,&QLineEdit::textChanged,this,[this]{m_eventPage=0;Refresh();});connect(eventPrevious,&QPushButton::clicked,this,[this]{if(m_eventPage>0)--m_eventPage;Refresh();});connect(eventNext,&QPushButton::clicked,this,[this]{++m_eventPage;Refresh();});
    connect(exportEvents,&QPushButton::clicked,this,[this]{const auto bytes=m_service->Export(m_session);const auto path=QFileDialog::getSaveFileName(this,MonitoringText("导出事件与绑定草案"),QDir(UiOption("storage.exportDirectory").toString()).filePath("DEMO.Monitoring.json"),"JSON (*.json)",nullptr,QFileDialog::DontConfirmOverwrite);if(path.isEmpty())return;QFile file(path);if(!file.open(QIODevice::WriteOnly|QIODevice::NewOnly)){Feedback("导出失败；原文件保持。");return;}if(file.write(bytes)!=bytes.size()||!file.flush()){file.close();file.remove();Feedback("导出失败；原文件保持。");return;}Feedback("已导出 DEMO 事件与交接记录；建卡结果见 targetCard。");});m_pages->addTab(Scroll(eventPage),{});

    auto* diagnostics=new QWidget;auto* diagnosticLayout=new QVBoxLayout(diagnostics);diagnosticLayout->addWidget(Label("RTT 与速率为合成配置指标；网络、网卡、实际设备连接与协议诊断均未接入。"));m_diagnostics=Label("");m_diagnostics->setObjectName("MonDiagnostics");m_diagnostics->setTextInteractionFlags(Qt::TextSelectableByMouse);diagnosticLayout->addWidget(m_diagnostics);
    m_reject=Check("MonRejectStart","下次开始模拟拒绝");m_reconnectFails=Check("MonReconnectFails","下次重连连续三次失败");diagnosticLayout->addWidget(m_reject);diagnosticLayout->addWidget(m_reconnectFails);diagnosticLayout->addStretch();
    for(auto* check:{m_reject,m_reconnectFails})connect(check,&QCheckBox::toggled,this,[this]{m_service->SetScenario(m_session,m_reject->isChecked(),!m_reconnectFails->isChecked());});m_pages->addTab(Scroll(diagnostics),{});
    connect(m_pages,&QTabWidget::currentChanged,this,[this]{m_query->Cancel();m_requested.reset();Refresh();});

    m_navigation=new QListWidget;m_navigation->setObjectName("MonSessions");m_navigation->setMinimumSize(0,0);m_navigation->setWordWrap(true);m_navigation->setTextElideMode(Qt::ElideNone);connect(m_navigation,&QListWidget::currentItemChanged,this,[this](QListWidgetItem* row){if(row)Select(row->data(Qt::UserRole).toUuid());});
    m_inspectorPane=new QWidget;auto* inspectorLayout=new QVBoxLayout(m_inspectorPane);inspectorLayout->setContentsMargins(4,4,4,4);inspectorLayout->addWidget(Label("DEMO · 只读监控与观测交接记录"));m_inspector=new SclInspector;m_inspector->setObjectName("MonInspector");inspectorLayout->addWidget(m_inspector,1);
    m_properties=Label("");m_properties->setObjectName("MonProperties");m_properties->setTextInteractionFlags(Qt::TextSelectableByMouse);m_inspector->ShowContent(InspectorPage::Properties,Scroll(m_properties));
    auto* evidence=new QWidget;auto* evidenceLayout=new QVBoxLayout(evidence);evidenceLayout->setSizeConstraint(QLayout::SetMinimumSize);m_evidence=Label("交接按源完整身份记录；Bound 为已建卡，PendingCanvas 可重试，失效源不自动重绑。");evidenceLayout->addWidget(m_evidence);m_drafts=new QTableWidget(0,5);Table(m_drafts,"MonDraftTable");m_drafts->setColumnWidth(0,200);m_drafts->setColumnWidth(1,110);m_drafts->setColumnWidth(2,200);m_drafts->setColumnWidth(3,140);evidenceLayout->addWidget(m_drafts);auto* retry=Button("MonRetryObservation","重试所选待建草案");evidenceLayout->addWidget(retry);connect(retry,&QPushButton::clicked,this,[this]{const int row=m_drafts->currentRow();if(!m_observation||row<0||!m_drafts->item(row,4))return;QString error;const auto id=m_observation->AcceptDraft(QUuid(m_drafts->item(row,4)->text()),&error);if(id.isNull())m_feedback->setText(ObservationReason(error));else{m_lastObservationCard=id;Feedback("已按命中信号创建观测卡片；可显式打开，原监控选择保留。");}});m_inspector->ShowContent(InspectorPage::Evidence,Scroll(evidence));
    m_inspector->ShowContent(InspectorPage::Source,Scroll(Label("合成运行值没有设备 XML 原文；不生成假行号，也不发布 SCL 快照。")));m_units=Label("单位仅为 demo unit 或不适用；不推断设备单位，也不换算值。");m_inspector->ShowContent(InspectorPage::Units,Scroll(m_units));m_inspector->SetPage(InspectorPage::Properties);
    connect(m_inspector,&QTabWidget::currentChanged,this,[this]{Inspect();});
    connect(m_query,&MonitoringQuery::Ready,this,&MonitoringView::Present);connect(m_service,&MonitoringService::Changed,this,[this]{emit ContextChanged();if(isVisible())Refresh();});Retranslate();Refresh();
}
void MonitoringView::Feedback(const char* text){m_feedbackKey=QString::fromUtf8(text);m_feedback->setText(m_feedbackKey.isEmpty()?QString():"DEMO · "+MonitoringText(text));}
void MonitoringView::RefreshAge(){const auto source=m_service->DisplaySnapshot(m_session);m_age->setText(source&&source->receivedUtc.isValid()?MonitoringText("显示值接收时刻 / 年龄：")+Time(source->receivedUtc)+QString(" / %1 ms").arg(qMax(qint64(0),source->receivedUtc.msecsTo(QDateTime::currentDateTimeUtc()))):MonitoringText("未初始化"));}
void MonitoringView::RefreshProfiles(){const auto selected=m_profiles->currentData().toUuid();const QSignalBlocker blocker(m_profiles);m_profiles->clear();for(const auto& p:m_profilesStore->Profiles())m_profiles->addItem(p.name+" · "+p.host,p.id);const int index=m_profiles->findData(selected);m_profiles->setCurrentIndex(index<0?0:index);}
void MonitoringView::CreateDemo(const QString& name){if(m_profiles->currentIndex()<0)return;const auto profile=m_profilesStore->Profiles()[m_profiles->currentIndex()];const auto id=m_service->Create(name.isEmpty()?"DEMO monitor "+QString::number(m_service->Sessions().size()+1):name,profile);if(id.isNull())Feedback("创建失败：最多八个会话，请检查档案配置。");else Select(id);}
void MonitoringView::Select(const QUuid& id){if(id!=m_session){++m_viewGeneration;m_query->Cancel();m_requested.reset();m_rendered.reset();m_session=id;m_key.clear();m_page=m_eventPage=0;m_data->setRowCount(0);m_events->setRowCount(0);m_data->verticalScrollBar()->setValue(0);m_data->horizontalScrollBar()->setValue(0);Feedback("");}Refresh();emit ContextChanged();}
QString MonitoringView::Context() const {const auto s=m_service->Find(m_session);return s?"DEMO · MON · "+s->name+" · "+MonitoringService::StateKey(s->state)+(s->frozen?" · FROZEN":"")+" · "+s->id.toString():MonitoringText("DEMO · MON · 尚无会话");}
void MonitoringView::RequestPage(){if(!isVisible()||m_pages->currentIndex()!=0)return;const auto source=m_service->DisplaySnapshot(m_session);if(!source)return;const auto current=m_service->Find(m_session);if(source==m_requested&&current&&current->state==m_requestedState)return;m_requestedState=current?current->state:MonitoringState::Idle;m_requested=source;m_query->Submit(source,m_filter->text(),m_page);}
void MonitoringView::Present(const MonitoringPage& result){if(!isVisible()||m_pages->currentIndex()!=0||!result.source||result.source->id!=m_session||result.filter!=m_filter->text()||result.page!=m_page)return;
    if(qobject_cast<QMenu*>(QApplication::activePopupWidget())){m_requested.reset();Refresh();return;}
    m_rendered=result.source;const int vertical=m_data->verticalScrollBar()->value(),horizontal=m_data->horizontalScrollBar()->value();bool selectedFound=false;const QSignalBlocker block(m_data);m_data->setRowCount(result.rows.size());const auto current=m_service->Find(m_session);
    for(int row=0;row<result.rows.size();++row){const auto& v=result.rows[row];const QString freshness=current&&current->state==MonitoringState::Connected?(v.value.isEmpty()?"UNINITIALIZED":"DEMO live"):(v.value.isEmpty()?"UNINITIALIZED":"STALE");const QStringList cells{v.key,v.description,v.value.isEmpty()?MonitoringText("未初始化"):v.value,v.quality,Time(v.sourceUtc),Time(v.receivedUtc),"DEMO_MONITOR",freshness,v.unit,v.change,"DEMO trend"};for(int c=0;c<cells.size();++c)Cell(m_data,row,c,cells[c]);m_data->item(row,0)->setData(Qt::UserRole,v.key);m_data->item(row,10)->setData(SclTableInteraction::FullValueRole,Numbers(v.trend));m_data->setCellWidget(row,10,new Sparkline(v.trend,m_data));if(v.key==m_key){selectedFound=true;m_data->setCurrentCell(row,0);}}
    if(!selectedFound){m_data->setCurrentCell(-1,-1);m_data->clearSelection();}m_data->verticalScrollBar()->setValue(vertical);m_data->horizontalScrollBar()->setValue(horizontal);
    m_data->setProperty("SampleTick",qulonglong(result.source->tick));m_data->setProperty("Total",result.total);m_data->setProperty("RenderCount",qulonglong(++m_renderCount));m_pageInfo->setText(QString("DEMO · %1 / %2 · %3 / 2048").arg(m_page+1).arg(qMax(1,(result.total+49)/50)).arg(result.total));Inspect();
}
void MonitoringView::Refresh(){if(qobject_cast<QMenu*>(QApplication::activePopupWidget())){if(!m_popupPending){m_popupPending=true;QTimer::singleShot(50,this,[this]{m_popupPending=false;if(isVisible())Refresh();});}return;}
    const auto s=m_service->Find(m_session);const QSignalBlocker navigationBlock(m_navigation);m_navigation->clear();for(const auto& item:m_service->Sessions()){auto* row=new QListWidgetItem(item->name+" · "+item->profile.name+" · DEMO · "+MonitoringService::StateKey(item->state)+" · MMS/GOOSE/SV",m_navigation);row->setData(Qt::UserRole,item->id);row->setToolTip(item->id.toString());if(item->id==m_session)m_navigation->setCurrentItem(row);}
    m_status->setText(Context());for(const auto* name:{"MonStart","MonDisconnect","MonReconnect","MonRemove"})findChild<QPushButton*>(name)->setEnabled(bool(s));
    {const QSignalBlocker a(m_frozen),b(m_reject),c(m_reconnectFails);m_frozen->setChecked(s&&s->frozen);m_reject->setChecked(s&&s->rejectStart);m_reconnectFails->setChecked(s&&!s->reconnectSucceeds);}
    m_stats->setText(s?MonitoringText("冻结帧 / 淘汰更新；恢复合并 / 淘汰 / 最新交付：")+QString(" %1 / %2 ; %3 / %4 / %5 · DEMO received=%6").arg(s->frozenFrames.size()).arg(s->frozenDropped).arg(s->resumeMerged).arg(s->resumeDropped).arg(s->resumeDelivered).arg(s->receivedUpdates):MonitoringText("尚无选择"));
    if(s&&m_pages->currentIndex()==1){const QSignalBlocker block(m_reports);m_reports->setRowCount(s->reports.size());for(int row=0;row<s->reports.size();++row){const auto& r=s->reports[row];const QStringList cells{r.definition,r.dataSet,r.trigger,s->state==MonitoringState::Connected?r.subscription:"DEMO inactive / retained intent",QString::number(r.notifications),Time(r.lastUtc),QString("%1 / 16; dropped %2").arg(s->reportBuffer.size()).arg(s->reportDropped)};for(int c=0;c<cells.size();++c)Cell(m_reports,row,c,cells[c]);}}
    if(s&&m_pages->currentIndex()==2){const QSignalBlocker block(m_streams);m_streams->setRowCount(s->streams.size());for(int row=0;row<s->streams.size();++row){const auto& v=s->streams[row];const QStringList cells{v.kind,v.identifier,QString::number(v.appId),v.quality,QString::number(v.sequence),QString::number(v.lost),Time(v.lastUtc),v.outage||s->state!=MonitoringState::Connected?"STALE":"DEMO live"};for(int c=0;c<cells.size();++c)Cell(m_streams,row,c,cells[c]);}}
    if(m_pages->currentIndex()==3){const auto rows=m_service->Events(m_session,m_eventFilter->text(),m_eventPage);const QSignalBlocker block(m_events);m_events->setRowCount(rows.size());for(int row=0;row<rows.size();++row){const auto& v=rows[row];const QStringList cells{Time(v.utc),v.action,v.detail,QString::number(v.sequence)};for(int c=0;c<cells.size();++c)Cell(m_events,row,c,cells[c]);}m_eventInfo->setText(QString("DEMO · page %1 · dropped %2 / 5000").arg(m_eventPage+1).arg(m_service->DroppedEvents()));}
    m_diagnostics->setText(s?QString("DEMO\nUUID %1\nProfile %2\n%3:%4 (not connected)\n%5\nReason %6\nReconnect attempts %7 / 3; total %8\nConfigured timeout %9 ms (not measured)\nSynthetic RTT %10 ms; nominal updates 8192/s\nNetwork / device / adapter / actual RTT: NOT IMPLEMENTED").arg(s->id.toString(),s->profile.id.toString(),s->profile.host).arg(s->profile.port).arg(MonitoringService::StateKey(s->state),s->reason).arg(s->reconnectAttempts).arg(s->reconnectTotal).arg(s->profile.timeoutMs).arg(12+s->tick%7):MonitoringText("尚无选择"));
    RefreshAge();Inspect();RequestPage();
}
void MonitoringView::Inspect(){const auto source=m_rendered&&m_rendered->id==m_session?m_rendered:m_service->DisplaySnapshot(m_session);const auto row=MonitoringService::RowForKey(m_key);if(!source||row<0)m_properties->setText(MonitoringText("请选择信号；普通列表不自动选择首项。"));else {const auto v=MonitoringService::Signal(source,row);m_properties->setText("DEMO_MONITOR · READ ONLY\n"+m_session.toString()+'\n'+v.key+'\n'+v.bType+" · "+v.value+'\n'+v.quality+'\n'+Time(v.receivedUtc));}
    if(!m_inspectorPane->isVisible()||m_inspector->CurrentPage()!=InspectorPage::Evidence)return;
    QVector<ObservationDraft> drafts;for(const auto& d:m_service->Drafts())drafts.append(d);const QSignalBlocker block(m_drafts);m_drafts->setRowCount(drafts.size());for(int row=0;row<drafts.size();++row){const auto& d=drafts[row];const QStringList cells{d.key,QString::number(d.canvas+1)+" / "+d.card,d.ied+" / "+d.session.toString(),d.state,d.id.toString()};for(int c=0;c<cells.size();++c)Cell(m_drafts,row,c,cells[c]);}
}
void MonitoringView::DraftMenu(QMenu& menu,const QModelIndex& index){for(auto* action:menu.actions())if(action->text()==UiText("查看原文")){action->setEnabled(false);action->setToolTip(MonitoringText("合成运行值没有设备 XML 原文；不生成假行号，也不发布 SCL 快照。"));}if(!index.isValid()||!m_rendered)return;const auto key=index.siblingAtColumn(0).data(Qt::UserRole).toString();const auto session=m_session;const auto generation=m_viewGeneration;
    auto* add=menu.addMenu(MonitoringText("加入观测台"));for(int canvas=0;canvas<6;++canvas){auto* canvasMenu=add->addMenu(MonitoringText("画布")+QString::number(canvas+1));for(const auto& card:QStringList{"numeric","trend","status","table"}){auto* action=canvasMenu->addAction(card);action->setObjectName(QString("MonDraft_%1_%2").arg(canvas).arg(card));connect(action,&QAction::triggered,this,[this,session,key,generation,canvas,card]{if(session!=m_session||generation!=m_viewGeneration)return;const auto id=m_service->AddDraft(session,key,canvas,card);if(id.isNull()){Feedback("草案未创建：源已失效或达到 64 条上限。");return;}if(m_observation){QString error;const auto cardId=m_observation->AcceptDraft(id,&error);if(cardId.isNull()){Feedback("交接暂未建卡；草案保留，可在依据页重试。");m_feedback->setText(m_feedback->text()+" / "+ObservationReason(error));}else{m_lastObservationCard=cardId;Feedback("已按命中信号创建观测卡片；可显式打开，原监控选择保留。");}}else Feedback("已保存绑定草案；尚未建卡。");});}}
    auto* simulation=menu.addAction(MonitoringText("前往自有仿真改值"));connect(simulation,&QAction::triggered,this,&MonitoringView::OpenSimulation);
}
void MonitoringView::Retranslate(){for(auto* w:findChildren<QWidget*>()+m_inspectorPane->findChildren<QWidget*>()){const auto text=w->property("MonitoringText").toByteArray();if(text.isEmpty())continue;if(auto* l=qobject_cast<QLabel*>(w))l->setText(MonitoringText(text.constData()));if(auto* b=qobject_cast<QAbstractButton*>(w))b->setText(MonitoringText(text.constData()));}
    const char* titles[]={"实时目录","报告订阅演示","GOOSE / SV 演示","事件日志","连接诊断"};for(int i=0;i<5;++i)m_pages->setTabText(i,MonitoringText(titles[i]));
    m_filter->setPlaceholderText(MonitoringText("筛选整个演示目录：引用 / 描述 / 类型"));m_eventFilter->setPlaceholderText(MonitoringText("筛选演示日志"));
    m_data->setHorizontalHeaderLabels({MonitoringText("引用"),MonitoringText("描述"),MonitoringText("值"),MonitoringText("品质"),MonitoringText("合成源时刻 +08:00"),MonitoringText("接收时刻 +08:00"),MonitoringText("来源"),MonitoringText("新鲜度"),MonitoringText("单位"),MonitoringText("变化"),MonitoringText("微趋势（合成）")});
    m_reports->setHorizontalHeaderLabels({MonitoringText("RCB 声明"),"DataSet","trigger",MonitoringText("演示订阅状态"),MonitoringText("更新次数"),MonitoringText("最近更新"),MonitoringText("缓冲 / 淘汰")});m_streams->setHorizontalHeaderLabels({"kind","appID / smvID","APPID",MonitoringText("品质"),"sequence","lost",MonitoringText("最近更新"),MonitoringText("新鲜度")});m_events->setHorizontalHeaderLabels({"UTC+08:00",MonitoringText("动作"),MonitoringText("详情"),"sequence"});m_drafts->setHorizontalHeaderLabels({MonitoringText("引用"),MonitoringText("画布")+" / card","IED / session UUID","state","draft UUID"});Feedback(m_feedbackKey.toUtf8().constData());m_requested.reset();Refresh();
}
void MonitoringView::changeEvent(QEvent* event){QWidget::changeEvent(event);if(event->type()==QEvent::LanguageChange)Retranslate();}
void MonitoringView::showEvent(QShowEvent* event){QWidget::showEvent(event);m_requested.reset();Refresh();}
void MonitoringView::hideEvent(QHideEvent* event){++m_viewGeneration;m_query->Cancel();m_requested.reset();QWidget::hideEvent(event);}
}
