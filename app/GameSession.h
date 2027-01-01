#pragma once

#include "screens/app/ScreensSystem.h" // source module modules/screens
#include "app/ProjectSettings.h"
#include "app/SaveData.h"
#include "sim/World.h"
#include "camrig/view/CutsceneCue.h"
#include "dialogue/view/DialogueBox.h"
#include "quest/sim/QuestSystem.h"
#include "quest/view/QuestView.h"
#include "view/Camera.h"
#include "view/Draw.h"
#include "view/Effects.h"
#include "view/Hud.h"
#include "view/LocalInput.h"
#include "view/Prediction.h"
#include "view/ViewTuning.h"

#include "mealkit/asset/ModelCache.h"
#include "mealkit/audio/Audio.h"
#include "mealkit/game/SimulationGame.h"
#include "mealkit/session/Session.h"
#include "mealkit/render/DrawList.h"
#include "mealkit/render/Renderer.h"
#include "mealkit/render/SceneDraw.h"
#include "mealkit/scene/Scene.h"

#if COOP_HAS_VOICE
#include "mealkit/voice/Service.h"
#endif
#if COOP_HAS_SCRIPT
#include "mealkit/script/Feedback.h"
#include <memory>
#endif

#include <array>
#include <string>
#include <vector>

// Running one match: runs the simulation (sim/) every confirmed tick, sends local input, and draws the view (view/).
// The shipping game (main.cpp) uses this class directly, and the general-purpose editor uses it through the game DLL (GameModule.cpp).
namespace coop {

class GameSession final : public mealkit::game::SimulationGame<World> {
public:
    using ProjectSettingsType = ProjectSettings; // game items in the editor [Project Settings] window
    using ViewTuningType = ViewTuning;           // view tuning (assets/view.tuning, "View" tab of the [Tuning] panel)
    using EventType = GameEvent;                 // tick events ([Feedback] panel, assets/game.feedback)

    GameSession() = default;
    GameSession(const GameSession&) = delete;
    GameSession& operator=(const GameSession&) = delete;

    void start(mealkit::game::GameContext& ctx, const mealkit::scene::Scene& scene,
               const mealkit::game::PlayOptions& options) override;
    void stop(mealkit::game::GameContext& ctx) override;
    bool menus() const override { return true; } // title/menu/lobby/results screens (app/Flow.cpp)
    void update(mealkit::game::GameContext& ctx, mealkit::f64 dt) override;
    void buildFrame(mealkit::game::GameContext& ctx, mealkit::f64 now, mealkit::render::FrameParams& frame,
                    mealkit::render::DrawList& out) override;
    bool reloadData(std::vector<std::string>& errors) override; // tables and game.compose edited during solo play
    void lobby(mealkit::session::Session& session, const mealkit::game::PlayOptions& options,
               const std::string& userFolder) override;
    void loadSave(const std::string& userFolder);
    void setScene(const mealkit::scene::Scene& scene);
    void debugUi(mealkit::game::GameContext& ctx) override;
    // Split screen: a view per player on this PC (chosen in the lobby)
    mealkit::u32 viewCount(const mealkit::game::GameContext& ctx) const override;

private:
    screens::Flow m_flow; // screen flow (menu, lobby, pause, results)
    mealkit::scene::Scene m_scene;                       // the flattened match scene (also drawn behind menus)
    const mealkit::scene::Scene* m_sceneSource = nullptr; // the source m_scene was made from
    mealkit::render::SceneDraw m_sceneDraw;               // draws m_scene
    mealkit::game::PlayOptions m_options;
    GameCamera m_menuCamera; // behind the menu/lobby
    std::vector<std::string> m_cameraEvents; // cutscene feedback rows fired this frame
    MatchPhase m_lastPhase = MatchPhase::Waiting;
    // What each player on this PC has of their own, by local index (session.localPlayerAt). [0] is there with one player too
    struct Local {
        GameCamera camera; // virtual cameras of the match scene + cutscenes
        camrig::CutsceneCue cutsceneCue;
        LocalInput input;
        LocalPrediction prediction; // moves only this character's appearance ahead (hides input delay)
        mealkit::u32 hud = 0;
        HudVm hudVm;
        std::array<NameTagVm, mealkit::session::kMaxPlayers> tags; // must live until drawAt draws them
    };
    std::array<Local, mealkit::session::kMaxLocalPlayers> m_locals;
    void openHuds(mealkit::game::GameContext& ctx, mealkit::u32 count);
    WorldView m_view;
    std::vector<mealkit::render::ReflectionProbe> m_probes; // reflection probes (filled every frame)
    std::vector<mealkit::render::PointLight> m_lights;      // point lights (filled every frame)
    f32 m_cameraStep = 0.0f;
    mealkit::f64 m_cameraTime = 0.0, m_menuTime = 0.0; // last buildFrame times (camera dt)
    Effects m_effects;              // tick events → view effects
    mealkit::f64 m_viewTime = 0.0;  // clock for view effects (sum of update dt)
    f32 m_pulse = 0.0f;             // the goal beam on the music's beat: 1 at the beat, then down to 0
    mealkit::audio::Subscription m_beat; // held here: the callback writes m_pulse, so it must not outlive this object
    mealkit::audio::Handle m_wind;       // outdoor wind, made without a sound file
    // Game screen UI (assets/ui): HUD and name tags above characters (world-space UI)
    mealkit::u32 m_nameTag = 0;
    // Conversations and quests, when assets/game.compose uses them (modules/dialogue, modules/quest)
    dialogue::Box m_dialogue;
    quest::QuestVm m_questVm; // the tracker
    mealkit::u32 m_tracker = 0;
    // Progress data (saves/progress.save): saved at match start, on falls, and every 30 seconds
    SaveData m_save;
    bool m_saveLoaded = false;
    mealkit::f64 m_saveTimer = 0.0;
#if COOP_HAS_SCRIPT
    std::unique_ptr<mealkit::script::FeedbackScripts> m_scripts; // assets/scripts/*.wasm, made at match start (after the packs are mounted)
#endif
#if COOP_HAS_VOICE
    mealkit::voice::Service m_voice; // push-to-talk voice chat (settings.voice.mode, action voice_talk); off until the player turns it on
#endif
    // State drawn during hitstop: the two tick states and interpolation fraction at the moment it started (the simulation keeps running)
    bool m_frozen = false;
    WorldState m_frozenPrevious, m_frozenCurrent;
    f32 m_frozenAlpha = 1.0f;
};

} // namespace coop
