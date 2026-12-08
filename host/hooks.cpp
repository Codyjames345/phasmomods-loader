#include "hooks.h"

#include <windows.h>

#include <MinHook.h>
#include <tlhelp32.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <map>
#include <mutex>
#include <new>
#include <vector>

#include "code_memory.h"
#include "hde64.h"
#include "log.h"

namespace pm::hooks {

std::atomic<int> g_inflight{0};
#ifdef PM_HOOKS_TEST
bool g_noPageNear = false;
#endif

namespace {

// A site patch: a 5-byte jmp rel32 to the stub's page over 5 to 32 bytes of whole instructions.
constexpr size_t kJumpBytes = 5;
constexpr size_t kMaxSiteBytes = 32;
// The jump back after a stub: jmp [rip+0] and the address it reads.
constexpr size_t kResumeBytes = 14;
// A stub's page: the stub and its jump back fit in one.
constexpr size_t kStubPage = 0x1000;
// How far from its site a stub's page is looked for: a rel32 reaches 2 GB either way.
constexpr uintptr_t kNear = 0x7FF00000;
// How often a site write is tried when another thread is stopped inside the bytes it replaces, and
// how long it waits between tries.
constexpr int kFreezeTries = 20;
constexpr DWORD kFreezeRetryMs = 1;

// Each hook is one link of its target's chain. The link's relay jumps to its detour, and MinHook
// patches the relay, not the detour, when a newer link chains on the same target. A site patch
// (patch_site) is recorded among the hooks so that it unwinds with them, in order.
struct Created {
  void* target;  // the game function, or a patched site
  // What MinHook patched: the target, or the relay of the link before this one. A site patch's site.
  void* at;
  void* detour;  // null for a site patch
  bool enabled;  // for a site patch, whether its jump is in place
  // A site patch's size (0 for a hook), the bytes it replaced and the bytes it wrote.
  size_t siteBytes = 0;
  std::array<uint8_t, kMaxSiteBytes> original{}, written{};
};

bool g_initialised = false;
std::mutex g_mutex;
// Each hooked game function and the relay of the link that currently runs first for it. A second
// hook on the same function hooks that relay, so the newest detour runs first and its trampoline
// reaches the one before it.
std::map<void*, void*> g_head;
std::vector<Created> g_created;  // in creation order
size_t g_groupStart = 0;         // hooks from here on belong to the open group
std::string g_groupFailure;      // the first hook since begin_group that could not be made or switched on

// Logs a hook's failure and keeps the first of the open group for group_failure. Under g_mutex.
void failed(const std::string& line) {
  PM_LOG("hooks: %s", line.c_str());
  if (g_groupFailure.empty()) g_groupFailure = line;
}

// The relays: `jmp [rip+0]` and the detour's address, 16 bytes each, in executable blocks of the
// host's own. A detour may run on several targets (hook_entry's all-twins hook does that), so
// patching the detour to chain on one target would put the newer hook on all of them; patching the
// link's own relay puts it on that target's chain alone. A relay is never freed or reused: a call
// may still be passing through one after its link is removed.
//
// MinHook places the trampoline of what it patches within kMinHookReach of it (MAX_MEMORY_RANGE in
// its buffer.c), so a relay that a newer link chains on needs free memory near it. The game fills
// whole gigabytes of its address space, and an unhinted block can land among them, where every
// chained hook then fails (MH_ERROR_MEMORY_ALLOC). So a relay's block sits near the game function it
// serves, where MinHook placed that function's own trampoline, and its blocks there stay in reach.
constexpr size_t kRelayBytes = 16;
constexpr size_t kRelayBlock = 0x10000;
constexpr uintptr_t kMinHookReach = 0x40000000;
// How far from a target a relay block serves it: half of MinHook's reach, so the trampoline MinHook
// made near the target stays within its reach of the relay.
constexpr uintptr_t kRelayReach = kMinHookReach / 2;
struct RelayBlock {
  uint8_t* base;
  size_t used;  // relays taken
};
std::vector<RelayBlock> g_relayBlocks;
size_t g_relayPending = 0;  // the block write_relay wrote in, which take_relay takes from

uint8_t* alloc_near(uintptr_t site, uintptr_t reach, size_t size, DWORD protect);

// Writes a relay to `detour` in the next free slot of a block near `target`, which stays free until
// take_relay. Null when no block can be had near the target.
void* write_relay(void* target, void* detour) {
  const auto site = reinterpret_cast<uintptr_t>(target);
  auto serves = [&](const RelayBlock& b) {
    const auto base = reinterpret_cast<uintptr_t>(b.base);
    return b.used < kRelayBlock / kRelayBytes && (base > site ? base - site : site - base) < kRelayReach;
  };
  const auto found = std::find_if(g_relayBlocks.begin(), g_relayBlocks.end(), serves);
  if (found != g_relayBlocks.end()) {
    g_relayPending = static_cast<size_t>(found - g_relayBlocks.begin());
  } else {
    uint8_t* const block = alloc_near(site, kRelayReach, kRelayBlock, PAGE_EXECUTE_READ);
    if (!block) return nullptr;
    try {
      g_relayBlocks.push_back({block, 0});
    } catch (const std::bad_alloc&) {
      VirtualFree(block, 0, MEM_RELEASE);
      return nullptr;
    }
    g_relayPending = g_relayBlocks.size() - 1;
  }
  const RelayBlock& b = g_relayBlocks[g_relayPending];
  uint8_t* relay = b.base + b.used * kRelayBytes;
  DWORD old = 0;
  // The page keeps execute access throughout: other relays on it may be running.
  if (!VirtualProtect(relay, kRelayBytes, PAGE_EXECUTE_READWRITE, &old)) return nullptr;
  const uint8_t jump[6] = {0xFF, 0x25, 0, 0, 0, 0};  // jmp [rip+0]: the address that follows
  std::memcpy(relay, jump, sizeof jump);
  std::memcpy(relay + sizeof jump, &detour, sizeof detour);
  std::memset(relay + sizeof jump + sizeof detour, 0xCC, kRelayBytes - sizeof jump - sizeof detour);
  if (!VirtualProtect(relay, kRelayBytes, old, &old))
    PM_LOG("hooks: the relay at %p stays writable: restoring its protection failed (%lu)", relay, GetLastError());
  FlushInstructionCache(GetCurrentProcess(), relay, kRelayBytes);
  return relay;
}

void take_relay() { ++g_relayBlocks[g_relayPending].used; }

void* head(void* target) {
  auto first = g_head.find(target);
  return first == g_head.end() ? nullptr : first->second;
}

bool repeated(void* target, void* detour, const char* name) {
  for (const Created& c : g_created) {
    if (c.target == target && c.detour == detour) {
      PM_LOG("hooks: %s is already hooked with this detour", name);
      return true;
    }
  }
  return false;
}

size_t remove_since(size_t start);

// The other threads of the process, stopped while game code is written, as MinHook stops them when
// it enables a hook: no atomic write covers a site that crosses a cache line (the crowd's steering
// site did). open() lists and opens them and allocates all it needs; while they are
// suspended nothing here allocates, logs or takes a lock another thread could hold.
class Frozen {
 public:
  Frozen() = default;
  Frozen(const Frozen&) = delete;
  Frozen& operator=(const Frozen&) = delete;
  ~Frozen() {
    resume();
    for (const HANDLE thread : threads_) CloseHandle(thread);
  }

