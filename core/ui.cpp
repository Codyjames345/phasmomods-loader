#include "ui.h"

#include <algorithm>
#include <utility>

#include "Transform.h"
#include "UnityObject.h"
#include "UnityRendering.h"
#include "UnityUI.h"
#include "game.h"
#include "log.h"
#include "runtime.h"

// Every Unity UI member here is a map entry (sdk/map/UnityUI.h, Transform.h), reached through the game
// API, so a game update moves only the map.
namespace pm::ui {
namespace {

phasmo::Vector2 to_game(Vec2 v) { return {v.x, v.y}; }

// A text the game itself made, to copy its font from. One under this client's own player rig comes first: since build
// 27202339 the rig holds the ghost voice command panel, whose texts use the game's UI font (Caveat, as the journal's do),
// and they are there whether or not they are on screen. Which text the rest of the scene happens to hold is not
// something to depend on: an emote's name came out in another font entirely (the user's report, 2026-11-10).
void* game_text_sample() {
  void* type = phasmo::TextMeshProUGUI::type.type_object();  // a System.Type: raw by design
  if (!type) return nullptr;
  const auto rig = game::local_player_component();
  if (const auto own = rig ? phasmo::Component::GetComponentInChildren(rig, type, true) : nullptr;
      own && game::alive(own.raw()))
    return own.raw();
  return phasmo::Object::FindObjectOfType(type, false).raw();
}

// Give the text the game's own UI font, taken from a text the game made, and that font's own material. Never the
// sample's material: a text's material is set apart from its font and can be another font's. The rig's first text on
// build 27202339 draws Caveat with the Arabic font's material, which drew the mods' text from the Arabic atlas (the
// user's report, 2026-12-09).
void style_like_game(void* text) {
  const auto sample = api::Object::unchecked(game_text_sample());  // still a void* return until 3c
  if (!sample || sample.raw() == text || !game::alive(sample.raw())) return;
  const auto font = phasmo::TMP_Text::get_font(sample);
  const auto material = font ? phasmo::TMP_Asset::get_material(font) : nullptr;
  if (!font || !material) return;  // without the font's own material the font would draw from the wrong atlas
  phasmo::TMP_Text::set_font(text, font);
  phasmo::TMP_Text::set_fontSharedMaterial(text, material.raw());  // the still-void* text goes raw, so the material does too
}

void* child(void* parent, const char* name) {
  const auto go = game::new_game_object(name);
  if (go && parent) phasmo::Transform::SetParent(game::object_transform(go.raw()), game::transform_of(parent), false);
  return go.raw();
}

// A problem named once, so a mod built wrong is in the log without the line filling it every frame.
void warn_once(bool& seen, const char* what) {
  if (std::exchange(seen, true)) return;
  PM_LOG("ui: %s", what);
}

int32_t alignment(Align align) {
  switch (align) {
    case Align::TopLeft: return phasmo::TextAlignmentOptions::TopLeft();
    case Align::Left: return phasmo::TextAlignmentOptions::Left();
    case Align::Top: return phasmo::TextAlignmentOptions::Top();
    case Align::Center: break;
  }
  return phasmo::TextAlignmentOptions::Center();
}

}  // namespace

// Every member is reached through the map, so there is nothing to bind: a missing one fails closed where it is used.
bool resolve() { return true; }

api::Object create_canvas(const char* name, int sortingOrder) {
  const auto go = game::new_game_object(name);
  if (!go) return nullptr;
  const auto canvas = game::add_component(go.raw(), phasmo::Canvas::type.type_object());
  phasmo::Canvas::set_renderMode(canvas, phasmo::RenderMode::ScreenSpaceOverlay());
  phasmo::Canvas::set_sortingOrder(canvas, sortingOrder);
  const auto scaler = game::add_component(go.raw(), phasmo::CanvasScaler::type.type_object());
  phasmo::CanvasScaler::set_uiScaleMode(scaler, phasmo::CanvasScaler::ScaleWithScreenSize());
  phasmo::CanvasScaler::set_referenceResolution(scaler, phasmo::Vector2{1920, 1080});
  phasmo::CanvasScaler::set_matchWidthOrHeight(scaler, 0.5f);
  return canvas;
}

api::Object create_text(void* parent, const char* name, float fontSize) {
  const auto go = api::Object::unchecked(child(parent, name));  // still a void* return until 3c
  const auto text = game::add_component(go.raw(), phasmo::TextMeshProUGUI::type.type_object());
  if (!text) return nullptr;
  style_like_game(text.raw());
  phasmo::TMP_Text::set_fontSize(text, fontSize);
  phasmo::TMP_Text::set_alignment(text, alignment(Align::Center));
  phasmo::TMP_Text::set_enableWordWrapping(text, false);
  phasmo::Graphic::set_raycastTarget(text, false);
  return text;
}

// A RawImage without a texture is a solid quad of its colour. (Plain Images created on the mod's
// canvases set their colour but did not draw in game; RawImages do.)
api::Object create_image(void* parent, const char* name, Color color) {
  const auto image = create_raw_image(parent, name, nullptr);
  if (image) set_color(image.raw(), color);
  return image;
}

api::Object create_raw_image(void* parent, const char* name, void* texture) {
  const auto go = api::Object::unchecked(child(parent, name));  // still a void* return until 3c
  const auto image = game::add_component(go.raw(), phasmo::RawImage::type.type_object());
  if (!image) return nullptr;
  phasmo::RawImage::set_texture(image, texture);
  phasmo::Graphic::set_raycastTarget(image, false);
  return image;
}

void set_texture(void* rawImage, void* texture) { phasmo::RawImage::set_texture(rawImage, texture); }

api::Object create_sprite_image(void* parent, const char* name, void* sprite) {
  const auto go = api::Object::unchecked(child(parent, name));  // still a void* return until 3c
  const auto image = game::add_component(go.raw(), phasmo::Image::type.type_object());
  if (!image) return nullptr;
  phasmo::Image::set_sprite(image, sprite);
  phasmo::Graphic::set_raycastTarget(image, false);
  return image;
}

void set_sprite(void* image, void* sprite) { phasmo::Image::set_sprite(image, sprite); }
void set_uv_rect(void* rawImage, Rect uv) {
  const phasmo::Rect r{uv.x, uv.y, uv.width, uv.height};
  phasmo::RawImage::set_uvRect(rawImage, &r);
}

bool contains(void* component, Vec2 screenPoint, void* camera) {
  if (!component || !game::alive(component)) return false;
  const auto rt = game::rect_transform_of(component);  // a RectTransform, checked by the helper
  return rt && phasmo::RectTransformUtility::RectangleContainsScreenPoint(rt.raw(), to_game(screenPoint), camera);
}

bool normalized_point(void* component, Vec2 screenPoint, Vec2& out, void* camera) {
  if (!component || !game::alive(component)) return false;
  const auto rt = game::rect_transform_of(component);  // a RectTransform, checked by the helper
  if (!rt) return false;
  phasmo::Vector2 local{};
  if (!phasmo::RectTransformUtility::ScreenPointToLocalPointInRectangle(rt.raw(), to_game(screenPoint), camera, &local))
    return false;
  const phasmo::Rect r = phasmo::RectTransform::get_rect(rt.raw());
  if (r.width <= 0 || r.height <= 0) return false;
  out = {(local.x - r.x) / r.width, (local.y - r.y) / r.height};
  return out.x >= 0 && out.x <= 1 && out.y >= 0 && out.y <= 1;
}

void destroy(void* component) {
  if (component && game::alive(component)) game::destroy(game::game_object_of(component));
}

void set_active(void* component, bool on) {
  if (component && game::alive(component)) game::set_active(game::game_object_of(component), on);
}

void place(void* gameObjectOrComponent, Vec2 anchor, Vec2 pivot, Vec2 position, Vec2 size) {
  const auto rt = game::rect_transform_of(gameObjectOrComponent);  // a RectTransform, checked by the helper
  if (!rt) {
    static bool warned = false;
    warn_once(warned, "an object asked to be placed has no RectTransform; nothing is laid out");
    return;
  }
  phasmo::RectTransform::set_anchorMin(rt.raw(), to_game(anchor));
  phasmo::RectTransform::set_anchorMax(rt.raw(), to_game(anchor));
  phasmo::RectTransform::set_pivot(rt.raw(), to_game(pivot));
  phasmo::RectTransform::set_anchoredPosition(rt.raw(), to_game(position));
  phasmo::RectTransform::set_sizeDelta(rt.raw(), to_game(size));
}

void set_alignment(void* text, Align align) { phasmo::TMP_Text::set_alignment(text, alignment(align)); }
void set_word_wrap(void* text, bool on) { phasmo::TMP_Text::set_enableWordWrapping(text, on); }
float font_size(void* text) { return phasmo::TMP_Text::get_fontSize(text); }
float font_size_max(void* text) { return phasmo::TMP_Text::get_fontSizeMax(text); }
void set_fixed_font_size(void* text, float size) {
  phasmo::TMP_Text::set_enableAutoSizing(text, false);
  phasmo::TMP_Text::set_fontSize(text, size);
}
void set_auto_size(void* text, float min, float max) {
  phasmo::TMP_Text::set_fontSizeMax(text, max);
  phasmo::TMP_Text::set_fontSizeMin(text, min);
  phasmo::TMP_Text::set_enableAutoSizing(text, true);
}

void set_text(void* text, const char* utf8) { phasmo::TMP_Text::set_text(text, api::make_string(utf8)); }
/**
 * Graphic.color is virtual and TMP_Text keeps its own colour (m_fontColor), so call the override the
 * object's class runs, as the game does; the base setter would leave a text's colour unchanged.
 */
void set_color(void* graphic, Color color) {
  const phasmo::Color c{color.r, color.g, color.b, color.a};
  phasmo::Graphic::set_color.virtual_call(graphic, &c);
}

Color color(void* graphic) {
  const phasmo::Color c = phasmo::Graphic::get_color.virtual_call(graphic);
  return {c.r, c.g, c.b, c.a};
}

// A UI object pinned between two corners of its parent, with a size delta on top of that. place() keeps both
// anchors equal, which is what a laid-out row wants; a stretch needs two different ones, which no helper in
// the map sets for us.
void stretch(void* gameObjectOrComponent, Vec2 anchorMin, Vec2 anchorMax, Vec2 pivot, Vec2 position,
             Vec2 sizeDelta) {
  const auto rt = game::rect_transform_of(gameObjectOrComponent);  // a RectTransform, checked by the helper
  if (!rt) {
    static bool warned = false;
    warn_once(warned, "an object asked to be stretched has no RectTransform; nothing is laid out");
    return;
  }
  phasmo::RectTransform::set_anchorMin(rt.raw(), to_game(anchorMin));
  phasmo::RectTransform::set_anchorMax(rt.raw(), to_game(anchorMax));
  phasmo::RectTransform::set_pivot(rt.raw(), to_game(pivot));
  phasmo::RectTransform::set_anchoredPosition(rt.raw(), to_game(position));
  phasmo::RectTransform::set_sizeDelta(rt.raw(), to_game(sizeDelta));
}

// Built the way Unity's own editor builds one: a viewport carrying the game's clip and its ScrollRect, a
// background inside it that takes the pointer (the ScrollRect scrolls on the pointer, and sees it only
// through a graphic whose raycastTarget is on), and a content object pinned to the viewport's top edge as
// tall as the whole list. A row laid out at anchor {0.5, 1} and y = -(index + 0.5) * pitch therefore sits
// where the list says, whatever the list's height.
//
// The order below is not free. An object made through the GameObject constructor answers for a plain Transform;
// it has a RectTransform only once it takes a component of a class that requires one, and every UI class in the
// game's own UnityEngine.UI declares [RequireComponent(typeof(RectTransform))]: Graphic (so Image and RawImage),
// TextMeshProUGUI, RectMask2D, ScrollRect and LayoutElement. That is the order every row of the dev menu is made
// in and the only one proven in game; the layout entries refuse an object without one (2026-11-12). So the
// viewport's components go on before it is placed, and the content, which shows nothing itself, carries a
// LayoutElement to be a UI object at all: ScrollRect.content and the height set_scroll_height writes are both
// RectTransforms, not Transforms.
ScrollView create_scroll_view(void* parent, const char* name, Vec2 position, Vec2 size, float contentHeight) {
  ScrollView view;
  const std::string base = name && *name ? name : "pm scroll view";
  view.viewport = child(parent, base.c_str());
  if (!view.viewport) return view;
  view.scroll = game::add_component(view.viewport, phasmo::ScrollRect::type.type_object());
  game::add_component(view.viewport, phasmo::RectMask2D::type.type_object());
  place(view.viewport, {0.5f, 0.5f}, {0.5f, 0.5f}, position, size);
  view.height = size.y;
  view.contentHeight = contentHeight;
  if (const auto back = create_raw_image(view.viewport, (base + " back").c_str(), nullptr)) {
    stretch(back.raw(), {0.0f, 0.0f}, {1.0f, 1.0f}, {0.5f, 0.5f}, {0.0f, 0.0f}, {0.0f, 0.0f});
    // It is there only to catch a drag anywhere in the view, so it paints nothing: a RawImage left at its default
    // colour is a white sheet behind the rows (the dev menu's live test of 2026-11-12 showed it).
    set_color(back.raw(), {0.0f, 0.0f, 0.0f, 0.0f});
    phasmo::Graphic::set_raycastTarget(back, true);
  }
  view.content = child(view.viewport, (base + " content").c_str());
  if (view.content) {
    game::add_component(view.content, phasmo::LayoutElement::type.type_object());
    stretch(view.content, {0.0f, 1.0f}, {1.0f, 1.0f}, {0.5f, 1.0f}, {0.0f, 0.0f}, {0.0f, contentHeight});
  }
  if (!view.scroll) return view;  // no ScrollRect: the rows still show, they just cannot move
  // The content and viewport fields want a RectTransform, which rect_transform_of has already checked for.
  if (const auto contentRt = game::rect_transform_of(view.content))
    phasmo::ScrollRect::content.set(view.scroll, contentRt.raw());
  if (const auto viewportRt = game::rect_transform_of(view.viewport))
    phasmo::ScrollRect::viewport.set(view.scroll, viewportRt.raw());
  phasmo::ScrollRect::vertical.set(view.scroll, true);
  phasmo::ScrollRect::horizontal.set(view.scroll, false);
  // A ScrollRect made at run time holds the free-running mode (Unity's editor-only Reset never runs), which
  // would let a drag throw the list out of the menu for good.
  phasmo::ScrollRect::movementType.set(view.scroll, phasmo::ScrollMovementType::Clamped());
  phasmo::ScrollRect::set_verticalNormalizedPosition(view.scroll, 1.0f);  // lists start at the top
  return view;
}

void set_scroll_height(ScrollView& view, float contentHeight) {
  const float fraction = view.scroll && view.contentHeight > view.height
                             ? phasmo::ScrollRect::get_verticalNormalizedPosition(view.scroll)
                             : 1.0f;
  view.contentHeight = contentHeight;
  if (!view.content) return;
  const auto rt = game::rect_transform_of(view.content);  // a RectTransform, checked by the helper
  if (!rt) {
    static bool warned = false;
    warn_once(warned, "a scroll view's content has no RectTransform: its height is not set");
    return;
  }
  const phasmo::Vector2 size = phasmo::RectTransform::get_sizeDelta(rt.raw());
  phasmo::RectTransform::set_sizeDelta(rt.raw(), phasmo::Vector2{size.x, contentHeight});
  // After the new height, so the game clamps the position it is given against the bounds the list now has.
  if (view.scroll) phasmo::ScrollRect::set_verticalNormalizedPosition(view.scroll, fraction);
}

void scroll_reveal(const ScrollView& view, float fromTop, float band) {
  if (!view.scroll || !(view.contentHeight > view.height)) return;
  const float span = view.contentHeight - view.height;
  const float current = (1.0f - phasmo::ScrollRect::get_verticalNormalizedPosition(view.scroll)) * span;
  const float top = scroll_top_needed(view.contentHeight, view.height, current, fromTop, band);
  if (top == current) return;  // the band is showing already: leave the list where the player put it
  phasmo::ScrollRect::set_verticalNormalizedPosition(view.scroll, 1.0f - top / span);
  phasmo::ScrollRect::StopMovement(view.scroll);  // a key press wins over a drag's inertia
}

}  // namespace pm::ui

