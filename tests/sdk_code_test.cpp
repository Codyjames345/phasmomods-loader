#include <cstdint>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <vector>

#include "check.h"
#include "code.h"
#include "image.h"
#include "resolver.h"
#include "sdk_image_fixture.h"

using namespace pm::sdk;

namespace {

// Hand-assembles a function placed at `start`, computing rel32 fields from absolute targets.
struct Asm {
  uint64_t start;
  std::vector<uint8_t> bytes;

  uint64_t here() const { return start + bytes.size(); }
  void raw(std::initializer_list<uint8_t> b) { bytes.insert(bytes.end(), b); }
  // An instruction whose rel32 (a rip-relative disp32 or a branch offset) lies between head and
  // tail: the field is the target less the address of the instruction's end.
  void rel(std::initializer_list<uint8_t> head, uint64_t target, std::initializer_list<uint8_t> tail = {}) {
    const uint64_t end = here() + head.size() + 4 + tail.size();
    const auto v = static_cast<uint32_t>(static_cast<int32_t>(target - end));
    raw(head);
    for (int i = 0; i < 4; ++i) bytes.push_back(static_cast<uint8_t>(v >> (8 * i)));
    raw(tail);
  }
  void put32(size_t at, uint64_t v) {
    for (int i = 0; i < 4; ++i) bytes[at + i] = static_cast<uint8_t>(v >> (8 * i));
  }
  void dd(uint64_t v) {
    bytes.resize(bytes.size() + 4);
    put32(bytes.size() - 4, v);
  }
};

std::vector<uint8_t> filled(size_t n, uint8_t b = 0x90) { return std::vector<uint8_t>(n, b); }

CodeFacts facts(std::initializer_list<uint8_t> b) {
  const std::vector<uint8_t> v(b);
  return read_code(v, 0x1000);
}

void function_bounds_from_pdata() {
  ImageBuilder b;
  b.function(0x1000, filled(0x20));
  b.function(0x1040, filled(0x10));
  // Two separate functions that touch stay separate.
  b.function(0x1060, filled(0x10));
  b.function(0x1070, filled(0x10));
  const std::vector<uint8_t> mapped = b.build();
  const CodeImage image(mapped);
  CHECK(image.valid());
  CHECK(image.function(0x1010).size() == 0x20);
  CHECK(image.function(0x1010).data() == mapped.data() + 0x1000);
  CHECK(image.function(0x1000).size() == 0x20);
  CHECK(image.function(0x1030).empty());
  CHECK(image.function(0x1020).empty());
  CHECK(image.function_start(0x1045) == 0x1040);
  CHECK(image.function_start(0x1030) == 0);
  CHECK(image.function(0x1060).size() == 0x10);
  CHECK(image.function_start(0x1070) == 0x1070);
  CHECK(image.function(0x90000).empty());

  const std::vector<uint8_t> junk(0x200, 0xCC);
  CHECK(!CodeImage(junk).valid());
  CHECK(CodeImage(junk).function(0x10).empty());
  CHECK(!CodeImage(std::span<const uint8_t>()).valid());
}

void chained_unwind_entry_maps_to_primary() {
  ImageBuilder b;
  b.function(0x2000, filled(0x30));
  b.chunk(0x2030, filled(0x10), 0x2000);
  // A chunk chained to a chunk, with an odd count of unwind codes before the parent entry.
  b.chunk(0x2040, filled(0x10), 0x2030, 3);
  // A chain to an entry that is not in the table.
  b.code(0x3000, filled(0x10));
  b.entry(0x3000, 0x3010, b.unwind(ImageBuilder::RuntimeFunction{0x7000, 0x7010, b.unwind()}));
  // Unwind info outside the image.
  b.entry(0x3100, 0x3110, 0xFFFFFFF0);
  // A chained entry whose parent RUNTIME_FUNCTION would run past the end of the image.
  b.entry(0x3200, 0x3210, ImageBuilder::kSize - 6);
  b.image[ImageBuilder::kSize - 6] = 1 | (0x4 << 3);
  // A chain that names itself.
  const uint32_t self = b.nextUnwind;
  b.entry(0x3300, 0x3310, b.unwind(ImageBuilder::RuntimeFunction{0x3300, 0x3310, self}));
  const std::vector<uint8_t> mapped = b.build();
  const CodeImage image(mapped);
  CHECK(image.valid());
  CHECK(image.function_start(0x2038) == 0x2000);
  CHECK(image.function_start(0x2048) == 0x2000);
  CHECK(image.function(0x2038).data() == mapped.data() + 0x2000);
  CHECK(image.function(0x2038).size() == 0x50);
  CHECK(image.function(0x2000).size() == 0x50);
  for (const uint64_t rva : {0x3008, 0x3108, 0x3208, 0x3308}) {
    CHECK(image.function(rva).empty());
    CHECK(image.function_start(rva) == 0);
  }
}

void map_pe_file_lays_out_by_rva() {
  ImageBuilder b;
  b.function(0x1000, filled(0x20, 0xC3));
  const std::filesystem::path dir = std::filesystem::temp_directory_path() / "pm_sdk_code_test";
  std::filesystem::create_directories(dir);
  auto write = [&](const char* name, const std::vector<uint8_t>& bytes) {
    const std::filesystem::path path = dir / name;
    std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    return path;
  };
  const std::vector<uint8_t> file = b.file();
  CHECK(file.size() != b.build().size());
  CHECK(map_pe_file(write("good.dll", file)) == b.build());
  CHECK(CodeImage(map_pe_file(dir / "good.dll")).function(0x1010).size() == 0x20);

  CHECK(map_pe_file(dir / "missing.dll").empty());
  CHECK(map_pe_file(write("truncated.dll", std::vector<uint8_t>(file.begin(), file.begin() + 0x100))).empty());
  CHECK(map_pe_file(write("short.dll", std::vector<uint8_t>(file.begin(), file.end() - 0x10))).empty());
  std::vector<uint8_t> bad = file;
  bad[0] = 'X';
  CHECK(map_pe_file(write("magic.dll", bad)).empty());
  bad = file;
  bad[0x58] = 0x0B;  // PE32, not PE32+
  bad[0x59] = 0x01;
  CHECK(map_pe_file(write("pe32.dll", bad)).empty());
  std::filesystem::remove_all(dir);
}

void call_targets() {
  Asm a{0x1000};
  a.rel({0xE8}, 0x5000);    // call 0x5000
  a.rel({0xE8}, 0x1010);    // call 0x1010, inside
  a.rel({0xE9}, 0x1010);    // jmp 0x1010, inside
  a.raw({0x90, 0x90});
  a.raw({0xC3});            // 0x1010
  a.rel({0xE9}, 0x6000);    // jmp 0x6000, a tail call
  const CodeFacts f = read_code(a.bytes, 0x1000);
  CHECK((f.callTargets == std::vector<uint64_t>{0x5000, 0x6000}));
  CHECK(f.normalized.size() == 7);
  CHECK(f.accesses.empty());
  CHECK(f.complete);
}

void byte_store_with_imm() {
  const CodeFacts f = facts({0xC6, 0x87, 0xD8, 0x00, 0x00, 0x00, 0x01});  // mov byte ptr [rdi+0xD8], 1
  CHECK(f.accesses.size() == 1);
  if (f.accesses.size() != 1) return;
  const Access& a = f.accesses[0];
  CHECK(a.at == 0x1000);
  CHECK(a.disp == 0xD8);
  CHECK(a.store);
  CHECK(a.hasImm);
  CHECK(a.imm == 1);
  CHECK(f.complete);
}

void register_store_has_no_imm() {
  const CodeFacts f = facts({0x40, 0x88, 0xAF, 0xF3, 0x00, 0x00, 0x00});  // mov byte ptr [rdi+0xF3], bpl
  CHECK(f.accesses.size() == 1);
  if (f.accesses.size() != 1) return;
  CHECK(f.accesses[0].disp == 0xF3);
  CHECK(f.accesses[0].store);
  CHECK(!f.accesses[0].hasImm);

  // mov qword ptr [rdi+0x20], rax; mov dword ptr [rbx-0x10], 0x12345678
  const CodeFacts g = facts({0x48, 0x89, 0x47, 0x20, 0xC7, 0x43, 0xF0, 0x78, 0x56, 0x34, 0x12});
  CHECK(g.accesses.size() == 2);
  if (g.accesses.size() != 2) return;
  CHECK(g.accesses[0].disp == 0x20 && g.accesses[0].store && !g.accesses[0].hasImm);
  CHECK(g.accesses[1].at == 0x1004);
  CHECK(g.accesses[1].disp == -0x10 && g.accesses[1].store && g.accesses[1].hasImm);
  CHECK(g.accesses[1].imm == 0x12345678);
}

void load_is_not_store() {
  const CodeFacts f = facts({0x80, 0xB8, 0xD8, 0x00, 0x00, 0x00, 0x00});  // cmp byte ptr [rax+0xD8], 0
  CHECK(f.accesses.size() == 1);
  if (f.accesses.size() != 1) return;
  CHECK(f.accesses[0].disp == 0xD8);
  CHECK(!f.accesses[0].store);
  CHECK(!f.accesses[0].hasImm);

  // mov eax, dword ptr [rdi+0xD8]; movss xmm0, dword ptr [rcx+0x3C]; movss dword ptr [rcx+0x40], xmm0
  const CodeFacts g = facts({0x8B, 0x87, 0xD8, 0x00, 0x00, 0x00, 0xF3, 0x0F, 0x10, 0x41, 0x3C, 0xF3, 0x0F, 0x11,
                             0x41, 0x40});
  CHECK(g.accesses.size() == 3);
  if (g.accesses.size() != 3) return;
  CHECK(!g.accesses[0].store && g.accesses[0].disp == 0xD8);
  CHECK(!g.accesses[1].store && g.accesses[1].disp == 0x3C);
  CHECK(g.accesses[2].store && g.accesses[2].disp == 0x40);
}

void rip_and_rsp_are_not_field_accesses() {
  CHECK(facts({0xC6, 0x05, 0x10, 0x20, 0x30, 0x00, 0x01}).accesses.empty());  // mov byte ptr [rip+X], 1
  CHECK(facts({0xC6, 0x44, 0x24, 0x20, 0x01}).accesses.empty());              // mov byte ptr [rsp+0x20], 1
  CHECK(facts({0xC6, 0x04, 0x08, 0x01}).accesses.empty());                    // mov byte ptr [rax+rcx], 1
  CHECK(facts({0x48, 0x8D, 0x4F, 0x20}).accesses.empty());                    // lea rcx, [rdi+0x20]
  // [r12+0x18] is a field access: r12 shares rsp's register bits only through REX.B.
  const CodeFacts f = facts({0x41, 0xC6, 0x44, 0x24, 0x18, 0x01});  // mov byte ptr [r12+0x18], 1
  CHECK(f.accesses.size() == 1 && f.accesses[0].disp == 0x18);
}

// Whether each access's base provably holds `this` (rcx at entry): throughout the function, or on
// every path that reaches the access.
std::vector<bool> this_bases(std::initializer_list<uint8_t> b) {
  std::vector<bool> out;
  for (const Access& a : facts(b).accesses) out.push_back(a.thisBase);
  return out;
}

void this_registers() {
  // mov byte ptr [rcx+0xD8], 1
  const CodeFacts f = facts({0xC6, 0x81, 0xD8, 0x00, 0x00, 0x00, 0x01});
  CHECK(f.accesses.size() == 1 && f.accesses[0].base == 1 && f.accesses[0].thisBase);

  // push rdi; mov rdi, rcx; mov byte ptr [rdi+0xD8], 1; mov byte ptr [rdi+0xF3], bpl;
  // movss xmm7, xmm6; pop rdi; ret
  CHECK((this_bases({0x57, 0x48, 0x8B, 0xF9, 0xC6, 0x87, 0xD8, 0x00, 0x00, 0x00, 0x01, 0x40, 0x88, 0xAF, 0xF3,
                     0x00, 0x00, 0x00, 0xF3, 0x0F, 0x10, 0xFE, 0x5F, 0xC3}) == std::vector<bool>{true, true}));
  // The copy written the other way: mov rdi, rcx as 89 /r.
  CHECK((this_bases({0x48, 0x89, 0xCF, 0xC6, 0x47, 0x08, 0x01}) == std::vector<bool>{true}));

  // push rdi; mov rdi, rcx; mov rax, [rdi+0x40]; mov byte ptr [rax+0xF3], 1; pop rdi; ret: rax holds
  // another object.
  const CodeFacts other = facts({0x57, 0x48, 0x8B, 0xF9, 0x48, 0x8B, 0x47, 0x40, 0xC6, 0x80, 0xF3, 0x00, 0x00,
                                 0x00, 0x01, 0x5F, 0xC3});
  CHECK(other.accesses.size() == 2);
  if (other.accesses.size() == 2) {
    CHECK(other.accesses[0].base == 7 && other.accesses[0].thisBase);
    CHECK(other.accesses[1].base == 0 && !other.accesses[1].thisBase);
  }

  // A register written later by something else still holds this before that write, the load that
  // overwrites it included (it reads its base first), but not after it.
  // mov rdi, rcx; mov byte ptr [rdi+8], 1; mov rdi, [rdi+0x10]; mov byte ptr [rdi+8], 1
  CHECK((this_bases({0x48, 0x8B, 0xF9, 0xC6, 0x47, 0x08, 0x01, 0x48, 0x8B, 0x7F, 0x10, 0xC6, 0x47, 0x08, 0x01}) ==
         std::vector<bool>{true, true, false}));
  // The paths meet: a copy, then a branch over a call that keeps rdi, then the access, then rdi
  // overwritten (GrabNetworked's shape on 26953584).
  // mov rdi, rcx; test edx, edx; jne +5; call; mov byte ptr [rdi+8], 0; mov rdi, [rdi+0x20]; ret
  CHECK((this_bases({0x48, 0x8B, 0xF9, 0x85, 0xD2, 0x75, 0x05, 0xE8, 0xF4, 0x0F, 0x00, 0x00, 0xC6, 0x47, 0x08,
                     0x00, 0x48, 0x8B, 0x7F, 0x20, 0xC3}) == std::vector<bool>{true, true}));
  // ... but not where one of the paths has overwritten it:
  // mov rdi, rcx; test edx, edx; jne +4; mov rdi, [rdi+0x20]; mov byte ptr [rdi+8], 0; ret
  CHECK((this_bases({0x48, 0x8B, 0xF9, 0x85, 0xD2, 0x75, 0x04, 0x48, 0x8B, 0x7F, 0x20, 0xC6, 0x47, 0x08, 0x00,
                     0xC3}) == std::vector<bool>{true, false}));
  // ... nor in a loop whose back edge brings it overwritten:
  // mov rdi, rcx; L: mov byte ptr [rdi+8], 1; mov rdi, [rdi+0x10]; test rdi, rdi; jne L; ret
  CHECK((this_bases({0x48, 0x8B, 0xF9, 0xC6, 0x47, 0x08, 0x01, 0x48, 0x8B, 0x7F, 0x10, 0x48, 0x85, 0xFF, 0x75,
                     0xF3, 0xC3}) == std::vector<bool>{false, false}));
  // mov rdi, rcx; xor edi, edi; mov byte ptr [rdi+8], 1
  CHECK((this_bases({0x48, 0x8B, 0xF9, 0x31, 0xFF, 0xC6, 0x47, 0x08, 0x01}) == std::vector<bool>{false}));
  // rcx is volatile across a call: this before it, not after.
  // mov byte ptr [rcx+8], 1; call; mov byte ptr [rcx+8], 1
  CHECK((this_bases({0xC6, 0x41, 0x08, 0x01, 0xE8, 0xFB, 0x0F, 0x00, 0x00, 0xC6, 0x41, 0x08, 0x01}) ==
         std::vector<bool>{true, false}));
  // A copy of rcx before anything writes it still holds this after a call:
  // mov rdi, rcx; call; mov byte ptr [rdi+8], 1
  CHECK((this_bases({0x48, 0x8B, 0xF9, 0xE8, 0xF8, 0x0F, 0x00, 0x00, 0xC6, 0x47, 0x08, 0x01}) ==
         std::vector<bool>{true}));
  // ... but not one made after a copy into rcx: mov rcx, rdx; mov rdi, rcx; mov byte ptr [rdi+8], 1
  CHECK((this_bases({0x48, 0x8B, 0xCA, 0x48, 0x8B, 0xF9, 0xC6, 0x47, 0x08, 0x01}) == std::vector<bool>{false}));
  // ... nor one made after the call: call; mov rdi, rcx; mov byte ptr [rdi+8], 1
  CHECK((this_bases({0xE8, 0xFB, 0x0F, 0x00, 0x00, 0x48, 0x8B, 0xF9, 0xC6, 0x47, 0x08, 0x01}) ==
         std::vector<bool>{false}));
  // ... nor one some calls skip: test edx, edx; je +3; mov rdi, rcx; call; mov byte ptr [rdi+8], 1
  CHECK((this_bases({0x85, 0xD2, 0x74, 0x03, 0x48, 0x8B, 0xF9, 0xE8, 0xF4, 0x0F, 0x00, 0x00, 0xC6, 0x47, 0x08,
                     0x01}) == std::vector<bool>{false}));
  // mov edi, ecx: a 32-bit copy drops the upper half.
  CHECK((this_bases({0x8B, 0xF9, 0xC6, 0x47, 0x08, 0x01}) == std::vector<bool>{false}));
  // mov rdi, rcx; pop rdi with no push of rdi; mov byte ptr [rdi+8], 1
  CHECK((this_bases({0x48, 0x8B, 0xF9, 0x5F, 0xC6, 0x47, 0x08, 0x01}) == std::vector<bool>{false}));
  // An argument register never written holds no this: mov byte ptr [rdx+8], 1
  CHECK((this_bases({0xC6, 0x42, 0x08, 0x01}) == std::vector<bool>{false}));
  // Copies among themselves, never from rcx: mov rdi, rsi; mov rsi, rdi; mov byte ptr [rdi+8], 1
  CHECK((this_bases({0x48, 0x8B, 0xFE, 0x48, 0x8B, 0xF7, 0xC6, 0x47, 0x08, 0x01}) == std::vector<bool>{false}));
  // A byte register without REX names the high byte: mov rbx, rcx; mov bh, 1 writes rbx.
  CHECK((this_bases({0x48, 0x8B, 0xD9, 0xB7, 0x01, 0xC6, 0x43, 0x08, 0x01}) == std::vector<bool>{false}));
}

// A method shaped like IL2CPP's: its runtime-metadata init check on `flag`, a load of `data`, and a
// call. With `setFlag` 0 the init check sets some other byte, so the leading cmp is not its flag.
std::vector<std::string> method(uint64_t start, uint64_t flag, uint64_t data, uint64_t setFlag = 0) {
  Asm a{start};
  a.raw({0x48, 0x83, 0xEC, 0x28});            // sub rsp, 0x28
  a.rel({0x80, 0x3D}, flag, {0x00});          // cmp byte ptr [rip+flag], 0
  a.raw({0x75, 0x0E});                        // jne past the init
  a.rel({0x48, 0x8D, 0x0D}, data);            // lea rcx, [rip+data]
  a.rel({0xC6, 0x05}, setFlag ? setFlag : flag, {0x01});  // mov byte ptr [rip+flag], 1
  a.rel({0x48, 0x8B, 0x05}, data);            // mov rax, [rip+data]
  a.rel({0xE8}, 0x9000);                      // call 0x9000
  a.raw({0x48, 0x83, 0xC4, 0x28, 0xC3});      // add rsp, 0x28; ret
  return read_code(a.bytes, start).normalized;
}

void normalized_masks_own_flag() {
  const auto base = method(0x1000, 0x8000, 0x8100);
  CHECK(base.size() == 9);
  CHECK(base == method(0x3000, 0x8000, 0x8100));  // the place does not matter
  CHECK(base == method(0x3000, 0x8010, 0x8100));  // nor the method's own flag
  CHECK(base != method(0x3000, 0x8000, 0x8108));  // another rip-relative target does
  // Without the later store of 1, the leading cmp is not the init flag, and its target counts.
  CHECK(method(0x1000, 0x8000, 0x8100, 0x8200) != method(0x3000, 0x8010, 0x8100, 0x8200));
}

// A switch as MSVC compiles it, shaped like the real one at 0x4E3230: the case number indexes the
// case RVAs after the code, read relative to the image base, and jumps there. With `bytes` it first
// indexes a byte table of case indices that follows them. `sib` 0x80 is [r8+rax*4+disp].
// `byIndex` reads the byte table with the image base as the index, [rax+r8+BYTES], and without
// `imageBase` r8 is copied from rcx rather than set to the image base.
std::vector<uint8_t> switch_method(uint64_t start, bool bytes, uint8_t sib = 0x80, bool byIndex = false,
                                   bool imageBase = true) {
  Asm a{start};
  a.raw({0x48, 0x83, 0xEC, 0x28});                         // sub rsp, 0x28
  a.raw({0x83, 0xFA, static_cast<uint8_t>(bytes ? 3 : 2)});  // cmp edx, n
  a.raw({0x77, 0x00});                                     // ja default
  const size_t ja = a.bytes.size() - 1;
  a.raw({0x48, 0x63, 0xC2});           // movsxd rax, edx
  if (imageBase)
    a.rel({0x4C, 0x8D, 0x05}, 0);  // lea r8, [__ImageBase]
  else
    a.raw({0x49, 0x89, 0xC8});     // mov r8, rcx
  size_t byteRef = 0;
  if (bytes) {
    // movzx eax, byte ptr [r8+rax+BYTES], or [rax+r8+BYTES]
    a.raw({static_cast<uint8_t>(byIndex ? 0x42 : 0x41), 0x0F, 0xB6, 0x84, 0x00, 0, 0, 0, 0});
    byteRef = a.bytes.size() - 4;
  }
  a.raw({0x41, 0x8B, 0x94, sib, 0, 0, 0, 0});  // mov edx, [r8+rax*4+TABLE]
  const size_t tableRef = a.bytes.size() - 4;
  a.raw({0x49, 0x03, 0xD0, 0xFF, 0xE2});  // add rdx, r8; jmp rdx
  std::vector<uint64_t> cases;
  for (const uint8_t disp : std::initializer_list<uint8_t>{0x20, 0x28, 0x30}) {
    cases.push_back(a.here());
    a.raw({0x48, 0x8B, 0x41, disp, 0x48, 0x83, 0xC4, 0x28, 0xC3});  // mov rax, [rcx+disp]; add rsp, 0x28; ret
  }
  const uint64_t fallback = a.here();
  a.raw({0x33, 0xC0, 0x48, 0x83, 0xC4, 0x28, 0xC3});  // xor eax, eax; add rsp, 0x28; ret
  a.bytes[ja] = static_cast<uint8_t>(fallback - (start + ja + 1));
  while (a.bytes.size() % 4) a.raw({0xCC});
  a.put32(tableRef, a.here());
  for (const uint64_t c : cases) a.dd(c);
  if (bytes) {
    a.put32(byteRef, a.here());
    a.raw({0x00, 0x01, 0x01, 0x02});
  }
  return a.bytes;
}

void switch_tables_are_data() {
  for (const bool bytes : {false, true}) {
    const std::vector<uint8_t> fn = switch_method(0x4000, bytes);
    const CodeFacts f = read_code(fn, 0x4000);
    CHECK(f.complete);
    // Only the three cases' loads: nothing read from the tables as code.
    CHECK(f.accesses.size() == 3);
    for (const Access& a : f.accesses) CHECK(!a.store && (a.disp == 0x20 || a.disp == 0x28 || a.disp == 0x30));
    CHECK(f.callTargets.empty());
    size_t cases = 0, byteTables = 0;
    for (const std::string& t : f.normalized) {
      cases += t.starts_with("dd +");
      byteTables += t.starts_with("db ");
    }
    CHECK(cases == 3);
    CHECK(byteTables == (bytes ? 1u : 0u));
    // Two copies at other places normalise equal, the tables' RVAs included.
    const CodeFacts g = read_code(switch_method(0x7340, bytes), 0x7340);
    CHECK(g.complete);
    CHECK(f.normalized == g.normalized);
  }
}

void byte_table_indexed_by_the_image_base() {
  const std::vector<uint8_t> fn = switch_method(0x4000, true, 0x80, true);
  const CodeFacts f = read_code(fn, 0x4000);
  CHECK(f.complete);
  CHECK(f.accesses.size() == 3);
  size_t byteTables = 0;
  for (const std::string& t : f.normalized) byteTables += t.starts_with("db ");
  CHECK(byteTables == 1);
  CHECK(f.normalized == read_code(switch_method(0x7340, true, 0x80, true), 0x7340).normalized);
}

void unknown_in_function_data_is_incomplete() {
  // In-function RVAs read through registers not known to hold the image base.
  for (const bool bytes : {false, true}) {
    const CodeFacts f = read_code(switch_method(0x4000, bytes, 0x80, false, false), 0x4000);
    CHECK(!f.complete);
  }
  // A byte table with no case table to index.
  Asm c{0x1000};
  c.rel({0x4C, 0x8D, 0x05}, 0);                          // lea r8, [__ImageBase]
  c.raw({0x41, 0x0F, 0xB6, 0x84, 0x00});                 // movzx eax, byte ptr [r8+rax+BYTES]
  c.dd(0x1000 + c.bytes.size() + 5);
  c.raw({0xC3, 0x00, 0x01});
  CHECK(!read_code(c.bytes, 0x1000).complete);
  // A case table whose first entry is not in the function.
  Asm d{0x1000};
  d.rel({0x4C, 0x8D, 0x05}, 0);                          // lea r8, [__ImageBase]
  d.raw({0x41, 0x8B, 0x94, 0x80});                       // mov edx, [r8+rax*4+TABLE]
  d.dd(0x1000 + d.bytes.size() + 4 + 3);
  d.raw({0x41, 0xFF, 0xE0});                             // jmp r8
  d.dd(0xFFFFFFFF);
  CHECK(!read_code(d.bytes, 0x1000).complete);
  // An in-function disp32 with no base register.
  Asm e{0x1000};
  e.raw({0x8B, 0x04, 0x85});  // mov eax, [rax*4+TABLE]
  e.dd(0x1008);
  e.raw({0xC3, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00});
  CHECK(!read_code(e.bytes, 0x1000).complete);

  // A table read at scale 8: not a shape the reader knows.
  CHECK(!read_code(switch_method(0x4000, false, 0xC0), 0x4000).complete);
  // A case that lands inside an instruction.
  std::vector<uint8_t> fn = switch_method(0x4000, false);
  fn[fn.size() - 4] += 1;
  CHECK(!read_code(fn, 0x4000).complete);
  // A rip-relative read of data inside the function.
  Asm a{0x1000};
  a.rel({0x8B, 0x05}, 0x1008);  // mov eax, [rip+0x1008]
  a.raw({0xC3, 0xCC, 0x00, 0x00, 0x00, 0x00});
  CHECK(!read_code(a.bytes, 0x1000).complete);
  // A lea of an in-function address is not a read.
  Asm b{0x1000};
  b.rel({0x48, 0x8D, 0x05}, 0x1007);  // lea rax, [rip+0x1007]
  b.raw({0xC3});
  CHECK(read_code(b.bytes, 0x1000).complete);
}

void undecodable_instructions_fail_closed() {
  // vmovss xmm0, [rdi+0x20]: HDE64 would read C5 as an error, then FA as cli and the rest as a fake
  // adc store to [rdi+0x20].
  const CodeFacts f = facts({0xC5, 0xFA, 0x10, 0x47, 0x20, 0xC6, 0x87, 0xD8, 0x00, 0x00, 0x00, 0x01, 0xC3});
  CHECK(!f.complete);
  CHECK(f.normalized.size() == 3);
  if (f.normalized.size() == 3) {
    CHECK(f.normalized[0] == "?c5fa104720");
    CHECK(f.normalized[1] == "c687d800000001");
  }
  CHECK(f.accesses.size() == 1);
  if (f.accesses.size() == 1) CHECK(f.accesses[0].disp == 0xD8 && f.accesses[0].store);

  // Each of these decodes to its own length, so the ret after it is read as a ret.
  for (const std::vector<uint8_t>& insn : std::vector<std::vector<uint8_t>>{
           {0x66, 0x0F, 0x38, 0x00, 0xC1},              // pshufb xmm0, xmm1
           {0x66, 0x0F, 0x3A, 0x0F, 0xC1, 0x08},        // palignr xmm0, xmm1, 8
           {0xC4, 0xE2, 0x79, 0x00, 0x44, 0x24, 0x10},  // vpshufb xmm0, xmm0, [rsp+0x10]
           {0xC4, 0xE3, 0x79, 0x0F, 0xC1, 0x08},        // vpalignr xmm0, xmm0, xmm1, 8
           {0xC5, 0xF9, 0x70, 0xC1, 0x1B},              // vpshufd xmm0, xmm1, 0x1B
           {0xC5, 0xF8, 0x77},                          // vzeroupper
           {0x62, 0xF1, 0x7C, 0x48, 0x10, 0x47, 0x01}}) {  // vmovups zmm0, [rdi+0x40]
    std::vector<uint8_t> fn = insn;
    fn.push_back(0xC3);
    const CodeFacts g = read_code(fn, 0x1000);
    CHECK(!g.complete);
    CHECK(g.normalized.size() == 2);
    CHECK(!g.normalized.empty() && g.normalized.back() == "c3");
  }

  // An opcode HDE64 rejects outright (push es is invalid in 64-bit mode).
  CHECK(!facts({0x06, 0xC3}).complete);
}

// Native UnityPlayer sites, resolved over an image built as UnityPlayer.dll would be: its .text spans
// the image, and it exports one function.
const std::vector<uint8_t> kSiteBytes = {0x48, 0x8B, 0x51, 0x60, 0x48, 0x8B, 0x05, 0x11, 0x22, 0x33, 0x44, 0x48, 0x8B,
                                         0xCA, 0x48, 0xC1, 0xE9, 0x04, 0x4C, 0x8B, 0x80, 0x90, 0x00, 0x00, 0x00, 0xC3};
// 25 bytes, 21 of them not wildcards.
constexpr const char* kSitePattern = "48 8B 51 60 48 8B 05 ?? ?? ?? ?? 48 8B CA 48 C1 E9 04 4C 8B 80 90 00 00 00";

Result native(const EntryDesc& d, const CodeImage* unityPlayer) {
  const EntryDesc* entries[] = {&d};
  return resolve(entries, GameModel{}, nullptr, {}, unityPlayer).results[0];
}

EntryDesc site(const char* within, const char* pattern = kSitePattern, int32_t offset = 0) {
  return {.key = "UnityPlayer.Test", .kind = Kind::NativeSite, .assembly = "UnityPlayer", .pattern = pattern,
          .within = within, .patternOffset = offset};
}

void native_site_resolves_in_text() {
  ImageBuilder b;
  b.function(0x2000, kSiteBytes);
  const std::vector<uint8_t> mapped = b.build();
  const CodeImage image(mapped);
  const Result r = native(site(".text", kSitePattern, 4), &image);
  CHECK(r.status == Status::Resolved);
  CHECK(r.rva == 0x2004);  // `within` is no map key, so the entry is not blocked on it
  // The same entry with nothing to search, or where the pattern is not.
  CHECK(native(site(".text", kSitePattern, 4), nullptr).detail == "no UnityPlayer image");
  // A site of the IL2CPP runtime's is searched in GameAssembly's image, and UnityPlayer's does not stand in for it.
  EntryDesc runtime = site(".text", kSitePattern, 4);
  runtime.assembly = "GameAssembly";
  const EntryDesc* runtimeEntries[] = {&runtime};
  const Result inGame = resolve(runtimeEntries, GameModel{}, &image, {}, nullptr).results[0];
  CHECK(inGame.status == Status::Resolved && inGame.rva == 0x2004);
  CHECK(native(runtime, &image).detail == "no GameAssembly image");
  ImageBuilder empty;
  const std::vector<uint8_t> none = empty.build();
  const CodeImage noSite(none);
  const Result missing = native(site(".text"), &noSite);
  CHECK(missing.status == Status::Missing && missing.detail == "the pattern is not in .text");
}

// The resolver never picks among candidates: two matches are Ambiguous, each one listed.
void native_site_twice_is_ambiguous() {
  ImageBuilder b;
  b.function(0x2000, kSiteBytes);
  b.function(0x3000, kSiteBytes);
  const std::vector<uint8_t> mapped = b.build();
  const CodeImage image(mapped);
  const Result r = native(site(".text"), &image);
  CHECK(r.status == Status::Ambiguous);
  CHECK(r.detail == "the pattern is in .text 2 times");
  CHECK((r.candidates == std::vector<std::string>{"0x2000", "0x3000"}));
}

// `within` an export bounds the search to that function, so a copy elsewhere does not count.
void native_site_within_an_export() {
  ImageBuilder b;
  b.function(0x2000, kSiteBytes);
  std::vector<uint8_t> exported = filled(0x10, 0xCC);
  exported.insert(exported.end(), kSiteBytes.begin(), kSiteBytes.end());
  b.function(0x3000, exported);
  b.exported = {{"UnityMain", 0x3000}};
  const std::vector<uint8_t> mapped = b.build();
  const CodeImage image(mapped);
  const Result r = native(site("UnityMain"), &image);
  CHECK(r.status == Status::Resolved && r.rva == 0x3010);
  CHECK(native(site(".text"), &image).status == Status::Ambiguous);
  const Result unknown = native(site("UnityShutdown"), &image);
  CHECK(unknown.status == Status::Missing && unknown.detail == "UnityPlayer exports no UnityShutdown");
}

// A native site is found by its pattern alone, in UnityPlayer, and lies inside the bytes it matched.
// A short pattern over the whole .text could match by chance, so it is refused there.
void native_site_malformed_is_missing() {
  ImageBuilder b;
  b.function(0x2000, kSiteBytes);
  const std::vector<uint8_t> mapped = b.build();
  const CodeImage image(mapped);
  EntryDesc d = site(".text");
  d.assembly = "SomethingElse";
  CHECK(native(d, &image).detail == "a native site's assembly must be UnityPlayer or GameAssembly");
  d = site(".text");
  d.name = "GetInternalAgent";
  CHECK(native(d, &image).detail == "a native site is found by its pattern alone");
  CHECK(native(site(nullptr), &image).detail == "a native site needs a pattern and where to search it");
  CHECK(native(site(".text", "48 8B 5"), &image).detail == "bad pattern \"48 8B 5\"");
  CHECK(native(site(".text", kSitePattern, 25), &image).detail == "the pattern's offset 25 is outside the pattern");
  CHECK(native(site(".text", kSitePattern, -1), &image).detail == "the pattern's offset -1 is outside the pattern");
  const Result shortPattern = native(site(".text", "48 8B 51 60 ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ??"), &image);
  CHECK(shortPattern.status == Status::Missing);
  CHECK(shortPattern.detail == "a pattern searched in .text needs at least 16 bytes that are not wildcards");
  for (const Result& r : {native(d, &image), shortPattern}) CHECK(r.rva == 0);
}

// A call target (kCallTarget): the entry names not the matched site but the function the call pinned inside
// the pattern jumps to. These bytes are the crowd steering loop's shape: cmp dword [rbx+disp32],0; je;
// lea r8,[rbx+disp32]; lea rdx,[rbx+disp32]; lea rcx,[rsp+disp8]; call rel32. The displacements and the rel32
// are wildcards, so a build that moves the fields or the function still matches; what the pattern pins is the
// call and its register roles (rbx the agent, rdx the position, r8 the target, rcx where the answer goes).
// The shape is the map's; the field offsets and the distance in it are made up.
constexpr const char* kCallSitePattern =
    "83 BB ?? ?? ?? ?? 00 74 34 4C 8D 83 ?? ?? ?? ?? 48 8D 93 ?? ?? ?? ?? 48 8D 4C 24 ?? E8 ?? ?? ?? ??";
const std::vector<uint8_t> kCallSiteBytes = {
    0x83, 0xBB, 0x3C, 0x02, 0x00, 0x00, 0x00, 0x74, 0x34, 0x4C, 0x8D, 0x83, 0x08, 0x02, 0x00, 0x00, 0x48,
    0x8D, 0x93, 0x40, 0x02, 0x00, 0x00, 0x48, 0x8D, 0x4C, 0x24, 0x38, 0xE8, 0xDF, 0x01, 0x00, 0x00, 0xC3};

// The entry at the call (its E8 is 28 bytes into the match) is the function the call jumps to: the call ends
// at 0x2021 and its rel32 of 0x1DF lands on 0x2200. The same pattern without the flag, at the lea's byte 16,
// is where that loop reads the agent's position from: its own instruction.
void call_target_resolves_to_the_function() {
  ImageBuilder b;
  b.function(0x2000, kCallSiteBytes);
  const std::vector<uint8_t> mapped = b.build();
  const CodeImage image(mapped);
  EntryDesc target = site(".text", kCallSitePattern, 28);
  target.flags = kCallTarget;
  const Result r = native(target, &image);
  CHECK(r.status == Status::Resolved && r.rva == 0x2200);
  const Result lea = native(site(".text", kCallSitePattern, 16), &image);
  CHECK(lea.status == Status::Resolved && lea.rva == 0x2010);
  // A call that jumps back: the rel32 is signed, as every call's is. The audited build's steering call
  // reaches 0xD50 backwards, so the fixture mirrors that distance.
  ImageBuilder back;
  std::vector<uint8_t> near = kCallSiteBytes;
  near[29] = 0xB1;
  near[30] = 0xF2;
  near[31] = 0xFF;
  near[32] = 0xFF;
  back.function(0x5000, near);
  const std::vector<uint8_t> backMapped = back.build();
  const CodeImage backImage(backMapped);
  EntryDesc backTarget = site(".text", kCallSitePattern, 28);
  backTarget.flags = kCallTarget;
  const Result r2 = native(backTarget, &backImage);
  CHECK(r2.status == Status::Resolved && r2.rva == 0x42D2);  // 0x5021 - 0xD4F
}

// The pattern's lea names the position as rbx's field; one that reads it through another register is another
// call site, and nothing matches: this is why the roles are fixed while the displacements wander.
void call_target_near_miss_is_missing() {
  ImageBuilder b;
  std::vector<uint8_t> miss = kCallSiteBytes;
  miss[18] = 0x81;  // lea rax,[rcx+disp32]: neither rbx nor rdx
  b.function(0x2000, miss);
  const std::vector<uint8_t> mapped = b.build();
  const CodeImage image(mapped);
  const Result r = native(site(".text", kCallSitePattern, 16), &image);
  CHECK(r.status == Status::Missing && r.detail == "the pattern is not in .text");
  EntryDesc target = site(".text", kCallSitePattern, 28);
  target.flags = kCallTarget;
  CHECK(native(target, &image).status == Status::Missing);
}

// A call whose rel32 leaves the searched code is refused: an entry may not name code the resolver never read.
void call_target_outside_the_code_is_missing() {
  ImageBuilder b;
  std::vector<uint8_t> far = kCallSiteBytes;
  far[29] = 0x00;
  far[30] = 0x00;
  far[31] = 0x00;
  far[32] = 0x0F;  // 0x0F000000 ahead: past the end of .text
  b.function(0x2000, far);
  const std::vector<uint8_t> mapped = b.build();
  const CodeImage image(mapped);
  EntryDesc target = site(".text", kCallSitePattern, 28);
  target.flags = kCallTarget;
  const Result r = native(target, &image);
  CHECK(r.status == Status::Missing);
  CHECK(r.detail == "the call at 0x201c targets 0xf002021, outside .text");
  CHECK(r.rva == 0);
}

// The rule needs its E8 at patternOffset and the whole call inside the pattern, and belongs to native sites
// alone: a map header that asks for it elsewhere is malformed, not half-honoured.
void call_target_malformed_is_missing() {
  ImageBuilder b;
  b.function(0x2000, kCallSiteBytes);
  b.exported = {{"UnityMain", 0x2000}};
  const std::vector<uint8_t> mapped = b.build();
  const CodeImage image(mapped);
  EntryDesc noE8 = site(".text", kCallSitePattern, 0);  // the cmp's 83 is not a call
  noE8.flags = kCallTarget;
  CHECK(native(noE8, &image).detail == "the call-target pattern holds no E8 at its offset 0");
  EntryDesc shortPattern = site("UnityMain", "E8 ?? ?? ??");  // the rel32 lies past the pattern's end
  shortPattern.flags = kCallTarget;
  CHECK(native(shortPattern, &image).detail == "the call at the pattern's offset 0 does not fit inside the pattern");
  EntryDesc wrongKind{.key = "Type.X", .kind = Kind::Type, .flags = kCallTarget, .name = "X"};
  CHECK(native(wrongKind, &image).detail == "a call target is a native site rule");
}

// The .text section by name: the bytes the loader maps there and where.
void section_by_name() {
  ImageBuilder b;
  const std::vector<uint8_t> mapped = b.build();
  const CodeImage image(mapped);
  uint64_t rva = 0;
  const std::span<const uint8_t> text = image.section(".text", rva);
  CHECK(rva == ImageBuilder::kSection && text.size() == ImageBuilder::kSize - ImageBuilder::kSection);
  CHECK(text.data() == mapped.data() + ImageBuilder::kSection);
  CHECK(image.section(".data", rva).empty());
}

}  // namespace

