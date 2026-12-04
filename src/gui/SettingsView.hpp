#pragma once
#include <QWidget>
#include <QHash>
#include <QSet>
#include <QVariant>
class QListWidget;class QStackedWidget;class QLabel;class QTableWidget;
namespace iec61850sim {
class AppSettings;class UiCommandRegistry;
class SettingsView final:public QWidget {
    Q_OBJECT
public:
    SettingsView(AppSettings*,UiCommandRegistry*,QWidget* parent=nullptr);
    bool CanLeave();
signals:
    void LayoutPreset(const QString&);
protected:
    void changeEvent(QEvent*) override;
private:
    void Apply(int page);void Reset(int page);void Status();void Retranslate();
    QVariant Value(QWidget*) const;void SetValue(QWidget*,const QVariant&);
    AppSettings* m_settings;UiCommandRegistry* m_commands;
    QListWidget* m_categories;QStackedWidget* m_pages;QLabel* m_status;
    QHash<QString,QWidget*> m_fields;QHash<QString,int> m_groups;
    QSet<int> m_dirty;QTableWidget* m_shortcuts;
};
}
