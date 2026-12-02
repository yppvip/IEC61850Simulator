#pragma once
#include "SimulationService.hpp"
#include <QWidget>
#include <QTimer>
class QLabel;
class QComboBox;
class QCheckBox;
class QLineEdit;
class QStackedWidget;
class QPushButton;
namespace iec61850sim {
QString SimulationText(const char*);
QString SimulationReason(const QString&);
class TypedValueEditor final:public QWidget {
    Q_OBJECT
public:
    explicit TypedValueEditor(QWidget* parent=nullptr);
    void SetField(const SimulationField&);
    SimulationCommit Command() const;
    QString Draft() const;
    bool Dirty() const {return m_dirty;}
signals:
    void Submit(const iec61850sim::SimulationCommit&);
protected:
    void changeEvent(QEvent*) override;
private:
    void Validate();
    void Edited();
    void Retranslate();
    SimulationField m_field;
    bool m_loading=false,m_dirty=false;
    QLabel *m_target,*m_validation;
    QStackedWidget* m_inputs;
    QComboBox *m_bool,*m_enum,*m_validity;
    QLineEdit* m_text;
    QCheckBox *m_test,*m_operatorBlocked,*m_oscillatory,*m_soft,*m_precision,*m_override;
    QPushButton* m_submit;
    QTimer m_delay;
};
}
