#pragma once

#include "mealkit/core/Reflect.h"
#include "mealkit/core/Types.h"

// Match start data (mealkit/game/Loadout.h): each player picks it before the match, and the host confirms it at start and sends it to everyone.
// Match start (Headless::startWorld) and the late join command (sim/Commands.cpp) copy it into the player slot (state), and the simulation only reads that copy. Sent via memcpy, so no strings.
namespace coop {

MEALKIT_STRUCT(Loadout) {
    MEALKIT_FIELD(mealkit::u32, body, 0, "Hero body (row of tables/bodies.table)");
};

} // namespace coop
