#include "ui/placeholder.h"

#include "core/game.h"
#include "ui/device.h"

#include <cstdio>

namespace ig2::ui {

namespace {
const char* view_name(int view)
{
    switch (view) {
    case 1: return "HELP";
    case 3: return "COLONY";
    case 4: return "RESEARCH";
    case 5: return "DESIGN";
    case 6: return "DIPLOMACY";
    case 7: return "SPIES";
    case 8: return "TRADE";
    case 9: return "INFO";
    case 10: return "MESSAGES";
    case 11: return "SPACE BATTLE";
    case 13: return "OPTIONS";
    case 14: return "NETWORK LOBBY";
    case 15: return "MAIN MENU";
    case 16: return "NETWORK CONNECT";
    default: return "SCREEN";
    }
}
} // namespace

void Placeholder::enter()
{
    Memory& m = game_.mem;
    // HelpUI_EnterScreen, MessagesUI_EnterScreen and OptionsUI_EnterScreen remember the
    // view to go back to (g_HelpUI_ReturnView, g_MessagesUI_ReturnView,
    // g_OptionsUI_ReturnView); the others' are not ported, so only options' is kept
    if (view_ == 0xd)
        m.at<int32_t>(0x990b04) = m.at<int32_t>(0x96e328); // g_OptionsUI_ReturnView = g_SetUpViewMode
    m.at<int32_t>(0xa03b84) = 0; // g_UI_ElementCount: none of its own
    m.at<int32_t>(0xa03b70) = 0; // g_UI_MaskResource
}

void Placeholder::draw()
{
    dev_.clear(0xff000000);
    char line[96];
    std::snprintf(line, sizeof line, "%s (VIEW %d) IS NOT PORTED YET", view_name(view_), view_);
    text_.draw(line, 320, 220, 0, 3, 3, 3);
    text_.draw(view_ == 0xd ? "ESC: BACK    F2: STARMAP" : "F2: STARMAP    ESC: OPTIONS", 320, 240, 0, 3, 3, 3);
}

} // namespace ig2::ui
