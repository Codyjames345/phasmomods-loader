#include "metadata.h"

#include <cstring>
#include <format>

#include "image.h"

namespace pm::sdk {
namespace {

// global-metadata.dat, version 31: a header of (offset, size) pairs after the sanity and version words, and
// fixed-size records in each section. Only what the index reads is named.
constexpr uint32_t kSanity = 0xFAB11BAF;
constexpr int32_t kVersion = 31;
constexpr int kStrings = 2, kMethods = 5, kTypeDefinitions = 19, kImages = 20;  // sections, in header order
constexpr uint32_t kMethodSize = 36;            // Il2CppMethodDefinition
constexpr uint32_t kMethodDeclaringType = 4;    // its TypeDefinitionIndex
constexpr uint32_t kMethodToken = 24;
constexpr uint32_t kTypeDefinitionSize = 88;    // Il2CppTypeDefinition
constexpr uint32_t kTypeDefinitionByval = 8;    // the index of its own Il2CppType in the registration's table
constexpr uint32_t kTypeDefinitionToken = 84;
constexpr uint32_t kImageSize = 40;             // Il2CppImageDefinition
constexpr uint32_t kImageName = 0, kImageTypeStart = 8, kImageTypeCount = 12;
// Il2CppMetadataRegistration: eight-byte counts and pointers. The type table's count and pointer, and the
// field-offset and type-definition-size counts, each followed by its pointer.
constexpr uint64_t kTypesCount = 6, kTypes = 7, kFieldOffsetsCount = 10, kTypeDefinitionSizesCount = 12;
// Il2CppType: its data, then a word whose bits 16 to 23 are its kind. A class's or struct's data is its type
// definition's index in the file and until the runtime starts; the running runtime rewrites it to a handle, the address
// of that definition's record in the metadata it loaded (IL2CPP's Il2CppType.data, __klassIndex then typeHandle).
constexpr uint32_t kClass = 0x12, kValueType = 0x11;
constexpr uint16_t kNone = 0xFFFF;

template <typename T>
std::optional<T> at(std::span<const uint8_t> b, uint64_t offset) {
  if (offset > b.size() || sizeof(T) > b.size() - offset) return std::nullopt;
  T v;
  std::memcpy(&v, b.data() + offset, sizeof(T));
  return v;
}

struct Section {
  uint32_t offset = 0, size = 0;
};

std::optional<Section> section(std::span<const uint8_t> file, int i) {
  const auto offset = at<uint32_t>(file, 8 + 8 * uint64_t(i));
  const auto size = at<uint32_t>(file, 12 + 8 * uint64_t(i));
  if (!offset || !size || uint64_t(*offset) + *size > file.size()) return std::nullopt;
  return Section{*offset, *size};
}

}  // namespace

MetadataIndex::MetadataIndex(std::vector<std::optional<MetadataRef>> methods,
                             std::vector<std::optional<MetadataRef>> types) {
  const auto assembly = [&](const std::string& name) {
    for (size_t i = 0; i < assemblies_.size(); ++i)
      if (assemblies_[i] == name) return static_cast<uint16_t>(i);
    assemblies_.push_back(name);
    return static_cast<uint16_t>(assemblies_.size() - 1);
  };
  for (const auto& m : methods) {
    methodToken_.push_back(m ? m->token : 0);
    methodAssembly_.push_back(m ? assembly(m->assembly) : kNone);
  }
  for (const auto& t : types) {
    typeToken_.push_back(t ? t->token : 0);
    typeAssembly_.push_back(t ? assembly(t->assembly) : kNone);
  }
}

std::optional<MetadataRef> MetadataIndex::method(uint32_t index) const {
  if (index >= methodToken_.size() || methodAssembly_[index] == kNone) return std::nullopt;
  return MetadataRef{assemblies_[methodAssembly_[index]], methodToken_[index]};
}

std::optional<MetadataRef> MetadataIndex::type(uint32_t index) const {
  if (index >= typeToken_.size() || typeAssembly_[index] == kNone) return std::nullopt;
  return MetadataRef{assemblies_[typeAssembly_[index]], typeToken_[index]};
}

bool MetadataIndex::decode(uint64_t value, uint32_t& usage, uint32_t& index) {
  if (!(value & 1) || value >> 32) return false;
  const auto low = static_cast<uint32_t>(value);
  usage = low >> 29;
  index = (low & 0x1FFFFFFEu) >> 1;
  return true;
}

std::optional<MetadataIndex> read_metadata(std::span<const uint8_t> file, const CodeImage& image, uint64_t base,
                                           std::string& error) {
  if (at<uint32_t>(file, 0) != kSanity) {
    error = "global-metadata.dat does not start with IL2CPP's sanity word";
    return std::nullopt;
  }
  if (const auto version = at<int32_t>(file, 4); version != kVersion) {
    error = std::format("global-metadata.dat is version {}, not {}", version.value_or(-1), kVersion);
    return std::nullopt;
  }
  const auto strings = section(file, kStrings), methods = section(file, kMethods);
  const auto types = section(file, kTypeDefinitions), images = section(file, kImages);
  if (!strings || !methods || !types || !images || methods->size % kMethodSize ||
      types->size % kTypeDefinitionSize || images->size % kImageSize) {
    error = "a section of global-metadata.dat leaves the file or does not hold whole records";
    return std::nullopt;
  }
  const auto text = [&](int32_t index) -> std::optional<std::string> {
    if (index < 0 || uint32_t(index) >= strings->size) return std::nullopt;
    const char* begin = reinterpret_cast<const char*>(file.data()) + strings->offset + index;
    const size_t length = strnlen(begin, strings->size - index);
    if (length == strings->size - uint32_t(index)) return std::nullopt;  // no terminator inside the section
    return std::string(begin, length);
  };

  MetadataIndex out;
  const uint32_t definitions = types->size / kTypeDefinitionSize;
  std::vector<uint16_t> definitionAssembly(definitions, kNone);
  for (uint32_t i = 0; i < images->size / kImageSize; ++i) {
    const uint64_t record = images->offset + uint64_t(i) * kImageSize;
    std::optional<std::string> name = text(*at<int32_t>(file, record + kImageName));
    const int32_t start = *at<int32_t>(file, record + kImageTypeStart);
    const int32_t count = *at<int32_t>(file, record + kImageTypeCount);
    if (!name || start < 0 || count < 0 || uint64_t(start) + uint32_t(count) > definitions) {
      error = std::format("image {} of global-metadata.dat names no string or types outside the file", i);
      return std::nullopt;
    }
    if (name->ends_with(".dll")) name->resize(name->size() - 4);
    out.assemblies_.push_back(std::move(*name));
    for (int32_t t = start; t < start + count; ++t) definitionAssembly[t] = static_cast<uint16_t>(i);
  }
  std::vector<uint32_t> definitionToken(definitions);
  for (uint32_t t = 0; t < definitions; ++t)
    definitionToken[t] = *at<uint32_t>(file, types->offset + uint64_t(t) * kTypeDefinitionSize + kTypeDefinitionToken);
  const uint32_t methodCount = methods->size / kMethodSize;
  out.methodToken_.resize(methodCount);
  out.methodAssembly_.assign(methodCount, kNone);
  for (uint32_t m = 0; m < methodCount; ++m) {
    const uint64_t record = methods->offset + uint64_t(m) * kMethodSize;
    const int32_t declaring = *at<int32_t>(file, record + kMethodDeclaringType);
    out.methodToken_[m] = *at<uint32_t>(file, record + kMethodToken);
    if (declaring >= 0 && uint32_t(declaring) < definitions) out.methodAssembly_[m] = definitionAssembly[declaring];
  }

  // The registration: the one place in the initialized data where both counts equal the number of type
  // definitions. It is constant, so the compiler puts it in .rdata; .data is read too, as nothing promises that.
  const auto pointer = [&](uint64_t value) { return value >= base && image.read64(value - base).has_value(); };
  const auto word = [&](uint64_t rva) { return image.read64(rva).value_or(0); };
  std::optional<uint64_t> registration;
  for (const char* name : {".rdata", ".data"}) {
    uint64_t sectionRva = 0;
    const std::span<const uint8_t> data = image.section(name, sectionRva);
    for (uint64_t offset = kFieldOffsetsCount * 8; offset + 32 <= data.size(); offset += 8) {
      const uint64_t rva = sectionRva + offset;
      if (word(rva) != definitions || word(rva + 16) != definitions || !pointer(word(rva + 8)) ||
          !pointer(word(rva + 24)))
        continue;
      static_assert(kTypeDefinitionSizesCount == kFieldOffsetsCount + 2);
      if (registration) {
        error = "GameAssembly holds more than one place that reads as IL2CPP's metadata registration";
        return std::nullopt;
      }
      registration = rva - kFieldOffsetsCount * 8;
    }
  }
  if (!registration) {
    error = "GameAssembly holds no metadata registration for the metadata's type definitions";
    return std::nullopt;
  }
  const uint64_t typeCount = word(*registration + kTypesCount * 8);
  const uint64_t table = word(*registration + kTypes * 8);
  if (!pointer(table) || typeCount > 0x1000000 || !image.read64(table - base + (typeCount ? typeCount - 1 : 0) * 8)) {
    error = "the metadata registration's type table leaves GameAssembly";
    return std::nullopt;
  }
  // Each entry's data, for a class or a struct; none for any other kind.
  const auto data_of = [&](uint64_t i) -> std::optional<uint64_t> {
    if (i >= typeCount) return std::nullopt;
    const uint64_t type = word(table - base + i * 8);
    if (!pointer(type)) return std::nullopt;
    const auto bits = image.read64(type - base + 8);
    if (!bits) return std::nullopt;
    const uint32_t kind = static_cast<uint32_t>(*bits >> 16) & 0xFF;
    if (kind != kClass && kind != kValueType) return std::nullopt;
    return image.read64(type - base);
  };
  // Where the running runtime's handles start: a type definition whose own Il2CppType holds a handle places the
  // records, and every other such definition must agree, or no handle is read as any definition (types_unread).
  std::optional<uint64_t> records;
  for (uint32_t d = 0; d < definitions; ++d) {
    const auto own = at<int32_t>(file, types->offset + uint64_t(d) * kTypeDefinitionSize + kTypeDefinitionByval);
    const std::optional<uint64_t> data = own && *own >= 0 ? data_of(uint64_t(*own)) : std::nullopt;
    if (!data || *data < definitions) continue;
    const uint64_t start = *data - uint64_t(d) * kTypeDefinitionSize;
    if (records && *records != start) {
      out.typesUnread_ = "the registration's type handles are not the addresses of the type definitions' records";
      break;
    }
    records = start;
  }
  if (!out.typesUnread_.empty()) records.reset();
  out.typeToken_.assign(typeCount, 0);
  out.typeAssembly_.assign(typeCount, kNone);
  for (uint64_t i = 0; i < typeCount; ++i) {
    const std::optional<uint64_t> data = data_of(i);
    if (!data) continue;
    uint64_t definition = *data;
    if (definition >= definitions) {  // a handle
      if (!records || definition < *records || (definition - *records) % kTypeDefinitionSize) continue;
      definition = (definition - *records) / kTypeDefinitionSize;
      if (definition >= definitions) continue;
    }
    out.typeToken_[i] = definitionToken[definition];
    out.typeAssembly_[i] = definitionAssembly[definition];
  }
  return out;
}

}  // namespace pm::sdk
