#pragma once

// Loading assets: a prefab of the game's own Resources, and a mod's own AssetBundle. The managed AssetBundle class is
// stripped from this build, but the engine functions behind it are registered by their icall names, so those entries
// resolve only in the running game. A bundle the engine gives is passed back only into these functions. What an
// in-game test showed of them is in sdk/internals/engine-experiments.md; sdk/api/bundles.h wraps them for a mod, and
// sdk/guides/custom-animation.md shows how to build a bundle for this game.

#include "entry.h"
#include "game_api.h"
#include "UnityObject.h"  // Object.m_CachedPtr, which the icalls pass the bundle by

namespace pm::map {

inline constexpr const char* UnityAssets_Load_params[] = {"string", "Type"};
// The AssetBundle icalls' params are those of their managed externs, which this build strips with the whole class:
// Unity 6000.0's own UnityEngine.AssetBundleModule declares them (sdk/api/game_api.h, Icall, says how each passes).
inline constexpr const char* UnityAssets_LoadFromFile_params[] = {"ref ManagedSpanWrapper", "uint", "ulong"};
inline constexpr const char* UnityAssets_LoadAsset_params[] = {"IntPtr", "ref ManagedSpanWrapper", "Type"};
inline constexpr const char* UnityAssets_self[] = {"IntPtr"};
inline constexpr const char* UnityAssets_Unload_params[] = {"IntPtr", "bool"};

/// Unity's Resources (UnityEngine.CoreModule): the assets the game ships in its Resources folders. Inferred: Unity's
/// documented API.
inline constexpr pm::sdk::EntryDesc Resources{.key = "Resources", .name = "Resources",
                                              .assembly = "UnityEngine.CoreModule", .ns = "UnityEngine"};

/// Resources.Load(path, type), static: the asset at a Resources path, of that System.Type, or null. The asset itself,
/// not a copy: copy a prefab with Object.Instantiate. LocalPCPlayer.CreateNetworkedPlayer loads the investigator's
/// prefab, PCPlayer, by it. Decompiled; the Squatter's engine test loaded PCPlayer by it in game (2026-11-05).
inline constexpr pm::sdk::EntryDesc Resources_Load{.key = "Resources.Load(string,Type)",
                                                   .kind = pm::sdk::Kind::Method,
                                                   .confidence = pm::sdk::Confidence::Decompiled,
                                                   .flags = pm::sdk::kStatic, .owner = "Resources", .name = "Load",
                                                   .params = UnityAssets_Load_params};

/// AssetBundle.LoadFromFile_Internal(path, crc, offset), static: loads the bundle in the file at `path` (crc 0 and
/// offset 0 for a plain file), or null, with the engine's reason in the game's own log. A bundle is loaded once: a
/// second load of the same one fails until it is unloaded. The engine function LoadFromFile_Internal_Injected(ref
/// ManagedSpanWrapper path, uint crc, ulong offset) returns the bundle as an IntPtr GC handle. Inferred: Unity
/// 6000.0's own UnityEngine.AssetBundleModule declares it; on Unity 2022.3 the Squatter's engine test loaded a bundle
/// with its earlier shape (2026-11-05).
inline constexpr pm::sdk::EntryDesc AssetBundle_LoadFromFile{
    .key = "AssetBundle.LoadFromFile_Internal", .kind = pm::sdk::Kind::Icall, .flags = pm::sdk::kStatic,
    .name = "UnityEngine.AssetBundle::LoadFromFile_Internal_Injected", .type = "IntPtr",
    .params = UnityAssets_LoadFromFile_params};

/// AssetBundle.LoadAsset_Internal(bundle, name, type): the bundle's asset by its name, of that System.Type, or null.
/// The name is the asset's path in the bundle, lower case ("assets/squatter.controller"), or its plain name. The
/// engine function LoadAsset_Internal_Injected(IntPtr _unity_self, ref ManagedSpanWrapper name, Type type) returns
/// the asset as an IntPtr GC handle. Inferred: Unity 6000.0's own UnityEngine.AssetBundleModule declares it; on Unity
/// 2022.3 the engine test loaded a controller with its earlier shape (2026-11-05).
inline constexpr pm::sdk::EntryDesc AssetBundle_LoadAsset{
    .key = "AssetBundle.LoadAsset_Internal", .kind = pm::sdk::Kind::Icall, .flags = pm::sdk::kStatic,
    .name = "UnityEngine.AssetBundle::LoadAsset_Internal_Injected", .type = "IntPtr",
    .params = UnityAssets_LoadAsset_params};

/// AssetBundle.GetAllAssetNames(bundle): the paths of every asset in the bundle, a string[], which the engine
/// function GetAllAssetNames_Injected(IntPtr _unity_self) returns itself. Inferred: Unity 6000.0's own
/// UnityEngine.AssetBundleModule declares it; on Unity 2022.3 the engine test listed a bundle with its earlier shape
/// (2026-11-05).
inline constexpr pm::sdk::EntryDesc AssetBundle_GetAllAssetNames{
    .key = "AssetBundle.GetAllAssetNames", .kind = pm::sdk::Kind::Icall, .flags = pm::sdk::kStatic,
    .name = "UnityEngine.AssetBundle::GetAllAssetNames_Injected", .params = UnityAssets_self};

/// AssetBundle.Unload(bundle, unloadAllLoadedObjects): frees the bundle; with true, every asset loaded from it too.
/// The engine function Unload_Injected(IntPtr _unity_self, bool unloadAllLoadedObjects). Inferred: Unity's
/// documented API; Unity 6000.0's own UnityEngine.AssetBundleModule declares it.
inline constexpr pm::sdk::EntryDesc AssetBundle_Unload{.key = "AssetBundle.Unload", .kind = pm::sdk::Kind::Icall,
                                                       .flags = pm::sdk::kStatic,
                                                       .name = "UnityEngine.AssetBundle::Unload_Injected",
                                                       .params = UnityAssets_Unload_params};

}  // namespace pm::map