  // Opens every other thread of the process. False, with the reason in `error`, when the list cannot
  // be read or a thread that still runs cannot be opened.
  bool open(DWORD& error) {
    struct Snapshot {
      HANDLE handle = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
      ~Snapshot() {
        if (handle != INVALID_HANDLE_VALUE) CloseHandle(handle);
      }
    } snapshot;
    if (snapshot.handle == INVALID_HANDLE_VALUE) {
      error = GetLastError();
      return false;
    }
    const DWORD self = GetCurrentThreadId(), process = GetCurrentProcessId();
    THREADENTRY32 entry{};
    entry.dwSize = sizeof entry;
    try {
      for (BOOL more = Thread32First(snapshot.handle, &entry); more; more = Thread32Next(snapshot.handle, &entry)) {
        if (entry.th32OwnerProcessID != process || entry.th32ThreadID == self) continue;
        const HANDLE thread = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE,
                                         entry.th32ThreadID);
        if (!thread) {
          error = GetLastError();
          if (error == ERROR_INVALID_PARAMETER) continue;  // that thread has ended
          return false;
        }
        try {
          threads_.push_back(thread);
        } catch (...) {
          CloseHandle(thread);
          throw;
        }
        suspended_.push_back(0);  // resume() reads only as many as this holds
      }
    } catch (const std::bad_alloc&) {
      error = ERROR_NOT_ENOUGH_MEMORY;
      return false;
    }
    return true;
  }