// The runtime's invoker for a method with no code raises and stops; any other function gives control back.
void returns_tells_a_stub_that_never_does() {
  const std::vector<uint8_t> missing{0x48, 0x83, 0xEC, 0x28, 0x48, 0x8B, 0xCA, 0x33, 0xD2, 0xE8, 0x32, 0x02, 0x00, 0x00, 0xCC};
  CHECK(!read_code(missing, 0x1000).returns);
  const std::vector<uint8_t> ret{0x48, 0x83, 0xEC, 0x28, 0x48, 0x83, 0xC4, 0x28, 0xC3};
  CHECK(read_code(ret, 0x1000).returns);
  const std::vector<uint8_t> tail{0x48, 0x8B, 0xCA, 0xE9, 0x00, 0x10, 0x00, 0x00};  // a jump out of the function
  CHECK(read_code(tail, 0x1000).returns);
  const std::vector<uint8_t> indirect{0x48, 0x8B, 0xCA, 0xFF, 0xE0};  // jmp rax
  CHECK(read_code(indirect, 0x1000).returns);
  const std::vector<uint8_t> inner{0xEB, 0x00, 0xCC};  // a jump inside it gives nothing back
  CHECK(!read_code(inner, 0x1000).returns);
  const std::vector<uint8_t> leaf{0x48, 0x8B, 0xC1, 0xC3};
  CHECK(read_leaf(leaf, 0x1000).returns);
  // A leaf's tail jump goes where this reader cannot follow, so it does not say that the code comes back.
  const std::vector<uint8_t> leafTail{0x48, 0x8B, 0xC1, 0xE9, 0x00, 0x10, 0x00, 0x00};
  CHECK(read_leaf(leafTail, 0x1000).complete);
  CHECK(!read_leaf(leafTail, 0x1000).returns);
  // A virtual method's dispatch stub ends in a jump through a register, as the full reader's code may: it calls
  // nothing directly, so it is read in full, and like a tail jump it does not say that the code comes back.
  // mov rdx, [rcx]; mov rax, [rdx+0x408]; mov rdx, [rdx+0x410]; jmp rax
  const std::vector<uint8_t> dispatch{0x48, 0x8B, 0x11, 0x48, 0x8B, 0x82, 0x08, 0x04, 0x00, 0x00,
                                      0x48, 0x8B, 0x92, 0x10, 0x04, 0x00, 0x00, 0xFF, 0xE0};
  const CodeFacts stub = read_leaf(dispatch, 0x1000);
  CHECK(stub.complete);
  CHECK(!stub.returns);
  CHECK(stub.callTargets.empty());
  CHECK(stub.accesses.size() == 3);
  // An indirect call is not the leaf's end: what follows it is not read as straight-line code.
  const std::vector<uint8_t> indirectCall{0xFF, 0xD0, 0xC3};  // call rax; ret
  CHECK(!read_leaf(indirectCall, 0x1000).complete);
}

