#include "SequencerApp.h"
#include "model/Model.h"

#include <pybind11/pybind11.h>

using namespace pybind11::literals;

namespace py = pybind11;

void register_project(py::module &m);

void register_sequencer(py::module &m) {
    // ------------------------------------------------------------------------
    // Sequencer
    // ------------------------------------------------------------------------

    py::class_<SequencerApp> sequencer(m, "Sequencer");
    sequencer
        .def_property_readonly("model", [] (SequencerApp &app) { return &app.model; })
        .def_property_readonly("engine", [] (SequencerApp &app) { return &app.engine; })
    ;

    // ------------------------------------------------------------------------
    // Engine (track outputs, for tests)
    // ------------------------------------------------------------------------

    py::class_<Engine> engine(m, "Engine");
    engine
        .def("gateOutput", [] (Engine &engine, int trackIndex, int index) { return engine.trackEngine(trackIndex).gateOutput(index); }, "trackIndex"_a, "index"_a = 0)
        .def("cvOutput", [] (Engine &engine, int trackIndex, int index) { return engine.trackEngine(trackIndex).cvOutput(index); }, "trackIndex"_a, "index"_a = 0)
        .def("genFxNotes", [] (Engine &engine, int trackIndex) {
            py::list result;
            auto &trackEngine = engine.trackEngine(trackIndex);
            if (trackEngine.trackMode() == Track::TrackMode::Gen) {
                const auto &fx = trackEngine.as<GenTrackEngine>().fxNotes();
                for (int i = 0; i < fx.count; ++i) {
                    result.append(int(fx.notes[i]));
                }
            }
            return result;
        }, "trackIndex"_a)
        .def("genVoiceNote", [] (Engine &engine, int trackIndex, int voice) -> int {
            auto &trackEngine = engine.trackEngine(trackIndex);
            return trackEngine.trackMode() == Track::TrackMode::Gen ? trackEngine.as<GenTrackEngine>().voiceNote(voice) : -1;
        }, "trackIndex"_a, "voice"_a)
        .def("activity", [] (Engine &engine, int trackIndex) { return engine.trackEngine(trackIndex).activity(); }, "trackIndex"_a)
        .def("genNoteCount", [] (Engine &engine, int trackIndex) -> int {
            auto &trackEngine = engine.trackEngine(trackIndex);
            return trackEngine.trackMode() == Track::TrackMode::Gen ? int(trackEngine.as<GenTrackEngine>().noteCount()) : -1;
        }, "trackIndex"_a)
        .def("genCurrentStep", [] (Engine &engine, int trackIndex) -> int {
            auto &trackEngine = engine.trackEngine(trackIndex);
            return trackEngine.trackMode() == Track::TrackMode::Gen ? trackEngine.as<GenTrackEngine>().currentStep() : -1;
        }, "trackIndex"_a)
        .def("genCcStep", [] (Engine &engine, int trackIndex) -> int {
            auto &trackEngine = engine.trackEngine(trackIndex);
            return trackEngine.trackMode() == Track::TrackMode::Gen ? trackEngine.as<GenTrackEngine>().ccStep() : -1;
        }, "trackIndex"_a)
    ;

    // ------------------------------------------------------------------------
    // Model
    // ------------------------------------------------------------------------

    py::class_<Model> model(m, "Model");
    model
        .def_property_readonly("project", [] (Model &model) { return &model.project(); })
        .def_property_readonly("clipBoard", [] (Model &model) { return &model.clipBoard(); })
        .def_property_readonly("settings", [] (Model &model) { return &model.settings(); })
    ;

    py::class_<Settings> settings(m, "Settings");
    settings
        .def_property("screensaver", &Settings::screensaver, &Settings::setScreensaver)
        .def_property_readonly("screensaverMinutes", &Settings::screensaverMinutes)
        .def("clear", &Settings::clear)
    ;

    py::enum_<Settings::Screensaver> screensaver(settings, "Screensaver");
    screensaver
        .value("Off", Settings::Screensaver::Off)
        .value("Min1", Settings::Screensaver::Min1)
        .value("Min5", Settings::Screensaver::Min5)
        .value("Min10", Settings::Screensaver::Min10)
        .value("Min30", Settings::Screensaver::Min30)
        .value("Min60", Settings::Screensaver::Min60)
    ;

    py::class_<ClipBoard> clipBoard(m, "ClipBoard");
    clipBoard
        .def("copyPattern", &ClipBoard::copyPattern, "patternIndex"_a)
        .def("pastePattern", &ClipBoard::pastePattern, "patternIndex"_a)
        .def("canPastePattern", &ClipBoard::canPastePattern)
    ;

    register_project(m);
}
