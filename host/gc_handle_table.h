#pragma once

#include <cstdint>
#include <mutex>
#include <vector>

namespace il2cpp {

// The runtime's GC handles behind the 32-bit tokens gc_hold gives out. Unity 6's runtime makes a handle pointer
// sized (libil2cpp's il2cpp-api-types.h: `typedef void* Il2CppGCHandle`), where 2022.3's was a uint32_t. The host
// contract's gc_hold and gc_release (contract 2.1) keep their uint32_t, so a mod built for any minor keeps working:
// a token is a slot in this table, numbered from 1, and 0 is no handle. A taken slot is used again by a later add.
// Any thread.
class GcHandleTable {
 public:
  // A token for `handle`, or 0 for a null handle.
  uint32_t add(void* handle) {
    if (!handle) return 0;
    std::lock_guard lock(mutex_);
    if (!free_.empty()) {
      const uint32_t token = free_.back();
      free_.pop_back();
      slots_[token - 1] = handle;
      return token;
    }
    slots_.push_back(handle);
    return static_cast<uint32_t>(slots_.size());
  }

  // The handle behind `token`, which is then free: null for 0, for a token never given out, and for one
  // already taken, so a token released twice frees nothing the second time.
  void* take(uint32_t token) {
    std::lock_guard lock(mutex_);
    if (token == 0 || token > slots_.size() || !slots_[token - 1]) return nullptr;
    void* handle = slots_[token - 1];
    slots_[token - 1] = nullptr;
    free_.push_back(token);
    return handle;
  }

  // For tests: slots made so far, and those holding a handle.
  size_t slots() const {
    std::lock_guard lock(mutex_);
    return slots_.size();
  }
  size_t live() const {
    std::lock_guard lock(mutex_);
    return slots_.size() - free_.size();
  }

 private:
  mutable std::mutex mutex_;
  std::vector<void*> slots_;
  std::vector<uint32_t> free_;
};

}  // namespace il2cpp