// A leaf's field accesses, as a constructor that stores its defaults and tail-jumps to its base has them:
// through rcx they are through `this` until something writes rcx, and a base just loaded from a fixed
// address is a runtime slot. The offsets are made up, not any game type's.
void leaf_accesses() {
  // mov dword [rcx+0x2C], 0x3FCCCCCD; mov rcx, [rcx+0x18]; mov dword [rcx+0x3C], 0x40400000;
  // mov rax, [rip+0x100]; mov edx, [rax+0x58]; jmp out
  const std::vector<uint8_t> code{0xC7, 0x81, 0x2C, 0x00, 0x00, 0x00, 0xCD, 0xCC, 0xCC, 0x3F,
                                  0x48, 0x8B, 0x49, 0x18,
                                  0xC7, 0x81, 0x3C, 0x00, 0x00, 0x00, 0x00, 0x00, 0x40, 0x40,
                                  0x48, 0x8B, 0x05, 0x00, 0x01, 0x00, 0x00,
                                  0x8B, 0x90, 0x58, 0x00, 0x00, 0x00,
                                  0xE9, 0x00, 0x10, 0x00, 0x00};
  const CodeFacts f = read_leaf(code, 0x1000);
  CHECK(f.complete);
  CHECK(f.accesses.size() == 4);
  if (f.accesses.size() != 4) return;
  CHECK(f.accesses[0].disp == 0x2C && f.accesses[0].store && f.accesses[0].hasImm &&
        f.accesses[0].imm == 0x3FCCCCCD && f.accesses[0].thisBase && !f.accesses[0].global);
  CHECK(f.accesses[1].disp == 0x18 && !f.accesses[1].store && f.accesses[1].thisBase);  // the load writes rcx
  CHECK(f.accesses[2].disp == 0x3C && f.accesses[2].store && !f.accesses[2].thisBase);
  CHECK(f.accesses[3].disp == 0x58 && !f.accesses[3].thisBase && f.accesses[3].global);
  // A leaf that branches back is not read: it gives no complete facts to decide by.
  const std::vector<uint8_t> back{0xC7, 0x81, 0x2C, 0x00, 0x00, 0x00, 0xCD, 0xCC, 0xCC, 0x3F, 0xEB, 0xF4, 0xC3};
  CHECK(!read_leaf(back, 0x1000).complete);
}

