#pragma once

#include "mealkit/asset/ModelCache.h"
#include "mealkit/asset/RootMotion.h"
#include "mealkit/core/Composition.h"
#include "mealkit/core/Math.h"
#include "mealkit/core/Random.h"
#include "mealkit/session/Session.h"
#include "mealkit/physics/PhysicsWorld.h"
#include "mealkit/scene/Scene.h"
#include "matchflow/sim/MatchFlowSystem.h" // source module modules/matchflow
#include "mealkit/sim/Movement.h"
#include "mealkit/sim/NavGrid.h"
#include "mealkit/sim/NavMesh.h"
#include "mealkit/sim/Pool.h"
#include "mealkit/sim/TickEvents.h"
#include "mealkit/sim/TickTimer.h"
#include "sim/Objects.h"
#include "sim/Tables.h"
#include "sim/Tuning.h"

#include <vector>

// Deterministic simulation of the co-op game (physics: Jolt): 1-4 heroes cross a hill terrain to the goal while chasers hunt them.
// A caught hero is knocked down (active ragdoll) and stays down until a teammate stands next to them long enough.
// sim/ folder rules (checked by SimCheck at build time): no CRT trig, real time, rand, renderer/platform headers, or mutable global state.
// State is declared with MEALKIT_FIELD: the hash (desync detection), snapshots (rewind/shadow simulation), and the editor [State] panel use the declarations as is.
namespace coop {

using mealkit::f32;
using mealkit::i8;
using mealkit::Quat;
using mealkit::u32;
using mealkit::u64;
using mealkit::u8;
using mealkit::Vec3;

inline constexpr u8 kButtonJump = 1;
inline constexpr u8 kButtonPush = 2; // shove: stuns chasers nearby

// Player input sent over the network (8 bytes). The move direction is already a world direction (camera relative on the view side).
struct GameInput {
    i8 moveX = 0; // -127..127
    i8 moveZ = 0;
    u8 buttons = 0;
    u8 reserved[5] = {};
};
static_assert(sizeof(GameInput) == mealkit::session::kInputBytes);

// ---------------------------------------------------------------- Players, controllers, Pawns (same split as samples/sandbox)
using mealkit::sim::Id;
using mealkit::sim::TickTimer;
struct Controller;
struct Pawn;
inline constexpr u32 kAiPathPoints = 16; // waypoints kept per chaser (a longer path is searched again from its end)

MEALKIT_ENUM(PawnKind, u8, Hero, Chaser); // enums with names: the editor [State] panel and scenario tests read them by name
MEALKIT_ENUM(ControllerKind, u8, None, Player, Chaser);

MEALKIT_STRUCT(Pawn) {
    MEALKIT_FIELD(PawnKind, kind, PawnKind::Hero, "Kind");
    MEALKIT_FIELD(Id<Controller>, owner, {}, "Controller that steers it");
    MEALKIT_FIELD(Vec3, position, {}, "Position");
    MEALKIT_FIELD(Vec3, velocity, {}, "Velocity");
    MEALKIT_FIELD(mealkit::sim::Mover, mover, {}, "Movement (mode, physics body, on the ground)");
    MEALKIT_FIELD(TickTimer, shove, {}, "Shove cooldown");      // heroes
    MEALKIT_FIELD(bool, downed, false, "Downed");               // heroes: caught, waiting for a teammate
    MEALKIT_FIELD(u32, revive, 0, "Revive progress (ticks)");            // heroes: ticks a teammate has stood next to them
    MEALKIT_FIELD(TickTimer, stunned, {}, "Stunned");              // chasers: shoved or just caught someone
    MEALKIT_FIELD(TickTimer, lunge, {}, "Lunge cooldown");       // chasers
    MEALKIT_FIELD(bool, lunging, false, "Lunging");           // chasers: moved by the lunge clip (tables/motion.table)
    MEALKIT_FIELD(u32, lungeTick, 0, "Lunge progress (ticks)");
    MEALKIT_FIELD(Vec3, lungeDirection, {}, "Lunge direction");
};

MEALKIT_STRUCT(Controller) {
    MEALKIT_FIELD(ControllerKind, kind, ControllerKind::None, "Kind");
    MEALKIT_FIELD(u32, slot, 0, "Player slot");   // kind == Player
    MEALKIT_FIELD(u32, spawnIndex, 0, "Spawn number"); // heroes: scene spawn point, chasers: chaser spawn index
    MEALKIT_FIELD(Id<Pawn>, pawn, {}, "Pawn it controls");
    MEALKIT_FIELD(TickTimer, respawn, {}, "Respawn");
    MEALKIT_FIELD(Id<Pawn>, prey, {}, "Chasing");  // chasers
    MEALKIT_FIELD(TickTimer, aiThink, {}, "Thinks next");
    MEALKIT_FIELD(bool, aiRepath, false, "Waiting for a path");
    MEALKIT_ARRAY(Vec3, kAiPathPoints, aiPath, "Path points");
    MEALKIT_FIELD(u32, aiPathCount, 0, "Number of path points");
    MEALKIT_FIELD(u32, aiPathNext, 0, "Next path point");
};

MEALKIT_STRUCT(PlayerSlot) {
    MEALKIT_FIELD(bool, connected, false, "Connected");
    MEALKIT_FIELD(u32, body, 0, "Body (row of bodies.table)");
    MEALKIT_FIELD(u32, downs, 0, "Times downed");
    MEALKIT_FIELD(u32, revives, 0, "Teammates revived");
    MEALKIT_FIELD(Id<Controller>, controller, {}, "Controller");
};

// Simulation → view notifications. sim/ only writes them. Kind names are reactions in assets/game.feedback.
MEALKIT_ENUM(EventKind, u8, Push, Spawn, Fall, Jump, Impact, Caught, Revive, Stunned, Countdown, MatchStart, MatchEnd,
             RoundEnd, Lunge);
inline constexpr u8 kNoPlayer = 0xFF;

MEALKIT_STRUCT(GameEvent) {
    MEALKIT_FIELD(EventKind, kind, EventKind::Push, "Kind");
    MEALKIT_FIELD(u8, player, kNoPlayer, "Player slot (255: a chaser)");
    MEALKIT_FIELD(Id<Pawn>, pawn, {}, "Pawn (Push, Stunned)"); // The Pawn it happened to: the shover, the stunned chaser (a position can't tell two apart)
    MEALKIT_FIELD(Vec3, position, {}, "Position");
    MEALKIT_FIELD(f32, value, 0.0f, "Push: range (m), Impact: speed (m/s), Countdown: seconds left, Round end: 1 won, 0 lost");
};

inline GameEvent makeEvent(EventKind kind, u8 player, Vec3 position, f32 value, Id<Pawn> pawn = {}) {
    GameEvent e;
    e.kind = kind;
    e.player = player;
    e.pawn = pawn;
    e.position = position;
    e.value = value;
    return e;
}
inline constexpr u32 kMaxEventsPerTick = 64;

using MatchPhase = matchflow::FlowPhase;

MEALKIT_STRUCT(WorldState) {
    MEALKIT_FIELD(u32, tick, 0, "Tick");
    MEALKIT_FIELD(u32, playerCount, 0, "Player count");
    MEALKIT_ARRAY(PlayerSlot, mealkit::session::kMaxPlayers, slots, "Player slot");
    MEALKIT_FIELD(mealkit::sim::Pool<Controller>, controllers, {}, "Controller");
    MEALKIT_FIELD(mealkit::sim::Pool<Pawn>, pawns, {}, "Pawn");
    MEALKIT_FIELD(mealkit::Pcg32, aiRng, {}, "AI random numbers");
    MEALKIT_FIELD(u32, goalTicks, 0, "Ticks everyone has been in the goal");
    MEALKIT_FIELD(mealkit::systems::ComponentStore, parts, {}, "Module components (assets/game.compose)");
};

struct World {
    World() = default;
    World(const World&) = delete;
    World& operator=(const World&) = delete;

