#pragma once

#include "mealkit/core/Reflect.h"
#include "sim/Tables.h"

#include <string>

// Scene object kinds declared by the game (editor [Add] menu). The World reads them at match start (sim/World.cpp loadScene).
// Values that differ per map go into these objects instead of code constants (docs/CODING_MODEL.md "Where to put numbers").
namespace coop {

// Match area (one per scene). Width/depth = where chasers may go, bottom = falling below it sends a hero back to a spawn point
MEALKIT_OBJECT(MatchArea) {
    static constexpr const char* kObjectLabel = "Match area";
    static constexpr mealkit::u32 kObjectFlags = mealkit::reflect::kObjectArea;
};

// The goal (one per scene): the round is won when every connected hero stands inside it, none of them down
MEALKIT_OBJECT(GoalArea) {
    static constexpr const char* kObjectLabel = "Goal";
    static constexpr mealkit::u32 kObjectFlags = mealkit::reflect::kObjectArea;
};

// Where chasers appear at the start of a round (and come back after falling off)
MEALKIT_OBJECT(ChaserSpawn) {
    static constexpr const char* kObjectLabel = "Chaser spawn point";
    static constexpr mealkit::u32 kObjectFlags = mealkit::reflect::kObjectMarker; // not drawn in the game
    MEALKIT_FIELD(mealkit::u32, count, 1, "Chasers");
};

// A trigger volume for flow rows (modules/objects): put `use objects.trigger` under `kind Zone` in game.compose, and a row
// `when objects.trigger.enter` with `from <tag>` runs when a hero walks in (chasers don't set it off)
MEALKIT_OBJECT(Zone) {
    static constexpr const char* kObjectLabel = "Zone";
    static constexpr mealkit::u32 kObjectFlags = mealkit::reflect::kObjectArea;
    MEALKIT_FIELD(std::string, tag, "", "Tag|The name the from column of flow.table uses for this object|pick=list:flow.from");
};

} // namespace coop