// A leaf may branch forward, as a lambda's null check does (p?.player): every instruction up to the last ret that
// no branch passes is read, so the code after the first ret counts too.
void leaf_forward_branches() {
  // test rdx, rdx; je +5; mov rax, [rdx+0x38]; ret; xor eax, eax; ret
  const std::vector<uint8_t> nullCheck{0x48, 0x85, 0xD2, 0x74, 0x05, 0x48, 0x8B, 0x42, 0x38, 0xC3, 0x33, 0xC0, 0xC3};
  const CodeFacts f = read_leaf(nullCheck, 0x1000);
  CHECK(f.complete);
  CHECK(f.returns);
  CHECK(f.accesses.size() == 1);
  // A call past a ret that a branch reaches is the leaf's own: test rcx, rcx; jne +1; ret; jmp out
  const std::vector<uint8_t> past{0x48, 0x85, 0xC9, 0x75, 0x01, 0xC3, 0xE9, 0x00, 0x10, 0x00, 0x00};
  const CodeFacts g = read_leaf(past, 0x1000);
  CHECK(g.complete);
  CHECK(g.callTargets.size() == 1 && g.callTargets[0] == 0x1000 + 11 + 0x1000);
  // Without the branch, what follows the ret is another function's and is not read.
  const std::vector<uint8_t> after{0x48, 0x85, 0xC9, 0xC3, 0xE9, 0x00, 0x10, 0x00, 0x00};
  CHECK(read_leaf(after, 0x1000).callTargets.empty());
  // A branch into the middle of an instruction, or out of the bytes read, is not accounted for.
  const std::vector<uint8_t> middle{0x74, 0x02, 0x48, 0x8B, 0x42, 0x38, 0xC3};  // je into the mov
  CHECK(!read_leaf(middle, 0x1000).complete);
  const std::vector<uint8_t> beyond{0x74, 0x10, 0xC3};
  CHECK(!read_leaf(beyond, 0x1000).complete);
}

