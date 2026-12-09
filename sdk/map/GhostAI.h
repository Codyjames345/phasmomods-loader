#pragma once

// GhostAI: the ghost's brain, one per contract. It holds the ghost's state machine, its NavMeshAgent
// and the hunt flags. The type and its real-named methods are found by name; nearly every field and
// the state enum are obfuscated, so they are found by shape and, where shape is not enough, by what
// GhostAI.Hunting does to them. Notes read from decompiled code are from build 25811160.

#include <bit>
#include <cstdint>

#include "entry.h"
#include "game_api.h"
#include "Animator.h"
#include "Door.h"
#include "Equipment.h"
#include "GhostInfo.h"
#include "LightSwitch.h"
#include "Photon.h"
#include "Props.h"
#include "Sensor.h"
#include "Transform.h"
#include "UnityObject.h"
#include "UnityWorld.h"

namespace pm::map {

inline constexpr const char* GhostAI_ChangeState_params[] = {"@GhostState", "PhotonObjectInteract", "bool"};
inline constexpr const char* GhostAI_Hunting_params[] = {"bool", "int", "PhotonMessageInfo"};
inline constexpr const char* GhostAI_LookAtPlayer_params[] = {"Player"};
inline constexpr const char* GhostAI_TemporarilyStopWander_params[] = {"float"};
inline constexpr const char* GhostAI_Init_params[] = {"@GhostTraits"};
inline constexpr const char* GhostState_values[] = {"idle", "wander", "hunting"};
// Hunting stores five bools through rdi, a copy of this, four of them from registers. Of those four,
// ChangeState reads only isHunting, through rsi, its own copy of this, before it starts a state's
// object. Awake clears isHunting too, through rbx (a copy of this it restores in its epilogue), but it
// clears postHuntCooldown and other bools with it, so an Awake fact would not single isHunting out.
// Should ChangeState come to read another of the four, the entry fails closed (Ambiguous).
inline constexpr pm::sdk::Fact GhostAI_isHunting_facts[] = {
    {.is = pm::sdk::Fact::Is::Stores, .method = "GhostAI.Hunting"},
    {.is = pm::sdk::Fact::Is::StoresConst, .method = "GhostAI.Hunting", .value = 1, .negate = true},
    {.is = pm::sdk::Fact::Is::Loads, .method = "GhostAI.ChangeState"}};
inline constexpr pm::sdk::Fact GhostAI_postHuntCooldown_facts[] = {
    {.is = pm::sdk::Fact::Is::StoresConst, .method = "GhostAI.Hunting", .value = 1}};

/// The ghost's AI component (Assembly-CSharp, global namespace), a MonoBehaviourPun. Decompiled.
inline constexpr pm::sdk::EntryDesc GhostAI{.key = "GhostAI", .confidence = pm::sdk::Confidence::Decompiled,
                                            .name = "GhostAI", .assembly = "Assembly-CSharp", .ns = "",
                                            .base = &MonoBehaviourPun};

/// The ghost's state, an enum nested in GhostAI (name obfuscated, value names real): idle, wander,
/// hunting, favouriteRoom and 20 more. ChangeState switches on it to build the state's object. Decompiled.
inline constexpr pm::sdk::EntryDesc GhostState{.key = "GhostState", .confidence = pm::sdk::Confidence::Decompiled,
                                               .owner = "GhostAI", .values = GhostState_values};

/// The ghost stands still. Inferred: from the value's name.
inline constexpr pm::sdk::EntryDesc GhostState_idle{.key = "GhostState.idle", .kind = pm::sdk::Kind::EnumValue,
                                                    .owner = "GhostState", .name = "idle"};

/// The ghost wanders: ChangeState gives this state the ghost's NavMeshAgent. Decompiled.
inline constexpr pm::sdk::EntryDesc GhostState_wander{.key = "GhostState.wander", .kind = pm::sdk::Kind::EnumValue,
                                                      .confidence = pm::sdk::Confidence::Decompiled,
                                                      .owner = "GhostState", .name = "wander"};

/// The ghost hunts. ChangeState stores it (idle instead while a flag of LevelValues is set), then
/// starts its state object only when isHunting is clear or its third argument forces it. Decompiled.
inline constexpr pm::sdk::EntryDesc GhostState_hunting{.key = "GhostState.hunting", .kind = pm::sdk::Kind::EnumValue,
                                                       .confidence = pm::sdk::Confidence::Decompiled,
                                                       .owner = "GhostState", .name = "hunting"};

/// A state GhostActivity sets through ChangeState with an object to act on: its choice among the
/// targets its sensor detects (one call in it) and one branch of its interaction with an object.
/// ChangeState stores it but starts no state object for it: its switch has no case for the value, so
/// it falls to the default, which logs it as an error. What the game shows for it was not traced.
/// Decompiled.
inline constexpr pm::sdk::EntryDesc GhostState_appear{.key = "GhostState.appear", .kind = pm::sdk::Kind::EnumValue,
                                                      .confidence = pm::sdk::Confidence::Decompiled,
                                                      .owner = "GhostState", .name = "appear"};

/// The ghost's events. ChangeState stores it and runs GhostAI's private event pick, always passing -1
/// for the event. Unless forced, some ghost types may go back to idle instead (one by the players'
/// average insanity); otherwise it starts one of five event state objects, chosen by chance, the
/// ghost's type and whether its audio plays: event 0 while an AudioSource plays, a fixed array for
/// the Kormos (28), event 1 perhaps forced for the Banshee (4), and events 1, 3 and 4 remapped for
/// the Shade (8) and the Oni (11). Decompiled.
inline constexpr pm::sdk::EntryDesc GhostState_randomEvent{.key = "GhostState.randomEvent",
                                                           .kind = pm::sdk::Kind::EnumValue,
                                                           .confidence = pm::sdk::Confidence::Decompiled,
                                                           .owner = "GhostState", .name = "randomEvent"};

/// The ghost's current state. ChangeState stores its first argument here. Decompiled.
inline constexpr pm::sdk::EntryDesc GhostAI_state{.key = "GhostAI.state", .kind = pm::sdk::Kind::Field,
                                                  .confidence = pm::sdk::Confidence::Decompiled, .owner = "GhostAI",
                                                  .type = "@GhostState"};

/// The interface of the ghost's state objects, GhostWanderState and the others (Assembly-CSharp, global namespace, name
/// obfuscated): the one interface the wander declares. Decompiled.
inline constexpr pm::sdk::EntryDesc IGhostState{.key = "IGhostState", .confidence = pm::sdk::Confidence::Decompiled,
                                                .assembly = "Assembly-CSharp", .ns = "",
                                                .within = "GhostWanderState"};

inline constexpr const char* GhostStateMachine_fieldTypes[] = {"@IGhostState"};

/// The ghost's state machine (Assembly-CSharp, global namespace, name obfuscated), one per GhostAI: the class whose one
/// field is a state object. Changing state runs the old state's exit, stores the new state and runs its enter;
/// GhostAI.ChangeState does it for the states with an object. Decompiled.
inline constexpr pm::sdk::EntryDesc GhostStateMachine{.key = "GhostStateMachine",
                                                      .confidence = pm::sdk::Confidence::Decompiled,
                                                      .flags = pm::sdk::kExactFields,
                                                      .assembly = "Assembly-CSharp", .ns = "",
                                                      .fieldTypes = GhostStateMachine_fieldTypes};

/// The state object the machine runs now: its one field. Null before its first state. Decompiled.
inline constexpr pm::sdk::EntryDesc GhostStateMachine_current{.key = "GhostStateMachine.current",
                                                              .kind = pm::sdk::Kind::Field,
                                                              .confidence = pm::sdk::Confidence::Decompiled,
                                                              .owner = "GhostStateMachine",
                                                              .type = "@IGhostState"};

/// The ghost's state machine: GhostAI's one field of that type. Decompiled.
inline constexpr pm::sdk::EntryDesc GhostAI_stateMachine{.key = "GhostAI.stateMachine", .kind = pm::sdk::Kind::Field,
                                                         .confidence = pm::sdk::Confidence::Decompiled,
                                                         .owner = "GhostAI",
                                                         .type = "@GhostStateMachine"};

/// The NavMeshAgent the ghost moves with. Awake sets its speed to the base hunt speed. Decompiled.
inline constexpr pm::sdk::EntryDesc GhostAI_agent{.key = "GhostAI.agent", .kind = pm::sdk::Kind::Field,
                                                  .confidence = pm::sdk::Confidence::Decompiled, .owner = "GhostAI",
                                                  .type = "NavMeshAgent"};

/// The ghost's GhostInfo: the class's one field of that type. Decompiled.
inline constexpr pm::sdk::EntryDesc GhostAI_info{.key = "GhostAI.info", .kind = pm::sdk::Kind::Field,
                                                 .confidence = pm::sdk::Confidence::Decompiled, .owner = "GhostAI",
                                                 .type = "@GhostInfo"};

/// Sets the ghost up on every client from the host's traits: GhostController.CreateGhost (an RPC)
/// calls it with its own traits, and it copies them whole into the GhostInfo's, switches the ghost's
/// own GameObject and behaviour back on (GameObject.SetActive and Behaviour.set_enabled, both true,
/// which shows the ghost's object but writes no renderer), and runs StartGhost, which on the master
/// calls GhostInfo.SyncValues. It has an alias (see sdk/systems/ghost-ai.md). Decompiled.
inline constexpr pm::sdk::EntryDesc GhostAI_Init{.key = "GhostAI.Init", .kind = pm::sdk::Kind::Method,
                                                 .confidence = pm::sdk::Confidence::Decompiled, .owner = "GhostAI",
                                                 .name = "Init", .params = GhostAI_Init_params};

/// Unity's Awake: clears isHunting and postHuntCooldown, sets the agent's speed to 1.7 and keeps
/// that speed as the ghost's base hunt speed. Decompiled.
inline constexpr pm::sdk::EntryDesc GhostAI_Awake{.key = "GhostAI.Awake", .kind = pm::sdk::Kind::Method,
                                                  .confidence = pm::sdk::Confidence::Decompiled, .owner = "GhostAI",
                                                  .name = "Awake"};

/// Unity's Update, every frame. On the master it runs the ghost's state machine (unless a flag of Network,
/// not traced, is set) and once a second records where the ghost stands while its agent moves; while
/// isHunting is set it also makes the model blink on a timer: when that timer runs out it makes the model flash
/// (GhostAI.FlashAppear's body, which the compiler put inside Update on build 27202339) and re-arms the timer from
/// one of the ghost's three blink interval arrays, the array chosen by the ghost's type. Outside a hunt it does nothing else to the agent
/// (sdk/systems/ghost-ai.md, "Moving the ghost outside a hunt"). Decompiled.
inline constexpr pm::sdk::EntryDesc GhostAI_Update{.key = "GhostAI.Update", .kind = pm::sdk::Kind::Method,
                                                   .confidence = pm::sdk::Confidence::Decompiled, .owner = "GhostAI",
                                                   .name = "Update"};

// Awake stores four floats of the ghost: three are the constant 1, this one the agent's speed it has
// just set (NavMeshAgent.get_speed after set_speed(1.7)).
inline constexpr pm::sdk::Fact GhostAI_baseSpeed_facts[] = {
    {.is = pm::sdk::Fact::Is::Stores, .method = "GhostAI.Awake"},
    {.is = pm::sdk::Fact::Is::StoresConst, .method = "GhostAI.Awake", .value = std::bit_cast<int32_t>(1.0f),
     .negate = true}};

/// The ghost's base hunt speed in metres a second: Awake sets the agent's speed to 1.7 and keeps it
/// here. The hunt's RefreshBase gives the hunt this base for every type but the Moroi and the Deogen.
/// Decompiled.
inline constexpr pm::sdk::EntryDesc GhostAI_baseSpeed{.key = "GhostAI.baseSpeed", .kind = pm::sdk::Kind::Field,
                                                      .confidence = pm::sdk::Confidence::Decompiled,
                                                      .owner = "GhostAI", .type = "float",
                                                      .facts = GhostAI_baseSpeed_facts};

// Awake stores the constant 1 in three floats of the ghost, the three after baseSpeed. Told apart by their order: the
// first, the last, and the one that is neither.
inline constexpr pm::sdk::Fact GhostAI_huntSpeedFactor_facts[] = {
    {.is = pm::sdk::Fact::Is::StoresConst, .method = "GhostAI.Awake", .value = std::bit_cast<int32_t>(1.0f)}};
inline constexpr pm::sdk::Fact GhostAI_huntSpeedFactor2_facts[] = {
    {.is = pm::sdk::Fact::Is::StoresConst, .method = "GhostAI.Awake", .value = std::bit_cast<int32_t>(1.0f)},
    {.is = pm::sdk::Fact::Is::IsNot, .method = "GhostAI.huntSpeedFactor1"},
    {.is = pm::sdk::Fact::Is::IsNot, .method = "GhostAI.huntSpeedFactor3"}};

/// The first of three factors the hunt's speed is multiplied by (GhostHuntState.UpdateSpeed, for every ghost type):
/// Awake sets each to 1, and nothing else in this build writes them (a scan of the game's code for stores to them,
/// 2026-11-13), so they stay 1 for the whole contract unless a mod changes them. Decompiled.
inline constexpr pm::sdk::EntryDesc GhostAI_huntSpeedFactor1{
    .key = "GhostAI.huntSpeedFactor1", .kind = pm::sdk::Kind::Field, .confidence = pm::sdk::Confidence::Decompiled,
    .flags = pm::sdk::kFirstOfShape, .owner = "GhostAI", .type = "float", .facts = GhostAI_huntSpeedFactor_facts};

/// The second of the three hunt speed factors (GhostAI.huntSpeedFactor1 says what they do). Decompiled.
inline constexpr pm::sdk::EntryDesc GhostAI_huntSpeedFactor2{
    .key = "GhostAI.huntSpeedFactor2", .kind = pm::sdk::Kind::Field, .confidence = pm::sdk::Confidence::Decompiled,
    .owner = "GhostAI", .type = "float", .facts = GhostAI_huntSpeedFactor2_facts};

/// The third of the three hunt speed factors (GhostAI.huntSpeedFactor1 says what they do). Decompiled.
inline constexpr pm::sdk::EntryDesc GhostAI_huntSpeedFactor3{
    .key = "GhostAI.huntSpeedFactor3", .kind = pm::sdk::Kind::Field, .confidence = pm::sdk::Confidence::Decompiled,
    .flags = pm::sdk::kLastOfShape, .owner = "GhostAI", .type = "float", .facts = GhostAI_huntSpeedFactor_facts};

/// A Photon RPC that starts (true) or ends (false) a hunt on this client. It stores its first
/// argument to isHunting, and when that is true sets postHuntCooldown to 1. Its end stops the hunt's
/// sound, and while the ghost was shown it clears that flag and hides the model through
/// GhostModel.SetVisibility(false), then stops its particles; its start plays the hunt sound and
/// counts the hunt in LevelStats. Decompiled (both paths' bodies, build 25811160).
inline constexpr pm::sdk::EntryDesc GhostAI_Hunting{.key = "GhostAI.Hunting", .kind = pm::sdk::Kind::Method,
                                                    .confidence = pm::sdk::Confidence::Decompiled, .owner = "GhostAI",
                                                    .name = "Hunting", .params = GhostAI_Hunting_params};

/// Changes the ghost's state: it stores the state and starts that state's object, but only while a
/// flag of the ghost's PhotonView is set; otherwise it logs an error. Decompiled.
inline constexpr pm::sdk::EntryDesc GhostAI_ChangeState{.key = "GhostAI.ChangeState", .kind = pm::sdk::Kind::Method,
                                                        .confidence = pm::sdk::Confidence::Decompiled,
                                                        .owner = "GhostAI", .name = "ChangeState",
                                                        .params = GhostAI_ChangeState_params};

/// Ends an appearance: when the ghost's shown flag is set (the one Hunting clears as it hides the
/// model), it sends an RPC with two arguments to every client, which GhostAI.MakeGhostAppear answers
/// with its hide path; otherwise it does nothing. Decompiled (the body, build 25811160).
inline constexpr pm::sdk::EntryDesc GhostAI_UnAppear{.key = "GhostAI.UnAppear", .kind = pm::sdk::Kind::Method,
                                                     .confidence = pm::sdk::Confidence::Decompiled, .owner = "GhostAI",
                                                     .name = "UnAppear"};

/// Turns the ghost's transform to face the player's position, on this client only. Decompiled.
inline constexpr pm::sdk::EntryDesc GhostAI_LookAtPlayer{.key = "GhostAI.LookAtPlayer", .kind = pm::sdk::Kind::Method,
                                                         .confidence = pm::sdk::Confidence::Decompiled,
                                                         .owner = "GhostAI", .name = "LookAtPlayer",
                                                         .params = GhostAI_LookAtPlayer_params};

/// Stops the ghost wandering for the given seconds: restarts the coroutine that times it. Tarot's
/// Hermit card and a smudged Yurei use it. Decompiled.
inline constexpr pm::sdk::EntryDesc GhostAI_TemporarilyStopWander{
    .key = "GhostAI.TemporarilyStopWander", .kind = pm::sdk::Kind::Method,
    .confidence = pm::sdk::Confidence::Decompiled, .owner = "GhostAI", .name = "TemporarilyStopWander",
    .params = GhostAI_TemporarilyStopWander_params};

/// The Banshee's new target: on the master, for a ghost whose behaviour type is the Banshee's (4), it
/// chooses a living player other than the one given and sets the ghost's target to them through an
/// RPC. The hunt's kill calls it with each victim (sdk/systems/ghost-ai.md, "The Banshee's one
/// target"). Decompiled.
inline constexpr pm::sdk::EntryDesc GhostAI_SetNewBansheeTarget{
    .key = "GhostAI.SetNewBansheeTarget", .kind = pm::sdk::Kind::Method,
    .confidence = pm::sdk::Confidence::Decompiled, .owner = "GhostAI", .name = "SetNewBansheeTarget",
    .params = GhostAI_LookAtPlayer_params};

// AttemptGhostTypeStateChange flips one GhostAI bool, through LevelController.currentGhost, for the
// Obambo; it stores no other.
inline constexpr pm::sdk::Fact GhostAI_obamboAggressive_facts[] = {
    {.is = pm::sdk::Fact::Is::Stores, .method = "GhostController.AttemptGhostTypeStateChange"}};

/// The Obambo's mood, aggressive when set: GhostController.AttemptGhostTypeStateChange flips it at each
/// of the Obambo's switches. Decompiled.
inline constexpr pm::sdk::EntryDesc GhostAI_obamboAggressive{
    .key = "GhostAI.obamboAggressive", .kind = pm::sdk::Kind::Field, .confidence = pm::sdk::Confidence::Decompiled,
    .owner = "GhostAI", .type = "bool", .facts = GhostAI_obamboAggressive_facts,
    .access = pm::sdk::Visibility::Public};

/// The ghost's hearing: GhostAI's one GhostHearing field. Inferred: from the class dump.
inline constexpr pm::sdk::EntryDesc GhostAI_hearing{.key = "GhostAI.hearing", .kind = pm::sdk::Kind::Field,
                                                    .owner = "GhostAI", .type = "@GhostHearing"};

/// The parts of players its sight keeps, nearest first, a List<PlayerLOSTarget>: GhostAI's one list of
/// them, which DayanPlayerChecks fills by distance and reads the first of. Decompiled.
inline constexpr pm::sdk::EntryDesc GhostAI_sightTargets{.key = "GhostAI.sightTargets", .kind = pm::sdk::Kind::Field,
                                                         .confidence = pm::sdk::Confidence::Decompiled,
                                                         .owner = "GhostAI",
                                                         .type = "List<PlayerLOSTarget>"};

inline constexpr const char* GhostAI_EventPick_params[] = {"bool", "int"};
// Of GhostAI's void(bool, int) methods only the event pick is called by ChangeState (its look-alikes by
// ChangeState's two look-alikes).
inline constexpr pm::sdk::Fact GhostAI_EventPick_facts[] = {
    {.is = pm::sdk::Fact::Is::CalledBy, .method = "GhostAI.ChangeState"}};

/// GhostAI's private event pick, which ChangeState runs for GhostState.randomEvent: by chance, the
/// ghost's type and its audio it starts one of five event states; for the Thaye it reads the age step
/// from GhostController.instance. Decompiled.
inline constexpr pm::sdk::EntryDesc GhostAI_EventPick{.key = "GhostAI.EventPick", .kind = pm::sdk::Kind::Method,
                                                      .confidence = pm::sdk::Confidence::Decompiled,
                                                      .owner = "GhostAI", .type = "void",
                                                      .params = GhostAI_EventPick_params,
                                                      .facts = GhostAI_EventPick_facts};

// Of GhostAI's three public Transforms the hunt's voice test reads only this one, through the hunt's
// ghost.
inline constexpr pm::sdk::Fact GhostAI_head_facts[] = {{.is = pm::sdk::Fact::Is::Loads, .method = "GhostHuntState.Hears"}};

/// Where the ghost hears from: the Transform the hunt's voice test measures a talking player's distance
/// from. Decompiled.
inline constexpr pm::sdk::EntryDesc GhostAI_head{.key = "GhostAI.head", .kind = pm::sdk::Kind::Field,
                                                 .confidence = pm::sdk::Confidence::Decompiled, .owner = "GhostAI",
                                                 .type = "Transform", .facts = GhostAI_head_facts};

// GhostAI's two Player fields; SetNewBansheeTarget reads this one through this.
inline constexpr pm::sdk::Fact GhostAI_bansheeTarget_facts[] = {
    {.is = pm::sdk::Fact::Is::Loads, .method = "GhostAI.SetNewBansheeTarget"}};

/// The player the ghost is set on, a Banshee's target (sdk/systems/ghost-ai.md, "The Banshee's one
/// target"), or null: SetNewBansheeTarget sets it through an RPC, the idle state's hunt insanity measures
/// this player's insanity instead of the team's, and the hunt keeps to them. Decompiled.
inline constexpr pm::sdk::EntryDesc GhostAI_bansheeTarget{.key = "GhostAI.bansheeTarget", .kind = pm::sdk::Kind::Field,
                                                          .confidence = pm::sdk::Confidence::Decompiled,
                                                          .owner = "GhostAI", .type = "Player",
                                                          .facts = GhostAI_bansheeTarget_facts};

// Of GhostAI's bools Awake stores the constant 1 in this one only (a 16-bit store that also clears the
// bool beside it, keyed by its start).
inline constexpr pm::sdk::Fact GhostAI_canWander_facts[] = {
    {.is = pm::sdk::Fact::Is::StoresConst, .method = "GhostAI.Awake", .value = 1}};

/// Whether the ghost may wander: Awake sets it, and the coroutine TemporarilyStopWander starts clears it
/// for its time; the wander's enter sends a ghost without it to its favourite room. Decompiled.
inline constexpr pm::sdk::EntryDesc GhostAI_canWander{.key = "GhostAI.canWander", .kind = pm::sdk::Kind::Field,
                                                      .confidence = pm::sdk::Confidence::Decompiled, .owner = "GhostAI",
                                                      .type = "bool",
                                                      .facts = GhostAI_canWander_facts};

// UpdateSpeed reads this bool of the hunt's ghost, the Obambo's mood, and at the same offset as the cooldown
// its own searchCloset.
inline constexpr pm::sdk::Fact GhostAI_speedFlag_facts[] = {
    {.is = pm::sdk::Fact::Is::Loads, .method = "GhostHuntState.UpdateSpeed"},
    {.is = pm::sdk::Fact::Is::IsNot, .method = "GhostAI.postHuntCooldown"},
    {.is = pm::sdk::Fact::Is::IsNot, .method = "GhostAI.obamboAggressive"}};

/// Whether the ghost acts as under a Blood Moon whatever the weather: the Winter's Jest event's RPC that
/// makes Krampus stronger (WintersJestManager.RPC_MakeKrampusStronger) sets it on the contract's ghost.
/// GhostHuntState.UpdateSpeed and GhostActivity.GhostAbility take their Blood Moon branch when it is set or
/// the difficulty's actual weather is the Blood Moon (Difficulty.actualWeather, WeatherValueType.BloodMoon):
/// the hunt's speed multiplier and the ability's second roll. Nothing the suite reads; it is mapped so that
/// the entries beside it can be told from it. The key keeps its first name. Decompiled.
inline constexpr pm::sdk::EntryDesc GhostAI_speedFlag{.key = "GhostAI.speedFlag", .kind = pm::sdk::Kind::Field,
                                                      .confidence = pm::sdk::Confidence::Decompiled, .owner = "GhostAI",
                                                      .type = "bool",
                                                      .facts = GhostAI_speedFlag_facts};

// GhostAbility reads two bools of the ghost, this one and speedFlag.
inline constexpr pm::sdk::Fact GhostAI_stayHome_facts[] = {
    {.is = pm::sdk::Fact::Is::Loads, .method = "GhostActivity.GhostAbility"},
    {.is = pm::sdk::Fact::Is::IsNot, .method = "GhostAI.speedFlag"}};

/// While set, the ghost's idle roll and its wanders go to its favourite room instead: GhostAbility and the
/// wander's enter read it, and a coroutine of a Monkey Paw wish sets it for a time. Decompiled.
inline constexpr pm::sdk::EntryDesc GhostAI_stayHome{.key = "GhostAI.stayHome", .kind = pm::sdk::Kind::Field,
                                                     .confidence = pm::sdk::Confidence::Decompiled, .owner = "GhostAI",
                                                     .type = "bool",
                                                     .facts = GhostAI_stayHome_facts};

// The one writer of this bool is the coroutine RemoveInteractionBlock starts, which no entry can name; its
// readers are the idle state's methods. The idle roll reads this and the four named here.
inline constexpr pm::sdk::Fact GhostAI_interactionBoost_facts[] = {
    {.is = pm::sdk::Fact::Is::Loads, .method = "GhostIdleState.Execute"},
    {.is = pm::sdk::Fact::Is::IsNot, .method = "GhostAI.postHuntCooldown"},
    {.is = pm::sdk::Fact::Is::IsNot, .method = "GhostAI.huntsHeldOff"},
    {.is = pm::sdk::Fact::Is::IsNot, .method = "GhostAI.speedFlag"},
    {.is = pm::sdk::Fact::Is::IsNot, .method = "GhostAI.stayHome"}};

/// While set, the idle roll's actions are not held back: the coroutine RemoveInteractionBlock starts (the
/// Tower card, a Monkey Paw wish) sets it for the time given and then clears it. Decompiled.
inline constexpr pm::sdk::EntryDesc GhostAI_interactionBoost{
    .key = "GhostAI.interactionBoost", .kind = pm::sdk::Kind::Field, .confidence = pm::sdk::Confidence::Decompiled,
    .owner = "GhostAI", .type = "bool", .facts = GhostAI_interactionBoost_facts};

/// The props the Deildegast has moved, a HashSet<PhotonObjectInteract>: GhostAI's one field of that type;
/// its speed falls with their count. Inferred: from the class dump.
inline constexpr pm::sdk::EntryDesc GhostAI_movedProps{.key = "GhostAI.movedProps", .kind = pm::sdk::Kind::Field,
                                                       .owner = "GhostAI",
                                                       .type = "HashSet<PhotonObjectInteract>"};

/// Whether a hunt is on. GhostAI.Hunting stores its first argument there, ChangeState reads it, and
/// Awake clears it. Decompiled.
inline constexpr pm::sdk::EntryDesc GhostAI_isHunting{.key = "GhostAI.isHunting", .kind = pm::sdk::Kind::Field,
                                                      .confidence = pm::sdk::Confidence::Decompiled,
                                                      .owner = "GhostAI", .type = "bool",
                                                      .facts = GhostAI_isHunting_facts};

/// GhostAI.Hunting sets it to 1 and Awake clears it. Earlier reverse engineering names it the
/// post-hunt cooldown. Decompiled.
inline constexpr pm::sdk::EntryDesc GhostAI_postHuntCooldown{
    .key = "GhostAI.postHuntCooldown", .kind = pm::sdk::Kind::Field, .confidence = pm::sdk::Confidence::Decompiled,
    .owner = "GhostAI", .type = "bool", .facts = GhostAI_postHuntCooldown_facts};

/// The Dayan's checks on the players near it, every frame of a hunt: the hunt state's speed update calls
/// it (GhostHuntState.UpdateSpeed's fact). Decompiled.
inline constexpr pm::sdk::EntryDesc GhostAI_DayanPlayerChecks{
    .key = "GhostAI.DayanPlayerChecks", .kind = pm::sdk::Kind::Method, .confidence = pm::sdk::Confidence::Decompiled,
    .owner = "GhostAI", .name = "DayanPlayerChecks"};

// The ghost's other states, by their real value names. Each of these is a value a state change of the
// ghost's own may carry; Ghost Tells holds some of them back (sdk/systems/ghost-ai.md, "The ghost's own
// attempts"). Inferred: from the value's name.
/// The ghost goes to its favourite room. Inferred: from the value's name.
inline constexpr pm::sdk::EntryDesc GhostState_favouriteRoom{.key = "GhostState.favouriteRoom",
                                                             .kind = pm::sdk::Kind::EnumValue,
                                                             .owner = "GhostState", .name = "favouriteRoom"};
/// A light interaction. Inferred: from the value's name.
inline constexpr pm::sdk::EntryDesc GhostState_light{.key = "GhostState.light", .kind = pm::sdk::Kind::EnumValue,
                                                     .owner = "GhostState", .name = "light"};
/// A door interaction. Inferred: from the value's name.
inline constexpr pm::sdk::EntryDesc GhostState_door{.key = "GhostState.door", .kind = pm::sdk::Kind::EnumValue,
                                                    .owner = "GhostState", .name = "door"};
/// A throw. Inferred: from the value's name.
inline constexpr pm::sdk::EntryDesc GhostState_throwing{.key = "GhostState.throwing", .kind = pm::sdk::Kind::EnumValue,
                                                        .owner = "GhostState", .name = "throwing"};
/// A fuse box interaction. Inferred: from the value's name.
inline constexpr pm::sdk::EntryDesc GhostState_fusebox{.key = "GhostState.fusebox", .kind = pm::sdk::Kind::EnumValue,
                                                       .owner = "GhostState", .name = "fusebox"};
/// A knock on a door. Inferred: from the value's name.
inline constexpr pm::sdk::EntryDesc GhostState_doorKnock{.key = "GhostState.doorKnock", .kind = pm::sdk::Kind::EnumValue,
                                                         .owner = "GhostState", .name = "doorKnock"};
/// A knock on a window. Inferred: from the value's name.
inline constexpr pm::sdk::EntryDesc GhostState_windowKnock{.key = "GhostState.windowKnock",
                                                           .kind = pm::sdk::Kind::EnumValue, .owner = "GhostState",
                                                           .name = "windowKnock"};
/// A car alarm. Inferred: from the value's name.
inline constexpr pm::sdk::EntryDesc GhostState_carAlarm{.key = "GhostState.carAlarm", .kind = pm::sdk::Kind::EnumValue,
                                                        .owner = "GhostState", .name = "carAlarm"};
/// A light flicker. Inferred: from the value's name.
inline constexpr pm::sdk::EntryDesc GhostState_flicker{.key = "GhostState.flicker", .kind = pm::sdk::Kind::EnumValue,
                                                       .owner = "GhostState", .name = "flicker"};
/// A camera interaction. Inferred: from the value's name.
inline constexpr pm::sdk::EntryDesc GhostState_cctv{.key = "GhostState.cctv", .kind = pm::sdk::Kind::EnumValue,
                                                    .owner = "GhostState", .name = "cctv"};
/// The ghost walks for a D.O.T.S. sighting: GhostAI.ChangeState makes a GhostDotsState for it, and the wander's
/// enter goes to it by chance. Decompiled.
inline constexpr pm::sdk::EntryDesc GhostState_dots{.key = "GhostState.dots", .kind = pm::sdk::Kind::EnumValue,
                                                    .confidence = pm::sdk::Confidence::Decompiled,
                                                    .owner = "GhostState", .name = "dots"};
/// The ghost's ability. Inferred: from the value's name.
inline constexpr pm::sdk::EntryDesc GhostState_GhostAbility{.key = "GhostState.GhostAbility",
                                                            .kind = pm::sdk::Kind::EnumValue, .owner = "GhostState",
                                                            .name = "GhostAbility"};
/// A mannequin interaction. Inferred: from the value's name.
inline constexpr pm::sdk::EntryDesc GhostState_mannequin{.key = "GhostState.mannequin", .kind = pm::sdk::Kind::EnumValue,
                                                         .owner = "GhostState", .name = "mannequin"};
/// An object teleported. Inferred: from the value's name.
inline constexpr pm::sdk::EntryDesc GhostState_teleportObject{.key = "GhostState.teleportObject",
                                                              .kind = pm::sdk::Kind::EnumValue, .owner = "GhostState",
                                                              .name = "teleportObject"};
/// An interaction with an object. Inferred: from the value's name.
inline constexpr pm::sdk::EntryDesc GhostState_interact{.key = "GhostState.interact", .kind = pm::sdk::Kind::EnumValue,
                                                        .owner = "GhostState", .name = "interact"};
/// The summoning circle's pull on the ghost. Inferred: from the value's name.
inline constexpr pm::sdk::EntryDesc GhostState_summoningCircle{.key = "GhostState.summoningCircle",
                                                               .kind = pm::sdk::Kind::EnumValue,
                                                               .owner = "GhostState", .name = "summoningCircle"};
/// The music box's pull on the ghost. Inferred: from the value's name.
inline constexpr pm::sdk::EntryDesc GhostState_musicBox{.key = "GhostState.musicBox", .kind = pm::sdk::Kind::EnumValue,
                                                        .owner = "GhostState", .name = "musicBox"};
/// A flame lit. Inferred: from the value's name.
inline constexpr pm::sdk::EntryDesc GhostState_ignite{.key = "GhostState.ignite", .kind = pm::sdk::Kind::EnumValue,
                                                      .owner = "GhostState", .name = "ignite"};

inline constexpr const char* GhostAI_GetNearestPlayer_params[] = {"out Player"};

/// Gives the living player nearest the ghost, and whether there is one. Decompiled.
inline constexpr pm::sdk::EntryDesc GhostAI_GetNearestPlayer{
    .key = "GhostAI.GetNearestPlayer", .kind = pm::sdk::Kind::Method, .confidence = pm::sdk::Confidence::Decompiled,
    .owner = "GhostAI", .name = "GetNearestPlayer", .type = "bool", .params = GhostAI_GetNearestPlayer_params};

inline constexpr const char* GhostAI_Appear_params[] = {"int"};
inline constexpr const char* GhostAI_MakeGhostAppear_params[] = {"bool", "int", "PhotonMessageInfo"};
// Of the class's bools, MakeGhostAppear stores only the shown flag, from its first argument. (Appear and
// UnAppear read it too, through registers the reader cannot prove hold `this`.)
inline constexpr pm::sdk::Fact GhostAI_isAppeared_facts[] = {
    {.is = pm::sdk::Fact::Is::Stores, .method = "GhostAI.MakeGhostAppear"}};

/// Shows the ghost: when it is not showing itself already (isAppeared clear) it sends an RPC through
/// its PhotonView, after which, for the Shade (8) and the Oni (11), a Random.RandomRangeInt(0, 2)
/// roll may change the form asked for. It does nothing while the ghost shows itself. Decompiled.
inline constexpr pm::sdk::EntryDesc GhostAI_Appear{.key = "GhostAI.Appear", .kind = pm::sdk::Kind::Method,
                                                   .confidence = pm::sdk::Confidence::Decompiled, .owner = "GhostAI",
                                                   .name = "Appear", .params = GhostAI_Appear_params};

// GhostAI.Update calls FlashAppear on the hunt's blink timer (the entry note says where), where the compiler keeps
// it a method of its own.
inline constexpr pm::sdk::Fact GhostAI_FlashAppear_facts[] = {
    {.is = pm::sdk::Fact::Is::CalledBy, .method = "GhostAI.Update"}};

/// Makes the model flash: it starts a blink coroutine when a hunt bool of the ghost allows it (the
/// hunt's start clears that bool; where it is set again was not read), and does nothing otherwise.
/// GhostAI.Update calls it on the hunt's blink timer, whose gap comes from the ghost's per-type blink
/// arrays. What the coroutine itself writes to the model was not read. On build 27202339 Update holds a copy of the
/// body and nothing calls the method, so it does not resolve there and hooking it changes nothing. Thread: main.
/// Unresolved: does nothing. Decompiled (the body, build 25811160).
inline constexpr pm::sdk::EntryDesc GhostAI_FlashAppear{.key = "GhostAI.FlashAppear", .kind = pm::sdk::Kind::Method,
                                                        .confidence = pm::sdk::Confidence::Decompiled,
                                                        .flags = pm::sdk::kOptional, .owner = "GhostAI",
                                                        .name = "FlashAppear", .facts = GhostAI_FlashAppear_facts};

/// The RPC that shows (true) or hides (false) the ghost on every client: it stores its first
/// argument in isAppeared when it shows the ghost or the ghost was shown, and calls
/// GhostModel.SetVisibility with that same argument (except for the form variant 3 while a hunt runs,
/// which keeps the renderers as they are); showing also sets the model's materials and appearance
/// form, and hiding clears the D.O.T.S. form. Decompiled (the body, build 25811160).
inline constexpr pm::sdk::EntryDesc GhostAI_MakeGhostAppear{
    .key = "GhostAI.MakeGhostAppear", .kind = pm::sdk::Kind::Method, .confidence = pm::sdk::Confidence::Decompiled,
    .owner = "GhostAI", .name = "MakeGhostAppear", .params = GhostAI_MakeGhostAppear_params};

/// Whether the ghost shows itself: MakeGhostAppear stores it on every client, Appear does nothing
/// while it is set, and UnAppear sends its RPC only while it is set. Decompiled.
inline constexpr pm::sdk::EntryDesc GhostAI_isAppeared{.key = "GhostAI.isAppeared", .kind = pm::sdk::Kind::Field,
                                                       .confidence = pm::sdk::Confidence::Decompiled,
                                                       .owner = "GhostAI", .type = "bool",
                                                       .facts = GhostAI_isAppeared_facts};

/// Makes the coroutine that holds the ghost's hunts off for a while. Its only callers are the incense's
/// smudge of the ghost (in WhiteSage) and a Monkey Paw wish. The coroutine does nothing when a hold is
/// already on; otherwise it sets the hold, waits a time chosen by the ghost's behaviour type (one for
/// the Spirit (0), another for the Demon (9), a third for the rest), and clears it. Calling it starts nothing: the
/// caller starts the coroutine. Decompiled.
inline constexpr pm::sdk::EntryDesc GhostAI_StopGhostFromHunting{
    .key = "GhostAI.StopGhostFromHunting", .kind = pm::sdk::Kind::Method,
    .confidence = pm::sdk::Confidence::Decompiled, .owner = "GhostAI", .name = "StopGhostFromHunting"};

// FireSource's count of the Onryo's blow-outs reads two bools of the ghost (cross-type: matched at
// their offsets through any register), isHunting and the hold; ChangeState reads isHunting through this
// but never the hold.
inline constexpr pm::sdk::Fact GhostAI_huntsHeldOff_facts[] = {
    {.is = pm::sdk::Fact::Is::Loads, .method = "FireSource.CountGhostBlowOut"},
    {.is = pm::sdk::Fact::Is::Loads, .method = "GhostAI.ChangeState", .negate = true}};

/// While set, the ghost's hunts are held off: the coroutine StopGhostFromHunting makes (its MoveNext)
/// returns at once while it is set, and otherwise sets it, waits a time chosen by the behaviour type
/// and clears it. FireSource's count of the Onryo's blow-outs (FireSource.CountGhostBlowOut) reads it
/// beside isHunting. Decompiled.
inline constexpr pm::sdk::EntryDesc GhostAI_huntsHeldOff{.key = "GhostAI.huntsHeldOff", .kind = pm::sdk::Kind::Field,
                                                         .confidence = pm::sdk::Confidence::Decompiled,
                                                         .owner = "GhostAI", .type = "bool",
                                                         .facts = GhostAI_huntsHeldOff_facts};

/// The incense that smudged the ghost in a hunt: GhostAI's one WhiteSage field. The coroutine of
/// StopHuntingForTime (its MoveNext) clears it, stores its incense there and reads that incense's
/// StoreItem. Decompiled.
inline constexpr pm::sdk::EntryDesc GhostAI_smudge{.key = "GhostAI.smudge", .kind = pm::sdk::Kind::Field,
                                                   .confidence = pm::sdk::Confidence::Decompiled, .owner = "GhostAI",
                                                   .type = "@WhiteSage"};

// FireSource's count of the Onryo's blow-outs stores one int of the ghost's, reached through
// LevelController: another type's method, so the fact matches that offset through any register.
inline constexpr pm::sdk::Fact GhostAI_flamesBlownOut_facts[] = {
    {.is = pm::sdk::Fact::Is::Stores, .method = "FireSource.CountGhostBlowOut"}};

/// The Onryo's count of flames blown out, an int. Once it reaches 3, the idle state starts a hunt.
/// FireSource.CountGhostBlowOut adds one for each blow-out by the Onryo (16), and clears a count of
/// 3 reached while the ghost hunts or its hunts are held off. GhostIdleState.Execute starts the hunt:
/// when its idle timer runs out with the count above 2, it clears the count and changes the state to
/// GhostState.hunting, without the sanity roll (see that entry). Decompiled.
inline constexpr pm::sdk::EntryDesc GhostAI_flamesBlownOut{.key = "GhostAI.flamesBlownOut",
                                                           .kind = pm::sdk::Kind::Field,
                                                           .confidence = pm::sdk::Confidence::Decompiled,
                                                           .owner = "GhostAI", .type = "int",
                                                           .facts = GhostAI_flamesBlownOut_facts};

/// The ghost's GhostActivity component: GhostAI's one field of that type. Decompiled.
inline constexpr pm::sdk::EntryDesc GhostAI_activity{.key = "GhostAI.activity", .kind = pm::sdk::Kind::Field,
                                                     .confidence = pm::sdk::Confidence::Decompiled, .owner = "GhostAI",
                                                     .type = "@GhostActivity"};

/// The model the ghost wears now, a GhostModel: GhostAI's one field of that type. Decompiled.
inline constexpr pm::sdk::EntryDesc GhostAI_model{.key = "GhostAI.model", .kind = pm::sdk::Kind::Field,
                                                  .confidence = pm::sdk::Confidence::Decompiled, .owner = "GhostAI",
                                                  .type = "@GhostModel"};

/// The ghost's GhostInteraction (its EMF and prints at what it touches): GhostAI's one field of that
/// type, which GhostActivity.InteractWithAProp passes to CreateThrowingEMF. Decompiled.
inline constexpr pm::sdk::EntryDesc GhostAI_interaction{.key = "GhostAI.interaction", .kind = pm::sdk::Kind::Field,
                                                        .confidence = pm::sdk::Confidence::Decompiled,
                                                        .owner = "GhostAI",
                                                        .type = "@GhostInteraction"};

/// What the ghost leaves where it touches things: EMF and prints (Assembly-CSharp, global namespace), a
/// MonoBehaviour beside its GhostAI. Decompiled.
inline constexpr pm::sdk::EntryDesc GhostInteraction{.key = "GhostInteraction",
                                                     .confidence = pm::sdk::Confidence::Decompiled,
                                                     .name = "GhostInteraction", .assembly = "Assembly-CSharp",
                                                     .ns = "", .base = &MonoBehaviour};

/// Leaves an EMF reading at a thrown or moved object: CreateThrowingEMF(object's PhotonObjectInteract,
/// the reading's EMF type, a flag, and a range in metres; the game's defaults are objectMoved, false and
/// 20). GhostActivity.InteractWithAProp calls it on GhostAI.interaction. Decompiled.
inline constexpr pm::sdk::EntryDesc GhostInteraction_CreateThrowingEMF{
    .key = "GhostInteraction.CreateThrowingEMF", .kind = pm::sdk::Kind::Method,
    .confidence = pm::sdk::Confidence::Decompiled, .owner = "GhostInteraction", .name = "CreateThrowingEMF"};

inline constexpr const char* GhostInteraction_CreateInteractionEMF_params[] = {"Vector3", "Quaternion", "int",
                                                                                 "@EMFType"};

/// Leaves an EMF reading at a point, facing a rotation, through GhostInteraction's own EMF spawn: the overload
/// of (position, rotation, a number, the reading's EMFType). Door.CreateDoorNoise calls it on the contract ghost's
/// GhostInteraction with the door's PhotonView number and the door-moved type. Its two other overloads (a
/// position alone, an object's PhotonObjectInteract) are not mapped. Decompiled.
inline constexpr pm::sdk::EntryDesc GhostInteraction_CreateInteractionEMF{
    .key = "GhostInteraction.CreateInteractionEMF", .kind = pm::sdk::Kind::Method,
    .confidence = pm::sdk::Confidence::Decompiled, .owner = "GhostInteraction", .name = "CreateInteractionEMF",
    .params = GhostInteraction_CreateInteractionEMF_params};

inline constexpr const char* GhostInteraction_Vector3[] = {"Vector3"};

/// Leaves an EMF reading at a point in the world through GhostInteraction's own EMF spawn: the hunt state's
/// start calls it on GhostAI.interaction at the ghost's position, on the master. Decompiled.
inline constexpr pm::sdk::EntryDesc GhostInteraction_CreateAppearedEMF{
    .key = "GhostInteraction.CreateAppearedEMF", .kind = pm::sdk::Kind::Method,
    .confidence = pm::sdk::Confidence::Decompiled, .owner = "GhostInteraction", .name = "CreateAppearedEMF",
    .params = GhostInteraction_Vector3};

/// An EMF reader's reading (Assembly-CSharp, global namespace), a MonoBehaviour. Inferred: from its
/// name.
inline constexpr pm::sdk::EntryDesc EMF{.key = "EMF", .name = "EMF", .assembly = "Assembly-CSharp", .ns = "",
                                        .base = &MonoBehaviour};

inline constexpr const char* EMFType_values[] = {"interaction", "objectMoved", "windowKnock", "lightSwitched"};

// Found by its values.
/// What made an EMF reading (nested in EMF, name obfuscated): interaction, objectMoved, windowKnock and
/// six more. Inferred: from the values' names.
inline constexpr pm::sdk::EntryDesc EMFType{.key = "EMFType", .owner = "EMF",
                                            .values = EMFType_values};

/// A thrown or moved object's reading, CreateThrowingEMF's default. Inferred: from the value's name.
inline constexpr pm::sdk::EntryDesc EMFType_objectMoved{.key = "EMFType.objectMoved", .kind = pm::sdk::Kind::EnumValue,
                                                        .owner = "EMFType", .name = "objectMoved"};

/// One of the ghost's bodies (Assembly-CSharp, global namespace): its renderers, its Animator and its
/// sounds. Decompiled.
inline constexpr pm::sdk::EntryDesc GhostModel{.key = "GhostModel", .confidence = pm::sdk::Confidence::Decompiled,
                                               .name = "GhostModel", .assembly = "Assembly-CSharp", .ns = "",
                                               .base = &MonoBehaviourPun};

/// The model's Animator, which plays its walk: GhostModel's one Animator field. It may sit on a child
/// of the model. Decompiled.
inline constexpr pm::sdk::EntryDesc GhostModel_animator{.key = "GhostModel.animator", .kind = pm::sdk::Kind::Field,
                                                        .confidence = pm::sdk::Confidence::Decompiled,
                                                        .owner = "GhostModel",
                                                        .type = "Animator"};

/// The ghost's interactions and abilities (Assembly-CSharp, global namespace), a MonoBehaviour beside
/// its GhostAI. Decompiled.
inline constexpr pm::sdk::EntryDesc GhostActivity{.key = "GhostActivity", .confidence = pm::sdk::Confidence::Decompiled,
                                                  .name = "GhostActivity", .assembly = "Assembly-CSharp", .ns = "",
                                                  .base = &MonoBehaviour};

/// Whether the Raiju's electronics sensor finds running electronics near the ghost, which its hunt speed
/// reads: GhostActivity's one public bool. Inferred: from the class dump.
inline constexpr pm::sdk::EntryDesc GhostActivity_nearElectronics{
    .key = "GhostActivity.nearElectronics", .kind = pm::sdk::Kind::Field, .owner = "GhostActivity",
    .type = "bool", .access = pm::sdk::Visibility::Public};

/// The Raiju's electronics sensor, a RangeSensor. Inferred: from the field's name.
inline constexpr pm::sdk::EntryDesc GhostActivity_electronicsSensor{
    .key = "GhostActivity.electronicsSensor", .kind = pm::sdk::Kind::Field, .owner = "GhostActivity",
    .name = "electronicsSensor"};

/// Pulses the electronics sensor (GhostActivity.electronicsSensor) through its virtual PulseAll, so that
/// GhostActivity.nearElectronics is fresh. The hunt's start (after it sends GhostAI.Hunting and locks the
/// exits) and the hunt's speed update run it on the master, and so do helpers of the idle state outside
/// hunts. Decompiled.
inline constexpr pm::sdk::EntryDesc GhostActivity_UpdateElectronics{
    .key = "GhostActivity.UpdateElectronics", .kind = pm::sdk::Kind::Method,
    .confidence = pm::sdk::Confidence::Decompiled, .owner = "GhostActivity", .name = "UpdateElectronics"};

inline constexpr const char* GhostActivity_bool[] = {"bool"};
inline constexpr const char* GhostActivity_TryInteractWithLightSwitch_params[] = {"LightSwitch", "bool"};

/// The light half of the ghost's interaction, TryInteractWithLightSwitch(switch, force): false at once for a null or
/// destroyed switch; otherwise a draw of 0 to 4 chooses GhostState.flicker above 2 (but GhostState.light for the Mare
/// (6)) and GhostState.light otherwise, and it runs GhostAI.ChangeState with that state and the switch's
/// PhotonObjectInteract, passing `force`. True when it did. PulseInteraction calls it after its light roll; on build
/// 27202339 the pulse's light step holds a copy of its body instead, so a hook on it does not see the pulse's light.
/// Decompiled.
inline constexpr pm::sdk::EntryDesc GhostActivity_TryInteractWithLightSwitch{
    .key = "GhostActivity.TryInteractWithLightSwitch", .kind = pm::sdk::Kind::Method,
    .confidence = pm::sdk::Confidence::Decompiled, .owner = "GhostActivity", .name = "TryInteractWithLightSwitch",
    .params = GhostActivity_TryInteractWithLightSwitch_params};

/// The ghost's prop chance, InteractWithARandomProp(force): with props in its interaction sensor, a roll of
/// Random.RandomRangeInt(0, 100) against 100 (85 for the Deildegast (30)); past it the Poltergeist (3) draws again
/// and above 49 throws a prop (GetPropToThrow, GhostState.throwing), and otherwise, as other types always do, the
/// ghost interacts with one of the props it detects. True when it acted. PulseInteraction calls it last.
/// On build 27202339 the roll is against 20 for the Poltergeist, 85 for the Deildegast and 100 for the rest, and past
/// it the Poltergeist always throws (the pulse's own throw roll is gone). Its roll goes through the game's labelled
/// random draw, which calls Random.RandomRangeInt and then lets a table of fixed results keyed by the label replace
/// the draw. Decompiled.
inline constexpr pm::sdk::EntryDesc GhostActivity_InteractWithARandomProp{
    .key = "GhostActivity.InteractWithARandomProp", .kind = pm::sdk::Kind::Method,
    .confidence = pm::sdk::Confidence::Decompiled, .owner = "GhostActivity", .name = "InteractWithARandomProp",
    .params = GhostActivity_bool};

/// The ghost tries one interaction of its own. Inferred: from the method's name.
inline constexpr pm::sdk::EntryDesc GhostActivity_TryInteract{.key = "GhostActivity.TryInteract",
                                                              .kind = pm::sdk::Kind::Method,
                                                              .owner = "GhostActivity", .name = "TryInteract"};

/// One pulse of the ghost's interaction sensor, NormalInteraction(force): it keeps `force`, gives the sensor
/// its box (GhostActivity.sensorBox) and pulses it, and the pulse's handlers run the light, door and prop
/// chances. TryInteract runs the same steps in its own body for every ghost but the Twins, whose roll calls
/// this; the voodoo doll's pins call it forced, and Playable Ghost calls it for a ghost player's aimed
/// interaction. Decompiled.
inline constexpr pm::sdk::EntryDesc GhostActivity_NormalInteraction{
    .key = "GhostActivity.NormalInteraction", .kind = pm::sdk::Kind::Method,
    .confidence = pm::sdk::Confidence::Decompiled, .owner = "GhostActivity", .name = "NormalInteraction",
    .params = GhostActivity_bool};

/// A door the ghost's door sensor (interactionSensor) detects now, at random, never the front door (in a
/// hunt only one marked as a hunt door), or null. Its callers are the pulse's door roll (PulseInteraction),
/// InteractWithARandomDoor and the hunt state; on build 27202339 only the hunt state, as InteractWithARandomDoor
/// holds a copy of the pick. Decompiled.
inline constexpr pm::sdk::EntryDesc GhostActivity_GetDoorToOpen{.key = "GhostActivity.GetDoorToOpen",
                                                                .kind = pm::sdk::Kind::Method,
                                                                .confidence = pm::sdk::Confidence::Decompiled,
                                                                .owner = "GhostActivity", .name = "GetDoorToOpen",
                                                                .type = "@Door"};

/// The ghost's door chance, InteractWithARandomDoor(): a roll of 0 to 100 against 25 (30 for the Deogen (22) and the
/// Thaye (23), 10 for the Deildegast (30)) and, past it, GetDoorToOpen's pick and GhostAI.ChangeState(GhostState.door)
/// on the door's PhotonObjectInteract (Door.interact), without the pulse's force. True when it did. On build 27202339
/// it is the door step of the ghost's interaction after a pulse (PulseInteraction), and the pick is a copy of
/// GetDoorToOpen's body rather than a call, so a hook on GetDoorToOpen does not see it; the one GhostAI.ChangeState
/// it runs is the door it acts on. On build 26953584 only the voice command that closes a door called it, and the
/// pulse rolled its own door. Decompiled.
inline constexpr pm::sdk::EntryDesc GhostActivity_InteractWithARandomDoor{
    .key = "GhostActivity.InteractWithARandomDoor", .kind = pm::sdk::Kind::Method,
    .confidence = pm::sdk::Confidence::Decompiled, .owner = "GhostActivity", .name = "InteractWithARandomDoor",
    .type = "bool"};

// The void() methods of the class that call the prop chance: the pulse's handler and look-alikes the game never
// reaches. Whether the door roll calls the door pick, holds a copy of it or is a method of its own changes between
// builds, so no fact names it.
inline constexpr pm::sdk::Fact GhostActivity_PulseInteraction_facts[] = {
    {.is = pm::sdk::Fact::Is::Calls, .method = "GhostActivity.InteractWithARandomProp"}};

/// The ghost's interaction after each pulse of its interaction sensor (the sensor's RangeSensor.onPulsed handler, so
/// it runs inside NormalInteraction and TryInteract's pulse). It does nothing while a flag of the activity is set,
/// while the ghost hunts (GhostAI.isHunting) or while it is in GhostState.GhostAbility. With nothing detected, or
/// for the Shade (8) while a player is in the ghost's room (LevelController.currentGhostRoom,
/// LevelRoom.AnyPlayersInRoom), it runs GhostAI.ChangeState(GhostState.favouriteRoom). Otherwise, in order, each
/// step ending it when it acts: the Poltergeist (3) rolls 0 to 100 against 20 to throw a prop (GetPropToThrow,
/// GhostState.throwing); a door roll of Random.RandomRangeInt(0, 100) against 25 (30 for the Deogen (22) and the
/// Thaye (23), 10 for the Deildegast (30)) takes GetDoorToOpen's door (GhostState.door); a light roll against 25
/// (10 for the Deildegast) takes a light switch the sensor detects (TryInteractWithLightSwitch); then the prop
/// chance (InteractWithARandomProp); else GhostState.favouriteRoom. The throw, door, light and prop steps pass the
/// force NormalInteraction kept. The Poltergeist's throw roll calls the engine's random function directly, so a
/// hook on Random.RandomRangeInt does not see it. On build 25811160 the door and light rolls were methods of their
/// own. On build 27202339 the steps are the door chance (InteractWithARandomDoor, without the force), a light step
/// of its own (the same light roll and GetLightSwitch's switch, then a copy of TryInteractWithLightSwitch's body, with
/// the force) and the prop chance; the Poltergeist's throw roll is gone from the pulse, and every roll is a draw of
/// Random.RandomRangeInt (see InteractWithARandomProp). Name obfuscated. Decompiled.
inline constexpr pm::sdk::EntryDesc GhostActivity_PulseInteraction{
    .key = "GhostActivity.PulseInteraction", .kind = pm::sdk::Kind::Method,
    .confidence = pm::sdk::Confidence::Decompiled, .owner = "GhostActivity", .type = "void",
    .facts = GhostActivity_PulseInteraction_facts};

/// The ghost's interaction sensor, a RangeSensor: GhostActivity's one public RangeSensor (the other,
/// electronicsSensor, is private). TryInteract pulses it where the ghost stands; GetDoorToOpen and the
/// light switch and prop picks read its detections. Decompiled.
inline constexpr pm::sdk::EntryDesc GhostActivity_interactionSensor{
    .key = "GhostActivity.interactionSensor", .kind = pm::sdk::Kind::Field,
    .confidence = pm::sdk::Confidence::Decompiled, .owner = "GhostActivity",
    .type = "@RangeSensor", .access = pm::sdk::Visibility::Public};

// Four Vector3 fields; TryInteract reads one, the box it gives the sensor before each pulse.
inline constexpr pm::sdk::Fact GhostActivity_sensorBox_facts[] = {
    {.is = pm::sdk::Fact::Is::Loads, .method = "GhostActivity.TryInteract"}};

/// The half extents of the interaction sensor's box, a Vector3: GhostActivity.Start sets them by the
/// map's size, and TryInteract passes them to RangeSensor.SetBoxShape before it pulses the sensor.
/// Decompiled.
inline constexpr pm::sdk::EntryDesc GhostActivity_sensorBox{.key = "GhostActivity.sensorBox",
                                                            .kind = pm::sdk::Kind::Field,
                                                            .confidence = pm::sdk::Confidence::Decompiled,
                                                            .owner = "GhostActivity",
                                                            .type = "Vector3", .facts = GhostActivity_sensorBox_facts};

/// The ghost decides what its ability does: by its behaviour type, its difficulty and a roll it
/// changes the ghost's state, its last path to randomEvent only while LevelValues.eventsBlocked is
/// clear. Decompiled.
inline constexpr pm::sdk::EntryDesc GhostActivity_GhostAbility{
    .key = "GhostActivity.GhostAbility", .kind = pm::sdk::Kind::Method, .confidence = pm::sdk::Confidence::Decompiled,
    .owner = "GhostActivity", .name = "GhostAbility"};

/// The Prop the ghost throws: the Props its interaction sensor detects (each detected object's own
/// Prop, Sensor.GetDetectedComponents<Prop>), shuffled, the first that its test
/// (GhostActivity.throwable) passes; null for none. Decompiled.
inline constexpr pm::sdk::EntryDesc GhostActivity_GetPropToThrow{.key = "GhostActivity.GetPropToThrow",
                                                                 .kind = pm::sdk::Kind::Method,
                                                                 .confidence = pm::sdk::Confidence::Decompiled,
                                                                 .owner = "GhostActivity", .name = "GetPropToThrow",
                                                                 .type = "@Prop"};

inline constexpr const char* GhostActivity_throwable_params[] = {"@Prop"};
inline constexpr pm::sdk::Fact GhostActivity_throwable_facts[] = {
    {.is = pm::sdk::Fact::Is::CalledBy, .method = "GhostActivity.GetPropToThrow"}};

/// GetPropToThrow's test of a Prop: a live Prop whose PhotonObjectInteract allows a throw and is not
/// held, and which is not of a kind the ghost never throws. The bool(Prop) GetPropToThrow calls.
/// Decompiled.
inline constexpr pm::sdk::EntryDesc GhostActivity_throwable{.key = "GhostActivity.throwable",
                                                            .kind = pm::sdk::Kind::Method,
                                                            .confidence = pm::sdk::Confidence::Decompiled,
                                                            .owner = "GhostActivity",
                                                            .type = "bool", .params = GhostActivity_throwable_params,
                                                            .facts = GhostActivity_throwable_facts};

/// The ghost's vision outside its hunt's own sight test: GhostAI's one LOSSensor field, a sensor
/// that tests its input RangeSensor's signals for line of sight. No game code pulses it directly: it
/// pulses by its own pulse routine, whose mode is in the ghost's prefab, and outside hunts it
/// detects nobody (seen live 2026-10-25). Decompiled.
inline constexpr pm::sdk::EntryDesc GhostAI_vision{.key = "GhostAI.vision", .kind = pm::sdk::Kind::Field,
                                                   .confidence = pm::sdk::Confidence::Decompiled, .owner = "GhostAI",
                                                   .type = "@LOSSensor"};

inline constexpr const char* GhostModel_SetVisibility_params[] = {"bool"};

/// The model's renderers, a Renderer[]: GhostModel.SetVisibility writes Renderer.set_enabled to each
/// element, and GhostAI's model field holds the model that owns them. Decompiled (both bodies, build
/// 25811160).
inline constexpr pm::sdk::EntryDesc GhostModel_renderers{.key = "GhostModel.renderers",
                                                         .kind = pm::sdk::Kind::Field,
                                                         .confidence = pm::sdk::Confidence::Decompiled,
                                                         .owner = "GhostModel", .name = "myRends"};

/// Switches the whole model on or off: writes Renderer.set_enabled to every element of
/// GhostModel.renderers at once (an absolute write, whatever it was before). This is the game's one
/// renderer-level show/hide: the show/hide RPC GhostAI.MakeGhostAppear calls it with its own bool,
/// the hunt's end (GhostAI.Hunting's false path) calls it with false when the ghost was shown, and
/// GhostModel.Disable calls it with false before resetting the materials. A mod that wants the model
/// off and on should call this rather than the renderers one by one. Thread: main.
/// Unresolved: does nothing. Decompiled (the body, build 25811160).
inline constexpr pm::sdk::EntryDesc GhostModel_SetVisibility{
    .key = "GhostModel.SetVisibility", .kind = pm::sdk::Kind::Method,
    .confidence = pm::sdk::Confidence::Decompiled, .owner = "GhostModel", .name = "SetVisibility",
    .params = GhostModel_SetVisibility_params};

/// The model's own sounds, a List<AudioClip>: GhostModel's one field of that type. Inferred: from the
/// class dump.
inline constexpr pm::sdk::EntryDesc GhostModel_sounds{.key = "GhostModel.sounds", .kind = pm::sdk::Kind::Field,
                                                      .owner = "GhostModel",
                                                      .type = "List<AudioClip>"};

/// Sets the model up for a GhostAI: the master rolls a number, and it sets the hunting sound (GhostAudio.SetHuntingSound)
/// and the model's original materials.
inline constexpr pm::sdk::EntryDesc GhostModel_Setup{
    .key = "GhostModel.Setup", .kind = pm::sdk::Kind::Method, .confidence = pm::sdk::Confidence::Decompiled,
    .owner = "GhostModel", .name = "Setup"};

/// The Twins' second interaction, a coroutine (an IEnumerator to start on the GhostActivity): a second or
/// two later the twin pulses the interaction sensor around its own box. GhostActivity.TryInteract starts
/// it on Random.RandomRangeInt(0, 10) of 5 and up. Decompiled.
inline constexpr pm::sdk::EntryDesc GhostActivity_TwinInteraction{
    .key = "GhostActivity.TwinInteraction", .kind = pm::sdk::Kind::Method, .confidence = pm::sdk::Confidence::Decompiled,
    .owner = "GhostActivity", .name = "TwinInteraction", .params = GhostActivity_bool};

}  // namespace pm::map

