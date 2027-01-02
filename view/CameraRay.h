#pragma once

#include "mealkit/physics/PhysicsWorld.h"

// The camera's spring arm asks this what stands between the point it follows (just above the hero's head) and the eye.
namespace coop {

// self: the hero's body. group: its ragdoll's collision group (0: none), so its own head and limbs never count as a wall.
// A ray that starts inside a solid has no wall to stop at: that solid is left out, or the arm would shrink to nothing and leave the eye in the
// hero's head (a tree's collision hull covers its crown, and reaches over a hero who stands under it). Only with a group: without one the
// ray already leaves out the hero's own body and can't leave out a second one
inline bool cameraRay(const mealkit::physics::PhysicsWorld& physics, mealkit::Vec3 from, mealkit::Vec3 to, mealkit::physics::BodyId self,
                      mealkit::u32 group, mealkit::f32& fraction) {
    mealkit::physics::RayHit hit;
    if (!physics.castRay(from, to - from, hit, self, group)) return false;
    if (hit.fraction <= 0.0f && group != 0 && !physics.castRay(from, to - from, hit, hit.body, group)) return false;
    fraction = hit.fraction;
    return true;
}

} // namespace coop
