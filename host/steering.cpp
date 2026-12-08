#include "steering.h"

#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>

#include "game_api.h"
#include "hooks.h"
#include "log.h"
#include "runtime.h"

namespace pm::steering {
namespace {

using pm::api::host_only::game_entry;

// The crowd's steer-direction function, as the map describes it (sdk/map/UnityPlayer.h):
// out = (target - pos) normalised.
using dir_fn = float* (*)(float* out, const float* pos, const float* target);

// One frame's ask, published by the main thread and read on Unity's job-worker threads, many at once.
// A seqlock: the writer moves the sequence number to odd, writes the fields, and moves it to even; a
// reader that finds the same even number before and after its reads has one whole snapshot, and one
// that does not passes straight on. So a worker never sees a new agent with an old direction, and a
// read never blocks, allocates or throws. Main thread only, outside the crowd update.
std::atomic<uint32_t> g_seq{0};
std::atomic<void*> g_pos{nullptr};  // the CrowdAgent position this direction is for; null when no ask
std::atomic<float> g_dx{0.f};
std::atomic<float> g_dz{0.f};

void publish(void* pos, float dx, float dz) {
  const uint32_t next = g_seq.load(std::memory_order_relaxed) + 1;  // odd: a write is open
  g_seq.store(next, std::memory_order_relaxed);
  g_pos.store(pos, std::memory_order_relaxed);
  g_dx.store(dx, std::memory_order_relaxed);
  g_dz.store(dz, std::memory_order_relaxed);
  g_seq.store(next + 1, std::memory_order_release);  // even: the snapshot is whole
}

dir_fn g_original = nullptr;  // the game's function, through the hook chain
void* g_hooked = nullptr;     // the address the detour was made at
int32_t g_posField = 0;       // the CrowdAgent position field's offset, read from the game's bytes
bool g_refused = false;       // the last install was refused: nothing tries again until reset

// The detour, on the crowd's job-worker threads. It calls the game's function first, then answers for
// the one asked agent: only the direction is replaced, so the desired-speed multiply, braking, the
// separation blend, the FLT_MAX stop logic, integration, collision, off-mesh links, path and
// destination all stay the game's own. Nothing here allocates, logs, blocks or throws.
float* detour(float* out, const float* pos, const float* target) {
  const pm::hooks::Guard inFlight;  // shutdown waits for this call
  float* answer = g_original(out, pos, target);
  const uint32_t start = g_seq.load(std::memory_order_acquire);
  if (start & 1u) return answer;  // a snapshot open on the main thread: the game's own direction
  const void* asked = g_pos.load(std::memory_order_relaxed);
  const float dx = g_dx.load(std::memory_order_relaxed);
  const float dz = g_dz.load(std::memory_order_relaxed);
  if (g_seq.load(std::memory_order_acquire) != start) return answer;  // torn: pass straight on
  if (asked != nullptr && asked == static_cast<const void*>(pos)) {
    out[0] = dx;
    out[1] = 0.f;  // a ghost walks on the level: the direction's y is zero, as the stub's was
    out[2] = dz;
  }
  return answer;
}

const PmGameEntry* site() { return game_entry(pm::map::UnityPlayer_SteerDirectionCall.key); }

bool in_place() {
  return g_original && g_hooked && hooks::created(g_hooked, reinterpret_cast<void*>(&detour));
}

// Make the detour. A call-target entry only ever resolves to code inside the searched .text
// (sdk/resolver/resolver.cpp resolve_native_site refuses it otherwise), so an entry that resolved is
// already UnityPlayer's own code: nothing here re-derives the module or its ranges.
bool install() {
  g_original = nullptr;
  g_hooked = nullptr;
  if (const std::string lacking = missing(); !lacking.empty()) {
    PM_LOG("steering: these game entries did not resolve: %s; steering unavailable", lacking.c_str());
    return false;
  }
  // The detour must be made on the entry's own code.
  const PmGameEntry* fn = site();
  if (!fn || !fn->code) {
    PM_LOG("steering: the steer-direction entry gives no code; steering unavailable");
    return false;
  }
  // The CrowdAgent position field's offset, read from the game's own instruction (map's
  // SteerPositionField): `lea rdx,[rbx+disp32]`. The map matched those bytes; check them again and
  // read the offset, which is never a constant in this file.
  const PmGameEntry* lea = game_entry(pm::map::UnityPlayer_SteerPositionField.key);
  const unsigned char* at = lea ? static_cast<const unsigned char*>(lea->code) : nullptr;
  int32_t field = 0;
  if (at && at[0] == 0x48 && at[1] == 0x8D && at[2] == 0x93) std::memcpy(&field, at + 3, sizeof field);
  if (field <= 0 || field > 0x10000) {  // pm:not-game-data: a sanity cap on a field's size, not an address
    PM_LOG("steering: the crowd agent's position field cannot be read at the map's entry; steering unavailable");
    return false;
  }
  g_posField = field;
  // Take the detour back out of the open group when it cannot be switched on, so no later enable_all
  // (another mod's start) switches on a half-installed steering hook.
  const size_t mark = hooks::mark();
  void* original = nullptr;
  if (!hooks::create(fn->code, reinterpret_cast<void*>(&detour), &original, "steer direction")) {
    hooks::rollback_to(mark);
    return false;
  }
  g_original = reinterpret_cast<dir_fn>(original);
  g_hooked = fn->code;
  if (!hooks::enable_all()) {
    hooks::rollback_to(mark);
    g_original = nullptr;
    g_hooked = nullptr;
    PM_LOG("steering: the detour could not be switched on; steering unavailable until the mods start again");
    return false;
  }
  PM_LOG("steering: installed, detour at %p", fn->code);
  return true;
}

// The CrowdAgent the crowd steers for the managed NavMeshAgent `agent`, or null: for a destroyed object, one of another
// class (whose native object the engine's function must never be given), an agent the crowd holds no entry for, and
// when an entry it reads did not resolve: the detour in place does not prove them.
void* crowd_agent_of(void* agent) {
  const PmGameEntry* cachedPtr = game_entry(pm::map::UnityObject_m_CachedPtr.key);
  const PmGameEntry* internalAgent = game_entry(pm::map::UnityPlayer_GetInternalAgent.key);
  if (!cachedPtr || !internalAgent || !internalAgent->code) return nullptr;
  if (!pm::api::alive(agent) || !phasmo::NavMeshAgent::type.is(agent)) return nullptr;
  void* native = nullptr;
  std::memcpy(&native, static_cast<const char*>(agent) + cachedPtr->offset, sizeof native);
  if (!native) return nullptr;
  return reinterpret_cast<void* (*)(void*)>(internalAgent->code)(native);
}

}  // namespace

std::string missing() {
  std::string out;
  for (const pm::sdk::EntryDesc* d : pm::map::kSteeringEntries) {
    const PmGameEntry* e = game_entry(d->key);
    if (!pm::map::steering_entry_usable(*d, e != nullptr, e && e->code))
      out += (out.empty() ? "" : ", ") + std::string(d->key);
  }
  return out;
}

bool steer(void* agent, float dx, float dz) {
  if (!in_place()) {
    if (g_refused) return false;
    g_refused = !install();
    if (g_refused) return false;
  }
  void* crowd = agent ? crowd_agent_of(agent) : nullptr;
  if (!crowd) return true;
  const float m2 = dx * dx + dz * dz;
  if (!std::isfinite(m2) || m2 > 1.0001f) {
    expire();
    return true;
  }
  publish(static_cast<char*>(crowd) + g_posField, dx, dz);
  return true;
}

void expire() { publish(nullptr, 0.f, 0.f); }

void reset() { g_refused = false; }

}  // namespace pm::steering