// After the entries: GhostSenses.h reaches this header too, through Footstep.h (a cycle the map's layout allows; sdk/internals/mapping.md)
#include "GhostSenses.h"

/// @file
/// @brief The game API for GhostAI (sdk/api/game_api.h).
///
/// Every member is called on Unity's main thread. One that did not resolve in the running game build logs "<key> is
/// not available in this game build" once and returns its type's default (0, false, null) without touching the
/// game.
namespace phasmo {
/// @addtogroup ghost
/// @{

/// The ghost's state machine. `machine` below is GhostAI::stateMachine's value.
struct GhostStateMachine {
  /// The type: klass(), is(obj), type_object(). Unresolved: null and false.
  static constexpr pm::api::Type<pm::map::GhostStateMachine> type{};
  /// The state object it runs now: current.get(machine), such as a GhostWanderState or GhostHuntState. Valid for
  /// this frame. Unresolved: null.
  static constexpr pm::api::Field<pm::map::GhostStateMachine_current, void*> current{};
};

/// The ghost's AI component, one per contract. `ghost` below is the GhostAI object.
struct GhostAI {
  /// The Obambo's mood, aggressive when set: obamboAggressive.get(ghost). Unresolved: false.
  static constexpr pm::api::Field<pm::map::GhostAI_obamboAggressive, bool> obamboAggressive{};
  /// The props the Deildegast has moved, a HashSet (count them with pm::api::count): movedProps.get(ghost).
  /// Unresolved: null.
  static constexpr pm::api::Field<pm::map::GhostAI_movedProps, pm::api::Object> movedProps{};
  /// Where it hears from, a Transform: head.get(ghost). Unresolved: null.
  static constexpr pm::api::Field<pm::map::GhostAI_head, pm::api::Ref<pm::map::Transform>> head{};
  /// A Banshee's target, or null: bansheeTarget.get(ghost). Unresolved: null.
  static constexpr pm::api::Field<pm::map::GhostAI_bansheeTarget, pm::api::Object> bansheeTarget{};
  /// Whether it may wander: canWander.get(ghost). Unresolved: false.
  static constexpr pm::api::Field<pm::map::GhostAI_canWander, bool> canWander{};
  /// Whether its roll and wanders go to its favourite room instead: stayHome.get(ghost). Unresolved: false.
  static constexpr pm::api::Field<pm::map::GhostAI_stayHome, bool> stayHome{};
  /// Whether the hunt's extra speed multiplier is in (the Blood Moon and the Hermit card both set it):
  /// speedFlag.get(ghost). Unresolved: false.
  static constexpr pm::api::Field<pm::map::GhostAI_speedFlag, bool> speedFlag{};
  /// Whether the idle roll's actions are not held back (the Tower card): interactionBoost.get(ghost).
  /// Unresolved: false.
  static constexpr pm::api::Field<pm::map::GhostAI_interactionBoost, bool> interactionBoost{};
  /// Its hearing, a GhostHearing: hearing.get(ghost). Unresolved: null.
  static constexpr pm::api::Field<pm::map::GhostAI_hearing, pm::api::Ref<pm::map::GhostHearing>> hearing{};
  /// The parts of players its sight keeps, nearest first, a List<PlayerLOSTarget>: sightTargets.get(ghost).
  /// Unresolved: null.
  static constexpr pm::api::Field<pm::map::GhostAI_sightTargets, pm::api::Object> sightTargets{};
  /// The GhostAI type: klass(), is(obj), type_object(), make() and make_array(n). Unresolved: null
  /// and false.
  static constexpr pm::api::Type<pm::map::GhostAI> type{};
  /// The ghost's current state, a GhostState number: state.get(ghost), state.set(ghost, n).
  /// ChangeState also starts the new state's behaviour. Unresolved: reads 0, writes nothing.
  static constexpr pm::api::Field<pm::map::GhostAI_state, int32_t> state{};
  /// The ghost's NavMeshAgent, a managed reference: agent.get(ghost); agent.set goes through the GC
  /// write barrier. Unresolved: reads null, writes nothing.
  static constexpr pm::api::Field<pm::map::GhostAI_agent, pm::api::Ref<pm::map::NavMeshAgent>> agent{};
  /// Its state machine: stateMachine.get(ghost), for GhostStateMachine::current. Unresolved: null.
  static constexpr pm::api::Field<pm::map::GhostAI_stateMachine, pm::api::Ref<pm::map::GhostStateMachine>> stateMachine{};
  /// Whether a hunt is on: isHunting.get(ghost). Unresolved: reads false, writes nothing.
  static constexpr pm::api::Field<pm::map::GhostAI_isHunting, bool> isHunting{};
  /// Set when a hunt starts, cleared by Awake (the post-hunt cooldown): postHuntCooldown.get(ghost).
  /// Unresolved: reads false, writes nothing.
  static constexpr pm::api::Field<pm::map::GhostAI_postHuntCooldown, bool> postHuntCooldown{};
  /// The ghost's GhostInfo, a managed reference: info.get(ghost). Unresolved: null.
  static constexpr pm::api::Field<pm::map::GhostAI_info, pm::api::Ref<pm::map::GhostInfo>> info{};
  /// The ghost's base hunt speed in metres a second (1.7 from Awake): baseSpeed.get(ghost).
  /// Unresolved: 0.
  static constexpr pm::api::Field<pm::map::GhostAI_baseSpeed, float> baseSpeed{};
  /// The first of three factors a hunt's speed is multiplied by (1 from Awake, and nothing in the game changes them):
  /// huntSpeedFactor1.get(ghost). Unresolved: 0.
  static constexpr pm::api::Field<pm::map::GhostAI_huntSpeedFactor1, float> huntSpeedFactor1{};
  /// The second hunt speed factor: huntSpeedFactor2.get(ghost). Unresolved: 0.
  static constexpr pm::api::Field<pm::map::GhostAI_huntSpeedFactor2, float> huntSpeedFactor2{};
  /// The third hunt speed factor: huntSpeedFactor3.get(ghost). Unresolved: 0.
  static constexpr pm::api::Field<pm::map::GhostAI_huntSpeedFactor3, float> huntSpeedFactor3{};
  /// Sets the ghost up from the host's traits: Init(ghost, traits), `traits` pointing at a GhostTraits
  /// (passed by address, as the x64 convention passes a struct). A mod usually hooks it. Unresolved:
  /// does nothing.
  static constexpr pm::api::Method<pm::map::GhostAI_Init, void(pm::api::Ref<pm::map::GhostAI>, void*)> Init{};
  /// Unity's Awake: Awake(ghost). The game calls it once; a mod usually hooks it rather than calls
  /// it. Unresolved: does nothing.
  static constexpr pm::api::Method<pm::map::GhostAI_Awake, void(pm::api::Ref<pm::map::GhostAI>)> Awake{};
  /// The Photon RPC that starts (true) or ends (false) a hunt on this client, its body run directly:
  /// Hunting(ghost, start, number, info), `info` pointing at a PhotonMessageInfo. Unresolved: does
  /// nothing.
  static constexpr pm::api::Method<pm::map::GhostAI_Hunting, void(pm::api::Ref<pm::map::GhostAI>, bool, int32_t, const void*)> Hunting{};
  /// Changes the ghost's state: ChangeState(ghost, state, interact, force), with a GhostState number,
  /// a PhotonObjectInteract or null, and whether to force the change. Unresolved: does nothing.
  static constexpr pm::api::Method<pm::map::GhostAI_ChangeState, void(pm::api::Ref<pm::map::GhostAI>, int32_t, pm::api::Ref<pm::map::PhotonObjectInteract>, bool)> ChangeState{};
  /// Ends an appearance on every client (an RPC) when the ghost is showing itself: UnAppear(ghost).
  /// Unresolved: does nothing.
  static constexpr pm::api::Method<pm::map::GhostAI_UnAppear, void(pm::api::Ref<pm::map::GhostAI>)> UnAppear{};
  /// Turns the ghost to face a player, on this client only: LookAtPlayer(ghost, player). Unresolved:
  /// does nothing.
  static constexpr pm::api::Method<pm::map::GhostAI_LookAtPlayer, void(pm::api::Ref<pm::map::GhostAI>, pm::api::Object)> LookAtPlayer{};
  /// Stops the ghost wandering for `seconds`: TemporarilyStopWander(ghost, seconds). Unresolved: does
  /// nothing.
  static constexpr pm::api::Method<pm::map::GhostAI_TemporarilyStopWander, void(pm::api::Ref<pm::map::GhostAI>, float)> TemporarilyStopWander{};
  /// The Banshee's new target, other than `player`: SetNewBansheeTarget(ghost, player), on the master.
  /// Unresolved: does nothing.
  static constexpr pm::api::Method<pm::map::GhostAI_SetNewBansheeTarget, void(pm::api::Ref<pm::map::GhostAI>, pm::api::Object)> SetNewBansheeTarget{};
  /// Shows the ghost on every client unless it shows itself already: Appear(ghost, form), -1 for the
  /// game's pick of form. A mod usually hooks it. Unresolved: does nothing.
  static constexpr pm::api::Method<pm::map::GhostAI_Appear, void(pm::api::Ref<pm::map::GhostAI>, int32_t)> Appear{};
  /// The RPC that shows or hides the ghost, its body run directly: MakeGhostAppear(ghost, show, form,
  /// info), `info` pointing at a PhotonMessageInfo. Unresolved: does nothing.
  static constexpr pm::api::Method<pm::map::GhostAI_MakeGhostAppear, void(pm::api::Ref<pm::map::GhostAI>, bool, int32_t, const void*)>
      MakeGhostAppear{};
  /// Makes the coroutine that holds the ghost's hunts off for a while: StopGhostFromHunting(ghost), an
  /// IEnumerator its caller starts. A mod usually hooks it. Unresolved: null.
  static constexpr pm::api::Method<pm::map::GhostAI_StopGhostFromHunting, pm::api::Object(pm::api::Ref<pm::map::GhostAI>)> StopGhostFromHunting{};
  /// Whether the ghost shows itself: isAppeared.get(ghost). Unresolved: reads false, writes nothing.
  static constexpr pm::api::Field<pm::map::GhostAI_isAppeared, bool> isAppeared{};
  /// Whether the ghost's hunts are held off (incense, a Monkey Paw wish): huntsHeldOff.get(ghost).
  /// Unresolved: reads false, writes nothing.
  static constexpr pm::api::Field<pm::map::GhostAI_huntsHeldOff, bool> huntsHeldOff{};
  /// The incense that smudged it in this hunt, a WhiteSage, or null: smudge.get(ghost). Unresolved:
  /// null.
  static constexpr pm::api::Field<pm::map::GhostAI_smudge, pm::api::Ref<pm::map::WhiteSage>> smudge{};
  /// The Onryo's count of flames blown out; at 3 the idle state starts a hunt (see
  /// GhostIdleState.Execute): flamesBlownOut.get(ghost). Unresolved: reads 0, writes nothing.
  static constexpr pm::api::Field<pm::map::GhostAI_flamesBlownOut, int32_t> flamesBlownOut{};
  /// Its GhostActivity: activity.get(ghost). Unresolved: null.
  static constexpr pm::api::Field<pm::map::GhostAI_activity, pm::api::Ref<pm::map::GhostActivity>> activity{};
  /// The model it wears now, a GhostModel: model.get(ghost). Unresolved: null.
  static constexpr pm::api::Field<pm::map::GhostAI_model, pm::api::Ref<pm::map::GhostModel>> model{};
  /// Its GhostInteraction: interaction.get(ghost). Unresolved: null.
  static constexpr pm::api::Field<pm::map::GhostAI_interaction, pm::api::Ref<pm::map::GhostInteraction>> interaction{};
  /// Its vision, a LOSSensor: vision.get(ghost). Unresolved: null.
  static constexpr pm::api::Field<pm::map::GhostAI_vision, pm::api::Ref<pm::map::LOSSensor>> vision{};
};

/// What the ghost leaves where it touches things. `interaction` below is the GhostInteraction.
struct GhostInteraction {
  /// CreateThrowingEMF(interaction, objectInteract, emfType, flag, range). Unresolved: does nothing.
  static constexpr pm::api::Method<pm::map::GhostInteraction_CreateThrowingEMF, void(pm::api::Ref<pm::map::GhostInteraction>, pm::api::Object, int32_t, bool, float)>
      CreateThrowingEMF{};
};

/// What made an EMF reading.
namespace EMFType {
/// objectMoved(): a thrown or moved object. Unresolved: 0.
inline constexpr pm::api::EnumValue<pm::map::EMFType_objectMoved> objectMoved{};
}  // namespace EMFType

/// One of the ghost's bodies. `model` below is the GhostModel.
struct GhostModel {
  /// The type: is(obj), and the field type of GhostAI's model arrays (GhostAI::type.fields_of).
  /// Unresolved: null and false.
  static constexpr pm::api::Type<pm::map::GhostModel> type{};
  /// The model's Animator: animator.get(model). Unresolved: null.
  static constexpr pm::api::Field<pm::map::GhostModel_animator, pm::api::Ref<pm::map::Animator>> animator{};
  /// Its renderers, a Renderer[]: renderers.get(model). Unresolved: null.
  static constexpr pm::api::Field<pm::map::GhostModel_renderers, pm::api::Object> renderers{};
  /// SetVisibility(model, on): writes Renderer.set_enabled to every renderer, as the game's own
  /// show/hide does. Unresolved: does nothing.
  static constexpr pm::api::Method<pm::map::GhostModel_SetVisibility, void(pm::api::Ref<pm::map::GhostModel>, bool)>
      set_visibility{};
  /// Its own sounds, a List<AudioClip>: sounds.get(model). Unresolved: null.
  static constexpr pm::api::Field<pm::map::GhostModel_sounds, pm::api::Object> sounds{};
};

/// The ghost's interactions. `activity` below is the GhostActivity.
struct GhostActivity {
  /// The ghost's interaction after a pulse of its sensor: PulseInteraction(activity), its door, light and prop
  /// chances (map note). A mod usually hooks it. Unresolved: does nothing.
  static constexpr pm::api::Method<pm::map::GhostActivity_PulseInteraction, void(pm::api::Ref<pm::map::GhostActivity>)>
      PulseInteraction{};
  /// TryInteractWithLightSwitch(activity, lightSwitch, force): the light or flicker on that switch. True when it
  /// acted. A mod usually hooks it. Unresolved: false.
  static constexpr pm::api::Method<pm::map::GhostActivity_TryInteractWithLightSwitch,
                                   bool(pm::api::Ref<pm::map::GhostActivity>, pm::api::Ref<pm::map::LightSwitch>, bool)>
      TryInteractWithLightSwitch{};
  /// The prop chance: InteractWithARandomProp(activity, force). A mod usually hooks it. Unresolved: false.
  static constexpr pm::api::Method<pm::map::GhostActivity_InteractWithARandomProp, bool(pm::api::Ref<pm::map::GhostActivity>, bool)>
      InteractWithARandomProp{};
  /// Whether the Raiju's sensor finds running electronics: nearElectronics.get(activity). Unresolved: false.
  static constexpr pm::api::Field<pm::map::GhostActivity_nearElectronics, bool> nearElectronics{};
  /// The Raiju's electronics sensor, a RangeSensor: electronicsSensor.get(activity). Unresolved: null.
  static constexpr pm::api::Field<pm::map::GhostActivity_electronicsSensor, pm::api::Object> electronicsSensor{};
  /// UpdateElectronics(activity): pulses the electronics sensor, as a hunt's start and the idle state do. A mod
  /// usually hooks it. Unresolved: does nothing.
  static constexpr pm::api::Method<pm::map::GhostActivity_UpdateElectronics, void(pm::api::Ref<pm::map::GhostActivity>)> UpdateElectronics{};
  /// One interaction attempt of the ghost's own: TryInteract(activity). Unresolved: does nothing.
  static constexpr pm::api::Method<pm::map::GhostActivity_TryInteract, void(pm::api::Ref<pm::map::GhostActivity>)> TryInteract{};
  /// One pulse of its interaction sensor: NormalInteraction(activity, force). A mod usually hooks it.
  /// Unresolved: does nothing.
  static constexpr pm::api::Method<pm::map::GhostActivity_NormalInteraction, void(pm::api::Ref<pm::map::GhostActivity>, bool)> NormalInteraction{};
  /// GetDoorToOpen(activity): a door, or null. A mod usually hooks it. Unresolved: null.
  static constexpr pm::api::Method<pm::map::GhostActivity_GetDoorToOpen, pm::api::Ref<pm::map::Door>(pm::api::Ref<pm::map::GhostActivity>)> GetDoorToOpen{};
  /// A door chance on its own: InteractWithARandomDoor(activity). True when it acted. Unresolved: false.
  static constexpr pm::api::Method<pm::map::GhostActivity_InteractWithARandomDoor, bool(pm::api::Ref<pm::map::GhostActivity>)>
      InteractWithARandomDoor{};
  /// Its interaction sensor, a RangeSensor: interactionSensor.get(activity). Unresolved: null.
  static constexpr pm::api::Field<pm::map::GhostActivity_interactionSensor, pm::api::Ref<pm::map::RangeSensor>> interactionSensor{};
  /// The sensor's box half extents: sensorBox.get(activity). Unresolved: zeros.
  static constexpr pm::api::Field<pm::map::GhostActivity_sensorBox, Vector3> sensorBox{};
  /// GetPropToThrow(activity): the Prop the ghost would throw now, or null. Unresolved: null.
  static constexpr pm::api::Method<pm::map::GhostActivity_GetPropToThrow, pm::api::Ref<pm::map::Prop>(pm::api::Ref<pm::map::GhostActivity>)> GetPropToThrow{};
  /// throwable(activity, prop): GetPropToThrow's test of one Prop. Unresolved: false.
  static constexpr pm::api::Method<pm::map::GhostActivity_throwable, bool(pm::api::Ref<pm::map::GhostActivity>, pm::api::Ref<pm::map::Prop>)> throwable{};
  /// TwinInteraction(activity, flag): the Twins' second interaction, an IEnumerator to start with
  /// phasmo::MonoBehaviour::StartCoroutine. Unresolved: null.
  static constexpr pm::api::Method<pm::map::GhostActivity_TwinInteraction, pm::api::Object(pm::api::Ref<pm::map::GhostActivity>, bool)> TwinInteraction{};
};

/// The ghost's states: the numbers GhostAI::state holds and GhostAI::ChangeState takes.
namespace GhostState {
/// The GhostState enum type: klass(), is(obj), type_object() and make_array(n). Unresolved: null and
/// false.
inline constexpr pm::api::Type<pm::map::GhostState> type{};
/// The ghost stands still: idle(). Unresolved: 0.
inline constexpr pm::api::EnumValue<pm::map::GhostState_idle> idle{};
/// The ghost wanders: wander(). Unresolved: 0.
inline constexpr pm::api::EnumValue<pm::map::GhostState_wander> wander{};
/// The ghost hunts: hunting(). Unresolved: 0.
inline constexpr pm::api::EnumValue<pm::map::GhostState_hunting> hunting{};
/// The state GhostActivity sets to act on an object: appear(). Unresolved: 0.
inline constexpr pm::api::EnumValue<pm::map::GhostState_appear> appear{};
/// The ghost's events: randomEvent(). Unresolved: 0.
inline constexpr pm::api::EnumValue<pm::map::GhostState_randomEvent> randomEvent{};
/// The other states by their names: favouriteRoom(), light(), ... Unresolved: 0.
inline constexpr pm::api::EnumValue<pm::map::GhostState_favouriteRoom> favouriteRoom{};
inline constexpr pm::api::EnumValue<pm::map::GhostState_light> light{};  ///< light(): the value's number in this game build
inline constexpr pm::api::EnumValue<pm::map::GhostState_door> door{};  ///< door(): the value's number in this game build
inline constexpr pm::api::EnumValue<pm::map::GhostState_throwing> throwing{};  ///< throwing(): the value's number in this game build
inline constexpr pm::api::EnumValue<pm::map::GhostState_fusebox> fusebox{};  ///< fusebox(): the value's number in this game build
inline constexpr pm::api::EnumValue<pm::map::GhostState_doorKnock> doorKnock{};  ///< doorKnock(): the value's number in this game build
inline constexpr pm::api::EnumValue<pm::map::GhostState_windowKnock> windowKnock{};  ///< windowKnock(): the value's number in this game build
inline constexpr pm::api::EnumValue<pm::map::GhostState_carAlarm> carAlarm{};  ///< carAlarm(): the value's number in this game build
inline constexpr pm::api::EnumValue<pm::map::GhostState_flicker> flicker{};  ///< flicker(): the value's number in this game build
inline constexpr pm::api::EnumValue<pm::map::GhostState_cctv> cctv{};  ///< cctv(): the value's number in this game build
inline constexpr pm::api::EnumValue<pm::map::GhostState_dots> dots{};  ///< dots(): the value's number in this game build
inline constexpr pm::api::EnumValue<pm::map::GhostState_GhostAbility> GhostAbility{};  ///< GhostAbility(): the value's number in this game build
inline constexpr pm::api::EnumValue<pm::map::GhostState_mannequin> mannequin{};  ///< mannequin(): the value's number in this game build
inline constexpr pm::api::EnumValue<pm::map::GhostState_teleportObject> teleportObject{};  ///< teleportObject(): the value's number in this game build
inline constexpr pm::api::EnumValue<pm::map::GhostState_interact> interact{};  ///< interact(): the value's number in this game build
inline constexpr pm::api::EnumValue<pm::map::GhostState_summoningCircle> summoningCircle{};  ///< summoningCircle(): the value's number in this game build
inline constexpr pm::api::EnumValue<pm::map::GhostState_musicBox> musicBox{};  ///< musicBox(): the value's number in this game build
inline constexpr pm::api::EnumValue<pm::map::GhostState_ignite> ignite{};  ///< ignite(): the value's number in this game build
}  // namespace GhostState

/// @}
}  // namespace phasmo
