#include "SettingsView.hpp"
#include "AppSettings.hpp"
#include "UiCommandRegistry.hpp"
#include "WorkbenchModule.hpp"
#include <QApplication>
#include <QAction>
#include <QComboBox>
#include <QCheckBox>
#include <QSpinBox>
#include <QLineEdit>
#include <QKeySequenceEdit>
#include <QTableWidget>
#include <QHeaderView>
#include <QListWidget>
#include <QStackedWidget>
#include <QScrollArea>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QPushButton>
#include <QLabel>
#include <QMessageBox>
#include <QEvent>
#include <QSignalBlocker>
namespace iec61850sim {
namespace {
QString T(const char* text){return UiShellText(text);}
const char* Categories[]={"外观","布局","时间","连接与网络","仿真默认值","数据与存储","日志与诊断","快捷键","脚本与插件","关于"};
const char* Groups[]={"appearance","layout","time","network","simulation","storage","logs","shortcuts","plugins","about"};
QLabel* Text(const char* source){auto* label=new QLabel(T(source));label->setProperty("SettingsText",source);label->setTextFormat(Qt::PlainText);label->setWordWrap(true);return label;}
}
SettingsView::SettingsView(AppSettings* settings,UiCommandRegistry* commands,QWidget* parent):QWidget(parent),m_settings(settings),m_commands(commands){
    setObjectName("SettingsView");auto* row=new QHBoxLayout(this);m_categories=new QListWidget; m_categories->setObjectName("SettingsCategories");m_categories->setMaximumWidth(220);m_categories->setMinimumWidth(110);row->addWidget(m_categories);m_pages=new QStackedWidget;row->addWidget(m_pages,1);m_status=new QLabel; m_status->setObjectName("SettingsStatus");m_status->setWordWrap(true);
    const auto field=[this](QFormLayout* form,int page,const char* key,const char* title,const QStringList& choices={},int low=0,int high=0){QWidget* widget=nullptr;const auto value=m_settings->Option(key);if(!choices.isEmpty()){auto* combo=new QComboBox;combo->addItems(choices);widget=combo;connect(combo,&QComboBox::currentIndexChanged,this,[this,page]{m_dirty.insert(page);Status();});}else if(value.metaType().id()==QMetaType::Bool){auto* check=new QCheckBox;widget=check;connect(check,&QCheckBox::toggled,this,[this,page]{m_dirty.insert(page);Status();});}else if(low!=high){auto* spin=new QSpinBox;spin->setRange(low,high);widget=spin;connect(spin,&QSpinBox::valueChanged,this,[this,page]{m_dirty.insert(page);Status();});}else{auto* edit=new QLineEdit;edit->setMaxLength(1024);widget=edit;connect(edit,&QLineEdit::textEdited,this,[this,page]{m_dirty.insert(page);Status();});}widget->setObjectName(QString::fromLatin1(key));m_fields[key]=widget;m_groups[key]=page;SetValue(widget,value);form->addRow(Text(title),widget);};
    for(int page=0;page<10;++page){m_categories->addItem(T(Categories[page]));auto* body=new QWidget;auto* column=new QVBoxLayout(body);auto* heading=Text(Categories[page]);auto font=heading->font();font.setPointSize(16);heading->setFont(font);column->addWidget(heading);auto* form=new QFormLayout;form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);form->setRowWrapPolicy(QFormLayout::WrapLongRows);column->addLayout(form);
        if(page==0){auto* theme=new QComboBox;theme->setObjectName("SettingsTheme");theme->addItems({"dark","light"});theme->setCurrentText(settings->Theme());form->addRow(Text("主题（立即生效）"),theme);connect(theme,&QComboBox::currentTextChanged,settings,&AppSettings::SetTheme);connect(settings,&AppSettings::ThemeChanged,theme,&QComboBox::setCurrentText);auto* language=new QComboBox;language->setObjectName("SettingsLanguage");language->addItems({"zh","en"});language->setCurrentText(settings->Language());form->addRow(Text("语言（立即生效）"),language);connect(language,&QComboBox::currentTextChanged,settings,&AppSettings::SetLanguage);connect(settings,&AppSettings::LanguageChanged,language,&QComboBox::setCurrentText);field(form,page,"appearance.fontPixels","字号（应用后立即生效）",{},12,20);field(form,page,"appearance.density","密度（应用后立即生效）",{"compact","comfortable"});column->addWidget(Text("主题与语言立即生效；字号与密度点击应用后生效。文档、会话和草稿保持。"));}
        if(page==1){auto* preset=new QComboBox;preset->setObjectName("SettingsLayoutPreset");preset->addItems({"default","analysis","debug","demo"});form->addRow(Text("目标模块布局预设"),preset);auto* apply=new QPushButton(T("应用到返回模块"));apply->setObjectName("SettingsApplyLayout");column->addWidget(apply);connect(apply,&QPushButton::clicked,this,[this,preset]{emit LayoutPreset(preset->currentText());});column->addWidget(Text("只重置进入设置前的模块布局；不重建文档、会话、草稿或画布。当前模块的导航和检查器仍由原 ADS 控制。"));}
        if(page==2){field(form,page,"time.mode","显示时区",{"offset","utc","system"});field(form,page,"time.offsetMinutes","固定偏移（分钟）",{},-840,840);column->addWidget(Text("应用后立即重绘运行时刻，内部仍为 UTC。SCL 原文、原始字段及机器键不转换；system 使用各时刻的系统时区规则。"));}
        if(page==3){field(form,page,"network.timeoutMs","新档案默认超时（毫秒）",{},100,60000);field(form,page,"network.reconnect","默认重连意图");field(form,page,"network.adapter","网卡/组播配置意图");column->addWidget(Text("仅保存供后续新档案使用的默认配置；已有档案和当前会话不变。DEMO 不调用设备、协议、网卡或抓包。"));}
        if(page==4){field(form,page,"simulation.quality","新演示实例初始品质",{"good","questionable","invalid"});field(form,page,"simulation.valueSource","新演示实例值源",{"manual","scan"});field(form,page,"simulation.allowRequests","新演示实例接受模拟请求");column->addWidget(Text("只影响随后创建的自建 DEMO 仿真实例；不改现有实例，不解锁 FILE、监控或真实设备。SCL 壳的未知类型仍只读。"));}
        if(page==5){field(form,page,"storage.sceneDirectory","场景默认目录");field(form,page,"storage.exportDirectory","导出默认目录");column->addWidget(Text("应用后用于下一次保存对话框。不会移动已有文件或改写 Redis 工作目录。观测缓存仍为每变量 1200 点、全局 64MiB 的固定工程上限。"));}
        if(page==6){field(form,page,"logs.maxRows","诊断显示保留行数",{},100,5000);field(form,page,"logs.level","诊断显示级别",{"all","INFO","WARN","ERROR"});column->addWidget(Text("应用后影响日志诊断显示；已有日志文件不清理。应用日志与 DEMO 事件分组，抓包、RTT 与协议诊断未接入。"));}
        if(page==7){auto* filter=new QLineEdit;filter->setObjectName("SettingsShortcutSearch");filter->setPlaceholderText(T("搜索命令"));column->addWidget(filter);m_shortcuts=new QTableWidget; m_shortcuts->setObjectName("SettingsShortcuts");m_shortcuts->setColumnCount(3);m_shortcuts->setHorizontalHeaderLabels({T("命令"),T("快捷键"),T("动作")});m_shortcuts->horizontalHeader()->setStretchLastSection(true);m_shortcuts->setEditTriggers(QAbstractItemView::NoEditTriggers);m_shortcuts->setRowCount(commands->Commands().size());int r=0;for(const auto& c:commands->Commands()){m_shortcuts->setItem(r,0,new QTableWidgetItem((c.action?c.action->text():T(c.title.toUtf8().constData()))+"\n"+c.id));auto* edit=new QKeySequenceEdit(QKeySequence(commands->Shortcut(c)));edit->setObjectName("Shortcut_"+c.id);m_shortcuts->setCellWidget(r,1,edit);auto* save=new QPushButton(T("应用"));m_shortcuts->setCellWidget(r,2,save);connect(save,&QPushButton::clicked,this,[this,edit,id=c.id]{QString error;if(m_commands->Rebind(id,edit->keySequence().toString(QKeySequence::PortableText),&error))m_status->setText(T("快捷键已应用。"));else m_status->setText(T("快捷键未应用：冲突或由编辑器拥有。")+' '+error);});++r;}connect(filter,&QLineEdit::textChanged,this,[this](const QString& text){for(int row=0;row<m_shortcuts->rowCount();++row)m_shortcuts->setRowHidden(row,!m_shortcuts->item(row,0)->text().contains(text,Qt::CaseInsensitive));});column->addWidget(m_shortcuts);auto* reset=new QPushButton(T("恢复快捷键默认"));column->addWidget(reset);connect(reset,&QPushButton::clicked,this,[this]{m_commands->Reset();int r=0;for(const auto& c:m_commands->Commands()){static_cast<QKeySequenceEdit*>(m_shortcuts->cellWidget(r++,1))->setKeySequence(QKeySequence(m_commands->Shortcut(c)));}});column->addWidget(Text("F1 保留帮助；复制、粘贴、撤销、Enter、Space、Esc 与 Tab 由编辑器或当前视图拥有，不能绑定为全局命令。重复及前缀冲突均拒绝。"));}
        if(page==8)column->addWidget(Text("脚本与插件尚未接入。本页面不启动插件、不加载脚本、不执行 Python；没有可用的启用开关。"));
        if(page==9){auto* info=new QLabel(QString("IEC61850Simulator 0.1.0\nQt %1 / Widgets / ADS 5.0.0\nhiredis 1.3.0\n%2\nFILE offline / local DEMO; no device protocol\nQt: LGPL/GPL/commercial; ADS: LGPL-2.1; hiredis: BSD-3-Clause\nthird_party/ licenses; design/ provenance").arg(qVersion(),QString::fromLatin1(__VERSION__)));info->setObjectName("SettingsAbout");info->setTextFormat(Qt::PlainText);info->setTextInteractionFlags(Qt::TextSelectableByMouse|Qt::TextSelectableByKeyboard);info->setWordWrap(true);column->addWidget(info);}
        if(page==0||page==2||(page>=3&&page<=6)){auto* buttons=new QHBoxLayout;auto* apply=new QPushButton(T("应用本组"));apply->setObjectName("SettingsApply_"+QString::number(page));auto* reset=new QPushButton(T("恢复本组默认"));buttons->addWidget(apply);buttons->addWidget(reset);column->addLayout(buttons);connect(apply,&QPushButton::clicked,this,[this,page]{Apply(page);});connect(reset,&QPushButton::clicked,this,[this,page]{Reset(page);});}
        column->addStretch();auto* scroll=new QScrollArea;scroll->setWidgetResizable(true);scroll->setMinimumSize(0,0);scroll->setWidget(body);m_pages->addWidget(scroll);
    }
    auto* mainColumn=new QVBoxLayout;row->addLayout(mainColumn);mainColumn->addWidget(m_status);row->removeWidget(m_pages);mainColumn->insertWidget(0,m_pages,1);connect(m_categories,&QListWidget::currentRowChanged,m_pages,&QStackedWidget::setCurrentIndex);m_categories->setCurrentRow(0);m_dirty.clear();Status();
}
QVariant SettingsView::Value(QWidget* w) const{if(auto* c=qobject_cast<QComboBox*>(w))return c->currentText();if(auto* c=qobject_cast<QCheckBox*>(w))return c->isChecked();if(auto* s=qobject_cast<QSpinBox*>(w))return s->value();return static_cast<QLineEdit*>(w)->text();}
void SettingsView::SetValue(QWidget* w,const QVariant& value){const QSignalBlocker block(w);if(auto* c=qobject_cast<QComboBox*>(w))c->setCurrentText(value.toString());else if(auto* c=qobject_cast<QCheckBox*>(w))c->setChecked(value.toBool());else if(auto* s=qobject_cast<QSpinBox*>(w))s->setValue(value.toInt());else static_cast<QLineEdit*>(w)->setText(value.toString());}
void SettingsView::Status(){m_status->setText(m_dirty.isEmpty()?T("没有待应用的设置。 "):T("有待应用的设置；切换分类保留草稿。"));}
void SettingsView::Apply(int page){QVariantMap values;for(auto it=m_fields.cbegin();it!=m_fields.cend();++it)if(m_groups[it.key()]==page)values[it.key()]=Value(it.value());QString error;if(!m_settings->ApplyGroup(Groups[page],values,&error)){m_status->setText(T("设置未应用。")+' '+error);return;}m_dirty.remove(page);Status();}
void SettingsView::Reset(int page){if(page==0){m_settings->SetTheme("dark");m_settings->SetLanguage("zh");}const auto defaults=AppSettings::Defaults();for(auto it=m_fields.cbegin();it!=m_fields.cend();++it)if(m_groups[it.key()]==page)SetValue(it.value(),defaults.value(it.key()));m_dirty.insert(page);Status();}
bool SettingsView::CanLeave(){if(m_dirty.isEmpty())return true;const auto answer=QMessageBox::question(this,T("待应用设置"),T("离开设置前，应用所有待应用组还是放弃草稿？"),QMessageBox::Apply|QMessageBox::Discard|QMessageBox::Cancel);if(answer==QMessageBox::Cancel)return false;if(answer==QMessageBox::Apply){const auto dirty=m_dirty;for(const int page:dirty)Apply(page);return m_dirty.isEmpty();}for(auto it=m_fields.cbegin();it!=m_fields.cend();++it)SetValue(it.value(),m_settings->Option(it.key()));m_dirty.clear();Status();return true;}
void SettingsView::Retranslate(){for(int i=0;i<10;++i)m_categories->item(i)->setText(T(Categories[i]));for(auto* label:findChildren<QLabel*>()){const auto source=label->property("SettingsText").toByteArray();if(!source.isEmpty())label->setText(T(source.constData()));}Status();}
void SettingsView::changeEvent(QEvent* e){QWidget::changeEvent(e);if(e->type()==QEvent::LanguageChange)Retranslate();}
}
