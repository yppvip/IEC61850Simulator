#pragma once
#include <QObject>

namespace iec61850sim {
// Local UI preferences only. Never changes Redis or SCL source configuration.
class AppSettings final : public QObject
{
    Q_OBJECT
public:
    explicit AppSettings(QObject* parent = nullptr);
    QString Theme() const { return m_theme; }
    QString Language() const { return m_language; }
    bool SetTheme(const QString& value);
    bool SetLanguage(const QString& value);
signals:
    void ThemeChanged(const QString& value);
    void LanguageChanged(const QString& value);
private:
    bool Save(const QString& key, const QString& value);
    QString m_theme, m_language;
};
}
