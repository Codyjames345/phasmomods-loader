#pragma once

// Unity's UI package (UnityEngine.UI): the grid layout, the button and the controls' bases the journal's
// widgets use. Not obfuscated, so every entry is by real name. The host's journal
// (host/content_journal.h) lays out the ghost grids and follows clicks on its list entries with them.
// Like every phasmo:: wrapper, these reach every mod.

#include "Transform.h"
#include "Camera.h"
#include "UnityEvents.h"
#include "UnityObject.h"
#include "UnityRendering.h"
#include "entry.h"
#include "game_api.h"

namespace pm::map {

inline constexpr const char* UnityUI_Vector2[] = {"Vector2"};
inline constexpr const char* UnityUI_int[] = {"int"};
inline constexpr const char* UnityUI_float[] = {"float"};

/// Unity's grid layout (UnityEngine.UI), a Behaviour: it places its active children in cells of one
/// size, row by row, in their sibling order. Inferred: Unity's documented API.
inline constexpr pm::sdk::EntryDesc GridLayoutGroup{.key = "GridLayoutGroup", .name = "GridLayoutGroup",
                                                    .assembly = "UnityEngine.UI", .ns = "UnityEngine.UI"};

/// The cell size, two floats. Inferred: Unity's documented property getter.
inline constexpr pm::sdk::EntryDesc GridLayoutGroup_get_cellSize{
    .key = "GridLayoutGroup.get_cellSize", .kind = pm::sdk::Kind::Method, .owner = "GridLayoutGroup",
    .name = "get_cellSize"};

/// Sets the cell size. Inferred: Unity's documented property setter.
inline constexpr pm::sdk::EntryDesc GridLayoutGroup_set_cellSize{
    .key = "GridLayoutGroup.set_cellSize", .kind = pm::sdk::Kind::Method, .owner = "GridLayoutGroup",
    .name = "set_cellSize", .params = UnityUI_Vector2};

/// The space between cells, two floats. Inferred: Unity's documented property getter.
inline constexpr pm::sdk::EntryDesc GridLayoutGroup_get_spacing{
    .key = "GridLayoutGroup.get_spacing", .kind = pm::sdk::Kind::Method, .owner = "GridLayoutGroup",
    .name = "get_spacing"};

/// How the grid's columns are counted, a GridConstraint. Inferred: Unity's documented property getter.
inline constexpr pm::sdk::EntryDesc GridLayoutGroup_get_constraint{
    .key = "GridLayoutGroup.get_constraint", .kind = pm::sdk::Kind::Method, .owner = "GridLayoutGroup",
    .name = "get_constraint"};

/// Sets how the grid's columns are counted, a GridConstraint. Matched by name alone, its one overload: the model names
/// its parameter's type only "Constraint", which Final IK's own Constraint class shares. Inferred: Unity's documented
/// property setter.
inline constexpr pm::sdk::EntryDesc GridLayoutGroup_set_constraint{
    .key = "GridLayoutGroup.set_constraint", .kind = pm::sdk::Kind::Method, .owner = "GridLayoutGroup",
    .name = "set_constraint"};

/// The fixed number of columns (or rows) the constraint keeps. Inferred: Unity's documented property
/// getter.
inline constexpr pm::sdk::EntryDesc GridLayoutGroup_get_constraintCount{
    .key = "GridLayoutGroup.get_constraintCount", .kind = pm::sdk::Kind::Method, .owner = "GridLayoutGroup",
    .name = "get_constraintCount"};

/// Sets the fixed number of columns (or rows). Inferred: Unity's documented property setter.
inline constexpr pm::sdk::EntryDesc GridLayoutGroup_set_constraintCount{
    .key = "GridLayoutGroup.set_constraintCount", .kind = pm::sdk::Kind::Method, .owner = "GridLayoutGroup",
    .name = "set_constraintCount", .params = UnityUI_int};

/// How a grid counts its columns, an enum nested in GridLayoutGroup. Inferred: Unity's documented API.
inline constexpr pm::sdk::EntryDesc GridConstraint{.key = "GridConstraint", .owner = "GridLayoutGroup",
                                                   .name = "Constraint"};

/// A fixed number of columns. Inferred: Unity's documented API.
inline constexpr pm::sdk::EntryDesc GridConstraint_FixedColumnCount{.key = "GridConstraint.FixedColumnCount",
                                                                    .kind = pm::sdk::Kind::EnumValue,
                                                                    .owner = "GridConstraint",
                                                                    .name = "FixedColumnCount"};

/// Unity's base of the vertical and horizontal layouts (UnityEngine.UI), a Behaviour: it places its
/// active children in a column or a row, `spacing` apart. Inferred: Unity's documented API.
inline constexpr pm::sdk::EntryDesc HorizontalOrVerticalLayoutGroup{.key = "HorizontalOrVerticalLayoutGroup",
                                                                    .name = "HorizontalOrVerticalLayoutGroup",
                                                                    .assembly = "UnityEngine.UI",
                                                                    .ns = "UnityEngine.UI"};

/// The space between children, a float. Inferred: Unity's documented property getter.
inline constexpr pm::sdk::EntryDesc HorizontalOrVerticalLayoutGroup_get_spacing{
    .key = "HorizontalOrVerticalLayoutGroup.get_spacing", .kind = pm::sdk::Kind::Method,
    .owner = "HorizontalOrVerticalLayoutGroup", .name = "get_spacing"};

/// Sets the space between children. Inferred: Unity's documented property setter.
inline constexpr pm::sdk::EntryDesc HorizontalOrVerticalLayoutGroup_set_spacing{
    .key = "HorizontalOrVerticalLayoutGroup.set_spacing", .kind = pm::sdk::Kind::Method,
    .owner = "HorizontalOrVerticalLayoutGroup", .name = "set_spacing", .params = UnityUI_float};

/// Unity's base of the controls (UnityEngine.UI), a UIBehaviour. Inferred: Unity's documented API.
inline constexpr pm::sdk::EntryDesc Selectable{.key = "Selectable", .name = "Selectable", .assembly = "UnityEngine.UI",
                                               .ns = "UnityEngine.UI"};

/// Unity's button (UnityEngine.UI), a Selectable. Inferred: Unity's documented API.
inline constexpr pm::sdk::EntryDesc Button{.key = "Button", .name = "Button", .assembly = "UnityEngine.UI",
                                           .ns = "UnityEngine.UI", .base = &Selectable};

/// Runs the button's click: while the button is active (IsActive) and interactable (IsInteractable),
/// both asked as virtual calls, it invokes onClick. OnPointerClick checks the event is the left
/// button's and jumps here; OnSubmit calls it, then, still active and interactable, shows the
/// pressed state. Private. Decompiled.
inline constexpr pm::sdk::EntryDesc Button_Press{.key = "Button.Press", .kind = pm::sdk::Kind::Method,
                                                 .confidence = pm::sdk::Confidence::Decompiled, .owner = "Button",
                                                 .name = "Press"};

/// The button's click event, a ButtonClickedEvent (a UnityEvent): what Button.Press invokes. The main menu's
/// Multiplayer tape is a Button whose event has one persistent listener, saved with the scene. Inferred: Unity's
/// documented property getter.
inline constexpr pm::sdk::EntryDesc Button_get_onClick{.key = "Button.get_onClick", .kind = pm::sdk::Kind::Method,
                                                       .owner = "Button", .name = "get_onClick"};

/// Unity's base of the UI's components (UnityEngine.UI, namespace UnityEngine.EventSystems). Inferred:
/// Unity's documented API. The class dump cannot prove which UIBehaviour the classes of namespace UnityEngine.UI
/// (Selectable, Graphic, the layout groups) derive from, since DoozyRuntime declares one too, so their handles carry
/// no base past it: reach this type from them with pm::api::as.
inline constexpr pm::sdk::EntryDesc UIBehaviour{.key = "UIBehaviour", .name = "UIBehaviour",
                                                .assembly = "UnityEngine.UI", .ns = "UnityEngine.EventSystems",
                                                .base = &MonoBehaviour};
/// Whether the component is active and enabled, virtual: Button.Press asks it first. Decompiled.
inline constexpr pm::sdk::EntryDesc UIBehaviour_IsActive{.key = "UIBehaviour.IsActive", .kind = pm::sdk::Kind::Method,
                                                         .confidence = pm::sdk::Confidence::Decompiled,
                                                         .owner = "UIBehaviour", .name = "IsActive"};

/// Unity UI's base of everything drawn (UnityEngine.UI). Inferred: Unity's documented API.
inline constexpr pm::sdk::EntryDesc Graphic{.key = "Graphic", .name = "Graphic", .assembly = "UnityEngine.UI",
                                            .ns = "UnityEngine.UI"};

/// Unity UI's image (UnityEngine.UI), a Graphic. Inferred: Unity's documented API.
inline constexpr pm::sdk::EntryDesc Image{.key = "Image", .name = "Image", .assembly = "UnityEngine.UI",
                                          .ns = "UnityEngine.UI", .base = &Graphic};

/// The Sprite it shows, or null. Inferred: Unity's documented property getter.
inline constexpr pm::sdk::EntryDesc Image_get_sprite{.key = "Image.get_sprite", .kind = pm::sdk::Kind::Method,
                                                     .owner = "Image", .name = "get_sprite"};

/// Sets the Sprite it shows, or null. Inferred: Unity's documented property setter.
inline constexpr pm::sdk::EntryDesc Image_set_sprite{.key = "Image.set_sprite", .kind = pm::sdk::Kind::Method,
                                                     .owner = "Image", .name = "set_sprite"};

/// Unity's canvas component (UnityEngine.UIModule), the root a UI is drawn in. Inferred: Unity's
/// documented API.
inline constexpr pm::sdk::EntryDesc Canvas{.key = "Canvas", .name = "Canvas", .assembly = "UnityEngine.UIModule",
                                           .ns = "UnityEngine", .base = &Behaviour};

/// The canvas's scale: screen pixels per canvas unit. Inferred: Unity's documented property getter.
inline constexpr pm::sdk::EntryDesc Canvas_get_scaleFactor{.key = "Canvas.get_scaleFactor",
                                                           .kind = pm::sdk::Kind::Method, .owner = "Canvas",
                                                           .name = "get_scaleFactor"};

/// The camera a canvas that is not drawn over the screen is seen through. Inferred: Unity's documented property getter.
inline constexpr pm::sdk::EntryDesc Canvas_get_worldCamera{.key = "Canvas.get_worldCamera", .kind = pm::sdk::Kind::Method,
                                                           .owner = "Canvas", .name = "get_worldCamera",
                                                           .type = "@Camera"};

/// Whether the control takes input, virtual: Button.Press asks it after IsActive. Decompiled.
inline constexpr pm::sdk::EntryDesc Selectable_IsInteractable{
    .key = "Selectable.IsInteractable", .kind = pm::sdk::Kind::Method, .confidence = pm::sdk::Confidence::Decompiled,
    .owner = "Selectable", .name = "IsInteractable"};

/// Whether the control can be used, as its inspector sets it. Optional: only diagnostics read it.
/// Inferred: Unity's documented property getter.
inline constexpr pm::sdk::EntryDesc Selectable_get_interactable{
    .key = "Selectable.get_interactable", .kind = pm::sdk::Kind::Method, .flags = pm::sdk::kOptional,
    .owner = "Selectable", .name = "get_interactable"};

inline constexpr const char* UnityUI_bool[] = {"bool"};

/// Sets whether the control can be used. Inferred: Unity's documented property setter.
inline constexpr pm::sdk::EntryDesc Selectable_set_interactable{
    .key = "Selectable.set_interactable", .kind = pm::sdk::Kind::Method, .owner = "Selectable",
    .name = "set_interactable", .params = UnityUI_bool};

/// The Graphic the control tints as its state changes. Inferred: Unity's documented property getter.
inline constexpr pm::sdk::EntryDesc Selectable_get_targetGraphic{
    .key = "Selectable.get_targetGraphic", .kind = pm::sdk::Kind::Method, .owner = "Selectable",
    .name = "get_targetGraphic", .type = "@Graphic"};

/// Sets the Graphic the control tints. Inferred: Unity's documented property setter.
inline constexpr pm::sdk::EntryDesc Selectable_set_targetGraphic{
    .key = "Selectable.set_targetGraphic", .kind = pm::sdk::Kind::Method, .owner = "Selectable",
    .name = "set_targetGraphic"};

/// Unity's toggle (UnityEngine.UI), a Selectable. Inferred: Unity's documented API.
inline constexpr pm::sdk::EntryDesc Toggle{.key = "Toggle", .name = "Toggle", .assembly = "UnityEngine.UI",
                                           .ns = "UnityEngine.UI", .base = &Selectable};

/// The Graphic the toggle shows while it is on. Inferred: Unity's documented field.
inline constexpr pm::sdk::EntryDesc Toggle_graphic{.key = "Toggle.graphic", .kind = pm::sdk::Kind::Field,
                                                   .owner = "Toggle", .name = "graphic"};

/// The ToggleGroup the toggle belongs to, or null: the field behind the group property, which registers
/// with the group when set. Inferred: Unity's source.
inline constexpr pm::sdk::EntryDesc Toggle_m_Group{.key = "Toggle.m_Group", .kind = pm::sdk::Kind::Field,
                                                   .owner = "Toggle", .name = "m_Group"};

/// The toggle's change event, a ToggleEvent its listeners are on. Inferred: Unity's documented field.
inline constexpr pm::sdk::EntryDesc Toggle_onValueChanged{.key = "Toggle.onValueChanged",
                                                          .kind = pm::sdk::Kind::Field, .owner = "Toggle",
                                                          .name = "onValueChanged"};

/// Whether the toggle is on. Inferred: Unity's documented property getter.
inline constexpr pm::sdk::EntryDesc Toggle_get_isOn{.key = "Toggle.get_isOn", .kind = pm::sdk::Kind::Method,
                                                    .owner = "Toggle", .name = "get_isOn"};

/// Sets the toggle on or off without raising its change event. Inferred: Unity's documented API.
inline constexpr pm::sdk::EntryDesc Toggle_SetIsOnWithoutNotify{
    .key = "Toggle.SetIsOnWithoutNotify", .kind = pm::sdk::Kind::Method, .owner = "Toggle",
    .name = "SetIsOnWithoutNotify", .params = UnityUI_bool};

/// The toggle's change event type (a UnityEvent<bool>), nested in Toggle. Inferred: Unity's source.
inline constexpr pm::sdk::EntryDesc ToggleEvent{.key = "ToggleEvent", .owner = "Toggle", .name = "ToggleEvent",
                                                .assembly = "UnityEngine.UI", .base = &UnityEventBase};

/// The event's constructor: no listeners. Optional: the Mods panel's rows (menu_panel::can_copy_rows) and the Playable
/// Ghost mod's lobby tape use it, each checking it with pm::api::all_resolved; without it there is no Mods button, and
/// mods are chosen in the launcher only. Inferred: Unity's source.
inline constexpr pm::sdk::EntryDesc ToggleEvent_ctor{.key = "ToggleEvent.ctor", .kind = pm::sdk::Kind::Method,
                                                     .flags = pm::sdk::kOptional, .owner = "ToggleEvent",
                                                     .name = ".ctor"};

inline constexpr const char* UnityUI_PointerEventData[] = {"PointerEventData"};

/// Moves the control into its highlighted state, as the pointer entering it does. The event data is not
/// read. Inferred: Unity's documented API.
inline constexpr pm::sdk::EntryDesc Selectable_OnPointerEnter{
    .key = "Selectable.OnPointerEnter", .kind = pm::sdk::Kind::Method, .owner = "Selectable",
    .name = "OnPointerEnter", .params = UnityUI_PointerEventData};

/// Moves the control out of its highlighted state, as the pointer leaving it does. The event data is
/// not read. Inferred: Unity's documented API.
inline constexpr pm::sdk::EntryDesc Selectable_OnPointerExit{
    .key = "Selectable.OnPointerExit", .kind = pm::sdk::Kind::Method, .owner = "Selectable",
    .name = "OnPointerExit", .params = UnityUI_PointerEventData};

/// Unity's UI event system (UnityEngine.UI, namespace UnityEngine.EventSystems): it sends input to the
/// UI through its current input module. Inferred: Unity's documented API.
inline constexpr pm::sdk::EntryDesc EventSystem{.key = "EventSystem", .name = "EventSystem",
                                                .assembly = "UnityEngine.UI", .ns = "UnityEngine.EventSystems",
                                                .base = &UIBehaviour};

/// The event system in use, or null. Static. Inferred: Unity's documented property getter.
inline constexpr pm::sdk::EntryDesc EventSystem_get_current{.key = "EventSystem.get_current",
                                                            .kind = pm::sdk::Kind::Method, .flags = pm::sdk::kStatic,
                                                            .owner = "EventSystem", .name = "get_current",
                                                            .type = "@EventSystem"};

/// The input module the event system runs, a BaseInputModule (a Behaviour), or null. The game switches
/// it on while a player's journal is open. Inferred: Unity's source.
inline constexpr pm::sdk::EntryDesc EventSystem_currentInputModule{
    .key = "EventSystem.currentInputModule", .kind = pm::sdk::Kind::Field, .owner = "EventSystem",
    .name = "m_CurrentInputModule"};

inline constexpr const char* EventSystem_GameObject[] = {"GameObject"};

/// The GameObject the keyboard or gamepad selection is on, or null when nothing is: what
/// SetSelectedGameObject sets and what the input module's arrow-key navigation moves. A mod that shows a
/// list it scrolls can watch this to follow the player's selection. Inferred: Unity's documented property
/// getter.
inline constexpr pm::sdk::EntryDesc EventSystem_get_currentSelectedGameObject{
    .key = "EventSystem.get_currentSelectedGameObject", .kind = pm::sdk::Kind::Method, .owner = "EventSystem",
    .name = "get_currentSelectedGameObject", .type = "@GameObject"};

/// SetSelectedGameObject(go): moves the keyboard and gamepad selection to go, so the input module's
/// navigation starts from it; null clears the selection. Inferred: Unity's documented method.
inline constexpr pm::sdk::EntryDesc EventSystem_SetSelectedGameObject{
    .key = "EventSystem.SetSelectedGameObject", .kind = pm::sdk::Kind::Method,
    .confidence = pm::sdk::Confidence::Inferred, .owner = "EventSystem", .name = "SetSelectedGameObject",
    .params = EventSystem_GameObject};

/// A group of UI objects that can stop taking clicks together (UnityEngine.UIModule, namespace
/// UnityEngine), a Behaviour. Inferred: Unity's documented API.
inline constexpr pm::sdk::EntryDesc CanvasGroup{.key = "CanvasGroup", .name = "CanvasGroup",
                                                .assembly = "UnityEngine.UIModule", .ns = "UnityEngine",
                                                .base = &Behaviour};

/// Whether the group's objects take the pointer's clicks. Inferred: Unity's documented property setter.
inline constexpr pm::sdk::EntryDesc CanvasGroup_set_blocksRaycasts{
    .key = "CanvasGroup.set_blocksRaycasts", .kind = pm::sdk::Kind::Method, .owner = "CanvasGroup",
    .name = "set_blocksRaycasts", .params = UnityUI_bool};

/// TextMeshPro's base text (Unity.TextMeshPro, namespace TMPro). Inferred: TextMeshPro's documented API.
inline constexpr pm::sdk::EntryDesc TMP_Text{.key = "TMP_Text", .name = "TMP_Text", .assembly = "Unity.TextMeshPro",
                                             .ns = "TMPro", .base = &Graphic};

/// TextMesh Pro's UI text (Unity.TextMeshPro, namespace TMPro): every text on the journal's pages.
/// Inferred: TextMesh Pro's documented API.
inline constexpr pm::sdk::EntryDesc TextMeshProUGUI{.key = "TextMeshProUGUI", .name = "TextMeshProUGUI",
                                                    .assembly = "Unity.TextMeshPro", .ns = "TMPro", .base = &TMP_Text};

/// How a Canvas is drawn (UnityEngine.UIModule). Inferred: Unity's documented API.
inline constexpr pm::sdk::EntryDesc RenderMode{.key = "RenderMode", .name = "RenderMode",
                                               .assembly = "UnityEngine.UIModule", .ns = "UnityEngine"};

/// A canvas drawn over the screen, after every camera. Inferred: Unity's documented API.
inline constexpr pm::sdk::EntryDesc RenderMode_ScreenSpaceOverlay{
    .key = "RenderMode.ScreenSpaceOverlay", .kind = pm::sdk::Kind::EnumValue, .owner = "RenderMode",
    .name = "ScreenSpaceOverlay"};

/// A canvas drawn as a flat object in the world, as a VR menu is. Inferred: Unity's documented API.
inline constexpr pm::sdk::EntryDesc RenderMode_WorldSpace{.key = "RenderMode.WorldSpace",
                                                          .kind = pm::sdk::Kind::EnumValue, .owner = "RenderMode",
                                                          .name = "WorldSpace"};

/// Sets how the canvas is drawn, a RenderMode. Inferred: Unity's documented property setter.
inline constexpr pm::sdk::EntryDesc Canvas_set_renderMode{.key = "Canvas.set_renderMode", .kind = pm::sdk::Kind::Method,
                                                          .owner = "Canvas", .name = "set_renderMode"};

/// Sets the canvas's order among the screen's canvases: a higher order draws on top. Inferred: Unity's
/// documented property setter.
inline constexpr pm::sdk::EntryDesc Canvas_set_sortingOrder{.key = "Canvas.set_sortingOrder",
                                                            .kind = pm::sdk::Kind::Method, .owner = "Canvas",
                                                            .name = "set_sortingOrder"};

/// Scales a canvas to the screen (UnityEngine.UI, namespace UnityEngine.UI). Inferred: Unity's documented
/// API.
inline constexpr pm::sdk::EntryDesc CanvasScaler{.key = "CanvasScaler", .name = "CanvasScaler",
                                                 .assembly = "UnityEngine.UI", .ns = "UnityEngine.UI"};

/// How a CanvasScaler scales, an enum nested in it. Inferred: Unity's documented API.
inline constexpr pm::sdk::EntryDesc CanvasScaler_ScaleMode{.key = "CanvasScaler.ScaleMode", .owner = "CanvasScaler",
                                                           .name = "ScaleMode"};

/// The canvas scales with the screen's size against a reference resolution. Inferred: Unity's documented
/// API.
inline constexpr pm::sdk::EntryDesc CanvasScaler_ScaleWithScreenSize{
    .key = "CanvasScaler.ScaleMode.ScaleWithScreenSize", .kind = pm::sdk::Kind::EnumValue,
    .owner = "CanvasScaler.ScaleMode", .name = "ScaleWithScreenSize"};

/// Sets how the scaler scales, a CanvasScaler.ScaleMode. Inferred: Unity's documented property setter.
inline constexpr pm::sdk::EntryDesc CanvasScaler_set_uiScaleMode{.key = "CanvasScaler.set_uiScaleMode",
                                                                 .kind = pm::sdk::Kind::Method,
                                                                 .owner = "CanvasScaler", .name = "set_uiScaleMode"};

/// Sets the resolution the canvas is laid out for, a Vector2. Inferred: Unity's documented property setter.
inline constexpr pm::sdk::EntryDesc CanvasScaler_set_referenceResolution{
    .key = "CanvasScaler.set_referenceResolution", .kind = pm::sdk::Kind::Method, .owner = "CanvasScaler",
    .name = "set_referenceResolution"};

/// Sets how much the width (0) or the height (1) decides the scale. Inferred: Unity's documented property
/// setter.
inline constexpr pm::sdk::EntryDesc CanvasScaler_set_matchWidthOrHeight{
    .key = "CanvasScaler.set_matchWidthOrHeight", .kind = pm::sdk::Kind::Method, .owner = "CanvasScaler",
    .name = "set_matchWidthOrHeight"};

/// One canvas's pointer hit-tester (UnityEngine.UI): it turns the pointer's position into hits on that
/// canvas's graphics. The Canvas has no part of this of its own (no member of UnityEngine.UIModule's Canvas
/// mentions a raycast at all), so a canvas a mod makes at runtime catches nothing until it has one of these
/// (pm::api::buttons::catch_pointer). Read from the build 2026-11-12.
inline constexpr pm::sdk::EntryDesc GraphicRaycaster{.key = "GraphicRaycaster", .name = "GraphicRaycaster",
                                                     .assembly = "UnityEngine.UI", .ns = "UnityEngine.UI",
                                                     .base = &UIBehaviour};

inline constexpr const char* Graphic_Color[] = {"Color"};
inline constexpr const char* Graphic_bool[] = {"bool"};

/// The graphic's colour. Virtual: TextMeshPro keeps its own (TMP_Text overrides it), so call it as C#
/// does (virtual_call). Inferred: Unity's documented property getter.
inline constexpr pm::sdk::EntryDesc Graphic_get_color{.key = "Graphic.get_color", .kind = pm::sdk::Kind::Method,
                                                      .owner = "Graphic", .name = "get_color"};

/// Sets the graphic's colour. Virtual, as get_color. Inferred: Unity's documented property setter.
inline constexpr pm::sdk::EntryDesc Graphic_set_color{.key = "Graphic.set_color", .kind = pm::sdk::Kind::Method,
                                                      .owner = "Graphic", .name = "set_color", .params = Graphic_Color};

/// Sets whether the graphic catches the pointer. Decompiled: it keeps a flag and a copy of that flag, and
/// when the flag changes it puts the graphic into, or out of, the raycast list of the canvas it draws on
/// (UnityEngine.UI's own graphic registry) - in only while the component is active and enabled. The
/// raycaster walks nothing but that list, so a graphic with this off is never hit, hovered or clicked at
/// all: pm::ui::create_image makes its pictures with it off, and a row that must take a click switches it
/// on (pm::api::buttons::attach does it for a button).
inline constexpr pm::sdk::EntryDesc Graphic_set_raycastTarget{.key = "Graphic.set_raycastTarget",
                                                              .kind = pm::sdk::Kind::Method, .owner = "Graphic",
                                                              .name = "set_raycastTarget", .params = Graphic_bool};

/// The CanvasRenderer that draws the graphic. Inferred: Unity's documented property getter.
inline constexpr pm::sdk::EntryDesc Graphic_get_canvasRenderer{.key = "Graphic.get_canvasRenderer",
                                                               .kind = pm::sdk::Kind::Method, .owner = "Graphic",
                                                               .name = "get_canvasRenderer",
                                                               .type = "@CanvasRenderer"};

/// What draws a Graphic on its canvas (UnityEngine.UIModule). Inferred: Unity's documented API.
inline constexpr pm::sdk::EntryDesc CanvasRenderer{.key = "CanvasRenderer", .name = "CanvasRenderer",
                                                   .assembly = "UnityEngine.UIModule", .ns = "UnityEngine"};

/// The colour it multiplies the graphic by; a Toggle fades a graphic through it. Inferred: Unity's documented API.
inline constexpr pm::sdk::EntryDesc CanvasRenderer_GetColor{.key = "CanvasRenderer.GetColor",
                                                            .kind = pm::sdk::Kind::Method, .owner = "CanvasRenderer",
                                                            .name = "GetColor"};

/// Sets that colour. Inferred: Unity's documented API.
inline constexpr pm::sdk::EntryDesc CanvasRenderer_SetColor{.key = "CanvasRenderer.SetColor",
                                                            .kind = pm::sdk::Kind::Method, .owner = "CanvasRenderer",
                                                            .name = "SetColor", .params = Graphic_Color};

/// A graphic that shows a Texture (UnityEngine.UI); without one, a solid quad of its colour. Inferred:
/// Unity's documented API.
inline constexpr pm::sdk::EntryDesc RawImage{.key = "RawImage", .name = "RawImage", .assembly = "UnityEngine.UI",
                                             .ns = "UnityEngine.UI", .base = &Graphic};

/// Sets the texture it shows, or null. Inferred: Unity's documented property setter.
inline constexpr pm::sdk::EntryDesc RawImage_set_texture{.key = "RawImage.set_texture", .kind = pm::sdk::Kind::Method,
                                                         .owner = "RawImage", .name = "set_texture"};

/// Sets the part of the texture it shows, a Rect in 0..1. Inferred: Unity's documented property setter.
inline constexpr pm::sdk::EntryDesc RawImage_set_uvRect{.key = "RawImage.set_uvRect", .kind = pm::sdk::Kind::Method,
                                                        .owner = "RawImage", .name = "set_uvRect"};

/// Unity UI's hit tests in screen space (UnityEngine.UIModule), a static class. Inferred: Unity's
/// documented API.
inline constexpr pm::sdk::EntryDesc RectTransformUtility{.key = "RectTransformUtility", .name = "RectTransformUtility",
                                                         .assembly = "UnityEngine.UIModule", .ns = "UnityEngine"};

inline constexpr const char* RectTransformUtility_Contains_params[] = {"RectTransform", "Vector2", "Camera"};

/// Whether a screen point falls inside a RectTransform, as the camera that renders it sees it (null for a
/// canvas drawn over the screen). Static; another overload takes an offset too. Inferred: Unity's
/// documented API.
inline constexpr pm::sdk::EntryDesc RectTransformUtility_RectangleContainsScreenPoint{
    .key = "RectTransformUtility.RectangleContainsScreenPoint", .kind = pm::sdk::Kind::Method,
    .flags = pm::sdk::kStatic, .owner = "RectTransformUtility", .name = "RectangleContainsScreenPoint",
    .params = RectTransformUtility_Contains_params};

inline constexpr const char* RectTransformUtility_ToLocal_params[] = {"RectTransform", "Vector2", "Camera",
                                                                      "out Vector2"};

/// Where a screen point falls in a RectTransform's own space, into the Vector2 given; false when the
/// point's ray misses its plane. Static. Inferred: Unity's documented API.
inline constexpr pm::sdk::EntryDesc RectTransformUtility_ScreenPointToLocalPointInRectangle{
    .key = "RectTransformUtility.ScreenPointToLocalPointInRectangle", .kind = pm::sdk::Kind::Method,
    .flags = pm::sdk::kStatic, .owner = "RectTransformUtility", .name = "ScreenPointToLocalPointInRectangle",
    .params = RectTransformUtility_ToLocal_params};

/// Unity UI's scroll rect (UnityEngine.UI), an UIBehaviour: it moves a content RectTransform inside a
/// viewport, keeps it inside the viewport's bounds, and scrolls on the pointer itself (it is a drag and a
/// scroll handler), so a scroll view needs the canvas's GraphicRaycaster and one graphic inside the viewport
/// with raycastTarget on. It clips nothing by itself: a RectMask2D (or a Mask) on the viewport does that.
/// Present in this build's UnityEngine.UI (class dump); its behaviour is Unity's documented API.
inline constexpr pm::sdk::EntryDesc ScrollRect{.key = "ScrollRect", .name = "ScrollRect",
                                               .assembly = "UnityEngine.UI", .ns = "UnityEngine.UI"};

/// The RectTransform it scrolls (m_Content): null until something sets it, and then everything it scrolls is
/// a child of it. Inferred: from the class dump.
inline constexpr pm::sdk::EntryDesc ScrollRect_content{.key = "ScrollRect.content", .kind = pm::sdk::Kind::Field,
                                                       .owner = "ScrollRect", .name = "m_Content",
                                                       .type = "@RectTransform"};

/// The RectTransform it scrolls inside (m_Viewport), whose bounds it measures. Inferred: from the class dump.
inline constexpr pm::sdk::EntryDesc ScrollRect_viewport{.key = "ScrollRect.viewport", .kind = pm::sdk::Kind::Field,
                                                        .owner = "ScrollRect", .name = "m_Viewport",
                                                        .type = "@RectTransform"};

/// Whether it scrolls side to side (m_Horizontal). Inferred: from the class dump.
inline constexpr pm::sdk::EntryDesc ScrollRect_horizontal{.key = "ScrollRect.horizontal", .kind = pm::sdk::Kind::Field,
                                                          .owner = "ScrollRect", .name = "m_Horizontal",
                                                          .type = "bool"};

/// Whether it scrolls up and down (m_Vertical). Inferred: from the class dump.
inline constexpr pm::sdk::EntryDesc ScrollRect_vertical{.key = "ScrollRect.vertical", .kind = pm::sdk::Kind::Field,
                                                        .owner = "ScrollRect", .name = "m_Vertical",
                                                        .type = "bool"};

/// How a ScrollRect keeps its content inside the viewport, an enum nested in it: Unrestricted, Elastic,
/// Clamped. Inferred: Unity's documented API.
inline constexpr pm::sdk::EntryDesc ScrollMovementType{.key = "ScrollRect.MovementType", .owner = "ScrollRect",
                                                       .name = "MovementType"};

/// How the rect keeps its content in the viewport (m_MovementType), that enum's value. A ScrollRect made at
/// run time holds 0 (Unrestricted), because Unity's editor-only Reset never runs: set it to Clamped unless
/// the content is meant to run free. Inferred: from the class dump.
inline constexpr pm::sdk::EntryDesc ScrollRect_movementType{
    .key = "ScrollRect.movementType", .kind = pm::sdk::Kind::Field, .owner = "ScrollRect", .name = "m_MovementType"};

/// Clamped: the content stops at the viewport edge rather than stretching back. Inferred: from the value's
/// name and Unity's documented behaviour.
inline constexpr pm::sdk::EntryDesc ScrollMovementType_Clamped{
    .key = "ScrollRect.MovementType.Clamped", .kind = pm::sdk::Kind::EnumValue, .owner = "ScrollRect.MovementType",
    .name = "Clamped"};

inline constexpr const char* ScrollRect_bool[] = {"bool"};
inline constexpr const char* ScrollRect_float[] = {"float"};

/// Where the content sits, as a fraction of the way it can scroll (0 at the far bottom for a vertical view,
/// 1 at the far top). Decompiled: it calls the rect's own bounds update first, then answers through that.
inline constexpr pm::sdk::EntryDesc ScrollRect_get_verticalNormalizedPosition{
    .key = "ScrollRect.get_verticalNormalizedPosition", .kind = pm::sdk::Kind::Method,
    .confidence = pm::sdk::Confidence::Decompiled, .owner = "ScrollRect", .name = "get_verticalNormalizedPosition"};

/// Moves the content to that fraction: the setter forwards to the rect's own set-normalized-position with
/// the vertical axis and its content field. Decompiled (the setter is a thunk to the private method).
inline constexpr pm::sdk::EntryDesc ScrollRect_set_verticalNormalizedPosition{
    .key = "ScrollRect.set_verticalNormalizedPosition", .kind = pm::sdk::Kind::Method,
    .confidence = pm::sdk::Confidence::Decompiled, .owner = "ScrollRect", .name = "set_verticalNormalizedPosition",
    .params = ScrollRect_float};

/// Stops the content's inertia: it zeroes the two velocity floats it keeps. Decompiled.
inline constexpr pm::sdk::EntryDesc ScrollRect_StopMovement{
    .key = "ScrollRect.StopMovement", .kind = pm::sdk::Kind::Method, .confidence = pm::sdk::Confidence::Decompiled,
    .owner = "ScrollRect", .name = "StopMovement"};

/// Unity UI's rectangular clip (UnityEngine.UI), an UIBehaviour and an IClipper: it clips the graphics under
/// it to its own rectangle, without a stencil or a drawn mask of its own. Put it on a viewport, not on the
/// content. Present in this build's UnityEngine.UI (class dump).
inline constexpr pm::sdk::EntryDesc RectMask2D{.key = "RectMask2D", .name = "RectMask2D",
                                               .assembly = "UnityEngine.UI", .ns = "UnityEngine.UI"};

/// Unity UI's layout marker (UnityEngine.UI), a UIBehaviour: it holds the minimum, preferred and flexible sizes
/// a LayoutGroup would give its object, and does nothing when no LayoutGroup asks for them, so it draws nothing
/// and changes nothing else. It is mapped for what its own class declares, [RequireComponent(typeof(RectTransform))]
/// (its decompiled copy in this build): adding it to a GameObject made at run time is how such an object comes to
/// have a RectTransform for the layout entries to act on, for a list's content that carries no graphic of its own.
/// Present in this build's UnityEngine.UI (class dump); its behaviour is Unity's documented API.
inline constexpr pm::sdk::EntryDesc LayoutElement{.key = "LayoutElement", .name = "LayoutElement",
                                                  .assembly = "UnityEngine.UI", .ns = "UnityEngine.UI"};

/// Sets its text, TextMeshPro rich text. Inferred: TextMeshPro's documented property setter.
inline constexpr pm::sdk::EntryDesc TMP_Text_set_text{.key = "TMP_Text.set_text", .kind = pm::sdk::Kind::Method,
                                                      .owner = "TMP_Text", .name = "set_text"};

/// Its text as last set, TextMeshPro rich text. Inferred: TextMeshPro's documented property getter.
inline constexpr pm::sdk::EntryDesc TMP_Text_get_text{.key = "TMP_Text.get_text", .kind = pm::sdk::Kind::Method,
                                                      .owner = "TMP_Text", .name = "get_text"};

/// Its font size. Inferred: TextMeshPro's documented property getter.
inline constexpr pm::sdk::EntryDesc TMP_Text_get_fontSize{.key = "TMP_Text.get_fontSize", .kind = pm::sdk::Kind::Method,
                                                          .owner = "TMP_Text", .name = "get_fontSize"};

/// Sets its font size. Inferred: TextMeshPro's documented property setter.
inline constexpr pm::sdk::EntryDesc TMP_Text_set_fontSize{.key = "TMP_Text.set_fontSize", .kind = pm::sdk::Kind::Method,
                                                          .owner = "TMP_Text", .name = "set_fontSize"};

/// The largest size auto-sizing may use, as configured. Inferred: TextMeshPro's documented property getter.
inline constexpr pm::sdk::EntryDesc TMP_Text_get_fontSizeMax{.key = "TMP_Text.get_fontSizeMax",
                                                             .kind = pm::sdk::Kind::Method, .owner = "TMP_Text",
                                                             .name = "get_fontSizeMax"};

/// Sets the largest size auto-sizing may use. Inferred: TextMeshPro's documented property setter.
inline constexpr pm::sdk::EntryDesc TMP_Text_set_fontSizeMax{.key = "TMP_Text.set_fontSizeMax",
                                                             .kind = pm::sdk::Kind::Method, .owner = "TMP_Text",
                                                             .name = "set_fontSizeMax"};

/// Sets the smallest size auto-sizing may use. Inferred: TextMeshPro's documented property setter.
inline constexpr pm::sdk::EntryDesc TMP_Text_set_fontSizeMin{.key = "TMP_Text.set_fontSizeMin",
                                                             .kind = pm::sdk::Kind::Method, .owner = "TMP_Text",
                                                             .name = "set_fontSizeMin"};

/// Sets whether the text shrinks until it fits its rectangle. Inferred: TextMeshPro's documented property
/// setter.
inline constexpr pm::sdk::EntryDesc TMP_Text_set_enableAutoSizing{.key = "TMP_Text.set_enableAutoSizing",
                                                                  .kind = pm::sdk::Kind::Method, .owner = "TMP_Text",
                                                                  .name = "set_enableAutoSizing"};

/// Sets its alignment, a TextAlignmentOptions. Inferred: TextMeshPro's documented property setter.
inline constexpr pm::sdk::EntryDesc TMP_Text_set_alignment{.key = "TMP_Text.set_alignment",
                                                           .kind = pm::sdk::Kind::Method, .owner = "TMP_Text",
                                                           .name = "set_alignment"};

/// Sets whether its lines wrap at its rectangle's edge. Inferred: TextMeshPro's documented property setter.
inline constexpr pm::sdk::EntryDesc TMP_Text_set_enableWordWrapping{.key = "TMP_Text.set_enableWordWrapping",
                                                                    .kind = pm::sdk::Kind::Method,
                                                                    .owner = "TMP_Text",
                                                                    .name = "set_enableWordWrapping"};

/// Its font, a TMP_FontAsset. Inferred: TextMeshPro's documented property getter.
inline constexpr pm::sdk::EntryDesc TMP_Text_get_font{.key = "TMP_Text.get_font", .kind = pm::sdk::Kind::Method,
                                                      .owner = "TMP_Text", .name = "get_font"};

/// Sets its font. Inferred: TextMeshPro's documented property setter.
inline constexpr pm::sdk::EntryDesc TMP_Text_set_font{.key = "TMP_Text.set_font", .kind = pm::sdk::Kind::Method,
                                                      .owner = "TMP_Text", .name = "set_font"};

/// The material its font is drawn with, shared with the texts of that font. Inferred: TextMeshPro's
/// documented property getter.
inline constexpr pm::sdk::EntryDesc TMP_Text_get_fontSharedMaterial{.key = "TMP_Text.get_fontSharedMaterial",
                                                                    .kind = pm::sdk::Kind::Method,
                                                                    .owner = "TMP_Text",
                                                                    .name = "get_fontSharedMaterial",
                                                                    .type = "@Material"};

/// Sets the material its font is drawn with. Inferred: TextMeshPro's documented property setter.
inline constexpr pm::sdk::EntryDesc TMP_Text_set_fontSharedMaterial{.key = "TMP_Text.set_fontSharedMaterial",
                                                                    .kind = pm::sdk::Kind::Method,
                                                                    .owner = "TMP_Text",
                                                                    .name = "set_fontSharedMaterial"};

/// TextMeshPro's base of a font asset (Unity.TextMeshPro, namespace TMPro): what TMP_Text.get_font gives is a
/// TMP_FontAsset, one of these. Inferred: TextMeshPro's documented API.
inline constexpr pm::sdk::EntryDesc TMP_Asset{.key = "TMP_Asset", .name = "TMP_Asset", .assembly = "Unity.TextMeshPro",
                                              .ns = "TMPro"};

/// The font's own material, whose main texture is the font's atlas. A text's shared material is set on its own and
/// can be another font's: on build 27202339 the title of the ghost voice command panel under the local rig keeps the
/// Arabic font's material (Amiri's atlas) under the Caveat font, so copying a text's font and its material together
/// draws Caveat's glyphs from the Arabic atlas. Inferred: TextMeshPro's documented property getter.
inline constexpr pm::sdk::EntryDesc TMP_Asset_get_material{.key = "TMP_Asset.get_material", .kind = pm::sdk::Kind::Method,
                                                           .owner = "TMP_Asset", .name = "get_material",
                                                           .type = "@Material"};

/// How a TextMeshPro text is aligned (Unity.TextMeshPro, namespace TMPro). Inferred: TextMeshPro's
/// documented API.
inline constexpr pm::sdk::EntryDesc TextAlignmentOptions{.key = "TextAlignmentOptions", .name = "TextAlignmentOptions",
                                                         .assembly = "Unity.TextMeshPro", .ns = "TMPro"};

/// Top left. Inferred: TextMeshPro's documented API.
inline constexpr pm::sdk::EntryDesc TextAlignmentOptions_TopLeft{
    .key = "TextAlignmentOptions.TopLeft", .kind = pm::sdk::Kind::EnumValue, .owner = "TextAlignmentOptions",
    .name = "TopLeft"};

/// Top, centred across. Inferred: TextMeshPro's documented API.
inline constexpr pm::sdk::EntryDesc TextAlignmentOptions_Top{.key = "TextAlignmentOptions.Top",
                                                             .kind = pm::sdk::Kind::EnumValue,
                                                             .owner = "TextAlignmentOptions", .name = "Top"};

/// Middle left. Inferred: TextMeshPro's documented API.
inline constexpr pm::sdk::EntryDesc TextAlignmentOptions_Left{.key = "TextAlignmentOptions.Left",
                                                              .kind = pm::sdk::Kind::EnumValue,
                                                              .owner = "TextAlignmentOptions", .name = "Left"};

/// Middle, centred across. Inferred: TextMeshPro's documented API.
inline constexpr pm::sdk::EntryDesc TextAlignmentOptions_Center{.key = "TextAlignmentOptions.Center",
                                                                .kind = pm::sdk::Kind::EnumValue,
                                                                .owner = "TextAlignmentOptions", .name = "Center"};

}  // namespace pm::map

