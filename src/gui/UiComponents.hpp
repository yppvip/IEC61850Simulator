#pragma once
#include <QLabel>
#include <QWidget>

class QPushButton;
namespace iec61850sim {
class UiSourceBadge final : public QLabel
{
public:
    enum Source { File,Derived,Simulation,LiveNotConnected,Demo };
    explicit UiSourceBadge(Source source,QWidget* parent=nullptr);
protected:
    void changeEvent(QEvent* event) override;
private:
    void Refresh();
    Source m_source;
};
class UiStatusBadge final : public QLabel
{
    Q_OBJECT
public:
    enum Status { Ready,Stale,Limited,Failed,Offline };
    explicit UiStatusBadge(Status status,QWidget* parent=nullptr);
protected:
    void changeEvent(QEvent* event) override;
private:
    void Refresh();
    Status m_status;
};
class UiEmptyState final : public QWidget
{
    Q_OBJECT
public:
    explicit UiEmptyState(QWidget* parent=nullptr);
    QPushButton* Action() const { return m_action; }
protected:
    void changeEvent(QEvent* event) override;
private:
    void Retranslate();
    QLabel *m_title,*m_description;
    QPushButton* m_action;
};
}
