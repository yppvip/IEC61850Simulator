#pragma once
#include <QWidget>
class QComboBox;
class QLabel;
class QGroupBox;
class QPushButton;
class QStandardItemModel;
class QTableView;
namespace iec61850sim {
class AppSettings;
class UiComponentGallery final : public QWidget
{
    Q_OBJECT
public:
    explicit UiComponentGallery(AppSettings& settings,QWidget* parent=nullptr);
    QTableView* Table() const { return m_table; }
protected:
    void changeEvent(QEvent* event) override;
private:
    void Retranslate();
    AppSettings& m_settings;
    QComboBox *m_theme,*m_language;
    QLabel *m_title,*m_themeLabel,*m_languageLabel,*m_notice,*m_error;
    QGroupBox *m_states,*m_controls;
    QPushButton *m_evidence,*m_working,*m_disabled;
    QStandardItemModel* m_model;
    QTableView* m_table;
};
}
