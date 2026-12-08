#include "GenSequencePage.h"

#include "Pages.h"

#include "ui/LedPainter.h"
#include "ui/MatrixMap.h"

#include "engine/GenTrackEngine.h"
#include "ui/painters/WindowPainter.h"

#include "core/utils/StringBuilder.h"

#include "os/os.h"

enum class ContextAction {
    Init,
    Copy,
    Paste,
    Duplicate,
    Route,
    Last
};

static const ContextMenuModel::Item contextMenuItems[] = {
    { "INIT" },
    { "COPY" },
    { "PASTE" },
    { "DUPL" },
    { "ROUTE" },
};

static const char *functionNames[] = { "RHYTHM", "PITCH", "VOICE", "REPEAT", "GROOVE" };
// with Shift (F4/F5: actions)
static const char *shiftFunctionNames[] = { "STEPS", "CYCLE", "RANDOM", "JUMP", "NEW PROB" };

using KeyMode = GenSequenceListModel::KeyMode;
using CycleAction = GenSequenceListModel::CycleAction;
using Section = GenSequenceListModel::Section;

GenSequencePage::GenSequencePage(PageManager &manager, PageContext &context) :
    ListPage(manager, context, _listModel)
{}

// TopPage enters the page again when the track or pattern changes
void GenSequencePage::enter() {
    _listModel.setTrack(_project, _project.selectedTrack().genTrack());
    _ccListModel.setTrack(_project, _project.selectedTrack().genTrack());
    syncListModel();
}

bool GenSequencePage::isCc() {
    return _project.selectedTrack().genTrack().kind() == GenTrack::Kind::CC;
}

// the type can change on the Track page (or by a project load)
void GenSequencePage::syncListModel() {
    bool cc = isCc();
    if (cc != _ccMode) {
        _ccMode = cc;
        if (cc) {
            setListModel(_ccListModel);
        } else {
            setListModel(_listModel);
        }
    }
}

GenTrackEngine *GenSequencePage::genEngine() {
    auto &trackEngine = _engine.selectedTrackEngine();
    return trackEngine.trackMode() == Track::TrackMode::Gen ? &trackEngine.as<GenTrackEngine>() : nullptr;
}

static const char *ccFunctionNames[] = { "VALUE", "CC#", "PRESET", "RANDOM", "LANE" };
static const char *ccShiftFunctionNames[] = { "STEPS", nullptr, nullptr, nullptr, nullptr };

void GenSequencePage::drawCc(Canvas &canvas) {
    WindowPainter::clear(canvas);
    WindowPainter::drawHeader(canvas, _model, _engine, "CC KNOBS");
    int section = _ccListModel.section();
    FixedStringBuilder<16> active("%s", GenCcListModel::sectionName(section));
    if (section == GenCcListModel::Steps && _ccListModel.lockStep() >= 0) {
        active(" ST%d", _ccListModel.lockStep() + 1);
    }
    WindowPainter::drawActiveFunction(canvas, active);
    int first = GenCcListModel::FirstShiftSection;
    if (globalKeyState()[Key::Shift]) {
        WindowPainter::drawFooter(canvas, ccShiftFunctionNames, pageKeyState(), section >= first ? section - first : -1);
    } else {
        WindowPainter::drawFooter(canvas, ccFunctionNames, pageKeyState(), section < first ? section : -1);
    }
    ListPage::draw(canvas);
}

// step keys 1-14: preset knobs (green), the knob selected (red); key 16.
// Steps section: the steps (red: edited or playing, green: with locks)
void GenSequencePage::updateCcLeds(Leds &leds) {
    if (_ccListModel.section() == GenCcListModel::Steps) {
        const auto &seq = sequence();
        _stepPage = std::min(_stepPage, stepPageCount() - 1);
        int playing = -1;
        auto engine = genEngine();
        if (engine && &engine->sequence() == &seq) {
            playing = engine->ccStep();
        }
        int lockStep = _ccListModel.lockStep();
        for (int i = 0; i < StepCount; ++i) {
            int step = stepOffset() + i;
            bool inside = step < seq.gen().steps;
            bool red = inside && (step == lockStep || step == playing);
            bool green = inside && (seq.lockCount(step) > 0 || step == lockStep);
            leds.set(MatrixMap::fromStep(i), red, green);
        }
        if (stepPageCount() > 1) {
            LedPainter::drawSelectedSequenceSection(leds, _stepPage);
        }
        return;
    }
    const auto &track = _project.selectedTrack().genTrack();
    int selected = _ccListModel.knob(selectedRow());
    for (int i = 0; i < StepCount; ++i) {
        bool knob = i < GenTrack::KnobCount;
        leds.set(MatrixMap::fromStep(i), knob && i == selected, knob && track.knobPreset(i));
    }
}