// What a function reads at fixed addresses: every rip-relative operand outside it, in code order, as
// IL2CPP's code reads a runtime-metadata slot (mov r8, [rip+X] for a delegate's method, mov rcx,
// [rip+X] for a class to allocate) or a static. lea counts as well. In-function data (a switch table)
// is no such address. A leaf gives them too.
void data_refs() {
  Asm a{0x1000};
  a.rel({0x4C, 0x8B, 0x05}, 0x8000);  // mov r8, [rip -> 0x8000]
  a.rel({0x48, 0x8B, 0x0D}, 0x8010);  // mov rcx, [rip -> 0x8010]
  a.rel({0x48, 0x8D, 0x15}, 0x9000);  // lea rdx, [rip -> 0x9000]
  a.rel({0xE8}, 0x5000);              // call 0x5000: a call target, not data
  a.raw({0xC3});
  const CodeFacts f = read_code(a.bytes, 0x1000);
  CHECK(f.complete);
  CHECK((f.dataRefs == std::vector<uint64_t>{0x8000, 0x8010, 0x9000}));
  // mov rax, [rip+0x100] (to 0x1107); jmp out
  const std::vector<uint8_t> leaf{0x48, 0x8B, 0x05, 0x00, 0x01, 0x00, 0x00, 0xE9, 0x00, 0x10, 0x00, 0x00};
  const CodeFacts l = read_leaf(leaf, 0x1000);
  CHECK(l.complete);
  CHECK((l.dataRefs == std::vector<uint64_t>{0x1107}));
}

int main() {
  returns_tells_a_stub_that_never_does();
  leaf_accesses();
  leaf_forward_branches();
  function_bounds_from_pdata();
  chained_unwind_entry_maps_to_primary();
  map_pe_file_lays_out_by_rva();
  call_targets();
  data_refs();
  byte_store_with_imm();
  register_store_has_no_imm();
  load_is_not_store();
  rip_and_rsp_are_not_field_accesses();
  this_registers();
  normalized_masks_own_flag();
  switch_tables_are_data();
  byte_table_indexed_by_the_image_base();
  unknown_in_function_data_is_incomplete();
  undecodable_instructions_fail_closed();
  native_site_resolves_in_text();
  native_site_twice_is_ambiguous();
  native_site_within_an_export();
  native_site_malformed_is_missing();
  call_target_resolves_to_the_function();
  call_target_near_miss_is_missing();
  call_target_outside_the_code_is_missing();
  call_target_malformed_is_missing();
  section_by_name();
  return g_failures ? 1 : 0;
}
