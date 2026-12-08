#pragma once

#include "ListPage.h"

#include "ui/model/GenSequenceListModel.h"
#include "ui/model/GenCcListModel.h"

// Sequence page of a Gen track: the generator parameters of the selected
// pattern. F1-F5 select the sections Rhythm, Pitch, Voice, Repeat, Groove,
// Shift + F1-F3 the sections Steps, Cycle, Random. Shift + F4: random start
// (JUMP), Shift + F5: new probability phase (NEW PROB).
//
// CC tracks: F1-F5 the knob sections, Shift + F1 the step locks (Steps):
// the step keys select the step, Shift + step key clears its locks.
//
// Step keys: in the Cycle section the 16 cycle slots (edit/mute/clear/copy),
// in the Random section the lanes (key 16: new values), else the steps of
// the pattern by the key mode (Steps section): toggle pulses, select the
// step whose locks are edited, toggle retrigger, clear locks. Shift +
// Left/Right moves the 16 steps shown (tracks over 16 steps).
class GenSequencePage : public ListPage {
public:
    GenSequencePage(PageManager &manager, PageContext &context);

    virtual void enter() override;
    virtual void exit() override;

    virtual void draw(Canvas &canvas) override;
    virtual void updateLeds(Leds &leds) override;

    virtual void keyPress(KeyPressEvent &event) override;
    virtual void encoder(EncoderEvent &event) override;

private:
    void setSection(int section);
    void stepKey(int index);
    void pitchKey(int index);
    void cycleKey(int slot);
    void randomKey(int index);
    void showEditResult();
    void showResult(GenSequence::EditResult result, bool cycle);
    void jump();
    void newProbPhase();

    // 16 steps on the step keys: stepPage 0-3 = steps 1-16 .. 49-64
    static constexpr int StepCount = 16;
    int stepOffset() const { return _stepPage * StepCount; }
    int stepPageCount();

    void contextShow();
    void contextAction(int index);
    bool contextActionEnabled(int index) const;
    Routing::Target routeTarget() const;

    GenSequence &sequence();

    // CC tracks use their own list (the knobs)
    bool isCc();
    void syncListModel();
    GenTrackEngine *genEngine();
    void drawCc(Canvas &canvas);
    void updateCcLeds(Leds &leds);
    void ccKeyPress(KeyPressEvent &event);
    void ccEditDone();

    GenSequenceListModel _listModel;
    GenCcListModel _ccListModel;
    bool _ccMode = false;
    int _stepPage = 0;
};