void GenSequencePage::ccKeyPress(KeyPressEvent &event) {
    const auto &key = event.key();
    if (key.isFunction()) {
        int section = key.function();
        if (key.shiftModifier()) {
            section += GenCcListModel::FirstShiftSection;
            if (section >= GenCcListModel::SectionCount) {
                event.consume();
                return;
            }
        }
        if (section != _ccListModel.section()) {
            _ccListModel.setSection(section);
            setListModel(_ccListModel);
        }
        event.consume();
        return;
    }
    if (key.isStep() && _ccListModel.section() == GenCcListModel::Steps) {
        // select the step whose knob values are edited (again: off);
        // Shift: clear its locks
        auto &seq = sequence();
        int step = stepOffset() + key.step();
        if (step < seq.gen().steps) {
            if (key.shiftModifier()) {
                seq.clearLocks(step);
                showMessage("LOCKS CLEARED");
            } else {
                _ccListModel.setLockStep(_ccListModel.lockStep() == step ? -1 : step);
            }
        }
        event.consume();
        return;
    }
    // Shift + Left/Right: the 16 steps shown on the step keys
    if ((key.isLeft() || key.isRight()) && key.shiftModifier() && _ccListModel.section() == GenCcListModel::Steps) {
        _stepPage = clamp(_stepPage + (key.isRight() ? 1 : -1), 0, stepPageCount() - 1);
        event.consume();
        return;
    }
    if (key.isStep() && !key.shiftModifier()) {
        int index = key.step();
        auto &track = _project.selectedTrack().genTrack();
        if (index < GenTrack::KnobCount) {
            track.setKnobPreset(index, !track.knobPreset(index));
        } else if (index == StepCount - 1) {
            if (auto engine = genEngine()) {
                engine->sendPresets();
            }
            showMessage("PRESETS SENT");
        }
        event.consume();
        return;
    }
    if (!event.consumed()) {
        ListPage::keyPress(event);
        // Left/Right edit values as well
        ccEditDone();
    }
}

// a knob value changed: the engine sends it now; messages of lock edits
void GenSequencePage::ccEditDone() {
    int knob = _ccListModel.takeTouchedKnob();
    if (knob >= 0) {
        if (auto engine = genEngine()) {
            engine->touchKnob(knob);
        }
    }
    if (_ccListModel.takeNeedStep()) {
        showMessage("SELECT A STEP FIRST");
    }
    auto result = _ccListModel.takeEditResult();
    if (result == GenSequence::EditResult::OtherLocks) {
        showMessage("STEPS HAVE NOTE LOCKS: SHIFT+STEP CLEARS");
    } else if (result == GenSequence::EditResult::PoolFull) {
        showMessage("NO ROOM FOR MORE LOCKS");
    }
}

void GenSequencePage::exit() {
}

GenSequence &GenSequencePage::sequence() {
    return _project.selectedTrack().genTrack().sequence(_project.selectedPatternIndex());
}

void GenSequencePage::draw(Canvas &canvas) {
    syncListModel();
    if (_ccMode) {
        drawCc(canvas);
        return;
    }

    // FX: the held notes replace the note menu
    auto engine = genEngine();
    bool fx = _project.selectedTrack().genTrack().kind() == GenTrack::Kind::FX;
    _listModel.setFxNotes(fx && engine ? &engine->fxNotes() : nullptr);

    WindowPainter::clear(canvas);
    WindowPainter::drawHeader(canvas, _model, _engine, "SEQUENCE");

    // section and edit target: "RHYTHM CY2" (cycle 2), "RHYTHM ST5" (locks of step 5)
    FixedStringBuilder<16> active("%s", GenSequenceListModel::sectionName(_listModel.section()));
    auto target = _listModel.target();
    if (target.cycle >= 0) {
        active(" CY%d", target.cycle + 1);
    } else if (target.step >= 0) {
        active(" ST%d", target.step + 1);
    }
    WindowPainter::drawActiveFunction(canvas, active);

    bool shift = globalKeyState()[Key::Shift];
    int section = _listModel.section();
    int first = GenSequenceListModel::FirstShiftSection;
    if (shift) {
        WindowPainter::drawFooter(canvas, shiftFunctionNames, pageKeyState(), section >= first ? section - first : -1);
    } else {
        WindowPainter::drawFooter(canvas, functionNames, pageKeyState(), section < first ? section : -1);
    }

    ListPage::draw(canvas);
}

