#pragma once

#include "Config.h"

#include "RoutableListModel.h"

#include "model/Project.h"
#include "model/GenTrack.h"

// Gen sequence page: the generator parameters of the selected pattern in
// sections: F1-F5 Rhythm, Pitch, Voice, Repeat, Groove; Shift + F1-F3
// Steps, Cycle, Random. The flags parameter is shown as separate switches
// (mono, down, tail).
//
// Edit target: with a cycle slot or a lock step selected, the parameter rows
// show and change the values of that slot / step ('*': the target has its
// own value); else the pattern's own values.
class GenSequenceListModel : public RoutableListModel {
public:
    enum Section {
        Rhythm,
        Pitch,
        Voice,
        Repeat,
        Groove,
        Steps,
        Cycle,
        Random,
        SectionCount
    };

    static constexpr int FirstShiftSection = Steps;

    static const char *sectionName(int section) {
        static const char *names[SectionCount] = { "RHYTHM", "PITCH", "VOICE", "REPEAT", "GROOVE", "STEPS", "CYCLE", "RANDOM" };
        return (section >= 0 && section < SectionCount) ? names[section] : "";
    }

    // what the step keys do (outside of the Cycle and Random sections)
    enum class KeyMode : uint8_t { Pulse, Lock, Retrig, Clear, Last };
    // what the step keys do with the cycle slots (Cycle section)
    enum class CycleAction : uint8_t { Edit, Mute, Clear, Copy, Last };

    static const char *keyModeName(KeyMode mode) {
        static const char *names[] = { "Pulse", "Lock", "Retrig", "Clear" };
        return names[int(mode)];
    }

    static const char *cycleActionName(CycleAction action) {
        static const char *names[] = { "Edit", "Mute", "Clear", "Copy" };
        return names[int(action)];
    }

    void setTrack(Project &project, GenTrack &track) {
        _project = &project;
        _track = &track;
        // the target belongs to the sequence edited before
        _target = GenSequence::EditTarget();
        _copySource = -1;
    }

    int section() const { return _section; }
    void setSection(int section) { _section = clamp(section, 0, int(SectionCount) - 1); }

    GenSequence::EditTarget target() const { return _target; }
    void setCycleTarget(int slot) {
        _target = GenSequence::EditTarget();
        _target.cycle = slot;
    }
    void setStepTarget(int step) {
        _target = GenSequence::EditTarget();
        _target.step = step;
    }

    KeyMode keyMode() const { return _keyMode; }
    void setKeyMode(KeyMode mode) { _keyMode = mode; }
    CycleAction cycleAction() const { return _cycleAction; }
    int copySource() const { return _copySource; }
    void setCopySource(int slot) { _copySource = slot; }
    int lane() const { return _lane; }

    // Pitch section: step keys 1-12 are a keyboard of one octave, starting
    // with note 12 * keyOctave() (5: C4)
    static constexpr int KeyOctaveMax = 10;
    int keyOctave() const { return _keyOctave; }
    void setKeyOctave(int octave) { _keyOctave = clamp(octave, 0, KeyOctaveMax); }
    bool isFx() const { return _fx != nullptr; }

    // Pitch section: what the keyboard edits
    enum class KeyTarget : uint8_t { Menu, Scale, Last };
    KeyTarget keyTarget() const { return _keyTarget; }
    void setLane(int lane) { _lane = clamp(lane, 0, GEN_R_COUNT - 1); }

    // result of the last edit (the page shows a message), then Ok again
    // true once after the Hand Pulses row cleared them (the page shows it)
    bool takeHandPulsesCleared() {
        bool cleared = _handPulsesCleared;
        _handPulsesCleared = false;
        return cleared;
    }

    GenSequence::EditResult takeEditResult() {
        auto result = _editResult;
        _editResult = GenSequence::EditResult::Ok;
        return result;
    }

    GenSequence &sequence() const {
        return _track->sequence(_project->selectedPatternIndex());
    }

