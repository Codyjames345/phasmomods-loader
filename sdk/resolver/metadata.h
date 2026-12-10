#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace pm::sdk {

class CodeImage;

// A type or method definition as the metadata names it: the image it is in, by its assembly's name
// ("Assembly-CSharp", without ".dll"), and its token there (0x02000000 | row for a type, 0x06000000 | row
// for a method).
struct MetadataRef {
  std::string assembly;
  uint32_t token = 0;
  bool operator==(const MetadataRef&) const = default;
};

// What IL2CPP's runtime-metadata slots name. Its generated code reaches the method it makes a delegate of,
// or the class it allocates an object of, through a slot in GameAssembly's data. Until the method that reads
// it first runs, the slot holds an encoded index, (usage << 29) | (index << 1) | 1, and the runtime then
// writes there what the index names (a MethodInfo* or an Il2CppClass*). A method definition's index
// (usage 3) is its place among global-metadata.dat's method definitions; a class's (usage 1) is its place
// in the metadata registration's table of types, whose entry for a class or struct names its type
// definition.
class MetadataIndex {
 public:
  static constexpr uint32_t kTypeInfo = 1;
  static constexpr uint32_t kMethodDef = 3;

  MetadataIndex() = default;
  // For tests: what each method-definition index and each type index names (none where it names nothing).
  MetadataIndex(std::vector<std::optional<MetadataRef>> methods, std::vector<std::optional<MetadataRef>> types);

  // The method definition at a global method-definition index. None when the index is out of range.
  std::optional<MetadataRef> method(uint32_t index) const;
  // The type definition a type index names: a class or a struct. None for any other type (a generic
  // instance, an array, a type parameter) and when the index is out of range.
  std::optional<MetadataRef> type(uint32_t index) const;

  // An encoded slot value's usage and index. False for any value that is not one: an even value is what
  // the runtime wrote there once the slot was initialised.
  static bool decode(uint64_t value, uint32_t& usage, uint32_t& index);

  // Why no type index names a type definition while the method indices still do; empty when the types were read. The
  // running runtime holds handles where the file holds indices, and handles that cannot be placed leave the types
  // unread rather than guessed.
  const std::string& types_unread() const { return typesUnread_; }

 private:
  friend std::optional<MetadataIndex> read_metadata(std::span<const uint8_t>, const CodeImage&, uint64_t,
                                                    std::string&);
  std::vector<std::string> assemblies_;
  std::vector<uint32_t> methodToken_;
  std::vector<uint16_t> methodAssembly_;
  std::vector<uint32_t> typeToken_;       // per type index; 0 when it names no type definition
  std::vector<uint16_t> typeAssembly_;
  std::string typesUnread_;
};

// Reads global-metadata.dat (`file`, metadata version 31 only, the one the host's layouts are written for:
// core/engine_version.h) and the metadata registration in GameAssembly (`image`, at `base`: the address its
// pointers are relative to, the file's ImageBase offline and the module's address in the running game).
// The registration is found as IL2CPP's tools find it: the one place in .rdata or .data whose field-offset and
// type-definition-size counts both equal the metadata's number of type definitions, each followed by a
// pointer into the image. A class's or struct's type index is read from the index its Il2CppType holds in the file,
// or, in the running game, from the handle the runtime wrote there instead (types_unread says why when the handles
// cannot be placed). None, with `error` saying why, when the file is not version 31, a section leaves it, or no single
// registration is found.
std::optional<MetadataIndex> read_metadata(std::span<const uint8_t> file, const CodeImage& image, uint64_t base,
                                           std::string& error);

}  // namespace pm::sdk
