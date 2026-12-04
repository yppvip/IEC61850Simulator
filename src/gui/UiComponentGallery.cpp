#include "UiText.hpp"
#include "UiComponentGallery.hpp"
#include "AppSettings.hpp"
#include "UiComponents.hpp"
#include "UiIcons.hpp"
#include "SclTableInteraction.hpp"
#include <QComboBox>
#include <QEvent>
#include <QGridLayout>
#include <QGroupBox>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QStandardItemModel>
#include <QTableView>
#include <QToolButton>
#include <QVBoxLayout>

namespace iec61850sim {
UiComponentGallery::UiComponentGallery(AppSettings& settings,QWidget* parent):QWidget(parent),m_settings(settings)
{
    setObjectName("UiComponentGallery");
    auto* outer=new QVBoxLayout(this); outer->setContentsMargins(12,12,12,12); outer->setSpacing(8);
    m_title=new QLabel(this); auto titleFont=m_title->font(); titleFont.setPixelSize(16); titleFont.setBold(true); m_title->setFont(titleFont); outer->addWidget(m_title);
    auto* bar=new QHBoxLayout; m_themeLabel=new QLabel; m_languageLabel=new QLabel;
    m_theme=new QComboBox; m_theme->setObjectName("UiThemeChoice");
    m_language=new QComboBox; m_language->setObjectName("UiLanguageChoice");
    bar->addWidget(m_themeLabel);bar->addWidget(m_theme);bar->addSpacing(16);bar->addWidget(m_languageLabel);bar->addWidget(m_language);bar->addStretch();outer->addLayout(bar);
    auto* icons=new QHBoxLayout;
    for(const auto& name : {"app","module-scl-analysis","module-model-read","module-ied-sim","module-monitor","module-observe","module-diagnostics","module-settings","module-help"}) {
        auto* button=new QToolButton; button->setIcon(UiIcon(name));button->setIconSize({20,20});button->setToolTip(name);button->setAccessibleName(name);
        button->setCheckable(true); if(QString(name)=="module-scl-analysis")button->setChecked(true);icons->addWidget(button);
    }
    icons->addStretch();outer->addLayout(icons);
    m_states=new QGroupBox;auto* states=new QHBoxLayout(m_states);
    states->addWidget(new UiSourceBadge(UiSourceBadge::File));states->addWidget(new UiSourceBadge(UiSourceBadge::Derived));
    states->addWidget(new UiSourceBadge(UiSourceBadge::Simulation));states->addWidget(new UiSourceBadge(UiSourceBadge::Demo));
    states->addWidget(new UiStatusBadge(UiStatusBadge::Stale));states->addWidget(new UiStatusBadge(UiStatusBadge::Failed));states->addWidget(new UiStatusBadge(UiStatusBadge::Limited));states->addStretch();outer->addWidget(m_states);
    m_controls=new QGroupBox;auto* controls=new QGridLayout(m_controls);
    for(int column=0;column<3;++column)controls->setColumnStretch(column,1);
    m_evidence=new QPushButton;m_working=new QPushButton;m_disabled=new QPushButton;
    m_evidence->setIcon(UiIcon("module-scl-analysis"));m_working->setEnabled(false);m_disabled->setEnabled(false);
    controls->addWidget(m_evidence,0,0);controls->addWidget(m_working,0,1);controls->addWidget(m_disabled,0,2);
    auto* draft=new QLineEdit("DEMO_IED/LD0/MMXU1.PhV");draft->setObjectName("UiDraft");draft->setAccessibleName("Synthetic draft / 合成草稿");controls->addWidget(draft,1,0,1,2);
    auto* invalid=new QLineEdit("2147483648");invalid->setProperty("invalid",true);invalid->setAccessibleName("Invalid INT32 preview");controls->addWidget(invalid,1,2);
    m_error=new QLabel;controls->addWidget(m_error,2,0,1,3);outer->addWidget(m_controls);
    m_table=new QTableView;m_table->setObjectName("UiPreviewTable");m_model=new QStandardItemModel(3,3,m_table);m_table->setModel(m_model);
    for(int row=0;row<3;++row) {
        const QStringList values={QString("DEMO_IED/LD0/MMXU1.PhV.phs%1.cVal.mag.f").arg(QChar('A'+row)),UiText("本地合成的完整描述 / Complete synthetic description. ").repeated(4+row),"FILE"};
        for(int col=0;col<3;++col){const auto index=m_model->index(row,col);m_model->setData(index,values[col]);m_model->setData(index,values[col],SclTableInteraction::FullValueRole);}
    }
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);m_table->setColumnWidth(0,300);m_table->setColumnWidth(1,430);m_table->setColumnWidth(2,90);
    m_table->horizontalHeader()->setStretchLastSection(true);m_table->verticalHeader()->setMinimumSectionSize(26);
    auto* interaction=new SclTableInteraction(m_table);interaction->SetEnabled(true);
    outer->addWidget(m_table,1);outer->addWidget(new UiEmptyState);
    m_notice=new QLabel;m_notice->setWordWrap(true);m_notice->setProperty("role","secondary");outer->addWidget(m_notice);
    Retranslate();
    connect(m_theme,&QComboBox::activated,this,[this](int row){if(!m_settings.SetTheme(row==0 ? "dark":"light"))m_error->setText(UiText("设置保存失败，当前设置未应用"));});
    connect(m_language,&QComboBox::activated,this,[this](int row){if(!m_settings.SetLanguage(row==0 ? "zh":"en"))m_error->setText(UiText("设置保存失败，当前设置未应用"));});
}
void UiComponentGallery::Retranslate()
{
    m_title->setText(UiText("界面基础组件"));m_themeLabel->setText(UiText("主题"));m_languageLabel->setText(UiText("语言"));
    const QSignalBlocker theme(m_theme),language(m_language);
    m_theme->clear();m_theme->addItems({UiText("深色"),UiText("浅色")});m_theme->setCurrentIndex(m_settings.Theme()=="light");
    m_language->clear();m_language->addItems({UiText("中文"),UiText("英文")});m_language->setCurrentIndex(m_settings.Language()=="en");
    m_states->setTitle(UiText("来源与状态"));m_controls->setTitle(UiText("按钮与字段"));
    m_evidence->setText(UiText("查看依据"));m_working->setText(UiText("操作中…"));m_disabled->setText(UiText("后台未接入"));
    m_error->setText(UiText("输入超出类型范围，请修改数值"));m_error->setAccessibleName(m_error->text());
    m_model->setHorizontalHeaderLabels({UiText("原始引用"),UiText("完整描述"),UiText("来源")});
    m_notice->setText(UiText("仅组件演示，不建立协议连接"));
}
void UiComponentGallery::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);if(event->type()==QEvent::LanguageChange)Retranslate();
}
}