    // FX track: the notes held (shown instead of the note menu), else nullptr
    void setFxNotes(const gen_fx_t *fx) { _fx = fx; }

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
        switch (item.kind) {
        case Kind::Param:
            if (isFxNote(item)) {
                printFxNote(item, str);
            } else {
                printParam(item, str);
            }
            break;
        case Kind::Flag: {
            if (sequence().hasValueIn(GEN_P_FLAGS, _target)) {
                str("*");
            }
            bool on = sequence().paramIn(GEN_P_FLAGS, _target) & item.flag;
            str(on ? item.on : item.off);
            break;
        }
        case Kind::KeyMode:
            str(keyModeName(_keyMode));
            break;
        case Kind::LockStep:
            printTarget(_target.step, str);
            break;
        case Kind::Cycles:
            str("%d", sequence().numCycles());
            break;
        case Kind::CycleEdit:
            printTarget(_target.cycle, str);
            break;
        case Kind::CycleAction:
            str(cycleActionName(_cycleAction));
            break;
        case Kind::Lane:
            str(gen_random_name(_lane));
            str(gen_random_is_cycle(_lane) ? " (loop)" : " (rate)");
            break;
        case Kind::Amount:
            str("%+d", _track->randomAmount(_lane));
            break;
        case Kind::Phase:
            str("%d", _track->randomPhase(_lane));
            break;
        case Kind::Slew:
            str("%d%%", _track->randomSlew(_lane));
            break;
        case Kind::Evolution:
            str("%d%%", _track->randomEvolution());
            break;
        case Kind::Rate:
            GenSequence::printValueOf(sequence().gen(), GEN_P_DIVISION, _track->randomRate(), str);
            break;
        case Kind::LaneLock:
            str(_track->randomLocked(_lane) ? "On" : "Off");
            break;
        case Kind::Harmony:
            str(isFx() ? "MIDI" : "Turn");
            break;
        case Kind::KeyOctave:
            str("C%d-B%d", _keyOctave - 1, _keyOctave - 1);
            break;
        case Kind::KeyTarget:
            str(_keyTarget == KeyTarget::Menu ? "Note Menu" : "User Scale");
            break;
        case Kind::FreeDiv:
            printTicks(sequence().freeDiv(), sequence().gen().division == GEN_DIV_FREE, str);
            break;
        case Kind::RepFreeDiv:
            printTicks(sequence().repFreeDiv(), sequence().gen().rep_division == GEN_DIV_FREE, str);
            break;
        case Kind::HandPulses: {
            const auto &seq = sequence();
            if (seq.pulsesAdded() == 0 && seq.pulsesRemoved() == 0) {
                str("None");
            } else {
                str("+%d -%d", seq.pulsesAdded(), seq.pulsesRemoved());
            }
            break;
        }
        case Kind::Length: {
            char name[6];
            gen_length_name(sequence().length(), name);
            str(name);
            if (sequence().length() > 4) {
                str(sequence().length() == 5 ? " bar" : " bars");
            } else if (sequence().length() > 0) {
                str(" bar");
            }
            break;
        }
        }
    }

    virtual void edit(int row, int column, int value, bool shift) override {
        if (column != 1) {
            return;
        }
        const auto &item = items()[row];
        auto &seq = sequence();
        switch (item.kind) {
        case Kind::Param: {
            if (isFxNote(item)) {
                return; // the notes come from MIDI in
            }
            auto target = GenTrack::routingTarget(item.param);
            if (_target.own() && target != Routing::Target::None && _track->isRouted(target)) {
                return; // the route sets the value
            }
            _editResult = seq.editParamIn(item.param, value, shift, _target);
            break;
        }
        case Kind::Flag: {
            int flags = seq.paramIn(GEN_P_FLAGS, _target);
            flags = value > 0 ? (flags | item.flag) : (flags & ~item.flag);
            _editResult = seq.setParamIn(GEN_P_FLAGS, flags, _target);
            break;
        }
        case Kind::KeyMode:
            _keyMode = ModelUtils::adjustedEnum(_keyMode, value);
            break;
        case Kind::LockStep:
            setStepTarget(clamp(_target.step + value, -1, seq.gen().steps - 1));
            break;
        case Kind::Cycles:
            seq.setNumCycles(seq.numCycles() + value);
            if (_target.cycle >= seq.numCycles()) {
                setCycleTarget(-1);
            }
            break;
        case Kind::CycleEdit:
            setCycleTarget(clamp(_target.cycle + value, -1, seq.numCycles() - 1));
            break;
        case Kind::CycleAction:
            _cycleAction = ModelUtils::adjustedEnum(_cycleAction, value);
            _copySource = -1;
            break;
        case Kind::Lane:
            setLane(_lane + value);
            break;
        case Kind::Amount:
            _track->setRandomAmount(_lane, clamp(_track->randomAmount(_lane) + value * (shift ? 10 : 1),
                                                 -GEN_RANDOM_AMOUNT_MAX, GEN_RANDOM_AMOUNT_MAX));
            break;
        case Kind::Phase:
            _track->setRandomPhase(_lane, _track->randomPhase(_lane) + value);
            break;
        case Kind::Slew:
            _track->setRandomSlew(_lane, _track->randomSlew(_lane) + value * (shift ? 10 : 1));
            break;
        case Kind::Evolution:
            _track->setRandomEvolution(_track->randomEvolution() + value * (shift ? 10 : 1));
            break;
        case Kind::Rate:
            _track->setRandomRate(_track->randomRate() + value);
            break;
        case Kind::LaneLock:
            _track->setRandomLocked(_lane, value > 0);
            break;
        case Kind::Length:
            // the same in all cycles and steps: the pattern's own value
            seq.setLength(seq.length() + value * (shift ? 4 : 1));
            break;
        case Kind::Harmony:
            if (!isFx()) {
                _editResult = seq.harmonyIn(value, _target);
            }
            break;
        case Kind::KeyOctave:
            setKeyOctave(_keyOctave + value);
            break;
        case Kind::KeyTarget:
            _keyTarget = ModelUtils::adjustedEnum(_keyTarget, value);
            break;
        // free divisions: the same in all cycles and steps; Shift: 1/16 steps
        case Kind::FreeDiv:
            seq.setFreeDiv(seq.freeDiv() + value * (shift ? GEN_PPQN / 4 : 1));
            break;
        case Kind::RepFreeDiv:
            seq.setRepFreeDiv(seq.repFreeDiv() + value * (shift ? GEN_PPQN / 4 : 1));
            break;
        case Kind::HandPulses:
            if (seq.pulsesAdded() || seq.pulsesRemoved()) {
                seq.clearHandPulses();
                _handPulsesCleared = true;
            }
            break;
        }
    }

    virtual Routing::Target routingTarget(int row) const override {
        const auto &item = items()[row];
        return item.kind == Kind::Param ? GenTrack::routingTarget(item.param) : Routing::Target::None;
    }