int GenSequencePage::stepPageCount() {
    return (sequence().gen().steps + StepCount - 1) / StepCount;
}

void GenSequencePage::updateLeds(Leds &leds) {
    ListPage::updateLeds(leds);
    if (_ccMode) {
        updateCcLeds(leds);
        return;
    }

    // routed Pulses / Rotate change the pulses shown
    gen_track_t gen = sequence().gen();
    _project.selectedTrack().genTrack().applyRouting(gen);
    gen_track_sanitize(&gen);
    _stepPage = std::min(_stepPage, stepPageCount() - 1);

    // the playhead only if the engine plays the pattern shown
    int currentStep = -1;
    const auto &trackEngine = _engine.selectedTrackEngine();
    if (trackEngine.trackMode() == Track::TrackMode::Gen) {
        const auto &genEngine = trackEngine.as<GenTrackEngine>();
        if (&genEngine.sequence() == &sequence()) {
            currentStep = genEngine.currentStep();
        }
    }

    const auto &seq = sequence();
    int section = _listModel.section();

    if (section == Section::Cycle) {
        // slots: green = plays, red = playing now, both = edited / copy
        // source, dark = muted or not used
        int currentCycle = -1;
        if (currentStep >= 0) {
            currentCycle = _engine.selectedTrackEngine().as<GenTrackEngine>().currentCycle();
        }
        for (int i = 0; i < StepCount; ++i) {
            bool used = i < seq.numCycles();
            bool selected = i == _listModel.target().cycle || i == _listModel.copySource();
            bool red = used && (selected || i == currentCycle);
            bool green = used && (selected || (!seq.cycleMuted(i) && i != currentCycle));
            leds.set(MatrixMap::fromStep(i), red, green);
        }
        return;
    }

    if (section == Section::Pitch && _listModel.keyTarget() == GenSequenceListModel::KeyTarget::Scale) {
        // user scale: keys 1-12 = semitones above the root (green: in the
        // scale; key 1, the root, yellow: it always is)
        for (int i = 0; i < StepCount; ++i) {
            bool green = i < 12 && seq.userScaleNote(i);
            leds.set(MatrixMap::fromStep(i), i == 0, green);
        }
        return;
    }

    if (section == Section::Pitch) {
        // keyboard: green = note in the menu of the edit target (FX: the
        // notes held), keys 15/16 (red): octave down/up
        gen_track_t menu = seq.genIn(_listModel.target());
        auto engine = genEngine();
        if (_listModel.isFx() && engine) {
            const auto &fx = engine->fxNotes();
            menu.num_pitches = 0;
            for (int i = 0; i < fx.count && i < GEN_MAX_PITCHES; ++i) {
                menu.pitches[menu.num_pitches++] = fx.notes[i];
            }
        }
        int base = 12 * _listModel.keyOctave();
        for (int i = 0; i < StepCount; ++i) {
            bool green = i < 12 && base + i <= 127 && gen_pitch_in_menu(&menu, base + i);
            bool red = (i == 14 && _listModel.keyOctave() > 0) ||
                       (i == 15 && _listModel.keyOctave() < GenSequenceListModel::KeyOctaveMax);
            leds.set(MatrixMap::fromStep(i), red, green);
        }
        return;
    }

    if (section == Section::Random) {
        // lanes: green = in use, red = selected; key 16: new values
        const auto &track = _project.selectedTrack().genTrack();
        for (int i = 0; i < StepCount; ++i) {
            bool lane = i < GEN_R_COUNT;
            bool red = lane && i == _listModel.lane();
            bool green = lane && track.randomAmount(i) != 0;
            leds.set(MatrixMap::fromStep(i), red, green);
        }
        return;
    }

    auto keyMode = _listModel.keyMode();
    int lockStep = _listModel.target().step;
    for (int i = 0; i < StepCount; ++i) {
        int step = stepOffset() + i;
        bool inside = step < gen.steps;
        bool red = false;
        bool green = false;
        if (inside) {
            switch (keyMode) {
            case KeyMode::Pulse:
                red = step == currentStep;
                green = !red && gen_is_pulse(&gen, step);
                break;
            case KeyMode::Lock:
            case KeyMode::Clear:
                // steps with locks, the step edited
                red = step == lockStep;
                green = seq.lockCount(step) > 0 || step == lockStep;
                break;
            case KeyMode::Retrig:
                red = step == currentStep;
                green = !red && seq.retrig(step);
                break;
            case KeyMode::Last:
                break;
            }
        }
        leds.set(MatrixMap::fromStep(i), red, green);
    }

    if (stepPageCount() > 1) {
        LedPainter::drawSelectedSequenceSection(leds, _stepPage);
    }
}

