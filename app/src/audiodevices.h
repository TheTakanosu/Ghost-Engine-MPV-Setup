#pragma once

#include <QString>
#include <QVector>

// The sound outputs Windows has (Settings > Playback > Sound output), as
// mpv names them ("wasapi/{endpoint id}"), with the names Windows shows.
namespace audiodevices {

struct Device {
    QString mpvName;   // "wasapi/{0.0.0.00000000}.{...}"
    QString label;     // "Speakers (Realtek(R) Audio)"
};

// The active outputs, Windows' default first.
QVector<Device> list();

// The output picked in Settings ("playback/audioDevice"), for mpv: empty
// when it is the system's default or no longer there (unplugged), so mpv
// plays on the default rather than in silence.
QString chosen();

} // namespace audiodevices
