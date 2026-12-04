#include "TypedValueEditor.hpp"
#include "AppSettings.hpp"
#include <QAbstractButton>
#include <QComboBox>
#include <QCoreApplication>
#include <QCheckBox>
#include <QEvent>
#include <QFormLayout>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QStackedWidget>
#include <QVBoxLayout>
namespace iec61850sim {
QString SimulationText(const char* source){return UiTimeCaption(QCoreApplication::translate("iec61850sim::UiSimulation",source));}
QString SimulationReason(const QString& reason) {
    static const QHash<QString,const char*> messages{
        {"read-only-or-unknown-type","类型未知或当前字段只读。"},{"invalid-value","输入尚不完整或不符合字段类型。"},
        {"enum-item-required","请选择声明的枚举项。"},{"integer-out-of-range","整数超出基本类型硬范围。"},
        {"nonfinite-or-unrepresentable","拒绝非有限数或该类型无法表示的数值。"},
        {"stale-field-revision","字段已变化；请重载当前值后再提交。"},{"forced-manual-confirmation-required","字段已强制锁定，手动替换需要明确确认。"},
        {"soft-threshold-confirmation-required","超出工程软阈值，需要确认并记录。"},{"precision-confirmation-required","实际提交精度有变化，请先确认预览。"},
        {"demo-client-write-denied","已拒绝模拟客户端请求：策略关闭或实例未运行。"},{"lifecycle-busy-or-faulted","实例正在转换状态或处于故障，请先处理生命周期。"},
        {"instance-or-field-missing","请先选择有效实例与字段。"},{"applied","已提交到本地演示内存。"},
        {"invalid-demo-stream-configuration","演示配置无效：请检查标识、APPID、多播 MAC、VLAN 及数值范围。"},
        {"invalid-demo-replay","需要 schemaVersion=1、source=DEMO 及非空回放点列表。"},
        {"invalid-replay-point","回放时间须有序、处于 0–600000ms，值须为字符串。"},
        {"unknown-replay-field","回放包含未交付的字段。"},
        {"replay-needs-valid-normalized-values-within-thresholds","回放只接受类型有效、已规范化且不超软阈值的值。"},
        {"replay-budget-or-instance","无有效实例或回放超过 64KiB。"},{"duplicate-batch-key","本批同一字段只能提交一次。"}
    };
    return messages.contains(reason)?SimulationText(messages.value(reason)):reason;
}
TypedValueEditor::TypedValueEditor(QWidget* parent):QWidget(parent) {
    setObjectName("TypedValueEditor");auto* layout=new QVBoxLayout(this);layout->setContentsMargins(0,0,0,0);
    m_target=new QLabel; m_target->setObjectName("TypedTarget");m_target->setTextFormat(Qt::PlainText);m_target->setWordWrap(true);m_target->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);layout->addWidget(m_target);
    m_inputs=new QStackedWidget;layout->addWidget(m_inputs);
    m_text=new QLineEdit;m_text->setObjectName("TypedText");m_text->setMaxLength(2048);m_text->setMinimumHeight(28);m_inputs->addWidget(m_text);
    m_bool=new QComboBox;m_bool->setObjectName("TypedBoolean");m_bool->addItems({"false","true"});m_bool->setMinimumHeight(28);m_inputs->addWidget(m_bool);
    m_enum=new QComboBox;m_enum->setObjectName("TypedEnum");m_enum->setProperty("UiRawChoices",true);m_enum->setMinimumHeight(28);m_inputs->addWidget(m_enum);
    auto* quality=new QWidget;auto* form=new QFormLayout(quality);form->setContentsMargins(0,0,0,0);
    m_validity=new QComboBox;m_validity->setObjectName("TypedValidity");m_validity->addItems({"good","questionable","invalid","reserved"});form->addRow("validity",m_validity);
    m_test=new QCheckBox("test");m_operatorBlocked=new QCheckBox("operatorBlocked");m_oscillatory=new QCheckBox("oscillatory");
    m_test->setObjectName("TypedQualityTest");m_operatorBlocked->setObjectName("TypedQualityBlocked");m_oscillatory->setObjectName("TypedQualityOscillatory");
    for(auto* flag:{m_test,m_operatorBlocked,m_oscillatory}){flag->setMinimumHeight(28);form->addRow(flag);}m_inputs->addWidget(quality);
    m_validation=new QLabel;m_validation->setObjectName("TypedValidation");m_validation->setWordWrap(true);m_validation->setTextFormat(Qt::PlainText);m_validation->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);layout->addWidget(m_validation);
    m_soft=new QCheckBox;m_soft->setObjectName("TypedConfirmSoft");m_precision=new QCheckBox;m_precision->setObjectName("TypedConfirmPrecision");m_override=new QCheckBox;m_override->setObjectName("TypedOverrideForced");
    for(auto* flag:{m_soft,m_precision,m_override}){flag->setMinimumHeight(28);layout->addWidget(flag);connect(flag,&QCheckBox::toggled,this,&TypedValueEditor::Validate);}
    m_submit=new QPushButton;m_submit->setObjectName("TypedSubmit");m_submit->setMinimumHeight(28);layout->addWidget(m_submit,0,Qt::AlignLeft);
    m_delay.setSingleShot(true);m_delay.setInterval(150);connect(&m_delay,&QTimer::timeout,this,&TypedValueEditor::Validate);
    connect(m_text,&QLineEdit::textEdited,this,&TypedValueEditor::Edited);connect(m_text,&QLineEdit::returnPressed,m_submit,&QPushButton::click);
    for(auto* combo:{m_bool,m_enum,m_validity})connect(combo,&QComboBox::currentIndexChanged,this,&TypedValueEditor::Edited);
    for(auto* flag:{m_test,m_operatorBlocked,m_oscillatory})connect(flag,&QCheckBox::toggled,this,&TypedValueEditor::Edited);
    connect(m_submit,&QPushButton::clicked,this,[this]{Validate();if(m_submit->isEnabled())emit Submit(Command());});Retranslate();
}
void TypedValueEditor::SetField(const SimulationField& field) {
    m_loading=true;m_delay.stop();m_field=field;m_dirty=false;
    m_text->setText(field.initialized?field.value:QString());m_bool->setCurrentIndex(field.value=="true"?1:0);
    m_enum->clear();m_enum->addItems(field.spec.enumValues);m_enum->setCurrentIndex(m_enum->findText(field.value));
    const auto quality=QJsonDocument::fromJson(field.value.toUtf8()).object();m_validity->setCurrentText(quality["validity"].toString("good"));
    m_test->setChecked(quality["test"].toBool());m_operatorBlocked->setChecked(quality["operatorBlocked"].toBool());m_oscillatory->setChecked(quality["oscillatory"].toBool());
    m_inputs->setCurrentIndex(field.spec.bType=="BOOLEAN"?1:field.spec.bType=="ENUM"?2:field.spec.bType=="QUALITY_DTO"?3:0);
    m_inputs->setFixedHeight(qMax(28,m_inputs->currentWidget()->sizeHint().height()));m_inputs->setEnabled(field.spec.writable);m_soft->setChecked(false);m_precision->setChecked(false);m_override->setChecked(false);
    m_loading=false;Validate();
}
QString TypedValueEditor::Draft() const {
    if(m_field.spec.bType=="BOOLEAN")return m_bool->currentText();if(m_field.spec.bType=="ENUM")return m_enum->currentText();
    if(m_field.spec.bType=="QUALITY_DTO")return QString::fromUtf8(QJsonDocument(QJsonObject{{"validity",m_validity->currentText()},{"test",m_test->isChecked()},{"operatorBlocked",m_operatorBlocked->isChecked()},{"oscillatory",m_oscillatory->isChecked()}}).toJson(QJsonDocument::Compact));
    return m_text->text();
}
SimulationCommit TypedValueEditor::Command() const {return {m_field.key,Draft(),m_field.revision,m_soft->isChecked(),m_precision->isChecked(),m_override->isChecked()};}
void TypedValueEditor::Edited() {
    if(m_loading)return;m_dirty=true;m_soft->setChecked(false);m_precision->setChecked(false);m_override->setChecked(false);m_submit->setEnabled(false);m_delay.start();
}
void TypedValueEditor::Validate() {
    if(m_loading)return;const auto result=ValidateTypedValue(m_field.spec,Draft());
    m_target->setText("DEMO · SIM · "+m_field.key+" · "+m_field.spec.bType+" · revision "+QString::number(m_field.revision));
    m_soft->setVisible(result.softExceeded);m_precision->setVisible(result.precisionChanged);m_override->setVisible(m_field.forced);
    m_validation->setText((result.valid?SimulationText("实际提交值："):SimulationText("不可提交："))+(result.valid?result.normalized:SimulationReason(result.reason))
        +'\n'+SimulationText("150ms 仅验证草稿；确认或 Enter 才写入。单位不自动换算。"));
    m_submit->setEnabled(result.valid&&(!result.softExceeded||m_soft->isChecked())&&(!result.precisionChanged||m_precision->isChecked())&&(!m_field.forced||m_override->isChecked()));
}
void TypedValueEditor::Retranslate(){m_soft->setText(SimulationText("确认超出工程软阈值并记录"));m_precision->setText(SimulationText("确认按预览精度提交"));m_override->setText(SimulationText("本次手动替换强制值，仍保留强制锁"));m_submit->setText(SimulationText("确认提交"));Validate();}
void TypedValueEditor::changeEvent(QEvent* e){QWidget::changeEvent(e);if(e->type()==QEvent::LanguageChange)Retranslate();}
}
