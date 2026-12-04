#include "MainWindow.hpp"
#include "UiCommandRegistry.hpp"
#include "SclSearchSession.hpp"
#include "SclWorkspace.hpp"
#include "SclAnalysisService.hpp"
#include "UiIcons.hpp"
#include <QApplication>
#include <QDialog>
#include <QVBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QKeyEvent>
#include <QTimer>
#include <QAction>
#include <QEvent>
#include <algorithm>
namespace iec61850sim {
namespace {
class CommandInput final:public QLineEdit {
public:QListWidget* list=nullptr;
protected:void keyPressEvent(QKeyEvent* event) override{if(list&&(event->key()==Qt::Key_Down||event->key()==Qt::Key_Up)){const int delta=event->key()==Qt::Key_Down?1:-1;for(int i=list->currentRow()+delta;i>=0&&i<list->count();i+=delta)if(!list->item(i)->isHidden()&&(list->item(i)->flags()&Qt::ItemIsEnabled)){list->setCurrentRow(i);break;}event->accept();return;}QLineEdit::keyPressEvent(event);}
};
class CommandsDialog final:public QDialog {
public:
    CommandsDialog(UiCommandRegistry* commands,SclAnalysisService* scl,std::function<void(std::shared_ptr<const SclSnapshot>,Scl::NodeId)> navigate,QWidget* parent):QDialog(parent),m_commands(commands),m_scl(scl),m_navigate(std::move(navigate)){
        setObjectName("CommandPalette");setWindowTitle(UiShellText("命令"));setAttribute(Qt::WA_DeleteOnClose);resize(660,500);setMinimumSize(0,0);auto* column=new QVBoxLayout(this);m_input=new CommandInput;m_input->setObjectName("CommandQuery");m_input->setPlaceholderText(UiShellText("搜索模块、动作或整个 SCL 工程中的对象"));column->addWidget(m_input);m_list=new QListWidget;m_list->setObjectName("CommandList");m_input->list=m_list;column->addWidget(m_list,1);m_status=new QLabel;m_status->setObjectName("CommandStatus");m_status->setWordWrap(true);m_status->setTextFormat(Qt::PlainText);column->addWidget(m_status);auto* close=new QPushButton(UiShellText("关闭"));close->setObjectName("ClosePanel");column->addWidget(close,0,Qt::AlignRight);connect(close,&QPushButton::clicked,this,&QDialog::close);m_search=new SclSearchSession(this);m_delay.setSingleShot(true);m_delay.setInterval(150);connect(m_input,&QLineEdit::textChanged,this,[this]{m_search->Cancel();m_snapshot.reset();m_limited=false;m_delay.start();Rebuild();});connect(&m_delay,&QTimer::timeout,this,[this]{Search();});connect(m_search,&SclSearchSession::BatchReady,this,[this](const SclHitBatch& hits){if(!m_snapshot||m_snapshot!=m_scl->snapshot())return;for(const auto& hit:hits){if(m_results>=64){m_limited=true;m_search->Cancel();break;}const auto name=SearchSnippet(*m_snapshot,hit,m_input->text());auto* item=new QListWidgetItem("SCL · "+name,m_list);item->setData(Qt::UserRole,-1);item->setData(Qt::UserRole+1,"object");item->setData(Qt::UserRole+2,hit.node);item->setToolTip(name);++m_results;}m_status->setText(m_limited?UiShellText("对象结果受限：最多 64 项；请细化搜索。 "):UiShellText("对象结果来自当前只读快照；不改变工程搜索范围。 "));});connect(m_search,&SclSearchSession::Finished,this,[this](const QString& error){if(!error.isEmpty())m_status->setText(error);else if(m_results==0)m_status->setText(UiShellText("没有匹配对象；模块和动作仍可搜索。"));});connect(scl,&SclAnalysisService::Changed,this,[this]{if(m_snapshot!=m_scl->snapshot()||m_scl->sourceChanged()){m_search->Cancel();m_snapshot.reset();Rebuild();m_status->setText(UiShellText("文档或来源已变化，旧对象结果已清理。"));}});connect(m_input,&QLineEdit::returnPressed,this,[this]{Execute();});connect(m_list,&QListWidget::itemActivated,this,[this](QListWidgetItem*){Execute();});connect(m_list,&QListWidget::currentItemChanged,this,[this](QListWidgetItem* item){if(item&&!item->toolTip().isEmpty())m_status->setText(item->toolTip());});const QPointer<QWidget> focus=QApplication::focusWidget();connect(this,&QDialog::finished,parent,[this,focus]{m_search->Cancel();m_snapshot.reset();if(focus&&focus->isVisible())focus->setFocus(Qt::ShortcutFocusReason);});Rebuild();m_input->setFocus();
    }
protected:void changeEvent(QEvent* event) override{QDialog::changeEvent(event);if(event->type()==QEvent::LanguageChange){setWindowTitle(UiShellText("命令"));m_search->Cancel();m_snapshot.reset();Rebuild();m_delay.start();}}
private:
    void Rebuild(){QString selected;auto* old=m_list->currentItem();if(old)selected=old->data(Qt::UserRole+1).toString();m_list->clear();m_results=0;const auto text=m_input->text();const auto recent=m_commands->Recent();auto records=m_commands->Commands();std::stable_sort(records.begin(),records.end(),[&](const UiCommand& a,const UiCommand& b){const int ai=recent.indexOf(a.id),bi=recent.indexOf(b.id);return (ai<0?999:ai)<(bi<0?999:bi);});for(const auto& command:records){const auto title=command.action?command.action->text():UiShellText(command.title.toUtf8().constData());if(!text.isEmpty()&&!title.contains(text,Qt::CaseInsensitive)&&!command.id.contains(text,Qt::CaseInsensitive))continue;auto* item=new QListWidgetItem((recent.contains(command.id)?UiShellText("最近")+" · ":QString())+title+"    "+m_commands->Shortcut(command),m_list);item->setData(Qt::UserRole+1,command.id);const bool enabled=m_commands->Enabled(command);item->setToolTip(enabled?command.id:UiShellText("当前上下文不可执行；请先进入对应模块或准备有效文档。"));if(!enabled)item->setFlags(item->flags()&~Qt::ItemIsEnabled);if(command.id==selected)m_list->setCurrentItem(item);}if(!m_list->currentItem())for(int i=0;i<m_list->count();++i)if(m_list->item(i)->flags()&Qt::ItemIsEnabled){m_list->setCurrentRow(i);break;}m_status->setText(m_list->count()?UiShellText("模块 / 动作；对象搜索范围为整个工程。 "):UiShellText("没有匹配的界面命令"));}
    void Search(){if(m_input->text().trimmed().isEmpty())return;if(!m_scl->snapshot()||m_scl->sourceChanged()){m_status->setText(UiShellText("对象搜索需要当前有效的 SCL 快照。"));return;}m_snapshot=m_scl->snapshot();SclQuery query;query.text=m_input->text();query.scope=SearchScope::All;m_search->Start(m_snapshot,query);}
    void Execute(){auto* item=m_list->currentItem();if(!item||!(item->flags()&Qt::ItemIsEnabled))return;const auto id=item->data(Qt::UserRole+1).toString();if(id=="object"){const auto snapshot=m_snapshot;const auto node=item->data(Qt::UserRole+2).toInt();if(snapshot&&snapshot==m_scl->snapshot()&&!m_scl->sourceChanged()){accept();m_navigate(snapshot,node);}return;}accept();m_commands->Execute(id);}
    UiCommandRegistry* m_commands;SclAnalysisService* m_scl;std::function<void(std::shared_ptr<const SclSnapshot>,Scl::NodeId)> m_navigate;CommandInput* m_input;QListWidget* m_list;QLabel* m_status;SclSearchSession* m_search;QTimer m_delay;std::shared_ptr<const SclSnapshot> m_snapshot;int m_results=0;bool m_limited=false;
};
}
void MainWindow::ShowCommands(){if(m_commands){m_commands->raise();m_commands->activateWindow();return;}auto* dialog=new CommandsDialog(m_commandsRegistry,m_sclService,[this](std::shared_ptr<const SclSnapshot> snapshot,Scl::NodeId node){SelectModule(ModuleId::Scl);if(m_module==ModuleId::Scl)m_sclWorkspace->NavigateFromCommand(snapshot,node);},this);m_commands=dialog;dialog->show();}
}