  enum class Stop { Stopped, Inside, Failed };
  // Suspends every opened thread. Inside, all resumed, when one of them is stopped with its rip
  // strictly inside (begin, end), where a write would leave it in the middle of an instruction.
  // Failed, all resumed, when a thread that has not ended cannot be suspended or read.
  Stop stop(uintptr_t begin, uintptr_t end, DWORD& error) {
    for (size_t i = 0; i < suspended_.size(); ++i) {
      if (SuspendThread(threads_[i]) != static_cast<DWORD>(-1)) {
        suspended_[i] = 1;
        continue;
      }
      const DWORD failed = GetLastError();  // before ended() overwrites it
      if (!ended(threads_[i])) {
        error = failed;
        resume();
        return Stop::Failed;
      }
    }
    for (size_t i = 0; i < suspended_.size(); ++i) {
      if (!suspended_[i]) continue;
      alignas(16) CONTEXT context{};
      context.ContextFlags = CONTEXT_CONTROL;
      // GetThreadContext also waits until the suspension has taken effect.
      if (!GetThreadContext(threads_[i], &context)) {
        const DWORD failed = GetLastError();
        if (ended(threads_[i])) continue;
        error = failed;
        resume();
        return Stop::Failed;
      }
      if (context.Rip > begin && context.Rip < end) {
        resume();
        return Stop::Inside;
      }
    }
    return Stop::Stopped;
  }

  void resume() {
    for (size_t i = 0; i < suspended_.size(); ++i)
      if (suspended_[i]) {
        ResumeThread(threads_[i]);
        suspended_[i] = 0;
      }
  }

 private:
  static bool ended(HANDLE thread) {
    DWORD code = 0;
    return GetExitCodeThread(thread, &code) && code != STILL_ACTIVE;
  }

