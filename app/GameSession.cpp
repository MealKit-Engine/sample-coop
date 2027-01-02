#include "app/GameSession.h"
#include "app/Headless.h"
#include "sim/Loadout.h"
#include "sim/Commands.h"
#include "mealkit_sounds.h" // names of assets/sounds.events, made by the build

#include "mealkit/feedback/Feedback.h"
#include "mealkit/game/BenchmarkExtras.h"
#include "mealkit/game/GameData.h"
#include "mealkit/game/LiveData.h"
#include "mealkit/game/Loadout.h"
#include "mealkit/game/MatchService.h"
#include "mealkit/game/Moderation.h"
#include "mealkit/game/Save.h"
#include "mealkit/loc/Strings.h"
#include "mealkit/platform/Window.h"
#include "mealkit/settings/Settings.h"
#include "mealkit/sim/Commands.h"
#include "mealkit/ui/Ui.h"

#if MEALKIT_DEBUG_UI
#include <imgui.h>
#endif

#include <algorithm>
#include <cstring>

using namespace mealkit;

namespace coop {
namespace {

// Lobby body choice in tables/bodies.table row order: the screens module's lobby options, named in assets/strings
constexpr const char* kBodyKeys[] = {"lobby.option1", "lobby.option2", "lobby.option3"};

// The editor and development builds have debug cheats (F8 and its HUD button, the F1 window); an exported game doesn't
#if MEALKIT_DEBUG_UI
constexpr bool kDevBuild = true;
#else
constexpr bool kDevBuild = false;
#endif
constexpr u8 kDebugKey = 0x77; // F8 (virtual key code)

u32 memberBody(const session::LobbyMember& member) {
    Loadout l;
    game::readLobbyLoadout(member, l);
    return l.body;
}

} // namespace

void GameSession::loadSave(const std::string& userFolder) {
    if (m_saveLoaded) return;
    game::readSave(m_save, userFolder, "progress", kSaveVersion);
    m_saveLoaded = true;
}

// Before the match: loadout (bots get a different body per player, humans the body chosen in the lobby = save). The lobby screen picks the body (modules/screens)
void GameSession::lobby(session::Session& session, const game::PlayOptions& options, const std::string& userFolder) {
    if (options.bot) {
        Headless::botLoadout(session.localPlayer(), session);
        return;
    }
    loadSave(userFolder);
    Loadout l;
    l.body = m_save.lobbyChoice;
    game::setLoadout(session, l);
}

bool GameSession::reloadData(std::vector<std::string>& errors) {
    if (!sim().started()) return false;
    Headless::Rules rules;
    if (!Headless::loadRules(rules, errors)) return false;
    bool ok = true;
    sim().modifyWorlds([&](World& world) { // the shadow World comes to the same answer as the real one
        errors.clear();
        ok = world.systems.reload(rules.composition, rules.flowRows, world.state.parts, world.state.tick, errors);
        if (ok) game::updateRows(world.bodyKinds, rules.bodyKinds); // heroes that exist keep the mass they were made with
    });
    return ok;
}

void GameSession::setScene(const scene::Scene& scene) {
    m_scene = scene::flattened(scene); // flattens the parent/child hierarchy to world coordinates (simulation and drawing only see the flat list)
    m_sceneSource = &scene;
    m_sceneDraw.load(m_scene, &reflect::moduleObjectTypes());
}

void GameSession::start(game::GameContext& ctx, const scene::Scene& scene, const game::PlayOptions& options) {
    const session::Session& session = ctx.session;
    setScene(scene);
    m_options = options;
    Tuning tuning;
    game::loadTuning(reflect::typeOf<Tuning>(), &tuning, options.tuningPath);
    const game::MatchInfo match = game::matchInfo(session); // seed, player count, match data, per-player loadouts
    sim().start(options, game::tickDt(), [&](World& world, u32 physicsThreads) {
        Headless::startWorld(world, match, tuning, m_scene, ctx.models, physicsThreads); // same match start as headless
    });
    for (u32 i = 0; i < session.localPlayerCount(); ++i) {
        Local& local = m_locals[i];
        local.camera.load(m_scene, ctx.viewTuning<ViewTuning>().camera); // the scene's virtual cameras, assets/cutscenes/*.cutscene
        local.input.clearLatches();
        local.prediction.reset();
        local.hudVm = {};
    }
    m_lastPhase = MatchPhase::Waiting;
    m_effects = {};
    m_view.anims.clear();
    m_view.animTime = -1.0;
    m_view.deforms.clear();
    m_view.animStates.load(); // assets/animation/<set>.anim (character animation states)
    // Match sounds (assets/sounds.events "bank match") are in memory from here on; the loading screen hides the wait
    ctx.audio.setBanks({"match"});
    // Music (assets/sounds.events "music arena"): bass alone until the round starts, the tension parameter brings in drums and arpeggio
    ctx.audio.setGlobalParam("tension", 0.0f);
    ctx.audio.playMusic(sounds::music::arena);
    m_wind = ctx.audio.play2D(sounds::event::wind); // a loop, until stop()
    // View only: the simulation never hears of a beat. A rule that follows the music would count ticks
    m_pulse = 0.0f;
    m_beat = ctx.audio.listen(audio::noticeBit(audio::NoticeKind::MusicBeat), sounds::music::arena, [this](const audio::Notice&) { m_pulse = 1.0f; });
#if COOP_HAS_VOICE
    game::addBenchmarkSection("voice", [] { return voice::bandwidthText(voice::measureBandwidth()); }); // the --benchmark report gets the voice bandwidth row
#endif
#if COOP_HAS_SCRIPT
    // View scripts of the game and its mods hear the feedback events; a script's value "hud" is shown on the HUD
    m_scripts = std::make_unique<script::FeedbackScripts>(ctx.feedback, [](std::string_view line) { MEALKIT_INFO("%.*s", static_cast<int>(line.size()), line.data()); });
#endif
    loadSave(ctx.userFolder);
    ++m_save.matchesStarted;
    game::writeSave(m_save, ctx.userFolder, "progress", kSaveVersion);
    if (!ctx.ui.isOpen(m_nameTag)) m_nameTag = ctx.ui.openWorld("ui/nametag.ui");
    openHuds(ctx, session.localPlayerCount());
}

// One HUD per player on this PC, each in its view: a smaller one when the screen is split
void GameSession::openHuds(game::GameContext& ctx, u32 count) {
    for (u32 i = 0; i < count; ++i) {
        Local& local = m_locals[i];
        if (!ctx.ui.isOpen(local.hud)) {
            local.hud = ctx.ui.open(count > 1 ? "ui/hud_split.ui" : "ui/hud.ui");
            ctx.ui.bind(local.hud, local.hudVm);
        }
        if (count <= 1) continue;
        const render::Viewport part = game::splitArea(ctx.viewport, i, count);
        ctx.ui.setPlayer(local.hud, static_cast<i32>(i), &part);
    }
}

u32 GameSession::viewCount(const game::GameContext& ctx) const { return sim().started() ? ctx.session.localPlayerCount() : 1u; }

// Match end (back to lobby, left, disconnected): discard the World and close match screens. The save remains
void GameSession::stop(game::GameContext& ctx) {
#if COOP_HAS_SCRIPT
    m_scripts.reset();
#endif
    sim().stop();
    m_beat.reset();
    ctx.audio.stop(m_wind, 1.0f);
    ctx.audio.stopMusic(1.0f);
    ctx.audio.stopLines(); // the bank stays: start() of the next match loads what it needs
    ctx.audio.setSnapshot(sounds::snapshot::pause, false);
    for (Local& local : m_locals) {
        if (local.hud) ctx.ui.close(local.hud);
        local.hud = 0;
    }
    if (m_nameTag) ctx.ui.close(m_nameTag);
    m_nameTag = 0;
    m_dialogue.stop(ctx.ui);
    if (m_tracker) ctx.ui.close(m_tracker);
    m_tracker = 0;
    m_questVm = {};
    m_flow.stop(ctx);
    m_frozen = false;
    game::writeSave(m_save, ctx.userFolder, "progress", kSaveVersion);
}

void GameSession::update(game::GameContext& ctx, f64 dt) {
    session::Session& session = ctx.session;
    const ViewTuning& look = ctx.viewTuning<ViewTuning>();
    loadSave(ctx.userFolder);
#if COOP_HAS_VOICE
    m_voice.setProximity(look.voiceRange > 0.0f, look.voiceRange); // everyone is heard from where they stand
    m_voice.setBlockedPlayers(ctx.moderation.blockedMask(ctx.session)); // the players screen: block
    m_voice.update(ctx.match.network(), &ctx.audio, ctx.settings.values().voice, ctx.actions.down("voice_talk"), ctx.userFolder);
#endif
    // Screen flow: opens screens matching the session phase and handles buttons (menu/lobby/pause/results/chat)
    screens::FlowGame flow;
    flow.playerColors = look.playerColors;
    flow.choices = kBodyKeys;
    flow.memberChoice = memberBody;
    flow.localPlayers = session::kMaxLocalPlayers; // split screen
    if (sim().started()) {
        const WorldState& s = sim().world().state;
        if (const screens::Tuning* t = sim().world().systems.viewSettings<screens::Tuning>("screens")) screens::applyTuning(flow, *t);
        flow.inMatch = true;
        flow.results = matchFlow(s).phase == MatchPhase::Results;
        flow.noWinner = matchFlow(s).matchWinner == matchflow::kNoSide; // a lost round: no places or "Winner" on the results
        flow.playerCount = s.playerCount;
        for (u32 i = 0; i < s.playerCount; ++i) flow.score[i] = s.slots[i].revives; // results rank: most teammates revived
    }
    m_flow.update(ctx, flow, screens::saveFields(m_save), screens::hudChat(m_locals[0].hudVm, m_locals[0].hud), dt);
    if (m_flow.takeSaveChanged()) game::writeSave(m_save, ctx.userFolder, "progress", kSaveVersion);
    if (!sim().started()) {
        if (ctx.scene && ctx.scene != m_sceneSource) { // arena shown behind the menu
            setScene(*ctx.scene);
        }
        return;
    }

    const u32 localCount = session.localPlayerCount();
    openHuds(ctx, localCount); // the window's size may have changed
    const bool menuOpen = m_flow.blocksInput(); // during pause/chat/results: the character stands still and the camera stays
    for (u32 i = 1; i < localCount; ++i) {
        Local& local = m_locals[i];
        if (menuOpen || local.camera.brain.blocksInput()) continue;
        local.camera.controlPad(ctx.actionsOf(i), sim().world().systems);
        local.input.poll(ctx.actionsOf(i));
    }
    if (!menuOpen && !m_locals[0].camera.brain.blocksInput()) {
        m_locals[0].camera.control(ctx.window, ctx.actions, sim().world().systems);
        m_locals[0].input.poll(ctx.actions);
        // Debug cheats don't modify state directly; they're sent as confirmed commands (all peers process them on the same tick)
        // A fixed key in dev builds only: an action of input.bindings would show in the key settings of an exported game
        if (kDevBuild && ctx.window.input().keyPressed(kDebugKey)) sim::sendCommand(session, DebugStunAll{});
        if (ctx.actions.pressed("menu.settings")) ctx.settings.open(); // standard settings screen (the HUD's [Settings] button calls settings.open directly from the .ui)
    } else
        m_locals[0].camera.release(ctx.window);
    const bool hitStop = ctx.feedback.hitStop(); // freezes only the view: view clock/effects/camera focus (the simulation continues)
    if (!hitStop) m_viewTime += dt;
    m_pulse = std::max(m_pulse - static_cast<f32>(dt) / std::max(look.goalPulseSeconds, 0.01f), 0.0f);
    m_view.animStates.poll(dt); // edits to the .anim files apply while playing
    for (u32 i = 0; i < localCount; ++i) m_locals[i].camera.cutscenes.poll(dt);
    m_effects.prune(m_viewTime, look.shockwave);

    // Every confirmed tick: build and send local input, and move tick events into view effects
    auto sample = [&](u32 tick, u32 i) { // for each player on this PC
        Local& local = m_locals[i];
        GameInput gi = local.input.sample(ctx.actionsOf(i), local.camera);
        if (m_flow.blocksInput() || local.camera.brain.blocksInput()) gi = GameInput{}; // cutscenes block only input, never the simulation
        local.input.clearLatches();
        if (m_options.bot) {
            if (i == 0) Headless::botCommands(tick, session.localPlayer(), session);
            return Headless::botInput(tick, session.localPlayerAt(i));
        }
        session::PlayerInput pi;
        std::memcpy(pi.bytes, &gi, sizeof(gi));
        return pi;
    };
    auto onTick = [&](const World& world) {
        bool saveNow = false;
        for (const GameEvent& e : world.events) {
            if (e.player == session.localPlayer() && e.kind == EventKind::Caught) ++m_save.falls, saveNow = true;
            if (e.player == session.localPlayer() && e.kind == EventKind::Push) ++m_save.pushes;
            m_effects.onEvent(e, m_viewTime, look.shockwave, world.tuning.heroHalfHeight);
            onWorldEvent(e, world.state, m_viewTime, m_view); // flash on a stunned chaser
            ctx.feedback.trigger(e, session.isLocalPlayer(e.player) ? e.player : session.localPlayer()); // sound/shake/flash/hitstop are decided by the feedback table
        }
        if (saveNow) game::writeSave(m_save, ctx.userFolder, "progress", kSaveVersion);
        // Staging from simulation phases: every peer sees the same tick, so shared cutscenes start together
        const MatchPhase phase = matchFlow(world.state).phase;
        if (phase != m_lastPhase) {
            for (u32 i = 0; i < localCount; ++i) {
                GameCamera& camera = m_locals[i].camera;
                if (phase == MatchPhase::Countdown && !look.camera.introCutscene.empty())
                    camera.brain.playCutscene(camera.cutscenes, look.camera.introCutscene);
                if (phase == MatchPhase::Playing) camera.brain.stopCutscene(); // the countdown can be shorter than the clip
                camera.brain.setActive(look.camera.resultsCamera, phase == MatchPhase::Results); // game code only switches cameras on/off
            }
            // Music follows the phase: full while playing, half at round end/results (with a stinger on the next bar, which ducks the music)
            ctx.audio.setGlobalParam("tension", phase == MatchPhase::Playing ? 1.0f : phase >= MatchPhase::RoundEnd ? 0.5f : 0.0f);
            if (phase == MatchPhase::Playing) ctx.audio.say2D(sounds::event::line_go); // a dialogue line: later ones wait for it
            if (phase == MatchPhase::RoundEnd) ctx.audio.stinger(sounds::event::stinger, audio::Quantize::Bar);
            m_lastPhase = phase;
        }
        // Cutscenes flow rows ask for (camrig.cutscene in game.compose): after the staging above, so a row wins over it
        for (u32 i = 0; i < localCount; ++i)
            m_locals[i].cutsceneCue.update(world.state.parts, m_locals[i].camera.brain, m_locals[i].camera.cutscenes);
    };
    if (!m_flow.pausesSimulation()) sim().update(session, dt, sample, onTick); // pause in solo play halts the match
    ctx.audio.setSnapshot(sounds::snapshot::pause, m_flow.blocksInput()); // menus over the match: music and effects muffled (snapshot "pause")
    if (!ctx.audio.playing(m_wind)) m_wind = ctx.audio.play2D(sounds::event::wind); // it ends when the player changes the speakers

    // Moving my character ahead: by my movement inputs sent but not yet executed (view only, only during play)
    const World& world = sim().world();
    for (u32 i = 0; i < localCount; ++i) {
        LocalPrediction& prediction = m_locals[i].prediction;
        const u8 me = session.localPlayerAt(i);
        prediction.begin();
        sim().forEachPendingInput([&](u32, const session::PlayerInput& in) { prediction.addInput(world, me, in); }, i);
        prediction.update(static_cast<f32>(dt), look.prediction, matchFlow(world.state).phase == MatchPhase::Playing && playerPawn(world.state, me));
    }

    // Game screen UI: state → view model, button actions (changes to the simulation go through confirmed commands)
    std::array<std::string, session::kMaxPlayers> names;
    for (u32 i = 0; i < names.size(); ++i) names[i] = screens::Flow::playerName(ctx, i);
    for (u32 i = 0; i < localCount; ++i) fillHud(sim().world(), session.localPlayerAt(i), look, names, m_locals[i].hudVm);
    m_locals[0].hudVm.devBuild = kDevBuild;
    HudVm& hud = m_locals[0].hudVm; // what is about this PC is on the first player's
    m_save.playSeconds += static_cast<f32>(dt);
    m_saveTimer += dt;
    if (m_saveTimer >= 30.0) {
        m_saveTimer = 0.0;
        game::writeSave(m_save, ctx.userFolder, "progress", kSaveVersion);
    }
    // The quest tracker (top of the list of active quests) and the conversation box
    if (const quest::Quests* shared = quest::questsOf(world.state.parts)) {
        const quest::Files* files = world.systems.fileData<quest::Files>("quest");
        const u32 q = files ? quest::tracked(shared->log, files->book) : quest::kNone;
        if (q != quest::kNone) quest::fill(m_questVm, shared->log, files->book, files->table, q, world.state.tick, ctx.strings);
        else m_questVm = {}; // nothing left to do: the tracker is hidden
        if (!ctx.ui.isOpen(m_tracker)) {
            m_tracker = ctx.ui.open("modules/quest/ui/quest_tracker.ui");
            ctx.ui.bind(m_tracker, m_questVm);
        }
    }
    if (const auto press = m_dialogue.update(ctx.ui, ctx.strings, world.systems, world.state.parts, dt)) sim::sendCommand(session, *press);
#if MEALKIT_HAS_AUDIO
    m_dialogue.speak(ctx.audio, world.systems, world.state.parts, m_viewTime); // <<voice>> lines and the speaker's mouth
#endif
    // Network display for players (turned off in player settings): per-player ping, and who it is when stalled waiting for input
    const bool showNet = ctx.settings.values().gameplay.showNetwork && !session.isOffline();
    u32 hostPlayer = 0; // not always the first: another player takes over when the host leaves
    for (const session::LobbyMember& member : session.lobbyMembers())
        if (member.host) hostPlayer = member.player;
    for (u32 i = 0; i < hud.playersCount; ++i) {
        PlayerRowVm& row = hud.players[i];
        row.ping = session.pingMs(i);
        row.pingBad = showNet && i != hostPlayer && row.ping >= look.badPingMs;
        row.pingGood = showNet && i != hostPlayer && !row.pingBad;
    }
    hud.waiting.clear();
    if (const u32 mask = showNet ? session.waitingFor() : 0u) {
        std::string list;
        for (u32 i = 0; i < hud.playersCount; ++i)
            if (mask & (1u << i)) list += (list.empty() ? "" : ", ") + names[i];
        hud.waiting = ctx.strings.format("hud.waiting", {{"names", list}});
    }
#if COOP_HAS_SCRIPT
    if (m_scripts) {
        m_scripts->update(dt);
        hud.scriptText = m_scripts->value("hud");
    }
#endif
    hud.totalFalls = m_save.falls;
    hud.playMinutes = static_cast<u32>(m_save.playSeconds / 60.0f);
    for (const ui::Action& a : ctx.ui.actions())
        if (kDevBuild && a.name == "debug.shockwave") sim::sendCommand(session, DebugStunAll{});
}

void GameSession::buildFrame(game::GameContext& ctx, f64 now, render::FrameParams& frame, render::DrawList& out) {
    const u8 localPlayer = ctx.session.localPlayerAt(ctx.view);
    Local& local = m_locals[ctx.view];
    GameCamera& camera = local.camera;
    const bool started = sim().started();
    const ViewTuning& look = ctx.viewTuning<ViewTuning>();
    if (!started) { // behind the menu/lobby: slowly circles and shows the arena
        camera::Brain& menu = m_menuCamera.brain;
        menu.setFallback(look.camera.menu);
        camera::BrainInput in;
        in.dt = static_cast<f32>(std::clamp(now - m_menuTime, 0.0, 0.1));
        in.defaultFov = ctx.settings.values().display.fov;
        m_menuTime = now;
        menu.update(in);
        menu.apply(ctx.viewport, look.camera.nearPlane, look.camera.farPlane, frame);
        applyEnvironment(m_scene.environment, ctx.models, frame);
        applyProbes(m_sceneDraw.undrawn(), ctx.models, m_probes, frame);
        applyLights(m_sceneDraw.undrawn(), m_view, m_viewTime, m_lights, frame);
        m_view.deforms.begin(m_viewTime, asset::windVelocity(frame.windDirection, frame.windStrength));
        m_sceneDraw.draw(ctx.models, frame, m_viewTime, out, {.deforms = &m_view.deforms});
        return;
    }
    // When hitstop starts, hold the image of that moment, and return to the current state when it ends
    const bool hitStop = ctx.feedback.hitStop();
    if (hitStop && !m_frozen) { // (once: the first view sets m_frozen)
        m_frozenPrevious = sim().previous();
        m_frozenCurrent = sim().world().state;
        m_frozenAlpha = sim().alpha();
    }
    m_frozen = hitStop;
    const WorldState& previous = m_frozen ? m_frozenPrevious : sim().previous();
    const WorldState& current = m_frozen ? m_frozenCurrent : sim().world().state;
    const f32 alpha = m_frozen ? m_frozenAlpha : sim().alpha();

    // The camera follows the Pawn I possess. While waiting to respawn it stays at the last spot (spectating).
    const Pawn* mine = nullptr;
    Vec3 target;
    if (localPlayer < current.playerCount) {
        const Controller* c = current.controllers.get(current.slots[localPlayer].controller);
        mine = c ? current.pawns.get(c->pawn) : nullptr;
        if (mine) {
            const Pawn* before = previous.pawns.get(c->pawn);
            target = lerp(before ? before->position : mine->position, mine->position, alpha) + local.prediction.offset;
        }
    }
    if (ctx.view == 0) { // one step for every view of this frame
        m_cameraStep = static_cast<f32>(std::clamp(now - m_cameraTime, 0.0, 0.1)); // first frame / stalls: no jumps
        m_cameraTime = now;
    }
    const f32 dt = m_cameraStep;
    m_cameraEvents.clear();
    const Vec3 shake = ctx.feedback.cameraShake(mine ? target : camera.brain.pose().position); // impulses come from the feedback table
    camera.update(sim().world(), mine, mine ? &target : nullptr, hitStop ? 0.0f : dt, ctx.settings.values().display.fov, shake,
                  m_cameraEvents);
    camera.apply(ctx.viewport, look.camera, frame);
    if (ctx.view == 0) // every view plays the same cutscene
        for (const std::string& row : m_cameraEvents) ctx.feedback.play(row, frame.cameraPos); // cutscene events
    applyEnvironment(m_scene.environment, ctx.models, frame);
    applyProbes(m_sceneDraw.undrawn(), ctx.models, m_probes, frame);
    applyLights(m_sceneDraw.undrawn(), m_view, m_viewTime, m_lights, frame);

    if (ctx.view == 0) m_view.deforms.begin(m_viewTime, asset::windVelocity(frame.windDirection, frame.windStrength));
    m_sceneDraw.draw(ctx.models, frame, m_viewTime, out, {.deforms = &m_view.deforms});
    m_view.animEvents.clear();
    PlayerOffsets offsets{}; // every player on this PC is drawn ahead, in each other's view too
    for (u32 i = 0; i < ctx.session.localPlayerCount(); ++i)
        if (const u8 player = ctx.session.localPlayerAt(i); player < offsets.size()) offsets[player] = m_locals[i].prediction.offset;
    drawGoal(sim().world(), look, m_pulse, ctx.models.boxMesh(), out);
    const bool hidden = camera.brain.hidesPlayers(); // a cutscene with actors of its own (hidePlayers in the file)
    if (!hidden) drawWorld(sim().world(), previous, current, alpha, localPlayer, now, m_viewTime, look, ctx.models, m_view, out, offsets);
    for (const WorldView::AnimEvent& e : m_view.animEvents) ctx.feedback.play(e.row, e.position); // footsteps etc. (feedback table rows)
    // Name tags above characters (world-space UI): above the interpolated position
    for (u32 slot = 0; slot < current.playerCount && slot < local.tags.size(); ++slot) {
        const Pawn* pawn = playerPawn(current, slot);
        if (!pawn || hidden) continue;
        const Controller* c = current.controllers.get(current.slots[slot].controller);
        const Pawn* before = c ? previous.pawns.get(c->pawn) : nullptr;
        const Vec3 at = lerp(before ? before->position : pawn->position, pawn->position, alpha) + offsets[slot];
        NameTagVm& tag = local.tags[slot];
        tag.name = screens::Flow::playerName(ctx, slot);
        tag.you = slot == localPlayer;
#if COOP_HAS_VOICE
        tag.speaking = slot == localPlayer ? m_voice.localSpeaking() : m_voice.speaking(slot);
#endif
        tag.color = look.playerColors[slot];
#if COOP_HAS_VOICE
        m_voice.setSpeakerPosition(slot, at);
#endif
        ctx.ui.drawAt(m_nameTag, at + Vec3{0.0f, look.nameTagHeight, 0.0f}, tag);
    }
    m_effects.draw(m_viewTime, look.shockwave, ctx.models.boxMesh(), out);
}

// Debug window (F1 in dev builds, during editor play). Buttons that change the simulation send confirmed commands.
void GameSession::debugUi(game::GameContext& ctx) {
#if MEALKIT_DEBUG_UI
    if (!sim().started()) return;
    const World& world = sim().world();
    const WorldState& state = world.state;
    ImGui::SetNextWindowPos(ImVec2(ctx.viewport.x + 10.0f, ctx.viewport.y + 10.0f), ImGuiCond_FirstUseEver);
    if (ImGui::Begin("Coop", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::Text("tick %u | player %u of %u | phase %u", state.tick, ctx.session.localPlayer() + 1, state.playerCount,
                    static_cast<u32>(matchFlow(state).phase));
        ImGui::Text("pawns %u | moving bodies %u | goal %u ticks", state.pawns.count(), world.activeBodies(), state.goalTicks);
        for (u32 i = 0; i < state.playerCount; ++i)
            ImGui::Text("P%u downs %u revives %u", i + 1, state.slots[i].downs, state.slots[i].revives);
        if (ImGui::Button("Stun chasers (F8)")) sim::sendCommand(ctx.session, DebugStunAll{});
        ImGui::SameLine();
        ImGui::TextDisabled("sent as a command");
#if COOP_HAS_VOICE
        ImGui::Separator();
        ImGui::TextUnformatted(m_voice.debugText().c_str()); // voice chat: levels, loss, jitter (settings.voice.mode must be on)
#endif
    }
    ImGui::End();
#else
    (void)ctx;
#endif
}

} // namespace coop