    // composition, flowRows: assets/game.compose and tables/flow.table (the app reads them).
    // playerBodies: bodies.table row index per player (loadout, 0 if none). physicsThreads = 0 matches the core count.
    void reset(u64 seed, u32 playerCount, const Tuning& tuning, const mealkit::sim::Table<BodyKind>& bodyKinds,
               const std::vector<u32>& playerBodies, const mealkit::scene::Scene& scene, mealkit::asset::ModelCache& models,
               u32 tickRate, const mealkit::systems::Composition& composition, const mealkit::sim::Table<FlowRow>& flowRows,
               u32 physicsThreads = 0);
    void setTuning(const Tuning& value); // editor solo play only
    void step(const mealkit::session::TickInputs& inputs);
    u64 hash() const;
    u32 activeBodies() const { return physics.activeBodyCount(); }

    // Data decided at match start (scene, tuning)
    u32 tickRate = 30;
    f32 tickDt = 1.0f / 30.0f; // const-ok: default (reset sets it from the project tick rate)
    struct ChaserSpawn {
        Vec3 position;
        u32 count = 0;
    };
    std::vector<Vec3> spawns;             // hero spawn points (scene spawn objects, also where fallen heroes come back)
    std::vector<ChaserSpawn> chaserSpawns; // ChaserSpawn objects in scene order
    Vec3 arenaMin, arenaMax;               // MatchArea: falling below the bottom = back to a spawn point
    Vec3 goalMin, goalMax;                 // GoalArea: everyone up inside it wins the round
    bool hasGoal = false;
    Tuning tuning;
    // Runs the module systems of state.parts as assets/game.compose says (set up at reset, the same on every peer, not state)
    mealkit::systems::Runner systems;
    mealkit::sim::Table<BodyKind> bodyKinds;
    // Where chasers can walk: the mesh baked in the editor (assets/navmesh/<scene>.navmesh), or without one a grid made at reset from the
    // static scene. Both are the same on every peer
    mealkit::sim::NavMesh navMesh;
    mealkit::sim::NavGrid nav;
    mealkit::sim::NavMeshSearch navMeshSearch; // A* scratch memory (not state)
    mealkit::sim::NavSearch navSearch;
    mealkit::asset::RootMotions motions; // clips that move characters (tables/motion.table)

    WorldState state;
    GameInput inputs[mealkit::session::kMaxPlayers] = {};
    mealkit::physics::PhysicsWorld physics;
    mealkit::sim::TickEvents<GameEvent, kMaxEventsPerTick> events; // cleared at the start of step, not hashed
};

// Lookups also used by the view side (read only)
// Phase, round and winners. Without matchflow in game.compose the match has no phases: always Playing, no rounds
matchflow::MatchFlow matchFlow(const WorldState& state);
const Pawn* playerPawn(const WorldState& state, u32 slot); // nullptr while waiting to respawn
u8 pawnPlayer(const WorldState& state, const Pawn& pawn);  // kNoPlayer for chasers
const BodyKind* bodyOf(const World& world, u8 player);     // a hero's body kind (nullptr for chasers or an empty table)
// Revive progress of a downed hero (0..1)
f32 reviveProgress(const World& world, const Pawn& pawn);

} // namespace coop
