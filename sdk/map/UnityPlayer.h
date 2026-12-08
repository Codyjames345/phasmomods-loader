#pragma once

// Native sites in UnityPlayer.dll, the engine's own code. It has no metadata and exports only
// UnityMain, so each site is found by a byte pattern unique in its .text section: the last resort,
// and the only one there. The patterns span the instructions each site's users rely on, so a build
// that changes them leaves the entry unresolved rather than found somewhere wrong. Only the host uses them, and
// the host contract's game_entry never gives one to a mod: its steering (host/steering.cpp, host/steer_stub.asm)
// patches one and calls the other (kSteeringEntries below). A mod asks for the effect,
// phasmo::NavMeshAgent::steer (UnityWorld.h), and requires none of them. They are the map's most fragile, and the
// offline check reports them as native.

#include "UnityObject.h"
#include "UnityWorld.h"
#include "entry.h"

namespace pm::map {

/// The crowd update's read of a CrowdAgent's desired speed into XMM0, an 8-byte instruction, where steering
/// replaces the agent's direction: RBX is the CrowdAgent, two slots of the stack frame hold its normalised
/// direction's X and Y and XMM15 its Z, and the next instructions load X and Y and scale all three by the speed.
/// The pattern covers those loads and uses through the three multiplies. Build 26953584 (Unity 6) moved the
/// direction: build 25811160 held X and Y in XMM14 and XMM15 and Z in a frame slot. Decompiled from the
/// disassembly: the crowd update stores the direction its path gives in those places just before, and zeroes
/// them for an agent with no path. Live on build 25811160, 2026-10-17; build 26953584 waits on a live check.
inline constexpr pm::sdk::EntryDesc UnityPlayer_SteerSite{
    .key = "UnityPlayer.SteerSite", .kind = pm::sdk::Kind::NativeSite, .confidence = pm::sdk::Confidence::Decompiled,
    .assembly = "UnityPlayer",
    .pattern = "F3 0F 10 83 90 02 00 00 45 0F 28 D3 F3 0F 10 5C 24 28 41 0F 28 EC F3 0F 10 64 24 2C 45 0F 28 F4 "
               "F3 44 0F 10 8B 48 01 00 00 4C 8B FD F3 44 0F 59 0D ?? ?? ?? ?? 4C 63 B3 E0 01 00 00 F3 44 0F 59 "
               "F8 F3 0F 59 D8 F3 0F 59 E0",
    .within = ".text"};

/// NavMeshAgent::GetInternalAgent: from a native NavMeshAgent (a managed one's Object.m_CachedPtr), the
/// CrowdAgent the crowd steers, or null. It reads the agent's handle and returns the entry that handle names
/// in the crowd's agent array, or null when the handle is stale (its generation no longer matches the
/// entry's). A look-alike reads the same handle but returns another table's entry, so the pattern runs
/// through the array's stride and the add that ends it. It begins a function. Decompiled for build 26953584,
/// which added the generation check and moved the handle; live on build 25811160, 2026-10-17.
inline constexpr pm::sdk::EntryDesc UnityPlayer_GetInternalAgent{
    .key = "UnityPlayer.NavMeshAgent.GetInternalAgent", .kind = pm::sdk::Kind::NativeSite,
    .confidence = pm::sdk::Confidence::Decompiled, .assembly = "UnityPlayer",
    .pattern = "48 8B 05 ?? ?? ?? ?? 4C 8B 51 50 4D 8B C2 49 C1 E8 04 4C 8B 88 90 00 00 00 41 8B C2 24 0F 3C 01 "
               "74 03 33 C0 C3 45 3B 81 80 00 00 00 73 F4 49 8B 89 A0 00 00 00 41 8B C0 48 69 D0 C0 02 00 00 49 "
               "C1 EA 24 41 0F B7 C2 3B 84 0A BC 02 00 00 75 D2 41 8B C0 48 69 C0 C0 02 00 00 48 03 C1",
    .within = ".text"};

/// What the host's steering needs, its own required list (no mod names these): the site it patches, the function
/// that gives a native agent's CrowdAgent, the field that gives a managed agent's native one, and the type every
/// agent it is given must be. The host logs the unresolved ones at startup, and the offline check prints them on its
/// "HOST steering" line.
inline constexpr const pm::sdk::EntryDesc* kSteeringEntries[] = {&UnityPlayer_SteerSite, &UnityPlayer_GetInternalAgent,
                                                                  &UnityObject_m_CachedPtr, &NavMeshAgent};

/// Whether a steering entry can be used, the one judgement the host (host/steering.cpp) and the offline check's "HOST
/// steering" line make: it resolved and, for a native site, it has an address.
constexpr bool steering_entry_usable(const pm::sdk::EntryDesc& d, bool resolved, bool hasAddress) {
  return resolved && (d.kind != pm::sdk::Kind::NativeSite || hasAddress);
}

}  // namespace pm::map
