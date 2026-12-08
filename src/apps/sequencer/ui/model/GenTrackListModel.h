#pragma once

#include "Config.h"

#include "RoutableListModel.h"

#include "model/GenTrack.h"

// Track page of a Gen track: type, voices, CV signals per voice, MIDI
// output, MIDI input and hold (FX).
class GenTrackListModel : public RoutableListModel {
public:
    void setTrack(GenTrack &track) {
        _track = &track;
    }

    virtual int rows() const override {
        return Last;
    }

    virtual int columns() const override {
        return 2;
    }

    virtual void cell(int row, int column, StringBuilder &str) const override {
        if (column == 0) {
            str(itemName(Item(row)));
        } else if (column == 1) {
            switch (Item(row)) {
            case Kind:          _track->printKind(str); break;
            case MidiInput:     _track->fxSource().print(str); break;
            case Hold:          _track->printFxHold(str); break;
            case Voices:        _track->printVoices(str); break;
            case VoiceConfig:   _track->printVoiceConfig(str); break;
            case MidiOutput:    _track->printMidiOutput(str); break;
            case Last:          break;
            }
        }
    }

    virtual void edit(int row, int column, int value, bool shift) override {
        if (column != 1) {
            return;
        }
        switch (Item(row)) {
        case Kind:          _track->editKind(value, shift); break;
        case MidiInput:     _track->fxSource().edit(value, shift); break;
        case Hold:          _track->editFxHold(value, shift); break;
        case Voices:        _track->editVoices(value, shift); break;
        case VoiceConfig:   _track->editVoiceConfig(value, shift); break;
        case MidiOutput:    _track->editMidiOutput(value, shift); break;
        case Last:          break;
        }
    }

    virtual Routing::Target routingTarget(int row) const override {
        return Routing::Target::None;
    }

private:
    enum Item {
        Kind,
        Voices,
        VoiceConfig,
        MidiOutput,
        MidiInput,
        Hold,
        Last
    };

    static const char *itemName(Item item) {
        switch (item) {
        case Kind:          return "Type";
        case MidiInput:     return "MIDI In (FX)";
        case Hold:          return "Hold (FX)";
        case Voices:        return "Voices";
        case VoiceConfig:   return "Signals";
        case MidiOutput:    return "MIDI Out";
        case Last:          break;
        }
        return nullptr;
    }

    GenTrack *_track = nullptr;
};