  std::vector<HANDLE> threads_;
  std::vector<uint8_t> suspended_;
};

// What a write of game code did. The caller logs it, once every thread runs again.
struct Write {
  enum Result { Written, Inside, Unfrozen, Unwritable } result = Unfrozen;
  DWORD error = 0;         // Unfrozen, Unwritable: the system's error
  DWORD restoreError = 0;  // Written: why the old protection could not be restored; 0 when it was
};

// Writes `size` bytes of game code at `at` with every other thread suspended, its protection
// restored after the write and the instruction cache flushed. Tried again, a few times, while another
// thread is stopped inside the bytes; nothing is written unless the result is Written. The threads
// are listed once per write (the system-wide list is slow to take), as MinHook lists them once per
// enable: a thread started after that is not stopped.
Write write_frozen(void* at, const void* bytes, size_t size) {
  const auto begin = reinterpret_cast<uintptr_t>(at), end = begin + size;
  Write w;
  Frozen frozen;
  if (!frozen.open(w.error)) return w;  // Unfrozen
  for (int attempt = 0; attempt < kFreezeTries; ++attempt) {
    if (attempt) Sleep(kFreezeRetryMs);
    const Frozen::Stop stop = frozen.stop(begin, end, w.error);
    if (stop == Frozen::Stop::Failed) {
      w.result = Write::Unfrozen;
      return w;
    }
    if (stop == Frozen::Stop::Inside) {
      w.result = Write::Inside;
      continue;
    }
    DWORD old = 0;
    if (!VirtualProtect(at, size, PAGE_EXECUTE_READWRITE, &old)) {
      w.error = GetLastError();
      w.result = Write::Unwritable;
      return w;  // frozen resumes the threads
    }
    std::memcpy(at, bytes, size);
    if (!VirtualProtect(at, size, old, &old)) w.restoreError = GetLastError();
    FlushInstructionCache(GetCurrentProcess(), at, size);
    frozen.resume();
    w.result = Write::Written;
    return w;
  }
  return w;
}

// Logs why a write at `at` did not happen, or that its protection stayed writable.
void log_write(const Write& w, const char* name, const void* at, const char* outcome) {
  switch (w.result) {
    case Write::Written:
      if (w.restoreError)
        PM_LOG("hooks: the code at %p stays writable: restoring its protection failed (%lu)", at, w.restoreError);
      return;
    case Write::Inside:
      PM_LOG("hooks: %s: another thread kept stopping inside the bytes at %p; %s", name, at, outcome);
      return;
    case Write::Unfrozen:
      PM_LOG("hooks: %s: the other threads could not be stopped (%lu); %s", name, w.error, outcome);
      return;
    case Write::Unwritable:
      PM_LOG("hooks: %s: the code at %p cannot be made writable (%lu); %s", name, at, w.error, outcome);
      return;
  }
}

// Whether `bytes` are whole instructions, as HDE64 decodes them. VEX and EVEX forms (C4, C5, 62),
// which HDE64 does not know, are not.
bool whole_instructions(const uint8_t* bytes, size_t size) {
  for (size_t at = 0; at < size;) {
    uint8_t buffer[32] = {};  // HDE64 reads past the instruction, so it reads a zero-padded copy
    std::memcpy(buffer, bytes + at, std::min<size_t>(size - at, 16));
    hde64s hs{};
    hde64_disasm(buffer, &hs);
    if ((hs.flags & F_ERROR) || hs.len == 0 || hs.len > size - at || hs.opcode == 0xC4 || hs.opcode == 0xC5 ||
        hs.opcode == 0x62)
      return false;
    at += hs.len;
  }
  return true;
}

// Whether a hook's patch at `hook` may write into [begin, end): MinHook writes 5 bytes there, or, in
// its patch-above mode, also the 5 bytes before it.
bool hook_reaches(uintptr_t hook, uintptr_t begin, uintptr_t end) {
  return hook + kJumpBytes > begin && hook < end + kJumpBytes;
}

// Whether a hook's patch at `target` may write into a site patch in place.
bool in_site_patch(const void* target) {
  const auto hook = reinterpret_cast<uintptr_t>(target);
  for (const Created& c : g_created) {
    const auto at = reinterpret_cast<uintptr_t>(c.at);
    if (c.siteBytes && c.enabled && hook_reaches(hook, at, at + c.siteBytes)) return true;
  }
  return false;
}

// Whether `size` bytes at `site` overlap a site patch in place or what a hook's patch may write.
bool overlaps(const uint8_t* site, size_t size) {
  const auto begin = reinterpret_cast<uintptr_t>(site), end = begin + size;
  for (const Created& c : g_created) {
    const auto at = reinterpret_cast<uintptr_t>(c.at);
    const bool hit = c.siteBytes ? c.enabled && at < end && begin < at + c.siteBytes : hook_reaches(at, begin, end);
    if (hit) return true;
  }
  return false;
}

// `size` bytes with `protect` access, the nearest free ones to `site` within `reach` of it, or null.
uint8_t* alloc_near(uintptr_t site, uintptr_t reach, size_t size, DWORD protect) {
  SYSTEM_INFO system{};
  GetSystemInfo(&system);
  const uintptr_t granule = system.dwAllocationGranularity;
  const auto lowest = reinterpret_cast<uintptr_t>(system.lpMinimumApplicationAddress);
  const auto highest = reinterpret_cast<uintptr_t>(system.lpMaximumApplicationAddress);
  for (uintptr_t delta = granule; delta < reach; delta += granule) {
    for (const bool below : {true, false}) {
      if (below ? site < lowest + delta : site > highest - delta) continue;
      const uintptr_t candidate = (below ? site - delta : site + delta) & ~(granule - 1);
      MEMORY_BASIC_INFORMATION region{};
      if (!VirtualQuery(reinterpret_cast<void*>(candidate), &region, sizeof region) || region.State != MEM_FREE)
        continue;
      if (void* page = VirtualAlloc(reinterpret_cast<void*>(candidate), size, MEM_COMMIT | MEM_RESERVE, protect))
        return static_cast<uint8_t*>(page);
    }
  }
  return nullptr;
}

// A page of kStubPage bytes, readable, writable and executable, within rel32 range of `site`, or null.
uint8_t* page_near(uintptr_t site) {
#ifdef PM_HOOKS_TEST
  if (g_noPageNear) return nullptr;
#endif
  return alloc_near(site, kNear, kStubPage, PAGE_EXECUTE_READWRITE);
}

// Writes a site patch's replaced bytes back with the other threads stopped, unless something else
// has overwritten its jump since. A patch that cannot be written back stays, logged.
void unpatch(Created& c) {
  if (!c.enabled) return;
  if (std::memcmp(c.at, c.written.data(), c.siteBytes) != 0) {
    c.enabled = false;
    PM_LOG("hooks: the patch at %p was overwritten since it was written; its bytes are left as they are", c.at);
    return;
  }
  const Write w = write_frozen(c.at, c.original.data(), c.siteBytes);
  log_write(w, "restoring a site", c.at, "the patch stays");
  if (w.result != Write::Written) return;
  c.enabled = false;
  PM_LOG("hooks: restored the %zu bytes at %p", c.siteBytes, c.at);
}

}  // namespace

