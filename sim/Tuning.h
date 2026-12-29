#pragma once

#include "mealkit/core/Math.h"
#include "mealkit/core/Reflect.h"
#include "mealkit/sim/Movement.h"
#include "mealkit/sim/NavGrid.h"

// Game tuning values: assets/game.tuning (editor [Tuning] panel). The World copies it at match start and reads it as world.tuning.
// In multiplayer it's fixed at match start and goes into the content hash. Per-map values go in scene objects (sim/Objects.h),
// hero body kinds in tables/bodies.table, display-only values in view/ViewTuning.h.
namespace coop {

MEALKIT_STRUCT(Tuning) {
    // Match: phases, rounds and time limits are `use matchflow` in assets/game.compose
    MEALKIT_FIELD(mealkit::Ticks, goalHold, mealkit::Ticks::seconds(1.0f), "Everyone in the goal for this long wins (s)");
    // Heroes (movement mode per body kind in tables/bodies.table)
    MEALKIT_FIELD(mealkit::sim::MoveTuning, move, {}, "Hero movement");
    MEALKIT_FIELD(mealkit::Vec3, gravity, (mealkit::Vec3{0.0f, -20.0f, 0.0f}), "Gravity (m/s²)");
    MEALKIT_FIELD(mealkit::f32, heroHalfHeight, 0.9f, "Hero half height (m)");
    MEALKIT_FIELD(mealkit::f32, heroRadius, 0.45f, "Hero radius (m)");
    MEALKIT_FIELD(mealkit::f32, heroMass, 80.0f, "Hero mass (kg)");
    MEALKIT_FIELD(mealkit::f32, spawnSpacing, 1.2f, "Step aside this far when there are more players than spawn points (m)");
    MEALKIT_FIELD(mealkit::Ticks, respawn, mealkit::Ticks::seconds(2.0f), "Back in the match this long after a fall (s)");
    // Shove (push button): stuns chasers nearby and throws them back
    MEALKIT_FIELD(mealkit::Ticks, shoveCooldown, mealkit::Ticks::seconds(1.5f), "Shove cooldown (s)");
    MEALKIT_FIELD(mealkit::f32, shoveRadius, 3.5f, "Shove range (m)");
    MEALKIT_FIELD(mealkit::f32, shoveSpeed, 12.0f, "Shove speed, sideways (m/s)");
    MEALKIT_FIELD(mealkit::f32, shoveLift, 5.0f, "Shove speed, upward (m/s)");
    MEALKIT_FIELD(mealkit::Ticks, shoveStun, mealkit::Ticks::seconds(2.5f), "A shoved chaser stands still this long (s)");
    // Caught and revived
    MEALKIT_FIELD(mealkit::f32, catchRadius, 1.1f, "Chasers catch from this close (m)");
    MEALKIT_FIELD(mealkit::f32, catchKnock, 6.0f, "Knocked back when caught (m/s)");
    MEALKIT_FIELD(mealkit::Ticks, catchRest, mealkit::Ticks::seconds(4.0f), "A chaser rests this long after a catch (s)");
    MEALKIT_FIELD(mealkit::f32, reviveRadius, 2.5f, "Revive distance (m)");
    MEALKIT_FIELD(mealkit::Ticks, reviveTime, mealkit::Ticks::seconds(1.5f), "Reviving takes (s)");
    // Chasers (AI on the navigation mesh, or a grid in scenes without one)
    MEALKIT_FIELD(mealkit::sim::MoveTuning, chaserMove, {}, "Chaser movement");
    MEALKIT_FIELD(mealkit::f32, chaserSpeedScale, 0.72f, "Chaser move speed (times the hero's)");
    MEALKIT_FIELD(mealkit::f32, chaserHalfHeight, 0.8f, "Chaser half height (m)");
    MEALKIT_FIELD(mealkit::f32, chaserRadius, 0.5f, "Chaser radius (m)");
    MEALKIT_FIELD(mealkit::f32, chaserMass, 120.0f, "Chaser mass (kg)");
    // Lunge: how far and how fast is the clip's (tables/motion.table)
    MEALKIT_FIELD(mealkit::f32, lungeRange, 4.0f, "Chasers lunge from this close (m, 0: never)");
    MEALKIT_FIELD(mealkit::Ticks, lungeCooldown, mealkit::Ticks::seconds(5.0f), "Lunge cooldown (s)");
    MEALKIT_FIELD(mealkit::f32, sightRadius, 22.0f, "Chasers notice heroes from this far (m)");
    MEALKIT_FIELD(mealkit::Ticks, aiThink, mealkit::Ticks::seconds(0.75f), "Chasers think this often (s)");
    MEALKIT_FIELD(mealkit::f32, wanderRadius, 8.0f, "Chasers wander this far without a target (m)");
    MEALKIT_FIELD(mealkit::sim::NavBakeSettings, nav, {}, "Pathfinding grid (scenes without a navigation mesh)");
    MEALKIT_FIELD(mealkit::u32, aiPathsPerTick, 2, "Path searches per tick (in controller order)");
    MEALKIT_FIELD(mealkit::u32, aiPathExpand, 4096, "Most cells one path search looks at");
    MEALKIT_FIELD(bool, navDebug, false, "Draw the paths found (debug)");
    // Scene and view notifications
    MEALKIT_FIELD(mealkit::f32, solidFriction, 0.8f, "Friction of the scene's solids");
    MEALKIT_FIELD(mealkit::f32, impactSpeed, 4.0f, "Slowest crash that is reported (m/s)");
    MEALKIT_FIELD(mealkit::u32, impactsPerTick, 6, "Most crashes reported per tick (the hardest ones)");
};

} // namespace coop
