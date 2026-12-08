#pragma once

// Native sites in UnityPlayer.dll, the engine's own code. It has no metadata and exports only
// UnityMain, so each site is found by a byte pattern unique in its .text section: the last resort,
// and the only one there. The patterns span the instructions each site's users rely on, so a build
// that changes them leaves the entry unresolved rather than found somewhere wrong. Only the host uses them, and
// the host contract's game_entry never gives one to a mod: its steering (host/steering.cpp) detours one
// function and reads the field offset another names (kSteeringEntries below). A mod asks for the effect,
// phasmo::NavMeshAgent::steer (UnityWorld.h), and requires none of them. They are the map's most fragile, and the
// offline check reports them as native.

#include "UnityObject.h"
#include "UnityWorld.h"
#include "entry.h"

namespace pm::map {

// The crowd steering loop's one use of the steer-direction function, from the test of the agent's path
// corner count through the call: `cmp dword [rbx+disp32],0` / `je` / `lea r8,[rbx+disp32]` (the corner
// list) / `lea rdx,[rbx+disp32]` (the agent's position) / `lea rcx,[rsp+disp8]` (where the answer goes)
// / `call rel32`, then the first read of the answer, a `movss xmm,[rsp+disp8]`. The displacements, the je's length,
// the rel32 and the read's register and slot are wildcards, so a build that moves the
// CrowdAgent fields, the code the je skips or the function still matches; the opcodes and the register roles
// (rbx the agent, rdx the position, r8 the target, rcx the answer) are fixed, so a match still means this
// call with these arguments. Decompiled from the crowd update, 2026-11-15; on build 26953584 (Unity 6) the
// je skips further and an agent with no corners but a target of its own reaches the same call with r8 set
// to that target, so both paths pass the agent's position in rdx (decompiled 2026-12-08).
inline constexpr char kSteerCallSite[] =
    "83 BB ?? ?? ?? ?? 00 74 ?? 4C 8D 83 ?? ?? ?? ?? 48 8D 93 ?? ?? ?? ?? 48 8D 4C 24 ?? E8 ?? ?? ?? ?? F3 0F 10";

/// The crowd's steer-direction function: `float* dir(float* out, const float* pos, const float* target)`
/// with out = (target - pos) normalised, a pure geometric helper of no side effects. The crowd steering
/// loop calls it once per steered agent with pos the agent's position; the off-mesh-link phase calls it
/// three more times with other pointers. It is a dozen bytes of vector subtraction any engine routine
/// may hold, so it is found through its call site above, not a pattern at its head: the entry is the
/// function the pinned call jumps to (pm::sdk::kCallTarget; sdk/internals/mapping.md explains the rule).
/// The host detours it (host/steering.cpp): it calls the original, then replaces the answer for one agent
/// only. Decompiled: the steering loop reads the answer only to scale it by the desired speed and blend
/// in the separation of nearby agents, so what the host replaces is exactly the direction those use.
inline constexpr pm::sdk::EntryDesc UnityPlayer_SteerDirectionCall{
    .key = "UnityPlayer.SteerDirectionCall", .kind = pm::sdk::Kind::NativeSite,
    .confidence = pm::sdk::Confidence::Decompiled, .flags = pm::sdk::kCallTarget, .assembly = "UnityPlayer",
    .pattern = kSteerCallSite, .within = ".text", .patternOffset = 28};

/// The steering loop's read of the CrowdAgent's position for that call: the `lea rdx,[rbx+disp32]` inside
/// the matched bytes above (its patternOffset). The entry's address is that instruction's; its disp32 is
/// the position field's offset within the CrowdAgent. The host's steering reads the offset from there at
/// install and never keeps it as a constant, so a build that moves the field moves the entry with it.
inline constexpr pm::sdk::EntryDesc UnityPlayer_SteerPositionField{
    .key = "UnityPlayer.SteerPositionField", .kind = pm::sdk::Kind::NativeSite,
    .confidence = pm::sdk::Confidence::Decompiled, .assembly = "UnityPlayer", .pattern = kSteerCallSite,
    .within = ".text", .patternOffset = 16};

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

/// What the host's steering needs, its own required list (no mod names these): the function it detours,
/// the field that gives that function the agent's position, the function that gives a native agent's
/// CrowdAgent, the field that gives a managed agent's native one, and the type every agent it is given
/// must be. The host logs the unresolved ones at startup, and the offline check prints them on its
/// "HOST steering" line.
inline constexpr const pm::sdk::EntryDesc* kSteeringEntries[] = {&UnityPlayer_SteerDirectionCall,
                                                                 &UnityPlayer_SteerPositionField,
                                                                 &UnityPlayer_GetInternalAgent,
                                                                 &UnityObject_m_CachedPtr, &NavMeshAgent};

/// Whether a steering entry can be used, the one judgement the host (host/steering.cpp) and the offline check's "HOST
/// steering" line make: it resolved and, for a native site, it has an address.
constexpr bool steering_entry_usable(const pm::sdk::EntryDesc& d, bool resolved, bool hasAddress) {
  return resolved && (d.kind != pm::sdk::Kind::NativeSite || hasAddress);
}

}  // namespace pm::map