bool init() {
  MH_STATUS s = MH_Initialize();
  if (s != MH_OK) {
    PM_LOG("hooks: MH_Initialize failed: %s", MH_StatusToString(s));
    return false;
  }
  g_initialised = true;
  return true;
}

bool create(void* target, void* detour, void** original, const char* name) {
  if (!target || !detour) {
    std::lock_guard lock(g_mutex);
    failed(std::string(name ? name : "a hook") + " has no " + (target ? "detour" : "target"));
    return false;
  }
  std::lock_guard lock(g_mutex);
  if (repeated(target, detour, name)) {
    if (g_groupFailure.empty()) g_groupFailure = std::string(name ? name : "a hook") + " is already hooked with this detour";
    return false;
  }
  if (in_site_patch(target)) {
    PM_LOG("hooks: %s at %p is inside a site patch; nothing hooked", name, target);
    if (g_groupFailure.empty()) g_groupFailure = std::string(name ? name : "a hook") + " is inside a site patch";
    return false;
  }
  void* relay = write_relay(target, detour);
  if (!relay) {
    PM_LOG("hooks: create %s at %p failed: no memory near it for its relay", name, target);
    if (g_groupFailure.empty()) g_groupFailure = "create " + std::string(name ? name : "a hook") + " failed: no memory near it for its relay";
    return false;
  }
  void* earlier = head(target);
  void* at = earlier ? earlier : target;
  MH_STATUS s = MH_CreateHook(at, relay, original);
  if (s != MH_OK) {
    PM_LOG("hooks: create %s at %p failed: %s", name, at, MH_StatusToString(s));
    if (g_groupFailure.empty()) g_groupFailure = "create " + std::string(name ? name : "a hook") + " failed: " + MH_StatusToString(s);
    return false;
  }
  take_relay();
  g_head[target] = relay;
  g_created.push_back({target, at, detour, false});
  if (at == target) PM_LOG("hooks: created %s at %p", name, target);
  else PM_LOG("hooks: created %s at %p, chained ahead of an earlier detour (its relay at %p)", name, target, at);
  return true;
}

