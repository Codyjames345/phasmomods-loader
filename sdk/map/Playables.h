#pragma once

// Unity's Playables, for playing an AnimationClip over an Animator the game already drives (sdk/api/player_anim.h).
// Not obfuscated. The map holds the engine functions behind their managed wrappers by their icall names, which resolve
// only in the running game. A graph, a playable handle and an output handle are each a
// pointer and a version (phasmo::PlayableGraph and friends below), passed by address. How the investigator's body is
// animated, why a second graph is how a clip plays over it, and why its output is made once per body and kept, is in
// sdk/systems/players.md, "The body".

#include <cstdint>

#include "entry.h"
#include "game_api.h"
#include "UnityObject.h"

namespace pm::map {

// An icall's params are those of the managed extern behind it, as Unity 6's generated bindings declare it: an engine
// object by its native pointer (IntPtr), a string as a span (ref ManagedSpanWrapper), a struct by address (ref, in or
// out), and a struct's own extern (PlayableGraph.Destroy) with the struct itself first, by address, outside the
// params. The resolver matches them in the build's metadata, and the game's own PlayableGraph.Destroy hands its
// `this` to the engine function unchanged (decompiled on 6000.0.71f1).
inline constexpr const char* Playables_self[] = {"IntPtr"};
inline constexpr const char* Playables_Create_params[] = {"ref ManagedSpanWrapper", "out PlayableGraph"};
inline constexpr const char* Playables_DirectorUpdateMode[] = {"DirectorUpdateMode"};
inline constexpr const char* Playables_CreateOutput_params[] = {"ref PlayableGraph", "ref ManagedSpanWrapper",
                                                                "out PlayableOutputHandle"};
inline constexpr const char* Playables_SetTarget_params[] = {"ref PlayableOutputHandle", "IntPtr"};
inline constexpr const char* Playables_SetSortingOrder_params[] = {"in PlayableOutputHandle", "int"};
inline constexpr const char* Playables_CreateClip_params[] = {"in PlayableGraph", "IntPtr", "ref PlayableHandle"};
inline constexpr const char* Playables_SetApplyFootIK_params[] = {"ref PlayableHandle", "bool"};
inline constexpr const char* Playables_SetSourcePlayable_params[] = {"ref PlayableOutputHandle", "in PlayableHandle",
                                                                     "int"};
inline constexpr const char* Playables_float[] = {"float"};
inline constexpr const char* Playables_double[] = {"double"};
inline constexpr const char* Playables_int[] = {"int"};
inline constexpr const char* Playables_int_float[] = {"int", "float"};
inline constexpr const char* Playables_CreateMixer_params[] = {"in PlayableGraph", "ref PlayableHandle"};
inline constexpr const char* Playables_Connect_params[] = {"ref PlayableGraph", "in PlayableHandle", "int",
                                                           "in PlayableHandle", "int"};

/// Unity's base of animation clips and blend trees (UnityEngine.AnimationModule). Inferred: Unity's documented API.
inline constexpr pm::sdk::EntryDesc Motion{.key = "Motion", .name = "Motion", .assembly = "UnityEngine.AnimationModule",
                                           .ns = "UnityEngine", .base = &UnityObject};

/// Unity's animation clip (UnityEngine.AnimationModule). Inferred: Unity's documented API.
inline constexpr pm::sdk::EntryDesc AnimationClip{.key = "AnimationClip", .name = "AnimationClip",
                                                  .assembly = "UnityEngine.AnimationModule", .ns = "UnityEngine",
                                                  .base = &Motion};

/// A playable graph, a struct (UnityEngine.CoreModule). Inferred: Unity's documented API.
inline constexpr pm::sdk::EntryDesc PlayableGraph{.key = "PlayableGraph", .name = "PlayableGraph",
                                                  .assembly = "UnityEngine.CoreModule",
                                                  .ns = "UnityEngine.Playables"};

/// A playable in a graph, a struct (UnityEngine.CoreModule). Inferred: Unity's documented API.
inline constexpr pm::sdk::EntryDesc PlayableHandle{.key = "PlayableHandle", .name = "PlayableHandle",
                                                   .assembly = "UnityEngine.CoreModule",
                                                   .ns = "UnityEngine.Playables"};

/// An output of a graph, a struct (UnityEngine.CoreModule). Inferred: Unity's documented API.
inline constexpr pm::sdk::EntryDesc PlayableOutputHandle{.key = "PlayableOutputHandle",
                                                         .name = "PlayableOutputHandle",
                                                         .assembly = "UnityEngine.CoreModule",
                                                         .ns = "UnityEngine.Playables"};

/// The engine's functions behind PlayableGraph's animation outputs, a static class (UnityEngine.AnimationModule).
/// Inferred: Unity's documented API.
inline constexpr pm::sdk::EntryDesc AnimationPlayableGraphExtensions{
    .key = "AnimationPlayableGraphExtensions", .name = "AnimationPlayableGraphExtensions",
    .assembly = "UnityEngine.AnimationModule", .ns = "UnityEngine.Animations"};

/// An animation output, a struct (UnityEngine.AnimationModule). Inferred: Unity's documented API.
inline constexpr pm::sdk::EntryDesc AnimationPlayableOutput{.key = "AnimationPlayableOutput",
                                                            .name = "AnimationPlayableOutput",
                                                            .assembly = "UnityEngine.AnimationModule",
                                                            .ns = "UnityEngine.Animations"};

/// The engine's functions behind an animation output's sorting order, a static class (UnityEngine.AnimationModule).
/// Inferred: Unity's documented API.
inline constexpr pm::sdk::EntryDesc AnimationPlayableOutputExtensions{
    .key = "AnimationPlayableOutputExtensions", .name = "AnimationPlayableOutputExtensions",
    .assembly = "UnityEngine.AnimationModule", .ns = "UnityEngine.Experimental.Animations"};

/// A clip playable, a struct (UnityEngine.AnimationModule). Inferred: Unity's documented API.
inline constexpr pm::sdk::EntryDesc AnimationClipPlayable{.key = "AnimationClipPlayable",
                                                          .name = "AnimationClipPlayable",
                                                          .assembly = "UnityEngine.AnimationModule",
                                                          .ns = "UnityEngine.Animations"};

/// An animation mixer playable, a struct (UnityEngine.AnimationModule). Inferred: Unity's documented API.
inline constexpr pm::sdk::EntryDesc AnimationMixerPlayable{.key = "AnimationMixerPlayable",
                                                           .name = "AnimationMixerPlayable",
                                                           .assembly = "UnityEngine.AnimationModule",
                                                           .ns = "UnityEngine.Animations"};

/// A clip's length in seconds: the engine function behind AnimationClip.length, get_length_Injected(IntPtr
/// _unity_self). Inferred: Unity's documented API; the extern's shape is in the build's metadata.
inline constexpr pm::sdk::EntryDesc AnimationClip_get_length{
    .key = "AnimationClip.get_length", .kind = pm::sdk::Kind::Icall, .flags = pm::sdk::kStatic,
    .owner = "AnimationClip", .name = "UnityEngine.AnimationClip::get_length_Injected", .type = "float",
    .params = Playables_self};

/// Whether a clip loops (its import setting Loop Time): the engine function behind Motion.isLooping, which an
/// AnimationClip inherits, get_isLooping_Injected(IntPtr _unity_self). Inferred: Unity's documented API; the extern's
/// shape is in the build's metadata.
inline constexpr pm::sdk::EntryDesc Motion_get_isLooping{
    .key = "Motion.get_isLooping", .kind = pm::sdk::Kind::Icall, .flags = pm::sdk::kStatic, .owner = "Motion",
    .name = "UnityEngine.Motion::get_isLooping_Injected", .params = Playables_self};

/// A new graph by its name, written to the PlayableGraph given: Create_Injected(ref ManagedSpanWrapper name, out
/// PlayableGraph ret), the name as a span over a managed string. Inferred: Unity's documented API; the extern's shape
/// is in the build's metadata.
inline constexpr pm::sdk::EntryDesc PlayableGraph_Create_Injected{
    .key = "PlayableGraph.Create_Injected", .kind = pm::sdk::Kind::Icall, .flags = pm::sdk::kStatic,
    .owner = "PlayableGraph", .name = "UnityEngine.Playables.PlayableGraph::Create_Injected",
    .params = Playables_Create_params};

/// Destroys a graph, its playables and its outputs: the struct's own extern Destroy(), the graph by address. Inferred:
/// Unity's documented API; the extern's shape is in the build's metadata.
inline constexpr pm::sdk::EntryDesc PlayableGraph_Destroy_Injected{
    .key = "PlayableGraph.Destroy_Injected", .kind = pm::sdk::Kind::Icall, .owner = "PlayableGraph",
    .name = "UnityEngine.Playables.PlayableGraph::Destroy"};

/// Starts a graph: from then on it updates each frame by its time update mode. The struct's own extern Play(), the
/// graph by address. Inferred: Unity's documented API; the extern's shape is in the build's metadata.
inline constexpr pm::sdk::EntryDesc PlayableGraph_Play_Injected{
    .key = "PlayableGraph.Play_Injected", .kind = pm::sdk::Kind::Icall, .owner = "PlayableGraph",
    .name = "UnityEngine.Playables.PlayableGraph::Play"};

/// Whether a graph still exists: the struct's own extern IsValid(), the graph by address. Inferred: Unity's documented
/// API; the extern's shape is in the build's metadata.
inline constexpr pm::sdk::EntryDesc PlayableGraph_IsValid_Injected{
    .key = "PlayableGraph.IsValid_Injected", .kind = pm::sdk::Kind::Icall, .owner = "PlayableGraph",
    .name = "UnityEngine.Playables.PlayableGraph::IsValid"};

/// Sets how a graph's time advances, a DirectorUpdateMode number (1, GameTime: with Time.deltaTime, scaled): the
/// struct's own extern SetTimeUpdateMode(DirectorUpdateMode), the graph by address. Inferred: Unity's documented API;
/// the extern's shape is in the build's metadata.
inline constexpr pm::sdk::EntryDesc PlayableGraph_SetTimeUpdateMode_Injected{
    .key = "PlayableGraph.SetTimeUpdateMode_Injected", .kind = pm::sdk::Kind::Icall, .owner = "PlayableGraph",
    .name = "UnityEngine.Playables.PlayableGraph::SetTimeUpdateMode", .params = Playables_DirectorUpdateMode};

/// A new animation output in a graph by its name, written to the PlayableOutputHandle given; whether it was made.
/// InternalCreateAnimationOutput_Injected(ref PlayableGraph, ref ManagedSpanWrapper name, out PlayableOutputHandle).
/// Inferred: Unity's documented API; the extern's shape is in the build's metadata.
inline constexpr pm::sdk::EntryDesc AnimationPlayableGraphExtensions_InternalCreateAnimationOutput{
    .key = "AnimationPlayableGraphExtensions.InternalCreateAnimationOutput", .kind = pm::sdk::Kind::Icall,
    .flags = pm::sdk::kStatic, .owner = "AnimationPlayableGraphExtensions",
    .name = "UnityEngine.Animations.AnimationPlayableGraphExtensions::InternalCreateAnimationOutput_Injected",
    .params = Playables_CreateOutput_params};

/// Points an animation output at an Animator. Several outputs on one Animator are applied in their sorting order, each
/// blended over what came before it by its weight; the Animator's own controller comes first.
/// InternalSetTarget_Injected(ref PlayableOutputHandle, IntPtr target), the Animator by its native pointer. Inferred:
/// Unity's documented API; the extern's shape is in the build's metadata.
inline constexpr pm::sdk::EntryDesc AnimationPlayableOutput_InternalSetTarget{
    .key = "AnimationPlayableOutput.InternalSetTarget", .kind = pm::sdk::Kind::Icall, .flags = pm::sdk::kStatic,
    .owner = "AnimationPlayableOutput",
    .name = "UnityEngine.Animations.AnimationPlayableOutput::InternalSetTarget_Injected",
    .params = Playables_SetTarget_params};

/// Sets an animation output's sorting order among the outputs on its Animator: a higher one is applied later.
/// Animation Rigging's RigBuilder uses 1000 for its own. Inferred: Unity's documented API; the extern's shape is in
/// the build's metadata.
inline constexpr pm::sdk::EntryDesc AnimationPlayableOutputExtensions_InternalSetSortingOrder_Injected{
    .key = "AnimationPlayableOutputExtensions.InternalSetSortingOrder_Injected", .kind = pm::sdk::Kind::Icall,
    .flags = pm::sdk::kStatic, .owner = "AnimationPlayableOutputExtensions",
    .name = "UnityEngine.Experimental.Animations.AnimationPlayableOutputExtensions::InternalSetSortingOrder_Injected",
    .params = Playables_SetSortingOrder_params};

/// A new clip playable in a graph, written to the PlayableHandle given; whether it was made. It loops as the clip does.
/// CreateHandleInternal_Injected(in PlayableGraph, IntPtr clip, ref PlayableHandle), the clip by its native pointer.
/// Inferred: Unity's documented API; the extern's shape is in the build's metadata.
inline constexpr pm::sdk::EntryDesc AnimationClipPlayable_CreateHandleInternal_Injected{
    .key = "AnimationClipPlayable.CreateHandleInternal_Injected", .kind = pm::sdk::Kind::Icall,
    .flags = pm::sdk::kStatic, .owner = "AnimationClipPlayable",
    .name = "UnityEngine.Animations.AnimationClipPlayable::CreateHandleInternal_Injected",
    .params = Playables_CreateClip_params};

/// Whether a humanoid clip playable applies foot IK, as an Animator state's Foot IK does. Inferred: Unity's documented
/// API; the extern's shape is in the build's metadata.
inline constexpr pm::sdk::EntryDesc AnimationClipPlayable_SetApplyFootIKInternal{
    .key = "AnimationClipPlayable.SetApplyFootIKInternal", .kind = pm::sdk::Kind::Icall, .flags = pm::sdk::kStatic,
    .owner = "AnimationClipPlayable", .name = "UnityEngine.Animations.AnimationClipPlayable::SetApplyFootIKInternal",
    .params = Playables_SetApplyFootIK_params};

/// Makes a playable the source of an output, from the playable's output port given. Inferred: Unity's documented API;
/// the extern's shape is in the build's metadata.
inline constexpr pm::sdk::EntryDesc PlayableOutputHandle_SetSourcePlayable_Injected{
    .key = "PlayableOutputHandle.SetSourcePlayable_Injected", .kind = pm::sdk::Kind::Icall,
    .flags = pm::sdk::kStatic, .owner = "PlayableOutputHandle",
    .name = "UnityEngine.Playables.PlayableOutputHandle::SetSourcePlayable_Injected",
    .params = Playables_SetSourcePlayable_params};

/// Sets an output's weight, 0 to 1: how much of it is blended over the outputs before it. The struct's own extern
/// SetWeight(float), the output by address. Inferred: Unity's documented API; the extern's shape is in the build's
/// metadata.
inline constexpr pm::sdk::EntryDesc PlayableOutputHandle_SetWeight_Injected{
    .key = "PlayableOutputHandle.SetWeight_Injected", .kind = pm::sdk::Kind::Icall, .owner = "PlayableOutputHandle",
    .name = "UnityEngine.Playables.PlayableOutputHandle::SetWeight", .params = Playables_float};

/// A playable's local time in seconds, a double: the struct's own extern GetTime(), the playable by address. Inferred:
/// Unity's documented API; the extern's shape is in the build's metadata.
inline constexpr pm::sdk::EntryDesc PlayableHandle_GetTime_Injected{
    .key = "PlayableHandle.GetTime_Injected", .kind = pm::sdk::Kind::Icall, .owner = "PlayableHandle",
    .name = "UnityEngine.Playables.PlayableHandle::GetTime", .type = "double"};

/// Sets a playable's local time in seconds: the struct's own extern SetTime(double), the playable by address.
/// Inferred: Unity's documented API; the extern's shape is in the build's metadata.
inline constexpr pm::sdk::EntryDesc PlayableHandle_SetTime_Injected{
    .key = "PlayableHandle.SetTime_Injected", .kind = pm::sdk::Kind::Icall, .owner = "PlayableHandle",
    .name = "UnityEngine.Playables.PlayableHandle::SetTime", .params = Playables_double};

/// A new animation mixer playable in a graph, written to the PlayableHandle given; whether it was made. It has no
/// inputs until PlayableHandle.SetInputCount_Injected gives it some, and it blends what is connected to them by each
/// input's weight. Inferred: Unity's documented API; the extern's shape is in the build's metadata.
inline constexpr pm::sdk::EntryDesc AnimationMixerPlayable_CreateHandleInternal_Injected{
    .key = "AnimationMixerPlayable.CreateHandleInternal_Injected", .kind = pm::sdk::Kind::Icall,
    .flags = pm::sdk::kStatic, .owner = "AnimationMixerPlayable",
    .name = "UnityEngine.Animations.AnimationMixerPlayable::CreateHandleInternal_Injected",
    .params = Playables_CreateMixer_params};

/// Connects a playable's output port to an input of another playable in the same graph; whether it was connected (an
/// input already in use, or a port out of range, is refused). Inferred: Unity's documented API; the extern's shape is
/// in the build's metadata.
inline constexpr pm::sdk::EntryDesc PlayableGraph_ConnectInternal_Injected{
    .key = "PlayableGraph.ConnectInternal_Injected", .kind = pm::sdk::Kind::Icall, .flags = pm::sdk::kStatic,
    .owner = "PlayableGraph", .name = "UnityEngine.Playables.PlayableGraph::ConnectInternal_Injected",
    .params = Playables_Connect_params};

/// Sets how many inputs a playable has; inputs beyond a smaller count are disconnected. The struct's own extern
/// SetInputCount(int), the playable by address. Inferred: Unity's documented API; the extern's shape is in the
/// build's metadata.
inline constexpr pm::sdk::EntryDesc PlayableHandle_SetInputCount_Injected{
    .key = "PlayableHandle.SetInputCount_Injected", .kind = pm::sdk::Kind::Icall, .owner = "PlayableHandle",
    .name = "UnityEngine.Playables.PlayableHandle::SetInputCount", .params = Playables_int};

/// Sets the weight of a playable's input by its index, 0 to 1: the struct's own extern SetInputWeightFromIndex(int,
/// float), the playable by address. Inferred: Unity's documented API; the extern's shape is in the build's metadata.
inline constexpr pm::sdk::EntryDesc PlayableHandle_SetInputWeightFromIndex_Injected{
    .key = "PlayableHandle.SetInputWeightFromIndex_Injected", .kind = pm::sdk::Kind::Icall,
    .owner = "PlayableHandle", .name = "UnityEngine.Playables.PlayableHandle::SetInputWeightFromIndex",
    .params = Playables_int_float};

}  // namespace pm::map