private:
    enum class Kind : uint8_t {
        Param,          // a gen_param_t
        Flag,           // a bit of GEN_P_FLAGS
        KeyMode,
        LockStep,
        Cycles,
        CycleEdit,
        CycleAction,
        Lane,
        Amount,
        Phase,
        Slew,
        Evolution,
        Rate,
        LaneLock,
        Length,
        Harmony,
        KeyOctave,
        KeyTarget,
        FreeDiv,
        RepFreeDiv,
        HandPulses,
    };

    struct Item {
        const char *name;
        Kind kind;
        uint8_t param;      // Kind::Param, Kind::Flag: gen_param_t
        uint8_t flag;       // Kind::Flag: the bit
        const char *off;
        const char *on;
    };

    static constexpr int MaxRows = 15;

    // ticks at GEN_PPQN, with the note value when it is one; in brackets
    // when the division doesn't use it
    static void printTicks(int ticks, bool used, StringBuilder &str) {
        static const struct { int ticks; const char *name; } values[] = {
            { 384, "1/1" }, { 192, "1/2" }, { 96, "1/4" }, { 48, "1/8" }, { 24, "1/16" }, { 12, "1/32" }, { 6, "1/64" },
            { 128, "1/3" }, { 64, "1/6" }, { 32, "1/12" }, { 16, "1/24" }, { 8, "1/48" },
        };
        str(used ? "" : "(");
        str("%d", ticks);
        for (const auto &v : values) {
            if (v.ticks == ticks) {
                str(" %s", v.name);
            }
        }
        str(used ? "" : ")");
    }

    static void printTarget(int index, StringBuilder &str) {
        if (index < 0) {
            str("Off");
        } else {
            str("%d", index + 1);
        }
    }

    bool isFxNote(const Item &item) const {
        return _fx && (item.param == GEN_P_NUM_PITCHES || item.param >= GEN_P_PITCH0);
    }

    void printFxNote(const Item &item, StringBuilder &str) const {
        if (item.param == GEN_P_NUM_PITCHES) {
            str("MIDI %d", _fx->count);
            return;
        }
        gen_track_t gen = sequence().gen();
        gen.num_pitches = _fx->count;
        int index = item.param - GEN_P_PITCH0;
        GenSequence::printValueOf(gen, item.param, index < _fx->count ? _fx->notes[index] : 0, str);
    }

    void printParam(const Item &item, StringBuilder &str) const {
        const auto &seq = sequence();
        auto target = GenTrack::routingTarget(item.param);
        if (_target.own()) {
            if (target != Routing::Target::None && _track->isRouted(target)) {
                _track->printRouted(str, target);
                seq.printValue(item.param, _track->routedValue(item.param), str);
            } else {
                seq.printParam(item.param, str);
            }
            return;
        }
        if (seq.hasValueIn(item.param, _target)) {
            str("*");
        }
        seq.printParamIn(item.param, _target, str);
    }

    const Item *items() const {
        #define P(name, id) { name, Kind::Param, uint8_t(id) }
        #define F(name, bit, off, on) { name, Kind::Flag, GEN_P_FLAGS, bit, off, on }
        #define S(name, kind) { name, Kind::kind }
        static const Item sections[SectionCount][MaxRows + 1] = {
            {   // Rhythm
                P("Steps", GEN_P_STEPS),
                P("Pulses", GEN_P_PULSES),
                P("Rotate", GEN_P_ROTATE),
                P("Division", GEN_P_DIVISION),
                P("Velocity", GEN_P_VELOCITY),
                P("Sustain", GEN_P_SUSTAIN),
                S("Free Div.", FreeDiv),
                { nullptr }
            },
            {   // Pitch
                P("Notes", GEN_P_NUM_PITCHES),
                P("Note 1", GEN_P_PITCH0 + 0),
                P("Note 2", GEN_P_PITCH0 + 1),
                P("Note 3", GEN_P_PITCH0 + 2),
                P("Note 4", GEN_P_PITCH0 + 3),
                P("Note 5", GEN_P_PITCH0 + 4),
                P("Note 6", GEN_P_PITCH0 + 5),
                P("Note 7", GEN_P_PITCH0 + 6),
                P("Note 8", GEN_P_PITCH0 + 7),
                P("Scale", GEN_P_SCALE),
                P("Root", GEN_P_ROOT),
                P("Transpose", GEN_P_TRANSPOSE),
                S("Harmony", Harmony),
                S("Keyboard", KeyOctave),
                S("Keys Edit", KeyTarget),
                { nullptr }
            },
            {   // Voice
                P("Style", GEN_P_STYLE),
                F("Play", GEN_FLAG_MONO, "Poly", "Mono"),
                F("Direction", GEN_FLAG_DOWN, "Up", "Down"),
                P("Voicing", GEN_P_VOICING),
                P("Phrase", GEN_P_PHRASE),
                P("Range", GEN_P_RANGE),
                P("Phrase Bars", GEN_P_PHRASE_BARS),
                { nullptr }
            },
            {   // Repeat
                P("Repeats", GEN_P_REPEATS),
                P("Time", GEN_P_REP_DIVISION),
                P("Ramp", GEN_P_RAMP),
                P("Pace", GEN_P_PACE),
                F("Overlap", GEN_FLAG_TAIL, "Choke", "Tail"),
                S("Free Time", RepFreeDiv),
                { nullptr }
            },
            {   // Groove
                P("Groove", GEN_P_GROOVE),
                P("Accent", GEN_P_ACCENT),
                P("Groove Bars", GEN_P_GROOVE_BARS),
                P("Timing", GEN_P_TIMING),
                P("Timing Mult", GEN_P_TIMING_MULT),
                P("Delay", GEN_P_DELAY),
                P("Probability", GEN_P_PROBABILITY),
                P("Prob. Phase", GEN_P_PROB_PHASE),
                { nullptr }
            },
            {   // Steps
                S("Step Keys", KeyMode),
                S("Lock Step", LockStep),
                S("Hand Pulses", HandPulses),
                { nullptr }
            },
            {   // Cycle
                S("Cycles", Cycles),
                S("Edit Cycle", CycleEdit),
                S("Step Keys", CycleAction),
                S("Length", Length),
                { nullptr }
            },
            {   // Random
                S("Lane", Lane),
                S("Amount", Amount),
                S("Phase", Phase),
                S("Slew", Slew),
                S("Evolution", Evolution),
                S("Rate", Rate),
                S("Lock", LaneLock),
                { nullptr }
            },
        };
        #undef P
        #undef F
        #undef S
        return sections[_section];
    }

    Project *_project = nullptr;
    GenTrack *_track = nullptr;
    int _section = Rhythm;
    GenSequence::EditTarget _target;
    KeyMode _keyMode = KeyMode::Pulse;
    CycleAction _cycleAction = CycleAction::Edit;
    int8_t _copySource = -1;
    uint8_t _lane = GEN_R_VELOCITY;
    uint8_t _keyOctave = 5;
    KeyTarget _keyTarget = KeyTarget::Menu;
    bool _handPulsesCleared = false;
    GenSequence::EditResult _editResult = GenSequence::EditResult::Ok;
    const gen_fx_t *_fx = nullptr;
};
