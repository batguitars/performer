#pragma once

#include "Config.h"

#include "RoutableListModel.h"

#include "model/Project.h"
#include "model/GenTrack.h"

class GenTrackEngine;

// Sequence page of a Gen CC track: the 14 knobs in five sections (F1-F5):
// value, CC number, preset, random amount, and the lane of a knob (phase,
// slew) with the lane rate and evolution of the track. Shift + F1: Steps,
// the step locks of the pattern: its steps and division (they clock the
// steps), the step edited and the knob values locked to it.
class GenCcListModel : public RoutableListModel {
public:
    enum Section {
        Value,
        Number,
        Preset,
        Amount,
        Lane,
        Steps,
        SectionCount
    };

    static constexpr int FirstShiftSection = Steps;

    static const char *sectionName(int section) {
        static const char *names[SectionCount] = { "VALUE", "CC#", "PRESET", "RANDOM", "LANE", "STEPS" };
        return (section >= 0 && section < SectionCount) ? names[section] : "";
    }

    void setTrack(Project &project, GenTrack &track) {
        _project = &project;
        _track = &track;
        _lockStep = -1; // belongs to the pattern edited before
    }

    int section() const { return _section; }
    void setSection(int section) { _section = clamp(section, 0, int(SectionCount) - 1); }

    GenSequence &sequence() const {
        return _track->sequence(_project->selectedPatternIndex());
    }

    // Steps section: step whose knob values are edited, -1: none
    int lockStep() const { return _lockStep; }
    void setLockStep(int step) { _lockStep = clamp(step, -1, int(sequence().gen().steps) - 1); }

    // result of the last edit (the page shows a message), then Ok again;
    // needStep: a knob was turned without a step selected
    GenSequence::EditResult takeEditResult() {
        auto result = _editResult;
        _editResult = GenSequence::EditResult::Ok;
        return result;
    }
    bool takeNeedStep() {
        bool need = _needStep;
        _needStep = false;
        return need;
    }

    // knob of the selected row in the knob sections, the lane knob else
    int knob(int row) const {
        if (_section == Steps) {
            return row >= StepsRows ? row - StepsRows : -1;
        }
        return _section == Lane ? _laneKnob : row;
    }

    // knob whose value was edited last (-1: none), then -1 again: the page
    // asks the engine to send it
    int takeTouchedKnob() {
        int knob = _touched;
        _touched = -1;
        return knob;
    }

    virtual int rows() const override {
        if (_section == Steps) {
            return StepsRows + GenTrack::KnobCount;
        }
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
        if (_section == Steps) {
            stepsCell(row, column, str);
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
        case Steps:
            editSteps(row, value, shift);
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
    static constexpr int StepsRows = 3; // steps, division, lock step

    void stepsCell(int row, int column, StringBuilder &str) const {
        static const char *names[StepsRows] = { "Steps", "Division", "Lock Step" };
        const auto &seq = sequence();
        if (column == 0) {
            if (row < StepsRows) {
                str(names[row]);
            } else {
                str("Knob %d", row - StepsRows + 1);
            }
            return;
        }
        switch (row) {
        case 0: seq.printParam(GEN_P_STEPS, str); break;
        case 1: seq.printParam(GEN_P_DIVISION, str); break;
        case 2:
            if (_lockStep < 0) {
                str("Off");
            } else {
                str("%d", _lockStep + 1);
            }
            break;
        default: {
            int value;
            if (_lockStep >= 0 && seq.ccLock(_lockStep, row - StepsRows, value)) {
                str("%d", value);
            } else {
                str("-");
            }
            break;
        }
        }
    }

    // a knob row: the value locked to the step, from the knob's own value
    // when not locked yet; below 0 removes the lock
    void editSteps(int row, int value, bool shift) {
        auto &seq = sequence();
        switch (row) {
        case 0:
            seq.editParam(GEN_P_STEPS, value, shift);
            setLockStep(_lockStep);
            break;
        case 1:
            seq.setParam(GEN_P_DIVISION, clamp(seq.param(GEN_P_DIVISION) + value, 0, GEN_DIV_FREE - 1));
            break;
        case 2:
            setLockStep(_lockStep + value);
            break;
        default: {
            int knob = row - StepsRows;
            if (_lockStep < 0) {
                _needStep = true;
                return;
            }
            int locked;
            if (!seq.ccLock(_lockStep, knob, locked)) {
                locked = _track->knobValue(knob);
            }
            _editResult = seq.setCcLock(_lockStep, knob, clamp(locked + value * (shift ? 10 : 1), -1, 127));
            _touched = knob;
            break;
        }
        }
    }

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

    Project *_project = nullptr;
    GenTrack *_track = nullptr;
    int _section = Value;
    int _laneKnob = 0;
    int _touched = -1;
    int _lockStep = -1;
    bool _needStep = false;
    GenSequence::EditResult _editResult = GenSequence::EditResult::Ok;
};
