#include "AppSettings.hpp"
#include "ThemeManager.hpp"
#include "ThemeTokens.hpp"
#include "UiComponentGallery.hpp"
#include "UiComponents.hpp"
#include "UiIcons.hpp"
#include "SclTableInteraction.hpp"
#include <AutoHideDockContainer.h>
#include <DockManager.h>
#include <DockWidget.h>
#include <FloatingDockContainer.h>
#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QHeaderView>
#include <QLineEdit>
#include <QMainWindow>
#include <QScopeGuard>
#include <QSettings>
#include <QTableView>
#include <QTemporaryDir>
#include <QVBoxLayout>
#include <QtTest>

using namespace iec61850sim;
class UiFoundationTest final : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase()
    {
        QVERIFY(m_settings.isValid());
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,m_settings.path());
        QSettings::setPath(QSettings::IniFormat,QSettings::SystemScope,m_settings.path());
    }
    void ThemeStateAndCopy_data()
    {
        QTest::addColumn<QString>("theme");QTest::addColumn<QString>("language");
        QTest::newRow("dark-zh")<<QString("dark")<<QString("zh");
        QTest::newRow("light-zh")<<QString("light")<<QString("zh");
        QTest::newRow("dark-en")<<QString("dark")<<QString("en");
        QTest::newRow("light-en")<<QString("light")<<QString("en");
    }
    void ThemeStateAndCopy()
    {
        QFETCH(QString,theme);QFETCH(QString,language);
        AppSettings settings;QVERIFY(settings.SetTheme(theme));QVERIFY(settings.SetLanguage(language));
        ThemeManager themes(settings);
        QMainWindow host;host.resize(1280,800);
        auto* manager=new ads::CDockManager(&host);
        auto* gallery=new UiComponentGallery(settings);
        auto* center=new ads::CDockWidget(manager,"Foundations");center->setWidget(gallery);manager->setCentralWidget(center);
        auto* inspector=new ads::CDockWidget(manager,"FILE / Inspector");
        auto* panel=new QWidget;auto* panelLayout=new QVBoxLayout(panel);
        panelLayout->addWidget(new UiSourceBadge(UiSourceBadge::File),0,Qt::AlignLeft);
        auto* field=new QLabel("DEMO_IED/LD0/MMXU1.PhV.phsA\nFILE · read-only synthetic identity");field->setWordWrap(true);
        panelLayout->addWidget(field);panelLayout->addStretch();inspector->setWidget(panel);
        manager->addDockWidget(ads::RightDockWidgetArea,inspector);
        host.setWindowIcon(UiIcon("app"));host.show();QVERIFY(QTest::qWaitForWindowExposed(&host));
        auto* table=gallery->Table();auto* model=table->model();
        const QPersistentModelIndex selected=model->index(1,1);
        table->setCurrentIndex(selected);table->scrollTo(selected);
        QTRY_VERIFY(table->rowHeight(1)>2*table->fontMetrics().height());
        const auto value=selected.data(SclTableInteraction::FullValueRole).toString();
        const auto oldClipboard=QApplication::clipboard()->text();
        const auto restoreClipboard=qScopeGuard([&]{QApplication::clipboard()->setText(oldClipboard);});
        table->setFocus();QTest::keyClick(table,Qt::Key_C,Qt::ControlModifier);
        QCOMPARE(QApplication::clipboard()->text(),value);
        auto* draft=gallery->findChild<QLineEdit*>("UiDraft");QVERIFY(draft);draft->setText("unsaved synthetic draft");
        QVERIFY(settings.SetTheme(theme=="dark" ? "light":"dark"));
        QVERIFY(settings.SetLanguage(language=="zh" ? "en":"zh"));
        QCOMPARE(table->model(),model);QCOMPARE(table->currentIndex(),QModelIndex(selected));QCOMPARE(draft->text(),"unsaved synthetic draft");
        QVERIFY(settings.SetTheme(theme));QVERIFY(settings.SetLanguage(language));
        QTRY_COMPARE(model->headerData(1,Qt::Horizontal).toString(),language=="en" ? "Full description":QStringLiteral("完整描述"));
        for(auto* status:gallery->findChildren<UiStatusBadge*>())
            if(language=="en") QVERIFY(!status->text().contains(QStringLiteral("旧值")) && !status->text().contains(QStringLiteral("失败")));
        AppSettings reloaded;QCOMPARE(reloaded.Theme(),theme);QCOMPARE(reloaded.Language(),language);
        QVERIFY(!settings.SetTheme("invalid"));QVERIFY(!settings.SetLanguage("invalid"));
        QCOMPARE(settings.Theme(),theme);QCOMPARE(settings.Language(),language);
        const qreal dpr=host.devicePixelRatioF();
        for(const auto& name : {"app","module-scl-analysis","module-model-read","module-ied-sim","module-monitor","module-observe","module-diagnostics","module-settings","module-help"}) {
            const auto raster=UiIcon(name).pixmap(QSize(20,20),dpr);
            QVERIFY(!raster.isNull());QCOMPARE(raster.width(),qCeil(20*dpr));
        }
        const auto output=qEnvironmentVariable("IEC61850_T121_OUTPUT");
        const auto capture=[&](QWidget& widget,const QString& name){
            if(output.isEmpty())return;
            QVERIFY(QDir().mkpath(output));
            QVERIFY(widget.grab().save(output+'/'+QString::fromUtf8(QTest::currentDataTag())+'-'+name+".png"));
        };
        draft->setFocus();capture(host,"1280x800");
        host.resize(1600,1000);QCoreApplication::processEvents();capture(host,"1600x1000");
        inspector->setFloating();QTRY_VERIFY(inspector->isFloating());
        auto* floating=inspector->dockContainer()->floatingWidget();QVERIFY(floating);
        floating->resize(420,220);QCoreApplication::processEvents();
        QTRY_COMPARE(floating->palette().color(QPalette::Window),ThemeTokens::Current().base);
        capture(*floating,"floating");
        qInfo()<<"T121"<<theme<<language<<host.size()<<dpr<<"copy/state/embedded-icons/floating passed";
    }
private:
    QTemporaryDir m_settings;
};
QTEST_MAIN(UiFoundationTest)
#include "UiFoundationTest.moc"
