#include "hinge.h"

#include "Door.h"
#include "UnityJoints.h"
#include "UnityObject.h"
#include "runtime.h"

namespace pm::custom::hinge {
namespace {

/** The shorter way round from `from` degrees to `to`, -180 to 180, as Mathf.DeltaAngle. */
float shorter_turn(float from, float to) {
  float d = std::fmod(to - from, 360.0f);
  if (d < 0) d += 360.0f;
  return d > 180.0f ? d - 360.0f : d;
}

}  // namespace

HingeSides sides_of(void* d) {
  const auto joint = phasmo::HingeDoor::joint.get(d);
  if (!joint || !api::alive(joint.raw())) return {};
  const int32_t axis = phasmo::HingeDoor::hingeAxis.get(d);
  const int hinge = axis == phasmo::Axis::X() ? 0 : axis == phasmo::Axis::Z() ? 2 : 1;
  void* body = phasmo::Door::body.get(d);
  void* leaf = phasmo::Component::get_transform(body && api::alive(body) ? body : d);
  bool mirrored = false;
  if (const auto parent = phasmo::Transform::get_parent(leaf)) {
    const phasmo::Vector3 scale = phasmo::Transform::get_lossyScale(parent);
    mirrored = scale.x * scale.y * scale.z < 0.0f;
  }
  return hinge_sides(phasmo::Joint::get_axis(joint), hinge,
                     phasmo::ConfigurableJoint::get_lowAngularXLimit(joint).limit,
                     phasmo::ConfigurableJoint::get_highAngularXLimit(joint).limit, mirrored);
}

float open_angle(void* d) {
  const float game = phasmo::HingeDoor::openAngle.get(d);
  const int side = sides_of(d).angle;
  if (side == 0) return game;
  const float closed = phasmo::Door::closedAngle.get(d);
  return closed + side * std::fabs(shorter_turn(closed, game));
}

}  // namespace pm::custom::hinge
