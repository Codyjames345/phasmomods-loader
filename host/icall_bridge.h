#pragma once

// The engine calls' bridge: what lets a mod call a Unity engine function (an icall) the way the function's managed
// extern takes its arguments, whatever the running engine's generated bindings pass.
//
// A mod's pm::api::Icall wrapper passes each argument as the managed extern declares it: a Unity object as the managed
// object, a string or an array as the managed string or array, a List<T> as the list, anything else as itself, and it
// takes a Unity object back as the managed object. That is how Unity 2022.3's engine functions took them and what the
// host contract has promised since 2.1, so a mod never compiles in how one engine version marshals.
//
// Unity 6's generated bindings declare other parameters under the same functions (the map's icall entries say which):
// an object's native pointer ("IntPtr", Object.m_CachedPtr), a string or an array by a ManagedSpanWrapper ("ref
// ManagedSpanWrapper"), a List<T> by a BlittableListWrapper ("ref BlittableListWrapper"), and a Unity object returned
// as an IntPtr GC handle (the entry's `type` "IntPtr"). For an entry that declares any of them, the host publishes a
// bridge rather than the engine's code: a C++ function made from the entry itself (Bridge below) that takes the mod's
// arguments, converts those params, calls the engine's function and converts its result. The next engine's changes go
// here and in the map, never into a mod.
//
// A bridge's parameter and return types come from the entry: "float" and "double" pass as themselves, so in an XMM
// register where the Windows x64 convention puts them, and every other param as one 8-byte integer slot, which is how
// that convention passes every integer, pointer and struct of 8 bytes or more. An entry whose function returns a float
// or a double names it in its `type` (the resolver and the offline check prove it against the extern); any other
// result is an 8-byte integer slot. Engine functions take no MethodInfo.

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>

#include "entry.h"