bool patch_site(void* site, const void* expected, size_t expectedSize, const void* stub, size_t stubSize, void** page,
                const char* name) {
  if (page) *page = nullptr;
  if (!name) name = "a site patch";
  if (!site || !expected || !stub || !page) {
    PM_LOG("hooks: %s: no site, expected bytes, stub or page; nothing was written", name);
    return false;
  }
  if (expectedSize < kJumpBytes || expectedSize > kMaxSiteBytes) {
    PM_LOG("hooks: %s: a patch replaces %zu to %zu bytes, not %zu; nothing was written", name, kJumpBytes, kMaxSiteBytes,
           expectedSize);
    return false;
  }
  if (stubSize == 0 || stubSize > kStubPage - kResumeBytes) {
    PM_LOG("hooks: %s: a stub has 1 to %zu bytes, not %zu; nothing was written", name, kStubPage - kResumeBytes,
           stubSize);
    return false;
  }
  if (!whole_instructions(static_cast<const uint8_t*>(expected), expectedSize)) {
    PM_LOG("hooks: %s: the expected bytes are not whole instructions; nothing was written", name);
    return false;
  }
  std::lock_guard lock(g_mutex);
  auto* const at = static_cast<uint8_t*>(site);
  if (overlaps(at, expectedSize)) {
    PM_LOG("hooks: %s: the site at %p is already patched or hooked; nothing was written", name, at);
    return false;
  }
  if (!host::readable_code(at, expectedSize)) {
    PM_LOG("hooks: %s: the site at %p is not readable code; nothing was written", name, at);
    return false;
  }
  if (std::memcmp(at, expected, expectedSize) != 0) {
    PM_LOG("hooks: %s: the %zu bytes at %p differ from the expected ones; nothing was written", name, expectedSize, at);
    return false;
  }
  uint8_t* const stubPage = page_near(reinterpret_cast<uintptr_t>(at));
  if (!stubPage) {
    PM_LOG("hooks: %s: no page within rel32 range of %p; nothing was written", name, at);
    return false;
  }
  const intptr_t distance = reinterpret_cast<intptr_t>(stubPage) - reinterpret_cast<intptr_t>(at + kJumpBytes);
  if (distance < INT32_MIN || distance > INT32_MAX) {
    VirtualFree(stubPage, 0, MEM_RELEASE);
    PM_LOG("hooks: %s: the page at %p is out of rel32 range of %p; nothing was written", name, stubPage, at);
    return false;
  }
  // The stub, then the jump back to the instruction after the replaced ones.
  std::memcpy(stubPage, stub, stubSize);
  const uint8_t jumpBack[6] = {0xFF, 0x25, 0, 0, 0, 0};  // jmp [rip+0]: the address that follows
  const uint8_t* const resume = at + expectedSize;
  std::memcpy(stubPage + stubSize, jumpBack, sizeof jumpBack);
  std::memcpy(stubPage + stubSize + sizeof jumpBack, &resume, sizeof resume);
  FlushInstructionCache(GetCurrentProcess(), stubPage, stubSize + kResumeBytes);

  Created patch{site, site, nullptr, true, expectedSize};
  std::memcpy(patch.original.data(), at, expectedSize);
  patch.written.fill(0x90);  // nop
  patch.written[0] = 0xE9;   // jmp rel32
  const auto rel32 = static_cast<int32_t>(distance);
  std::memcpy(patch.written.data() + 1, &rel32, sizeof rel32);
  g_created.reserve(g_created.size() + 1);  // so the record cannot fail once the jump is written
  const Write w = write_frozen(at, patch.written.data(), expectedSize);
  log_write(w, name, at, "nothing was written");
  if (w.result != Write::Written) {
    VirtualFree(stubPage, 0, MEM_RELEASE);
    return false;
  }
  g_created.push_back(patch);
  *page = stubPage;
  PM_LOG("hooks: patched %s at %p, stub at %p (%zu bytes)", name, at, stubPage, stubSize);
  return true;
}

bool site_patched(const void* site) {
  std::lock_guard lock(g_mutex);
  return std::any_of(g_created.begin(), g_created.end(),
                     [&](const Created& c) { return c.siteBytes && c.enabled && c.at == site; });
}

