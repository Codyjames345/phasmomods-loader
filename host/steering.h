#pragma once

// Steering an agent's direction inside Unity's crowd simulation, the host contract's steer_agent. The host owns the
// native side: its detour of the crowd's steer-direction function (the map's UnityPlayer.SteerDirectionCall, and
// UnityPlayer.SteerPositionField for the CrowdAgent position that function is given), and the managed agent's way to
// its CrowdAgent. It reads those entries itself (pm::map::kSteeringEntries), which a mod never names or requires, so
// how the host steers can change without a mod rebuild. The detour is one of hooks.h's hooks, so it is removed as they
// are: at shutdown and with the group that made it, as at the mods' restart. Main thread, outside the crowd update:
// the host's LateUpdate, or a mod's start or tick in it. The detour itself runs on Unity's job-worker threads, which
// read the frame's ask through a seqlock (host/steering.cpp); publishing and ending it stay on the main thread.

#include <string>

#include "UnityPlayer.h"

namespace pm::steering {

// Steers `agent` until the next expire, putting the detour in place first when it is not.
//  - `agent` is a managed NavMeshAgent. Null, destroyed or of another class: nothing changes.
//  - (dx, dz) replaces its CrowdAgent's direction, |d| <= 1.
//  - A direction that is not one (longer than 1, not finite) ends this frame's steering of any agent, until a valid
//    ask after it.
// Returns whether the host can steer: false (logged) when an entry did not resolve, the position field's offset
// cannot be read from the game's bytes, or the detour was refused, and nothing is written then. After a refusal it
// tries the detour no more until reset(), so asking every frame never stops every thread every frame.
bool steer(void* agent, float dx, float dz);

// Ends what was asked, so the detour passes straight on. The host calls it before the mods' ticks, so an agent stays
// steered only while a mod keeps asking. It also calls it when the mods stop. The crowd update of the frame ahead runs
// after those ticks.
void expire();

// Forgets a refused detour, so the next ask tries it once more. The host calls it as the mods start afresh.
void reset();

// The steering entries (pm::map::kSteeringEntries) that did not resolve, separated by ", "; empty when none. The host
// logs it at startup.
std::string missing();

}  // namespace pm::steering
