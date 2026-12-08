// Offline tests for the engine calls' bridge (host/icall_bridge.h): a mod calls an engine function with the arguments
// its managed extern takes, and the bridge hands the engine function what the running engine's bindings declare. The
// engine functions here are C++ stand-ins with Unity 6's shapes, reached through the bridges made from their entries.
// Run: build\icall_bridge_test.exe
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <stdexcept>
#include <string_view>

#include "Animator.h"
#include "check.h"
#include "entry.h"
#include "icall_bridge.h"

namespace {

namespace icall = pm::icall;
namespace sdk = pm::sdk;

// A managed object as far as the bridge reads one: its engine object's pointer first (the stand-in for
// Object.m_CachedPtr), and for a string or array its elements' count and the elements after.
struct FakeObject {
  void* native = nullptr;
  int32_t length = 0;
  char16_t chars[8] = {};
};
struct FakeList {
  int32_t capacity = 0;
  int32_t count = 0;
  int32_t items[4] = {};
};
FakeObject g_notAString;  // what the fake span refuses
std::map<intptr_t, void*> g_handles;

void* fake_native(const void* obj) { return static_cast<const FakeObject*>(obj)->native; }
bool fake_span(const void* obj, const void** begin, int32_t* length) {
  *begin = nullptr;
  *length = 0;
  if (!obj) return true;
  if (obj == &g_notAString) return false;
  const auto* o = static_cast<const FakeObject*>(obj);
  *begin = o->chars;
  *length = o->length;
  return true;
}
bool fake_list(const void* list, const void** data, int32_t* capacity, int32_t* count) {
  *data = nullptr;
  *capacity = *count = 0;
  if (!list) return true;
  const auto* l = static_cast<const FakeList*>(list);
  *data = l->items;
  *capacity = l->capacity;
  *count = l->count;
  return true;
}
void* fake_unity_object(intptr_t handle) {
  const auto it = g_handles.find(handle);
  return it == g_handles.end() ? nullptr : it->second;
}

void use_fakes() {
  icall::Marshal m;
  m.native_object = &fake_native;
  m.span = &fake_span;
  m.list = &fake_list;
  m.unity_object = &fake_unity_object;
  icall::set_marshal(m);
}

// What the last stand-in engine function was given.
struct Seen {
  int calls = 0;
  void* native = nullptr;
  float f = 0;
  icall::ManagedSpanWrapper span{};
  int32_t i = 0;
  double d = 0;
  void* native2 = nullptr;
  float f2 = 0;
  icall::BlittableListWrapper list{};
  const void* self = nullptr;
} g_seen;

// Seven arguments, so three go on the stack, with floats in the registers and on the stack, as
// SomeEngine::Mixed_Injected(IntPtr, float, ref ManagedSpanWrapper, int, double, IntPtr, float) would take them.
inline constexpr const char* kMixedParams[] = {"IntPtr", "float", "ref ManagedSpanWrapper", "int",
                                               "double", "IntPtr", "float"};
inline constexpr sdk::EntryDesc kMixed{.key = "Test.Mixed", .kind = sdk::Kind::Icall, .flags = sdk::kStatic,
                                       .name = "UnityEngine.Test::Mixed_Injected", .params = kMixedParams};
int64_t engine_mixed(void* native, float f, icall::ManagedSpanWrapper* span, int32_t i, double d, void* native2,
                     float f2) {
  ++g_seen.calls;
  g_seen.native = native;
  g_seen.f = f;
  g_seen.span = span ? *span : icall::ManagedSpanWrapper{};
  g_seen.i = i;
  g_seen.d = d;
  g_seen.native2 = native2;
  g_seen.f2 = f2;
  return 0x123456789LL;
}
using ModMixed = int64_t (*)(const void* obj, float f, const void* str, int32_t i, double d, const void* obj2,
                             float f2);

// A float result, as Animator.GetFloatID_Injected(IntPtr, int) gives one: the entry's type says so.
inline constexpr const char* kGetFloatParams[] = {"IntPtr", "int"};
inline constexpr sdk::EntryDesc kGetFloat{.key = "Test.GetFloat", .kind = sdk::Kind::Icall, .flags = sdk::kStatic,
                                          .name = "UnityEngine.Test::GetFloat_Injected", .type = "float",
                                          .params = kGetFloatParams};
float engine_get_float(void* native, int32_t id) {
  ++g_seen.calls;
  g_seen.native = native;
  return static_cast<float>(id) + 0.5f;
}
float engine_get_float_twice(void*, int32_t id) { return static_cast<float>(id) * 2; }
using ModGetFloat = float (*)(const void* obj, int32_t id);

// A double result from an extern that also takes an object, as a GetTime(IntPtr) would.
inline constexpr const char* kGetDoubleParams[] = {"IntPtr"};
inline constexpr sdk::EntryDesc kGetDouble{.key = "Test.GetDouble", .kind = sdk::Kind::Icall, .flags = sdk::kStatic,
                                           .name = "UnityEngine.Test::GetDouble_Injected", .type = "double",
                                           .params = kGetDoubleParams};
double engine_get_double(void*) { return 12.25; }
using ModGetDouble = double (*)(const void* obj);

// A Unity object returned as a GC handle, as AssetBundle.LoadFromFile_Internal_Injected gives one.
inline constexpr const char* kLoadParams[] = {"ref ManagedSpanWrapper"};
inline constexpr sdk::EntryDesc kLoad{.key = "Test.Load", .kind = sdk::Kind::Icall, .flags = sdk::kStatic,
                                      .name = "UnityEngine.Test::Load_Injected", .type = "IntPtr",
                                      .params = kLoadParams};
intptr_t g_loadResult = 0;
intptr_t engine_load(icall::ManagedSpanWrapper* path) {
  ++g_seen.calls;
  g_seen.span = *path;
  return g_loadResult;
}
using ModLoad = void* (*)(const void* path);

// A List<T> of a value type, as Cloth.SetSelfAndInterCollisionIndices_Injected takes one.
inline constexpr const char* kListParams[] = {"IntPtr", "ref BlittableListWrapper"};
inline constexpr sdk::EntryDesc kSetList{.key = "Test.SetList", .kind = sdk::Kind::Icall, .flags = sdk::kStatic,
                                         .name = "UnityEngine.Test::SetList_Injected", .params = kListParams};
void engine_set_list(void* native, icall::BlittableListWrapper* list) {
  ++g_seen.calls;
  g_seen.native = native;
  g_seen.list = *list;
}
using ModSetList = void (*)(const void* obj, const void* list);

// A struct's extern, `this` by address before its params.
inline constexpr const char* kStructParams[] = {"ref ManagedSpanWrapper"};
inline constexpr sdk::EntryDesc kStructCall{.key = "Test.StructCall", .kind = sdk::Kind::Icall,
                                            .name = "UnityEngine.Test::StructCall_Injected",
                                            .params = kStructParams};
void engine_struct_call(const void* self, icall::ManagedSpanWrapper* name) {
  ++g_seen.calls;
  g_seen.self = self;
  g_seen.span = *name;
}
using ModStructCall = void (*)(const void* self, const void* name);

// Nothing to convert: Animator.SetFloatID_Injected's shape less its object.
inline constexpr const char* kPlainParams[] = {"int", "float"};
inline constexpr sdk::EntryDesc kPlain{.key = "Test.Plain", .kind = sdk::Kind::Icall, .flags = sdk::kStatic,
                                       .name = "UnityEngine.Test::Plain", .params = kPlainParams};
void engine_plain(int32_t, float) {}

// An engine function that raises, as the runtime raises a managed exception: a C++ throw through the bridge.
inline constexpr const char* kThrowParams[] = {"IntPtr"};
inline constexpr sdk::EntryDesc kThrows{.key = "Test.Throws", .kind = sdk::Kind::Icall, .flags = sdk::kStatic,
                                        .name = "UnityEngine.Test::Throws_Injected", .params = kThrowParams};
void engine_throws(void*) { throw std::runtime_error("raised"); }
using ModThrows = void (*)(const void* obj);

// An entry with no conversion is published as the engine's own code: nothing sits between the mod and the engine.
void an_entry_with_nothing_to_convert_is_the_engine_function() {
  use_fakes();
  void* engine = reinterpret_cast<void*>(&engine_plain);
  CHECK(!icall::needs_bridge(kPlain));
  CHECK(icall::code_for(kPlain, engine) == engine);
  CHECK(icall::code_for(kPlain, nullptr) == nullptr);
}

// The map's own entries get their bridge by lookup; an entry outside the map that needs one gets none.
void the_maps_entries_are_bridged_by_lookup() {
  use_fakes();
  void* engine = reinterpret_cast<void*>(&engine_get_float);
  CHECK(icall::needs_bridge(pm::map::Animator_GetFloatID));
  void* code = icall::code_for(pm::map::Animator_GetFloatID, engine);
  CHECK(code && code != engine);
  CHECK(code == icall::bridge<pm::map::Animator_GetFloatID>(engine));
  FakeObject animator{reinterpret_cast<void*>(0xC000)};
  CHECK(code && reinterpret_cast<ModGetFloat>(code)(&animator, 2) == 2.5f);
  CHECK(icall::code_for(kGetFloat, engine) == nullptr);
}

// Every argument reaches the engine function, in its register or on the stack: the objects as their native pointers,
// the string as a span over its characters, and the int, the floats and the double as the mod passed them.
void each_argument_passes_as_the_engine_declares_it() {
  use_fakes();
  void* code = icall::bridge<kMixed>(reinterpret_cast<void*>(&engine_mixed));
  CHECK(code != reinterpret_cast<void*>(&engine_mixed));
  FakeObject a{reinterpret_cast<void*>(0xA000)}, b{reinterpret_cast<void*>(0xB000)};
  FakeObject str{nullptr, 3, u"abc"};
  g_seen = {};
  const int64_t r = reinterpret_cast<ModMixed>(code)(&a, 1.25f, &str, -7, 2.5, &b, 3.75f);
  CHECK(r == 0x123456789LL);
  CHECK(g_seen.calls == 1);
  CHECK(g_seen.native == a.native && g_seen.native2 == b.native);
  CHECK(g_seen.f == 1.25f && g_seen.d == 2.5 && g_seen.f2 == 3.75f && g_seen.i == -7);
  CHECK(g_seen.span.begin == str.chars && g_seen.span.length == 3);
  // A null string is the empty span.
  reinterpret_cast<ModMixed>(code)(&a, 0, nullptr, 0, 0, &b, 0);
  CHECK(g_seen.calls == 2 && g_seen.span.begin == nullptr && g_seen.span.length == 0);
}

// A null or destroyed object, or a string the host cannot read, is not passed: the engine function is not called and
// the mod's call answers zero, an integer or a float alike.
void what_cannot_be_passed_is_not_called() {
  use_fakes();
  void* mixed = icall::bridge<kMixed>(reinterpret_cast<void*>(&engine_mixed));
  void* getFloat = icall::bridge<kGetFloat>(reinterpret_cast<void*>(&engine_get_float));
  FakeObject live{reinterpret_cast<void*>(0xA000)}, destroyed{};
  g_seen = {};
  CHECK(reinterpret_cast<ModMixed>(mixed)(nullptr, 1, nullptr, 0, 0, &live, 0) == 0);
  CHECK(reinterpret_cast<ModMixed>(mixed)(&live, 1, nullptr, 0, 0, &destroyed, 0) == 0);
  CHECK(reinterpret_cast<ModMixed>(mixed)(&live, 1, &g_notAString, 0, 0, &live, 0) == 0);
  CHECK(reinterpret_cast<ModGetFloat>(getFloat)(&destroyed, 4) == 0.0f);
  CHECK(g_seen.calls == 0);
}

// A float or a double result comes back as one, where the entry's type names it.
void a_floating_result_comes_back() {
  use_fakes();
  void* code = icall::bridge<kGetFloat>(reinterpret_cast<void*>(&engine_get_float));
  FakeObject animator{reinterpret_cast<void*>(0xC000)};
  g_seen = {};
  CHECK(reinterpret_cast<ModGetFloat>(code)(&animator, 4) == 4.5f);
  CHECK(g_seen.calls == 1 && g_seen.native == animator.native);
  void* getDouble = icall::bridge<kGetDouble>(reinterpret_cast<void*>(&engine_get_double));
  CHECK(reinterpret_cast<ModGetDouble>(getDouble)(&animator) == 12.25);
}

// A Unity object the engine returns as a GC handle comes back as the managed object behind it, and 0 as null.
void a_handle_result_comes_back_as_its_object() {
  use_fakes();
  void* code = icall::bridge<kLoad>(reinterpret_cast<void*>(&engine_load));
  FakeObject path{nullptr, 2, u"ab"}, bundle{};
  g_handles[0x40] = &bundle;
  g_loadResult = 0x40;
  CHECK(reinterpret_cast<ModLoad>(code)(&path) == &bundle);
  CHECK(g_seen.span.begin == path.chars && g_seen.span.length == 2);
  g_loadResult = 0;
  CHECK(reinterpret_cast<ModLoad>(code)(&path) == nullptr);
}

// A List<T> goes as the engine's own setters pass one: its backing array, that array's length, flags 0, its Count.
void a_list_passes_as_a_list_wrapper() {
  use_fakes();
  void* code = icall::bridge<kSetList>(reinterpret_cast<void*>(&engine_set_list));
  FakeObject cloth{reinterpret_cast<void*>(0xD000)};
  FakeList list{4, 3, {1, 2, 3, 0}};
  g_seen = {};
  reinterpret_cast<ModSetList>(code)(&cloth, &list);
  CHECK(g_seen.calls == 1 && g_seen.native == cloth.native);
  CHECK(g_seen.list.arrayWrapper.data == list.items && g_seen.list.arrayWrapper.size == 4);
  CHECK(g_seen.list.arrayWrapper.updateFlags == 0 && g_seen.list.listSize == 3);
}

// A struct's extern takes `this` first, as it is; its params follow.
void a_structs_this_passes_as_it_is() {
  use_fakes();
  void* code = icall::bridge<kStructCall>(reinterpret_cast<void*>(&engine_struct_call));
  int graph = 0;
  FakeObject name{nullptr, 1, u"g"};
  g_seen = {};
  reinterpret_cast<ModStructCall>(code)(&graph, &name);
  CHECK(g_seen.calls == 1 && g_seen.self == &graph && g_seen.span.begin == name.chars);
}

// An entry has one bridge: giving it another engine function moves that bridge to it.
void one_bridge_per_entry() {
  use_fakes();
  void* first = icall::bridge<kGetFloat>(reinterpret_cast<void*>(&engine_get_float));
  void* again = icall::bridge<kGetFloat>(reinterpret_cast<void*>(&engine_get_float_twice));
  CHECK(again == first);
  FakeObject animator{reinterpret_cast<void*>(0xC000)};
  CHECK(reinterpret_cast<ModGetFloat>(again)(&animator, 3) == 6.0f);
  CHECK(icall::bridge<kLoad>(reinterpret_cast<void*>(&engine_load)) != first);
}

// A managed exception the engine raises unwinds through the bridge to the mod's handler, and the bridge works after.
void an_exception_unwinds_through_the_bridge() {
  use_fakes();
  void* code = icall::bridge<kThrows>(reinterpret_cast<void*>(&engine_throws));
  FakeObject obj{reinterpret_cast<void*>(0xE000)};
  bool caught = false;
  try {
    reinterpret_cast<ModThrows>(code)(&obj);
  } catch (const std::runtime_error& e) {
    caught = std::string_view(e.what()) == "raised";
  }
  CHECK(caught);
  a_floating_result_comes_back();
}

}  // namespace

int main() {
  an_entry_with_nothing_to_convert_is_the_engine_function();
  the_maps_entries_are_bridged_by_lookup();
  each_argument_passes_as_the_engine_declares_it();
  what_cannot_be_passed_is_not_called();
  a_floating_result_comes_back();
  a_handle_result_comes_back_as_its_object();
  a_list_passes_as_a_list_wrapper();
  a_structs_this_passes_as_it_is();
  one_bridge_per_entry();
  an_exception_unwinds_through_the_bridge();
  std::printf(g_failures ? "%d check(s) failed\n" : "all icall bridge tests passed\n", g_failures);
  return g_failures ? 1 : 0;
}
