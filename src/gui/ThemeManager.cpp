#include "ThemeManager.hpp"
#include "ThemeTokens.hpp"
#include "UiIcons.hpp"
#include "AppSettings.hpp"
#include "UiLiveTranslations.hpp"
#include "UiText.hpp"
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
#include <QPointer>

namespace iec61850sim {
UiTranslator::UiTranslator()
{
    InitializeUiResources();
    for(const auto* path:{":/ui/Ui_en.json",":/ui/Legacy_en.json"}){QFile file(path);
    if(file.open(QIODevice::ReadOnly)) {
        const auto data=QJsonDocument::fromJson(file.readAll()).object();
        for(auto it=data.begin();it!=data.end();++it) m_messages.insert(it.key(),it.value().toString());
    }}
}
QString UiTranslator::translate(const char* context,const char* source,const char*,int) const
{
    // Scoped authored UI captions, including the legacy presentation; raw fields never enter here.
    if(!QString::fromUtf8(context).startsWith("iec61850sim::Ui")) return {};
    return m_messages.value(QString::fromUtf8(source));
}
ThemeManager::ThemeManager(AppSettings& settings,QObject* parent):QObject(parent)
{
    setObjectName("UiThemeManager");
    InitializeUiResources();
    m_live=new UiLiveTranslations(this);
    QApplication::setStyle("Fusion");
    ads::CDockManager::setConfigFlag(ads::CDockManager::DisableStylesheet,true);
    auto font=qApp->font();
    const auto families=QFontDatabase::families();
    font.setFamily(families.contains("Microsoft YaHei UI") ? "Microsoft YaHei UI" : "Segoe UI");
    font.setPixelSize(13); qApp->setFont(font);
    connect(&settings,&AppSettings::ThemeChanged,this,&ThemeManager::ApplyTheme);
    connect(&settings,&AppSettings::LanguageChanged,this,&ThemeManager::ApplyLanguage);
    connect(&settings,&AppSettings::OptionsChanged,this,&ThemeManager::ApplyOptions);
    ApplyTheme(settings.Theme()); ApplyLanguage(settings.Language());
    ApplyOptions();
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
    QStringList compact;
    for(const auto* id:{"SettingsView","ObservationView","SimulationView","MonitoringView","ModelReadView"})compact<<QString("#%1 QLineEdit, #%1 QComboBox, #%1 QPushButton, #%1 QToolButton").arg(id);
    if(UiOption("appearance.density")=="compact")css+='\n'+compact.join(',')+" { padding-left:3px; padding-right:3px; border-radius:2px; }";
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
    QVector<QPointer<QWidget>> widgets;for(auto* widget:QApplication::topLevelWidgets())widgets.append(widget);
    for(const auto& widget:widgets)if(widget)QCoreApplication::sendEvent(widget,&change);
    m_live->ApplyAll();
    emit Changed();
}
void ThemeManager::ApplyOptions(){
    auto font=qApp->font();font.setPixelSize(UiOption("appearance.fontPixels").toInt());qApp->setFont(font);
    qApp->setProperty("UiDensity",UiOption("appearance.density"));
    for(auto* widget:QApplication::allWidgets())if(auto* editor=qobject_cast<QPlainTextEdit*>(widget)){auto code=editor->font();code.setPixelSize(UiOption("appearance.fontPixels").toInt());editor->setFont(code);}
    ApplyTheme(qApp->property("UiTheme").toString());
    QEvent change(QEvent::LanguageChange);QVector<QPointer<QWidget>> widgets;for(auto* widget:QApplication::topLevelWidgets())widgets.append(widget);for(const auto& widget:widgets)if(widget)QCoreApplication::sendEvent(widget,&change);m_live->ApplyAll();
    emit Changed();
}
}
