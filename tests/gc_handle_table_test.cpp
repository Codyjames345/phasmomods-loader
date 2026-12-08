#include <cstdint>
#include <vector>

#include "check.h"
#include "gc_handle_table.h"

namespace {

// Pointer-sized runtime handles, as Unity 6's il2cpp_gchandle_new gives them: values no 32-bit token could hold.
void* runtime_handle(uintptr_t n) { return reinterpret_cast<void*>(uintptr_t{0x7ff000000000} + n * 0x2000 + 0x28); }

void a_token_gives_back_its_whole_handle() {
  il2cpp::GcHandleTable table;
  const uint32_t a = table.add(runtime_handle(1));
  const uint32_t b = table.add(runtime_handle(2));
  CHECK(a != 0);
  CHECK(b != 0);
  CHECK(a != b);
  CHECK(table.take(a) == runtime_handle(1));
  CHECK(table.take(b) == runtime_handle(2));
}

void a_token_is_taken_once() {
  il2cpp::GcHandleTable table;
  const uint32_t a = table.add(runtime_handle(1));
  CHECK(table.take(a) == runtime_handle(1));
  CHECK(table.take(a) == nullptr);  // released twice: the second time frees nothing
}

void no_handle_and_no_token_are_zero() {
  il2cpp::GcHandleTable table;
  CHECK(table.add(nullptr) == 0);
  CHECK(table.take(0) == nullptr);
  CHECK(table.take(12345) == nullptr);  // never given out
}

void freed_slots_are_used_again() {
  il2cpp::GcHandleTable table;
  std::vector<uint32_t> tokens;
  for (uintptr_t i = 1; i <= 100; ++i) tokens.push_back(table.add(runtime_handle(i)));
  for (uint32_t t : tokens) CHECK(table.take(t) != nullptr);
  for (uintptr_t i = 1; i <= 100; ++i) table.add(runtime_handle(i));
  CHECK(table.slots() == 100);  // no growth while freed slots wait
  CHECK(table.live() == 100);
}

}  // namespace

int main() {
  a_token_gives_back_its_whole_handle();
  a_token_is_taken_once();
  no_handle_and_no_token_are_zero();
  freed_slots_are_used_again();
  return g_failures ? 1 : 0;
}
