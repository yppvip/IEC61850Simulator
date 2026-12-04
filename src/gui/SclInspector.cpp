#include "UiText.hpp"
#include "SclInspector.hpp"
#include <QLabel>
#include <QStackedWidget>
#include <QCoreApplication>
#include <QEvent>

namespace iec61850sim {
SclInspector::SclInspector(QWidget* parent) : QTabWidget(parent) {
    setObjectName("SclInspector"); setMinimumSize(0,0);
    setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Ignored);
    for (size_t i=0; i<m_pages.size(); ++i) {
        auto* stack = m_pages[i] = new QStackedWidget(this);
        stack->setMinimumSize(0,0); stack->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Ignored);
        auto* empty = new QLabel(UiText("请选择一条记录；当前尚未取得内容。"),stack);
        empty->setWordWrap(true); empty->setAlignment(Qt::AlignTop | Qt::AlignLeft); empty->setMargin(8);
        empty->setObjectName("SclInspectorEmpty"); stack->addWidget(empty);
        addTab(stack,{});
    }
    Retranslate();
}
void SclInspector::Retranslate() {
    const char* titles[]={"属性","依据","原文","单位"};
    for(size_t i=0;i<m_pages.size();++i) {
        setTabText(indexOf(m_pages[i]),QCoreApplication::translate("iec61850sim::UiSclInspector",titles[i]));
        auto* empty=qobject_cast<QLabel*>(m_pages[i]->widget(0));
        empty->setText(QCoreApplication::translate("iec61850sim::UiSclInspector","请选择一条记录；当前尚未取得内容。"));
    }
}
void SclInspector::changeEvent(QEvent* event) {
    QTabWidget::changeEvent(event); if(event->type()==QEvent::LanguageChange) Retranslate();
}
QStackedWidget* SclInspector::PageStack(InspectorPage page) const { return m_pages.at(size_t(page)); }
InspectorPage SclInspector::CurrentPage() const {
    for (size_t i=0; i<m_pages.size(); ++i) if (currentWidget()==m_pages[i]) return InspectorPage(i);
    return InspectorPage::Properties;
}
void SclInspector::SetPage(InspectorPage page) { setCurrentWidget(PageStack(page)); }
void SclInspector::ShowEmpty(InspectorPage page) { PageStack(page)->setCurrentIndex(0); }
void SclInspector::ShowContent(InspectorPage page,QWidget* content) {
    auto* stack=PageStack(page);
    if(stack->indexOf(content)<0) stack->addWidget(content);
    stack->setCurrentWidget(content);
}
}
