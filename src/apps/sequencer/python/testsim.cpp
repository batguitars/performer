#include "sim/Simulator.h"
#include "SequencerApp.h"

#include <pybind11/pybind11.h>

#include <vector>
#include <array>

namespace py = pybind11;

void register_core(py::module &m);
void register_simulator(py::module &m);
void register_sequencer(py::module &m);

// records the MIDI output and the LEDs of the target (for tests)
struct MidiRecorder : public sim::TargetOutputHandler {
    void writeLed(int index, bool red, bool green) override {
        if (index >= 0 && index < int(leds.size())) {
            leds[index] = (red ? 1 : 0) | (green ? 2 : 0);
        }
    }

    std::array<uint8_t, 64> leds{};

    struct Message {
        int port;
        int status;
        int data0;
        int data1;
    };

    void writeMidiOutput(sim::MidiEvent event) override {
        if (event.kind == sim::MidiEvent::Message) {
            const auto &m = event.message;
            messages.push_back({ event.port, m.status(), m.data0(), m.data1() });
        }
    }

    std::vector<Message> messages;
};

struct Environment {
    Environment() {
        simulator.reset(new sim::Simulator({
            .create = [this] () {
                sequencer.reset(new SequencerApp());
            },
            .destroy = [this] () {
                sequencer.reset();
            },
            .update = [this] () {
                sequencer->update();
            }
        }));
        simulator->registerTargetOutputObserver(&midiRecorder);
    }

    MidiRecorder midiRecorder;

    std::unique_ptr<SequencerApp> sequencer;
    std::unique_ptr<sim::Simulator> simulator;
};

PYBIND11_MODULE(testsim, m) {
    m.doc() = "performer testing simulator";

    py::module m_core = m.def_submodule("core");
    py::module m_simulator = m.def_submodule("simulator");
    py::module m_sequencer = m.def_submodule("sequencer");

    register_core(m_core);
    register_simulator(m_simulator);
    register_sequencer(m_sequencer);

    // ------------------------------------------------------------------------
    // Environment
    // ------------------------------------------------------------------------

    py::class_<Environment> environment(m, "Environment", py::dynamic_attr());
    environment
        .def(py::init<>())

        .def_property_readonly("simulator", [] (Environment &env) {
            return env.simulator.get();
        })
        .def_property_readonly("sequencer", [] (Environment &env) {
            return env.sequencer.get();
        })
        // LED state: (red, green)
        .def("led", [] (Environment &env, int index) {
            int v = (index >= 0 && index < 64) ? env.midiRecorder.leds[index] : 0;
            return py::make_tuple(bool(v & 1), bool(v & 2));
        }, py::arg("index"))
        // LCD pixels as bytes (one brightness 0..15 per pixel, row by row)
        .def("lcd", [] (Environment &env) {
            const auto &state = env.simulator->targetState().lcd.state;
            return py::bytes(reinterpret_cast<const char *>(state.data()), state.size());
        })
        // MIDI messages sent since the last call: [(port, status, data0, data1)]
        .def("takeMidiOutput", [] (Environment &env) {
            py::list result;
            for (const auto &m : env.midiRecorder.messages) {
                result.append(py::make_tuple(m.port, m.status, m.data0, m.data1));
            }
            env.midiRecorder.messages.clear();
            return result;
        })
    ;
}