namespace pm::icall {

/// Unity's UnityEngine.Bindings.ManagedSpanWrapper: how Unity 6's generated bindings pass a string or an array, by
/// address: the first element and the number of elements (a string's UTF-16 code units). Null is {nullptr, 0}. The
/// fields, in this order, are the metadata's (UnityEngine.CoreModule), and the engine's own Shader.PropertyToID and
/// Material.SetFloatArray fill one so.
struct ManagedSpanWrapper {
  const void* begin;
  int32_t length;
};

/// Unity's UnityEngine.Bindings.BlittableArrayWrapper as a list wrapper holds it: the first element (null when
/// empty), the number of elements, and flags, which the engine's own setters pass as 0.
struct ListArrayWrapper {
  void* data = nullptr;
  int32_t size = 0;
  int32_t updateFlags = 0;
};

/// Unity's UnityEngine.Bindings.BlittableListWrapper: how Unity 6's generated bindings pass a List<T> of a value
/// type, by address: the backing array as a BlittableArrayWrapper (flags 0) and the list's Count. The layout is what
/// the engine reads, and the engine's own ParticleSystem.SetCustomParticleData fills one so (decompiled on
/// 6000.0.71f1).
struct BlittableListWrapper {
  ListArrayWrapper arrayWrapper;
  int32_t listSize = 0;
};

/// How one argument reaches the engine function.
enum class Pass : uint8_t {
  Value,         ///< as the mod passed it, one 8-byte integer slot
  Float,         ///< a float, as itself
  Double,        ///< a double, as itself
  NativeObject,  ///< a Unity object: its native pointer; a null or destroyed object is not passed
  Span,          ///< a string or a value array: a ManagedSpanWrapper over it, by address
  List,          ///< a List<T> of a value type: a BlittableListWrapper over it, by address
};

/// The arguments before the entry's params: `this` for an entry that is not kStatic (a struct's extern, by address).
constexpr size_t self_count(const sdk::EntryDesc& d) { return (d.flags & sdk::kStatic) ? 0 : 1; }
/// How many arguments a call to the icall entry `d` takes.
constexpr size_t arg_count(const sdk::EntryDesc& d) { return self_count(d) + d.params.size(); }

/// How argument `i` (counting `this` first for an entry that is not kStatic) of the icall entry `d` passes.
constexpr Pass pass_of(const sdk::EntryDesc& d, size_t i) {
  const size_t self = self_count(d);
  if (d.kind != sdk::Kind::Icall || i < self) return Pass::Value;
  i -= self;
  if (i >= d.params.size() || !d.params[i]) return Pass::Value;
  const std::string_view param(d.params[i]);
  if (param == "IntPtr") return Pass::NativeObject;
  if (param == "ref ManagedSpanWrapper") return Pass::Span;
  if (param == "ref BlittableListWrapper") return Pass::List;
  if (param == "float") return Pass::Float;
  if (param == "double") return Pass::Double;
  return Pass::Value;
}
/// Whether the icall entry `d` returns a Unity object as an IntPtr GC handle (its `type` is "IntPtr").
constexpr bool returns_handle(const sdk::EntryDesc& d) {
  return d.kind == sdk::Kind::Icall && d.type && std::string_view(d.type) == "IntPtr";
}
/// Whether a mod's call to the icall entry `d` needs the bridge: a param it converts, or a handle result.
constexpr bool needs_bridge(const sdk::EntryDesc& d) {
  if (d.kind != sdk::Kind::Icall) return false;
  if (returns_handle(d)) return true;
  for (size_t i = 0; i < arg_count(d); ++i)
    if (const Pass p = pass_of(d, i); p == Pass::NativeObject || p == Pass::Span || p == Pass::List) return true;
  return false;
}
/// Whether a param of the icall entry `d` is a Unity object (so the bridge needs Object.m_CachedPtr).
constexpr bool takes_native_object(const sdk::EntryDesc& d) {
  for (size_t i = 0; i < arg_count(d); ++i)
    if (pass_of(d, i) == Pass::NativeObject) return true;
  return false;
}

/// What the bridge reads the managed values with: the host's IL2CPP layer in the game, the fake game offline.
struct Marshal {
  /// The engine object behind the Unity object `obj` (its Object.m_CachedPtr); null for none or a destroyed one.
  void* (*native_object)(const void* obj) = nullptr;
  /// A string's characters or a value array's elements; true with null and 0 for a null `obj`, false for anything else.
  bool (*span)(const void* obj, const void** begin, int32_t* length) = nullptr;
  /// A value List's backing array, its length and its Count; true with null and 0s for a null `list`, false for
  /// anything else.
  bool (*list)(const void* list, const void** data, int32_t* capacity, int32_t* count) = nullptr;
  /// The managed object behind an engine function's IntPtr result; null for 0.
  void* (*unity_object)(intptr_t handle) = nullptr;
};
/// Sets what every bridge reads managed values with. Before any bridged call.
void set_marshal(const Marshal& marshal);
/// What every bridge reads managed values with.
const Marshal& marshal();

namespace detail {

template <Pass P>
using slot_t = std::conditional_t<P == Pass::Float, float, std::conditional_t<P == Pass::Double, double, uint64_t>>;
template <const sdk::EntryDesc& D, size_t I>
using arg_t = slot_t<pass_of(D, I)>;

// What the engine function returns, as the bridge passes it on: a float or a double where the entry's `type` says so,
// else one 8-byte integer slot (an int, a bool, a pointer, a handle, or nothing for a void function).
template <const sdk::EntryDesc& D>
using ret_t = std::conditional_t<D.type && std::string_view(D.type) == "float", float,
                                 std::conditional_t<D.type && std::string_view(D.type) == "double", double, uint64_t>>;

// One argument's own storage while the engine function runs: the span or list wrapper its param passes by address.
struct Scratch {
  ManagedSpanWrapper span{};
  BlittableListWrapper list{};
};

// The argument the mod gave at `given` as the engine function takes it, into `out`; false when it cannot be passed.
template <Pass P, class T>
bool convert(T given, T& out, Scratch& scratch) {
  if constexpr (P == Pass::Value || P == Pass::Float || P == Pass::Double) {
    out = given;
    return true;
  } else {
    const Marshal& m = marshal();
    const void* obj = reinterpret_cast<const void*>(static_cast<uintptr_t>(given));
    if constexpr (P == Pass::NativeObject) {
      // As the engine's own MarshalledUnityObject.MarshalNotNull, without its throw: a null or destroyed object is
      // not passed, and the function is not called.
      void* native = obj && m.native_object ? m.native_object(obj) : nullptr;
      out = reinterpret_cast<uintptr_t>(native);
      return native != nullptr;
    } else if constexpr (P == Pass::Span) {
      out = reinterpret_cast<uintptr_t>(&scratch.span);
      return m.span && m.span(obj, &scratch.span.begin, &scratch.span.length);
    } else {
      const void* data = nullptr;
      out = reinterpret_cast<uintptr_t>(&scratch.list);
      if (!m.list || !m.list(obj, &data, &scratch.list.arrayWrapper.size, &scratch.list.listSize)) return false;
      scratch.list.arrayWrapper.data = const_cast<void*>(data);  // updateFlags 0, as the engine's own setters pass it
      return true;
    }
  }
}

template <const sdk::EntryDesc& D, class Seq>
struct Thunk;
template <const sdk::EntryDesc& D, size_t... I>
struct Thunk<D, std::index_sequence<I...>> {
  using R = ret_t<D>;
  static inline void* engine = nullptr;  // the engine's function, set by code_for

  // What a mod calls: the arguments as the managed extern takes them, converted and passed on.
  static R call(arg_t<D, I>... given) {
    Scratch scratch[sizeof...(I) + 1] = {};
    std::tuple<arg_t<D, I>...> raw{};
    if (!(convert<pass_of(D, I)>(given, std::get<I>(raw), scratch[I]) && ...)) return R{};
    using Engine = R (*)(arg_t<D, I>...);
    const R result = reinterpret_cast<Engine>(engine)(std::get<I>(raw)...);
    if constexpr (returns_handle(D)) {
      const Marshal& m = marshal();
      return result && m.unity_object
                 ? reinterpret_cast<uintptr_t>(m.unity_object(static_cast<intptr_t>(result)))
                 : R{};
    } else {
      return result;
    }
  }
};

}  // namespace detail

/// The bridge for the icall entry D whose engine function is `engine`: the code a mod calls. Main thread, before any
/// call through it; giving another `engine` later moves the same bridge to it.
template <const sdk::EntryDesc& D>
void* bridge(void* engine) {
  static_assert(D.kind == sdk::Kind::Icall, "a bridge is for an icall entry");
  using T = detail::Thunk<D, std::make_index_sequence<arg_count(D)>>;
  T::engine = engine;
  return reinterpret_cast<void*>(&T::call);
}

/// The code a mod calls for the icall entry `d` of the map (pm::map::kAllEntries) whose engine function is `engine`:
/// `engine` itself when no argument or result needs converting, else its bridge. Null when `engine` is null, or when
/// `d` needs a bridge but is no entry of the map. Main thread.
void* code_for(const sdk::EntryDesc& d, void* engine);

}  // namespace pm::icall
