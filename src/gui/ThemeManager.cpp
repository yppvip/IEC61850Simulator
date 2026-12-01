#include "ThemeManager.hpp"
#include "ThemeTokens.hpp"
#include "UiIcons.hpp"
#include "AppSettings.hpp"
#include <DockManager.h>
#include <QApplication>
#include <QFile>
#include <QEvent>
#include <QFontDatabase>
#include <QJsonDocument>
#include <QJsonObject>
#include <QWidget>
#include <QPlainTextEdit>
#include <QSyntaxHighlighter>

namespace iec61850sim {
UiTranslator::UiTranslator()
{
    InitializeUiResources();
    QFile file(":/ui/Ui_en.json");
    if(file.open(QIODevice::ReadOnly)) {
        const auto data=QJsonDocument::fromJson(file.readAll()).object();
        for(auto it=data.begin();it!=data.end();++it) m_messages.insert(it.key(),it.value().toString());
    }
}
QString UiTranslator::translate(const char* context,const char* source,const char*,int) const
{
    // Translate the new foundation only; protocol/machine fields never enter here.
    if(!QString::fromUtf8(context).startsWith("iec61850sim::Ui")) return {};
    return m_messages.value(QString::fromUtf8(source));
}
ThemeManager::ThemeManager(AppSettings& settings,QObject* parent):QObject(parent)
{
    setObjectName("UiThemeManager");
    InitializeUiResources();
    QApplication::setStyle("Fusion");
    ads::CDockManager::setConfigFlag(ads::CDockManager::DisableStylesheet,true);
    auto font=qApp->font();
    const auto families=QFontDatabase::families();
    font.setFamily(families.contains("Microsoft YaHei UI") ? "Microsoft YaHei UI" : "Segoe UI");
    font.setPixelSize(13); qApp->setFont(font);
    connect(&settings,&AppSettings::ThemeChanged,this,&ThemeManager::ApplyTheme);
    connect(&settings,&AppSettings::LanguageChanged,this,&ThemeManager::ApplyLanguage);
    ApplyTheme(settings.Theme()); ApplyLanguage(settings.Language());
}
ThemeManager::~ThemeManager() { qApp->removeTranslator(&m_translator); }
void ThemeManager::ApplyTheme(const QString& theme)
{
    qApp->setProperty("UiTheme",theme=="light" ? "light" : "dark");
    qApp->setProperty("UiThemeActive",true);
    const auto t=ThemeTokens::Current();
    qApp->setPalette(t.Palette());
    QFile file(":/ui/App.qss"); file.open(QIODevice::ReadOnly);
    auto css=QString::fromUtf8(file.readAll());
    const QList<QPair<QString,QColor>> colors={{"base",t.base},{"panel",t.panel},{"raised",t.raised},{"sunken",t.sunken},
        {"border",t.border},{"strong",t.strong},{"text",t.text},{"secondary",t.secondary},{"muted",t.muted},
        {"accent",t.accent},{"error",t.error},{"selection",t.Palette().color(QPalette::Highlight)}};
    for(const auto& color:colors) css.replace('@'+color.first,color.second.name());
    qApp->setStyleSheet(css);
    // ADS managers already alive when previewing also use the application theme.
    for(auto* widget:QApplication::allWidgets()) {
        if(qobject_cast<ads::CDockManager*>(widget)) widget->setStyleSheet({});
        if(auto* editor=qobject_cast<QPlainTextEdit*>(widget))
            for(auto* highlighter:editor->document()->findChildren<QSyntaxHighlighter*>()) highlighter->rehighlight();
    }
    emit Changed();
}
void ThemeManager::ApplyLanguage(const QString& language)
{
    qApp->setProperty("UiLanguage",language=="en" ? "en" : "zh");
    qApp->removeTranslator(&m_translator);
    if(language=="en") qApp->installTranslator(&m_translator);
    // Re-translate existing widgets now; retain every document, draft and model.
    QEvent change(QEvent::LanguageChange);
    for(auto* widget:QApplication::allWidgets()) QCoreApplication::sendEvent(widget,&change);
    emit Changed();
}
}
