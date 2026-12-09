#include "models.h"

#include <algorithm>
#include <cmath>

#include "Animator.h"
#include "Camera.h"
#include "Input.h"
#include "LevelRoom.h"
#include "Photon.h"
#include "Player.h"
#include "Scene.h"
#include "UnityAssets.h"
#include "UnityAudio.h"
#include "UnityCloth.h"
#include "UnityObject.h"
#include "UnityWorld.h"
#include "log.h"
#include "runtime.h"

namespace pm::api {
namespace {

// The Resources path of the prefab the game spawns every investigator from (LocalPCPlayer.CreateNetworkedPlayer loads
// it with Resources.Load; sdk/systems/scene.md, "The investigator's body").
constexpr const char* kPlayerPrefab = "PCPlayer";
constexpr int kMaxDepth = 64;

bool fail(std::string* why, const char* reason) {
  if (why) *why = reason;
  return false;
}

void* game_object_of(void* component) { return component ? phasmo::Component::get_gameObject(component) : nullptr; }

void each_transform(void* transform, int depth, std::vector<void*>& out) {
  if (!transform || depth > kMaxDepth) return;
  out.push_back(transform);
  const int n = phasmo::Transform::get_childCount(transform);
  for (int i = 0; i < n; ++i) each_transform(phasmo::Transform::GetChild(transform, i), depth + 1, out);
}

size_t count_of(const std::vector<void*>& transforms, void* type) {
  size_t n = 0;
  for (void* t : transforms) n += RefArray{phasmo::GameObject::GetComponents(game_object_of(t), type)}.size();
  return n;
}

// Takes every script, sound source and listener, camera, light, collider and rigidbody off, in that order (a script
// may need any of the others, a collider a rigidbody), twice, since a component another requires only comes off once
// that one is gone. True when none of those kinds is left.
bool strip(void* root) {
  std::vector<void*> transforms;
  each_transform(phasmo::GameObject::get_transform(root), 0, transforms);
  void* const kinds[] = {phasmo::MonoBehaviour::type.type_object(), phasmo::AudioSource::type.type_object(),
                         phasmo::AudioListener::type.type_object(), phasmo::Camera::type.type_object(),
                         phasmo::Light::type.type_object(),         phasmo::Collider::type.type_object(),
                         phasmo::Rigidbody::type.type_object()};
  for (void* kind : kinds)
    if (!kind) return false;
  for (int pass = 0; pass < 2; ++pass)
    for (void* kind : kinds)
      for (void* t : transforms) {
        const RefArray parts{phasmo::GameObject::GetComponents(game_object_of(t), kind).raw()};
        for (size_t i = 0; i < parts.size(); ++i)
          if (const Object part = Object::unchecked(parts[i])) phasmo::Object::DestroyImmediate(part, false);
      }
  for (void* kind : kinds)
    if (count_of(transforms, kind)) return false;
  return true;
}

// Removes the root's children that neither hold the skeleton nor draw anything: the prefab's rigs, aiming targets
// and sockets, which mean nothing without their scripts.
void prune(void* root, void* animator) {
  const auto hips = phasmo::Animator::GetBoneTransform(animator, phasmo::HumanBodyBones::Hips());
  if (!hips) return;
  void* const drawn = phasmo::Renderer::type.type_object();  // a System.Type: raw by design
  const auto top = phasmo::GameObject::get_transform(root);
  std::vector<Ref<pm::map::Transform>> unused;
  const int n = phasmo::Transform::get_childCount(top);
  for (int i = 0; i < n; ++i) {
    const auto child = phasmo::Transform::GetChild(top, i);
    if (!phasmo::Transform::IsChildOf(hips, child) && !phasmo::Component::GetComponentInChildren(child, drawn, true))
      unused.push_back(child);
  }
  for (const auto& child : unused) phasmo::Object::DestroyImmediate(game_object_of(child.raw()), false);
}

void* new_game_object(const char* name) {
  const auto go = phasmo::GameObject::type.make();
  if (!go) return nullptr;
  phasmo::GameObject::ctor(go, make_string(name));
  return go;
}

// A managed array of `count` elements of `type`, filled from `values`, or null when the type did not resolve or the
// runtime lays its elements out at another size than T.
template <class T, class TypeWrapper>
void* filled_array(const TypeWrapper& type, std::span<const T> values) {
  const auto raw = type.make_array(values.size());
  if (!raw || ValueArray{raw.raw()}.stride() != sizeof(T)) return nullptr;
  const Array<T> out{raw.raw()};
  for (size_t i = 0; i < values.size(); ++i) out[i] = values[i];
  return raw;
}

}  // namespace

Object copy_investigator_body(const char* name, std::string* why) {
  const auto prefab = phasmo::Resources::Load(make_string(kPlayerPrefab), phasmo::GameObject::type.type_object());
  if (!prefab || !phasmo::GameObject::type.is(prefab)) return fail(why, "the PCPlayer prefab did not load"), nullptr;
  const auto cosmetics = phasmo::Component::GetComponentInChildren(phasmo::GameObject::get_transform(prefab),
                                                                   phasmo::PlayerCosmetics::type.type_object(), true);
  const Object body =
      Object::unchecked(game_object_of(cosmetics ? phasmo::PlayerCosmetics::playerAnimator.get(cosmetics).raw() : nullptr));
  if (!body) return fail(why, "the prefab has no body (PlayerCosmetics.playerAnimator)"), nullptr;
  // Copied under an inactive holder, so nothing of it wakes before it is stripped.
  const Object holder = Object::unchecked(new_game_object(name));
  if (!holder) return fail(why, "no GameObject could be made"), nullptr;
  phasmo::GameObject::SetActive(holder, false);
  const auto copy = phasmo::Object::Instantiate(body, phasmo::GameObject::get_transform(holder), false);
  if (!copy || !strip(copy.raw())) {
    phasmo::Object::Destroy(holder, 0.0f);
    return fail(why, copy ? "a component would not come off the copy" : "the body could not be copied"), nullptr;
  }
  phasmo::Object::set_name(copy, make_string(name));
  const auto transform = phasmo::GameObject::get_transform(copy);
  if (const auto animator = phasmo::Component::GetComponent(transform, phasmo::Animator::type.type_object())) {
    prune(copy.raw(), animator.raw());
    // The game's controller carries state machine behaviours on the asset, which the strip cannot reach: take it off
    // while the copy is still inactive, so none of them is made for the copy.
    phasmo::Animator::set_runtimeAnimatorController(animator, nullptr);
  }
  // Unparented, the copy is active: from here on it wakes.
  phasmo::Transform::SetParent(transform, nullptr, false);
  phasmo::Vector3 origin{};
  phasmo::Transform::set_position(transform, &origin);
  phasmo::GameObject::SetActive(copy, true);
  phasmo::Object::Destroy(holder, 0.0f);
  return copy;
}

bool use_controller(void* animator, void* controller) {
  if (!alive(animator) || !alive(controller)) return false;
  phasmo::Animator::set_runtimeAnimatorController(animator, controller);
  phasmo::Animator::set_applyRootMotion(animator, false);
  phasmo::Animator::set_cullingMode(animator, phasmo::AnimatorCullingMode::AlwaysAnimate());
  return true;
}

bool play_state(void* animator, const char* state) {
  if (!alive(animator) || !state || !phasmo::Animator::get_isInitialized(animator)) return false;
  const int32_t hash = phasmo::Animator::StringToHash(make_string(state));
  if (!phasmo::Animator::HasState(animator, 0, hash)) return false;
  phasmo::Animator::Play(animator, hash, 0, 0.0f);
  return true;
}

bool fade_to_state(void* animator, const char* state, float blend) {
  if (!alive(animator) || !state || !phasmo::Animator::get_isInitialized(animator)) return false;
  const int32_t hash = phasmo::Animator::StringToHash(make_string(state));
  if (!phasmo::Animator::HasState(animator, 0, hash)) return false;
  phasmo::Animator::CrossFade(animator, hash, std::clamp(blend, 0.0f, 1.0f), 0, 0.0f, 0.0f);
  return true;
}

int hide_renderers(void* gameObject, std::span<const char* const> keep) {
  if (!alive(gameObject)) return 0;
  std::vector<void*> transforms;
  each_transform(phasmo::GameObject::get_transform(gameObject), 0, transforms);
  int hidden = 0;
  for (void* t : transforms) {
    const Object go = Object::unchecked(game_object_of(t));
    if (!keep.empty()) {
      const std::string name = to_utf8(phasmo::Object::get_name(go).raw());
      if (std::any_of(keep.begin(), keep.end(), [&](const char* k) { return k && name == k; })) continue;
    }
    const RefArray renderers{phasmo::GameObject::GetComponents(go, phasmo::Renderer::type.type_object()).raw()};
    for (size_t i = 0; i < renderers.size(); ++i)
      if (const Object r = Object::unchecked(renderers[i])) {
        phasmo::Renderer::set_enabled(r, false);
        ++hidden;
      }
  }
  return hidden;
}

bool pose_now(void* animator) {
  if (!alive(animator) || !phasmo::Animator::get_isInitialized(animator)) return false;
  phasmo::Animator::Update(animator, 0.0f);
  return true;
}

bool controller_has_states(void* controller, std::span<const char* const> states, std::string* missing) {
  if (!alive(controller)) return fail(missing, "no controller");
  // These engine calls have not run in the game yet: each is logged before it runs, so a crash names its call.
  PM_LOG("controller check: making its Animator");
  const Object probe = Object::unchecked(new_game_object("Controller check"));
  const auto animator = probe ? phasmo::GameObject::AddComponent(probe, phasmo::Animator::type.type_object()) : nullptr;
  bool ok = animator != nullptr;
  if (!ok) fail(missing, "no Animator could be made to check it");
  if (ok) {
    PM_LOG("controller check: calling Animator.set_runtimeAnimatorController");
    phasmo::Animator::set_runtimeAnimatorController(animator, controller);
    PM_LOG("controller check: calling Animator.get_isInitialized");
    if (!phasmo::Animator::get_isInitialized(animator)) {
      PM_LOG("controller check: calling Animator.Rebind");
      phasmo::Animator::Rebind(animator, true);
      PM_LOG("controller check: calling Animator.get_isInitialized again");
    }
    ok = phasmo::Animator::get_isInitialized(animator);
    if (!ok) fail(missing, "the Animator holding it did not initialise");
  }
  if (ok) PM_LOG("controller check: calling Animator.HasState for %zu states", states.size());
  for (size_t i = 0; ok && i < states.size(); ++i)
    if (!states[i] || !phasmo::Animator::HasState(animator, 0, phasmo::Animator::StringToHash(make_string(states[i])))) {
      ok = false;
      if (missing) *missing = states[i] ? states[i] : "(null)";
    }
  if (probe) phasmo::Object::DestroyImmediate(probe, false);
  PM_LOG("controller check: done, %s", ok ? "every state is there" : "refused");
  return ok;
}

bool cloth_available(std::string* why) {
  struct Need {
    bool resolved;
    const char* key;
  };
  const Need needs[] = {
      {phasmo::Cloth::available(), map::Cloth.key},
      {phasmo::Cloth::set_capsuleColliders.available(), map::Cloth_set_capsuleColliders.key},
      {phasmo::Cloth::set_coefficients.available(), map::Cloth_set_coefficients.key},
      {phasmo::Cloth::set_useGravity.available(), map::Cloth_set_useGravity.key},
      {phasmo::Cloth::set_bendingStiffness.available(), map::Cloth_set_bendingStiffness.key},
      {phasmo::Cloth::set_stretchingStiffness.available(), map::Cloth_set_stretchingStiffness.key},
      {phasmo::Cloth::set_damping.available(), map::Cloth_set_damping.key},
      {phasmo::Layers::IgnoreRaycast.available(), map::Layer_IgnoreRaycast.key}};
  for (const Need& n : needs)
    if (!n.resolved) {
      if (why) *why = std::string(n.key) + " is not available in this game build";
      return false;
    }
  return true;
}

bool material_available(std::string* why) {
  if (!phasmo::LitShader::BaseColor.available())
    return fail(why, "ShaderProperty.Lit.BaseColor is not available in this game build");
  if (!phasmo::LitShader::Cull.available())
    return fail(why, "ShaderProperty.Lit.Cull is not available in this game build");
  return true;
}

Object two_sided_material(void* like, phasmo::Color colour, std::string* why) {
  if (!alive(like)) return fail(why, "no material to take the shader from"), nullptr;
  if (!material_available(why)) return nullptr;
  const auto shader = phasmo::Material::get_shader(like);
  const auto material = shader ? phasmo::Material::type.make() : nullptr;
  if (!material) return fail(why, "no material could be made"), nullptr;
  phasmo::Material::ctor_Shader(material, shader);
  if (!phasmo::Material::HasProperty(material, phasmo::LitShader::BaseColor.id()) ||
      !phasmo::Material::HasProperty(material, phasmo::LitShader::Cull.id())) {
    phasmo::Object::Destroy(material, 0.0f);
    return fail(why, "the shader is not the Lit shader"), nullptr;
  }
  phasmo::Color c = colour;
  phasmo::Material::SetColorImpl(material, phasmo::LitShader::BaseColor.id(), &c);
  phasmo::Material::SetFloatImpl(material, phasmo::LitShader::Cull.id(), static_cast<float>(phasmo::CullMode::Off()));
  return material;
}

bool set_smoothness(void* material, float smoothness) {
  if (!alive(material) || !phasmo::LitShader::Smoothness.available()) return false;
  const int32_t id = phasmo::LitShader::Smoothness.id();
  if (!phasmo::Material::HasProperty(material, id)) return false;
  phasmo::Material::SetFloatImpl(material, id, std::clamp(smoothness, 0.0f, 1.0f));
  return true;
}

Ref<pm::map::Material> lit_material_of(void* gameObject) {
  if (!alive(gameObject)) return nullptr;
  // The shader the map's Lit properties belong to, by its name there: the game draws much of its bodies with shaders of
  // its own, so the first renderer's material is no guide.
  const std::string lit = map::ShaderProperty_Lit_BaseColor.component;
  void* const drawn = phasmo::Renderer::type.type_object();  // a System.Type: raw by design
  if (!drawn) return nullptr;
  std::vector<void*> transforms;
  each_transform(phasmo::GameObject::get_transform(gameObject).raw(), 0, transforms);
  for (void* t : transforms) {
    const RefArray renderers{phasmo::GameObject::GetComponents(game_object_of(t), drawn).raw()};
    for (size_t i = 0; i < renderers.size(); ++i) {
      const RefArray materials{renderers[i] ? phasmo::Renderer::get_sharedMaterials(renderers[i]).raw() : nullptr};
      for (size_t j = 0; j < materials.size(); ++j) {
        const auto shader = materials[j] ? phasmo::Material::get_shader(materials[j]) : nullptr;
        if (shader && to_utf8(phasmo::Object::get_name(shader).raw()) == lit)
          return Ref<pm::map::Material>::unchecked(materials[j]);
      }
    }
  }
  return nullptr;
}

bool add_cloth(void* gameObject, const ClothMesh& mesh, void* material, const ClothSettings& settings,
               std::span<const ClothSphere> spheres, ClothParts& out, std::string* why) {
  out = ClothParts{};
  if (!alive(gameObject) || !alive(material)) return fail(why, "no GameObject or no material");
  if (!cloth_available(why)) return false;
  for (const ClothSphere& s : spheres)
    if (!alive(s.bone.raw())) return fail(why, "a sphere has no bone");
  const size_t n = mesh.vertices.size();
  if (!n || mesh.normals.size() != n || mesh.uv.size() != n || mesh.coefficients.size() != n ||
      mesh.triangles.empty() || mesh.triangles.size() % 3)
    return fail(why, "the mesh's parts disagree in length");
  for (const int32_t index : mesh.triangles)
    if (index < 0 || static_cast<size_t>(index) >= n) return fail(why, "a triangle indexes past the vertices");

  const auto anchor = phasmo::GameObject::get_transform(gameObject);
  // The bones that carry the mesh: the GameObject itself alone, whose bind pose is the identity, or the given ones,
  // each with its bind pose where it stands now (bind_pose).
  const bool skinned = !mesh.bones.empty();
  if (skinned) {
    if (mesh.weights.size() != n) return fail(why, "the weights are not one per vertex");
    for (const auto& b : mesh.bones)
      if (!alive(b.raw())) return fail(why, "a bone is gone");
    const int32_t count = static_cast<int32_t>(mesh.bones.size());
    for (const ClothWeight& w : mesh.weights)
      for (const int32_t b : w.bone)
        if (b < 0 || b >= count) return fail(why, "a weight names no bone");
  }
  std::vector<phasmo::BoneWeight> weights;
  weights.reserve(n);
  for (size_t v = 0; v < n; ++v) {
    const ClothWeight w = skinned ? mesh.weights[v] : ClothWeight{};
    weights.push_back(phasmo::BoneWeight{w.weight[0], w.weight[1], w.weight[2], w.weight[3], w.bone[0], w.bone[1],
                                         w.bone[2], w.bone[3]});
  }
  const auto matrix_of = [](void* t) {
    return trs_matrix(phasmo::Transform::get_position(t), phasmo::Transform::get_rotation(t),
                      phasmo::Transform::get_lossyScale(t));
  };
  std::vector<phasmo::Matrix4x4> poses;
  if (skinned) {
    const phasmo::Matrix4x4 own = matrix_of(anchor.raw());
    for (const auto& b : mesh.bones) poses.push_back(bind_pose(matrix_of(b.raw()), own));
  } else {
    phasmo::Matrix4x4 identity{};
    identity.m[0] = identity.m[5] = identity.m[10] = identity.m[15] = 1;
    poses.push_back(identity);
  }
  const Object vertices = Object::unchecked(filled_array(phasmo::Vector3::type, mesh.vertices));
  const Object normals = Object::unchecked(filled_array(phasmo::Vector3::type, mesh.normals));
  const Object uv = Object::unchecked(filled_array(pm::api::Type<pm::map::Vector2>{}, mesh.uv));
  const Object indices = Object::unchecked(filled_array(pm::api::Type<pm::map::Int32>{}, mesh.triangles));
  const Object boneWeights =
      Object::unchecked(filled_array(phasmo::BoneWeight::type, std::span<const phasmo::BoneWeight>(weights)));
  const Object bindposes = Object::unchecked(filled_array(phasmo::Matrix4x4::type, std::span<const phasmo::Matrix4x4>(poses)));
  const Object coefficients = Object::unchecked(filled_array(pm::api::Type<pm::map::Vector2>{}, mesh.coefficients));
  const auto bones = phasmo::Transform::type.make_array(skinned ? mesh.bones.size() : 1);
  const auto materials = phasmo::Material::type.make_array(1);
  if (!vertices || !normals || !uv || !indices || !boneWeights || !bindposes || !coefficients || !bones || !materials)
    return fail(why, "an array type did not resolve or has another layout");
  if (skinned)
    for (size_t i = 0; i < mesh.bones.size(); ++i) RefArray{bones.raw()}.set(i, mesh.bones[i].raw());
  else
    RefArray{bones.raw()}.set(0, anchor.raw());
  RefArray{materials.raw()}.set(0, material);

  const auto built = phasmo::Mesh::type.make();
  if (!built) return fail(why, "no Mesh could be made");
  phasmo::Mesh::ctor(built);
  out.mesh = built;
  phasmo::Mesh::set_vertices(built, vertices);
  phasmo::Mesh::set_normals(built, normals);
  phasmo::Mesh::set_uv(built, uv);
  phasmo::Mesh::set_boneWeights(built, boneWeights);
  phasmo::Mesh::set_bindposes(built, bindposes);
  phasmo::Mesh::set_triangles(built, indices);

  const auto renderer = phasmo::GameObject::AddComponent(gameObject, phasmo::SkinnedMeshRenderer::type.type_object());
  Object cloth = nullptr;
  // On a failure from here, nothing made stays: no sphere is dropped and nothing runs in part.
  const auto undo = [&](const char* reason) {
    if (cloth) phasmo::Object::Destroy(cloth, 0.0f);
    if (renderer) phasmo::Object::Destroy(renderer, 0.0f);
    destroy_cloth(out);
    return fail(why, reason);
  };
  if (!renderer) return undo("no SkinnedMeshRenderer could be added");
  phasmo::SkinnedMeshRenderer::set_bones(renderer, bones);
  // One raw-bridge call takes every handle argument raw, so both go raw where the other is Object.
  phasmo::SkinnedMeshRenderer::set_rootBone(renderer.raw(), anchor.raw());
  phasmo::SkinnedMeshRenderer::set_sharedMesh(renderer.raw(), built.raw());
  phasmo::SkinnedMeshRenderer::set_updateWhenOffscreen(renderer, true);
  phasmo::Renderer::set_sharedMaterials(renderer, materials);

  cloth = phasmo::GameObject::AddComponent(gameObject, phasmo::Cloth::type.type_object());
  if (!cloth) return undo("no Cloth could be added");
  out.cloth = cloth.raw();
  phasmo::Cloth::set_useGravity(cloth, settings.useGravity);
  phasmo::Cloth::set_bendingStiffness(cloth, settings.bendingStiffness);
  phasmo::Cloth::set_stretchingStiffness(cloth, settings.stretchingStiffness);
  phasmo::Cloth::set_damping(cloth, settings.damping);
  if (settings.worldVelocityScale)
    phasmo::Cloth::set_worldVelocityScale(cloth, std::clamp(*settings.worldVelocityScale, 0.0f, 1.0f));
  if (settings.worldAccelerationScale)
    phasmo::Cloth::set_worldAccelerationScale(cloth, std::clamp(*settings.worldAccelerationScale, 0.0f, 1.0f));
  if (settings.virtualParticles) phasmo::Cloth::set_useVirtualParticles(cloth, *settings.virtualParticles ? 1.0f : 0.0f);
  phasmo::Cloth::set_coefficients(cloth, coefficients);

  std::vector<Object> capsules;
  for (const ClothSphere& s : spheres) {
    const Object go = Object::unchecked(new_game_object("Cloth collider"));
    if (go) out.colliders.emplace_back(go.raw());
    const auto capsule = go ? phasmo::GameObject::AddComponent(go, phasmo::CapsuleCollider::type.type_object()) : nullptr;
    if (!capsule) return undo("a sphere collider could not be made");
    phasmo::GameObject::set_layer(go, phasmo::Layers::IgnoreRaycast.index());
    const auto t = phasmo::GameObject::get_transform(go);
    phasmo::Transform::SetParent(t, s.bone, false);
    const phasmo::Vector3 at = phasmo::Transform::get_position(s.bone);
    phasmo::Vector3 there{at.x + s.offset.x, at.y + s.offset.y, at.z + s.offset.z};
    phasmo::Transform::set_position(t, &there);
    phasmo::CapsuleCollider::set_radius(capsule, s.radius);
    if (s.length > 0.0f) {
      // The capsule runs along whichever of the bone's own axes points furthest along the direction it was given, so it
      // turns with the limb it covers. A CapsuleCollider is never shorter than its own diameter: that is its sphere.
      const phasmo::Matrix4x4 bone = matrix_of(s.bone.raw());
      const float dl =
          std::sqrt(s.direction.x * s.direction.x + s.direction.y * s.direction.y + s.direction.z * s.direction.z);
      int axis = 1;
      float best = -1.0f;
      for (int a = 0; a < 3; ++a) {
        const float lx = bone.m[a * 4], ly = bone.m[a * 4 + 1], lz = bone.m[a * 4 + 2];
        const float ll = std::sqrt(lx * lx + ly * ly + lz * lz);
        const float along = dl > 0.0f && ll > 0.0f
                                ? std::fabs(lx * s.direction.x + ly * s.direction.y + lz * s.direction.z) / (ll * dl)
                                : 0.0f;
        if (along > best) best = along, axis = a;
      }
      const phasmo::Vector3 middle{};
      phasmo::CapsuleCollider::set_direction(capsule, axis);
      phasmo::CapsuleCollider::set_center(capsule, &middle);
      phasmo::CapsuleCollider::set_height(capsule, std::max(s.length, 2.0f * s.radius));
    } else {
      phasmo::CapsuleCollider::set_height(capsule, 0.0f);  // shorter than its diameter: a sphere
    }
    capsules.push_back(capsule);
  }
  const auto list = phasmo::CapsuleCollider::type.make_array(capsules.size());
  if (!list) return undo("no CapsuleCollider[] could be made");
  for (size_t i = 0; i < capsules.size(); ++i) RefArray{list.raw()}.set(i, capsules[i].raw());
  phasmo::Cloth::set_capsuleColliders(cloth, list);

  // Self-collision, for the points the mesh names. An extra: a build without its entries runs the cloth without it.
  if (settings.selfCollisionDistance > 0.0f && !mesh.selfCollision.empty()) {
    for (const uint32_t v : mesh.selfCollision)
      if (v >= n) return undo("a self-collision point indexes past the vertices");
    using Distance = std::remove_cvref_t<decltype(phasmo::Cloth::set_selfCollisionDistance)>;
    using Stiffness = std::remove_cvref_t<decltype(phasmo::Cloth::set_selfCollisionStiffness)>;
    using Indices = std::remove_cvref_t<decltype(phasmo::Cloth::SetSelfAndInterCollisionIndices)>;
    using Ctor = std::remove_cvref_t<decltype(phasmo::ListUInt32::ctor)>;
    using Add = std::remove_cvref_t<decltype(phasmo::ListUInt32::Add)>;
    const Object points = Object::unchecked(Distance::use::resolved() && Stiffness::use::resolved() &&
                                                   Indices::use::resolved() && Ctor::use::resolved() &&
                                                   Add::use::resolved()
                                               ? phasmo::ListUInt32::ctor.new_object()
                                               : nullptr);
    if (points) {
      phasmo::ListUInt32::ctor(points, static_cast<int32_t>(mesh.selfCollision.size()));
      for (const uint32_t v : mesh.selfCollision) phasmo::ListUInt32::Add(points, v);
      phasmo::Cloth::SetSelfAndInterCollisionIndices(cloth, points);
      phasmo::Cloth::set_selfCollisionDistance(cloth, settings.selfCollisionDistance);
      phasmo::Cloth::set_selfCollisionStiffness(cloth, std::clamp(settings.selfCollisionStiffness, 0.0f, 1.0f));
    } else {
      static bool logged = false;
      if (!logged) PM_LOG("add_cloth: this game build has no cloth self-collision; the cloth runs without it");
      logged = true;
    }
  }
  return true;
}

void destroy_cloth(ClothParts& parts) {
  for (Held& go : parts.colliders)
    if (alive(go)) phasmo::Object::Destroy(go, 0.0f);
  if (alive(parts.mesh.get().raw())) phasmo::Object::Destroy(parts.mesh, 0.0f);
  parts = ClothParts{};
}

}  // namespace pm::api
