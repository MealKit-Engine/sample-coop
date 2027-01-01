#include "view/Draw.h"

#include "mealkit/render/SceneLights.h"

#include <algorithm>
#include <cmath>

using namespace mealkit;

namespace coop {

void applyEnvironment(const scene::Environment& env, asset::ModelCache& models, render::FrameParams& frame) {
    frame.sunDirection = env.sunDirection;
    frame.sunColor = env.sunColor;
    frame.skyColor = env.skyColor;
    frame.groundColor = env.groundColor;
    frame.fogColor = env.fogColor;
    frame.fogDensity = env.fogDensity;
    frame.environment = models.environment(env.hdri);
    frame.environmentIntensity = env.hdriIntensity;
    frame.environmentRotation = env.hdriRotation * (3.14159265f / 180.0f);
    frame.post = render::postParams(models, env.post);
}

void applyLights(const scene::Scene& scene, const WorldView& view, f64 viewTime, std::vector<render::PointLight>& lights,
                 render::FrameParams& frame) {
    lights.clear();
    render::addSceneLights(scene, lights);
    for (const WorldView::Flash& f : view.flashes) { // brief light at the moment of a shove (view-side effect, off after 0.25 s)
        const f32 t = static_cast<f32>(viewTime - f.time) / 0.25f;
        if (t >= 0.0f && t < 1.0f) lights.push_back({f.position, 4.0f, Vec3{1.0f, 0.75f, 0.4f} * (6.0f * (1.0f - t))});
    }
    frame.lights = lights.data();
    frame.lightCount = static_cast<u32>(lights.size());
}

void applyProbes(const scene::Scene& scene, asset::ModelCache& models, std::vector<render::ReflectionProbe>& probes,
                 render::FrameParams& frame) {
    render::probes(models, scene, probes);
    frame.probes = probes.data();
    frame.probeCount = static_cast<u32>(probes.size());
}

void onWorldEvent(const GameEvent& e, const WorldState& state, f64 viewTime, WorldView& view) {
    if (e.kind != EventKind::Push && e.kind != EventKind::Stunned) return;
    view.hitTime.resize(state.pawns.capacity(), -1.0);
    if (state.pawns.get(e.pawn)) { // by id, not by place: it has moved since the event was made
        if (e.kind == EventKind::Stunned) view.hitTime[e.pawn.slot] = viewTime;
        else if (e.pawn.slot < view.anims.size()) view.anims[e.pawn.slot].params.trigger("push"); // the shover's animation
    }
    if (e.kind != EventKind::Push) return;
    std::erase_if(view.flashes, [&](const WorldView::Flash& f) { return viewTime - f.time > 0.25; });
    view.flashes.push_back({e.position + Vec3{0.0f, 1.0f, 0.0f}, viewTime});
}

void drawGoal(const World& world, const ViewTuning& look, f32 pulse, render::MeshId box, render::DrawList& out) {
    if (!world.hasGoal) return;
    const Vec3 center = (world.goalMin + world.goalMax) * 0.5f;
    const f32 w = look.goalBeamWidth * (1.0f + look.goalPulse * pulse);
    out.add(box, {Vec3{center.x, world.goalMin.y + look.goalBeamHeight * 0.5f, center.z}, look.goalColor.value, {},
                  {w, look.goalBeamHeight, w}, 0});
}

// How much of a character's color goes on its model (PawnLook::tint): textures are made in their own colors, so by itself only on a model without any
u32 modelColor(const asset::Model& model, const PawnLook& look, Color color) {
    const f32 tint = look.tint < 0.0f ? (model.textures > 0 ? 0.0f : 1.0f) : std::min(look.tint, 1.0f);
    const auto channel = [&](u32 shift) { return static_cast<u32>(255.5f - (255.0f - static_cast<f32>((color.value >> shift) & 0xFFu)) * tint) << shift; };
    return channel(0) | channel(8) | channel(16) | (color.value & 0xFF000000u);
}

struct Face {
    f32 blink = 0.0f, smile = 0.0f, mouthOpen = 0.0f;
};
// Shape keys by either name: the sample hero's, or a .vrm avatar's expression (asset/Vrm.h). A model without one stays as it is, and what its clip
// does with the face stays where it is stronger. weights: one per shape key
void setFace(const asset::Model& model, std::vector<f32>& weights, const Face& face) {
    const auto raise = [&](const char* name, f32 weight) {
        if (const i32 i = asset::findMorph(model.morphs, name); i >= 0) weights[static_cast<size_t>(i)] = std::max(weights[static_cast<size_t>(i)], weight);
    };
    raise("blink", face.blink);
    raise("smile", face.smile);
    raise("happy", face.smile);
    raise("mouthOpen", face.mouthOpen);
    raise("aa", face.mouthOpen);
    if (model.vrm.valid()) asset::applyExpressionRules(model.vrm, weights);
}

// One skinned character: the state table's current pose (with its crossfade) into a palette. Hair and capes swing, and the trails and effects of
// its import settings play, switched by the events of the state table (asset/Attached.h)
void drawFigure(const asset::Model& figure, const asset::AnimStates& states, const asset::AnimInstance& anim, const Face& face,
                const render::InstanceData& instance, asset::DeformStates& deforms, u32 slot, f32 floor, render::DrawList& out) {
    thread_local std::vector<asset::JointPose> pose;
    thread_local std::vector<asset::BoneMatrix> palette;
    thread_local std::vector<f32> weights;
    asset::animPose(states, figure.skeleton, figure.clips, anim, pose);
    asset::skinPalette(figure.skeleton, pose, palette);
    asset::animMorphs(states, figure.morphs, figure.clips, anim, weights);
    setFace(figure, weights, face);
    render::addDeformed(out, figure, instance, palette, &weights, deforms.at(kPawnDeform | slot), deforms.seconds(), deforms.wind(), nullptr, floor, &anim);
}

// A model made for the active ragdoll has a joint for every body part. Another one is drawn by its animations instead
bool followsRagdoll(const asset::Model& model) {
    for (u32 i = 0; i < sim::kRagdollParts; ++i) {
        const std::string& name = reflect::enumName(static_cast<sim::RagdollPart>(i));
        if (std::none_of(model.skeleton.joints.begin(), model.skeleton.joints.end(), [&name](const auto& j) { return j.name == name; })) return false;
    }
    return true;
}

// One hero on an active ragdoll: every joint of the model (named after sim::RagdollPart, tools/make_sample_models.py HERO_JOINTS) sits on its body part.
// The face blinks and smiles, the cape swings on its own (asset/Deform.h)
void drawHero(const asset::Model& hero, const sim::Ragdoll& a, const sim::Ragdoll& b, f32 alpha, const Vec3& offset, const render::InstanceData& look,
              const Face& face, asset::DeformStates& deforms, u32 slot, f32 floor, render::DrawList& out) {
    constexpr f32 kModelHeight = 1.8f; // const-ok: the model is made that tall
    thread_local std::vector<asset::BoneMatrix> palette;
    thread_local std::vector<f32> weights;
    render::InstanceData instance = look;
    instance.position = lerp(a.partPositions[0], b.partPositions[0], alpha) + offset;
    palette.assign(hero.skeleton.joints.size(), {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}}});
    const f32 scale = b.height / kModelHeight;
    for (u32 i = 0; i < sim::kRagdollParts; ++i) {
        const std::string& name = reflect::enumName(static_cast<sim::RagdollPart>(i));
        const auto joint = std::find_if(hero.skeleton.joints.begin(), hero.skeleton.joints.end(), [&name](const auto& j) { return j.name == name; });
        if (joint == hero.skeleton.joints.end()) continue;
        const Quat turn = nlerp(a.partRotations[i], b.partRotations[i], alpha);
        const Vec3 x = rotate(turn, {scale, 0, 0}), y = rotate(turn, {0, scale, 0}), z = rotate(turn, {0, 0, scale}), rest = sim::kRagdollLayout[i].center * kModelHeight;
        const Vec3 at = lerp(a.partPositions[i], b.partPositions[i], alpha) + offset - instance.position - (x * rest.x + y * rest.y + z * rest.z);
        palette[static_cast<size_t>(joint - hero.skeleton.joints.begin())] = {{{x.x, y.x, z.x, at.x}, {x.y, y.y, z.y, at.y}, {x.z, y.z, z.z, at.z}}};
    }
    asset::restMorphs(hero.morphs, weights);
    setFace(hero, weights, face);
    render::addDeformed(out, hero, instance, palette, &weights, deforms.at(kPawnDeform | slot), deforms.seconds(), deforms.wind(), nullptr, floor);
}

