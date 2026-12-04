#pragma once
#include <QObject>
#include <QTextEdit>
#include "UiText.hpp"
class QWidget;
class QTextEdit;
namespace iec61850sim {
inline void UiSetHtml(QTextEdit* edit,const QString& html){edit->setProperty("UiHumanDocument",true);edit->setProperty("UiAuthoredHtml",html);const auto rendered=UiHumanMarkup(html);edit->setProperty("UiRenderedHtml",rendered);edit->setHtml(rendered);}
class UiLiveTranslations final:public QObject {
public:
    explicit UiLiveTranslations(QObject* parent=nullptr);
    void ApplyAll();
protected:bool eventFilter(QObject*,QEvent*) override;
private:void Apply(QWidget*);bool m_applying=false;
};
}
