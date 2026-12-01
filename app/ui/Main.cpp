#include <QApplication>
#include <QMessageBox>
#include <QStatusBar>
#include <QTimer>
#include <QLabel>

#include "ApplicationLogger.hpp"
#include "MainWindow.hpp"
#include "RedisAvailabilityChecker.hpp"
#include "AppSettings.hpp"
#include "ThemeManager.hpp"

int main(int argc, char* argv[])
{
    QApplication application(argc, argv);
    iec61850sim::InstallApplicationLogger();
    iec61850sim::AppSettings settings(&application);
    iec61850sim::ThemeManager theme(settings,&application);

    iec61850sim::MainWindow mainWindow;
    mainWindow.statusBar()->showMessage(QStringLiteral("正在检查 Redis 服务…"));
    auto* redisStatus=new QLabel(QStringLiteral("Redis · 检查中"),mainWindow.statusBar());
    redisStatus->setObjectName("RedisStatus"); mainWindow.statusBar()->setMinimumHeight(24);
    mainWindow.statusBar()->addPermanentWidget(redisStatus);

    iec61850sim::RedisAvailabilityChecker redisChecker(&mainWindow);
    QObject::connect(&redisChecker, &iec61850sim::RedisAvailabilityChecker::StateChanged, &mainWindow,
        [&mainWindow,redisStatus](iec61850sim::RedisConnectionState state, const QString& detail) {
            mainWindow.statusBar()->showMessage(detail);
            using State=iec61850sim::RedisConnectionState;
            redisStatus->setText(state==State::Available ? QStringLiteral("Redis · 可用")
                : state==State::Unavailable ? QStringLiteral("Redis · 不可用")
                : state==State::Starting ? QStringLiteral("Redis · 启动中") : QStringLiteral("Redis · 检查中"));
            redisStatus->setToolTip(detail);
            if (state == iec61850sim::RedisConnectionState::Unavailable)
            {
                QMessageBox::warning(&mainWindow, QStringLiteral("Redis"), QStringLiteral("Redis 数据库不可用"));
            }
        });
    mainWindow.show();
    QTimer::singleShot(0, &redisChecker, &iec61850sim::RedisAvailabilityChecker::Start);
    return application.exec();
}
