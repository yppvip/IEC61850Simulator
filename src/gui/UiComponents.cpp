#include "UiText.hpp"
#include "UiComponents.hpp"
#include "ThemeTokens.hpp"
#include <QEvent>
#include <QFontDatabase>
#include <QPushButton>
#include <QVBoxLayout>

namespace iec61850sim {
namespace {
void StyleBadge(QLabel& label,QColor color)
{
    const auto tokens=ThemeTokens::Current();
    color=ThemeTokens::ReadableInk(color,tokens.panel);
    const auto css=QString("QLabel { color:%1; background:%2; border:1px solid %1; border-radius:3px; padding:2px 6px; }")
        .arg(color.name(),tokens.panel.name());
    if(label.styleSheet()!=css) label.setStyleSheet(css);
    label.setAccessibleName(label.text());
}
}
UiSourceBadge::UiSourceBadge(Source source,QWidget* parent):QLabel(parent),m_source(source)
{
    QFont font("Consolas");font.setStyleHint(QFont::Monospace);font.setPixelSize(11);setFont(font);
    setSizePolicy(QSizePolicy::Minimum,QSizePolicy::Fixed);setAlignment(Qt::AlignCenter);Refresh();
}
void UiSourceBadge::Refresh()
{
    const auto t=ThemeTokens::Current();
    const QStringList names={"FILE","DERIVED","SIM","LIVE · --","DEMO"};
    const QList<QColor> colors={t.file,t.derived,t.simulation,t.offline,t.warning};
    setText(names[int(m_source)]); StyleBadge(*this,colors[int(m_source)]);
}
void UiSourceBadge::changeEvent(QEvent* event)
{
    QLabel::changeEvent(event);
    if(event->type()==QEvent::PaletteChange || event->type()==QEvent::LanguageChange) Refresh();
}
UiStatusBadge::UiStatusBadge(Status status,QWidget* parent):QLabel(parent),m_status(status)
{
    setSizePolicy(QSizePolicy::Minimum,QSizePolicy::Fixed);setAlignment(Qt::AlignCenter);Refresh();
}
void UiStatusBadge::Refresh()
{
    const auto t=ThemeTokens::Current();
    const QStringList names={UiText("就绪"),UiText("旧值"),UiText("受限"),UiText("失败"),UiText("离线")};
    const QStringList marks={"● ","~ ","△ ","× ","○ "};
    const QList<QColor> colors={t.live,t.warning,t.warning,t.error,t.offline};
    setText(marks[int(m_status)]+names[int(m_status)]); StyleBadge(*this,colors[int(m_status)]);
}
void UiStatusBadge::changeEvent(QEvent* event)
{
    QLabel::changeEvent(event);
    if(event->type()==QEvent::PaletteChange || event->type()==QEvent::LanguageChange) Refresh();
}
UiEmptyState::UiEmptyState(QWidget* parent):QWidget(parent)
{
    auto* layout=new QVBoxLayout(this);
    m_title=new QLabel(this); m_description=new QLabel(this); m_description->setWordWrap(true);
    m_description->setProperty("role","secondary"); m_action=new QPushButton(this);
    layout->addWidget(m_title); layout->addWidget(m_description); layout->addWidget(m_action,0,Qt::AlignLeft); Retranslate();
}
void UiEmptyState::Retranslate()
{
    m_title->setText(UiText("尚未选择对象")); m_description->setText(UiText("选择文件或对象后显示同一快照中的依据。"));
    m_action->setText(UiText("选择对象"));
}
void UiEmptyState::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event); if(event->type()==QEvent::LanguageChange) Retranslate();
}
}
