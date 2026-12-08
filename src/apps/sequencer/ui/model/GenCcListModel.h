#pragma once

#include "Config.h"

#include "RoutableListModel.h"

#include "model/GenTrack.h"

class GenTrackEngine;

// Sequence page of a Gen CC track: the 14 knobs in five sections (F1-F5):
// value, CC number, preset, random amount, and the lane of a knob (phase,
// slew) with the lane rate and evolution of the track.
class GenCcListModel : public RoutableListModel {
public:
    enum Section {
        Value,
        Number,
        Preset,
        Amount,
        Lane,
        SectionCount
    };

    static const char *sectionName(int section) {
        static const char *names[SectionCount] = { "VALUE", "CC#", "PRESET", "RANDOM", "LANE" };
        return (section >= 0 && section < SectionCount) ? names[section] : "";
    }

    void setTrack(GenTrack &track) { _track = &track; }

    int section() const { return _section; }
    void setSection(int section) { _section = clamp(section, 0, int(SectionCount) - 1); }

    // knob of the selected row in the knob sections, the lane knob else
    int knob(int row) const { return _section == Lane ? _laneKnob : row; }

    // knob whose value was edited last (-1: none), then -1 again: the page
    // asks the engine to send it
    int takeTouchedKnob() {
        int knob = _touched;
        _touched = -1;
        return knob;
    }

    virtual int rows() const override {
        return _section == Lane ? LaneRows : GenTrack::KnobCount;
    }

    virtual int columns() const override {
        return 2;
    }

    virtual void cell(int row, int column, StringBuilder &str) const override {
        if (_section == Lane) {
            laneCell(row, column, str);
            return;
        }
        if (column == 0) {
            str("Knob %d", row + 1);
            return;
        }
        switch (_section) {
        case Value:
            str("%s%d", _track->knobPreset(row) ? "P " : "", _track->knobValue(row));
            break;
        case Number:
            str("CC %d", _track->knobCc(row));
            break;
        case Preset:
            str(_track->knobPreset(row) ? "On" : "Off");
            break;
        case Amount:
            str("%+d", _track->knobAmount(row));
            break;
        default:
            break;
        }
    }

    virtual void edit(int row, int column, int value, bool shift) override {
        if (column != 1) {
            return;
        }
        int step = shift ? 10 : 1;
        switch (_section) {
        case Value:
            _track->setKnobValue(row, _track->knobValue(row) + value * step);
            _touched = row;
            break;
        case Number:
            _track->setKnobCc(row, _track->knobCc(row) + value * step);
            break;
        case Preset:
            _track->setKnobPreset(row, value > 0);
            break;
        case Amount:
            _track->setKnobAmount(row, _track->knobAmount(row) + value * step);
            break;
        case Lane:
            switch (row) {
            case 0: _laneKnob = clamp(_laneKnob + value, 0, GenTrack::KnobCount - 1); break;
            case 1: _track->setKnobPhase(_laneKnob, _track->knobPhase(_laneKnob) + value); break;
            case 2: _track->setKnobSlew(_laneKnob, _track->knobSlew(_laneKnob) + value * step); break;
            case 3: _track->setCcEvolution(_track->ccEvolution() + value * step); break;
            case 4: _track->setCcRate(_track->ccRate() + value); break;
            }
            break;
        default:
            break;
        }
    }

    virtual Routing::Target routingTarget(int row) const override {
        return Routing::Target::None;
    }

private:
    static constexpr int LaneRows = 5;

    void laneCell(int row, int column, StringBuilder &str) const {
        static const char *names[LaneRows] = { "Knob", "Phase", "Slew", "Evolution", "Rate" };
        if (column == 0) {
            str(names[row]);
            return;
        }
        switch (row) {
        case 0: str("%d", _laneKnob + 1); break;
        case 1: str("%d", _track->knobPhase(_laneKnob)); break;
        case 2: str("%d%%", _track->knobSlew(_laneKnob)); break;
        case 3: str("%d%%", _track->ccEvolution()); break;
        case 4: {
            gen_track_t gen;
            gen_track_init(&gen);
            GenSequence::printValueOf(gen, GEN_P_DIVISION, _track->ccRate(), str);
            break;
        }
        }
    }

    GenTrack *_track = nullptr;
    int _section = Value;
    int _laneKnob = 0;
    int _touched = -1;
};
