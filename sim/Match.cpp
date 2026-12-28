// Match flow: the matchflow module's system under `kind Match` in assets/game.compose, with co-op rules (every player is side 0). The team
// loses when time runs out or everyone is down at once (elimination), and wins when all connected heroes stand up inside the goal for
// goalHold ticks (finishRound). updateMatch writes who is playing into the system and steps it itself (Runner::stepByGame), and this file
// calls the game's own functions on each phase change.
#include "sim/Systems.h"

namespace coop {
namespace {

// Every connected hero is up and inside the goal
bool teamAtGoal(const World& world) {
    const WorldState& s = world.state;
    bool anyone = false;
    for (u32 i = 0; i < s.playerCount; ++i) {
        if (!s.slots[i].connected) continue;
        const Pawn* p = playerPawn(s, i);
        if (!p || p->downed) return false;
        const Vec3& q = p->position;
        if (q.x < world.goalMin.x || q.x > world.goalMax.x || q.z < world.goalMin.z || q.z > world.goalMax.z ||
            q.y < world.goalMin.y || q.y > world.goalMax.y)
            return false;
        anyone = true;
    }
    return anyone;
}

// New round: everyone back at the spawn points, chasers too (the first round's Pawns come from World::reset)
void onRoundStart(World& world) {
    WorldState& s = world.state;
    s.goalTicks = 0;
    const u32 round = matchFlow(s).round;
    if (round > 1) {
        for (auto [id, c] : s.controllers) {
            const Id<Pawn> pawn = c.pawn;
            unpossess(world, id);
            if (s.pawns.alive(pawn)) s.pawns.destroy(pawn); // the body is deleted at the end of the tick
            c.respawn = {};                                  // respawnPawns makes a new one this tick
            c.prey = {};
            c.aiPathCount = c.aiPathNext = 0;
        }
    }
    world.events.push(makeEvent(EventKind::MatchStart, kNoPlayer, {}, static_cast<f32>(round)));
}

void onRoundEnd(World& world) {
    const bool won = matchFlow(world.state).roundWinner == 0;
    world.events.push(makeEvent(EventKind::RoundEnd, kNoPlayer, {}, won ? 1.0f : 0.0f));
}

// Tells the system who is playing and steps it. A hero counts as alive while up (or still waiting to respawn after a fall)
void stepMatch(World& world) {
    WorldState& s = world.state;
    matchflow::Match* match = s.parts.edit<matchflow::Match>("Match", 0, "matchflow");
    if (!match) return; // not in game.compose: no phases (matchFlow)
    match->present = match->alive = 0;
    for (u32 i = 0; i < s.playerCount; ++i) {
        const Pawn* p = playerPawn(s, i);
        if (s.slots[i].connected) match->present |= 1u << i;
        if (!p || !p->downed) match->alive |= 1u << i;
    }
    const MatchPhase before = match->flow.phase;
    world.systems.stepSystem(s.parts, s.tick, "matchflow");
    onPhaseChange(world, before);
}

} // namespace

matchflow::MatchFlow matchFlow(const WorldState& state) {
    if (const matchflow::Match* match = state.parts.find<matchflow::Match>("Match", 0, "matchflow")) return match->flow;
    matchflow::MatchFlow endless;
    endless.phase = MatchPhase::Playing;
    return endless;
}

void onPhaseChange(World& world, MatchPhase before) {
    const MatchPhase phase = matchFlow(world.state).phase;
    if (phase == before) return;
    switch (phase) {
    case MatchPhase::Playing: onRoundStart(world); break;
    case MatchPhase::RoundEnd: onRoundEnd(world); break;
    case MatchPhase::Results: world.events.push(makeEvent(EventKind::MatchEnd, kNoPlayer, {}, 0.0f)); break;
    case MatchPhase::Waiting:
    case MatchPhase::Countdown: break;
    }
}

void startMatch(World& world) { stepMatch(world); } // the first transition (countdown, or straight into a round)

void updateMatch(World& world) {
    WorldState& s = world.state;
    stepMatch(world);
    const matchflow::MatchFlow flow = matchFlow(s);
    if (flow.phase == MatchPhase::Countdown) { // 3, 2, 1
        const u32 left = flow.phaseEnd.remaining(s.tick);
        if (left > 0 && left % world.tickRate == 0)
            world.events.push(makeEvent(EventKind::Countdown, kNoPlayer, {}, static_cast<f32>(left / world.tickRate)));
    }
    if (flow.phase != MatchPhase::Playing || !world.hasGoal) return;
    s.goalTicks = teamAtGoal(world) ? s.goalTicks + 1 : 0;
    if (s.goalTicks >= world.tuning.goalHold.value && world.systems.actMatch(s.parts, "matchflow", "finishRound", 0.0f, s.tick))
        onPhaseChange(world, flow.phase);
}

bool matchPlaying(const World& world) { return matchFlow(world.state).phase == MatchPhase::Playing; }

} // namespace coop