// The game API for loading assets (sdk/api/game_api.h). Every member is called on Unity's main thread. One that did
// not resolve in the running game build logs "<key> is not available in this game build" once and returns null or
// does nothing. Strings are System.String (pm::api::make_string), types System.Type (a Type wrapper's type_object()).
namespace phasmo {
/// @addtogroup runtime
/// @{

/// Unity's Resources.
struct Resources {
  /// Load(path, type): the asset or null. Unresolved: null.
  static constexpr pm::api::Method<pm::map::Resources_Load, pm::api::Object(pm::api::Object, pm::api::Object)> Load{};
};

/// Unity's AssetBundle, by its engine functions. `bundle` below is one LoadFromFile gave.
struct AssetBundle {
  /// LoadFromFile(path, crc, offset): the bundle or null, `path` a System.String. Unresolved: null.
  static constexpr pm::api::Icall<pm::map::AssetBundle_LoadFromFile, pm::api::Object(pm::api::Object, uint32_t, uint64_t)> LoadFromFile{};
  /// LoadAsset(bundle, name, type): the asset or null, `name` a System.String and `type` a System.Type. A bundle
  /// that is null or unloaded is not passed: null. Unresolved: null.
  static constexpr pm::api::Icall<pm::map::AssetBundle_LoadAsset, pm::api::Object(pm::api::Object, pm::api::Object, pm::api::Object)> LoadAsset{};
  /// GetAllAssetNames(bundle): a string[] (pm::api::RefArray). Unresolved: null.
  static constexpr pm::api::Icall<pm::map::AssetBundle_GetAllAssetNames, pm::api::Object(pm::api::Object)> GetAllAssetNames{};
  /// Unload(bundle, unloadAllLoadedObjects). Unresolved: does nothing.
  static constexpr pm::api::Icall<pm::map::AssetBundle_Unload, void(pm::api::Object, bool)> Unload{};
};

/// @}
}  // namespace phasmo