namespace pm::ui {

api::Object create_world_canvas(const char* name, void* follow, float metresPerUnit) {
  if (!follow || !game::alive(follow)) return nullptr;
  const auto go = game::new_game_object(name);
  if (!go) return nullptr;
  const auto canvas = game::add_component(go.raw(), phasmo::Canvas::type.type_object());
  if (!canvas) {
    game::destroy(go.raw());
    return nullptr;
  }
  phasmo::Canvas::set_renderMode(canvas, phasmo::RenderMode::WorldSpace());
  const auto t = game::object_transform(go.raw());
  // The game's SetParent on a handle plus a still-void* follow: both raw through the bridge.
  phasmo::Transform::SetParent(t.raw(), follow, false);
  game::set_local_position(t.raw(), {0.0f, 0.0f, 0.0f});
  game::set_local_rotation(t.raw(), {0.0f, 0.0f, 0.0f, 1.0f});
  game::set_local_scale(t.raw(), {metresPerUnit, metresPerUnit, metresPerUnit});
  return canvas;
}

api::Object texture_from_rgba(int width, int height, const uint8_t* rgba, size_t bytes) {
  if (width <= 0 || height <= 0 || !rgba || bytes != static_cast<size_t>(width) * static_cast<size_t>(height) * 4)
    return nullptr;
  const auto texture = phasmo::Texture2D::type.make();
  if (!texture) return nullptr;
  // One level, no mip chain: the player's texture quality setting drops a texture's top mip levels, which made the
  // Emotes wheel's shapes blocky; and a texture with levels left unwritten shows the engine's grey fill.
  if (phasmo::Texture2D::ctor_format.available() && phasmo::TextureFormat::RGBA32() != 0)
    phasmo::Texture2D::ctor_format(texture, width, height, static_cast<int32_t>(phasmo::TextureFormat::RGBA32()), false);
  else
    phasmo::Texture2D::ctor(texture, width, height);
  phasmo::Object::set_hideFlags(texture, phasmo::HideFlags::DontUnloadUnusedAsset());
  const auto pixels = phasmo::Texture2D::GetPixels32(texture, 0);
  const api::Array<phasmo::Color32> texels{pixels.raw()};
  if (texels.size() * sizeof(phasmo::Color32) != bytes) {
    game::destroy(texture.raw());
    return nullptr;
  }
  std::copy_n(rgba, bytes, reinterpret_cast<uint8_t*>(&texels[0]));
  phasmo::Texture2D::SetPixels32(texture, pixels, 0);
  // Its levels written from level 0, should the fallback constructor have given it a chain.
  phasmo::Texture2D::Apply(texture, true, true);
  return texture;
}

}  // namespace pm::ui
