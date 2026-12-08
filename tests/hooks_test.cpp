// Offline tests for the host's hooks (host/hooks.cpp) on local functions, with the real MinHook:
// chaining, refused repeats, per-mod groups and rolling a group back; hooks by entry over a method's
// twins (host/entry_hooks.cpp), the game API's typed hooks with one chain per body (sdk/api), the
// caller context (host/context.cpp), and native site patches on a code page of this process.
// Run: build\hooks_test.exe
#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <map>
#include <span>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "code_memory.h"
#include "body_stubs.h"
#include "entry_hooks.h"
#include "game_api.h"
#include "hooks.h"
#include "log.h"
#include "mod_api.h"

#include "check.h"

namespace {

using Fn = int (*)(int);

// Distinct bodies, never inlined, so each has its own patchable prologue.
__declspec(noinline) int target(int x) {
  volatile int y = x;
  return y + 1;
}
__declspec(noinline) int other(int x) {
  volatile int y = x;
  return y * 3 + 2;
}

Fn g_origA = nullptr, g_origB = nullptr, g_origC = nullptr, g_origD = nullptr;
__declspec(noinline) int detour_a(int x) { return g_origA(x) * 10; }
__declspec(noinline) int detour_b(int x) { return g_origB(x) + 1000; }
__declspec(noinline) int detour_c(int x) { return g_origC(x) - 7; }
__declspec(noinline) int detour_d(int x) { return g_origD(x) + 500; }

// Calls through a volatile pointer, so the compiler cannot inline or fold the call.
int call(Fn f, int x) {
  Fn volatile through = f;
  return through(x);
}

void* p(Fn f) { return reinterpret_cast<void*>(f); }

std::vector<std::string> g_log;
void capture(const char* line) { g_log.push_back(line); }
bool logged(const char* text) {
  for (const std::string& line : g_log)
    if (line.find(text) != std::string::npos) return true;
  return false;
}

// Twins: the same behaviour at two addresses, as the obfuscator makes them. Every body here differs
// in bytes from every other (its own constant, or the extra volatile zero), so the linker cannot fold
// two of them into one address.
__declspec(noinline) int twin_a(int x) {
  volatile int y = x;
  return y + 11;
}
__declspec(noinline) int twin_b(int x) {
  volatile int y = x;
  volatile int zero = 0;
  return y + zero + 11;
}
__declspec(noinline) int solo_a(int x) {
  volatile int y = x;
  return y + 12;
}
__declspec(noinline) int solo_b(int x) {
  volatile int y = x;
  volatile int zero = 0;
  return y + zero + 12;
}
__declspec(noinline) int folded(int x) {
  volatile int y = x;
  return y + 13;
}

Fn g_origTwin = nullptr, g_origTwin2 = nullptr, g_origSolo = nullptr, g_origSolo2 = nullptr, g_origFolded = nullptr;
__declspec(noinline) int detour_twin(int x) { return g_origTwin(x) * 100; }
__declspec(noinline) int detour_twin2(int x) { return g_origTwin2(x) + 5; }
__declspec(noinline) int detour_solo(int x) { return g_origSolo(x) * 100; }
__declspec(noinline) int detour_solo2(int x) { return g_origSolo2(x) + 7; }
__declspec(noinline) int detour_folded(int x) { return g_origFolded(x) * 100; }

__declspec(noinline) int crowded(int x) {
  volatile int y = x;
  return y + 14;
}
Fn g_origCrowd1 = nullptr, g_origCrowd2 = nullptr;
__declspec(noinline) int detour_crowd1(int x) { return g_origCrowd1(x) * 2; }
__declspec(noinline) int detour_crowd2(int x) { return g_origCrowd2(x) + 300; }

// Reserves every free region within `reach` of `centre` except the granule at `centre`, as a game's
// own reservations can fill the memory around wherever an unhinted allocation lands.
std::vector<void*> crowd_around(uintptr_t centre, uintptr_t reach) {
  SYSTEM_INFO system{};
  GetSystemInfo(&system);
  const uintptr_t granule = system.dwAllocationGranularity;
  std::vector<void*> taken;
  const uintptr_t begin = centre > reach ? centre - reach : granule, end = centre + reach;
  for (uintptr_t at = begin; at < end;) {
    MEMORY_BASIC_INFORMATION region{};
    if (!VirtualQuery(reinterpret_cast<void*>(at), &region, sizeof region)) break;
    const auto base = reinterpret_cast<uintptr_t>(region.BaseAddress);
    const uintptr_t top = std::min(base + region.RegionSize, end);
    if (region.State == MEM_FREE) {
      // Granule-aligned pieces of the free region, around the kept granule.
      uintptr_t from = (std::max(base, at) + granule - 1) & ~(granule - 1);
      for (const auto [lo, hi] : {std::pair{from, std::min(top, centre)}, std::pair{std::max(from, centre + granule), top}}) {
        const uintptr_t size = hi > lo ? (hi - lo) & ~(granule - 1) : 0;
        if (size)
          if (void* r = VirtualAlloc(reinterpret_cast<void*>(lo), size, MEM_RESERVE, PAGE_NOACCESS)) taken.push_back(r);
      }
    }
    at = top;
  }
  return taken;
}

// The game's address space can be full for a gigabyte around where an unhinted allocation lands.
// A chained hook makes MinHook patch the earlier link's relay, and MinHook places its trampoline
// within 1 GB of what it patches, so the relays sit near the game function they serve: chaining
// works however crowded the rest of the address space is.
void chained_hook_survives_a_crowded_heap() {
  g_log.clear();
  void* probe = VirtualAlloc(nullptr, 0x10000, MEM_RESERVE, PAGE_NOACCESS);
  CHECK(probe != nullptr);
  VirtualFree(probe, 0, MEM_RELEASE);
  constexpr uintptr_t kMinHookReach = 0x40000000;  // MinHook's MAX_MEMORY_RANGE
  const std::vector<void*> crowd = crowd_around(reinterpret_cast<uintptr_t>(probe), kMinHookReach + 0x10000000);
  const size_t before = pm::hooks::mark();
  pm::hooks::begin_group();
  const bool first = pm::hooks::create(p(crowded), p(detour_crowd1), reinterpret_cast<void**>(&g_origCrowd1), "crowd 1");
  const bool second = pm::hooks::create(p(crowded), p(detour_crowd2), reinterpret_cast<void**>(&g_origCrowd2), "crowd 2");
  for (void* r : crowd) VirtualFree(r, 0, MEM_RELEASE);
  CHECK(first && second);
  CHECK(!logged("MH_ERROR_MEMORY_ALLOC"));
  // The chained link's relay is within MinHook's reach of the function it serves.
  void* relay = nullptr;
  for (const std::string& line : g_log)
    if (const size_t at = line.find("its relay at "); at != std::string::npos)
      sscanf_s(line.c_str() + at + 13, "%p", &relay);
  CHECK(relay != nullptr);
  const auto gap = reinterpret_cast<intptr_t>(relay) - reinterpret_cast<intptr_t>(p(crowded));
  CHECK(gap > -static_cast<intptr_t>(kMinHookReach) && gap < static_cast<intptr_t>(kMinHookReach));
  CHECK(pm::hooks::enable_all());
  CHECK(call(crowded, 1) == 330);  // crowd 2 runs first and reaches crowd 1
  pm::hooks::rollback_to(before);
  CHECK(call(crowded, 1) == 15);
}

bool hook_entry(Fn canonical, std::initializer_list<void*> twins, Fn detour, Fn* original, const char* name, bool all) {
  const std::vector<void*> list(twins);
  return pm::entry_hooks::hook(p(canonical), std::span<void* const>(list), p(detour),
                               reinterpret_cast<void**>(original), name, all);
}

void twin_calls_reach_detour() {
  CHECK(p(twin_a) != p(twin_b));
  CHECK(hook_entry(twin_a, {p(twin_b)}, detour_twin, &g_origTwin, "twin", true));
  CHECK(pm::hooks::enable_all());
  CHECK(call(twin_a, 1) == 1200);
  CHECK(call(twin_b, 1) == 1200);  // entered through the twin, continued on the canonical chain
}

// A second detour on the same entry chains ahead of the first on every twin, and rolls back cleanly.
void second_hook_chains_on_twins() {
  const size_t before = pm::hooks::mark();
  CHECK(hook_entry(twin_a, {p(twin_b)}, detour_twin2, &g_origTwin2, "twin 2", true));
  CHECK(pm::hooks::enable_all());
  CHECK(g_origTwin2 != nullptr);
  CHECK(call(twin_a, 1) == 1205);
  CHECK(call(twin_b, 1) == 1205);
  pm::hooks::rollback_to(before);
  CHECK(call(twin_a, 1) == 1200);
  CHECK(call(twin_b, 1) == 1200);
}

// CanonicalOnly hooks stay on the canonical body, and a second one chains ahead of the first.
void canonical_only_leaves_twin() {
  CHECK(hook_entry(solo_a, {p(solo_b)}, detour_solo, &g_origSolo, "solo", false));
  CHECK(pm::hooks::enable_all());
  CHECK(call(solo_a, 1) == 1300);
  CHECK(call(solo_b, 1) == 13);
  CHECK(hook_entry(solo_a, {p(solo_b)}, detour_solo2, &g_origSolo2, "solo 2", false));
  CHECK(pm::hooks::enable_all());
  CHECK(call(solo_a, 1) == 1307);
  CHECK(call(solo_b, 1) == 13);
}

void folded_twin_hooked_once() {
  g_log.clear();
  const size_t before = pm::hooks::mark();
  CHECK(hook_entry(folded, {p(folded), p(folded)}, detour_folded, &g_origFolded, "folded", true));
  CHECK(pm::hooks::mark() - before == 1);
  CHECK(!logged("already hooked"));
  CHECK(pm::hooks::enable_all());
  CHECK(call(folded, 1) == 1400);
}

// One chain per body. A method's two bodies, with the game's convention (its MethodInfo comes last),
// and what ran for a call, in order: the detours by name, then the body that ran ("A" or "B").
std::string g_trace;
void step(const char* name) {
  if (!g_trace.empty()) g_trace += ' ';
  g_trace += name;
}

using GameFn = int (*)(int, const void*);
__declspec(noinline) int body_a(int x, const void*) {
  step("A");
  volatile int y = x;
  return y + 21;
}
__declspec(noinline) int body_b(int x, const void*) {
  step("B");
  volatile int y = x;
  volatile int zero = 0;
  return y + zero + 21;
}

// What a call entering through `body` ran.
std::string trace(GameFn body) {
  g_trace.clear();
  GameFn volatile through = body;
  CHECK(through(1, nullptr) == 22);
  return g_trace;
}

// Two mods' game API on the same method: each declares its own entry for it, so each has its own
// typed hook, as two mod DLLs do.
constexpr pm::sdk::EntryDesc kTwinMod1{.key = "Test.Twin", .kind = pm::sdk::Kind::Method};
constexpr pm::sdk::EntryDesc kTwinMod2{.key = "Test.Twin", .kind = pm::sdk::Kind::Method};
constexpr pm::api::Method<kTwinMod1, int(int)> TwinMod1{};
constexpr pm::api::Method<kTwinMod2, int(int)> TwinMod2{};
int d1(pm::api::Original<TwinMod1> original, int x) {
  step("D1");
  return original(x);
}
int d2(pm::api::Original<TwinMod2> original, int x) {
  step("D2");
  return original(x);
}

// An unmigrated mod's raw hook on one body, and a 2.0 mod's hook_entry: plain detours, each with
// one `original`.
GameFn g_origRaw = nullptr, g_origLegacy = nullptr;
__declspec(noinline) int raw_detour(int x, const void* method) {
  step("R");
  return g_origRaw(x, method);
}
__declspec(noinline) int legacy_detour(int x, const void* method) {
  step("L");
  return g_origLegacy(x, method);
}
bool raw_on(GameFn body) {
  return pm::hooks::create(reinterpret_cast<void*>(body), reinterpret_cast<void*>(&raw_detour),
                           reinterpret_cast<void**>(&g_origRaw), "raw");
}
bool legacy(bool allTwins) {
  void* const twins[] = {reinterpret_cast<void*>(&body_b)};
  return pm::entry_hooks::hook(reinterpret_cast<void*>(&body_a), twins, reinterpret_cast<void*>(&legacy_detour),
                               reinterpret_cast<void**>(&g_origLegacy), "legacy", allTwins);
}

// The test's host contract: the method entries below, hooked through the host's own per-body hooks.
std::map<std::string, PmGameEntry> g_entries;
std::vector<std::vector<void*>> g_twinLists;
void give(const char* key, void* code, std::vector<void*> twins) {
  std::vector<void*>& list = g_twinLists.emplace_back(std::move(twins));
  PmGameEntry e{};
  e.kind = PM_ENTRY_METHOD;
  e.code = code;
  e.twins = list.data();
  e.twinCount = static_cast<uint32_t>(list.size());
  g_entries[key] = e;
}
const PmGameEntry* test_entry(const char* key) {
  const auto it = g_entries.find(key);
  return it == g_entries.end() ? nullptr : &it->second;
}
bool test_hook_body(const char* key, uint32_t index, void* detour, void** original, const char* name) {
  const PmGameEntry* e = test_entry(key);
  return e && pm::entry_hooks::hook_body(e->code, {e->twins, e->twinCount}, index, detour, original, name);
}
bool test_hook_every_body(const char* key, void* detour, void** original, const char* name, bool all) {
  const PmGameEntry* e = test_entry(key);
  return e && pm::entry_hooks::hook_every_body(e->code, {e->twins, e->twinCount}, detour, original, name, all);
}
uint32_t test_body_count(const char* key) {
  const PmGameEntry* e = test_entry(key);
  return e ? static_cast<uint32_t>(pm::entry_hooks::bodies(e->code, {e->twins, e->twinCount}).size()) : 0;
}
void test_log(const char* line) { PM_LOG("%s", line); }
bool test_enable() { return pm::hooks::enable_all(); }

PmHostApi test_host() {
  PmHostApi host{};
  host.version = PMMOD_API_VERSION;
  host.log = &test_log;
  host.enable_hooks = &test_enable;
  host.game_entry = &test_entry;
  host.hook_body = &test_hook_body;
  host.body_count = &test_body_count;
  host.hook_every_body = &test_hook_every_body;
  host.body_original = &pm::body_stubs::current;
  return host;
}

// Twins A and B with different chains: an all-twins hook D1, then a CanonicalOnly hook D2 on A. A
// call through B runs D1 and then B's own code; a call through A runs D2, then D1, then A's code.
void original_follows_the_entered_body() {
  const size_t before = pm::hooks::mark();
  CHECK(pm::api::hook<TwinMod1>(&d1, "d1", pm::api::Twins::All));
  CHECK(pm::api::hook<TwinMod2>(&d2, "d2", pm::api::Twins::CanonicalOnly));
  CHECK(pm::hooks::enable_all());
  CHECK(trace(&body_b) == "D1 B");
  CHECK(trace(&body_a) == "D2 D1 A");
  pm::hooks::rollback_to(before);
  CHECK(trace(&body_a) == "A");
  CHECK(trace(&body_b) == "B");
}

// Hooks with different twin policies coexist on one method in either order, typed or not: a hook on
// one body never runs for a call that entered through another.
void mixed_policies_now_coexist() {
  const size_t before = pm::hooks::mark();
  CHECK(pm::api::hook<TwinMod2>(&d2, "d2", pm::api::Twins::CanonicalOnly));
  CHECK(pm::api::hook<TwinMod1>(&d1, "d1", pm::api::Twins::All));
  CHECK(pm::hooks::enable_all());
  CHECK(trace(&body_a) == "D1 D2 A");
  CHECK(trace(&body_b) == "D1 B");
  pm::hooks::rollback_to(before);

  // A 2.0 mod's all-twins hook_entry, then a CanonicalOnly hook. Its one detour runs on both
  // bodies and continues on the canonical chain (the limit hook_entry documents), yet D2 stays on A.
  CHECK(legacy(true));
  CHECK(pm::api::hook<TwinMod2>(&d2, "d2", pm::api::Twins::CanonicalOnly));
  CHECK(pm::hooks::enable_all());
  CHECK(trace(&body_a) == "D2 L A");
  CHECK(trace(&body_b) == "L A");
  pm::hooks::rollback_to(before);

  // A CanonicalOnly hook_entry, then an all-twins hook.
  CHECK(legacy(false));
  CHECK(pm::api::hook<TwinMod1>(&d1, "d1", pm::api::Twins::All));
  CHECK(pm::hooks::enable_all());
  CHECK(trace(&body_a) == "D1 L A");
  CHECK(trace(&body_b) == "D1 B");
  pm::hooks::rollback_to(before);

  // An all-twins hook, then an all-twins hook_entry over it: the entry's detour leads on both.
  CHECK(pm::api::hook<TwinMod1>(&d1, "d1", pm::api::Twins::All));
  CHECK(legacy(true));
  CHECK(pm::hooks::enable_all());
  CHECK(trace(&body_a) == "L D1 A");
  CHECK(trace(&body_b) == "L D1 A");
  pm::hooks::rollback_to(before);
  CHECK(trace(&body_a) == "A" && trace(&body_b) == "B");
}

// A raw hook on a twin, before or after an all-twins hook, joins that twin's chain alone.
void raw_create_on_a_twin() {
  const size_t before = pm::hooks::mark();
  CHECK(raw_on(&body_b));
  CHECK(pm::api::hook<TwinMod1>(&d1, "d1", pm::api::Twins::All));
  CHECK(pm::hooks::enable_all());
  CHECK(trace(&body_a) == "D1 A");
  CHECK(trace(&body_b) == "D1 R B");
  pm::hooks::rollback_to(before);

  CHECK(pm::api::hook<TwinMod1>(&d1, "d1", pm::api::Twins::All));
  CHECK(raw_on(&body_b));
  CHECK(pm::hooks::enable_all());
  CHECK(trace(&body_a) == "D1 A");
  CHECK(trace(&body_b) == "R D1 B");
  pm::hooks::rollback_to(before);
  CHECK(trace(&body_a) == "A" && trace(&body_b) == "B");
}

// One mod hooks a method once: a second typed hook on it is refused and the first keeps its detour.
int d1_again(pm::api::Original<TwinMod1> original, int x) {
  step("D1 again");
  return original(x);
}
void second_typed_hook_refused() {
  const size_t before = pm::hooks::mark();
  CHECK(pm::api::hook<TwinMod1>(&d1, "d1", pm::api::Twins::CanonicalOnly));
  CHECK(!pm::api::hook<TwinMod1>(&d1_again, "d1 again", pm::api::Twins::All));
  CHECK(pm::hooks::mark() - before == 1);
  CHECK(pm::hooks::enable_all());
  CHECK(trace(&body_a) == "D1 A");
  CHECK(trace(&body_b) == "B");
  pm::hooks::rollback_to(before);
}

// A method with many bodies, as the obfuscator makes them (the game has methods with 25): twelve
// real functions, each a body of its own, which the one detour serves through the host's stubs.
template <int N>
__declspec(noinline) int many_body(int x, const void*) {
  static const char name[] = {'M', static_cast<char>('a' + N), 0};  // a different string each: no two fold
  step(name);
  volatile int y = x;
  return y + 23;
}
constexpr int kManyBodies = 12;
template <int... N>
std::vector<GameFn> many_bodies(std::integer_sequence<int, N...>) {
  return {&many_body<N>...};
}
const std::vector<GameFn>& many() {
  static const std::vector<GameFn> bodies = many_bodies(std::make_integer_sequence<int, kManyBodies>{});
  return bodies;
}
std::vector<void*> many_twins() {
  std::vector<void*> twins;
  for (size_t i = 1; i < many().size(); ++i) twins.push_back(reinterpret_cast<void*>(many()[i]));
  return twins;
}
constexpr pm::sdk::EntryDesc kMany{.key = "Test.Many", .kind = pm::sdk::Kind::Method};
constexpr pm::api::Method<kMany, int(int)> Many{};
int many_detour(pm::api::Original<Many> original, int x) {
  step("DM");
  return original(x);
}
constexpr pm::sdk::EntryDesc kMany2{.key = "Test.Many", .kind = pm::sdk::Kind::Method};
constexpr pm::api::Method<kMany2, int(int)> Many2{};
int many2_detour(pm::api::Original<Many2> original, int x) {
  step("DN");
  return original(x);
}
std::string many_trace(size_t body) {
  g_trace.clear();
  GameFn volatile through = many()[body];
  CHECK(through(1, nullptr) == 24);
  return g_trace;
}
std::string body_name(size_t body) { return std::string("M") + static_cast<char>('a' + body); }

// Every body is hooked with the one detour, and each call continues on the chain of the body it came
// in through: another mod's hook on one body runs only for calls through that body.
void many_bodies_share_one_detour() {
  const size_t before = pm::hooks::mark();
  CHECK(pm::api::hook<Many>(&many_detour, "many", pm::api::Twins::All));
  CHECK(pm::hooks::mark() - before == static_cast<size_t>(kManyBodies));
  CHECK(pm::api::hook<Many2>(&many2_detour, "many 2", pm::api::Twins::CanonicalOnly));
  CHECK(pm::hooks::enable_all());
  CHECK(many_trace(0) == "DN DM Ma");
  for (size_t i = 1; i < many().size(); ++i) CHECK(many_trace(i) == "DM " + body_name(i));
  // Outside a detour, below_hook continues under this mod's hook on body 0.
  g_trace.clear();
  CHECK(pm::api::below_hook<Many>()(1) == 24 && g_trace == "Ma");
  pm::hooks::rollback_to(before);
  for (size_t i = 0; i < many().size(); ++i) CHECK(many_trace(i) == body_name(i));
  // Hooked again after the rollback, through the same stubs.
  CHECK(pm::api::hook<Many>(&many_detour, "many again", pm::api::Twins::All));
  CHECK(pm::hooks::enable_all());
  CHECK(many_trace(7) == "DM Mh");
  // A thread other than the one that hooked reaches each body's own chain too.
  std::string elsewhere;
  std::thread([&] { elsewhere = many_trace(3); }).join();
  CHECK(elsewhere == "DM Md");
  pm::hooks::rollback_to(before);
}

// A typed hook that the host refuses on a later body hooks nothing: the bodies hooked before it are
// removed again, so the method runs as if nothing were hooked.
__declspec(noinline) int partial_body(int x, const void*) {
  step("P");
  volatile int y = x;
  return y + 25;
}
constexpr pm::sdk::EntryDesc kPartial{.key = "Test.Partial", .kind = pm::sdk::Kind::Method};
constexpr pm::api::Method<kPartial, int(int)> Partial{};
int partial_detour(pm::api::Original<Partial> original, int x) {
  step("DP");
  return original(x);
}
// A twin MinHook cannot hook: a 1-byte `ret` with no padding after or before it to patch.
void* unhookable_twin() {
  static void* code = [] {
    auto* page = static_cast<uint8_t*>(VirtualAlloc(nullptr, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    if (!page) return static_cast<void*>(nullptr);
    for (int i = 0; i < 32; ++i) page[i] = 0x41;  // not padding (0x00, 0x90 or 0xCC)
    page[16] = 0xC3;
    DWORD old = 0;
    VirtualProtect(page, 0x1000, PAGE_EXECUTE_READ, &old);
    return static_cast<void*>(page + 16);
  }();
  return code;
}

void refused_body_hooks_nothing() {
  g_log.clear();
  const size_t before = pm::hooks::mark();
  CHECK(!pm::api::hook<Partial>(&partial_detour, "partial", pm::api::Twins::All));
  CHECK(pm::hooks::mark() == before);
  CHECK(logged("removed 1 hook(s)"));
  CHECK(pm::hooks::enable_all());
  g_trace.clear();
  GameFn volatile through = &partial_body;
  CHECK(through(1, nullptr) == 26 && g_trace == "P");
}

// The mods restart: every per-body hook since the mark goes, newest first, and each body's chain is
// as it was, with the host's own hook made before the mark still in place. The mods hook again.
GameFn g_origHost = nullptr;
__declspec(noinline) int host_detour(int x, const void* method) {
  step("H");
  return g_origHost(x, method);
}
void rollback_per_body() {
  CHECK(pm::hooks::create(reinterpret_cast<void*>(&body_a), reinterpret_cast<void*>(&host_detour),
                          reinterpret_cast<void**>(&g_origHost), "host"));
  CHECK(pm::hooks::enable_all());
  const size_t beforeMods = pm::hooks::mark();
  pm::hooks::begin_group();
  CHECK(pm::api::hook<TwinMod1>(&d1, "d1", pm::api::Twins::All));
  CHECK(pm::api::hook<TwinMod2>(&d2, "d2", pm::api::Twins::CanonicalOnly));
  CHECK(raw_on(&body_b));
  CHECK(legacy(true));
  CHECK(pm::hooks::enable_all());
  CHECK(trace(&body_a) == "L D2 D1 H A");
  CHECK(trace(&body_b) == "L D2 D1 H A");  // hook_entry's detour continues on the canonical chain
  g_log.clear();
  pm::hooks::rollback_to(beforeMods);
  CHECK(logged("removed 6 hook(s)"));
  CHECK(trace(&body_a) == "H A");
  CHECK(trace(&body_b) == "B");
  pm::hooks::begin_group();
  CHECK(pm::api::hook<TwinMod1>(&d1, "d1 restarted", pm::api::Twins::All));
  CHECK(raw_on(&body_b));
  CHECK(pm::hooks::enable_all());
  CHECK(trace(&body_a) == "D1 H A");
  CHECK(trace(&body_b) == "R D1 B");
  pm::hooks::rollback_to(beforeMods);
  CHECK(trace(&body_a) == "H A" && trace(&body_b) == "B");
}

// The caller context, on a tracked test method with a twin (the game's convention: its MethodInfo
// comes last).
constexpr pm::sdk::EntryDesc kTestF{.key = "Test.F", .kind = pm::sdk::Kind::Method};
constexpr pm::api::Method<kTestF, int(int)> TestF{};
constexpr pm::sdk::EntryDesc kTestMany{.key = "Test.ManyTracked", .kind = pm::sdk::Kind::Method};
constexpr pm::api::Method<kTestMany, int(int)> TestMany{};

int g_depthInside = -1, g_depthElsewhere = -1;
__declspec(noinline) int tracked(int x, const void*) {
  g_depthInside = pm::context::depth("Test.F");
  std::thread([] { g_depthElsewhere = pm::context::depth("Test.F"); }).join();
  if (x < 0) throw std::runtime_error("thrown inside the tracked method");
  volatile int y = x;
  return y + 1;
}
__declspec(noinline) int tracked_twin(int x, const void*) {
  g_depthInside = pm::context::depth("Test.F");
  volatile int y = x;
  volatile int zero = 0;
  return y + zero + 1;
}
int call_tracked(GameFn body, int x) {
  GameFn volatile through = body;
  return through(x, nullptr);
}

const PmGameEntry* fake_lookup(const char* key) {
  static void* const twins[] = {reinterpret_cast<void*>(&tracked_twin)};
  static PmGameEntry entry{};
  entry.kind = PM_ENTRY_METHOD;
  entry.code = reinterpret_cast<void*>(&tracked);
  entry.twins = twins;
  entry.twinCount = 1;
  static const std::vector<void*> many = many_twins();
  static PmGameEntry manyEntry{};
  manyEntry.kind = PM_ENTRY_METHOD;
  manyEntry.code = reinterpret_cast<void*>(::many()[0]);
  manyEntry.twins = many.data();
  manyEntry.twinCount = static_cast<uint32_t>(many.size());
  if (std::string(key) == "Test.F") return &entry;
  if (std::string(key) == "Test.ManyTracked") return &manyEntry;
  return nullptr;
}

void tracking_counts_every_body() {
  CHECK(pm::context::depth("Test.F") == 0);
  pm::context::track<TestF>();
  pm::context::track<TestMany>();
  g_log.clear();
  const size_t before = pm::hooks::mark();
  CHECK(pm::context::tracking_failed("Test.F"));  // not installed yet
  CHECK(pm::context::install(&fake_lookup));
  CHECK(!pm::context::tracking_failed("Test.F"));
  CHECK(!pm::context::tracking_failed("Test.ManyTracked"));  // any number of bodies
  CHECK(!pm::context::tracking_failed("Test.Untracked"));    // not one the host tracks
  CHECK(!pm::context::tracking_failed(nullptr));
  CHECK(pm::hooks::mark() - before == 2 + static_cast<size_t>(kManyBodies));  // one hook per body of each
  CHECK(pm::hooks::enable_all());
  for (size_t i = 0; i < many().size(); ++i) CHECK(many_trace(i) == body_name(i));  // tracked, and each body runs
  CHECK(call_tracked(&tracked, 1) == 2);
  CHECK(g_depthInside == 1);
  CHECK(g_depthElsewhere == 0);  // another thread never sees this one's depth
  CHECK(pm::context::depth("Test.F") == 0);
  g_depthInside = -1;
  CHECK(call_tracked(&tracked_twin, 1) == 2);
  CHECK(g_depthInside == 1);  // entered through the twin, counted all the same
  CHECK(pm::context::depth("Test.F") == 0);
  g_depthInside = -1;
  bool caught = false;
  try {
    call_tracked(&tracked, -1);
  } catch (const std::runtime_error&) {
    caught = true;
  }
  CHECK(caught);
  CHECK(g_depthInside == 1);
  CHECK(pm::context::depth("Test.F") == 0);  // the exception unwound through the counter
  CHECK(pm::context::depth("Test.Untracked") == 0);
}

// The host contract's abandon_ghost_spawn: outside a running GhostController.Spawn it does nothing; under one it
// raises, and the unwind lowers the spawn's depth again.
int g_raised = 0;
void raise_for_test() {
  ++g_raised;
  throw std::runtime_error("abandoned");
}
__declspec(noinline) int spawn_body(int x, const void*) {
  volatile int y = x;
  pm::context::abandon_ghost_spawn(&raise_for_test);
  return y + 2;
}
const PmGameEntry* spawn_lookup(const char* key) {
  static PmGameEntry spawn{};
  spawn.kind = PM_ENTRY_METHOD;
  spawn.code = reinterpret_cast<void*>(&spawn_body);
  return std::string(key) == "GhostController.Spawn" ? &spawn : fake_lookup(key);
}

void abandon_raises_only_under_the_spawn() {
  g_raised = 0;
  CHECK(!pm::context::abandon_ghost_spawn(&raise_for_test));  // no spawn running: nothing raised
  CHECK(g_raised == 0);
  CHECK(pm::context::install(&spawn_lookup));
  CHECK(pm::hooks::enable_all());
  bool caught = false;
  try {
    call_tracked(&spawn_body, 1);
  } catch (const std::runtime_error&) {
    caught = true;
  }
  CHECK(caught && g_raised == 1);
  CHECK(pm::context::depth("GhostController.Spawn") == 0);
  CHECK(!pm::context::abandon_ghost_spawn(&raise_for_test));
}

// A native site in a real code page of this process: `mov eax, 5; nop dword ptr [rax]; ret`. A
// patch replaces its first two instructions (8 bytes, like the site the host's steering used to patch)
// a stub, `mov eax, 7`, after which the host's jump back resumes at the `ret`.
constexpr uint8_t kSiteCode[] = {0xB8, 0x05, 0x00, 0x00, 0x00, 0x0F, 0x1F, 0x00, 0xC3};
constexpr uint8_t kStub[] = {0xB8, 0x07, 0x00, 0x00, 0x00};

uint8_t* site_code() {
  static uint8_t* const code = [] {
    auto* page = static_cast<uint8_t*>(VirtualAlloc(nullptr, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    if (!page) return page;
    std::memcpy(page, kSiteCode, sizeof kSiteCode);
    DWORD old = 0;
    VirtualProtect(page, 0x1000, PAGE_EXECUTE_READ, &old);
    return page;
  }();
  return code;
}
int run_site() {
  int (*volatile through)() = reinterpret_cast<int (*)()>(site_code());
  return through();
}
bool site_intact() { return std::memcmp(site_code(), kSiteCode, sizeof kSiteCode) == 0; }
bool patch(const uint8_t* expected, size_t size, void** page) {
  return pm::hooks::patch_site(site_code(), expected, size, kStub, sizeof kStub, page, "test site");
}

// Bytes other than the expected ones are never overwritten: the patch is refused, nothing is
// written, and the log says why. So are bytes that are not whole instructions (the jump back would
// land inside one) and fewer than a jump takes.
void changed_bytes_refuse_the_patch() {
  g_log.clear();
  const size_t before = pm::hooks::mark();
  uint8_t other[8];
  std::memcpy(other, kSiteCode, sizeof other);
  other[1] = 0x06;  // another build: mov eax, 6
  void* page = &g_log;
  CHECK(!patch(other, sizeof other, &page));
  CHECK(page == nullptr);
  CHECK(site_intact() && run_site() == 5);
  CHECK(pm::hooks::mark() == before);
  CHECK(logged("hooks: test site: the 8 bytes at"));
  CHECK(logged("differ from the expected ones; nothing was written"));

  CHECK(!patch(kSiteCode, 6, &page) && page == nullptr);
  CHECK(logged("hooks: test site: the expected bytes are not whole instructions; nothing was written"));
  CHECK(!patch(kSiteCode, 4, &page));
  CHECK(logged("hooks: test site: a patch replaces 5 to 32 bytes, not 4; nothing was written"));
  CHECK(site_intact() && pm::hooks::mark() == before);
}

// patch_site still works as the contract says, on bytes of the same shape as the crowd steering
// instruction the host used to patch (steering is a detour now; nothing in the host patches a site):
// a whole instruction, restored after. The bytes are the test's own, in that instruction's form.
void patched_bytes_are_restored() {
  static const uint8_t kReplaced[8] = {0x83, 0xBB, 0x34, 0x12, 0x00, 0x00, 0x00, 0x90};  // cmp + nop
  auto* const site = static_cast<uint8_t*>(VirtualAlloc(nullptr, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
  CHECK(site != nullptr);
  if (!site) return;
  std::memcpy(site, kReplaced, sizeof kReplaced);
  site[sizeof kReplaced] = 0xC3;
  DWORD old = 0;
  CHECK(VirtualProtect(site, 0x1000, PAGE_EXECUTE_READ, &old));
  const size_t before = pm::hooks::mark();
  void* page = nullptr;
  CHECK(pm::hooks::patch_site(site, kReplaced, sizeof kReplaced, kStub, sizeof kStub, &page, "test site"));
  CHECK(page != nullptr && site[0] == 0xE9);
  CHECK(pm::hooks::site_patched(site));
  pm::hooks::rollback_to(before);
  CHECK(std::memcmp(site, kReplaced, sizeof kReplaced) == 0);
  CHECK(!pm::hooks::site_patched(site));
  VirtualFree(site, 0, MEM_RELEASE);
}

// No page can be had within rel32 range of the site: the patch is refused and nothing is written.
void no_page_refuses_the_patch() {
  g_log.clear();
  pm::hooks::g_noPageNear = true;
  void* page = &g_log;
  CHECK(!patch(kSiteCode, 8, &page));
  pm::hooks::g_noPageNear = false;
  CHECK(page == nullptr && site_intact() && run_site() == 5);
  CHECK(logged("hooks: test site: no page within rel32 range of"));
}

// A patch belongs to the open group like a hook: it goes when the mod does not start, and with every
// mod's hooks when the mods restart, the site's own bytes written back each time.
void patch_and_rollback() {
  g_log.clear();
  const size_t before = pm::hooks::mark();
  pm::hooks::begin_group();
  void* page = nullptr;
  CHECK(patch(kSiteCode, 8, &page));
  CHECK(page && std::memcmp(page, kStub, sizeof kStub) == 0);
  CHECK(run_site() == 7);
  const intptr_t distance = reinterpret_cast<intptr_t>(page) - reinterpret_cast<intptr_t>(site_code() + 5);
  CHECK(distance >= INT32_MIN && distance <= INT32_MAX);
  CHECK(site_code()[0] == 0xE9 && site_code()[5] == 0x90 && site_code()[7] == 0x90 && site_code()[8] == 0xC3);
  CHECK(pm::hooks::mark() - before == 1);
  CHECK(pm::hooks::enable_all());  // a patch is live as written: enabling leaves it be
  CHECK(run_site() == 7);

  // A second patch on the patched site sees other bytes: refused, and the first stays.
  void* second = nullptr;
  CHECK(!patch(kSiteCode, 8, &second) && second == nullptr && run_site() == 7);

  pm::hooks::rollback_group();
  CHECK(site_intact() && run_site() == 5 && pm::hooks::mark() == before);

  pm::hooks::begin_group();
  CHECK(patch(kSiteCode, 8, &page) && run_site() == 7);
  pm::hooks::rollback_to(before);
  CHECK(site_intact() && run_site() == 5 && pm::hooks::mark() == before);
  CHECK(logged("hooks: restored the 8 bytes at"));
}

// Another thread runs the site the whole time it is patched and restored: every call it makes
// returns 5 or 7, never a torn instruction, and it sees the stub once the patch is in.
std::atomic<bool> g_spin{false};
std::atomic<long> g_spinCalls{0}, g_spinSevens{0}, g_spinWrong{0};
void spin() {
  while (g_spin.load()) {
    const int v = run_site();
    ++g_spinCalls;
    if (v == 7) ++g_spinSevens;
    else if (v != 5) ++g_spinWrong;
  }
}

void patch_while_a_thread_runs_the_site() {
  g_spin = true;
  std::thread worker(spin);
  while (g_spinCalls.load() < 1000) std::this_thread::yield();
  const size_t before = pm::hooks::mark();
  void* page = nullptr;
  for (int round = 0; round < 5; ++round) {
    pm::hooks::begin_group();
    const bool patched = patch(kSiteCode, 8, &page);
    CHECK(patched);
    if (patched) {  // the worker runs the stub
      const long sevens = g_spinSevens.load();
      const ULONGLONG deadline = GetTickCount64() + 5000;
      while (g_spinSevens.load() < sevens + 100 && GetTickCount64() < deadline) std::this_thread::yield();
      CHECK(g_spinSevens.load() >= sevens + 100);
    }
    pm::hooks::rollback_to(before);
    CHECK(site_intact());
  }
  g_spin = false;
  worker.join();
  CHECK(g_spinWrong.load() == 0);
  CHECK(pm::hooks::mark() == before);
}

// A thread stopped inside the bytes a patch replaces would resume in the middle of the jump: the
// patch is refused, after its retries, and nothing is written. The thread is parked there by hand.
void parked() {
  for (;;) Sleep(1000);
}
void thread_inside_the_site_refuses_the_patch() {
  g_log.clear();
  std::thread parker(parked);
  const HANDLE thread = parker.native_handle();
  CHECK(SuspendThread(thread) != static_cast<DWORD>(-1));
  alignas(16) CONTEXT saved{};
  saved.ContextFlags = CONTEXT_CONTROL;
  CHECK(GetThreadContext(thread, &saved));
  CONTEXT inside = saved;
  inside.Rip = reinterpret_cast<DWORD64>(site_code() + 5);  // the nop after `mov eax, 5`
  CHECK(SetThreadContext(thread, &inside));

  const size_t before = pm::hooks::mark();
  void* page = &g_log;
  CHECK(!patch(kSiteCode, 8, &page));
  CHECK(page == nullptr && site_intact() && pm::hooks::mark() == before);
  CHECK(logged("hooks: test site: another thread kept stopping inside the bytes at"));
  CHECK(logged("; nothing was written"));

  // Parked at the site's first byte, the thread is between instructions: the patch goes ahead.
  inside.Rip = reinterpret_cast<DWORD64>(site_code());
  CHECK(SetThreadContext(thread, &inside));
  pm::hooks::begin_group();
  CHECK(patch(kSiteCode, 8, &page));
  pm::hooks::rollback_to(before);
  CHECK(site_intact());

  CHECK(SetThreadContext(thread, &saved));
  CHECK(ResumeThread(thread) != static_cast<DWORD>(-1));
  parker.detach();  // it sleeps until the process ends
}

int not_a_detour();

// A write back refused because a thread is stopped inside the site leaves the patch in place and
// recorded, so nothing can hook over it and the next rollback writes the bytes back.
void refused_restore_keeps_the_patch() {
  g_log.clear();
  const size_t before = pm::hooks::mark();
  pm::hooks::begin_group();
  void* page = nullptr;
  CHECK(patch(kSiteCode, 8, &page));

  std::thread parker(parked);
  const HANDLE thread = parker.native_handle();
  CHECK(SuspendThread(thread) != static_cast<DWORD>(-1));
  alignas(16) CONTEXT saved{};
  saved.ContextFlags = CONTEXT_CONTROL;
  CHECK(GetThreadContext(thread, &saved));
  CONTEXT inside = saved;
  inside.Rip = reinterpret_cast<DWORD64>(site_code() + 5);  // in the patch's nops
  CHECK(SetThreadContext(thread, &inside));

  pm::hooks::rollback_to(before);
  CHECK(pm::hooks::mark() - before == 1);  // still recorded
  CHECK(site_code()[0] == 0xE9 && !site_intact());
  CHECK(logged("hooks: restoring a site: another thread kept stopping inside the bytes at"));
  CHECK(logged("hooks: removed 0 hook(s); 1 site patch(es) stay in place"));
  void* original = nullptr;
  CHECK(!pm::hooks::create(site_code(), reinterpret_cast<void*>(&not_a_detour), &original, "over the kept patch"));

  CHECK(SetThreadContext(thread, &saved));
  CHECK(ResumeThread(thread) != static_cast<DWORD>(-1));
  parker.detach();  // it sleeps until the process ends

  pm::hooks::rollback_to(before);
  CHECK(site_intact() && run_site() == 5 && pm::hooks::mark() == before);
  CHECK(logged("hooks: restored the 8 bytes at"));
}

// A hook whose patch may write into a live site patch is refused, as a patch near a hook is: MinHook
// writes 5 bytes at its target, or also the 5 before it.
int not_a_detour() { return 0; }
void hook_inside_a_site_patch_refused() {
  g_log.clear();
  const size_t before = pm::hooks::mark();
  pm::hooks::begin_group();
  void* page = nullptr;
  CHECK(patch(kSiteCode, 8, &page));
  void* original = nullptr;
  for (const size_t offset : {0, 3, 7, 8, 12}) {  // 8 and 12: just after the site, within patch-above reach
    CHECK(!pm::hooks::create(site_code() + offset, reinterpret_cast<void*>(&not_a_detour), &original, "in the site"));
  }
  CHECK(logged("hooks: in the site at"));
  CHECK(logged("is inside a site patch; nothing hooked"));
  CHECK(pm::hooks::mark() - before == 1);
  pm::hooks::rollback_to(before);
  CHECK(site_intact());
}

// A site under a hook, created and not yet enabled, is refused as one already patched: the hook's
// own patch would write over the jump once enabled.
void patch_over_a_hook_refused() {
  g_log.clear();
  const size_t before = pm::hooks::mark();
  pm::hooks::begin_group();
  void* original = nullptr;
  CHECK(pm::hooks::create(site_code(), reinterpret_cast<void*>(&not_a_detour), &original, "on the site"));
  void* page = &g_log;
  CHECK(!patch(kSiteCode, 8, &page));
  CHECK(page == nullptr && site_intact() && pm::hooks::mark() - before == 1);
  CHECK(logged("hooks: test site: the site at"));
  CHECK(logged("is already patched or hooked; nothing was written"));
  pm::hooks::rollback_to(before);
  CHECK(site_intact() && run_site() == 5 && pm::hooks::mark() == before);
}

// The host's shutdown writes the site's bytes back before it disables the hooks: restore_sites
// restores every patch in place and leaves the hooks as they are. A second call finds nothing to do.
void restore_sites_writes_the_bytes_back() {
  g_log.clear();
  const size_t before = pm::hooks::mark();
  pm::hooks::begin_group();
  void* page = nullptr;
  CHECK(patch(kSiteCode, 8, &page) && run_site() == 7);
  pm::hooks::restore_sites();
  CHECK(site_intact() && run_site() == 5);
  CHECK(logged("hooks: restored the 8 bytes at"));
  CHECK(call(target, 1) == 13);  // the hooks still run
  g_log.clear();
  pm::hooks::restore_sites();
  CHECK(site_intact() && !logged("hooks: restored"));
  pm::hooks::rollback_to(before);
  CHECK(site_intact() && pm::hooks::mark() == before);
}

// Code that cannot be read is not readable code: an execute-only page fails, as does a guard page.
void execute_only_is_not_readable() {
  auto* page = static_cast<uint8_t*>(VirtualAlloc(nullptr, 0x2000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
  CHECK(page != nullptr);
  if (!page) return;
  DWORD old = 0;
  CHECK(VirtualProtect(page, 0x1000, PAGE_EXECUTE_READ, &old));
  CHECK(VirtualProtect(page + 0x1000, 0x1000, PAGE_EXECUTE, &old));
  CHECK(pm::host::readable_code(page, 0x1000));
  CHECK(!pm::host::readable_code(page + 0x1000, 0x10));
  CHECK(!pm::host::readable_code(page + 0xFF8, 0x10));  // the second page of two
  CHECK(VirtualProtect(page, 0x1000, PAGE_EXECUTE_READ | PAGE_GUARD, &old));
  CHECK(!pm::host::readable_code(page, 0x10));
  VirtualFree(page, 0, MEM_RELEASE);
}

}  // namespace

int main() {
  using namespace pm::hooks;
  // The game's process has used up the TEB's 64 thread-local slots before the host loads (slot 95 was
  // the host's in a live run): take them all here too, so the stubs are made in the same condition.
  for (int i = 0; i < TLS_MINIMUM_AVAILABLE; ++i) CHECK(TlsAlloc() != TLS_OUT_OF_INDEXES);
  CHECK(init());
  CHECK(call(target, 1) == 2);
  // First, so the host's first relay block is allocated while the heap is crowded.
  pm::log::set_sink(&capture, "");
  chained_hook_survives_a_crowded_heap();

  // The host's own hooks, before any mod group.
  CHECK(create(p(target), p(detour_a), reinterpret_cast<void**>(&g_origA), "a"));
  CHECK(enable_all());
  CHECK(call(target, 1) == 20);
  const size_t beforeMods = mark();

  // A mod hooks the same function: its detour runs first and reaches the earlier one.
  begin_group();
  CHECK(create(p(target), p(detour_b), reinterpret_cast<void**>(&g_origB), "b"));
  CHECK(!create(p(target), p(detour_b), reinterpret_cast<void**>(&g_origB), "b again"));  // refused
  CHECK(create(p(other), p(detour_d), reinterpret_cast<void**>(&g_origD), "d"));
  CHECK(enable_all());
  CHECK(call(target, 1) == 1020);
  CHECK(call(other, 1) == 505);

  // The mod did not start: its hooks go, and the chain is as it was.
  rollback_group();
  CHECK(call(target, 1) == 20);
  CHECK(call(other, 1) == 5);

  // The next mod chains ahead of the host's detour again, and enabling touches only its own group.
  begin_group();
  CHECK(create(p(target), p(detour_c), reinterpret_cast<void**>(&g_origC), "c"));
  CHECK(call(target, 1) == 20);  // created, not yet enabled
  CHECK(enable_all());
  CHECK(call(target, 1) == 13);
  begin_group();
  CHECK(create(p(other), p(detour_d), reinterpret_cast<void**>(&g_origD), "d again"));
  begin_group();  // that mod never enabled its hook; the next mod's enabling must not do it for it
  CHECK(enable_all());
  CHECK(call(other, 1) == 5);

  // Every mod stops (the in-game Mods panel's Apply): everything since the mark goes, newest first,
  // and the host's own hook stays. A mod started again hooks the same functions again.
  rollback_to(beforeMods);
  CHECK(call(target, 1) == 20 && call(other, 1) == 5);
  begin_group();
  CHECK(create(p(target), p(detour_c), reinterpret_cast<void**>(&g_origC), "c restarted"));
  CHECK(enable_all());
  CHECK(call(target, 1) == 13);

  pm::log::set_sink(&capture, "");
  twin_calls_reach_detour();
  second_hook_chains_on_twins();
  canonical_only_leaves_twin();
  folded_twin_hooked_once();

  give("Test.Twin", reinterpret_cast<void*>(&body_a), {reinterpret_cast<void*>(&body_b)});
  give("Test.Many", reinterpret_cast<void*>(many()[0]), many_twins());
  give("Test.Partial", reinterpret_cast<void*>(&partial_body), {unhookable_twin()});
  const PmHostApi host = test_host();
  std::string missing;
  CHECK(pm::api::bind(&host, missing));
  original_follows_the_entered_body();
  mixed_policies_now_coexist();
  raw_create_on_a_twin();
  second_typed_hook_refused();
  many_bodies_share_one_detour();
  refused_body_hooks_nothing();
  rollback_per_body();
  tracking_counts_every_body();
  abandon_raises_only_under_the_spawn();
  changed_bytes_refuse_the_patch();
  patched_bytes_are_restored();
  no_page_refuses_the_patch();
  patch_and_rollback();
  patch_while_a_thread_runs_the_site();
  thread_inside_the_site_refuses_the_patch();
  refused_restore_keeps_the_patch();
  hook_inside_a_site_patch_refused();
  patch_over_a_hook_refused();
  restore_sites_writes_the_bytes_back();
  execute_only_is_not_readable();

  // A patch still in place at shutdown is removed with the hooks.
  begin_group();
  void* page = nullptr;
  CHECK(patch(kSiteCode, 8, &page) && run_site() == 7);
  shutdown();
  CHECK(call(target, 1) == 2 && call(other, 1) == 5);
  CHECK(site_intact() && run_site() == 5);
  return g_failures ? 1 : 0;
}
