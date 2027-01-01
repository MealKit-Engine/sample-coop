#pragma once

#include "sim/World.h"

#include "mealkit/core/Reflect.h"
#include "mealkit/scene/Scene.h"

#include <array>

// View tuning: assets/view.tuning (edited in the "View" tab of the editor [Tuning] panel). Holds display-only values (camera, colors, effects).
// Not in the content hash, so it changes immediately even during multiplayer play. The view side (view/) reads it with ctx.viewTuning<ViewTuning>().
// Can't be read from sim/ (SimCheck blocks view/ headers). Game rule values are in sim/Tuning.h.
namespace coop {

using mealkit::Color;

// Default third-person camera when the scene has no active virtual camera (scene virtual_camera objects override it)
inline mealkit::scene::VirtualCameraFields defaultFollowCamera() {
    mealkit::scene::VirtualCameraFields f;
    f.yaw = 45.8f;
    f.pitch = 31.5f;
    f.collisionRadius = 0.3f;
    return f;
}

// Camera behind the menu/lobby: slowly circles the arena center
inline mealkit::scene::VirtualCameraFields defaultMenuCamera() {
    mealkit::scene::VirtualCameraFields f;
    f.body = mealkit::scene::CameraBody::Orbit;
    f.distance = 28.8f;
    f.yaw = 45.8f;
    f.pitch = 31.5f;
    f.orbitSpeed = 4.6f;
    return f;
}

MEALKIT_STRUCT(CameraTuning) {
    MEALKIT_FIELD(f32, nearPlane, 0.1f, "Near plane (m)");
    MEALKIT_FIELD(f32, farPlane, 1000.0f, "Far plane (m)");
    MEALKIT_FIELD(mealkit::scene::VirtualCameraFields, fallback, defaultFollowCamera(), "Default camera (scenes without a virtual camera)");
    MEALKIT_FIELD(mealkit::scene::VirtualCameraFields, menu, defaultMenuCamera(), "Camera behind the menu");
    MEALKIT_FIELD(std::string, introCutscene, "intro", "Countdown cutscene (assets/cutscenes/<name>.cutscene, empty: none)");
    MEALKIT_FIELD(std::string, resultsCamera, "results", "Camera of the result (name of a virtual camera in the scene)");
};

// Character appearance (a combination of boxes. Switch to a model when model assets exist)
MEALKIT_STRUCT(PawnLook) {
    MEALKIT_FIELD(Vec3, bodySize, (Vec3{0.8f, 1.8f, 0.8f}), "Body size (m)");
    MEALKIT_FIELD(Vec3, visorOffset, (Vec3{0.0f, 0.45f, 0.4f}), "Face position (from the body)");
    MEALKIT_FIELD(Vec3, visorSize, (Vec3{0.5f, 0.18f, 0.12f}), "Face size (m)");
    MEALKIT_FIELD(Color, visorColor, (Color::rgb(30, 30, 36)), "Face color");
    MEALKIT_FIELD(Color, aiColor, (Color::rgb(60, 52, 70)), "Chaser color");
    MEALKIT_FIELD(Color, downedColor, (Color::rgb(120, 120, 128)), "Downed hero color");
    MEALKIT_FIELD(Color, reviveColor, (Color::rgb(120, 230, 140)), "Revive bar: color");
    MEALKIT_FIELD(Vec3, reviveBarSize, (Vec3{1.2f, 0.12f, 0.12f}), "Revive bar: size (m, when full)");
    MEALKIT_FIELD(f32, reviveBarHeight, 1.4f, "Revive bar: height (above the body center, m)");
    MEALKIT_FIELD(f32, turnMinSpeed, 0.5f, "Slowest speed that turns the character (m/s)");
    MEALKIT_FIELD(f32, markerHeight, 1.6f, "Marker over my character: height (m)");
    MEALKIT_FIELD(f32, markerSize, 0.3f, "Marker over my character: size (m)");
    MEALKIT_FIELD(f32, markerSpin, 3.0f, "Marker over my character: spin (rad/s)");
    MEALKIT_FIELD(Color, markerColor, (Color::rgb(255, 230, 80)), "Marker over my character: color");
    MEALKIT_FIELD(f32, hitFlash, 0.8f, "Flash when stunned: strength (0..1)");
    MEALKIT_FIELD(f32, hitFlashSeconds, 0.2f, "Flash when stunned: fades out in (s)");
    // Skinned models (if empty, box body + face). Feet are at the origin, drawn footOffset below the body center.
    // A player model with one joint per ragdoll part (models/characters/hero.glb) follows the ragdoll. Any other one (a .vrm avatar, a bought
    // character) plays playerAnimSet with the clips in the model or those its import settings name, whatever bodies.table says about movement
    MEALKIT_FIELD(std::string, model, "models/characters/rig_figure.glb", "Chaser model (skinned, empty: a box)");
    MEALKIT_FIELD(std::string, playerModel, "models/characters/hero.glb", "Player model (.glb or .vrm, empty: the chaser model)");
    MEALKIT_FIELD(f32, footOffset, 0.9f, "Body center to the feet (m)");
    MEALKIT_FIELD(std::string, animSet, "pawn", "Chaser animation state set (assets/animation/<set>.anim)");
    MEALKIT_FIELD(std::string, playerAnimSet, "pawn", "Player animation state set (assets/animation/<set>.anim)");
    MEALKIT_FIELD(f32, tint, -1.0f, "Player and chaser color on their models (0: the model's own colors, 1: full, -1: full only on a model without textures)|range=-1..1");
};

MEALKIT_STRUCT(ShockwaveLook) {
    MEALKIT_FIELD(f32, seconds, 0.35f, "Spreads for (s)");
    MEALKIT_FIELD(mealkit::u32, segments, 16, "Pieces of the ring");
    MEALKIT_FIELD(f32, startThickness, 0.3f, "Thickness at the start (m)");
    MEALKIT_FIELD(f32, endThickness, 0.05f, "Thickness at the end (m)");
    MEALKIT_FIELD(f32, groundOffset, 0.05f, "Height above the ground (m)");
    MEALKIT_FIELD(f32, spawnRadius, 1.2f, "Spawn ring size (m)");
    MEALKIT_FIELD(f32, reviveRadius, 1.6f, "Revive ring size (m)");
    MEALKIT_FIELD(Color, color, (Color::rgb(255, 240, 200)), "Color");
};

// Moves only my character's appearance ahead (hides input delay, the simulation is unchanged): drawn ahead by my inputs sent but not yet executed
MEALKIT_STRUCT(PredictionLook) {
    MEALKIT_FIELD(bool, enabled, true, "On");
    MEALKIT_FIELD(f32, maxOffset, 1.5f, "Farthest from the confirmed position (m, keeps a missed crash from jumping far)");
    MEALKIT_FIELD(f32, follow, 14.0f, "How fast it follows (1/s, higher: sooner)");
};

using PlayerColors = std::array<Color, mealkit::session::kMaxPlayers>;

MEALKIT_STRUCT(ViewTuning) {
    MEALKIT_FIELD(CameraTuning, camera, {}, "Camera");
    MEALKIT_FIELD(PawnLook, pawn, {}, "Character look");
    MEALKIT_FIELD(ShockwaveLook, shockwave, {}, "Shockwave");
    MEALKIT_FIELD(PredictionLook, prediction, {}, "Moving my character ahead of the host");
    MEALKIT_FIELD(PlayerColors, playerColors,
                  (PlayerColors{Color::rgb(66, 135, 245), Color::rgb(235, 64, 52), Color::rgb(52, 199, 89),
                                Color::rgb(250, 204, 21), Color::rgb(168, 85, 247), Color::rgb(236, 72, 153),
                                Color::rgb(20, 184, 166), Color::rgb(249, 115, 22)}),
                  "Player color");
    MEALKIT_FIELD(f32, nameTagHeight, 2.1f, "Name tag height (above the character's feet, m)");
    MEALKIT_FIELD(f32, voiceRange, 30.0f, "Voice chat is heard this far away (m, 0: equally loud everywhere)");
    MEALKIT_FIELD(mealkit::u32, badPingMs, 150, "Ping shown as bad (red) from here (ms)");
    MEALKIT_FIELD(Color, goalColor, (Color::rgb(255, 214, 90)), "Goal beam: color");
    MEALKIT_FIELD(f32, goalBeamWidth, 0.6f, "Goal beam: width (m)");
    MEALKIT_FIELD(f32, goalPulse, 0.35f, "Goal beam: grows this much on each music beat (0: not at all)");
    MEALKIT_FIELD(f32, goalPulseSeconds, 0.25f, "Goal beam: shrinks back in (s)");
    MEALKIT_FIELD(f32, goalBeamHeight, 30.0f, "Goal beam: height (m)");
};

} // namespace coop
