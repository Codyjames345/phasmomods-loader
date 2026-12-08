#include "body_stubs.h"

#include <windows.h>

#include <intrin.h>

#include <climits>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <map>
#include <mutex>
#include <utility>
#include <vector>

#include "log.h"

// This module's index in each thread's TLS block array, set by the loader (the CRT's tlssup.c).
extern "C" unsigned long _tls_index;

namespace pm::body_stubs {
namespace {

// Each stub, 64 bytes from a 16-byte boundary:
//   0  65 48 8B 04 25 58 00 00 00  mov rax, gs:[88]            the thread's TLS block array
//   9  48 8B 80 xx xx xx xx        mov rax, [rax+index*8]      this module's TLS block
//  16  4C 8B 1D 11 00 00 00        mov r11, [rip+17]           the `original` at 40
//  23  4C 89 98 xx xx xx xx        mov [rax+offset], r11       into g_current
//  30  FF 25 0C 00 00 00           jmp [rip+12]                to the detour at 48
//  36  CC CC CC CC                 (never run)
//  40  original                    8 bytes, aligned, so one write replaces it whole
//  48  detour                      8 bytes
// That is how MSVC compiles a read of a thread_local: Windows gives a DLL's implicit TLS to every
// thread, those running when it loaded too, so there is no slot to run out of.
constexpr size_t kStubBytes = 64;
constexpr size_t kIndexDispAt = 12, kOffsetDispAt = 26, kOriginalAt = 40, kDetourAt = 48;
constexpr size_t kBlockBytes = 64 * 1024;
constexpr uint32_t kTebTlsPointer = 88;  // the Windows x64 TEB's ThreadLocalStoragePointer

thread_local void* g_current = nullptr;  // what the last stub this thread passed through stored

std::mutex g_mutex;
uint32_t g_indexDisp = 0, g_offset = 0;
int g_ready = -1;  // -1 unchecked, 0 no, 1 yes
struct Block {
  uint8_t* base;
  size_t used;
};
std::vector<Block> g_blocks;
std::map<std::pair<void*, void*>, uint8_t*> g_stubs;  // (body, detour) -> its stub

char* tls_block() {
  return reinterpret_cast<char**>(static_cast<uintptr_t>(__readgsqword(kTebTlsPointer)))[_tls_index];
}

bool check() {
  // g_current sits at the same offset in every thread's block of this module, so the stub carries it.
  const ptrdiff_t offset = reinterpret_cast<char*>(&g_current) - tls_block();
  if (offset < 0 || offset > INT32_MAX || _tls_index > INT32_MAX / sizeof(void*)) {
    PM_LOG("hooks: this module's thread-local storage is out of the stubs' reach; a method's twins cannot share one "
           "detour");
    return false;
  }
  g_indexDisp = static_cast<uint32_t>(_tls_index * sizeof(void*));
  g_offset = static_cast<uint32_t>(offset);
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
  uint8_t code[kStubBytes] = {0x65, 0x48, 0x8B, 0x04, 0x25, 0x58, 0x00, 0x00, 0x00,  // mov rax, gs:[88]
                              0x48, 0x8B, 0x80, 0x00, 0x00, 0x00, 0x00,              // mov rax, [rax+index*8]
                              0x4C, 0x8B, 0x1D, 0x11, 0x00, 0x00, 0x00,              // mov r11, [rip+17]
                              0x4C, 0x89, 0x98, 0x00, 0x00, 0x00, 0x00,              // mov [rax+offset], r11
                              0xFF, 0x25, 0x0C, 0x00, 0x00, 0x00,                    // jmp [rip+12]
                              0xCC, 0xCC, 0xCC, 0xCC};
  static_assert(kTebTlsPointer == 88, "the stub's first instruction reads gs:[88]");
  std::memcpy(code + kIndexDispAt, &g_indexDisp, sizeof g_indexDisp);
  std::memcpy(code + kOffsetDispAt, &g_offset, sizeof g_offset);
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

void* current() { return g_current; }

}  // namespace pm::body_stubs
