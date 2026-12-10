#include <cstdint>
#include <cstring>
#include <optional>
#include <string>
#include <vector>

#include "check.h"
#include "image.h"
#include "metadata.h"
#include "sdk_image_fixture.h"

using namespace pm::sdk;

namespace {

// A global-metadata.dat of version 31 with what the index reads: the string section, the method
// definitions (36 bytes: declaring type at 4, token at 24), the type definitions (88 bytes: the index of the type's
// own Il2CppType in the registration's table at 8, token at 84) and
// the image definitions (40 bytes: name at 0, first type at 8, type count at 12). The numbers are made up.
struct MetadataFile {
  int32_t version = 31;
  std::vector<uint8_t> bytes;

  struct Method {
    int32_t declaring;
    uint32_t token;
  };
  struct Image {
    std::string name;
    int32_t typeStart, typeCount;
  };

  std::vector<uint8_t> build(const std::vector<Method>& methods, const std::vector<uint32_t>& types,
                             const std::vector<Image>& images, const std::vector<int32_t>& byval = {}) {
    constexpr uint32_t header = 8 + 8 * 32;
    std::vector<uint8_t> out(header);
    const auto put32 = [&](size_t at, uint32_t v) { std::memcpy(out.data() + at, &v, 4); };
    put32(0, 0xFAB11BAF);
    put32(4, static_cast<uint32_t>(version));
    const auto add = [&](int index, const std::vector<uint8_t>& section) {
      put32(8 + 8 * index, static_cast<uint32_t>(out.size()));
      put32(12 + 8 * index, static_cast<uint32_t>(section.size()));
      out.insert(out.end(), section.begin(), section.end());
    };
    std::vector<uint8_t> strings;
    std::vector<int32_t> names;
    for (const Image& i : images) {
      names.push_back(static_cast<int32_t>(strings.size()));
      strings.insert(strings.end(), i.name.begin(), i.name.end());
      strings.push_back(0);
    }
    add(2, strings);
    std::vector<uint8_t> m(methods.size() * 36);
    for (size_t i = 0; i < methods.size(); ++i) {
      std::memcpy(m.data() + i * 36 + 4, &methods[i].declaring, 4);
      std::memcpy(m.data() + i * 36 + 24, &methods[i].token, 4);
    }
    add(5, m);
    std::vector<uint8_t> t(types.size() * 88);
    for (size_t i = 0; i < types.size(); ++i) {
      const int32_t own = i < byval.size() ? byval[i] : -1;
      std::memcpy(t.data() + i * 88 + 8, &own, 4);
      std::memcpy(t.data() + i * 88 + 84, &types[i], 4);
    }
    add(19, t);
    std::vector<uint8_t> im(images.size() * 40);
    for (size_t i = 0; i < images.size(); ++i) {
      std::memcpy(im.data() + i * 40, &names[i], 4);
      std::memcpy(im.data() + i * 40 + 8, &images[i].typeStart, 4);
      std::memcpy(im.data() + i * 40 + 12, &images[i].typeCount, 4);
    }
    add(20, im);
    return out;
  }
};

constexpr uint64_t kBase = 0x180000000;
constexpr uint32_t kData = 0x8000;
constexpr uint32_t kRegistration = 0x8100, kTable = 0x8200, kTypes = 0x8400, kSizes = 0x8300;

// GameAssembly with a .data section holding the registration: three types in its table (a class naming type
// definition 2, a generic instance, a struct naming type definition 3) and four type definitions.
ImageBuilder registered(uint64_t definitions = 4) {
  ImageBuilder b;
  b.dataAt = kData;
  b.imageBase = kBase;
  b.put<uint64_t>(kRegistration + 6 * 8, 3);
  b.put<uint64_t>(kRegistration + 7 * 8, kBase + kTable);
  b.put<uint64_t>(kRegistration + 10 * 8, definitions);
  b.put<uint64_t>(kRegistration + 11 * 8, kBase + kSizes);
  b.put<uint64_t>(kRegistration + 12 * 8, definitions);
  b.put<uint64_t>(kRegistration + 13 * 8, kBase + kSizes);
  for (uint32_t i = 0; i < 3; ++i) b.put<uint64_t>(kTable + 8 * i, kBase + kTypes + 16 * i);
  b.put<uint64_t>(kTypes, 2);
  b.put<uint32_t>(kTypes + 8, 0x12u << 16);  // a class
  b.put<uint64_t>(kTypes + 16, 0);
  b.put<uint32_t>(kTypes + 24, 0x15u << 16);  // a generic instance
  b.put<uint64_t>(kTypes + 32, 3);
  b.put<uint32_t>(kTypes + 40, 0x11u << 16);  // a struct
  return b;
}

// Type definitions 2 and 3 have their own Il2CppType at 0 and 2 of the registration's table; 0 and 1 have none there.
std::vector<uint8_t> metadata(int32_t version = 31) {
  MetadataFile f;
  f.version = version;
  return f.build({{1, 0x06000004}, {3, 0x06000009}, {-1, 0x06000001}}, {0x02000001, 0x02000005, 0x0200000A, 0x02000002},
                 {{"Assembly-CSharp.dll", 0, 3}, {"mscorlib.dll", 3, 1}}, {-1, -1, 0, 2});
}

// Once the runtime has started, a class's or struct's Il2CppType no longer holds its type definition's index: the
// runtime rewrites it to a handle, the address of the definition's record in the loaded metadata.
constexpr uint64_t kLoadedDefinitions = 0x2A5F0001000;
ImageBuilder running(uint64_t stride = 88) {
  ImageBuilder b = registered();
  b.put<uint64_t>(kTypes, kLoadedDefinitions + 2 * stride);
  b.put<uint64_t>(kTypes + 32, kLoadedDefinitions + 3 * 88);
  return b;
}

// A method index names its definition's token and the assembly of the type that declares it; a type index
// names, through the registration's table, the type definition of a class or struct.
void reads_methods_and_types() {
  const std::vector<uint8_t> mapped = registered().build();
  const CodeImage image(mapped);
  std::string error;
  const auto index = read_metadata(metadata(), image, kBase, error);
  CHECK(index.has_value() && error.empty());
  if (!index) return;
  CHECK((index->method(0) == MetadataRef{"Assembly-CSharp", 0x06000004}));
  CHECK((index->method(1) == MetadataRef{"mscorlib", 0x06000009}));
  CHECK(!index->method(2));  // declared by no type definition
  CHECK(!index->method(3));  // past the table
  CHECK((index->type(0) == MetadataRef{"Assembly-CSharp", 0x0200000A}));
  CHECK(!index->type(1));  // a generic instance names no one type definition
  CHECK((index->type(2) == MetadataRef{"mscorlib", 0x02000002}));
  CHECK(!index->type(3));
}

// In the running game a type index still names its type definition: the handles are read back to indices, placed by
// the type definitions whose own Il2CppType the table holds.
void reads_the_running_games_handles() {
  const std::vector<uint8_t> mapped = running().build();
  const CodeImage image(mapped);
  std::string error;
  const auto index = read_metadata(metadata(), image, kBase, error);
  CHECK(index.has_value() && error.empty());
  if (!index) return;
  CHECK((index->type(0) == MetadataRef{"Assembly-CSharp", 0x0200000A}));
  CHECK(!index->type(1));
  CHECK((index->type(2) == MetadataRef{"mscorlib", 0x02000002}));
  CHECK(index->types_unread().empty());
}

// Handles that are not one record apart per type definition are not read as any type, with the reason, and the method
// indices still name their methods.
void refuses_handles_it_cannot_place() {
  const std::vector<uint8_t> mapped = running(96).build();
  const CodeImage image(mapped);
  std::string error;
  const auto index = read_metadata(metadata(), image, kBase, error);
  CHECK(index.has_value() && error.empty());
  if (!index) return;
  CHECK(index->types_unread() == "the registration's type handles are not the addresses of the type definitions' records");
  CHECK(!index->type(0) && !index->type(2));
  CHECK((index->method(0) == MetadataRef{"Assembly-CSharp", 0x06000004}));
}

// The registration is constant, so the game's compiler puts it in .rdata.
void reads_from_read_only_data() {
  ImageBuilder b = registered();
  b.dataName = ".rdata";
  const std::vector<uint8_t> mapped = b.build();
  const CodeImage image(mapped);
  std::string error;
  const auto index = read_metadata(metadata(), image, kBase, error);
  CHECK(index && (index->type(0) == MetadataRef{"Assembly-CSharp", 0x0200000A}));
}

// The running game's pointers are relative to where the module was loaded, not the file's ImageBase.
void reads_at_the_load_address() {
  ImageBuilder b = registered();
  constexpr uint64_t loaded = 0x7FF600000000;
  b.put<uint64_t>(kRegistration + 7 * 8, loaded + kTable);
  b.put<uint64_t>(kRegistration + 11 * 8, loaded + kSizes);
  b.put<uint64_t>(kRegistration + 13 * 8, loaded + kSizes);
  for (uint32_t i = 0; i < 3; ++i) b.put<uint64_t>(kTable + 8 * i, loaded + kTypes + 16 * i);
  const std::vector<uint8_t> mapped = b.build();
  const CodeImage image(mapped);
  std::string error;
  const auto index = read_metadata(metadata(), image, loaded, error);
  CHECK(index && (index->type(0) == MetadataRef{"Assembly-CSharp", 0x0200000A}));
}

// Another metadata version, no registration, or two are refused with the reason.
void fails_closed() {
  const std::vector<uint8_t> mapped = registered().build();
  const CodeImage image(mapped);
  std::string error;
  CHECK(!read_metadata(metadata(29), image, kBase, error));
  CHECK(error == "global-metadata.dat is version 29, not 31");
  const std::vector<uint8_t> wrongCount = registered(5).build();
  const CodeImage none(wrongCount);
  CHECK(!read_metadata(metadata(), none, kBase, error));
  CHECK(error == "GameAssembly holds no metadata registration for the metadata's type definitions");
  ImageBuilder twice = registered();
  twice.put<uint64_t>(kRegistration + 0x200 + 10 * 8, 4);
  twice.put<uint64_t>(kRegistration + 0x200 + 11 * 8, kBase + kSizes);
  twice.put<uint64_t>(kRegistration + 0x200 + 12 * 8, 4);
  twice.put<uint64_t>(kRegistration + 0x200 + 13 * 8, kBase + kSizes);
  const std::vector<uint8_t> two = twice.build();
  const CodeImage both(two);
  CHECK(!read_metadata(metadata(), both, kBase, error));
  CHECK(error == "GameAssembly holds more than one place that reads as IL2CPP's metadata registration");
  const std::vector<uint8_t> whole = metadata();
  const std::vector<uint8_t> truncated(whole.begin(), whole.begin() + 100);
  CHECK(!read_metadata(truncated, image, kBase, error));
}

// A slot's encoded value: usage in the top three bits, the index above the low bit, which is set. The
// first is a method-definition slot of build c87fb59b's PCStamina.Start.
void decodes_slots() {
  uint32_t usage = 0, index = 0;
  CHECK(MetadataIndex::decode(0x6001E29D, usage, index) && usage == MetadataIndex::kMethodDef && index == 61774);
  CHECK(MetadataIndex::decode(0x20017D89, usage, index) && usage == MetadataIndex::kTypeInfo && index == 48836);
  CHECK(!MetadataIndex::decode(0x6001E29C, usage, index));          // even: a pointer the runtime wrote
  CHECK(!MetadataIndex::decode(0x1'6001E29D, usage, index));        // no encoded value fills the high half
}

}  // namespace

int main() {
  reads_methods_and_types();
  reads_the_running_games_handles();
  refuses_handles_it_cannot_place();
  reads_at_the_load_address();
  reads_from_read_only_data();
  fails_closed();
  decodes_slots();
  return g_failures ? 1 : 0;
}
