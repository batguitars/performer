#pragma once

#include "Calibration.h"
#include "Serialize.h"

#include "core/utils/StringBuilder.h"

#include <cstdint>

class Settings {
public:
    // Version 2: screensaver timeout
    static constexpr uint32_t Version = 2;

    enum class Screensaver : uint8_t {
        Off,
        Min1,
        Min5,
        Min10,
        Min30,
        Min60,
        Last
    };

    static constexpr Screensaver DefaultScreensaver = Screensaver::Min10;

    static const char *Filename;

    Settings();

    const Calibration &calibration() const { return _calibration; }
          Calibration &calibration()       { return _calibration; }

    // screensaver

    Screensaver screensaver() const { return _screensaver; }
    void setScreensaver(Screensaver screensaver) {
        _screensaver = Screensaver(clamp(int(screensaver), 0, int(Screensaver::Last) - 1));
    }

    void editScreensaver(int value, bool shift) {
        setScreensaver(Screensaver(int(_screensaver) + value));
    }

    void printScreensaver(StringBuilder &str) const {
        switch (_screensaver) {
        case Screensaver::Off:      str("Off"); break;
        case Screensaver::Min1:     str("1 min"); break;
        case Screensaver::Min5:     str("5 min"); break;
        case Screensaver::Min10:    str("10 min"); break;
        case Screensaver::Min30:    str("30 min"); break;
        case Screensaver::Min60:    str("60 min"); break;
        case Screensaver::Last:     break;
        }
    }

    // idle time in minutes before the screensaver starts, 0 = never
    int screensaverMinutes() const {
        switch (_screensaver) {
        case Screensaver::Off:      return 0;
        case Screensaver::Min1:     return 1;
        case Screensaver::Min5:     return 5;
        case Screensaver::Min10:    return 10;
        case Screensaver::Min30:    return 30;
        case Screensaver::Min60:    return 60;
        case Screensaver::Last:     break;
        }
        return 0;
    }

    void clear();

    void write(VersionedSerializedWriter &writer) const;
    bool read(VersionedSerializedReader &reader);

    void writeToFlash() const;
    bool readFromFlash();

private:
    Calibration _calibration;
    Screensaver _screensaver;
};
