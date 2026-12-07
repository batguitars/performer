#pragma once

#include "Config.h"

#include "RoutableListModel.h"

#include "model/Project.h"
#include "model/GenTrack.h"

// Gen sequence page: the generator parameters of the selected pattern in
// five sections (F1-F5): Rhythm, Pitch, Voice, Repeat, Groove. The flags
// parameter is shown as separate switches (mono, down, tail).
class GenSequenceListModel : public RoutableListModel {
public:
    enum Section {
        Rhythm,
        Pitch,
        Voice,
        Repeat,
        Groove,
        SectionCount
    };

    static const char *sectionName(int section) {
        static const char *names[SectionCount] = { "RHYTHM", "PITCH", "VOICE", "REPEAT", "GROOVE" };
        return (section >= 0 && section < SectionCount) ? names[section] : "";
    }

    void setTrack(Project &project, GenTrack &track) {
        _project = &project;
        _track = &track;
    }

    int section() const { return _section; }
    void setSection(int section) { _section = clamp(section, 0, int(SectionCount) - 1); }

    virtual int rows() const override {
        int count = 0;
        while (count < MaxRows && items()[count].name) {
            ++count;
        }
        return count;
    }

    virtual int columns() const override {
        return 2;
    }

    virtual void cell(int row, int column, StringBuilder &str) const override {
        const auto &item = items()[row];
        if (column == 0) {
            str(item.name);
            return;
        }
        if (item.flag) {
            bool on = sequence().param(GEN_P_FLAGS) & item.flag;
            str(on ? item.on : item.off);
            return;
        }
        auto target = GenTrack::routingTarget(item.param);
        if (target != Routing::Target::None && _track->isRouted(target)) {
            _track->printRouted(str, target);
            sequence().printValue(item.param, _track->routedValue(item.param), str);
        } else {
            sequence().printParam(item.param, str);
        }
    }

    virtual void edit(int row, int column, int value, bool shift) override {
        if (column != 1) {
            return;
        }
        const auto &item = items()[row];
        auto &seq = sequence();
        if (item.flag) {
            int flags = seq.param(GEN_P_FLAGS);
            seq.setParam(GEN_P_FLAGS, value > 0 ? (flags | item.flag) : (flags & ~item.flag));
            return;
        }
        auto target = GenTrack::routingTarget(item.param);
        if (target != Routing::Target::None && _track->isRouted(target)) {
            return; // the route sets the value
        }
        seq.editParam(item.param, value, shift);
    }

    virtual Routing::Target routingTarget(int row) const override {
        const auto &item = items()[row];
        return item.flag ? Routing::Target::None : GenTrack::routingTarget(item.param);
    }

private:
    struct Item {
        const char *name;
        uint8_t param;      // gen_param_t
        uint8_t flag;       // != 0: a bit of GEN_P_FLAGS
        const char *off;
        const char *on;
    };

    static constexpr int MaxRows = 12;

    const Item *items() const {
        static const Item sections[SectionCount][MaxRows + 1] = {
            {   // Rhythm
                { "Steps",          GEN_P_STEPS },
                { "Pulses",         GEN_P_PULSES },
                { "Rotate",         GEN_P_ROTATE },
                { "Division",       GEN_P_DIVISION },
                { "Velocity",       GEN_P_VELOCITY },
                { "Sustain",        GEN_P_SUSTAIN },
                { nullptr }
            },
            {   // Pitch
                { "Notes",          GEN_P_NUM_PITCHES },
                { "Note 1",         GEN_P_PITCH0 + 0 },
                { "Note 2",         GEN_P_PITCH0 + 1 },
                { "Note 3",         GEN_P_PITCH0 + 2 },
                { "Note 4",         GEN_P_PITCH0 + 3 },
                { "Note 5",         GEN_P_PITCH0 + 4 },
                { "Note 6",         GEN_P_PITCH0 + 5 },
                { "Note 7",         GEN_P_PITCH0 + 6 },
                { "Note 8",         GEN_P_PITCH0 + 7 },
                { "Scale",          GEN_P_SCALE },
                { "Root",           GEN_P_ROOT },
                { "Transpose",      GEN_P_TRANSPOSE },
                { nullptr }
            },
            {   // Voice
                { "Style",          GEN_P_STYLE },
                { "Play",           GEN_P_FLAGS, GEN_FLAG_MONO, "Poly", "Mono" },
                { "Direction",      GEN_P_FLAGS, GEN_FLAG_DOWN, "Up", "Down" },
                { "Voicing",        GEN_P_VOICING },
                { "Phrase",         GEN_P_PHRASE },
                { "Range",          GEN_P_RANGE },
                { "Phrase Bars",    GEN_P_PHRASE_BARS },
                { nullptr }
            },
            {   // Repeat
                { "Repeats",        GEN_P_REPEATS },
                { "Time",           GEN_P_REP_DIVISION },
                { "Ramp",           GEN_P_RAMP },
                { "Pace",           GEN_P_PACE },
                { "Overlap",        GEN_P_FLAGS, GEN_FLAG_TAIL, "Choke", "Tail" },
                { nullptr }
            },
            {   // Groove
                { "Groove",         GEN_P_GROOVE },
                { "Accent",         GEN_P_ACCENT },
                { "Groove Bars",    GEN_P_GROOVE_BARS },
                { "Timing",         GEN_P_TIMING },
                { "Timing Mult",    GEN_P_TIMING_MULT },
                { "Delay",          GEN_P_DELAY },
                { "Probability",    GEN_P_PROBABILITY },
                { "Prob. Phase",    GEN_P_PROB_PHASE },
                { nullptr }
            },
        };
        return sections[_section];
    }

    GenSequence &sequence() const {
        return _track->sequence(_project->selectedPatternIndex());
    }

    Project *_project = nullptr;
    GenTrack *_track = nullptr;
    int _section = Rhythm;
};
