#pragma once

#include <cmath>

#include "Transform.h"

// The side a hinged door's leaf opens to (sdk/systems/doors.md, "Which side a hinge opens to"). HingeDoor.Awake works
// HingeDoor.openAngle out from scene flags that do not always match the leaf's ConfigurableJoint, and a leaf turned to
// the side its joint does not allow is pulled back shut once physics has it again. The joint alone decides, by the rule
// tested on the game's Unity: the Squatter (squatter_door) and the Asterion (asterion) both open doors by it.
namespace pm::custom::hinge {

/** Which way a hinged door's leaf turns as it opens, as its joint lets it (hinge_sides): +1, -1, or 0 for unknown. */
struct HingeSides {
  int push = 0;   // the sign of a push about the leaf's own hinge axis that opens it (HingeDoor.OpenDoor's)
  int angle = 0;  // the sign of the turn of its local angle on that axis (Transform.localEulerAngles; HingeDoor.SwingDoor)
};

/**
 * Which side of shut a hinge's ConfigurableJoint lets its leaf turn to, as Unity's physics does it (tested in batch mode
 * on Unity 6000.0.71f1, the game's; sdk/systems/doors.md, "Which side a hinge opens to"). `axis` is the joint's axis
 * (Joint.get_axis), `hinge` which of its parts the leaf turns about (0 x, 1 y, 2 z: HingeDoor.hingeAxis), `low` and
 * `high` its angular x limits in degrees, of which the high one counts when the low one is 0, else the low one, as
 * HingeDoor.Awake takes them, and `parentMirrored` whether the leaf's parent is mirrored (its lossy scale's parts
 * multiply to below 0). A joint limited to 0 and 90 about +y lets its body turn only by a negative angle; an axis
 * pointing the other way turns that round; under a mirrored parent the local angle turns the other way from the body,
 * which a push about the body's own axis does not. Unknown (0) for no limit, or an axis across the hinge.
 */
inline HingeSides hinge_sides(phasmo::Vector3 axis, int hinge, float low, float high, bool parentMirrored) {
  const float limit = low == 0.0f ? high : low;
  const float along = hinge == 0 ? axis.x : hinge == 2 ? axis.z : axis.y;
  const float length = std::sqrt(axis.x * axis.x + axis.y * axis.y + axis.z * axis.z);
  if (limit == 0.0f || length == 0.0f || std::fabs(along) < 0.5f * length) return {};
  const int push = (limit > 0.0f ? -1 : 1) * (along > 0.0f ? 1 : -1);
  return {push, parentMirrored ? -push : push};
}

/**
 * Which way the hinged `door`'s leaf turns as it opens, read from its joint (HingeDoor.joint) and the parent of its
 * leaf (Door.body's Transform, or the door's own without a body): hinge_sides. Unknown without a live joint. Any
 * client. Main thread.
 */
HingeSides sides_of(void* door);

/**
 * The angle the hinged `door`'s leaf opens to, in degrees on its hinge axis: as far from shut (Door.closedAngle) as the
 * game's open angle (HingeDoor.openAngle), on the side its joint lets it turn to (sides_of). The game's open angle when
 * the joint does not say. Any client. Main thread.
 */
float open_angle(void* door);

}  // namespace pm::custom::hinge
