#pragma once

#include "sim/World.h"
#include "view/ViewTuning.h"

#include "mealkit/core/Reflect.h"
#include "screens/view/Chat.h" // source module modules/screens

#include <array>
#include <string>

// View models for game screen UI (mealkit/ui/Ui.h). The view side fills state → view model every frame, and assets/ui/*.ui binds by field name.
// The UI only reads these values (buttons fire actions; changes to the simulation are sent by GameSession as confirmed commands).
namespace coop {

MEALKIT_STRUCT(PlayerRowVm) {
    MEALKIT_FIELD(std::string, name, {}, "Name");
    MEALKIT_FIELD(mealkit::u32, falls, 0, "Times downed");
    MEALKIT_FIELD(bool, you, false, "My row");
    MEALKIT_FIELD(mealkit::Color, color, {}, "Player color");
    MEALKIT_FIELD(mealkit::u32, ping, 0, "Round trip to the host (ms)");
    MEALKIT_FIELD(bool, pingGood, false, "Ping is shown (good)");
    MEALKIT_FIELD(bool, pingBad, false, "Ping is shown (bad)");
};

MEALKIT_VIEWMODEL(HudVm) {
    MEALKIT_FIELD(bool, devBuild, false, "Development build (shows debug buttons, never in an exported game)");
    MEALKIT_FIELD(std::string, playerName, {}, "My name (split screen)");
    MEALKIT_FIELD(mealkit::Color, playerColor, {}, "My color (split screen)");
    MEALKIT_FIELD(mealkit::f32, time, 0.0f, "Match time left (s, time played in an endless match)");
    MEALKIT_FIELD(mealkit::u32, countdown, 0, "Countdown to the start (s, 0: none)");
    MEALKIT_FIELD(bool, go, false, "The match has just begun (shows Go!)");
    MEALKIT_FIELD(mealkit::f32, pushReady, 1.0f, "Push ready (0..1)");
    MEALKIT_FIELD(bool, alive, true, "My character is in the match");
    MEALKIT_FIELD(bool, downed, false, "I am downed");
    MEALKIT_FIELD(mealkit::u32, revive, 0, "Revive progress (%)");
    MEALKIT_FIELD(mealkit::u32, goalMeters, 0, "Distance to the goal (m)");
    MEALKIT_FIELD(bool, showGoal, false, "Distance to the goal is shown");
    MEALKIT_FIELD(bool, won, false, "Won (end of the round)");
    MEALKIT_FIELD(bool, lost, false, "Lost (end of the round)");
    MEALKIT_FIELD(mealkit::u32, totalFalls, 0, "Record: times downed in all matches (save)");
    MEALKIT_FIELD(mealkit::u32, playMinutes, 0, "Record: time played (min, save)");
    MEALKIT_LIST(PlayerRowVm, players, mealkit::session::kMaxPlayers, "Players");
    MEALKIT_LIST(screens::ChatLineVm, chat, 5, "Chat (the newest lines, for a moment)");
    MEALKIT_FIELD(bool, chatOpen, false, "Typing a chat line");
    MEALKIT_FIELD(std::string, scriptText, {}, "Text set by a script (assets/scripts, value name hud)");
    MEALKIT_FIELD(std::string, waiting, {}, "Player whose input the match waits for (a player setting turns it off)");
    MEALKIT_FIELD(std::string, chatDraft, {}, "Chat line being typed");
};

MEALKIT_VIEWMODEL(NameTagVm) {
    MEALKIT_FIELD(std::string, name, {}, "Name");
    MEALKIT_FIELD(bool, you, false, "Me");
    MEALKIT_FIELD(bool, speaking, false, "Speaking in voice chat");
    MEALKIT_FIELD(mealkit::Color, color, {}, "Player color");
};

// State → HUD (every frame). names: a name per player index (set in the lobby)
void fillHud(const World& world, u8 localPlayer, const ViewTuning& look,
             const std::array<std::string, mealkit::session::kMaxPlayers>& names, HudVm& vm);

} // namespace coop
