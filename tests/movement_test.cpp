// Offline tests for moving the ghost over the fake game: the host's steering (host/steering.cpp), its detour made by the
// real hooks layer on a C++ stand-in for the map's UnityPlayer.SteerDirectionCall and run the way the crowd update
// reaches it, and what the ghost's state objects say about its walk (mods/playable_ghost/walk_state.cpp).
// Run: build\movement_test.exe
#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "GhostHuntState.h"
#include "GhostWanderState.h"
#include "UnityPlayer.h"
#include "check.h"
#include "fake_game.h"
#include "game_api.h"
#include "hooks.h"
#include "log.h"
#include "steering.h"
#include "walk_state.h"

namespace {

namespace api = pm::api;
namespace fake = pm::fake;
namespace map = pm::map;
namespace steering = pm::steering;

// The log, so a refusal can be counted: one line, not one per frame's ask.
std::vector<std::string> g_lines;
void capture(const char* line) { g_lines.emplace_back(line); }
int logged(const std::string& needle) {
  int n = 0;
  for (const std::string& line : g_lines)
    if (line.find(needle) != std::string::npos) ++n;
  return n;
}

// The stand-in for the crowd's steer-direction function, hooked by the host through hooks::create exactly
// as the game's own is (map's UnityPlayer.SteerDirectionCall): it writes (target - pos) normalised into
// `out` and returns it. The crowd update reaches it through this pointer, so the host's detour sits in
// the way like it does in the game.
float* fake_dir(float* out, const float* pos, const float* target) {
  const float dx = target[0] - pos[0], dy = target[1] - pos[1], dz = target[2] - pos[2];
  const float len = std::sqrt(dx * dx + dy * dy + dz * dz);
  if (len > 0.f) {
    out[0] = dx / len;
    out[1] = dy / len;
    out[2] = dz / len;
  } else {
    out[0] = out[1] = out[2] = 0.f;
  }
  return out;
}
float* (*volatile g_dir)(float*, const float*, const float*) = &fake_dir;  // no call inlines past the hook

// The instruction the map's SteerPositionField entry names: `lea rdx,[rbx+disp32]`, the steering loop's
// read of the CrowdAgent's position. The displacements here are the test's, not the game's: the host
// must read them from the bytes at the entry rather than know any.
unsigned char g_leaA[7] = {0x48, 0x8D, 0x93, 0xC4, 0x01, 0x00, 0x00};  // disp32 0x1C4
unsigned char g_leaB[7] = {0x48, 0x8D, 0x93, 0xA8, 0x02, 0x00, 0x00};  // disp32 0x2A8
unsigned char g_badLea[7] = {0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90};  // not that instruction
int32_t disp_of(const unsigned char* lea) {
  int32_t at = 0;
  std::memcpy(&at, lea + 3, sizeof at);
  return at;
}

// A CrowdAgent, big enough for either displacement: the position is the floats at the entry's offset,
// zeroed, so the game's own answer to a (1, 0, 0) target is (1, 0, 0).
struct Agent {
  unsigned char bytes[0x1000] = {};
};

// A managed NavMeshAgent, as far as the host reads one: its class first, as a real object's, and its native object at
// the offset give_entries names.
char g_agentClass, g_notAnAgentClass;
struct Managed {
  void* klass;
  void* monitor;
  void* cachedPtr;
};

// A state object: the class pointer first, as a real one, then room for its fields. The offsets are not the game's:
// nothing here may know them.
struct StateObject {
  void* klass;
  unsigned char bytes[0x80] = {};
  template <class T>
  void put(int32_t offset, T value) {
    std::memcpy(reinterpret_cast<char*>(this) + offset, &value, sizeof value);
  }
};
char g_huntClass, g_wanderClass, g_dotsClass, g_otherClass, g_playerClass;
constexpr int32_t kHuntTarget = 0x18, kHuntSearch = 0x28;
constexpr int32_t kWanderRadius = 0x10, kWanderHas = 0x14, kWanderPoint = 0x18;
constexpr int32_t kDotsRadius = 0x30, kDotsHas = 0x34, kDotsPoint = 0x38;

// The native function the map names: from a native agent, the CrowdAgent the crowd steers.
int g_nativeObject = 0;
void* g_nativeAgent = nullptr;
void* g_crowdAgent = nullptr;
int g_internalCalls = 0;
void* fake_internal_agent(void* native) {
  g_nativeAgent = native;
  ++g_internalCalls;
  return g_crowdAgent;
}

void give_entries() {
  fake::reset();
  fake::native_site(map::UnityPlayer_SteerDirectionCall, reinterpret_cast<void*>(&fake_dir));
  fake::native_site(map::UnityPlayer_SteerPositionField, g_leaA);
  fake::native_site(map::UnityPlayer_GetInternalAgent, reinterpret_cast<void*>(&fake_internal_agent));
  fake::field(map::UnityObject_m_CachedPtr, static_cast<int32_t>(offsetof(Managed, cachedPtr)));
  fake::type(map::NavMeshAgent, &g_agentClass);
  fake::type(map::GhostHuntState, &g_huntClass);
  fake::field(map::GhostHuntState_target, kHuntTarget);
  fake::field(map::GhostHuntState_searchTarget, kHuntSearch);
  fake::type(map::GhostWanderState, &g_wanderClass);
  fake::field(map::GhostWanderState_radius, kWanderRadius);
  fake::field(map::GhostWanderState_hasDestination, kWanderHas);
  fake::field(map::GhostWanderState_destination, kWanderPoint);
  fake::type(map::GhostDotsState, &g_dotsClass);
  fake::field(map::GhostDotsState_radius, kDotsRadius);
  fake::field(map::GhostDotsState_hasDestination, kDotsHas);
  fake::field(map::GhostDotsState_destination, kDotsPoint);
}

bool bind() {
  std::string missing;
  return api::bind(fake::host(), missing) && missing.empty();
}

// No hook stands on the stand-in, every entry resolved, and the mods starting afresh.
void start() {
  pm::hooks::rollback_to(0);
  give_entries();
  CHECK(bind());
  steering::reset();
  g_lines.clear();
  pm::log::set_sink(&capture, "");
}

struct Read {
  float x, y, z;
};

// One pass of the crowd update over `agent`, through the hooked stand-in: the direction it hands on,
// given the agent's zeroed position at `positionOffset` and a (1, 0, 0) target.
Read crowd_update(const Agent& agent, int32_t positionOffset) {
  float target[3] = {1.f, 0.f, 0.f};
  float out[3] = {9.f, 9.f, 9.f};
  g_dir(out, reinterpret_cast<const float*>(agent.bytes + positionOffset), target);
  return {out[0], out[1], out[2]};
}
bool native(const Read& r) { return r.x == 1.f && r.y == 0.f && r.z == 0.f; }

// The pattern's bytes as written in the map, read here at run time, -1 for a wildcard: no value here
// is the game's.
std::vector<int> pattern_bytes(const char* pattern) {
  std::vector<int> out;
  std::istringstream in(pattern);
  for (std::string token; in >> token;) out.push_back(token == "??" ? -1 : std::stoi(token, nullptr, 16));
  return out;
}

// The two native-site entries name one span of the steering loop's bytes, and the map's own offsets say
// what sits where inside it: the call the one resolves through, and the position's lea the other names.
// The host trusts those offsets with its detour and its read, so the pattern must hold what they claim.
void the_two_entries_name_one_call_site() {
  CHECK(std::strcmp(map::UnityPlayer_SteerDirectionCall.pattern, map::UnityPlayer_SteerPositionField.pattern) == 0);
  CHECK(std::strcmp(map::UnityPlayer_SteerDirectionCall.within, ".text") == 0);
  CHECK(std::strcmp(map::UnityPlayer_SteerPositionField.within, ".text") == 0);
  const std::vector<int> pattern = pattern_bytes(map::UnityPlayer_SteerPositionField.pattern);
  const size_t callAt = static_cast<size_t>(map::UnityPlayer_SteerDirectionCall.patternOffset);
  CHECK(pattern.size() >= callAt + 5);  // the whole call sits inside the pattern
  if (pattern.size() < callAt + 5) return;
  CHECK(pattern[callAt] == 0xE8);  // and it is a call
  const size_t leaAt = static_cast<size_t>(map::UnityPlayer_SteerPositionField.patternOffset);
  CHECK(leaAt < callAt);
  CHECK(pattern[leaAt] == 0x48 && pattern[leaAt + 1] == 0x8D && pattern[leaAt + 2] == 0x93);
}

// Nothing stands on the function until something asks: an ask puts the detour in place, and a detour
// in place with nobody asked hands on exactly what the game's function worked out.
void the_detour_stays_passive_until_asked() {
  start();
  Agent mine;
  const size_t before = pm::hooks::mark();
  CHECK(native(crowd_update(mine, disp_of(g_leaA))));
  CHECK(pm::hooks::mark() == before);  // nothing hooked yet
  CHECK(steering::steer(nullptr, 0, 0));
  CHECK(pm::hooks::mark() > before);  // the ask made the detour
  CHECK(native(crowd_update(mine, disp_of(g_leaA))));  // nobody asked: the game's own direction
  steering::expire();
}

// Only the asked agent's direction changes; every other agent and every later frame keep the game's
// own until asked. The ask lasts until the host ends the frame.
void only_the_asked_agents_direction_is_replaced_this_frame() {
  start();
  Agent mine, other;
  Managed managed{&g_agentClass, nullptr, &g_nativeObject};
  g_crowdAgent = mine.bytes;
  CHECK(steering::steer(&managed, 0.6f, -0.8f));
  CHECK(g_nativeAgent == &g_nativeObject);
  const Read steered = crowd_update(mine, disp_of(g_leaA));
  CHECK(steered.x == 0.6f && steered.y == 0.f && steered.z == -0.8f);
  CHECK(crowd_update(mine, disp_of(g_leaA)).x == 0.6f);  // it stands until the next frame
  CHECK(native(crowd_update(other, disp_of(g_leaA))));   // another agent: the game's own
  steering::expire();  // nobody asked again: the game's own direction
  CHECK(native(crowd_update(mine, disp_of(g_leaA))));
  CHECK(steering::steer(&managed, 0, 0));  // a zero direction: it holds still, at its native deceleration
  const Read still = crowd_update(mine, disp_of(g_leaA));
  CHECK(still.x == 0.f && still.y == 0.f && still.z == 0.f);
  CHECK(steering::steer(&managed, 3, 3));  // not a direction: nothing steers, the earlier ask included
  CHECK(native(crowd_update(mine, disp_of(g_leaA))));
  CHECK(steering::steer(&managed, 0.6f, 0.8f));  // until a valid ask after it, in the same frame: the last valid ask counts
  const Read after = crowd_update(mine, disp_of(g_leaA));
  CHECK(after.x == 0.6f && after.y == 0.f && after.z == 0.8f);
  CHECK(steering::steer(&managed, std::nanf(""), 0));
  CHECK(native(crowd_update(mine, disp_of(g_leaA))));
  steering::expire();
}

// An object that is not a live NavMeshAgent changes nothing, and the engine's function is never given what it holds:
// another class's object (a GhostAI handed in by mistake), and one destroyed since. An earlier ask of the frame stands.
void only_a_live_nav_mesh_agent_is_steered() {
  start();
  Agent mine;
  Managed agent{&g_agentClass, nullptr, &g_nativeObject};
  g_crowdAgent = mine.bytes;
  CHECK(steering::steer(&agent, 0.6f, 0.8f));
  g_internalCalls = 0;
  Managed notAnAgent{&g_notAnAgentClass, nullptr, &g_nativeObject};
  CHECK(steering::steer(&notAnAgent, 0, 1));
  Managed destroyed{&g_agentClass, nullptr, &g_nativeObject};
  fake::destroy(&destroyed);
  CHECK(steering::steer(&destroyed, 0, 1));
  CHECK(g_internalCalls == 0);
  const Read read = crowd_update(mine, disp_of(g_leaA));
  CHECK(read.x == 0.6f && read.z == 0.8f);
  steering::expire();
}

// The host turns a managed agent into its CrowdAgent through the map. A null or destroyed agent asks for nothing, and an
// earlier ask of the frame stands.
void a_destroyed_agent_is_not_steered() {
  start();
  Agent mine;
  Managed managed{&g_agentClass, nullptr, nullptr};
  g_internalCalls = 0;
  CHECK(steering::steer(&managed, 1, 0));
  CHECK(steering::steer(nullptr, 1, 0));
  CHECK(g_internalCalls == 0 && native(crowd_update(mine, disp_of(g_leaA))));
  managed.cachedPtr = &g_nativeObject;
  g_crowdAgent = mine.bytes;
  CHECK(steering::steer(&managed, 0.6f, 0));
  managed.cachedPtr = nullptr;
  CHECK(steering::steer(&managed, 0, 1));
  const Read read = crowd_update(mine, disp_of(g_leaA));
  CHECK(read.x == 0.6f && read.z == 0.f);
  managed.cachedPtr = &g_nativeObject;
  g_crowdAgent = nullptr;  // a native agent the crowd has no entry for
  CHECK(steering::steer(&managed, 0, 1));
  const Read again = crowd_update(mine, disp_of(g_leaA));
  CHECK(again.x == 0.6f && again.z == 0.f);
  steering::expire();
}

// The CrowdAgent's position field is wherever the map's instruction says: the host reads the offset from
// those bytes at install, so a build that moves the field steers at the new one, and an agent's other
// floats are none of its business.
void the_position_offset_is_read_from_the_games_bytes() {
  start();
  Agent mine;
  Managed managed{&g_agentClass, nullptr, &g_nativeObject};
  g_crowdAgent = mine.bytes;
  CHECK(steering::steer(&managed, 0.6f, 0.8f));  // installed with the leaA displacement
  const Read steered = crowd_update(mine, disp_of(g_leaA));
  CHECK(steered.x == 0.6f && steered.z == 0.8f);
  CHECK(native(crowd_update(mine, disp_of(g_leaB))));  // asked at another offset: not the agent it was for
  steering::expire();

  pm::hooks::rollback_to(0);  // the mods restart, and this build holds the other displacement
  fake::native_site(map::UnityPlayer_SteerPositionField, g_leaB);
  bind();
  CHECK(steering::steer(&managed, 0.f, 1.f));
  CHECK(crowd_update(mine, disp_of(g_leaB)).z == 1.f);
  CHECK(native(crowd_update(mine, disp_of(g_leaA))));
  steering::expire();
}

// One of the host's steering entries did not resolve since the ask: steering says nothing of it and the
// stand-in hands on its own answer. Each one counts. (That a mod requires none of them is game_api_test's to show:
// this binary is the host's.) The hook in place proves nothing about the entries the managed agent's
// way to its CrowdAgent reads.
void an_entry_gone_after_the_hook_steers_nothing() {
  for (const pm::sdk::EntryDesc* lacking : {&map::UnityObject_m_CachedPtr, &map::UnityPlayer_GetInternalAgent}) {
    pm::hooks::rollback_to(0);
    start();
    Agent mine;
    Managed agent{&g_agentClass, nullptr, &g_nativeObject};
    g_crowdAgent = mine.bytes;
    CHECK(steering::steer(&agent, 0.6f, 0.f));
    fake::forget(*lacking);
    g_internalCalls = 0;
    CHECK(steering::steer(&agent, 0, 1));
    CHECK(g_internalCalls == 0);
    const Read read = crowd_update(mine, disp_of(g_leaA));
    CHECK(read.x == 0.6f && read.z == 0.f);  // the earlier ask stands
    steering::expire();
  }
  // The host and the offline check judge an entry alike: a native site needs its address, the others only to resolve.
  CHECK(map::steering_entry_usable(map::UnityPlayer_SteerDirectionCall, true, true));
  CHECK(!map::steering_entry_usable(map::UnityPlayer_SteerDirectionCall, true, false));
  CHECK(!map::steering_entry_usable(map::UnityPlayer_SteerPositionField, false, true));
  CHECK(map::steering_entry_usable(map::NavMeshAgent, true, false));
  CHECK(!map::steering_entry_usable(map::NavMeshAgent, false, false));
  pm::hooks::rollback_to(0);
  give_entries();
  fake::native_site(map::UnityPlayer_SteerPositionField, nullptr);
  bind();
  steering::reset();
  CHECK(steering::missing() == map::UnityPlayer_SteerPositionField.key);
  give_entries();
  bind();
}

// One of the steering entries did not resolve in this build: steering says so and names it, and nothing
// is hooked. Each one counts.
void an_entry_that_did_not_resolve_makes_it_unavailable() {
  for (const pm::sdk::EntryDesc* lacking : map::kSteeringEntries) {
    pm::hooks::rollback_to(0);
    give_entries();
    fake::forget(*lacking);
    bind();
    steering::reset();
    CHECK(steering::missing() == lacking->key);
    CHECK(!steering::steer(nullptr, 0, 0));
    Agent mine;
    CHECK(native(crowd_update(mine, disp_of(g_leaA))));  // nothing was hooked
  }
  // The type every agent is checked against is among them: without it nothing may steer, since nothing could be told
  // apart from a NavMeshAgent.
  pm::hooks::rollback_to(0);
  give_entries();
  fake::forget(map::NavMeshAgent);
  bind();
  steering::reset();
  CHECK(steering::missing() == map::NavMeshAgent.key);
  CHECK(!steering::steer(nullptr, 0, 0));
  give_entries();
  CHECK(steering::missing().empty());
}

// The bytes at the position entry are not the instruction (another build, or an entry found where it
// should not be): refused, nothing written, nothing left in the hooks' group. Nothing tries again until the
// mods start afresh, neither a frame's ask nor a start's question, or a mod asking each frame in a refused
// build would stop every thread each frame. The refusal is logged once. After that start, one question
// tries again and installs.
void a_refused_detour_leaves_nothing_installed() {
  start();
  Agent mine;
  Managed managed{&g_agentClass, nullptr, &g_nativeObject};
  g_crowdAgent = mine.bytes;
  CHECK(steering::steer(nullptr, 0, 0));  // an earlier install, which the restart must forget
  pm::hooks::rollback_to(0);
  fake::native_site(map::UnityPlayer_SteerPositionField, g_badLea);
  bind();
  CHECK(!steering::steer(nullptr, 0, 0));
  CHECK(!steering::steer(&managed, 0.6f, 0.8f));
  CHECK(!steering::steer(&managed, 0.6f, 0.8f));
  CHECK(logged("position field cannot be read") == 1);
  CHECK(pm::hooks::mark() == 0);  // nothing left queued: the failed install took its group record back
  CHECK(native(crowd_update(mine, disp_of(g_leaA))));
  fake::native_site(map::UnityPlayer_SteerPositionField, g_leaA);
  bind();
  CHECK(!steering::steer(&managed, 0.6f, 0.8f));  // no second try until the mods start afresh
  steering::reset();
  CHECK(steering::steer(nullptr, 0, 0));
  CHECK(steering::steer(&managed, 0.6f, 0.8f));
  const Read read = crowd_update(mine, disp_of(g_leaA));
  CHECK(read.x == 0.6f && read.z == 0.8f);
  steering::expire();
}

// The detour is a hook like any other: it goes with the group that made it, and with every mod's hooks
// when the mods restart. The next ask makes it again.
void the_hook_goes_the_way_every_hook_does() {
  start();
  Agent mine;
  Managed managed{&g_agentClass, nullptr, &g_nativeObject};
  g_crowdAgent = mine.bytes;

  pm::hooks::begin_group();  // a mod that does not start
  CHECK(steering::steer(&managed, 0.f, 1.f));
  CHECK(crowd_update(mine, disp_of(g_leaA)).z == 1.f);
  pm::hooks::rollback_group();
  CHECK(native(crowd_update(mine, disp_of(g_leaA))));

  const size_t mods = pm::hooks::mark();  // the mods' restart
  CHECK(steering::steer(&managed, 0.6f, 0.f));
  CHECK(crowd_update(mine, disp_of(g_leaA)).x == 0.6f);
  pm::hooks::rollback_to(mods);
  CHECK(native(crowd_update(mine, disp_of(g_leaA))));

  CHECK(steering::steer(&managed, 0.f, 1.f));  // asked again: a new detour
  CHECK(crowd_update(mine, disp_of(g_leaA)).z == 1.f);
  pm::hooks::rollback_to(0);  // shutdown removes every hook the same way
  CHECK(native(crowd_update(mine, disp_of(g_leaA))));
  steering::expire();
}

// The seqlock under the detour: worker threads run the hooked function while the main thread republishes
// the frame's ask. Each call answers with the game's own direction or with one whole ask for the agent it
// was given, never a mix: never one agent's x with another's z, and never an agent's direction before
// that agent was ever published.
void workers_never_see_half_an_ask() {
  start();
  Agent a, b;
  Managed managed{&g_agentClass, nullptr, &g_nativeObject};
  g_crowdAgent = a.bytes;
  CHECK(steering::steer(&managed, 0, 0));  // install the detour
  const int32_t off = disp_of(g_leaA);
  constexpr float kZa[5] = {0.f, 0.1f, 0.2f, 0.3f, 0.4f};  // what a snapshot for a can carry
  constexpr float kZb[3] = {0.6f, 0.7f, 0.8f};             // and for b
  std::atomic<bool> stop{false};
  std::atomic<int> mixed{0};
  const auto worker = [&] {
    float target[3] = {1.f, 0.f, 0.f};
    while (!stop.load(std::memory_order_relaxed)) {
      float outA[3] = {9.f, 9.f, 9.f};
      g_dir(outA, reinterpret_cast<const float*>(a.bytes + off), target);
      const bool aOk = (outA[0] == 1.f && outA[1] == 0.f && outA[2] == 0.f) ||
                       (outA[0] == 0.6f && outA[1] == 0.f && outA[2] >= 0.f && outA[2] <= 0.4f);
      float outB[3] = {9.f, 9.f, 9.f};
      g_dir(outB, reinterpret_cast<const float*>(b.bytes + off), target);
      const bool bOk = (outB[0] == 1.f && outB[1] == 0.f && outB[2] == 0.f) ||
                       (outB[0] == 0.2f && outB[1] == 0.f && outB[2] >= 0.6f && outB[2] <= 0.8f);
      if (!aOk || !bOk) ++mixed;
    }
  };
  std::vector<std::thread> workers;
  for (int i = 0; i < 4; ++i) workers.emplace_back(worker);
  for (int i = 0; i < 3000; ++i) {
    g_crowdAgent = a.bytes;
    CHECK(steering::steer(&managed, 0.6f, kZa[i % 5]));
    g_crowdAgent = b.bytes;
    CHECK(steering::steer(&managed, 0.2f, kZb[i % 3]));
  }
  stop.store(true);
  for (std::thread& w : workers) w.join();
  CHECK(mixed.load() == 0);
  g_crowdAgent = a.bytes;
  steering::expire();
  pm::hooks::rollback_to(0);
}

// A hunt searches once it has lost its target and has a player to search for. Only the hunt's own object says so, and
// each of the two is read through its own entry.
void a_hunt_searches_with_no_target_and_someone_to_find() {
  namespace walk = pm::walk_state;
  start();
  void* player[2] = {&g_playerClass, nullptr};
  StateObject hunt{&g_huntClass};
  CHECK(!walk::hunt_searching(&hunt));  // neither
  hunt.put<void*>(kHuntSearch, player);
  CHECK(walk::hunt_searching(&hunt));
  hunt.put<void*>(kHuntTarget, player);
  CHECK(!walk::hunt_searching(&hunt));  // it has them in its sights
  hunt.put<void*>(kHuntTarget, nullptr);
  fake::destroy(player);
  CHECK(!walk::hunt_searching(&hunt));  // whom it searched for has gone
  StateObject wander{&g_wanderClass};
  wander.put<void*>(kHuntSearch, &g_playerClass);
  CHECK(!walk::hunt_searching(&wander));
  CHECK(!walk::hunt_searching(nullptr));
}

// A wander's reach is its radius, or its point when that is further; a D.O.T.S. walk's the same, through its own
// entries. Another state says nothing, and the reach it is given stays.
void a_wanders_reach_is_read_from_its_own_class() {
  namespace walk = pm::walk_state;
  namespace tether = pm::tether;
  start();
  StateObject wander{&g_wanderClass};
  wander.put<int32_t>(kWanderRadius, 3);
  tether::Reach reach;
  CHECK(walk::wander_reach(&wander, 1, 2, reach));
  CHECK(reach.x == 1 && reach.z == 2 && reach.radius == 3);
  // No point chosen yet: what the point's field holds is not one.
  wander.put(kWanderPoint, phasmo::Vector3{100, 0, 100});
  CHECK(walk::wander_reach(&wander, 1, 2, reach) && reach.radius == 3);
  wander.put<bool>(kWanderHas, true);
  wander.put(kWanderPoint, phasmo::Vector3{7, 40, 10});
  CHECK(walk::wander_reach(&wander, 1, 2, reach) && reach.radius == 10);  // on the level: y plays no part

  StateObject dots{&g_dotsClass};
  dots.put<int32_t>(kDotsRadius, 2);
  CHECK(walk::wander_reach(&dots, 0, 0, reach) && reach.radius == 2);
  dots.put<bool>(kDotsHas, true);
  dots.put(kDotsPoint, phasmo::Vector3{0, 0, 5});
  CHECK(walk::wander_reach(&dots, 0, 0, reach) && reach.radius == 5);

  StateObject other{&g_otherClass};
  other.put<int32_t>(kWanderRadius, 9);
  tether::Reach kept{1, 2, 3};
  CHECK(!walk::wander_reach(&other, 0, 0, kept) && !walk::wander_reach(nullptr, 0, 0, kept));
  CHECK(kept.x == 1 && kept.z == 2 && kept.radius == 3);
}

}  // namespace

// The host's own view of the map, which the steering reads (game_map.cpp defines it in the host): the fake's every entry.
const PmGameEntry* pm::api::host_only::game_entry(const char* key) { return pm::fake::host_entry(key); }

int main() {
  CHECK(pm::hooks::init());  // the one MinHook instance, as the host's startup takes it
  the_two_entries_name_one_call_site();
  the_detour_stays_passive_until_asked();
  only_the_asked_agents_direction_is_replaced_this_frame();
  only_a_live_nav_mesh_agent_is_steered();
  a_destroyed_agent_is_not_steered();
  the_position_offset_is_read_from_the_games_bytes();
  an_entry_gone_after_the_hook_steers_nothing();
  an_entry_that_did_not_resolve_makes_it_unavailable();
  a_refused_detour_leaves_nothing_installed();
  the_hook_goes_the_way_every_hook_does();
  workers_never_see_half_an_ask();
  a_hunt_searches_with_no_target_and_someone_to_find();
  a_wanders_reach_is_read_from_its_own_class();
  std::printf(g_failures ? "%d check(s) failed\n" : "all movement tests passed\n", g_failures);
  return g_failures ? 1 : 0;
}
