// A stand-in for a screen that is not ported yet: it says which screen it is, and
// keeps the original's return view for the overlay screens (help 1, messages 10,
// options 13), so Esc goes back as in the original. F2 goes to the starmap.
#pragma once

#include "ui/screen.h"
#include "ui/text.h"

namespace ig2::ui {

class Device;
class TopBar;

class Placeholder : public Screen {
public:
    Placeholder(Game& game, Device& dev, Text& text, int view) : game_(game), dev_(dev), text_(text), view_(view) {}
    void enter() override;
    void draw() override;

private:
    Game& game_;
    Device& dev_;
    Text& text_;
    int view_;
};

} // namespace ig2::ui
