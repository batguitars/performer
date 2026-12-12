#pragma once

#include "ListModel.h"

#include "model/Settings.h"

class PreferencesListModel : public ListModel {
public:
    enum Item {
        Screensaver,
        Last
    };

    PreferencesListModel(Settings &settings) :
        _settings(settings)
    {}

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
            formatValue(Item(row), str);
        }
    }

    virtual void edit(int row, int column, int value, bool shift) override {
        if (column == 1) {
            editValue(Item(row), value, shift);
        }
    }

private:
    static const char *itemName(Item item) {
        switch (item) {
        case Screensaver:   return "Screensaver";
        case Last:          break;
        }
        return nullptr;
    }

    void formatValue(Item item, StringBuilder &str) const {
        switch (item) {
        case Screensaver:
            _settings.printScreensaver(str);
            break;
        case Last:
            break;
        }
    }

    void editValue(Item item, int value, bool shift) {
        switch (item) {
        case Screensaver:
            _settings.editScreensaver(value, shift);
            break;
        case Last:
            break;
        }
    }

    Settings &_settings;
};
