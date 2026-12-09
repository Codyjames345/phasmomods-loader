// The offline check: resolves every map entry against a Cpp2IL dump and a copy of GameAssembly.dll,
// and the native sites against a copy of UnityPlayer.dll, without running the game.
// tools/gamecheck.ps1 prepares them and runs it.
//
// usage: gamecheck --dump <DiffableCs root> --image <GameAssembly.dll> [--unity-player <UnityPlayer.dll>]
//                  [--addresses <tsv>] [--mods <dir>] [--scene-entries <tsv>] [--expect <file>]...
// It prints one line per entry and a summary. Exports resolve from the image's export table. Without
// --unity-player every native site is missing, and counts as a failure when it is required. An icall
// cannot be checked without the running game: it is listed as checked at startup only, and never
// counts as a failure. A well-formed scene fact (a Scene, Layer, AnimatorParam or ShaderProperty entry)
// is not in the code either: it is listed as checked in the scene files and never counts as a failure
// here. With --scene-entries the scene facts go to that file for tools/assetcheck.py, one per line:
// key, kind (scene, layer, animator or shader), 1 when required or 0, scene, path, component and
// name, tab separated, with an empty column for a field the entry does not set. With --addresses it
// writes key, kind, value and length for each resolved entry (a native site's value is its RVA in
// UnityPlayer, with no length). With --mods it loads every mod DLL in <dir> and its subfolders (a DLL that exports
// pmmod_info), and after the summary prints "would not load <mod id> (contract <version>)" for each
// mod built against a host contract this build's host does not run (pm_api_compatible), and, for
// the others, asks for the game entries each requires (pmmod_requires) and prints
// "would switch off <mod id>: <keys>" for each one the host would not start on this build, and the same
// when it records voice and the manifest.json beside it does not say so.
// With --expect (repeatable) each line "<key> <hex>" of the file is a value the key must resolve to: a
// method's or native site's RVA, a field's offset, an enum value's number. A key that resolves to
// another value (or does not resolve) prints "EXPECT <key>: map 0x.. != expected 0x.." and counts as
// a failure; a key the map lacks, a kind that has no number, or a line that is not "<key> <hex>" is
// unreadable input. The files are the migration's record of the values an entry replaced, kept
// outside the repository (re/dump/expect).
// An icall whose extern the build stripped (Result::undeclared: its own code never calls it) has a shape the dump cannot
// prove. After the summary, "EXTERNS <n> stripped by this build, not proven: give --engine-externs" counts them, which
// fails nothing. With --engine-externs <file> (tools/engine_externs.ps1 writes it from the managed assemblies of a Unity
// install), each must be declared there exactly as its entry says: its name, static or not, its parameters, and its
// return type when the entry names one. "EXTERN <key>: Unity <version>'s assemblies declare no <shape>" names each that
// is not, and "EXTERNS <n> stripped by this build, <p> proven from Unity <version>'s assemblies, <w> wrong" counts them;
// a wrong one counts as a failure. The file must come from the build's own Unity version, so it needs --game-data:
// another version's prints "EXTERNS refused: ..." and counts as a failure. A file with no "# unity <version>" line
// first, or with a line that is not an extern, is unreadable input.
// After the summary it prints the ranges of the game's GhostType and EvidenceType enums, from which
// custom content is numbered at runtime ("CONTENT GhostType 0..30, EvidenceType 0..7"), and a line for
// each value whose name cannot be a vanilla id, or "CONTENT not read: <why>" when the enums cannot be
// read (the entries' own lines are the failure). Nothing here asserts a fixed number. Then "HOST steering
// available", or "HOST steering unavailable: <keys>" naming the host's own steering entries
// (pm::map::kSteeringEntries) that did not resolve; their own lines are the failure. Then
// "BASE <key> does not derive from <base key>: <why>" for each resolved Type entry whose base (the map's
// data for typed handles, sdk/api/ref.h) the dump does not prove an ancestor of its class, each parent
// on the way read exactly, "BASE <key>: its base <base key> is not a type entry of the map" for a base of
// the wrong kind, and "BASES <n> checked, <m> wrong"; a wrong or unproved base counts as a failure.
// Exit 0 when every required entry it can check resolved, every base holds and no mod would be switched
// off, 1 when one did not or one would, 2 on bad arguments, unreadable input or an exception (its reason
// printed).
//
// usage: gamecheck --map-digest <file>
// Writes the map's digest (sdk/resolver/map_digest.h) to the file and checks nothing. The build runs it, for
// what must refuse a stale checked-build record (tools/check_build_record.ps1).
//
// With --game-data <dir> (the game's data folder, or a copy holding globalgamemanagers and
// il2cpp_data/Metadata/global-metadata.dat) it prints "ENGINE <Unity version>, metadata <version>", and refuses a build
// the host's compiled-in layouts were not written for (core/engine_version.h) with "ENGINE refused: <why>", which counts as a
// failure. The host stays inactive on such a build.
//
// With --metadata <file> (the build's global-metadata.dat) the resolver reads what GameAssembly's runtime-metadata
// slots name: the methods code makes delegates of and the classes it allocates, which tell the look-alikes the game
// never reaches from the methods it does (sdk/resolver/resolver.h). Without it those slots name nothing, and a method
// only they reach stays ambiguous among its look-alikes. A file that cannot be read is unreadable input.
//
// usage: gamecheck --write-record <folder> --image <GameAssembly.dll> --unity-player <UnityPlayer.dll> --game-data <dir>
// Writes this build's checked-build record (core/build_record.h) into the folder, replacing the one it had,
// and prints its name. It checks nothing else, so tools/gamecheck.ps1 runs it only once the checks have passed. A build whose
// engine or metadata version the host refuses gets no record.
// Exit 0 when it wrote the file, 2 when a file cannot be read or written, or the versions are refused.
#include <windows.h>