/// @file
/// @brief The game API for Unity's UI (sdk/api/game_api.h).
///
/// Every member is called on Unity's main thread. One that did not resolve in the running game build logs "<key> is
/// not available in this game build" once and returns its type's default (0, null) without touching the game.
namespace phasmo {
/// @addtogroup runtime
/// @{

/// Unity's grid layout. `grid` below is the GridLayoutGroup.
struct GridLayoutGroup {
  /// The type: klass(), is(obj), type_object(). Unresolved: null and false.
  static constexpr pm::api::Type<pm::map::GridLayoutGroup> type{};
  /// get_cellSize(grid). Unresolved: zero.
  static constexpr pm::api::Method<pm::map::GridLayoutGroup_get_cellSize, Vector2(pm::api::Ref<pm::map::GridLayoutGroup>)> get_cellSize{};
  /// set_cellSize(grid, size). Unresolved: does nothing.
  static constexpr pm::api::Method<pm::map::GridLayoutGroup_set_cellSize, void(pm::api::Ref<pm::map::GridLayoutGroup>, Vector2)> set_cellSize{};
  /// get_spacing(grid). Unresolved: zero.
  static constexpr pm::api::Method<pm::map::GridLayoutGroup_get_spacing, Vector2(pm::api::Ref<pm::map::GridLayoutGroup>)> get_spacing{};
  /// get_constraint(grid), a GridConstraint value. Unresolved: 0.
  static constexpr pm::api::Method<pm::map::GridLayoutGroup_get_constraint, int32_t(pm::api::Ref<pm::map::GridLayoutGroup>)> get_constraint{};
  /// set_constraint(grid, value). Unresolved: does nothing.
  static constexpr pm::api::Method<pm::map::GridLayoutGroup_set_constraint, void(pm::api::Ref<pm::map::GridLayoutGroup>, int32_t)> set_constraint{};
  /// get_constraintCount(grid). Unresolved: 0.
  static constexpr pm::api::Method<pm::map::GridLayoutGroup_get_constraintCount, int32_t(pm::api::Ref<pm::map::GridLayoutGroup>)> get_constraintCount{};
  /// set_constraintCount(grid, count). Unresolved: does nothing.
  static constexpr pm::api::Method<pm::map::GridLayoutGroup_set_constraintCount, void(pm::api::Ref<pm::map::GridLayoutGroup>, int32_t)>
      set_constraintCount{};
};

/// How a grid counts its columns.
namespace GridConstraint {
/// A fixed number of columns: FixedColumnCount(). Unresolved: 0.
inline constexpr pm::api::EnumValue<pm::map::GridConstraint_FixedColumnCount> FixedColumnCount{};
}  // namespace GridConstraint

/// Unity's vertical or horizontal layout. `layout` below is the HorizontalOrVerticalLayoutGroup.
struct HorizontalOrVerticalLayoutGroup {
  /// The type: klass(), is(obj), type_object(). Unresolved: null and false.
  static constexpr pm::api::Type<pm::map::HorizontalOrVerticalLayoutGroup> type{};
  /// get_spacing(layout). Unresolved: 0.
  static constexpr pm::api::Method<pm::map::HorizontalOrVerticalLayoutGroup_get_spacing, float(pm::api::Ref<pm::map::HorizontalOrVerticalLayoutGroup>)> get_spacing{};
  /// set_spacing(layout, spacing). Unresolved: does nothing.
  static constexpr pm::api::Method<pm::map::HorizontalOrVerticalLayoutGroup_set_spacing, void(pm::api::Ref<pm::map::HorizontalOrVerticalLayoutGroup>, float)>
      set_spacing{};
};

/// Unity's button. `button` below is the Button.
struct Button {
  /// The type: klass(), is(obj), type_object(). Unresolved: null and false.
  static constexpr pm::api::Type<pm::map::Button> type{};
  /// Press(button): hook it to follow clicks and submits. Unresolved: does nothing.
  static constexpr pm::api::Method<pm::map::Button_Press, void(pm::api::Ref<pm::map::Button>)> Press{};
  /// get_onClick(button): its click event, a UnityEvent. Unresolved: null.
  static constexpr pm::api::Method<pm::map::Button_get_onClick, pm::api::Object(pm::api::Ref<pm::map::Button>)> get_onClick{};
};

/// Unity's base of the UI's components. `component` below is one.
struct UIBehaviour {
  /// IsActive.virtual_call(component). Unresolved: false.
  static constexpr pm::api::Method<pm::map::UIBehaviour_IsActive, bool(pm::api::Ref<pm::map::UIBehaviour>)> IsActive{};
};

/// Unity UI's image.
struct Image {
  /// The type: klass(), is(obj), type_object(). Unresolved: null and false.
  static constexpr pm::api::Type<pm::map::Image> type{};
  /// get_sprite(image): the Sprite, or null. Unresolved: null.
  static constexpr pm::api::Method<pm::map::Image_get_sprite, pm::api::Object(pm::api::Ref<pm::map::Image>)> get_sprite{};
  /// set_sprite(image, sprite). Unresolved: does nothing.
  static constexpr pm::api::Method<pm::map::Image_set_sprite, void(pm::api::Ref<pm::map::Image>, pm::api::Object)> set_sprite{};
};

/// Unity's canvas component.
struct Canvas {
  /// Screen pixels per canvas unit: get_scaleFactor(canvas). Unresolved: 0.
  static constexpr pm::api::Method<pm::map::Canvas_get_scaleFactor, float(pm::api::Ref<pm::map::Canvas>)> get_scaleFactor{};
  /// set_renderMode(canvas, mode): how it is drawn, a RenderMode value. Unresolved: does nothing.
  static constexpr pm::api::Method<pm::map::Canvas_set_renderMode, void(pm::api::Ref<pm::map::Canvas>, int32_t)> set_renderMode{};
  /// set_sortingOrder(canvas, order): a higher order draws on top. Unresolved: does nothing.
  static constexpr pm::api::Method<pm::map::Canvas_set_sortingOrder, void(pm::api::Ref<pm::map::Canvas>, int32_t)> set_sortingOrder{};
  /// The type: type_object() (for AddComponent). Unresolved: null.
  static constexpr pm::api::Type<pm::map::Canvas> type{};
  /// get_worldCamera(canvas): the camera it is seen through, or null. Unresolved: null.
  static constexpr pm::api::Method<pm::map::Canvas_get_worldCamera, pm::api::Ref<pm::map::Camera>(pm::api::Ref<pm::map::Canvas>)> get_worldCamera{};
};

/// Unity's base of the controls. `control` below is one.
struct Selectable {
  /// IsInteractable.virtual_call(control). Unresolved: false.
  static constexpr pm::api::Method<pm::map::Selectable_IsInteractable, bool(pm::api::Ref<pm::map::Selectable>)> IsInteractable{};
  /// get_interactable(control). Optional. Unresolved: false.
  static constexpr pm::api::Method<pm::map::Selectable_get_interactable, bool(pm::api::Ref<pm::map::Selectable>)> get_interactable{};
  /// set_interactable(control, on). Unresolved: does nothing.
  static constexpr pm::api::Method<pm::map::Selectable_set_interactable, void(pm::api::Ref<pm::map::Selectable>, bool)> set_interactable{};
  /// get_targetGraphic(control): the Graphic it tints, or null. Unresolved: null.
  static constexpr pm::api::Method<pm::map::Selectable_get_targetGraphic, pm::api::Ref<pm::map::Graphic>(pm::api::Ref<pm::map::Selectable>)> get_targetGraphic{};
  /// set_targetGraphic(control, graphic). Unresolved: does nothing.
  static constexpr pm::api::Method<pm::map::Selectable_set_targetGraphic, void(pm::api::Ref<pm::map::Selectable>, pm::api::Object)> set_targetGraphic{};

