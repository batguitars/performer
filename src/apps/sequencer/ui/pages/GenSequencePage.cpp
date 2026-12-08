#include "GenSequencePage.h"

#include "Pages.h"

#include "ui/LedPainter.h"
#include "ui/MatrixMap.h"

#include "engine/GenTrackEngine.h"
#include "ui/painters/WindowPainter.h"

#include "core/utils/StringBuilder.h"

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

GenSequencePage::GenSequencePage(PageManager &manager, PageContext &context) :
    ListPage(manager, context, _listModel)
{}

// TopPage enters the page again when the track or pattern changes
void GenSequencePage::enter() {
    _listModel.setTrack(_project, _project.selectedTrack().genTrack());
}

void GenSequencePage::exit() {
}

GenSequence &GenSequencePage::sequence() {
    return _project.selectedTrack().genTrack().sequence(_project.selectedPatternIndex());
}

void GenSequencePage::draw(Canvas &canvas) {
    WindowPainter::clear(canvas);
    WindowPainter::drawHeader(canvas, _model, _engine, "SEQUENCE");
    WindowPainter::drawActiveFunction(canvas, GenSequenceListModel::sectionName(_listModel.section()));
    WindowPainter::drawFooter(canvas, functionNames, pageKeyState(), _listModel.section());

    ListPage::draw(canvas);
}

int GenSequencePage::stepPageCount() {
    return (sequence().gen().steps + StepCount - 1) / StepCount;
}

void GenSequencePage::updateLeds(Leds &leds) {
    ListPage::updateLeds(leds);

    const auto &gen = sequence().gen();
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

    for (int i = 0; i < StepCount; ++i) {
        int step = stepOffset() + i;
        bool inside = step < gen.steps;
        bool red = inside && step == currentStep;
        bool green = inside && !red && gen_is_pulse(&gen, step);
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

    if (key.isFunction()) {
        setSection(key.function());
        event.consume();
        return;
    }

    // step keys: toggle the pulse (removes a Euclidean or added pulse, or
    // adds one)
    if (key.isStep() && !key.shiftModifier()) {
        sequence().toggleStep(stepOffset() + key.step());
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
        _manager.pages().top.editRoute(_listModel.routingTarget(selectedRow()), _project.selectedTrackIndex());
        break;
    case ContextAction::Last:
        break;
    }
}

bool GenSequencePage::contextActionEnabled(int index) const {
    switch (ContextAction(index)) {
    case ContextAction::Paste:
        return _model.clipBoard().canPasteGenSequence();
    case ContextAction::Route:
        return _listModel.routingTarget(selectedRow()) != Routing::Target::None;
    default:
        return true;
    }
}