#include <algorithm>
#include <charconv>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <fstream>
#include <format>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_map>
#include <vector>

#include "all.h"
#include "build_record.h"
#include "file_hash.h"
#include "map_digest.h"
#include "metadata.h"
#include "mod_exports.h"
#include "quiet_load.h"
#include "dump_model.h"
#include "engine_version.h"
#include "game_enums.h"
#include "image.h"
#include "mod_api.h"
#include "resolver.h"
#include "types.h"

namespace {

using namespace pm::sdk;

constexpr const char* kUsage =
    "usage: gamecheck --dump <DiffableCs root> --image <GameAssembly.dll> [--unity-player <UnityPlayer.dll>]\n"
    "                 [--addresses <tsv>] [--mods <dir>] [--scene-entries <tsv>] [--expect <file>]...\n"
    "                 [--game-data <dir>] [--engine-externs <file>] [--metadata <file>]\n"
    "                 [--no-method-tables]\n"
    "       gamecheck --map-digest <file>\n"
    "       gamecheck --write-record <folder> --image <GameAssembly.dll> --unity-player <UnityPlayer.dll> --game-data <dir>\n";

struct Args {
  std::filesystem::path dump, image, unityPlayer, addresses, mods, sceneEntries, mapDigest, recordFolder, gameData,
      engineExterns, metadata;
  std::vector<std::filesystem::path> expect;
  bool noMethodTables = false;  // an image without code-gen modules: the dump's addresses stand (the tool's tests)
};

bool parse(int argc, wchar_t** argv, Args& out) {
  for (int i = 1; i < argc; ++i) {
    const std::wstring_view flag = argv[i];
    if (flag == L"--no-method-tables") {
      out.noMethodTables = true;
      continue;
    }
    if (i + 1 >= argc) return false;
    if (flag == L"--expect") {
      out.expect.emplace_back(argv[++i]);
      continue;
    }
    std::filesystem::path* target = flag == L"--dump"            ? &out.dump
                                    : flag == L"--image"         ? &out.image
                                    : flag == L"--unity-player"  ? &out.unityPlayer
                                    : flag == L"--addresses"     ? &out.addresses
                                    : flag == L"--mods"          ? &out.mods
                                    : flag == L"--scene-entries" ? &out.sceneEntries
                                    : flag == L"--map-digest"    ? &out.mapDigest
                                    : flag == L"--write-record"  ? &out.recordFolder
                                    : flag == L"--game-data"     ? &out.gameData
                                    : flag == L"--engine-externs" ? &out.engineExterns
                                    : flag == L"--metadata"      ? &out.metadata
                                                                 : nullptr;
    if (!target || !target->empty()) return false;
    *target = argv[++i];
  }
  if (!out.mapDigest.empty()) return true;
  if (!out.recordFolder.empty()) return !out.image.empty() && !out.unityPlayer.empty() && !out.gameData.empty();
  // Externs prove a shape only for the build's own Unity version, which only the data folder gives.
  return !out.dump.empty() && !out.image.empty() && (out.engineExterns.empty() || !out.gameData.empty());
}

const char* kind_word(Kind k) {
  switch (k) {
    case Kind::Type: return "type";
    case Kind::Method: return "method";
    case Kind::Field: return "field";
    case Kind::EnumValue: return "enum";
    case Kind::Code: return "code";
    case Kind::Icall: return "icall";
    case Kind::Export: return "export";
    case Kind::Scene: return "scene";
    case Kind::Layer: return "layer";
    case Kind::AnimatorParam: return "animator";
    case Kind::NativeSite: return "native";
    case Kind::ShaderProperty: return "shader";
    case Kind::Inflated: return "inflated";
  }
  return "?";
}

// A resolved entry's value: a type's name in this build, a method's, code entry's or export's RVA, a
// native site's RVA in UnityPlayer, a field's offset, an enum value's number, an icall's name, a
// layer's index, a path, a parameter's or shader property's name.
std::string value_of(const Result& r) {
  switch (r.desc->kind) {
    case Kind::Type:
    case Kind::Icall: return r.currentName;
    case Kind::Method:
    case Kind::Code:
    case Kind::Export:
    case Kind::NativeSite: return std::format("0x{:X}", r.rva);
    case Kind::Field: return std::format("+0x{:X}", r.offset);
    case Kind::EnumValue:
    case Kind::Layer: return std::to_string(r.value);
    case Kind::Scene:
    case Kind::AnimatorParam:
    case Kind::ShaderProperty:
    case Kind::Inflated: return r.currentName;  // never resolved offline (checked at startup only)
  }
  return {};
}

// A path for messages, in UTF-8 like the rest of the output.
std::string utf8(const std::filesystem::path& p) {
  const std::u8string text = p.u8string();
  return std::string(text.begin(), text.end());
}

// A host contract version as people write it: "2.1". Version 1, the first contract, had no minor.
std::string contract(uint32_t version) {
  if (version >> 16 == 0) return std::format("{}.0", version);
  return std::format("{}.{}", version >> 16, version & 0xFFFFu);
}

// Checked elsewhere than here: in the running game at startup, or in the scene files (which
// tools/assetcheck.py checks).
bool checked_elsewhere(const Result& r) { return checked_at_startup(r) || checked_in_scene(r); }

std::string line_for(const Result& r) {
  if (checked_at_startup(r)) return std::format("STARTUP {} {} ({})", r.desc->key, r.desc->name, kCheckedAtStartup);
  if (checked_in_scene(r)) return std::format("SCENE {} {} ({})", r.desc->key, r.currentName, kCheckedInScene);
  std::string line = std::format("{} {}", status_word(r.status), r.desc->key);
  if (r.status != Status::Resolved) {
    line += " (" + r.detail + ")";
    for (const std::string& c : r.candidates) line += "\n    " + c;
    return line;
  }
  line += " " + value_of(r);
  if (!r.twins.empty()) {
    line += " twins";
    for (const uint64_t t : r.twins) line += std::format(" 0x{:X}", t);
  }
  if (!r.aliases.empty()) {
    line += " aliases";
    for (const std::string& a : r.aliases) line += " " + a;
  }
  // A resolved entry's detail says only what changed since the last mapped build.
  if (!r.detail.empty()) line += ", " + r.detail;
  return line;
}

// Whether the DLL exports a function named `name`. Read from the file, so a DLL that is not a mod
// (the host itself, whose loading starts a thread) is never loaded.
bool exports(const std::filesystem::path& dll, std::string_view name) {
  const std::vector<uint8_t> image = map_pe_file(dll);
  return CodeImage(image).exported(name) != 0;
}

// Calls `take` with each entry of `dir`. False when `dir` cannot be listed, when moving to the next
// entry fails, or when `take` says it could not read an entry. Nothing here throws: the iterator
// moves with increment(error), never the throwing operator++ a range-for uses.
template <class Take>
bool each_entry(const std::filesystem::path& dir, Take take) {
  std::error_code error;
  for (std::filesystem::directory_iterator it(dir, error), end; !error && it != end; it.increment(error))
    if (!take(*it)) return false;
  return !error;
}

// The DLLs in `dir` and in its subfolders (a release keeps each mod in its own), sorted. False when
// a folder or an entry in it cannot be read. Each entry's kind is asked with its own error_code, so
// one entry's failure is never cleared by the next one's success.
bool dlls_in(const std::filesystem::path& dir, std::vector<std::filesystem::path>& out) {
  std::vector<std::filesystem::path> folders{dir};
  const bool listed = each_entry(dir, [&](const std::filesystem::directory_entry& e) {
    std::error_code error;
    if (e.is_directory(error)) folders.push_back(e.path());
    return !error;
  });
  if (!listed) return false;
  for (const std::filesystem::path& folder : folders) {
    const bool read = each_entry(folder, [&](const std::filesystem::directory_entry& e) {
      std::error_code error;
      if (e.is_regular_file(error) && _wcsicmp(e.path().extension().c_str(), L".dll") == 0) out.push_back(e.path());
      return !error;
    });
    if (!read) return false;
  }
  std::sort(out.begin(), out.end());
  return true;
}

// Loads each mod in `dir` and prints, for each one the host would not start on this build, why: the
// host contract it was built against, which the host refuses to load, or the required entries that
// did not resolve. The number of such mods, or -1 when `dir` or a mod cannot be read (reported).
int check_mods(const std::filesystem::path& dir, const Resolution& resolution) {
  std::vector<std::filesystem::path> dlls;
  if (!dlls_in(dir, dlls)) {
    std::fprintf(stderr, "gamecheck: cannot read the mods folder %s\n", utf8(dir).c_str());
    return -1;
  }
  int off = 0;
  bool unreadable = false;
  for (const std::filesystem::path& dll : dlls) {
    const std::string newInfo = std::string(pm::modexports::kPrefix) + "info", oldInfo = std::string(pm::modexports::kOldPrefix) + "info";
    if (!exports(dll, newInfo.c_str()) && !exports(dll, oldInfo.c_str())) continue;  // not a mod
    HMODULE module = pm::dll::load_mod(dll.c_str(), LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
    const auto lookup = [&](const char* full) { return reinterpret_cast<void*>(GetProcAddress(module, full)); };
    const auto info = module ? reinterpret_cast<PmModInfoFn>(pm::modexports::find(lookup, "info").address) : nullptr;
    const PmModInfo* mod = info ? info() : nullptr;
    if (!mod || !mod->id) {
      std::fprintf(stderr, "gamecheck: cannot load the mod %s\n", utf8(dll).c_str());
      unreadable = true;
      continue;
    }
    if (!pm_api_compatible(PMMOD_API_VERSION, mod->apiVersion)) {
      std::printf("would not load %s (contract %s)\n", mod->id, contract(mod->apiVersion).c_str());
      ++off;
      continue;
    }
    // A mod without pmmod_requires requires no game entry. One that requires an export or a native site
    // is never started: the host gives those to its own code only.
    std::string lacking;
    if (const auto listRequired = reinterpret_cast<PmModRequiresFn>(pm::modexports::find(lookup, "requires").address)) {
      const char* const* keys = nullptr;
      const size_t n = listRequired(&keys);
      for (size_t i = 0; keys && i < n; ++i) {
        const Result* r = keys[i] ? resolution.find(keys[i]) : nullptr;
        if (keys[i] && (!r || r->desc->kind == Kind::Export || r->desc->kind == Kind::NativeSite ||
                        (r->status != Status::Resolved && !checked_elsewhere(*r))))
          lacking += (lacking.empty() ? "" : ", ") + std::string(keys[i]);
      }
    }
    if (!lacking.empty()) {
      std::printf("would switch off %s: %s\n", mod->id, lacking.c_str());
      ++off;
    }
    // The host keeps off a DLL that records voice when its manifest does not say so: the player agreed on the manifest's word.
    pm::modlist::Manifest manifest;
    std::string text, why;
    const std::filesystem::path beside = dll.parent_path() / L"manifest.json";
    if ((mod->flags & PM_MOD_RECORDS_VOICE) && pm::modlist::read_manifest_file(beside, text, why) &&
        pm::modlist::parse_manifest_json(text, manifest, why) && !manifest.recordsVoice) {
      std::printf("would switch off %s: it records voice, and its manifest does not say so\n", mod->id);
      ++off;
    }
  }
  return unreadable ? -1 : off;
}

// Writes the well-formed scene facts for tools/assetcheck.py. False, with nothing left behind and the
// reason printed, when the file cannot be written.
bool write_scene_entries(const std::filesystem::path& path, const Resolution& resolution) {
  std::FILE* out = nullptr;
  if (_wfopen_s(&out, path.c_str(), L"wb") != 0 || !out) {
    std::fprintf(stderr, "gamecheck: cannot write %s\n", utf8(path).c_str());
    return false;
  }
  const auto text = [](const char* s) { return s ? s : ""; };
  for (const Result& r : resolution.results) {
    if (!checked_in_scene(r)) continue;
    const EntryDesc& d = *r.desc;
    std::fprintf(out, "%s\t%s\t%d\t%s\t%s\t%s\t%s\n", d.key, kind_word(d.kind), (d.flags & kOptional) ? 0 : 1,
                 text(d.scene), text(d.path), text(d.component), text(d.name));
  }
  if (std::fclose(out) != 0) {
    std::error_code ignored;
    std::filesystem::remove(path, ignored);
    std::fprintf(stderr, "gamecheck: cannot write %s\n", utf8(path).c_str());
    return false;
  }
  return true;
}

// A resolved entry's number for --expect: an RVA, an offset or an enum value. False for a kind
// that has none.
bool number_of(const Result& r, uint64_t& out) {
  switch (r.desc->kind) {
    case Kind::Method:
    case Kind::Code:
    case Kind::Export:
    case Kind::NativeSite: out = r.rva; return true;
    case Kind::Field: out = r.offset; return true;
    case Kind::EnumValue: out = static_cast<uint64_t>(r.value); return true;
    default: return false;
  }
}

// Checks the expectation files against the resolution. The number of keys that differ, or -1 when a
// file cannot be read, a line is malformed, a key is not in the map or has no number (reported).
int check_expectations(const std::vector<std::filesystem::path>& files, const Resolution& resolution) {
  int different = 0;
  bool unreadable = false;
  for (const std::filesystem::path& file : files) {
    std::ifstream in(file);
    if (!in) {
      std::fprintf(stderr, "gamecheck: cannot read %s\n", utf8(file).c_str());
      return -1;
    }
    std::string line;
    for (int number = 1; std::getline(in, line); ++number) {
      std::istringstream fields(line);
      std::string key, hex, extra;
      if (!(fields >> key)) continue;  // a blank line
      uint64_t expected = 0;
      bool formed = (fields >> hex) && !(fields >> extra) && hex.size() > 2 && hex[0] == '0' && (hex[1] == 'x' || hex[1] == 'X');
      if (formed) {  // all of it must be hex digits that fit 64 bits
        const auto parsed = std::from_chars(hex.data() + 2, hex.data() + hex.size(), expected, 16);
        formed = parsed.ec == std::errc() && parsed.ptr == hex.data() + hex.size();
      }
      if (!formed) {
        std::fprintf(stderr, "gamecheck: %s:%d: expected \"<key> <hex>\"\n", utf8(file).c_str(), number);
        unreadable = true;
        continue;
      }
      const Result* r = resolution.find(key.c_str());
      uint64_t actual = 0;
      if (!r || !number_of(*r, actual)) {
        std::fprintf(stderr, "gamecheck: %s:%d: %s is %s\n", utf8(file).c_str(), number, key.c_str(),
                     r ? "an entry with no number to expect" : "not a map entry");
        unreadable = true;
        continue;
      }
      if (r->status != Status::Resolved) {
        std::printf("EXPECT %s: map does not resolve != expected 0x%llX\n", key.c_str(),
                    static_cast<unsigned long long>(expected));
        ++different;
      } else if (actual != expected) {
        std::printf("EXPECT %s: map 0x%llX != expected 0x%llX\n", key.c_str(), static_cast<unsigned long long>(actual),
                    static_cast<unsigned long long>(expected));
        ++different;
      }
    }
  }
  return unreadable ? -1 : different;
}

// One managed extern of the engine, as tools/engine_externs.ps1 writes it: types as .NET reflection names them.
struct Extern {
  std::string name;  // "UnityEngine.Camera::CopyFrom_Injected"
  bool isStatic = false;
  std::string returns;
  std::vector<std::string> params;
};
struct EngineExterns {
  std::string unity;  // the Unity version whose assemblies declare them
  std::vector<Extern> externs;
};

// Reads the file: "# unity <version>" first, then one line per extern,
// "<Namespace.Class>::<name> <static|instance> <return type> (<type>, <type>)". False, with the reason printed, when
// the file cannot be read or a line is not that.
bool read_engine_externs(const std::filesystem::path& file, EngineExterns& out) {
  std::ifstream in(file);
  if (!in) {
    std::fprintf(stderr, "gamecheck: cannot read %s\n", utf8(file).c_str());
    return false;
  }
  std::string line;
  for (int number = 1; std::getline(in, line); ++number) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (line.empty()) continue;
    if (out.unity.empty()) {
      constexpr std::string_view kVersion = "# unity ";
      if (line.starts_with(kVersion) && line.size() > kVersion.size()) {
        out.unity = line.substr(kVersion.size());
        continue;
      }
      std::fprintf(stderr, "gamecheck: %s:%d: expected \"# unity <version>\" first\n", utf8(file).c_str(), number);
      return false;
    }
    Extern e;
    const size_t nameEnd = line.find(' ');
    const size_t kindEnd = nameEnd == std::string::npos ? nameEnd : line.find(' ', nameEnd + 1);
    const size_t open = kindEnd == std::string::npos ? kindEnd : line.find(" (", kindEnd + 1);
    const std::string kind = kindEnd == std::string::npos ? "" : line.substr(nameEnd + 1, kindEnd - nameEnd - 1);
    if (open == std::string::npos || open == kindEnd || line.back() != ')' || (kind != "static" && kind != "instance") ||
        line.find("::") > nameEnd) {
      std::fprintf(stderr, "gamecheck: %s:%d: expected \"<class>::<name> <static|instance> <return type> (<types>)\"\n",
                   utf8(file).c_str(), number);
      return false;
    }
    e.name = line.substr(0, nameEnd);
    e.isStatic = kind == "static";
    e.returns = line.substr(kindEnd + 1, open - kindEnd - 1);
    // Parameters are separated by ", "; a generic's arguments inside one are separated by "," alone.
    const std::string params = line.substr(open + 2, line.size() - open - 3);
    for (size_t at = 0; !params.empty();) {
      const size_t comma = params.find(", ", at);
      e.params.push_back(params.substr(at, comma == std::string::npos ? std::string::npos : comma - at));
      if (comma == std::string::npos) break;
      at = comma + 2;
    }
    out.externs.push_back(std::move(e));
  }
  if (out.unity.empty()) {
    std::fprintf(stderr, "gamecheck: %s: expected \"# unity <version>\" first\n", utf8(file).c_str());
    return false;
  }
  return true;
}

// Whether the engine declares the icall exactly as its entry says.
bool declares(const EngineExterns& engine, const EntryDesc& d) {
  for (const Extern& e : engine.externs) {
    if (e.name != d.name || e.isStatic != ((d.flags & kStatic) != 0) || e.params.size() != d.params.size()) continue;
    if (d.type && canonical_type(d.type) != canonical_type(e.returns)) continue;
    bool same = true;
    for (size_t p = 0; p < e.params.size() && same; ++p) same = canonical_type(d.params[p]) == canonical_type(e.params[p]);
    if (same) return true;
  }
  return false;
}

struct ExternCheck {
  size_t stripped = 0, proven = 0;
  std::vector<std::string> wrong;  // the EXTERN lines
};

// Checks each icall whose extern the build stripped against the engine's externs, when there are any.
ExternCheck check_externs(const Resolution& resolution, const EngineExterns* engine) {
  ExternCheck out;
  for (const Result& r : resolution.results) {
    if (r.desc->kind != Kind::Icall || !checked_at_startup(r) || !r.undeclared) continue;
    ++out.stripped;
    if (!engine) continue;
    if (declares(*engine, *r.desc)) {
      ++out.proven;
      continue;
    }
    std::string params;
    for (const char* p : r.desc->params) params += (params.empty() ? "" : ", ") + std::string(p);
    out.wrong.push_back(std::format("EXTERN {}: Unity {}'s assemblies declare no {} {}{}({})", r.desc->key, engine->unity,
                                    r.desc->flags & kStatic ? "static" : "instance",
                                    r.desc->type ? std::string(r.desc->type) + " " : std::string(), r.desc->name, params));
  }
  return out;
}

// Writes `text` to `path`. False, with the reason printed and nothing left behind, when it cannot.
bool write_text(const std::filesystem::path& path, const std::string& text) {
  std::FILE* out = nullptr;
  if (_wfopen_s(&out, path.c_str(), L"wb") != 0 || !out) {
    std::fprintf(stderr, "gamecheck: cannot write %s\n", utf8(path).c_str());
    return false;
  }
  const bool written = std::fwrite(text.data(), 1, text.size(), out) == text.size();
  if (std::fclose(out) == 0 && written) return true;
  std::error_code ignored;
  std::filesystem::remove(path, ignored);
  std::fprintf(stderr, "gamecheck: cannot write %s\n", utf8(path).c_str());
  return false;
}

// The classes of the model, by their parents: what the bases check walks. The dump gives a class's parent only as the
// short name and arity its base list begins with (C# lists the base class first), and short names are shared, so a
// parent is read only where exactly one type of the whole game fits; anything else leaves the chain unproved, and the
// check never picks. `game` holds every assembly of the dump, `model` the ones the map names.
class Ancestry {
 public:
  Ancestry(const GameModel& model, const GameModel& game) : model_(model), game_(game) {
    for (size_t i = 0; i < game.types.size(); ++i) named_[game.types[i].name].push_back(static_cast<int>(i));
    for (size_t i = 0; i < model.types.size(); ++i) inModel_.emplace(identity(model, static_cast<int>(i)), static_cast<int>(i));
  }

