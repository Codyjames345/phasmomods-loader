#include "squatter_door.h"

#include <algorithm>
#include <optional>
#include <type_traits>

#include "CursedItems.h"
#include "Door.h"
#include "GhostAI.h"
#include "LevelController.h"
#include "LevelRoom.h"
#include "Photon.h"
#include "Player.h"
#include "Props.h"
#include "UnityObject.h"
#include "game_api.h"
#include "held.h"
#include "log.h"
#include "room_gates.h"
#include "runtime.h"
#include "squatter_difficulty.h"

namespace pm::custom::squatter::door {
namespace {

// An exit this client holds, and what the master's re-lock has read of it (relock).
struct HeldExit {
  api::Held door;
  bool seenLocked = false;             // the master read it locked since the hold or since its last re-lock
  std::optional<uint64_t> relockedAt;  // when the master last locked it again
};

api::Held g_level;               // the LevelController whose exits are held, or null
std::vector<HeldExit> g_locked;  // its exits, as they were when the hold began
Attempt g_callback;
int g_openExitsWish = 0;  // MonkeyPaw.OpenExitsWish calls running on this thread
bool g_haunting = false;  // set_haunting: the master's lock is the Squatter's

// The quiet open waiting for the door's view (open_quietly, open_step).
api::Held g_opening;            // the door, or null
api::Held g_openingLevel;       // the LevelController it was asked under
uint64_t g_openDeadline = 0;

/** The current map's live LevelController, or null. */
void* level() {
  void* l = phasmo::LevelController::instance.get();
  return l && api::alive(l) ? l : nullptr;
}

void forget_open() {
  g_opening = nullptr;
  g_openingLevel = nullptr;
  g_openDeadline = 0;
}

/** Forgets a lock, and an open still waiting, whose map is gone, so the next contract starts afresh. */
void forget_old_level() {
  if (g_level && g_level.get() != level()) reset();
  if (g_opening && g_openingLevel.get() != level()) forget_open();
}

/** The Transform HingeDoor.SwingDoor turns: Door.body's, or the door's own when it has no body. */
void* leaf_transform(void* d) {
  void* body = phasmo::Door::body.get(d);
  return phasmo::Component::get_transform(body && api::alive(body) ? body : d);
}

/** The angle `d`'s leaf stands at now, in degrees on its hinge axis (HingeDoor.hingeAxis). */
float leaf_now(void* d) {
  const phasmo::Vector3 euler = phasmo::Transform::get_localEulerAngles(leaf_transform(d));
  return leaf_angle(euler, phasmo::HingeDoor::hingeAxis.get(d), phasmo::Axis::X(), phasmo::Axis::Z());
}

/** Which way `d`'s leaf turns as it opens, read from its hinge's joint (hinge_sides); unknown without a live joint. */
HingeSides sides_of(void* d) {
  const auto joint = phasmo::HingeDoor::joint.get(d);
  if (!joint || !api::alive(joint.raw())) return {};
  const int32_t axis = phasmo::HingeDoor::hingeAxis.get(d);
  const int hinge = axis == phasmo::Axis::X() ? 0 : axis == phasmo::Axis::Z() ? 2 : 1;
  bool mirrored = false;
  if (const auto parent = phasmo::Transform::get_parent(leaf_transform(d))) {
    const phasmo::Vector3 scale = phasmo::Transform::get_lossyScale(parent);
    mirrored = scale.x * scale.y * scale.z < 0.0f;
  }
  return hinge_sides(phasmo::Joint::get_axis(joint), hinge,
                     phasmo::ConfigurableJoint::get_lowAngularXLimit(joint).limit,
                     phasmo::ConfigurableJoint::get_highAngularXLimit(joint).limit, mirrored);
}

/**
 * Opens `d` as the game's ghost moves it, to the side its joint lets its leaf turn to (open_angle): by its animated turn
 * (HingeDoor.SwingDoor, over kSwingSeconds), or, for a door the game moves by force (Door.useForceInsteadOfAnimations),
 * whose animated turn would take it off its hinges, by its leaf's physics (HingeDoor.OpenDoor). SwingDoor turns the
 * leaf by its fraction of the shorter turn to the game's open angle (HingeDoor.openAngle), so a fraction below 0 turns
 * it the other way. OpenDoor pushes by the side Awake took before HingeDoor.openAngleReversed, turned round by its first
 * argument; with no joint to read it opens as the ghost's force move (Door.GhostForceDoor) does, its first argument
 * false. Its RPC unbuffered; the door's view, this client's, carries it to every other client.
 */
void open_now(void* d) {
  const float closed = phasmo::Door::closedAngle.get(d), game = phasmo::HingeDoor::openAngle.get(d);
  if (phasmo::Door::useForceInsteadOfAnimations.get(d)) {
    const int push = sides_of(d).push;
    const int awake = (phasmo::HingeDoor::openAngleReversed.get(d) ? -1 : 1) * (delta_angle(closed, game) >= 0 ? 1 : -1);
    const bool turnRound = push != 0 && push != awake;
    phasmo::HingeDoor::OpenDoor(d, turnRound, kPushStrength, false);
    PM_LOG("squatter: a door pushed open%s", turnRound ? " (its joint's way, against the game's push)" : "");
    return;
  }
  const float now = leaf_now(d), to = open_angle(d), toGame = delta_angle(now, game);
  if (std::fabs(toGame) < 1.0f) {
    // Its leaf stands at the game's open angle, so SwingDoor has no turn to take a fraction of. Not seen: the joint
    // pulls a leaf there back shut unless that is the side it lets it turn to, and then the door is open already.
    PM_LOG("squatter: a door left alone (its leaf stands at the game's open angle, %.0f degrees from its own)",
           gap_degrees(game, to));
    return;
  }
  phasmo::HingeDoor::SwingDoor(d, false, kSwingSeconds, delta_angle(now, to) / toGame, false);
  // How far its hinge opens, against kPassDegrees: a door that opens less lets it through at its open angle.
  PM_LOG("squatter: a door swung open (it opens %.0f degrees%s)", gap_degrees(to, closed),
         gap_degrees(to, game) > kShutDegrees ? ", the other way from the game's open angle" : "");
}

/** Adds the live doors of the Door[] `doors` to `out`, each once. */
void add_doors(void* doors, std::vector<void*>& out) {
  if (!doors) return;
  const api::RefArray list{doors};
  for (size_t i = 0; i < list.size(); ++i)
    if (void* d = list[i]; d && api::alive(d) && std::find(out.begin(), out.end(), d) == out.end()) out.push_back(d);
}

/** Whether `d` is one of the exits lock_all locked for the current map. */
bool locked_exit(void* d) {
  forget_old_level();
  return d && std::any_of(g_locked.begin(), g_locked.end(), [d](const HeldExit& e) { return e.door.get() == d; });
}

/** Holds `doors`, the exits of the map whose LevelController is `l`, on this client from now on. */
void hold(void* l, const std::vector<void*>& doors) {
  g_level = l;
  g_locked.clear();
  for (void* d : doors) {
    HeldExit e;
    e.door = d;
    g_locked.push_back(std::move(e));
  }
  PM_LOG("squatter: %zu exit(s) held", doors.size());
}

/**
 * Whether the game's own check of Door.HuntingCloseDoorNetworked's sender lets the call in `info` (a
 * PhotonMessageInfo) through: outside a room or offline every call, in a room only one from the room's first actor, the
 * lowest actor number of PhotonNetwork.get_PlayerList (sdk/systems/photon.md, "The game's checks on an RPC"). A list
 * the game would throw on, or no sender, lets nothing through.
 */
bool sent_by_first_actor(void* info) {
  if (!phasmo::PhotonNetwork::get_InRoom() || phasmo::PhotonNetwork::get_OfflineMode()) return true;
  std::vector<int> actors;
  if (!room_gates::room_actors(actors) || actors.empty()) return false;
  void* sender = info ? phasmo::PhotonMessageInfo::Sender.get(info) : nullptr;
  return sender && room_gates::actor_number(sender) == *std::min_element(actors.begin(), actors.end());
}

/**
 * Whether this client may send the hunt lock: the room's first actor, whom its RPCs alone accept, or offline (photon.md,
 * "What a mod must not do": the master alone is not enough). False when the room's list cannot be read.
 */
bool local_is_first_actor() {
  if (!phasmo::PhotonNetwork::get_InRoom() || phasmo::PhotonNetwork::get_OfflineMode()) return true;
  std::vector<int> actors;
  if (!room_gates::room_actors(actors) || actors.empty()) return false;
  const int local = room_gates::local_actor();
  return local != 0 && local == *std::min_element(actors.begin(), actors.end());
}

/** Reports a try at a locked exit to the callback; nothing it throws reaches the game. */
void report(void* d) {
  if (!g_callback || !locked_exit(d)) return;
  try {
    g_callback(d);
  } catch (...) {
    PM_LOG("squatter: a door attempt's callback threw");
  }
}

void detour_attempt(api::Original<phasmo::Door::AttemptToUnlockDoor> original, void* d) {
  report(d);
  original(d);
}

void detour_grabbed(api::Original<phasmo::Door::GrabbedDoor> original, void* d) {
  report(d);
  original(d);
}

// The master's lock reaching this client: the game's own RPC body runs first, as it would, checks and all. Once it has
// taken a lock of an exit from the room's first actor while the Squatter haunts, this client holds every exit of the
// map, in the same call that brought the lock, so no Monkey Paw call on this client falls between the two. Nothing here
// changes what the body does or what it refuses.
void detour_hunting_close_networked(api::Original<phasmo::Door::HuntingCloseDoorNetworked> original, void* d,
                                    void* info) {
  original(d, info);
  forget_old_level();
  if (g_level || !g_haunting || friendly() || !sent_by_first_actor(info)) return;
  const std::vector<void*> doors = exits();
  if (std::find(doors.begin(), doors.end(), d) != doors.end()) hold(level(), doors);
}

// The Monkey Paw never opens an exit the Squatter holds (the user's rule, 2026-11-08). Each detour refuses only the
// call that would undo the lock for a held exit, on every client that runs it, and lets every other call through; the
// rest of each wish stays the game's (sdk/systems/doors.md, "The Monkey Paw").

// The paw's timed lock, whose only callers are the wishes: it would clear the lock at once and reopen the door after.
void detour_lock_for_time(api::Original<phasmo::Door::LockDoorForTime> original, void* d, float seconds,
                          bool takeOwnership) {
  if (holds(d)) {
    PM_LOG("squatter: a Monkey Paw wish left a locked exit shut");
    return;
  }
  original(d, seconds, takeOwnership);
}

// Either way it clears the lock, and `true` switches the door back on: the timed lock's start and end, the wish that
// opens every exit, and a hunt's end, which the Squatter never has.
void detour_toggle_lock(api::Original<phasmo::Door::ToggleDoorLock> original, void* d, bool on, bool b) {
  if (holds(d)) return;
  original(d, on, b);
}

// Inside the wish that opens every exit only: the house key's unlock (Door.AttemptToUnlockDoor) stays the game's.
void detour_unlock(api::Original<phasmo::Door::UnlockDoor> original, void* d, bool sound) {
  if (g_openExitsWish > 0 && holds(d)) return;
  original(d, sound);
}

void detour_hunt_collider(api::Original<phasmo::Door::ForceToggleHuntCollider> original, void* d, bool on) {
  if (g_openExitsWish > 0 && holds(d)) return;
  original(d, on);
}

void detour_open_exits_wish(api::Original<phasmo::MonkeyPaw::OpenExitsWish> original, void* paw, void* wisher) {
  struct Running {
    Running() { ++g_openExitsWish; }
    ~Running() { --g_openExitsWish; }
  } running;
  if (locked()) PM_LOG("squatter: a Monkey Paw wish to open the exits leaves the locked exits shut");
  original(paw, wisher);
}

}  // namespace

std::vector<void*> exits() {
  std::vector<void*> out;
  void* l = level();
  if (!l) return out;
  add_doors(phasmo::LevelController::huntingDoors.get(l), out);
  if (void* variations = phasmo::LevelController::mapVariations.get(l)) {
    const api::RefArray list{variations};
    for (size_t i = 0; i < list.size(); ++i)
      if (void* v = list[i]) add_doors(phasmo::SmallMapVariation::huntingDoorsToLock.get(v), out);
  }
  return out;
}

int living_inside() {
  using Room = std::remove_cvref_t<decltype(phasmo::Player::currentRoom)>;
  using Dead = std::remove_cvref_t<decltype(phasmo::Player::isDead)>;
  using Kind = std::remove_cvref_t<decltype(phasmo::LevelRoom::kind)>;
  using Outside = std::remove_cvref_t<decltype(phasmo::RoomKind::outsideMap)>;
  // An unresolved field reads 0 or false and outsideMap's number 0, which would count a player wrongly: unknown.
  if (!Room::use::resolved() || !Dead::use::resolved() || !Kind::use::resolved() || !Outside::use::resolved())
    return -1;
  void* net = phasmo::Network::get_Instance();
  void* spots = net ? phasmo::Network::playerSpots.get(net) : nullptr;
  if (!spots) return -1;
  const api::List list{spots};
  if (list.size() == 0) return -1;
  const int32_t outside = phasmo::RoomKind::outsideMap();
  int inside = 0;
  for (size_t i = 0; i < list.size(); ++i) {
    void* spot = list[i];
    void* player = spot ? phasmo::PlayerSpot::player.get(spot) : nullptr;
    if (!player) return -1;
    if (phasmo::Player::isDead.get(player)) continue;
    void* room = phasmo::Player::currentRoom.get(player);
    if (!room) return -1;
    if (phasmo::LevelRoom::kind.get(room) != outside) ++inside;
  }
  return inside;
}

bool lock_all() {
  forget_old_level();
  if (g_level) return true;
  // Another client holds the exits from the master's word alone (detour_hunting_close_networked), never its own count.
  if (!phasmo::PhotonNetwork::get_IsMasterClient() || !local_is_first_actor()) return false;
  void* l = level();
  if (!l || friendly()) return false;  // an unreadable difficulty counts as friendly: never lock
  const std::vector<void*> doors = exits();
  if (doors.empty()) return false;
  // The game's own hunt lock, from the client a hunt calls it on: its RPCs refuse any sender but the room's first
  // actor (sdk/systems/doors.md, "Who may send what").
  for (void* d : doors) phasmo::Door::HuntingCloseDoor(d);
  if (!g_level) hold(l, doors);  // the master's own RPC may have held them already
  return true;
}

bool locked() {
  forget_old_level();
  return static_cast<bool>(g_level.get());
}

bool holds(void* door) { return locked_exit(door); }

int relock(uint64_t now) {
  forget_old_level();
  if (!g_level || !phasmo::PhotonNetwork::get_IsMasterClient() || !local_is_first_actor() || friendly()) return 0;
  int relocked = 0;
  for (HeldExit& e : g_locked) {
    void* d = e.door.get();
    if (!d || !api::alive(d)) continue;
    const bool lockedHere = phasmo::Door::locked.get(d);
    e.seenLocked = e.seenLocked || lockedHere;
    // Grabbable again, or unlocked after this client read it locked: a wish's unlock that raced the lock. An exit
    // another player's client owns never reads locked here, as the game's lock stays on its owner (doors.md).
    const bool reopened = phasmo::Door::grabbable.get(d) || (e.seenLocked && !lockedHere);
    if (!reopened || (e.relockedAt && now - *e.relockedAt < kRelockMs)) continue;
    phasmo::Door::HuntingCloseDoor(d);
    e.seenLocked = false;
    e.relockedAt = now;
    ++relocked;
  }
  if (relocked) PM_LOG("squatter: %d reopened exit(s) locked again", relocked);
  return relocked;
}

// How far `d`'s leaf stands from shut, in degrees (gap_degrees), by its angle on its hinge axis.
float leaf_gap(void* d) { return gap_degrees(leaf_now(d), phasmo::Door::closedAngle.get(d)); }

bool passable(void* d) {
  if (!d || !api::alive(d)) return true;
  return !phasmo::HingeDoor::type.is(d) || fits(leaf_gap(d));
}

bool shut(void* d) {
  if (!d || !api::alive(d)) return false;
  return phasmo::HingeDoor::type.is(d) ? reads_shut(leaf_gap(d)) : phasmo::Door::closed.get(d);
}

bool lets_through(void* d) {
  if (passable(d)) return true;  // no door, another kind of door, or a gap that fits
  return reads_shut(gap_degrees(leaf_now(d), open_angle(d)));  // as far open as it swings
}

float open_angle(void* d) {
  const float closed = phasmo::Door::closedAngle.get(d), game = phasmo::HingeDoor::openAngle.get(d);
  const int side = sides_of(d).angle;
  return side == 0 ? game : closed + side * std::fabs(delta_angle(closed, game));
}

std::optional<Leaf> leaf_of(void* d) {
  if (!d || !api::alive(d) || !phasmo::HingeDoor::type.is(d)) return std::nullopt;
  void* t = leaf_transform(d);
  void* collider = t ? phasmo::Component::GetComponentInChildren(t, phasmo::Collider::type.type_object(), false)
                     : nullptr;
  if (!collider) return std::nullopt;
  Leaf leaf;
  leaf.pivot = phasmo::Transform::get_position(t);
  leaf.rotation = phasmo::Transform::get_rotation(t);
  leaf.euler = phasmo::Transform::get_localEulerAngles(t);
  leaf.centre = phasmo::Collider::get_bounds(collider).center;
  leaf.axis = phasmo::HingeDoor::hingeAxis.get(d);
  leaf.axisX = phasmo::Axis::X();
  leaf.axisZ = phasmo::Axis::Z();
  leaf.openAngle = open_angle(d);
  return leaf;
}

bool may_open(void* d) {
  void* l = level();
  if (!d || !l || !api::alive(d) || !phasmo::PhotonNetwork::get_IsMasterClient()) return false;
  if (!phasmo::HingeDoor::type.is(d)) return false;  // the opener traced is HingeDoor's own
  const std::vector<void*> doors = exits();
  if (std::find(doors.begin(), doors.end(), d) != doors.end() || holds(d)) return false;
  // A door of kind None, as the game's own contract-start opener takes, that does not let it through yet (lets_through:
  // its gap too narrow to pass, gap_degrees and fits, and its leaf short of its own open angle), never Door.closed,
  // which stays set on a door its physics swung open. A door already as open as it goes is never opened again: that
  // replayed the clip at it over and over (user, 2026-12-10).
  if (phasmo::Door::kind.get(d) != phasmo::DoorKind::None()) return false;
  if (lets_through(d)) return false;
  void* interact = phasmo::Door::interact.get(d);
  if (!interact || !api::alive(interact)) return false;
  // What the game holds the door to now, left as it is: a lock, a switch-off, a hand or a ghost's force on it.
  return !phasmo::Door::locked.get(d) && phasmo::Door::grabbable.get(d) &&
         !phasmo::PhotonObjectInteract::inUse.get(interact);
}

Opening open_quietly(void* d, uint64_t now) {
  forget_old_level();
  if (g_opening) return g_opening.get() == d ? Opening::Waiting : Opening::Refused;
  if (!may_open(d)) return Opening::Refused;
  void* view = phasmo::Door::view.get(d);
  if (phasmo::PhotonView::get_IsMine(view)) {
    open_now(d);
    return Opening::Opened;
  }
  phasmo::PhotonView::RequestOwnership(view);  // a door's view is a Takeover view: granted when it comes back
  g_opening = d;
  g_openingLevel = level();
  g_openDeadline = now + kOpenWaitMs;
  return Opening::Waiting;
}

Opening open_step(uint64_t now) {
  forget_old_level();
  void* d = g_opening.get();
  if (!d) return Opening::Idle;
  if (!may_open(d) || now >= g_openDeadline) {
    forget_open();
    return Opening::Refused;
  }
  if (!phasmo::PhotonView::get_IsMine(phasmo::Door::view.get(d))) return Opening::Waiting;
  forget_open();
  open_now(d);
  return Opening::Opened;
}

void on_attempt(Attempt callback) { g_callback = std::move(callback); }

void set_haunting(bool on) { g_haunting = on; }

bool create_hooks() {
  constexpr api::Twins only = api::Twins::CanonicalOnly;
  return api::hook<phasmo::Door::AttemptToUnlockDoor>(&detour_attempt, "Door.AttemptToUnlockDoor", only) &&
         api::hook<phasmo::Door::GrabbedDoor>(&detour_grabbed, "Door.GrabbedDoor", only) &&
         api::hook<phasmo::Door::LockDoorForTime>(&detour_lock_for_time, "Door.LockDoorForTime", only) &&
         api::hook<phasmo::Door::ToggleDoorLock>(&detour_toggle_lock, "Door.ToggleDoorLock", only) &&
         api::hook<phasmo::Door::UnlockDoor>(&detour_unlock, "Door.UnlockDoor", only) &&
         api::hook<phasmo::Door::ForceToggleHuntCollider>(&detour_hunt_collider, "Door.ForceToggleHuntCollider",
                                                          only) &&
         api::hook<phasmo::MonkeyPaw::OpenExitsWish>(&detour_open_exits_wish, "MonkeyPaw.OpenExitsWish", only) &&
         api::hook<phasmo::Door::HuntingCloseDoorNetworked>(&detour_hunting_close_networked,
                                                            "Door.HuntingCloseDoorNetworked", only);
}

void release() {
  forget_old_level();
  void* l = g_level.get();
  if (!l) return;
  void* ghost = phasmo::LevelController::currentGhost.get(l);
  const bool hunting = ghost && api::alive(ghost) && phasmo::GhostAI::isHunting.get(ghost);
  const bool unlock = phasmo::PhotonNetwork::get_IsMasterClient() && !hunting;
  reset();  // first, so the hooks let the game's unlock through
  PM_LOG("squatter: the exits are let go");
  if (unlock) phasmo::LevelController::UnlockHuntingDoors(l);
}

void reset() {
  g_locked.clear();
  g_level = nullptr;
  forget_open();
}

}  // namespace pm::custom::squatter::door