void drawWorld(const World& world, const WorldState& previous, const WorldState& current, f32 alpha, u8 localPlayer, f64 now, f64 viewTime,
               const ViewTuning& look, asset::ModelCache& models, WorldView& view, render::DrawList& out, const PlayerOffsets& offsets) {
    const PawnLook& pl = look.pawn;
    const render::MeshId box = models.boxMesh();
    const asset::Model* figure = pl.model.empty() ? nullptr : models.view(pl.model);
    if (figure && !figure->skinned()) figure = nullptr;
    const asset::Model* hero = pl.playerModel.empty() ? nullptr : models.view(pl.playerModel);
    if (hero && !hero->skinned()) hero = nullptr;
    view.anims.resize(current.pawns.capacity());
    // Animation advances by view time (stops during hitstop like the rest of the view)
    const f32 dt = view.animTime < 0.0 ? 0.0f : static_cast<f32>(std::max(0.0, viewTime - view.animTime));
    view.animTime = viewTime;
    const i32 set = view.animStates.findSet(pl.animSet);
    i32 playerSet = view.animStates.findSet(pl.playerAnimSet);
    if (playerSet < 0) playerSet = set; // no such file: better the chasers' moves than none
    const bool heroRagdoll = hero && followsRagdoll(*hero);
    thread_local std::vector<std::string> events;
    events.clear();
    view.hitTime.resize(current.pawns.capacity(), -1.0);
    view.facing.resize(current.pawns.capacity(), 0.0f);
    view.strideHalf.resize(current.pawns.capacity(), 0);
    for (auto [id, b] : current.pawns) {
        const Pawn* before = previous.pawns.get(id); // Pawns created this tick have no previous state
        const Pawn& a = before ? *before : b;
        const u8 player = pawnPlayer(current, b);
        const Vec3 ahead = player < offsets.size() ? offsets[player] : Vec3{};
        const Vec3 pos = lerp(a.position, b.position, alpha) + ahead;
        f32& yaw = view.facing[id.slot];
        if (!before) yaw = 0.0f;
        if (b.velocity.x * b.velocity.x + b.velocity.z * b.velocity.z > pl.turnMinSpeed * pl.turnMinSpeed)
            yaw = std::atan2(b.velocity.x, b.velocity.z);
        if (b.lunging) yaw = std::atan2(b.lungeDirection.x, b.lungeDirection.z); // it crouches first, standing still
        const Quat facing = quatFromAxisAngle({0, 1, 0}, yaw);
        const Color color = b.downed ? pl.downedColor : player != kNoPlayer ? look.playerColors[player % session::kMaxPlayers] : pl.aiColor;
        if (b.downed && b.revive > 0) { // revive bar above the downed hero, growing with the progress
            const f32 p = reviveProgress(world, b);
            out.add(box, {pos + Vec3{0.0f, pl.reviveBarHeight, 0.0f}, pl.reviveColor.value, {},
                          {pl.reviveBarSize.x * p, pl.reviveBarSize.y, pl.reviveBarSize.z}, 0});
        }
        // Stunned flash: an instance value (style preset), so blended toward white regardless of material
        if (!before) view.hitTime[id.slot] = -1.0;
        const f64 sinceHit = viewTime - view.hitTime[id.slot];
        const f32 flash = view.hitTime[id.slot] >= 0.0 && sinceHit < pl.hitFlashSeconds
                              ? pl.hitFlash * (1.0f - static_cast<f32>(sinceHit) / pl.hitFlashSeconds)
                              : 0.0f;
        const u32 flags = render::instanceFlash(0, flash);
        const bool ragdoll = b.mover.mode == sim::MoveMode::Ragdoll;
        Face face; // closed eyes when down, a wide mouth while knocked over, a smile at the goal
        if (player != kNoPlayer) {
            face.blink = b.downed ? 1.0f : asset::blinkWeight(viewTime, id.slot);
            face.mouthOpen = ragdoll && !b.downed && b.mover.ragdoll.limpTicks > 0 ? 1.0f : 0.0f;
            face.smile = matchFlow(current).phase >= MatchPhase::RoundEnd && matchFlow(current).roundWinner == 0 ? 1.0f : 0.0f;
        }
        // Who plays animations: the players' model unless it only follows the ragdoll (and has no clips), and the chasers'
        const bool heroAnimated = hero && player != kNoPlayer && (!heroRagdoll || (!ragdoll && !hero->clips.empty()));
        const asset::Model* animated = heroAnimated ? hero : ragdoll ? nullptr : figure;
        if (ragdoll && !animated) { // active ragdoll: the hero model, or each part as a box, from its own bodies
            const sim::Ragdoll& ra = a.mover.mode == sim::MoveMode::Ragdoll ? a.mover.ragdoll : b.mover.ragdoll;
            const sim::Ragdoll& rb = b.mover.ragdoll;
            if (hero)
                drawHero(*hero, ra, rb, alpha, ahead, {pos, modelColor(*hero, pl, color), {}, {1, 1, 1}, flags}, face, view.deforms, id.slot, pos.y - pl.footOffset, out);
            for (u32 i = 0; !hero && i < sim::kRagdollParts; ++i)
                out.add(box, {lerp(ra.partPositions[i], rb.partPositions[i], alpha) + ahead, color.value,
                              nlerp(ra.partRotations[i], rb.partRotations[i], alpha), sim::ragdollPartSize(i, rb.height), flags});
            // Footsteps: a leg is furthest ahead, and its foot comes down, where the cosine of the gait's phase changes its sign (sim::ragdollGait)
            const u8 half = std::cos(rb.phase) > 0.0f ? 1 : 0;
            const bool walks = b.velocity.x * b.velocity.x + b.velocity.z * b.velocity.z > pl.turnMinSpeed * pl.turnMinSpeed;
            if (before && half != view.strideHalf[id.slot] && walks && b.mover.grounded != 0 && !b.downed) view.animEvents.push_back({"Footstep", pos});
            view.strideHalf[id.slot] = half;
        } else if (animated) { // skinned character: the state table picks clips from movement parameters (assets/animation/<set>.anim)
            WorldView::Anim& anim = view.anims[id.slot];
            if (!before) { // a new Pawn in this slot: its hair and trails don't come from where the last one was
                anim.instance = {};
                view.deforms.at(kPawnDeform | id.slot) = {};
            }
            anim.params.set("speed", std::sqrt(b.velocity.x * b.velocity.x + b.velocity.z * b.velocity.z));
            anim.params.set("grounded", b.mover.grounded != 0);
            anim.params.set("lunging", b.lunging);
            anim.params.set("downed", b.downed);
            const size_t firstEvent = events.size();
            asset::updateAnim(view.animStates, heroAnimated ? playerSet : set, animated->clips, anim.instance, anim.params, dt, &events);
            for (size_t i = firstEvent; i < events.size(); ++i) view.animEvents.push_back({std::move(events[i]), pos});
            render::InstanceData body{pos - Vec3{0, pl.footOffset, 0}, modelColor(*animated, pl, color), facing, {1, 1, 1}, flags};
            if (ragdoll && (b.downed || b.mover.ragdoll.limpTicks > 0)) { // knocked over: lies the way the ragdoll's pelvis does
                const sim::Ragdoll& ra = a.mover.mode == sim::MoveMode::Ragdoll ? a.mover.ragdoll : b.mover.ragdoll;
                const sim::Ragdoll& rb = b.mover.ragdoll;
                body.rotation = nlerp(ra.partRotations[0], rb.partRotations[0], alpha);
                body.position = lerp(ra.partPositions[0], rb.partPositions[0], alpha) + ahead - rotate(body.rotation, {0, sim::ragdollPelvisHeight(rb), 0});
            }
            drawFigure(*animated, view.animStates, anim.instance, face, body, view.deforms, id.slot, pos.y - pl.footOffset, out);
        } else {
            out.add(box, {pos, color.value, facing, pl.bodySize, flags});
            out.add(box, {pos + rotate(facing, pl.visorOffset), pl.visorColor.value, facing, pl.visorSize, flags});
        }
        if (player == localPlayer) { // my character indicator
            const Quat spin = quatFromAxisAngle({0, 1, 0}, static_cast<f32>(now) * pl.markerSpin);
            const f32 size = pl.markerSize;
            out.add(box, {pos + Vec3{0, pl.markerHeight, 0}, pl.markerColor.value, spin, {size, size, size}, 0});
        }
    }
}

} // namespace coop
