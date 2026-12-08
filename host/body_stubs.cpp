#include "body_stubs.h"

#include <windows.h>

#include <intrin.h>

#include <cstdint>
#include <cstring>
#include <map>
#include <mutex>
#include <utility>
#include <vector>

#include "log.h"

namespace pm::body_stubs {
namespace {

// Each stub, 48 bytes from a 16-byte boundary:
//   0  65 48 8B 04 25 30 00 00 00  mov rax, gs:[48]            the thread's TEB (its Self field)
//   9  4C 8B 1D 10 00 00 00        mov r11, [rip+16]           the `original` at 32
//  16  4C 89 98 xx xx xx xx        mov [rax+slot], r11         into the thread's TLS slot
//  23  FF 25 0B 00 00 00           jmp [rip+11]                to the detour at 40
//  29  CC CC CC                    (never run)
//  32  original                    8 bytes, aligned, so one write replaces it whole
//  40  detour                      8 bytes
constexpr size_t kStubBytes = 48;
constexpr size_t kOriginalAt = 32, kDetourAt = 40, kSlotDispAt = 19;
constexpr size_t kBlockBytes = 64 * 1024;
// The TEB's TlsSlots array on x64 (TlsGetValue reads an index below TLS_MINIMUM_AVAILABLE there).
// ready() checks it against TlsGetValue before any stub is made.
constexpr uint32_t kTebSelf = 48;  // the Windows x64 TEB's Self pointer
constexpr uint32_t kTebTlsSlots = 5248;  // the Windows x64 TEB's TlsSlots array

std::mutex g_mutex;
DWORD g_slot = TLS_OUT_OF_INDEXES;
int g_ready = -1;  // -1 unchecked, 0 no, 1 yes
struct Block {
  uint8_t* base;
  size_t used;
};
std::vector<Block> g_blocks;
std::map<std::pair<void*, void*>, uint8_t*> g_stubs;  // (body, detour) -> its stub

bool check() {
  g_slot = TlsAlloc();
  if (g_slot == TLS_OUT_OF_INDEXES) {
    PM_LOG("hooks: no thread-local slot for the shared detours' stubs; a method's twins cannot share one detour");
    return false;
  }
  if (g_slot >= TLS_MINIMUM_AVAILABLE) {
    PM_LOG("hooks: the thread-local slot %lu is past the TEB's own slots; a method's twins cannot share one detour",
           g_slot);
    return false;
  }
  // The stub writes the slot where TlsGetValue reads it: prove that on this system before relying on it.
  static int marker = 0;
  const auto teb = static_cast<uintptr_t>(__readgsqword(kTebSelf));
  void** const slots = reinterpret_cast<void**>(teb + kTebTlsSlots);
  const bool same = TlsSetValue(g_slot, &marker) && slots[g_slot] == &marker && TlsGetValue(g_slot) == &marker;
  TlsSetValue(g_slot, nullptr);
  if (!same) {
    PM_LOG("hooks: the thread's TLS slots are not where the stubs write them; a method's twins cannot share one detour");
    return false;
  }
  return true;
}

// Writes `bytes` at `at` in a stub block, whose pages keep execute access: other stubs may be running.
bool write(uint8_t* at, const void* bytes, size_t size) {
  DWORD old = 0;
  if (!VirtualProtect(at, size, PAGE_EXECUTE_READWRITE, &old)) return false;
  std::memcpy(at, bytes, size);
  if (!VirtualProtect(at, size, old, &old))
    PM_LOG("hooks: the stub at %p stays writable: restoring its protection failed (%lu)", at, GetLastError());
  FlushInstructionCache(GetCurrentProcess(), at, size);
  return true;
}

uint8_t* take() {
  if (g_blocks.empty() || g_blocks.back().used + kStubBytes > kBlockBytes) {
    auto* const base =
        static_cast<uint8_t*>(VirtualAlloc(nullptr, kBlockBytes, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READ));
    if (!base) {
      PM_LOG("hooks: no memory for the shared detours' stubs (%lu)", GetLastError());
      return nullptr;
    }
    try {
      g_blocks.push_back({base, 0});
    } catch (...) {
      VirtualFree(base, 0, MEM_RELEASE);
      return nullptr;
    }
  }
  Block& b = g_blocks.back();
  uint8_t* const stub = b.base + b.used;
  b.used += kStubBytes;
  return stub;
}

}  // namespace

bool ready() {
  std::lock_guard lock(g_mutex);
  if (g_ready < 0) g_ready = check() ? 1 : 0;
  return g_ready == 1;
}

void* make(void* target, void* detour) {
  if (!ready() || !target || !detour) return nullptr;
  std::lock_guard lock(g_mutex);
  if (const auto it = g_stubs.find({target, detour}); it != g_stubs.end()) return it->second;
  uint8_t* const stub = take();
  if (!stub) return nullptr;
  uint8_t code[kStubBytes] = {0x65, 0x48, 0x8B, 0x04, 0x25, 0x30, 0x00, 0x00, 0x00,  // mov rax, gs:[48]
                              0x4C, 0x8B, 0x1D, 0x10, 0x00, 0x00, 0x00,              // mov r11, [rip+16]
                              0x4C, 0x89, 0x98, 0x00, 0x00, 0x00, 0x00,              // mov [rax+slot], r11
                              0xFF, 0x25, 0x0B, 0x00, 0x00, 0x00,                    // jmp [rip+11]
                              0xCC, 0xCC, 0xCC};
  static_assert(kTebSelf == 48, "the stub's first instruction reads gs:[48]");
  const uint32_t disp = kTebTlsSlots + g_slot * static_cast<uint32_t>(sizeof(void*));
  std::memcpy(code + kSlotDispAt, &disp, sizeof disp);
  std::memcpy(code + kDetourAt, &detour, sizeof detour);
  if (!write(stub, code, sizeof code)) {
    PM_LOG("hooks: the stub at %p could not be written (%lu)", stub, GetLastError());
    return nullptr;
  }
  try {
    g_stubs.emplace(std::make_pair(target, detour), stub);
  } catch (...) {
    return nullptr;  // the stub stays unused
  }
  return stub;
}

bool set_original(void* stub, void* original) {
  std::lock_guard lock(g_mutex);
  for (const auto& [key, s] : g_stubs)
    if (s == stub) return write(s + kOriginalAt, &original, sizeof original);
  return false;
}

// Read where the stub wrote it, as TlsGetValue reads it (ready() proved the two the same), but without
// TlsGetValue's SetLastError: the game's own code runs on after the detour.
void* current() {
  if (g_ready != 1) return nullptr;
  return reinterpret_cast<void* const*>(static_cast<uintptr_t>(__readgsqword(kTebSelf)) + kTebTlsSlots)[g_slot];
}

}  // namespace pm::body_stubs
