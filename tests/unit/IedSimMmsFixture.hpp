#pragma once

#include "iedsim/IedSimMmsService.hpp"
#include <QCoreApplication>
#include <QEventLoop>
#include <QTimer>

namespace IedSimMmsFixture {
using namespace iec61850sim;
using namespace iec61850sim::iedsim;
inline const QString Root = QStringLiteral(IED_SIM_FIXTURE_DIR);
inline const QString Setpoint = QStringLiteral("LAB_DOMAIN/GGIO1$SP$Set1$setMag$f");
inline const QString QualityKey = QStringLiteral("LAB_DOMAIN/GGIO1$ST$Ind1$q");
inline const QString StatusKey = QStringLiteral("LAB_DOMAIN/GGIO1$ST$Ind1$stVal");
inline const QString Report = QStringLiteral("LAB_DOMAIN/LLN0$ReportControl$Events$1");

inline CompileResult CompileFile(const QString& path, const Target& target = {"LAB_IED", "AP1", {}})
{
    SclAnalysisService scl;
    QEventLoop loop;
    QObject::connect(&scl, &SclAnalysisService::Changed, &loop, [&] {
        if (scl.state() != SclAnalysisService::State::Loading) loop.quit();
    });
    QTimer deadline;
    deadline.setSingleShot(true);
    QObject::connect(&deadline, &QTimer::timeout, &loop, &QEventLoop::quit);
    scl.Open(path);
    if (scl.state() == SclAnalysisService::State::Loading) {
        deadline.start(10'000);
        loop.exec();
    }
    return Compile(scl.snapshot(), target);
}

inline Scenario Scene(const Model& model, quint16 port)
{
    Scenario scene;
    scene.identity = model.identity;
    scene.sourceFile = model.snapshot->path;
    scene.name = QStringLiteral("Loopback test");
    scene.loopbackPort = port;
    return scene;
}
}
