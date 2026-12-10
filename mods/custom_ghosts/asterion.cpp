#include "asterion.h"

#include <windows.h>

#include <cmath>
#include <utility>
#include <vector>

#include "Door.h"
#include "GhostAI.h"
#include "Photon.h"
#include "Transform.h"
#include "UnityAudio.h"
#include "UnityObject.h"
#include "UnityWorld.h"
#include "asterion_rule.h"
#include "flame_net.h"
#include "game.h"
#include "ghosts.h"
#include "held.h"
#include "hinge.h"
#include "log.h"
#include "net.h"
#include "runtime.h"

namespace pm::custom::asterion {
namespace {

using phasmo::Vector3;

// The doors and their lock: sdk/systems/doors.md, and the map entries in sdk/map/Door.h.
constexpr ULONGLONG kScanMs = 3000;

// A door the host tracks through the Asterion's hunts.
struct Tracked {
  api::Held door;
  api::Held leaf;  // the leaf's Transform
  api::Held body;  // the leaf's Rigidbody
  DoorTrack track;
};

// A broken leaf swinging open on this client, then locked there.
struct Swing {
  api::Held door;
  api::Held leaf;
  api::Held body;
  float from = 0, to = 0;  // its angle as it broke, and the angle it opens to (hinge::open_angle)
  ULONGLONG start = 0;
  bool locked = false;
  // The door's own state before the break, kept so a re-type can give it back (mend).
  bool wasLocked = false;
  int32_t wasKind = 0;
  bool wasKinematic = false;
  int32_t wasConstraints = 0;
};

struct State {
  api::Held level;
  std::vector<Tracked> doors;  // the host's
  std::vector<Swing> swings;   // every client's
  ULONGLONG nextScan = 0, lastTick = 0;
  bool battering = false;
} g;

/** The leaf's angle about its hinge: its local Euler angle on the HingeDoor's axis (x, z, else y). */
float leaf_angle(void* door, void* leaf) {
  const Vector3 e = phasmo::Transform::get_localEulerAngles(leaf);
  const int axis = phasmo::HingeDoor::hingeAxis.get(door);
  return axis == phasmo::Axis::X() ? e.x : axis == phasmo::Axis::Z() ? e.z : e.y;
}

/** Turns the leaf to `angle` on its hinge's axis, keeping its other two angles. */
void set_leaf_angle(void* door, void* leaf, float angle) {
  Vector3 e = phasmo::Transform::get_localEulerAngles(leaf);
  const int axis = phasmo::HingeDoor::hingeAxis.get(door);
  (axis == phasmo::Axis::X() ? e.x : axis == phasmo::Axis::Z() ? e.z : e.y) = angle;
  phasmo::Transform::set_localEulerAngles(leaf, &e);
}

std::string name_of(void* door) { return api::to_utf8(phasmo::Object::get_name(door)); }

/** Every hinged door but the front door, tracked once (the host's). */
void scan() {
  const api::RefArray found{phasmo::Object::FindObjectsOfType(phasmo::HingeDoor::type.type_object())};
  const int frontDoor = phasmo::DoorKind::Main();
  for (size_t i = 0; i < found.size(); ++i) {
    void* door = found[i];
    if (!api::alive(door) || phasmo::Door::kind.get(door) == frontDoor) continue;
    bool known = false;
    for (const Tracked& t : g.doors) known |= t.door == door;
    void* body = phasmo::Door::body.get(door);
    if (known || !api::alive(body)) continue;
    Tracked t;
    t.door = door;
    t.leaf = phasmo::Component::get_transform(body);
    t.body = body;
    g.doors.push_back(std::move(t));
  }
}

/**
 * This client breaks `door` open: its leaf starts its swing to the angle it opens to, on the side its hinge
 * joint lets it turn (hinge::open_angle; HingeDoor.openAngle lies on the other side on some doors, and a
 * leaf there is pulled shut once a re-type frees its body), made kinematic so physics does not fight it. The moment it is fully open it is locked there (tick_doors, asterion_locks). A door
 * already broken is left.
 */
void break_open(void* door) {
  void* body = api::alive(door) ? phasmo::Door::body.get(door) : nullptr;
  if (!api::alive(body)) return;
  for (const Swing& s : g.swings)
    if (s.door == door) return;
  Swing s;
  s.door = door;
  s.body = body;
  s.leaf = phasmo::Component::get_transform(body);
  s.from = leaf_angle(door, s.leaf);
  s.to = hinge::open_angle(door);
  s.start = GetTickCount64();
  // Keep what the break and lock_open will change, so the door can go back to the game's own state if
  // the type changes away mid-contract (tick_doors, mend).
  s.wasLocked = phasmo::Door::locked.get(door);
  s.wasKind = phasmo::Door::kind.get(door);
  s.wasKinematic = phasmo::Rigidbody::get_isKinematic(body);
  s.wasConstraints = phasmo::Rigidbody::get_constraints(body);
  phasmo::Rigidbody::set_isKinematic(body, true);
  PM_LOG("asterion: %s is broken open (from %.0f to %.0f degrees)", name_of(door).c_str(), s.from, s.to);
  g.swings.push_back(std::move(s));
}

/**
 * Locks a fully open leaf where it stands, leaving the state the game's lock (Door.SyncLockState) leaves:
 * Door.locked set (the padlock), the body frozen in every position and rotation, then the occlusion portal
 * updated. First the leaf is stopped as a still door is: no motion, and its creak (Door.loopSource) at the
 * volume HingeDoor.Update gives a leaf that is not turning, 0. A locked door's creak is left alone by the
 * game, so a leaf locked straight out of its swing creaked at the swing's loudness for the rest of the
 * contract (live, 2026-11-07). The game never locks an open door, and a mod never sends that RPC, so each client does this
 * itself (the user's ruling, 2026-11-06). It also becomes a DoorKind.PermanentLock door: a player who grabs
 * it rattles it, where an ordinary interior door that is only locked is unlocked by the first grab
 * (Door.AttemptToUnlockDoor), as the user's live run showed.
 */
void lock_open(Swing& s) {
  const Vector3 still{0, 0, 0};
  phasmo::Rigidbody::set_velocity(s.body, &still);
  phasmo::Rigidbody::set_angularVelocity(s.body, &still);
  void* creak = phasmo::Door::loopSource.get(s.door);
  if (api::alive(creak)) phasmo::AudioSource::set_volume(creak, 0);
  phasmo::Rigidbody::set_isKinematic(s.body, false);
  phasmo::Rigidbody::set_constraints(s.body, phasmo::Rigidbody::kFreezeAll);
  phasmo::Door::locked.set(s.door, true);
  phasmo::Door::kind.set(s.door, phasmo::DoorKind::PermanentLock());
  phasmo::Door::CheckOcclusionPortal(s.door.get());
  s.locked = true;
  PM_LOG("asterion: %s is locked open at %.0f degrees", name_of(s.door).c_str(), leaf_angle(s.door, s.leaf));
}

/**
 * Gives a broken door back to the game (the rule for lasting effects, the user, 2026-11-14: a ghost's
 * effect lasts while the ghost is that type, and what it changed goes back to the game's own state when
 * the type changes away mid-contract). Everything break_open and lock_open changed - Door.locked,
 * Door.kind, and the body's kinematic flag and constraints - returns to what this door had before it
 * broke, and the occlusion portal is updated as lock_open updates it. A door that was locked when it
 * broke (a PermanentLock door, like a shed) goes back locked, not open. The leaf stays where it stands,
 * open, as any door a ghost opened is: nothing here shuts it, and the game's own door script runs the
 * door again from there. A door whose level is gone is skipped (its contract ended, so its effect ended
 * with it). Each client mends its own copy, as it locked its own copy (the user's ruling, 2026-11-06).
 */
void mend(Swing& s) {
  if (!api::alive(s.door) || !api::alive(s.body)) return;
  phasmo::Rigidbody::set_isKinematic(s.body, s.wasKinematic);
  phasmo::Rigidbody::set_constraints(s.body, s.wasConstraints);
  phasmo::Door::locked.set(s.door, s.wasLocked);
  phasmo::Door::kind.set(s.door, s.wasKind);
  phasmo::Door::CheckOcclusionPortal(s.door.get());
  PM_LOG("asterion: %s is given back (the contract's ghost changed type)", name_of(s.door).c_str());
}

/** The host: break these leaves open here and on every other client. */
void break_everywhere(const std::vector<void*>& leaves) {
  std::vector<uint32_t> ids;
  for (void* door : leaves) {
    const int32_t id = phasmo::PhotonView::get_ViewID(phasmo::Door::view.get(door));
    if (id > 0) ids.push_back(static_cast<uint32_t>(id));
    break_open(door);
  }
  if (ids.empty()) return;
  const std::vector<uint8_t> message = net_msg::doors(ids);
  net::send(message.data(), message.size(), net::To::Others, true);
}

/** The other leaf of the double door g.doors[i] (Door.otherDoor or Door.pairedDoor, named by either leaf), or null. */
Tracked* partner_of(size_t i) {
  std::vector<const void*> doors, others, paired;
  for (const Tracked& t : g.doors) {
    const bool alive = api::alive(t.door);
    doors.push_back(alive ? t.door.get() : nullptr);
    others.push_back(alive ? phasmo::Door::otherDoor.get(t.door) : nullptr);
    paired.push_back(alive ? phasmo::Door::pairedDoor.get(t.door) : nullptr);
  }
  const int k = door_partner(doors, others, paired, i);
  return k < 0 ? nullptr : &g.doors[k];
}

}  // namespace

bool resolve() { return true; }

void tick(void* ghost, int type) {
  g.battering = false;
  if (!ghost || type != kAsterion || !game::alive(ghost)) {
    g.doors.clear();
    return;
  }
  void* level = game::level_controller();
  if (level != g.level) {
    reset();
    g.level = level;
  }
  const ULONGLONG now = GetTickCount64();
  const float dt = g.lastTick ? (now - g.lastTick) / 1000.0f : 0;
  g.lastTick = now;
  if (now >= g.nextScan) {
    g.nextScan = now + kScanMs;
    scan();
  }
  const bool hunting = game::ghost_state(ghost) == phasmo::GhostState::hunting();
  const phasmo::Vector3 at = game::position(game::transform_of(ghost));
  Vector3 heading{};
  phasmo::NavMeshAgent::get_desiredVelocity_Injected(game::ghost_agent(ghost), &heading);
  for (size_t i = 0; i < g.doors.size(); ++i) {
    Tracked& t = g.doors[i];
    if (!api::alive(t.door) || !api::alive(t.leaf) || !api::alive(t.body)) continue;
    const Vector3 hinge = phasmo::Transform::get_position(t.leaf);
    const Vector3 centre = phasmo::Rigidbody::get_worldCenterOfMass(t.body);
    const float dx = centre.x - at.x, dz = centre.z - at.z;
    const float distance = std::fabs(centre.y - at.y) < 2.0f ? std::sqrt(dx * dx + dz * dz) : 1e9f;
    const bool closed = door_closed(leaf_angle(t.door, t.leaf), phasmo::Door::closedAngle.get(t.door));
    const bool towards = door_ahead(heading.x, heading.z, dx, dz, centre.x - hinge.x, centre.z - hinge.z);
    switch (t.track.step(hunting, distance, closed, towards, dt)) {
      case DoorAction::Bang: phasmo::Door::CreateDoorSlamNoise(t.door.get(), nullptr); break;
      case DoorAction::Burst: {
        // A double door gives way as one: its other leaf breaks open with it.
        std::vector<void*> leaves{t.door.get()};
        Tracked* other = partner_of(i);
        if (other && other->track.state != DoorTrack::State::Jammed) {
          other->track.jam();
          leaves.push_back(other->door.get());
        }
        break_everywhere(leaves);
        break;
      }
      case DoorAction::None: break;
    }
    if (t.track.battering()) g.battering = true;
  }
}

void tick_doors(int type) {
  if (type != kAsterion) {
    // The contract's ghost is no longer the Asterion (the Dev Menu's re-type, or its rules stopping):
    // every broken door this client still holds goes back to the game's own state (mend), once. In a
    // new level the doors are gone and mend skips them.
    for (Swing& s : g.swings) mend(s);
    g.swings.clear();
    return;
  }
  const ULONGLONG now = GetTickCount64();
  for (Swing& s : g.swings) {
    if (s.locked || !api::alive(s.door) || !api::alive(s.leaf) || !api::alive(s.body)) continue;
    const float seconds = (now - s.start) / 1000.0f;
    set_leaf_angle(s.door, s.leaf, swing_angle(s.from, s.to, seconds));
    if (asterion_locks(seconds)) lock_open(s);
  }
}

void receive(int sender, const uint8_t* data, size_t size) {
  std::vector<uint32_t> ids;
  if (sender != game::master_actor() || !net_msg::read_doors(data, size, ids)) return;
  const api::RefArray found{phasmo::Object::FindObjectsOfType(phasmo::HingeDoor::type.type_object())};
  for (uint32_t id : ids)
    for (size_t i = 0; i < found.size(); ++i) {
      void* door = found[i];
      if (api::alive(door) &&
          phasmo::PhotonView::get_ViewID(phasmo::Door::view.get(door)) == static_cast<int32_t>(id)) {
        break_open(door);
        break;
      }
    }
}

bool battering() { return g.battering; }

void reset() { g = State{}; }

}  // namespace pm::custom::asterion
