#pragma once
#include <QObject>
#include <QTranslator>
#include <QHash>

namespace iec61850sim {
class AppSettings;
class UiLiveTranslations;
class UiTranslator final : public QTranslator
{
public:
    UiTranslator();
    QString translate(const char* context,const char* source,const char* disambiguation=nullptr,int n=-1) const override;
    bool isEmpty() const override { return false; }
private:
    QHash<QString,QString> m_messages;
};
class ThemeManager final : public QObject
{
    Q_OBJECT
public:
    explicit ThemeManager(AppSettings& settings,QObject* parent=nullptr);
    ~ThemeManager() override;
    void ApplyTheme(const QString& theme);
    void ApplyLanguage(const QString& language);
    void ApplyOptions();
signals:
    void Changed();
private:
    UiTranslator m_translator;
    UiLiveTranslations* m_live=nullptr;
};
}
