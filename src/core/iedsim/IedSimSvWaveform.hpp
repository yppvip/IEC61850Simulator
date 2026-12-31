#pragma once

#include <QMap>
#include <QString>

namespace iec61850sim::iedsim {

struct SvWaveform {
    enum class Mode { Fixed, Peak, Rms };
    Mode mode = Mode::Fixed;
    QString unit;
    double unitsPerCode = 0;
    double amplitude = 0;
    double phaseDegrees = 0;
    int quality = 0;

    bool valid() const;
    double peak() const;
    double at(quint64 sample) const;
};

using SvSettings = QMap<QString, SvWaveform>;

} // namespace iec61850sim::iedsim
