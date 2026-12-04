#include "UiText.hpp"
#include "SclSheetHeader.hpp"
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>
#include <QCoreApplication>
#include <QEvent>

namespace iec61850sim {
SclSheetHeader::SclSheetHeader(const QString& title,const char* backName,QWidget* parent) : QFrame(parent) {
    m_titleSource=title;
    setObjectName("SclSheetHeader"); setFrameShape(QFrame::StyledPanel);
    setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    auto* layout=new QVBoxLayout(this); layout->setContentsMargins(8,6,8,6); layout->setSpacing(4);
    auto* row=new QHBoxLayout; auto* heading=m_heading=new QLabel(title,this);
    heading->setObjectName("SclSheetTitle"); heading->setTextFormat(Qt::PlainText); heading->setWordWrap(true);
    auto font=heading->font(); font.setBold(true); heading->setFont(font);
    heading->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    m_back=new QPushButton(UiText("返回来源"),this); m_back->setObjectName(backName); m_back->setMinimumHeight(28);
    row->addWidget(heading,1); row->addWidget(m_back); layout->addLayout(row);
    m_source=new QLabel(this); m_source->setObjectName("SclSheetSource");
    m_status=new QLabel(this); m_status->setObjectName("SclSheetStatus");
    for(auto* label:{m_source,m_status}) {
        label->setTextFormat(Qt::PlainText); label->setWordWrap(true);
        label->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred); layout->addWidget(label);
    }
    SetSource(UiText("FILE · 尚未选择来源"));
    Retranslate();
}
void SclSheetHeader::Retranslate() {
    m_heading->setText(QCoreApplication::translate("iec61850sim::UiSclSheet",m_titleSource.toUtf8().constData()));
    m_back->setText(QCoreApplication::translate("iec61850sim::UiSclSheet","返回来源"));
}
void SclSheetHeader::changeEvent(QEvent* event) {
    QFrame::changeEvent(event); if(event->type()==QEvent::LanguageChange) Retranslate();
}
void SclSheetHeader::SetSource(const QString& source) { m_source->setText(source); m_source->setToolTip(source); }
void SclSheetHeader::SetStatus(const QString& status) { m_status->setText(status); }
}