  /// OnPointerEnter(control, eventData): highlighted, as when the pointer enters it; eventData may be
  /// null. Unresolved: does nothing.
  static constexpr pm::api::Method<pm::map::Selectable_OnPointerEnter, void(pm::api::Ref<pm::map::Selectable>, pm::api::Object)> OnPointerEnter{};
  /// OnPointerExit(control, eventData): no longer highlighted; eventData may be null. Unresolved: does
  /// nothing.
  static constexpr pm::api::Method<pm::map::Selectable_OnPointerExit, void(pm::api::Ref<pm::map::Selectable>, pm::api::Object)> OnPointerExit{};
};

/// Unity's UI event system.
struct EventSystem {
  /// get_current(): the event system in use, or null. Unresolved: null.
  static constexpr pm::api::Method<pm::map::EventSystem_get_current, pm::api::Ref<pm::map::EventSystem>()> get_current{};
  /// Its input module, a Behaviour: currentInputModule.get(system), or null. Unresolved: null.
  static constexpr pm::api::Field<pm::map::EventSystem_currentInputModule, pm::api::Object> currentInputModule{};
  /// SetSelectedGameObject(system, go): moves the keyboard and gamepad selection to go; null clears it.
  /// Unresolved: does nothing.
  static constexpr pm::api::Method<pm::map::EventSystem_SetSelectedGameObject, void(pm::api::Ref<pm::map::EventSystem>, pm::api::Ref<pm::map::GameObject>)>
      SetSelectedGameObject{};
  /// get_currentSelectedGameObject(system): the GameObject the selection is on, or null. Unresolved: null.
  static constexpr pm::api::Method<pm::map::EventSystem_get_currentSelectedGameObject,
                                   pm::api::Ref<pm::map::GameObject>(pm::api::Ref<pm::map::EventSystem>)>
      get_currentSelectedGameObject{};
};

/// A group of UI objects. `group` below is the CanvasGroup.
struct CanvasGroup {
  /// The type: klass(), is(obj), type_object() (for GetComponent and AddComponent). Unresolved: null and
  /// false.
  static constexpr pm::api::Type<pm::map::CanvasGroup> type{};
  /// set_blocksRaycasts(group, on). Unresolved: does nothing.
  static constexpr pm::api::Method<pm::map::CanvasGroup_set_blocksRaycasts, void(pm::api::Ref<pm::map::CanvasGroup>, bool)> set_blocksRaycasts{};
};

/// TextMesh Pro's UI text.
struct TextMeshProUGUI {
  /// The type: klass(), is(obj), type_object() (for GetComponent). Unresolved: null and false.
  static constexpr pm::api::Type<pm::map::TextMeshProUGUI> type{};
};

/// Unity's toggle, a Selectable. `toggle` below is the Toggle.
struct Toggle {
  /// The type: type_object() for GetComponent, is(obj). Unresolved: null and false.
  static constexpr pm::api::Type<pm::map::Toggle> type{};
  /// The Graphic shown while on: graphic.get(toggle). Unresolved: null.
  static constexpr pm::api::Field<pm::map::Toggle_graphic, pm::api::Object> graphic{};
  /// Its ToggleGroup, or null: m_Group.get(toggle); a write sets the field alone, registering nothing
  /// with any group. Unresolved: null, writes nothing.
  static constexpr pm::api::Field<pm::map::Toggle_m_Group, pm::api::Object> m_Group{};
  /// Its change event, a ToggleEvent: onValueChanged.get(toggle). Unresolved: null, writes nothing.
  static constexpr pm::api::Field<pm::map::Toggle_onValueChanged, pm::api::Object> onValueChanged{};
  /// get_isOn(toggle). Unresolved: false.
  static constexpr pm::api::Method<pm::map::Toggle_get_isOn, bool(pm::api::Ref<pm::map::Toggle>)> get_isOn{};
  /// SetIsOnWithoutNotify(toggle, on): no listener runs. Unresolved: does nothing.
  static constexpr pm::api::Method<pm::map::Toggle_SetIsOnWithoutNotify, void(pm::api::Ref<pm::map::Toggle>, bool)> SetIsOnWithoutNotify{};
};

/// A toggle's change event.
struct ToggleEvent {
  /// The type: make() for a new one, then ctor. Unresolved: null.
  static constexpr pm::api::Type<pm::map::ToggleEvent> type{};
  /// ctor(event): runs the constructor of an event made with type.make(). Unresolved: does nothing.
  static constexpr pm::api::Method<pm::map::ToggleEvent_ctor, void(pm::api::Ref<pm::map::ToggleEvent>)> ctor{};
};

/// How a Canvas is drawn. Unresolved: 0.
namespace RenderMode {
inline constexpr pm::api::EnumValue<pm::map::RenderMode_ScreenSpaceOverlay> ScreenSpaceOverlay{};  ///< ScreenSpaceOverlay(): the value's number in this game build
inline constexpr pm::api::EnumValue<pm::map::RenderMode_WorldSpace> WorldSpace{};  ///< WorldSpace(): the value's number in this game build
}  // namespace RenderMode

/// Scales a canvas to the screen. `scaler` below is the CanvasScaler.
struct CanvasScaler {
  /// The type: klass(), is(obj), type_object() (for AddComponent). Unresolved: null and false.
  static constexpr pm::api::Type<pm::map::CanvasScaler> type{};
  /// set_uiScaleMode(scaler, mode): how it scales, a ScaleMode value. Unresolved: does nothing.
  static constexpr pm::api::Method<pm::map::CanvasScaler_set_uiScaleMode, void(pm::api::Ref<pm::map::CanvasScaler>, int32_t)> set_uiScaleMode{};
  /// set_referenceResolution(scaler, size): the resolution laid out for. Unresolved: does nothing.
  static constexpr pm::api::Method<pm::map::CanvasScaler_set_referenceResolution, void(pm::api::Ref<pm::map::CanvasScaler>, Vector2)>
      set_referenceResolution{};
  /// set_matchWidthOrHeight(scaler, match): 0 the width decides the scale, 1 the height. Unresolved: does
  /// nothing.
  static constexpr pm::api::Method<pm::map::CanvasScaler_set_matchWidthOrHeight, void(pm::api::Ref<pm::map::CanvasScaler>, float)>
      set_matchWidthOrHeight{};
  /// How it scales. Unresolved: 0.
  static constexpr pm::api::EnumValue<pm::map::CanvasScaler_ScaleWithScreenSize> ScaleWithScreenSize{};
};

/// Lets a canvas catch the pointer.
struct GraphicRaycaster {
  /// The type: type_object() (for AddComponent). Unresolved: null.
  static constexpr pm::api::Type<pm::map::GraphicRaycaster> type{};
};

/// Unity UI's base of everything drawn. `graphic` below is the Graphic.
struct Graphic {
  /// The class: every UI picture and text is one (Image, RawImage, TextMeshProUGUI). Its type_object() finds
  /// whichever an object has. Unresolved: is() is false, type_object() null.
  static constexpr pm::api::Type<pm::map::Graphic> type{};
  /// get_color.virtual_call(graphic): its colour, TextMeshPro's own on a text. Unresolved: all zero.
  static constexpr pm::api::Method<pm::map::Graphic_get_color, Color(pm::api::Ref<pm::map::Graphic>)> get_color{};
  /// set_color.virtual_call(graphic, &colour): sets it, TextMeshPro's own on a text. Unresolved: does
  /// nothing.
  static constexpr pm::api::Method<pm::map::Graphic_set_color, void(pm::api::Ref<pm::map::Graphic>, const Color*)> set_color{};
  /// set_raycastTarget(graphic, on): whether it catches the pointer. Unresolved: does nothing.
  static constexpr pm::api::Method<pm::map::Graphic_set_raycastTarget, void(pm::api::Ref<pm::map::Graphic>, bool)> set_raycastTarget{};
  /// get_canvasRenderer(graphic): what draws it. Unresolved: null.
  static constexpr pm::api::Method<pm::map::Graphic_get_canvasRenderer, pm::api::Ref<pm::map::CanvasRenderer>(pm::api::Ref<pm::map::Graphic>)> get_canvasRenderer{};
};

/// What draws a Graphic. `renderer` below is the CanvasRenderer.
struct CanvasRenderer {
  /// GetColor(renderer). Unresolved: all zero.
  static constexpr pm::api::Method<pm::map::CanvasRenderer_GetColor, Color(pm::api::Ref<pm::map::CanvasRenderer>)> GetColor{};
  /// SetColor(renderer, &colour). Unresolved: does nothing.
  static constexpr pm::api::Method<pm::map::CanvasRenderer_SetColor, void(pm::api::Ref<pm::map::CanvasRenderer>, const Color*)> SetColor{};
};

/// A graphic that shows a Texture. `image` below is the RawImage.
struct RawImage {
  /// The type: type_object() (for AddComponent). Unresolved: null.
  static constexpr pm::api::Type<pm::map::RawImage> type{};
  /// set_texture(image, texture): the texture it shows, or null. Unresolved: does nothing.
  static constexpr pm::api::Method<pm::map::RawImage_set_texture, void(pm::api::Ref<pm::map::RawImage>, pm::api::Object)> set_texture{};
  /// set_uvRect(image, &rect): the part of the texture it shows, in 0..1. Unresolved: does nothing.
  static constexpr pm::api::Method<pm::map::RawImage_set_uvRect, void(pm::api::Ref<pm::map::RawImage>, const Rect*)> set_uvRect{};
};

/// Unity UI's screen-space hit tests, a static class.
struct RectTransformUtility {
  /// RectangleContainsScreenPoint(rect, point, camera): whether the screen point is inside. Unresolved: false.
  static constexpr pm::api::Method<pm::map::RectTransformUtility_RectangleContainsScreenPoint,
                                   bool(pm::api::Ref<pm::map::RectTransform>, Vector2, pm::api::Ref<pm::map::Camera>)>
      RectangleContainsScreenPoint{};
  /// ScreenPointToLocalPointInRectangle(rect, point, camera, &local): the point in the rect's own space.
  /// Unresolved: false.
  static constexpr pm::api::Method<pm::map::RectTransformUtility_ScreenPointToLocalPointInRectangle,
                                   bool(pm::api::Ref<pm::map::RectTransform>, Vector2, pm::api::Ref<pm::map::Camera>, Vector2*)>
      ScreenPointToLocalPointInRectangle{};
};

/// Unity UI's scroll rect. `scroll` below is a ScrollRect component. Build a view as Unity does: a viewport
/// GameObject with a RectMask2D, a content GameObject under it taller than the viewport by the whole list's
/// height, the rows under the content, then `content` and `viewport` set here with `vertical` on. The game's
/// own pointer handling drags and wheel-scrolls it; the keyboard author moves it with
/// set_verticalNormalizedPosition.
struct ScrollRect {
  /// The class: type_object() finds it for AddComponent. Unresolved: null.
  static constexpr pm::api::Type<pm::map::ScrollRect> type{};
  /// The content RectTransform it scrolls: content.get(scroll), content.set(scroll, rect) (through the GC
  /// write barrier). Unresolved: null, writes nothing.
  static constexpr pm::api::Field<pm::map::ScrollRect_content, pm::api::Ref<pm::map::RectTransform>> content{};
  /// The viewport RectTransform it scrolls inside: viewport.get(scroll), viewport.set(scroll, rect).
  /// Unresolved: null, writes nothing.
  static constexpr pm::api::Field<pm::map::ScrollRect_viewport, pm::api::Ref<pm::map::RectTransform>> viewport{};
  /// Whether it scrolls side to side: horizontal.get(scroll), .set(scroll, on). Unresolved: false, writes
  /// nothing.
  static constexpr pm::api::Field<pm::map::ScrollRect_horizontal, bool> horizontal{};
  /// Whether it scrolls up and down: vertical.get(scroll), .set(scroll, on). Unresolved: false, writes
  /// nothing.
  static constexpr pm::api::Field<pm::map::ScrollRect_vertical, bool> vertical{};
  /// How it keeps the content inside the viewport, a ScrollRect.MovementType number (0 runs free, 1 stretches
  /// and springs back, 2 stops at the edge): movementType.get(scroll), .set(scroll, value). A ScrollRect made
  /// at run time holds 0 until it is set. Unresolved: 0, writes nothing.
  static constexpr pm::api::Field<pm::map::ScrollRect_movementType, int32_t> movementType{};
  /// get_verticalNormalizedPosition(scroll): how far down the content sits, 0 at the bottom and 1 at the top
  /// of what it can scroll. Unresolved: 0.
  static constexpr pm::api::Method<pm::map::ScrollRect_get_verticalNormalizedPosition, float(pm::api::Ref<pm::map::ScrollRect>)>
      get_verticalNormalizedPosition{};
  /// set_verticalNormalizedPosition(scroll, value): moves the content there, 1 at the top and 0 at the
  /// bottom; a value outside 0..1 is clamped by the game. Unresolved: does nothing.
  static constexpr pm::api::Method<pm::map::ScrollRect_set_verticalNormalizedPosition, void(pm::api::Ref<pm::map::ScrollRect>, float)>
      set_verticalNormalizedPosition{};
  /// StopMovement(scroll): drops the content's inertia, so a view released mid-drag stops where it is.
  /// Unresolved: does nothing.
  static constexpr pm::api::Method<pm::map::ScrollRect_StopMovement, void(pm::api::Ref<pm::map::ScrollRect>)> StopMovement{};
};

/// Unity UI's rectangular clip. `object` below is the GameObject or any component of the one to clip.
struct RectMask2D {
  /// The class: type_object() finds it for AddComponent. Unresolved: null.
  static constexpr pm::api::Type<pm::map::RectMask2D> type{};
};

/// Unity UI's layout marker. Its sizes are only ever read by a LayoutGroup, so on its own it neither draws nor
/// behaves; what it is for here is that its class requires a RectTransform.
struct LayoutElement {
  /// The class: type_object() finds it for AddComponent. Unresolved: null.
  static constexpr pm::api::Type<pm::map::LayoutElement> type{};
};

/// The ways a scroll rect keeps its content inside the viewport. Unresolved values are 0, which is
/// Unrestricted: check use::resolved() first.
namespace ScrollMovementType {
/// Clamped(): the content stops at the viewport edge. Unresolved: 0.
inline constexpr pm::api::EnumValue<pm::map::ScrollMovementType_Clamped> Clamped{};
}  // namespace ScrollMovementType

/// TextMeshPro's base text. `text` below is the TMP_Text (a TextMeshProUGUI).
struct TMP_Text {
  /// set_text(text, string): its text. Unresolved: does nothing.
  static constexpr pm::api::Method<pm::map::TMP_Text_set_text, void(pm::api::Ref<pm::map::TMP_Text>, pm::api::Object)> set_text{};
  /// get_text(text): its text, a managed string. Unresolved: null.
  static constexpr pm::api::Method<pm::map::TMP_Text_get_text, pm::api::Object(pm::api::Ref<pm::map::TMP_Text>)> get_text{};
  /// get_fontSize(text). Unresolved: 0.
  static constexpr pm::api::Method<pm::map::TMP_Text_get_fontSize, float(pm::api::Ref<pm::map::TMP_Text>)> get_fontSize{};
  /// set_fontSize(text, size). Unresolved: does nothing.
  static constexpr pm::api::Method<pm::map::TMP_Text_set_fontSize, void(pm::api::Ref<pm::map::TMP_Text>, float)> set_fontSize{};
  /// get_fontSizeMax(text): auto-sizing's largest size as configured. Unresolved: 0.
  static constexpr pm::api::Method<pm::map::TMP_Text_get_fontSizeMax, float(pm::api::Ref<pm::map::TMP_Text>)> get_fontSizeMax{};
  /// set_fontSizeMax(text, size). Unresolved: does nothing.
  static constexpr pm::api::Method<pm::map::TMP_Text_set_fontSizeMax, void(pm::api::Ref<pm::map::TMP_Text>, float)> set_fontSizeMax{};
  /// set_fontSizeMin(text, size). Unresolved: does nothing.
  static constexpr pm::api::Method<pm::map::TMP_Text_set_fontSizeMin, void(pm::api::Ref<pm::map::TMP_Text>, float)> set_fontSizeMin{};
  /// set_enableAutoSizing(text, on). Unresolved: does nothing.
  static constexpr pm::api::Method<pm::map::TMP_Text_set_enableAutoSizing, void(pm::api::Ref<pm::map::TMP_Text>, bool)> set_enableAutoSizing{};
  /// set_alignment(text, options): a TextAlignmentOptions value. Unresolved: does nothing.
  static constexpr pm::api::Method<pm::map::TMP_Text_set_alignment, void(pm::api::Ref<pm::map::TMP_Text>, int32_t)> set_alignment{};
  /// set_enableWordWrapping(text, on). Unresolved: does nothing.
  static constexpr pm::api::Method<pm::map::TMP_Text_set_enableWordWrapping, void(pm::api::Ref<pm::map::TMP_Text>, bool)>
      set_enableWordWrapping{};
  /// get_font(text): its TMP_FontAsset. Unresolved: null.
  static constexpr pm::api::Method<pm::map::TMP_Text_get_font, pm::api::Object(pm::api::Ref<pm::map::TMP_Text>)> get_font{};
  /// set_font(text, font). Unresolved: does nothing.
  static constexpr pm::api::Method<pm::map::TMP_Text_set_font, void(pm::api::Ref<pm::map::TMP_Text>, pm::api::Object)> set_font{};
  /// get_fontSharedMaterial(text): the material it draws with, which can be another font's (TMP_Asset::get_material
  /// gives a font's own). Unresolved: null.
  static constexpr pm::api::Method<pm::map::TMP_Text_get_fontSharedMaterial, pm::api::Ref<pm::map::Material>(pm::api::Ref<pm::map::TMP_Text>)> get_fontSharedMaterial{};
  /// set_fontSharedMaterial(text, material). Unresolved: does nothing.
  static constexpr pm::api::Method<pm::map::TMP_Text_set_fontSharedMaterial, void(pm::api::Ref<pm::map::TMP_Text>, pm::api::Object)>
      set_fontSharedMaterial{};
};

/// TextMeshPro's font asset. `font` below is one, as TMP_Text::get_font gives it.
struct TMP_Asset {
  /// get_material(font): the font's own material, drawn from its atlas. Give a text this with the font, not another
  /// text's shared material, which can be another font's. Unresolved: null.
  static constexpr pm::api::Method<pm::map::TMP_Asset_get_material, pm::api::Ref<pm::map::Material>(pm::api::Object)> get_material{};
};

/// How a TextMeshPro text is aligned. Unresolved: 0.
namespace TextAlignmentOptions {
inline constexpr pm::api::EnumValue<pm::map::TextAlignmentOptions_TopLeft> TopLeft{};  ///< TopLeft(): the value's number in this game build
inline constexpr pm::api::EnumValue<pm::map::TextAlignmentOptions_Top> Top{};  ///< Top(): the value's number in this game build
inline constexpr pm::api::EnumValue<pm::map::TextAlignmentOptions_Left> Left{};  ///< Left(): the value's number in this game build
inline constexpr pm::api::EnumValue<pm::map::TextAlignmentOptions_Center> Center{};  ///< Center(): the value's number in this game build
}  // namespace TextAlignmentOptions

/// @}
}  // namespace phasmo
