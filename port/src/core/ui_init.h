// The screens' state that a new game resets (InitializeGameSession calls these).
// Strings the original keeps as heap CStrings are kept in Game; their pointer
// slots in the image are marked with Game::heap_pointer.
#pragma once

#include "core/game_fwd.h"

namespace ig2 {

void init_trade(Game& game);                 // InitTrade 0x649600 (TradeUI_InitTicker 0x646560)
void design_load_slot_type_names(Game& game); // Design_LoadSlotTypeNames 0x476f10: txt19 groups 1, 2
void init_colony_view(Game& game);           // InitColonyView 0x4560f0: text\maffia.txt, earthquake state

// ResearchUI_InitState (0x4f7550) and LoadResearchInfoText (0x4f6a60):
// text\res_info.txt, four lines per item into 0x21c-byte records from
// g_ResearchInfoText; the second line is written over the first (at +0), the
// third at +0xb4, the fourth at +0x168.
void research_ui_init_state(Game& game);

void sync_game_state(Game& game); // SyncGameState 0x524db0: a new list of 100 game info entries

} // namespace ig2
