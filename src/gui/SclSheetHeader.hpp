#pragma once
#include <QFrame>
class QLabel; class QPushButton;
namespace iec61850sim {
class SclSheetHeader final : public QFrame {
    Q_OBJECT
public:
    SclSheetHeader(const QString& title,const char* backName,QWidget* parent);
    QPushButton* BackButton() const { return m_back; }
    QLabel* StatusLabel() const { return m_status; }
    void SetSource(const QString& source);
    void SetStatus(const QString& status);
protected:
    void changeEvent(QEvent*) override;
private:
    void Retranslate();
    QString m_titleSource;
    QLabel* m_heading;
    QLabel *m_source,*m_status;
    QPushButton* m_back;
};
}
