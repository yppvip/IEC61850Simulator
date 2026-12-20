#include <QApplication>
#include <QMessageBox>
#include <QStatusBar>
#include <QTimer>
#include <QLabel>
#include <QSettings>

#include "ApplicationLogger.hpp"
#include "MainWindow.hpp"
#include "RedisAvailabilityChecker.hpp"
#include "AppSettings.hpp"
#include "ThemeManager.hpp"
#include "UiText.hpp"

int main(int argc, char* argv[])
{
    QApplication application(argc, argv);
    const auto testSettings = qEnvironmentVariable("IEC61850_TEST_SETTINGS_DIR");
    if (!testSettings.isEmpty()) {
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, testSettings);
        QSettings::setPath(QSettings::IniFormat, QSettings::SystemScope, testSettings);
    }
    iec61850sim::InstallApplicationLogger();
    iec61850sim::AppSettings settings(&application);
    iec61850sim::ThemeManager theme(settings,&application);

    iec61850sim::MainWindow mainWindow;
    mainWindow.statusBar()->showMessage(iec61850sim::UiText("正在检查 Redis 服务…"));
    auto* redisStatus=new QLabel(iec61850sim::UiText("Redis · 检查中"),mainWindow.statusBar());
    redisStatus->setObjectName("RedisStatus"); mainWindow.statusBar()->setMinimumHeight(24);
    mainWindow.statusBar()->addPermanentWidget(redisStatus);

    iec61850sim::RedisAvailabilityChecker redisChecker(&mainWindow);
    auto lastState=iec61850sim::RedisConnectionState::Checking;
    QString lastDetail;
    const auto refreshStatus=[&]{using State=iec61850sim::RedisConnectionState;redisStatus->setText(iec61850sim::UiText(lastState==State::Available ? "Redis · 可用" : lastState==State::Unavailable ? "Redis · 不可用" : lastState==State::Starting ? "Redis · 启动中" : "Redis · 检查中"));redisStatus->setToolTip(iec61850sim::UiHuman(lastDetail));if(!lastDetail.isEmpty())mainWindow.statusBar()->showMessage(iec61850sim::UiHuman(lastDetail));};
    QObject::connect(&theme,&iec61850sim::ThemeManager::Changed,&mainWindow,refreshStatus);
    QObject::connect(&redisChecker, &iec61850sim::RedisAvailabilityChecker::StateChanged, &mainWindow,
        [&](iec61850sim::RedisConnectionState state, const QString& detail) {
            lastState=state;lastDetail=detail;refreshStatus();
            if (state == iec61850sim::RedisConnectionState::Unavailable)
            {
                QMessageBox::warning(&mainWindow, QStringLiteral("Redis"), iec61850sim::UiText("Redis 数据库不可用"));
            }
        });
    mainWindow.show();
    QTimer::singleShot(0, &redisChecker, &iec61850sim::RedisAvailabilityChecker::Start);
    return application.exec();
}