  // Whether the chain of parents from the class `t` reaches the class `base`. False, with why, when the chain ends
  // without it, or when a parent cannot be told.
  bool derives(int t, int base, std::string& why) const {
    for (int depth = 0; t != base; ++depth) {
      // Deeper than any class chain the game has; a model that loops is refused rather than followed for ever.
      if (depth > kMaxDepth) {
        why = std::format("the chain from {} is deeper than {} classes", describe(t), kMaxDepth);
        return false;
      }
      int parent = -1;
      if (why = read_parent(t, parent); !why.empty()) return false;
      if (parent < 0) {
        why = std::format("the chain ends at {}", describe(t));
        return false;
      }
      t = parent;
    }
    return true;
  }

 private:
  static constexpr int kMaxDepth = 64;

  // The class the first name of t's base list stands for, as C# finds a base class, into `parent` (-1 when t derives
  // from System.Object: the list is empty or begins with an interface). Only a type of that name and arity counts,
  // and never a struct, an enum, or one of the three types no base list names. A top-level class finds a type of its
  // own namespace before any a using directive brings in, so the one such type of its own assembly is its parent.
  // Otherwise exactly one type in every assembly of the game must fit. Why the parent cannot be told, or empty.
  std::string read_parent(int t, int& parent) const {
    parent = -1;
    const ModelType& type = model_.types[t];
    if (type.bases.empty()) return {};
    const std::string& name = type.bases.front();
    const int arity = type.baseArities.size() == type.bases.size() ? type.baseArities.front() : -1;
    std::vector<int> found;
    if (const auto named = named_.find(name); named != named_.end())
      for (const int c : named->second) {
        const ModelType& x = game_.types[c];
        if (x.isValueType || never_listed(x)) continue;
        // The dump knows a top-level type's arity only; a nested one's is not known, so it stays a candidate.
        if (arity >= 0 && x.declaring < 0 && x.genericParams != arity) continue;
        found.push_back(c);
      }
    if (type.declaring < 0 && arity >= 0) {
      std::vector<int> own;
      for (const int c : found) {
        const ModelType& x = game_.types[c];
        if (x.declaring < 0 && x.assembly == type.assembly && x.ns == type.ns) own.push_back(c);
      }
      if (own.size() == 1) found = std::move(own);
    }
    if (found.empty()) return std::format("{} derives from {}, which is no type of the game", describe(t), name);
    const bool interfaces = std::all_of(found.begin(), found.end(), [&](int c) { return game_.types[c].isInterface; });
    if (interfaces) return {};
    if (found.size() > 1)
      return std::format("{} derives from {}, which {} types of the game share", describe(t), name, found.size());
    const auto at = inModel_.find(identity(game_, found.front()));
    if (at == inModel_.end())
      return std::format("{} derives from {}, which lies in {}, an assembly the map does not name", describe(t), name,
                         game_.types[found.front()].assembly);
    parent = at->second;
    return {};
  }