void GenSequencePage::setSection(int section) {
    if (section != _listModel.section()) {
        _listModel.setSection(section);
        setListModel(_listModel); // rows changed: back to the first one
    }
}

void GenSequencePage::keyPress(KeyPressEvent &event) {
    const auto &key = event.key();

    if (key.isContextMenu()) {
        contextShow();
        event.consume();
        return;
    }

    if (key.pageModifier()) {
        return;
    }

    syncListModel();
    if (_ccMode) {
        ccKeyPress(event);
        return;
    }

    if (key.isFunction()) {
        int section = key.function();
        if (key.shiftModifier()) {
            section += GenSequenceListModel::FirstShiftSection;
            if (section >= GenSequenceListModel::SectionCount) {
                // Shift + F4 / F5: actions
                if (key.function() == 3) {
                    jump();
                } else if (key.function() == 4) {
                    newProbPhase();
                }
                event.consume();
                return;
            }
        }
        setSection(section);
        event.consume();
        return;
    }

    if (key.isStep() && !key.shiftModifier()) {
        switch (_listModel.section()) {
        case Section::Cycle:    cycleKey(key.step()); break;
        case Section::Random:   randomKey(key.step()); break;
        case Section::Pitch:    pitchKey(key.step()); break;
        default:                stepKey(key.step()); break;
        }
        event.consume();
        return;
    }

    // Shift + Left/Right: the 16 steps shown on the step keys
    if ((key.isLeft() || key.isRight()) && key.shiftModifier()) {
        _stepPage = clamp(_stepPage + (key.isRight() ? 1 : -1), 0, stepPageCount() - 1);
        event.consume();
        return;
    }

    if (!event.consumed()) {
        ListPage::keyPress(event);
    }
}

void GenSequencePage::encoder(EncoderEvent &event) {
    syncListModel();
    ListPage::encoder(event);
    if (_ccMode) {
        ccEditDone();
        return;
    }
    showEditResult();
    if (_listModel.takeHandPulsesCleared()) {
        showMessage("HAND PULSES CLEARED");
    }
}

void GenSequencePage::showEditResult() {
    showResult(_listModel.takeEditResult(), _listModel.target().cycle >= 0);
}

void GenSequencePage::showResult(GenSequence::EditResult result, bool cycle) {
    switch (result) {
    case GenSequence::EditResult::PoolFull:
        showMessage(cycle ? "NO ROOM FOR MORE CYCLE VALUES" : "NO ROOM FOR MORE LOCKS");
        break;
    case GenSequence::EditResult::NotLockable:
        showMessage("CAN'T BE LOCKED TO A STEP");
        break;
    case GenSequence::EditResult::OtherLocks:
        showMessage("STEPS HAVE CC LOCKS: CLEAR THEM");
        break;
    case GenSequence::EditResult::Ok:
    case GenSequence::EditResult::NoChange:
        break;
    }
}

// random start: the next step is a random one, the length counts from there
void GenSequencePage::jump() {
    if (auto engine = genEngine()) {
        engine->jump(uint16_t(os::ticks() * 2654435761u >> 16));
        showMessage("RANDOM START");
    }
}

// a new probability phase (other notes are silenced), in the edit target
void GenSequencePage::newProbPhase() {
    auto target = _listModel.target();
    auto &seq = sequence();
    int phase = seq.paramIn(GEN_P_PROB_PHASE, target);
    int next = int(os::ticks() * 2654435761u >> 24);
    if (next == phase) {
        next = (next + 1) & 0xff;
    }
    auto result = seq.setParamIn(GEN_P_PROB_PHASE, next, target);
    if (result == GenSequence::EditResult::Ok) {
        showMessage("NEW PROBABILITY PHASE");
    } else {
        showResult(result, target.cycle >= 0);
    }
}

// Pitch section: keys 1-12 add/remove notes of the menu (in the edit
// target), keys 15/16 move the keyboard an octave down/up
void GenSequencePage::pitchKey(int index) {
    if (_listModel.keyTarget() == GenSequenceListModel::KeyTarget::Scale) {
        // user scale: the same in all cycles and steps; selects Scale = User
        if (index == 0) {
            showMessage("THE ROOT STAYS IN THE SCALE");
        } else if (index < 12) {
            sequence().toggleUserScaleNote(index);
        }
        return;
    }
    if (index == 14 || index == 15) {
        _listModel.setKeyOctave(_listModel.keyOctave() + (index == 15 ? 1 : -1));
        return;
    }
    if (index >= 12) {
        return;
    }
    if (_listModel.isFx()) {
        showMessage("FX: THE NOTES COME FROM MIDI");
        return;
    }
    int note = 12 * _listModel.keyOctave() + index;
    if (note > 127) {
        return;
    }
    auto target = _listModel.target();
    auto &seq = sequence();
    auto result = seq.toggleNoteIn(note, target);
    if (result == GenSequence::EditResult::NoChange) {
        showMessage(seq.genIn(target).num_pitches <= 1 ? "ONE NOTE IS THE MINIMUM" : "EIGHT NOTES ARE THE MAXIMUM");
    } else {
        showResult(result, target.cycle >= 0);
    }
}

