#pragma once

#include "ListPage.h"

#include "ui/model/GenSequenceListModel.h"

// Sequence page of a Gen track: the generator parameters of the selected
// pattern; F1-F5 select the section (Rhythm, Pitch, Voice, Repeat, Groove).
// Step LEDs: pulses (green) and the playhead (red); step keys toggle pulses,
// Shift + Left/Right moves the 16 steps shown (tracks over 16 steps).
class GenSequencePage : public ListPage {
public:
    GenSequencePage(PageManager &manager, PageContext &context);

    virtual void enter() override;
    virtual void exit() override;

    virtual void draw(Canvas &canvas) override;
    virtual void updateLeds(Leds &leds) override;

    virtual void keyPress(KeyPressEvent &event) override;

private:
    void setSection(int section);

    // 16 steps on the step keys: stepPage 0-3 = steps 1-16 .. 49-64
    static constexpr int StepCount = 16;
    int stepOffset() const { return _stepPage * StepCount; }
    int stepPageCount();

    void contextShow();
    void contextAction(int index);
    bool contextActionEnabled(int index) const;

    GenSequence &sequence();

    GenSequenceListModel _listModel;
    int _stepPage = 0;
};
