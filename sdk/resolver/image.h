#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace pm::sdk {

// A PE32+ image laid out by RVA, as a loaded module is, the bounds of its functions from the
// exception directory's RUNTIME_FUNCTION table, its export table and its sections. It refers to the
// bytes, which must outlive it.
class CodeImage {
 public:
  explicit CodeImage(std::span<const uint8_t> mapped);

  // The headers parsed and the exception directory lies inside the image.
  bool valid() const { return valid_; }

  // The whole function containing rva. A chunk chained to another entry (UNW_FLAG_CHAININFO) belongs
  // to its primary function, and the span runs from the primary's start to the end of the last of
  // its chunks contiguous with it. Empty when rva is in no function, or when its chain is broken
  // (it leaves the image or the table, or loops).
  std::span<const uint8_t> function(uint64_t rva) const;
  // The start of that function, or 0 when there is none.
  uint64_t function_start(uint64_t rva) const;
  // The bytes from rva when no function of the table holds it: where a leaf function sits, which x64
  // gives no unwind data. They run to the next function the table lists, kMaxLeaf bytes at most, and
  // stay inside the image. Empty when a listed function holds rva, or rva leaves the image.
  std::span<const uint8_t> leaf(uint64_t rva) const;
  static constexpr size_t kMaxLeaf = 64;
  // The RVA of what the image exports under `name`. 0 when no export has that name, when more than
  // one does, when it is forwarded to another module (its RVA lies inside the export directory), or
  // when the export table or the address leaves the image.
  uint64_t exported(std::string_view name) const;
  // The eight bytes at rva, little-endian. None when they leave the image.
  std::optional<uint64_t> read64(uint64_t rva) const;
  // The optional header's ImageBase: the address the file was linked for, which its pointers assume.
  uint64_t image_base() const { return imageBase_; }
  // The bytes of the section named `name` (".text") as laid out by RVA, with its RVA in `rva`. Empty
  // when no section has that name, when more than one does, or when it leaves the image.
  std::span<const uint8_t> section(std::string_view name, uint64_t& rva) const;
  // The sections that hold code (IMAGE_SCN_MEM_EXECUTE: GameAssembly's managed code is in one named "il2cpp", not
  // .text), each as its RVA and its bytes laid out by RVA. One that leaves the image is left out.
  std::vector<std::pair<uint64_t, std::span<const uint8_t>>> code_sections() const;

 private:
  struct Chunk {
    uint32_t begin, end, unwind;
  };
  struct Section {
    std::string name;
    uint32_t rva, size, characteristics;
  };
  const Chunk* chunk_at(uint64_t rva) const;
  const Chunk* chunk_starting(uint32_t begin) const;
  // The begin of the primary entry the chunk's chain of unwind info ends at.
  std::optional<uint32_t> primary(Chunk chunk) const;
  // The primary function's own chunk, for rva.
  const Chunk* primary_chunk(uint64_t rva) const;

  std::span<const uint8_t> image_;
  std::vector<Chunk> chunks_;  // sorted by begin
  std::vector<Section> sections_;
  uint64_t imageBase_ = 0;
  uint32_t exportRva_ = 0, exportSize_ = 0;  // the export directory; size 0 when it is absent or outside
  bool valid_ = false;
};

// Reads a PE32+ file and lays it out by RVA, as the loader would, for the offline check. Empty when
// the file cannot be read or any header or section lies outside the file or the image.
std::vector<uint8_t> map_pe_file(const std::filesystem::path& file);

}  // namespace pm::sdk
