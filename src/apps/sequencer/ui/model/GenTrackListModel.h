#pragma once

#include "Config.h"

#include "RoutableListModel.h"

#include "model/Project.h"
#include "model/GenTrack.h"

// Minimal Gen track page: all generator parameters of the selected pattern
// as a list (libgen parameter IDs).
class GenTrackListModel : public RoutableListModel {
public:
    void setTrack(Project &project, GenTrack &track) {
        _project = &project;
        _track = &track;
    }

    virtual int rows() const override {
        return GenSequence::paramCount();
    }

    virtual int columns() const override {
        return 2;
    }

    virtual void cell(int row, int column, StringBuilder &str) const override {
        if (column == 0) {
            str(GenSequence::paramName(row));
        } else if (column == 1) {
            sequence().printParam(row, str);
        }
    }

    virtual void edit(int row, int column, int value, bool shift) override {
        if (column == 1) {
            sequence().editParam(row, value, shift);
        }
    }

    virtual Routing::Target routingTarget(int row) const override {
        return Routing::Target::None;
    }

private:
    GenSequence &sequence() const {
        return _track->sequence(_project->selectedPatternIndex());
    }

    Project *_project = nullptr;
    GenTrack *_track = nullptr;
};
