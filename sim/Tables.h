#pragma once

#include "mealkit/asset/RootMotion.h"
#include "mealkit/core/Composition.h"
#include "mealkit/core/Reflect.h"
#include "mealkit/sim/Movement.h"
#include "mealkit/sim/Table.h"

// Definition data tables (docs/CODING_MODEL.md "Many items of the same shape"): assets/tables/*.table, editor [Tables] panel.
namespace coop {

// Hero body kinds: chosen per player via match start data (loadout). Players who didn't choose get the first row
MEALKIT_STRUCT(BodyKind) {
    MEALKIT_FIELD(mealkit::f32, speedScale, 1.0f, "Move speed (times)");
    MEALKIT_FIELD(mealkit::f32, massScale, 1.0f, "Mass (times)");
    MEALKIT_FIELD(mealkit::sim::MoveMode, movement, mealkit::sim::MoveMode::Ragdoll, "Movement mode");
};
MEALKIT_TABLE(BodyKind, "tables/bodies.table", 0);

// Clips that move characters in the simulation (asset/RootMotion.h): the chasers' lunge
using mealkit::asset::RootMotionRow;
MEALKIT_TABLE(RootMotionRow, "tables/motion.table", 0);

// Flow rows: one event of a composed system -> one action (engine docs/MODULES.md "Flow rows"). None yet: kits and designers add them
using mealkit::systems::FlowRow;
MEALKIT_TABLE(FlowRow, "tables/flow.table", 0);

} // namespace coop
