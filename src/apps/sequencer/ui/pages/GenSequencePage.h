#pragma once

#include "ListPage.h"

#include "ui/model/GenSequenceListModel.h"

// Sequence page of a Gen track: the generator parameters of the selected
// pattern; F1-F5 select the section (Rhythm, Pitch, Voice, Repeat, Groove).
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

    void contextShow();
    void contextAction(int index);
    bool contextActionEnabled(int index) const;

    GenSequence &sequence();

    GenSequenceListModel _listModel;
};
