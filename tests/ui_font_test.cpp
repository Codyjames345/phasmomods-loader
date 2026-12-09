// core/ui.cpp's texts take the game's UI font from a text the game made, with that font's own material, never the
// sample's: a game text can draw its font with another font's material (on build 27202339 the rig's first text draws
// Caveat with the Arabic font's material, which turned the mods' text into pieces of Arabic letters).

#include <map>
#include <string>

#include "check.h"
#include "fake_game.h"
#include "game.h"
#include "game_api.h"

namespace {
// Stand-ins for the game's objects: each is its own address, and a text records what it was given.
struct Thing {
  void* font = nullptr;
  void* material = nullptr;
  bool alive = true;
};
Thing g_rig, g_sample, g_made, g_font, g_fontMaterial, g_otherMaterial, g_gameObject;
bool rigHasText = true;

void* text_in_children(void*, void*, bool, const void*) { return rigHasText ? &g_sample : nullptr; }
void* find_any(void*, bool, const void*) { return nullptr; }
void* get_font(void* text, const void*) { return static_cast<Thing*>(text)->font; }
void set_font(void* text, void* value, const void*) { static_cast<Thing*>(text)->font = value; }
void* get_shared_material(void* text, const void*) { return static_cast<Thing*>(text)->material; }
void set_shared_material(void* text, void* value, const void*) { static_cast<Thing*>(text)->material = value; }
void* font_material(void* asset, const void*) { return asset == &g_font ? &g_fontMaterial : nullptr; }
}  // namespace

namespace pm::game {
bool alive(void* value) { return value && static_cast<Thing*>(value)->alive; }
api::Ref<pm::map::Transform> transform_of(void*) { return nullptr; }
api::Ref<pm::map::Transform> object_transform(void*) { return nullptr; }
api::Ref<pm::map::Transform> rect_transform_of(void*) { return nullptr; }
api::Object new_game_object(const char*) { return api::Object::unchecked(&g_gameObject); }
api::Object add_component(void*, void*) { return api::Object::unchecked(&g_made); }
api::Object game_object_of(void*) { return nullptr; }
void destroy(void*) {}
void set_active(void*, bool) {}
void set_local_position(void*, Vector3) {}
void set_local_rotation(void*, Quaternion) {}
void set_local_scale(void*, Vector3) {}
api::Ref<pm::map::LocalPlayer> local_player_component() { return api::Ref<pm::map::LocalPlayer>::unchecked(&g_rig); }
}  // namespace pm::game

#include "../core/ui.cpp"

namespace pm::log {
void write(const char*, ...) {}
}  // namespace pm::log

namespace {
void give(const pm::sdk::EntryDesc* without) {
  namespace f = pm::fake;
  namespace m = pm::map;
  const auto method = [](const pm::sdk::EntryDesc& d, auto fn) { f::method(d, reinterpret_cast<void*>(fn)); };
  f::reset();
  static int textClass;
  f::type(m::TextMeshProUGUI, &textClass);
  method(m::Component_GetComponentInChildren, &text_in_children);
  method(m::UnityObject_FindObjectOfType, &find_any);
  method(m::TMP_Text_get_font, &get_font);
  method(m::TMP_Text_set_font, &set_font);
  method(m::TMP_Text_get_fontSharedMaterial, &get_shared_material);
  method(m::TMP_Text_set_fontSharedMaterial, &set_shared_material);
  method(m::TMP_Asset_get_material, &font_material);
  if (without) f::forget(*without);
  std::string missing;
  pm::api::bind(f::host(), missing);
}
void reset(const pm::sdk::EntryDesc* without = nullptr) {
  g_sample = {&g_font, &g_otherMaterial};  // as the game's text: the font drawn with another font's material
  g_made = {};
  rigHasText = true;
  give(without);
}

/** A new text takes the sample's font and the font's own material, not the material the sample draws with. */
void takes_the_fonts_own_material() {
  reset();
  pm::ui::create_text(nullptr, "name", 24);
  CHECK(g_made.font == &g_font);
  CHECK(g_made.material == &g_fontMaterial);
}
/** Without the font's own material the text keeps its own font and material: a font with the wrong atlas is worse. */
void no_font_without_its_material() {
  reset(&pm::map::TMP_Asset_get_material);
  pm::ui::create_text(nullptr, "name", 24);
  CHECK(!g_made.font && !g_made.material);
  reset();
  rigHasText = false;  // no text under the rig, and none active in the scene
  pm::ui::create_text(nullptr, "name", 24);
  CHECK(!g_made.font && !g_made.material);
}
}  // namespace

int main() {
  takes_the_fonts_own_material();
  no_font_without_its_material();
  return g_failures ? 1 : 0;
}
