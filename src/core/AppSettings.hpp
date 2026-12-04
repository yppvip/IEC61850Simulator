#pragma once
#include <QObject>
#include <QVariantMap>
#include <QDateTime>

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
    QVariant Option(const QString& key) const;
    bool ApplyGroup(const QString& group,const QVariantMap& values,QString* error=nullptr);
    static QVariantMap Defaults();
    static bool Validate(const QString& key,const QVariant& value);
signals:
    void ThemeChanged(const QString& value);
    void LanguageChanged(const QString& value);
    void OptionsChanged();
private:
    bool Save(const QString& key, const QString& value);
    QString m_theme, m_language;
    QVariantMap m_options;
};
QVariant UiOption(const QString& key);
QString DisplayDateTime(const QDateTime& utc);
QString DisplayTimeZone();
QString DisplayOffsetMetadata();
QString DisplayLocale();
QString UiTimeCaption(QString authoredCaption);
}
