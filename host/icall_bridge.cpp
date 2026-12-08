#include "icall_bridge.h"

#include <array>
#include <utility>

#include "all.h"

namespace pm::icall {
namespace {

Marshal g_marshal{};

// One map entry's bridge maker, for code_for: null for an entry that needs none.
using Maker = void* (*)(void* engine);
template <size_t I>
constexpr Maker maker_at() {
  if constexpr (needs_bridge(*map::kAllEntries[I])) return &bridge<*map::kAllEntries[I]>;
  else return nullptr;
}
template <size_t... I>
constexpr std::array<Maker, sizeof...(I)> makers(std::index_sequence<I...>) {
  return {maker_at<I>()...};
}
// A bridge maker for every icall entry of the map that needs one, made from the entry at compile time.
constexpr auto kMakers = makers(std::make_index_sequence<std::size(map::kAllEntries)>{});

}  // namespace

void set_marshal(const Marshal& marshal) { g_marshal = marshal; }
const Marshal& marshal() { return g_marshal; }

void* code_for(const sdk::EntryDesc& d, void* engine) {
  if (!engine || d.kind != sdk::Kind::Icall) return nullptr;
  if (!needs_bridge(d)) return engine;
  for (size_t i = 0; i < kMakers.size(); ++i)
    if (map::kAllEntries[i] == &d) return kMakers[i] ? kMakers[i](engine) : nullptr;
  return nullptr;
}

}  // namespace pm::icall
