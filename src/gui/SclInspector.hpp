#pragma once
#include <QTabWidget>
#include <array>

class QStackedWidget;
namespace iec61850sim {
enum class InspectorPage { Properties, Evidence, Source, Units };

// Only this widget maps semantic pages to physical tabs. History stores the
// semantic page; context changes replace content, never the four tabs.
class SclInspector final : public QTabWidget {
    Q_OBJECT
public:
    explicit SclInspector(QWidget* parent = nullptr);
    InspectorPage CurrentPage() const;
    void SetPage(InspectorPage page);
    QStackedWidget* PageStack(InspectorPage page) const;
    void ShowContent(InspectorPage page, QWidget* content);
    void ShowEmpty(InspectorPage page);
protected:
    void changeEvent(QEvent*) override;
private:
    void Retranslate();
    std::array<QStackedWidget*, 4> m_pages;
};
}
