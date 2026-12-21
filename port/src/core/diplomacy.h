// Diplomacy: the special negotiations text (diplomac\special.eng) and the
// message system's start state.
#pragma once

#include "core/game_fwd.h"

#include <string>
#include <vector>

namespace ig2 {

// One special negotiation (0x48-byte records from g_DiploSpecial_Id 0x8a78c0):
// +0 id, +4 title (char array), +0x38 and +0x3c two CStrings, +0x40 / +0x44 arrays
// of n CStrings (the lines and their answers).
struct DiploSpecial {
    std::string text38, text3c;
    std::vector<std::string> lines1, lines2;
};

// Diplomacy_LoadSpecials (0x490090): once per run (g_DiploSpecial_Loaded). Lines
// starting with ';' and empty ones are skipped; trailing chars <= 0x1f (signed:
// bytes >= 0x80 too) are cut. A record is "#id/n" (n 1..5), then "- " lines: the
// title, two texts, then n pairs of lines.
void diplomacy_load_specials(Game& game);

// Diplomacy_AddSpecial (0x490420)(special id, empire): a story's option in the
// diplomacy menu of that empire, into the first free active entry (nothing for an id
// special.eng does not have). Diplomacy_RemoveStoryOption (0x4904c0) takes it off.
void diplomacy_add_special(Game& game, int id, int empire);
void diplomacy_remove_special(Game& game, int id, int empire);
// Diplomacy_MakePeace (0x521c80): relation 3 both ways, attacks stopped, 600 peace days
void diplomacy_make_peace(Game& game, int a, int b);
// Diplomacy_SetNonaggressionPact (0x5d9704): Diplomacy_MakePeace, then relation 4 both ways.
void diplomacy_set_nonaggression_pact(Game& game, int a, int b);

// InitMessageSystem (0x489490): the specials, the 23 diplomatic event slots, and
// per empire birthday month and emperor age (and three unused numbers) from the C
// runtime's rand() after srand(time(0)): they differ in every game.
void init_message_system(Game& game);

// ProcessDiplomacyAI (0x491f20), each day: with diplomacy on, every pair's days
// since the last computer message (g_Diplomacy_DaysSinceAIMessage) grow by one;
// a computer empire that knows another and has not written to it for over 300
// days (30 with cheats) speaks with chance 1/100: offers (peace, cease fire, pact,
// alliance, trade), talk, threats, breaking treaties and war, in the order of
// ig2source docs/diplomacy.md. The message goes through Diplomacy_SendMessage:
// delivery, the receiver's judgement and answer, and an accepted treaty's effect
// (exchanges, requests and gifts, categories 1-4, included).
void process_diplomacy_ai(Game& game);

// Diplomacy_ProcessCommands (0x4829b0): the step's diplomacy commands 0x3d..0x41.
struct StepCommands;
void diplomacy_commands(Game& game, StepCommands& cmds);

// OnEmpireMet (0x480860)(e, notify): the player meets empire e (1..8, not race 5,
// not the player): it gets a diplomatic event slot (g_DiplomaticEvents, the
// controller type copied in), and with notify a message (not ported).
void diplomacy_on_empire_met(Game& game, int e, bool notify);

// Diplomacy_DeclareWar (0x47dc70)(a, b, declared, skip): nothing for empires 9 and
// 10 or a pair already at war. Otherwise both know each other, b's trust in a is
// capped at 2,000, every other empire c that knows a and is not at war or in hold
// fire with b (and is not `skip`) gains a grudge against a (g_Diplomacy_WarGrudge_*,
// by the old status and whether it was declared) and, as b's ally or pact partner,
// loses 5,000 or 2,000 trust in a; then the pair is at war and their trade agreement
// ends. The player meets an empire it declares war on, or that declares war on it;
// the war message is not ported.
void diplomacy_declare_war(Game& game, int a, int b, bool declared, int skip);

// GetDiplomaticRelationship (0x47d9c0)(e1, e2, mode, request, forced): the tone (text
// variant) of a message, for the diplomacy screen (mode 2: e1's own message; mode 3:
// an answer, its coin flips on stream 9 with the state restored).
int diplomacy_relationship(Game& game, int e1, int e2, int mode, int request, bool forced);

// Diplomacy_SendWarDeclaration (0x482940)(a, b): a declares war on b, by message when
// the diplomacy screens are on.
void diplomacy_send_war_declaration(Game& game, int a, int b);

// Diplomacy_DailyUpdate (0x48f540), every tick: once a day (g_Diplomacy_LastUpdateDay),
// on 1 January the emperors grow a year older and their birthday flags clear;
// with the message system up, pending diplomatic offers whose terms no longer hold
// (a hostage gone, a planet changed hands, an alliance or war in the way) are
// cancelled.
void diplomacy_daily_update(Game& game);

} // namespace ig2