/// @file
/// @brief The game API for Unity's Playables (sdk/api/game_api.h).
///
/// Every member is called on Unity's main thread. One that did not resolve logs once and returns its type's default.
namespace phasmo {
/// @addtogroup runtime
/// @{

/// A playable graph: the engine's pointer and a version, as Unity lays out the struct.
struct PlayableGraph {
  void* handle = nullptr;  ///< the engine's pointer
  uint32_t version = 0;    ///< the engine's version, which a destroyed one no longer matches

  /// Create_Injected(name, &graph). Unresolved: does nothing.
  static constexpr pm::api::Icall<pm::map::PlayableGraph_Create_Injected, void(pm::api::Object, PlayableGraph*)> Create{};
  /// Destroy_Injected(&graph). Unresolved: does nothing.
  static constexpr pm::api::Icall<pm::map::PlayableGraph_Destroy_Injected, void(PlayableGraph*)> Destroy{};
  /// Play_Injected(&graph). Unresolved: does nothing.
  static constexpr pm::api::Icall<pm::map::PlayableGraph_Play_Injected, void(PlayableGraph*)> Play{};
  /// IsValid_Injected(&graph). Unresolved: false.
  static constexpr pm::api::Icall<pm::map::PlayableGraph_IsValid_Injected, bool(PlayableGraph*)> IsValid{};
  /// SetTimeUpdateMode_Injected(&graph, mode). Unresolved: does nothing.
  static constexpr pm::api::Icall<pm::map::PlayableGraph_SetTimeUpdateMode_Injected, void(PlayableGraph*, int32_t)>
      SetTimeUpdateMode{};
};

/// A playable in a graph: the engine's pointer and a version.
struct PlayableHandle {
  void* handle = nullptr;  ///< the engine's pointer
  uint32_t version = 0;    ///< the engine's version, which a destroyed one no longer matches

