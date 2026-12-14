// The event notifications: the lines of text\uzenet.txt that go to the status bar's
// queue and to the top bar's message list (AddGameMessage 0x55a8f0,
// AddGameMessage_TwoParams 0x55ab40, ShowNotification 0x55a670). Their state is the
// original's globals in the memory image, which the save carries.
#pragma once

#include <cstdint>
#include <string>

namespace ig2 {
struct Game;

// AddGameMessage(id, text, urgent, now): the uzenet.txt line numbered `id` (text from
// column 5), its first %1 replaced by `p1`, to ShowNotification. Nothing when no line
// has that number. (The original reopens the file each time.)
void add_game_message(Game& game, int id, const std::string& p1, bool urgent, bool now);
// AddGameMessage_TwoParams: also the first %2 (in the line after %1 is filled in)
void add_game_message2(Game& game, int id, const std::string& p1, const std::string& p2, bool urgent, bool now);

// ShowNotification(text, id, urgent, now), unless a tutorial event is running:
// - the text is cut to 53 characters;
// - it goes on the message list (g_MessageList, 1-based, at most 10: the oldest
//   drops off);
// - unless it is the line on show (g_StatusBar_Text) or queued already, it joins the
//   status bar's queue (g_StatusBar_Queue, 1-based, 10): urgent lines go in front of
//   the non-urgent ones and take the last place of a full queue; then an urgent line
//   cuts a non-urgent line on show short, and `now` cuts any.
void show_notification(Game& game, const std::string& text, int id, bool urgent, bool now);

// Strings the callers pass: a planet's name (the start of its record), an item's
// name (g_Item_Name + item * 0x114), an empire's race name (g_Empire_RaceNames_Array,
// s_text 0x11/1/(e + 0x21)), a C string in the memory image.
std::string planet_name(const Game& game, int planet);
std::string item_name(const Game& game, int item);
std::string race_name(const Game& game, int empire);
std::string mem_string(const Game& game, uint32_t address);
// String_CreateLocalized (0x466540): in Hungarian (g_Language 4) the articles fixed
// (String_FixHungarianArticles), else the text as it is
std::string string_create_localized(const Game& game, const std::string& text);

} // namespace ig2
