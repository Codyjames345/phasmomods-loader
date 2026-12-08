#pragma once

#include <cstdint>
#include <span>
#include <type_traits>
#include <vector>

#include "body_stubs.h"
#include "game_api.h"
#include "hooks.h"

struct PmGameEntry;

// Hooks by game map entry: a method's bodies are its canonical body and its twins, and each body
// has its own chain (hooks::create on that body).
namespace pm::entry_hooks {

// The method's distinct bodies: `canonical` first (index 0), then each twin that is not null and not
// folded onto an earlier body, in order.
std::vector<void*> bodies(void* canonical, std::span<void* const> twins);

// The host contract's hook_body: hooks body `index` of the method (its index in bodies()) with
// `detour` (chained on that body alone, not enabled). False, with nothing patched, when there is no
// such body (logged) or hooks::create refuses it.
bool hook_body(void* canonical, std::span<void* const> twins, uint32_t index, void* detour, void** original,
               const char* name);

// The host contract's hook_entry (version 2.0), on top of the per-body hooks: `detour` on body 0,
// or with `allTwins` on every body, each in its own chain. `original` receives body 0's, so a call
// that entered through a twin continues on the canonical body's chain (core/mod_api.h says what that
// means for other hooks). A twin folded onto another body, or listed twice, is hooked once. Nothing
// is hooked unless every body is (a failure is logged).
bool hook(void* canonical, std::span<void* const> twins, void* detour, void** original, const char* name,
          bool allTwins);

// The host contract's hook_every_body (version 2.9): the one `detour` on body 0, or with `allTwins` on
// every body, each in its own chain through a stub of the host's (host/body_stubs.h), so the detour
// continues on the chain of the body the call came in through: it reads that body's `original` with
// body_stubs::current() before anything else. `original` receives body 0's, for a call the mod makes
// outside a detour. Any number of bodies. Nothing is hooked unless every body is (a failure is logged).
bool hook_every_body(void* canonical, std::span<void* const> twins, void* detour, void** original, const char* name,
                     bool allTwins);

}  // namespace pm::entry_hooks

// Caller context (the host contract's inside_entry): for each game method the host tracks, how many
// of its calls are running on the calling thread. host/context.cpp lists the tracked methods as
// PM_TRACK(phasmo::Type::Method).
namespace pm::context {

namespace detail {

struct Tracked {
  const char* key;
  void* detour;        // the one detour on every body, through the host's stubs
  int32_t (*depth)();  // the calling thread's depth
  bool installed;
};
// Adds a tracked method once per key.
void add(const Tracked& tracked);

template <class W>
struct Tracker;

// What runs for a call of one tracked method, typed from its wrapper, whichever body it entered
// through. The depth is per thread, and the RAII counter decrements it even when an exception (a
// managed one too) unwinds through the call.
template <const sdk::EntryDesc& D, class R, class... A>
struct Tracker<api::Method<D, R(A...)>> {
  static inline thread_local int32_t depth = 0;

  struct Count {
    Count() { ++depth; }
    ~Count() { --depth; }
    Count(const Count&) = delete;
    Count& operator=(const Count&) = delete;
  };

  static R run(api::OriginalOf<api::Method<D, R(A...)>> original, A... a) {
    Count count;
    return original(a...);
  }
  static int32_t current() { return depth; }
  // The host's own stubs, read directly: the host's game API need not be bound yet.
  static void* body_original() { return body_stubs::current(); }
};

}  // namespace detail

// Tracks the game method M names (a Method wrapper). install hooks it.
template <auto& M>
void track() {
  using W = std::remove_cvref_t<decltype(M)>;
  using T = detail::Tracker<W>;
  using B = api::detail::Bodies<W, T>;
  detail::add({W::desc.key, B::code(), &T::current, false});
}

// Hooks every tracked method not hooked yet, on each of its bodies in that body's own chain, through
// `lookup` (gamemap::entry in the host). A method that did not resolve is logged and left untracked
// with nothing patched; false when a hook failed.
// Runs once the player agreed, before the mods start (host/mod_session.h); the PM_TRACK registrations run at load.
bool install(const PmGameEntry* (*lookup)(const char* key));

// How many calls of the tracked method `key` are running on the calling thread; 0 when the host does
// not track it.
int32_t depth(const char* key);

// `key` is a method the host tracks, and install did not manage to hook it, so its depth says nothing. A mod
// that requires such a method stays off rather than run on an answer of false (host/mods.h).
bool tracking_failed(const char* key);

// The host contract's abandon_ghost_spawn: when a call of GhostController.Spawn is running on this thread it
// calls `raise`, which unwinds it (the runtime's exception, in the host), and returns true only if `raise`
// returns; otherwise it does nothing and returns false.
bool abandon_ghost_spawn(void (*raise)());

}  // namespace pm::context