  /// GetTime_Injected(&playable): its local time in seconds. Unresolved: 0.
  static constexpr pm::api::Icall<pm::map::PlayableHandle_GetTime_Injected, double(PlayableHandle*)> GetTime{};
  /// SetTime_Injected(&playable, seconds). Unresolved: does nothing.
  static constexpr pm::api::Icall<pm::map::PlayableHandle_SetTime_Injected, void(PlayableHandle*, double)> SetTime{};
  /// SetInputCount_Injected(&playable, count). Unresolved: does nothing.
  static constexpr pm::api::Icall<pm::map::PlayableHandle_SetInputCount_Injected, void(PlayableHandle*, int32_t)>
      SetInputCount{};
  /// SetInputWeightFromIndex_Injected(&playable, input, weight). Unresolved: does nothing.
  static constexpr pm::api::Icall<pm::map::PlayableHandle_SetInputWeightFromIndex_Injected,
                                  void(PlayableHandle*, int32_t, float)>
      SetInputWeight{};
};

/// An output of a graph: the engine's pointer and a version.
struct PlayableOutputHandle {
  void* handle = nullptr;  ///< the engine's pointer
  uint32_t version = 0;    ///< the engine's version, which a destroyed one no longer matches

  /// SetSourcePlayable_Injected(&output, &playable, port). Unresolved: does nothing.
  static constexpr pm::api::Icall<pm::map::PlayableOutputHandle_SetSourcePlayable_Injected,
                                  void(PlayableOutputHandle*, PlayableHandle*, int32_t)>
      SetSourcePlayable{};
  /// SetWeight_Injected(&output, weight). Unresolved: does nothing.
  static constexpr pm::api::Icall<pm::map::PlayableOutputHandle_SetWeight_Injected, void(PlayableOutputHandle*, float)>
      SetWeight{};
};

/// Animation outputs and clip playables.
struct AnimationPlayables {
  /// InternalCreateAnimationOutput(&graph, name, &output): whether it was made. Unresolved: false.
  static constexpr pm::api::Icall<pm::map::AnimationPlayableGraphExtensions_InternalCreateAnimationOutput,
                                  bool(PlayableGraph*, pm::api::Object, PlayableOutputHandle*)>
      CreateOutput{};
  /// InternalSetTarget(&output, animator). Unresolved: does nothing.
  static constexpr pm::api::Icall<pm::map::AnimationPlayableOutput_InternalSetTarget,
                                  void(PlayableOutputHandle*, pm::api::Object)>
      SetTarget{};
  /// InternalSetSortingOrder_Injected(&output, order). Unresolved: does nothing.
  static constexpr pm::api::Icall<pm::map::AnimationPlayableOutputExtensions_InternalSetSortingOrder_Injected,
                                  void(PlayableOutputHandle*, int32_t)>
      SetSortingOrder{};
  /// CreateHandleInternal_Injected(&graph, clip, &playable): whether it was made. Unresolved: false.
  static constexpr pm::api::Icall<pm::map::AnimationClipPlayable_CreateHandleInternal_Injected,
                                  bool(PlayableGraph*, pm::api::Object, PlayableHandle*)>
      CreateClipPlayable{};
  /// SetApplyFootIKInternal(&playable, on). Unresolved: does nothing.
  static constexpr pm::api::Icall<pm::map::AnimationClipPlayable_SetApplyFootIKInternal, void(PlayableHandle*, bool)>
      SetApplyFootIK{};
  /// AnimationMixerPlayable.CreateHandleInternal_Injected(&graph, &playable): whether it was made. Unresolved: false.
  static constexpr pm::api::Icall<pm::map::AnimationMixerPlayable_CreateHandleInternal_Injected,
                                  bool(PlayableGraph*, PlayableHandle*)>
      CreateMixer{};
  /// PlayableGraph.ConnectInternal_Injected(&graph, &source, sourcePort, &destination, destinationInput): whether it
  /// was connected. Unresolved: false.
  static constexpr pm::api::Icall<pm::map::PlayableGraph_ConnectInternal_Injected,
                                  bool(PlayableGraph*, PlayableHandle*, int32_t, PlayableHandle*, int32_t)>
      Connect{};
};

/// An animation clip.
struct AnimationClip {
  /// The type: type_object() for AssetBundle.LoadAsset_Internal. Unresolved: null.
  static constexpr pm::api::Type<pm::map::AnimationClip> type{};
  /// get_length(clip): seconds. Unresolved: 0.
  static constexpr pm::api::Icall<pm::map::AnimationClip_get_length, float(pm::api::Object)> get_length{};
  /// get_isLooping(clip): its Loop Time. Unresolved: false.
  static constexpr pm::api::Icall<pm::map::Motion_get_isLooping, bool(pm::api::Object)> get_isLooping{};
};

/// @}
}  // namespace phasmo