// step keys on the steps of the pattern, by the key mode
void GenSequencePage::stepKey(int index) {
    auto &seq = sequence();
    int step = stepOffset() + index;
    if (step >= seq.gen().steps) {
        return;
    }
    switch (_listModel.keyMode()) {
    case KeyMode::Pulse:
        seq.toggleStep(step);
        break;
    case KeyMode::Lock:
        // select the step whose locks are edited, again: back to the pattern
        _listModel.setStepTarget(_listModel.target().step == step ? -1 : step);
        break;
    case KeyMode::Retrig:
        seq.setRetrig(step, !seq.retrig(step));
        break;
    case KeyMode::Clear:
        seq.clearLocks(step);
        showMessage("LOCKS CLEARED");
        break;
    case KeyMode::Last:
        break;
    }
}

// step keys on the cycle slots
void GenSequencePage::cycleKey(int slot) {
    auto &seq = sequence();
    if (slot >= seq.numCycles()) {
        return;
    }
    switch (_listModel.cycleAction()) {
    case CycleAction::Edit:
        _listModel.setCycleTarget(_listModel.target().cycle == slot ? -1 : slot);
        break;
    case CycleAction::Mute:
        seq.setCycleMuted(slot, !seq.cycleMuted(slot));
        break;
    case CycleAction::Clear:
        seq.clearCycle(slot);
        showMessage("CYCLE CLEARED");
        break;
    case CycleAction::Copy:
        if (_listModel.copySource() < 0) {
            _listModel.setCopySource(slot);
        } else {
            if (seq.copyCycle(_listModel.copySource(), slot)) {
                showMessage("CYCLE COPIED");
            } else {
                showMessage("NO ROOM FOR MORE CYCLE VALUES");
            }
            _listModel.setCopySource(-1);
        }
        break;
    case CycleAction::Last:
        break;
    }
}

// step keys on the random lanes; key 16: new values for all lanes
void GenSequencePage::randomKey(int index) {
    if (index < GEN_R_COUNT) {
        _listModel.setLane(index);
    } else if (index == StepCount - 1) {
        _project.selectedTrack().genTrack().newRandomValues(uint16_t(os::ticks() * 2654435761u >> 16));
        showMessage("NEW RANDOM VALUES");
    }
}

void GenSequencePage::contextShow() {
    showContextMenu(ContextMenu(
        contextMenuItems,
        int(ContextAction::Last),
        [&] (int index) { contextAction(index); },
        [&] (int index) { return contextActionEnabled(index); }
    ));
}

void GenSequencePage::contextAction(int index) {
    switch (ContextAction(index)) {
    case ContextAction::Init:
        sequence().clear();
        showMessage("SEQUENCE INITIALIZED");
        break;
    case ContextAction::Copy:
        _model.clipBoard().copyGenSequence(sequence());
        showMessage("SEQUENCE COPIED");
        break;
    case ContextAction::Paste:
        _model.clipBoard().pasteGenSequence(sequence());
        showMessage("SEQUENCE PASTED");
        break;
    case ContextAction::Duplicate:
        if (_project.selectedTrack().duplicatePattern(_project.selectedPatternIndex())) {
            showMessage("SEQUENCE DUPLICATED");
        }
        break;
    case ContextAction::Route:
        _manager.pages().top.editRoute(routeTarget(), _project.selectedTrackIndex());
        break;
    case ContextAction::Last:
        break;
    }
}

// routing target of the row selected in the list shown (the CC knobs have
// none; the selected row belongs to that list)
Routing::Target GenSequencePage::routeTarget() const {
    return _ccMode ? _ccListModel.routingTarget(selectedRow()) : _listModel.routingTarget(selectedRow());
}

bool GenSequencePage::contextActionEnabled(int index) const {
    switch (ContextAction(index)) {
    case ContextAction::Paste:
        return _model.clipBoard().canPasteGenSequence();
    case ContextAction::Route:
        return routeTarget() != Routing::Target::None;
    default:
        return true;
    }
}