  // A type as both models name it: its assembly, namespace, declaring types, name and arity.
  static std::string identity(const GameModel& m, int t) {
    const ModelType& type = m.types[t];
    std::string out = std::format("{}`{}", type.name, type.genericParams);
    for (int d = type.declaring; d >= 0; d = m.types[d].declaring) out = m.types[d].name + "/" + out;
    return type.assembly + "|" + type.ns + "|" + out;
  }

  // System.Object, System.ValueType and System.Enum, which no base list names (sdk/resolver/model.h): Cpp2IL writes
  // UnityEngine.Object as "object" too, and the name "Object" there means UnityEngine's.
  static bool never_listed(const ModelType& t) {
    return t.assembly == "mscorlib" && t.ns == "System" && (t.name == "Object" || t.name == "ValueType" || t.name == "Enum");
  }

  std::string describe(int t) const {
    const ModelType& type = model_.types[t];
    return type.ns.empty() ? type.name : type.ns + "." + type.name;
  }

  const GameModel& model_;
  const GameModel& game_;
  std::unordered_map<std::string, std::vector<int>> named_;  // the game's types, by short name
  std::unordered_map<std::string, int> inModel_;             // the model's types, by identity
};
// What the bases check found: how many entries' bases it checked, and a line for each that does not hold.
struct BaseCheck {
  size_t checked = 0;
  std::vector<std::string> wrong;
};

// Proves the map's base data (EntryDesc::base), which typed handles convert by (sdk/api/ref.h): each resolved Type
// entry's class derives from the class its base resolved to, each parent read exactly (Ancestry) against `game`, every
// assembly of the dump. A base that is not a Type entry of the map is wrong too. An entry or a base that did not resolve
// is not checked: its own line is the failure when it is required.
BaseCheck check_bases(const GameModel& model, const GameModel& game, const Resolution& resolution) {
  BaseCheck out;
  const Ancestry ancestry(model, game);
  for (const Result& r : resolution.results) {
    const EntryDesc* base = r.desc->base;
    if (!base) continue;
    const Result* b = resolution.find(base->key);
    if (r.desc->kind != Kind::Type || base->kind != Kind::Type || !b || b->desc != base) {
      ++out.checked;
      out.wrong.push_back(std::format("BASE {}: its base {} is not a type entry of the map", r.desc->key, base->key));
      continue;
    }
    if (r.status != Status::Resolved || b->status != Status::Resolved || r.type < 0 || b->type < 0) continue;
    ++out.checked;
    if (std::string why; !ancestry.derives(r.type, b->type, why))
      out.wrong.push_back(std::format("BASE {} does not derive from {}: {}", r.desc->key, base->key, why));
  }
  return out;
}

// This build's record, from the two libraries as they were checked. 2 when one cannot be hashed or the file written.
int write_build_record(const Args& args) {
  if (const pm::engine::Versions versions = pm::engine::read(args.gameData); !pm::engine::known(versions)) {
    std::fprintf(stderr, "gamecheck: no record: %s\n", pm::engine::refusal(versions).c_str());
    return 2;
  }
  char gameAssembly[65], unityPlayer[65];
  if (!pm::build::sha256_file(args.image.c_str(), gameAssembly) || !pm::build::sha256_file(args.unityPlayer.c_str(), unityPlayer)) {
    std::fprintf(stderr, "gamecheck: cannot read %s or %s\n", utf8(args.image).c_str(), utf8(args.unityPlayer).c_str());
    return 2;
  }
  const pm::build::Record record{gameAssembly, unityPlayer, map_digest(pm::map::kAllEntries)};
  std::error_code error;
  std::filesystem::create_directories(args.recordFolder, error);
  const std::string name = pm::build::record_file_name(record);
  if (!write_text(args.recordFolder / pm::text::widen(name), pm::build::write_record(record))) return 2;
  std::printf("RECORD %s\n", name.c_str());
  return 0;
}

// The check itself; wmain contains what it throws.
int run(int argc, wchar_t** argv) {
  Args args;
  if (!parse(argc, argv, args)) {
    std::fputs(kUsage, stderr);
    return 2;
  }
  if (!args.mapDigest.empty()) return write_text(args.mapDigest, map_digest(pm::map::kAllEntries) + "\n") ? 0 : 2;
  if (!args.recordFolder.empty()) return write_build_record(args);
  // The previous build's addresses must not outlive a failed check: the RE scripts would read them.
  std::error_code removeError;
  if (!args.addresses.empty() && !std::filesystem::remove(args.addresses, removeError) && removeError) {
    std::fprintf(stderr, "gamecheck: cannot remove %s\n", utf8(args.addresses).c_str());
    return 2;
  }

  EngineExterns engine;
  if (!args.engineExterns.empty() && !read_engine_externs(args.engineExterns, engine)) return 2;

  // An assembly only optional entries name may be absent from this build: read it only when the dump has it.
  std::error_code dumpError;
  const std::vector<std::string> assemblies = present_assemblies(pm::map::kAllEntries, [&](const std::string& a) {
    const std::filesystem::path folder = args.dump / std::filesystem::path(std::u8string(a.begin(), a.end()));
    return std::filesystem::is_directory(folder, dumpError);
  });
  GameModel model;
  std::string error;
  size_t unparsed = 0;
  if (!load_dump(args.dump, assemblies, model, error, &unparsed)) {
    std::fprintf(stderr, "gamecheck: %s\n", error.c_str());
    return 2;
  }
  // A member the model lacks could make a look-alike seem unique, so a partly read dump is refused.
  if (unparsed != 0) {
    std::fprintf(stderr, "gamecheck: %zu member lines of the dump could not be read\n", unparsed);
    return 2;
  }  // Every assembly of the dump, for the bases check: a parent's name is unique only if no assembly of the game shares it,
  // not merely none the map names. A line it could not read might be a type's, so that dump is refused too.
  std::vector<std::string> everyAssembly;
  const bool listed = each_entry(args.dump, [&](const std::filesystem::directory_entry& e) {
    std::error_code kindError;
    if (e.is_directory(kindError)) {
      const std::u8string folder = e.path().filename().u8string();
      everyAssembly.emplace_back(folder.begin(), folder.end());
    }
    return !kindError;
  });
  GameModel game;
  size_t gameUnparsed = 0;
  if (!listed || !load_dump(args.dump, everyAssembly, game, error, &gameUnparsed)) {
    std::fprintf(stderr, "gamecheck: %s\n", listed ? error.c_str() : "cannot list the dump's assemblies");
    return 2;
  }
  if (gameUnparsed != 0) {
    std::fprintf(stderr, "gamecheck: %zu member lines of the dump's other assemblies could not be read\n", gameUnparsed);
    return 2;
  }
  const std::vector<uint8_t> bytes = map_pe_file(args.image);
  const CodeImage image(bytes);
  if (bytes.empty() || !image.valid()) {
    std::fprintf(stderr, "gamecheck: %s is not a readable PE32+ image\n", utf8(args.image).c_str());
    return 2;
  }
  // The runtime takes a method's address from these tables, so an address the dump alone gives (a generic
  // definition's) must not pass here and be missing in the game.
  if (!args.noMethodTables) {
    MethodTables tables;
    if (!read_method_tables(bytes, assemblies, tables, error)) {
      std::fprintf(stderr, "gamecheck: %s: %s\n", utf8(args.image).c_str(), error.c_str());
      return 2;
    }
    apply_method_tables(tables, model);
  }

  // UnityPlayer.dll, for the native sites. One given that cannot be read is unreadable input.
  std::vector<uint8_t> unityBytes;
  std::optional<CodeImage> unity;
  if (!args.unityPlayer.empty()) {
    unityBytes = map_pe_file(args.unityPlayer);
    unity.emplace(unityBytes);
    if (unityBytes.empty() || !unity->valid()) {
      std::fprintf(stderr, "gamecheck: %s is not a readable PE32+ image\n", utf8(args.unityPlayer).c_str());
      return 2;
    }
  }

  // The build's IL2CPP metadata (global-metadata.dat), for the slots that name the methods and types code reaches.
  // One given that cannot be read is unreadable input.
  std::optional<pm::sdk::MetadataIndex> metadata;
  if (!args.metadata.empty()) {
    const std::filesystem::path& file = args.metadata;
    std::ifstream in(file, std::ios::binary);
    const std::vector<uint8_t> metadataBytes{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    metadata = pm::sdk::read_metadata(metadataBytes, image, image.image_base(), error);
    if (!metadata) {
      std::fprintf(stderr, "gamecheck: %s: %s\n", utf8(file).c_str(), error.c_str());
      return 2;
    }
  }

  const Resolution resolution =
      resolve(pm::map::kAllEntries, model, &image, {}, unity ? &*unity : nullptr, metadata ? &*metadata : nullptr);
  size_t counts[4] = {}, startupOnly = 0, inScene = 0;
  bool failed = false;  // a required entry that could be checked here did not resolve
  for (const Result& r : resolution.results) {
    if (checked_at_startup(r)) ++startupOnly;
    else if (checked_in_scene(r)) ++inScene;
    else ++counts[static_cast<int>(r.status)];
    failed = failed || (!checked_elsewhere(r) && r.status != Status::Resolved && !(r.desc->flags & kOptional));
    std::printf("%s\n", line_for(r).c_str());
  }
  std::printf("%zu entries: %zu resolved, %zu missing, %zu ambiguous, %zu blocked, %zu checked at startup only, "
              "%zu checked in the scene files\n",
              resolution.results.size(), counts[static_cast<int>(Status::Resolved)],
              counts[static_cast<int>(Status::Missing)], counts[static_cast<int>(Status::Ambiguous)],
              counts[static_cast<int>(Status::Blocked)], startupOnly, inScene);
  // The icalls whose shapes the dump could not prove, against the engine's own externs for this build's Unity version.
  if (args.engineExterns.empty()) {
    std::printf("EXTERNS %zu stripped by this build, not proven: give --engine-externs\n",
                check_externs(resolution, nullptr).stripped);
  } else if (const std::string built = pm::engine::read(args.gameData).engine; built != engine.unity) {
    std::printf("EXTERNS refused: the engine's externs are Unity %s's, and this build is Unity %s's\n", engine.unity.c_str(),
                built.empty() ? "an unread version" : built.c_str());
    failed = true;
  } else {
    const ExternCheck externs = check_externs(resolution, &engine);
    for (const std::string& line : externs.wrong) std::printf("%s\n", line.c_str());
    std::printf("EXTERNS %zu stripped by this build, %zu proven from Unity %s's assemblies, %zu wrong\n", externs.stripped,
                externs.proven, engine.unity.c_str(), externs.wrong.size());
    failed = failed || !externs.wrong.empty();
  }
  // Custom content numbers from one past the game's own ghost types and evidence, and names the game's
  // ghosts by their values' names (sdk/runtime/content_ids.h): report what this build holds.
  pm::content::GameEnums enums;
  if (const std::string why = pm::content::read_game_enums(model, resolution, enums); !why.empty()) {
    std::printf("CONTENT not read: %s\n", why.c_str());
  } else {
    std::printf("CONTENT GhostType %lld..%d, EvidenceType %lld..%d\n", static_cast<long long>(enums.lowestGhostType),
                enums.firstGhostType - 1, static_cast<long long>(enums.lowestEvidence), enums.firstEvidence - 1);
    for (const std::string& name : enums.unusable) std::printf("CONTENT no id for the value %s\n", name.c_str());
  }
  // The host's steering needs entries no mod names (host/steering.h): say whether this build gives them.
  std::string steeringLacks;
  for (const EntryDesc* d : pm::map::kSteeringEntries) {
    const Result* r = resolution.find(d->key);
    if (!r || !pm::map::steering_entry_usable(*d, r->status == Status::Resolved, r->rva != 0))
      steeringLacks += (steeringLacks.empty() ? "" : ", ") + std::string(d->key);
  }
  if (steeringLacks.empty()) std::printf("HOST steering available\n");
  else std::printf("HOST steering unavailable: %s\n", steeringLacks.c_str());
  // Typed handles convert to a base type's handle by the map's word: each base must be an ancestor in this build.
  const BaseCheck bases = check_bases(model, game, resolution);
  for (const std::string& line : bases.wrong) std::printf("%s\n", line.c_str());
  std::printf("BASES %zu checked, %zu wrong\n", bases.checked, bases.wrong.size());
  failed = failed || !bases.wrong.empty();
  if (!args.gameData.empty()) {
    const pm::engine::Versions versions = pm::engine::read(args.gameData);
    if (pm::engine::known(versions)) {
      std::printf("ENGINE %s, metadata %d\n", versions.engine.c_str(), versions.metadata);
    } else {
      std::printf("ENGINE refused: %s\n", pm::engine::refusal(versions).c_str());
      failed = true;
    }
  }
  const int switchedOff = args.mods.empty() ? 0 : check_mods(args.mods, resolution);
  if (switchedOff < 0) return 2;
  const int expectDifferent = args.expect.empty() ? 0 : check_expectations(args.expect, resolution);
  if (expectDifferent < 0) return 2;

  if (!args.sceneEntries.empty() && !write_scene_entries(args.sceneEntries, resolution)) return 2;
  if (!args.addresses.empty()) {
    std::FILE* out = nullptr;
    if (_wfopen_s(&out, args.addresses.c_str(), L"wb") != 0 || !out) {
      std::fprintf(stderr, "gamecheck: cannot write %s\n", utf8(args.addresses).c_str());
      return 2;
    }
    for (const Result& r : resolution.results) {
      if (r.status != Status::Resolved) continue;
      // A code entry's length is that of the function it lies in.
      const bool code = r.desc->kind == Kind::Method || r.desc->kind == Kind::Code || r.desc->kind == Kind::Export;
      const std::string length = code ? std::format("0x{:X}", image.function(r.rva).size()) : "";
      std::fprintf(out, "%s\t%s\t%s\t%s\n", r.desc->key, kind_word(r.desc->kind), value_of(r).c_str(), length.c_str());
    }
    if (std::fclose(out) != 0) {
      std::filesystem::remove(args.addresses, removeError);
      std::fprintf(stderr, "gamecheck: cannot write %s\n", utf8(args.addresses).c_str());
      return 2;
    }
  }
  return !failed && switchedOff == 0 && expectDifferent == 0 ? 0 : 1;
}

}  // namespace

// Anything thrown (a filesystem or allocation failure the code above does not foresee) is unreadable
// input: exit 2 with the reason, never an unhandled exception.
int wmain(int argc, wchar_t** argv) {
  try {
    return run(argc, argv);
  } catch (const std::exception& e) {
    std::fprintf(stderr, "gamecheck: stopped by an exception: %s\n", e.what());
  } catch (...) {
    std::fprintf(stderr, "gamecheck: stopped by an exception\n");
  }
  return 2;
}