bool created(void* target, void* detour) {
  std::lock_guard lock(g_mutex);
  return std::any_of(g_created.begin(), g_created.end(), [&](const Created& c) {
    return !c.siteBytes && c.enabled && c.target == target && c.detour == detour;
  });
}

bool enable_all() {
  std::lock_guard lock(g_mutex);
  bool queued = false;
  for (size_t i = g_groupStart; i < g_created.size(); ++i) {
    if (g_created[i].enabled || g_created[i].siteBytes) continue;  // a site patch is live as written
    if (MH_STATUS q = MH_QueueEnableHook(g_created[i].at); q != MH_OK) {
      failed(std::string("enable failed: ") + MH_StatusToString(q));
      return false;
    }
    queued = true;
  }
  MH_STATUS s = queued ? MH_ApplyQueued() : MH_OK;
  if (s != MH_OK) {
    failed(std::string("enable failed: ") + MH_StatusToString(s));
    return false;
  }
  for (size_t i = g_groupStart; i < g_created.size(); ++i)
    if (!g_created[i].siteBytes) g_created[i].enabled = true;
  return true;
}

void begin_group() {
  std::lock_guard lock(g_mutex);
  g_groupStart = g_created.size();
  g_groupFailure.clear();
}

std::string group_failure() {
  std::lock_guard lock(g_mutex);
  return g_groupFailure;
}

namespace {

// Newest first, so a detour chained onto another is removed before the one it chained onto. A site
// patch whose bytes cannot be written back stays recorded and in place, for a later rollback that
// covers it, or shutdown, to try again; returns how many of those there were. Allocates nothing.
size_t remove_since(size_t start) {
  for (size_t i = g_created.size(); i-- > start;) {
    Created& c = g_created[i];
    if (c.siteBytes) {
      unpatch(c);
      if (!c.enabled) c.at = nullptr;  // gone
      continue;
    }
    if (c.enabled) MH_DisableHook(c.at);
    MH_RemoveHook(c.at);
    // The link before this one leads again: its relay is what this one patched.
    if (c.at == c.target) g_head.erase(c.target);
    else g_head[c.target] = c.at;
    c.at = nullptr;
  }
  if (start < g_created.size())
    g_created.erase(std::remove_if(g_created.begin() + static_cast<ptrdiff_t>(start), g_created.end(),
                                   [](const Created& c) { return c.at == nullptr; }),
                    g_created.end());
  if (g_groupStart > start) g_groupStart = start;
  return g_created.size() > start ? g_created.size() - start : 0;
}

}  // namespace

void rollback_group() {
  std::lock_guard lock(g_mutex);
  const size_t kept = remove_since(g_groupStart);  // only the open group adds hooks, so nothing has chained onto these
  if (kept) PM_LOG("hooks: removed the hooks of a mod that did not start; %zu site patch(es) stay in place", kept);
  else PM_LOG("hooks: removed the hooks of a mod that did not start");
}

size_t mark() {
  std::lock_guard lock(g_mutex);
  return g_created.size();
}

void rollback_to(size_t mark) {
  std::lock_guard lock(g_mutex);
  const size_t listed = g_created.size() > mark ? g_created.size() - mark : 0;
  const size_t kept = remove_since(mark);
  if (kept) PM_LOG("hooks: removed %zu hook(s); %zu site patch(es) stay in place", listed - kept, kept);
  else PM_LOG("hooks: removed %zu hook(s)", listed);
}

void restore_sites() {
  std::lock_guard lock(g_mutex);
  for (auto c = g_created.rbegin(); c != g_created.rend(); ++c)
    if (c->siteBytes) unpatch(*c);
}

void shutdown() {
  restore_sites();
  if (!g_initialised) return;
  MH_DisableHook(MH_ALL_HOOKS);
  // A detour that entered before disabling may still be running on the main thread.
  for (int i = 0; i < 500 && g_inflight.load(std::memory_order_acquire) > 0; ++i) Sleep(10);
  Sleep(100);  // let returning detours leave their epilogues
  MH_Uninitialize();
  g_initialised = false;
  PM_LOG("hooks: shut down (inflight=%d)", g_inflight.load());
}

}  // namespace pm::hooks
