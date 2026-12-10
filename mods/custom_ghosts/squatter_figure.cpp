#include "squatter_figure.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <numbers>

#include "Animator.h"
#include "FinalIK.h"
#include "Input.h"
#include "Scene.h"
#include "UnityCloth.h"
#include "UnityObject.h"
#include "UnityRendering.h"
#include "UnityWorld.h"
#include "bundles.h"
#include "held.h"
#include "inertia.h"
#include "log.h"
#include "models.h"
#include "quat.h"
#include "runtime.h"
#include "sheet_mesh.h"
#include "squatter_fall.h"
#include "squatter_ragdoll.h"

namespace pm::custom::squatter::figure {
namespace {

constexpr const char* kBundleFile = "squatter.bundle";
constexpr const char* kController = "assets/squatter.controller";

// How the sheet sits and moves: starting values, judged with the user in game.
constexpr float kHeadCentreAboveBone = 0.09f;  // the head sphere's centre above the head bone, metres
// A heavier, stiffer cloth than Unity's defaults, as a bedsheet is (user, 2026-11-09: thicker and stiffer): it bends
// less and its motion dies away sooner. The stiffest bending with damped world motion (2026-11-10) was too stiff and
// creased like paper, so the cloth is back to these, Unity's own for the rest. Unity adds a virtual particle in every
// triangle of the cloth, which for a sheet of this many triangles is as many particles again to simulate; its colliders
// are now long capsules rather than a line of spheres, which presses the sheet smoothly by itself, so they are off
// (user, 2026-11-10: getting up lagged badly). Its damping was 0.4, which with the hem's short sway killed every swing
// (user, 2026-12-10: the sheet does not flow); 0.1 lets the sheet swing on after the body stops, the bending staying
// stiff for its thickness. Starting values, judged with the user in game.
const api::ClothSettings kCloth{true, 0.5f, 1.0f, 0.1f, {}, {}, false};
// The sheet material's smoothness: matte (user, 2026-11-10).
constexpr float kSheetSmoothness = 0.0f;
// What the sheet rests on besides the head, about the body's own size there with no padding, so it drapes over the body
// as a sheet does (user, 2026-11-10: the padding held it off the body; only the head draws under it, so a limb pressing
// at it shows only as the sheet's shape). Each limb and the torso is one capsule from joint to joint instead of a line of
// spheres: continuous coverage by a single collider is how cloth worn by a body is set up in games (Unity's cloth
// capsule colliders, and the poncho tutorial), it leaves no gap for the sheet to sag into between one sphere and the
// next, and it is a third as many colliders for the cloth to answer to every frame. Spheres are left for the rounded
// parts that push the sheet out where they go: the head, the shoulders and the hands, a hand reaching for a door's
// handle among them. Starting values, judged with the user in game.
constexpr float kTorso = 0.15f, kShoulder = 0.07f, kHand = 0.05f, kPalmAlong = 0.35f;
constexpr float kArm = 0.055f, kForearm = 0.045f, kThigh = 0.08f, kShin = 0.055f;
// The investigator body's parts left drawing under the sheet, by their GameObject's name in the PCPlayer prefab
// (sdk/systems/scene.md): the head alone (CC_Base_Body is the head's mesh alone), its eyes, teeth, tongue and hair. The
// legs clipped through the sheet, so the trousers and boots are hidden with the jacket, shirt, hands and every cosmetic
// slot (user, 2026-11-09).
constexpr const char* kShownParts[] = {"CC_Base_Body",  "CC_Base_Eye",    "CC_Base_EyeOcclusion", "CC_Base_TearLine",
                                       "CC_Base_Teeth", "CC_Base_Tongue", "Hair", "Extra Hair Renderer 1",
                                       "Extra Hair Renderer 2"};

api::Held g_bundle;
bool g_failed = false;  // a create that failed, logged once, until destroy()

struct Figure {
  api::Held root, animator, sheet, material;
  api::ClothParts cloth;
  const char* playing = nullptr;  // the state it plays, which a cross-fade blends from
  api::Held fullBody, lookAt;      // Final IK: the body's FullBodyBipedIK, and the head's LookAtIK
  api::Held order;                 // Final IK's IKExecutionOrder, whose LateUpdate is the pass after the animation
  bool falling = false;            // its ragdoll has it, not its Animator or its IK
  int sheetPoints = 0;       // its sheet's points, which is what a slow frame is paid in (the log says it)
  float watchedUntil = 0.0f;  // time the frames of the last trip run out, on the figure's clock; 0 for none running
  phasmo::Quaternion fallChest{0, 0, 0, 1};  // the chest's rotation as the fall began
  phasmo::Vector3 fallFront{0, 0, 1};        // the body's front as the fall began
} g;

AfterAnimation g_after = nullptr;
std::chrono::steady_clock::time_point g_lastPass{};  // when the pass after the animation last ran; zero before the first
// A frame slower than this, milliseconds, while a trip is being watched is the lag the user reports after a get-up, and
// this pass, once a frame, is the only place it can be seen: it is logged with what the sheet was made of, no more than
// once a second (2026-11-10). The window is squatter_fall.h's fall_watch, which runs past the get-up's clip: the window
// that closed with the clip logged no slow frame across three falls, and the spike was reported anyway.
constexpr float kFrameWarnMs = 33.0f;
float g_frameWarnAt = 0.0f;  // when the last of those was logged, on the figure's clock
int g_slowFrames = 0;        // how many this fall has had
PoseInertia g_inertia;  // what is left of the old pose after a change of clip, its turns and its places

// Seconds on the figure's own clock, from the first call: small enough that a float keeps a millisecond for hours.
float seconds() {
  static const auto start = std::chrono::steady_clock::now();
  return std::chrono::duration<float>(std::chrono::steady_clock::now() - start).count();
}

// The bones the figure's pose is kept for between clips: every Transform under its hips, the hips with them, as the body
// stands when built (every_bone_under_the_hips_blends: the rig has bones between the humanoid ones that would otherwise
// jump and carry the head, the arms and the sheet with them). Taken before the sheet and its spheres hang their own
// objects on the bones.
std::vector<api::Held> g_poseBones;

void* bone(int32_t which);

void take_pose_bones() {
  g_poseBones.clear();
  void* hips = bone(phasmo::HumanBodyBones::Hips());
  if (!hips) return;
  const std::vector<void*> all = all_under(hips, [](void* t) {
    std::vector<void*> kids;
    const int32_t n = phasmo::Transform::get_childCount(t);
    for (int32_t i = 0; i < n; ++i)
      if (void* c = phasmo::Transform::GetChild(t, i)) kids.push_back(c);
    return kids;
  });
  g_poseBones.reserve(all.size());
  for (void* t : all) g_poseBones.emplace_back(t);
}

// Each pose bone's rotation against its parent now; identity for one gone.
std::vector<phasmo::Quaternion> read_pose() {
  std::vector<phasmo::Quaternion> pose;
  pose.reserve(g_poseBones.size());
  for (const api::Held& b : g_poseBones)
    pose.push_back(api::alive(b) ? phasmo::Transform::get_localRotation(b) : phasmo::Quaternion{0, 0, 0, 1});
  return pose;
}

void forget_inertia() { g_inertia.clear(); }

// Puts what is left of the old pose before each bone's animated rotation, and adds it to each bone's animated place,
// while any is left. A place with nothing left to add (most bones keep their length) is not written.
void inertialize() {
  const float now = seconds();
  if (!g_inertia.active(now)) return;
  for (size_t i = 0; i < g_poseBones.size(); ++i) {
    void* b = g_poseBones[i];
    if (!api::alive(b)) continue;
    const phasmo::Quaternion shown = qmul(g_inertia.offset(i, now), phasmo::Transform::get_localRotation(b));
    phasmo::Transform::set_localRotation(b, &shown);
    const phasmo::Vector3 shift = g_inertia.place_offset(i, now);
    if (shift.x * shift.x + shift.y * shift.y + shift.z * shift.z < 1e-10f) continue;
    phasmo::Vector3 p = phasmo::Transform::get_localPosition(b);
    p = {p.x + shift.x, p.y + shift.y, p.z + shift.z};
    phasmo::Transform::set_localPosition(b, &p);
  }
}

// Each pose bone's place against its parent now; zero for one gone. Read with the rotations at a change of clip, since
// a joint that moves is as visible as one that turns.
std::vector<phasmo::Vector3> read_places() {
  std::vector<phasmo::Vector3> places;
  places.reserve(g_poseBones.size());
  for (const api::Held& b : g_poseBones)
    places.push_back(api::alive(b) ? phasmo::Transform::get_localPosition(b) : phasmo::Vector3{});
  return places;
}

float g_poseWarnAt = 0.0f;  // when the last clip change was logged, on the figure's clock

// The worst a clip change from `was` to `state` is: how far round any bone is left (degrees) and how far any joint is
// left along (metres), from what inertialization still has to smooth and from the places either side of the change.
// Logged with both state names when either is a jump (squatter_fall.h pose_jumps), no more than once a second, so a
// later test can name the clips that need a better neighbour or a longer smoothing (2026-11-10).
void warn_pose_jump(const char* was, const char* state, const std::vector<phasmo::Vector3>& from,
                    const std::vector<phasmo::Vector3>& to) {
  const float now = seconds();
  float worstTurn = 0.0f, worstShift = 0.0f;
  for (size_t i = 0; i < g_poseBones.size(); ++i) {
    const phasmo::Quaternion q = g_inertia.offset(i, now);
    const float angle = 2.0f * std::acos(std::min(1.0f, std::fabs(q.w)));
    if (!(angle <= worstTurn)) worstTurn = angle;
    if (i >= from.size() || i >= to.size()) continue;
    const float dx = from[i].x - to[i].x, dy = from[i].y - to[i].y, dz = from[i].z - to[i].z;
    const float metres = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (!(metres <= worstShift)) worstShift = metres;
  }
  const float degrees = worstTurn * 180.0f / std::numbers::pi_v<float>;
  if (!pose_jumps(degrees, worstShift) || now - g_poseWarnAt < 1.0f) return;
  g_poseWarnAt = now;
  PM_LOG("squatter: %.0f degrees and %.0f cm left to smooth between its %s and %s clips", degrees, worstShift * 100.0f,
         was ? was : "(nothing)", state);
}

// How much of the look the spine takes, against the head's whole turn, and how far past straight ahead it eases off:
// starting values, judged with the user in game.
constexpr float kLookBody = 0.3f, kLookClamp = 0.5f;

void fail(const char* step, const std::string& why) {
  if (!g_failed) PM_LOG("CustomGhosts: the Squatter's figure could not be built (%s): %s", step, why.c_str());
  g_failed = true;
}

// Destroys the figure's own assets, and its objects when the scene has not already.
void clear() {
  ragdoll::destroy();
  api::destroy_cloth(g.cloth);
  if (api::alive(g.material)) phasmo::Object::Destroy(g.material, 0.0f);
  if (api::alive(g.root)) phasmo::Object::Destroy(g.root, 0.0f);
  g = Figure{};
  g_poseBones.clear();
  forget_inertia();
}

// A scene load destroys the copy: forget it, freeing what the scene does not.
bool check() {
  if (g.root && !api::alive(g.root)) clear();
  return api::alive(g.root) && api::alive(g.animator);
}

void* bone(int32_t which) { return phasmo::Animator::GetBoneTransform(g.animator.get(), which); }
// The same bone as the Transform handle api::ClothSphere and ClothMesh take: the void* bone() answers is a Transform,
// the class Animator::GetBoneTransform returns.
api::Ref<pm::map::Transform> bone_ref(int32_t which) { return api::Ref<pm::map::Transform>::unchecked(bone(which)); }

// How far out past the upper arms the sheet is cut to hang at the shoulders, the width it had before its spheres lost
// their padding (2026-11-10), and at least as far out past the head: tied to the spheres, the sheet was cut tight to
// the body and clung to it. The spheres stay
// the body's size, so the sheet may fall in against the body where gravity takes it. How far past the feet its hem
// reaches: none, so it ends at the floor. Starting values, judged with the user in game.
constexpr float kSheetOutPastArm = 0.12f, kSheetOutPastHead = 0.02f;
constexpr float kHemOnFloor = 0.0f;

// The bones the sheet follows, each as a line to the next joint along it (sheet::Segment), and the Transform that
// carries that line: the head first, which alone carries the cap over it.
struct Carrier {
  int32_t bone;
  int32_t to;     // the joint the line runs to; -1 for a point at the bone
  int chain = -1;  // the limb it belongs to (sheet::skin_sheet): -1 for the body, else one number per arm and leg
};

bool build_sheet() {
  namespace B = phasmo::HumanBodyBones;
  const auto head = bone_ref(B::Head());
  if (!head) return fail("sheet", "the body has no head bone"), false;
  std::string why;
  void* material = api::two_sided_material(api::lit_material_of(g.root), {1, 1, 1, 1}, &why);
  if (!material) return fail("sheet material", why), false;
  g.material = material;
  // Matte, as a cotton sheet is (user, 2026-11-10), and as the game's own untextured fabric sets it: no smoothness. A
  // build without the property keeps the shader's sheen.
  if (!api::set_smoothness(material, kSheetSmoothness)) PM_LOG("squatter: the sheet's material has no smoothness to set");

  // The body stands in its standing clip (create), so the sheet is laid over it as it stands: its cap on the head,
  // its shoulders just outside the upper arms' spheres, its hem on the floor at the feet. The arms below hang inside
  // the flare, and carry the sheet with them (the skinning below).
  sheet::SheetShape shape;
  const phasmo::Vector3 h = phasmo::Transform::get_position(head);
  const phasmo::Vector3 crown{h.x, h.y + kHeadCentreAboveBone + shape.headRadius, h.z};
  const phasmo::Vector3 feet = phasmo::Transform::get_position(phasmo::GameObject::get_transform(g.root));
  float reach = 0.0f;
  for (const int32_t arm : {B::LeftUpperArm(), B::RightUpperArm()}) {
    void* t = bone(arm);
    if (!t) return fail("sheet", "the body lacks an arm bone the sheet covers"), false;
    const phasmo::Vector3 at = phasmo::Transform::get_position(t);
    reach = std::max(reach, std::hypot(at.x - crown.x, at.z - crown.z));
  }
  shape.shoulderRadius = std::max(shape.headRadius + kSheetOutPastHead, reach + kSheetOutPastArm);
  void* upperArm = bone(B::LeftUpperArm());
  shape.shoulderDrop = std::max(0.05f, crown.y - shape.headRadius - phasmo::Transform::get_position(upperArm).y);
  shape.side = 2.0f * (sheet::reach_distance(shape, crown.y - feet.y) + kHemOnFloor);

  // The sheet's crown sits on top of the head sphere, facing the way the body faces; it follows the head.
  const auto anchor = phasmo::GameObject::type.make();
  if (!anchor) return fail("sheet", "no GameObject could be made"), false;
  phasmo::GameObject::ctor(anchor, api::make_string("Squatter sheet"));
  g.sheet = anchor;
  phasmo::GameObject::set_layer(anchor, phasmo::GameObject::get_layer(g.root));
  const auto t = phasmo::GameObject::get_transform(anchor);
  phasmo::Transform::SetParent(t, head, false);
  const phasmo::Quaternion facing = phasmo::Transform::get_rotation(phasmo::GameObject::get_transform(g.root));
  phasmo::Transform::set_position(t, &crown);
  phasmo::Transform::set_rotation(t, &facing);
  // A world point in the sheet's own space: from its crown, turned back from the way it faces.
  const auto on_sheet = [&](phasmo::Vector3 w) {
    const phasmo::Vector3 v = qrot(qinv(facing), {w.x - crown.x, w.y - crown.y, w.z - crown.z});
    return sheet::Vec3{v.x, v.y, v.z};
  };

  const sheet::SheetMesh m = sheet::make_sheet(shape);
  std::vector<phasmo::Vector3> vertices, normals;
  std::vector<phasmo::Vector2> uv, coefficients;
  for (size_t i = 0; i < m.vertices.size(); ++i) {
    vertices.push_back({m.vertices[i].x, m.vertices[i].y, m.vertices[i].z});
    normals.push_back({m.normals[i].x, m.normals[i].y, m.normals[i].z});
    uv.push_back({m.uv[i].x, m.uv[i].y});
    coefficients.push_back({m.coefficients[i].maxDistance, m.coefficients[i].collisionSphereDistance});
  }
  g.sheetPoints = static_cast<int>(m.vertices.size());
  // Skinned to the whole body loosely, as a loose garment is (sheet::skin_sheet): each point follows the bones nearest
  // it, a limb carrying at most half of it and its pull spread smoothly over the sheet around it, so the sheet goes
  // with the arms and legs as a drape rather than a sleeve, and the cloth only sways about that (kHemSway). The cap over
  // the head follows the head alone, so the eye holes stay over the eyes.
  const Carrier carriers[] = {
      {B::Head(), -1},
      {B::Neck(), B::Head()},
      {B::Chest(), B::Neck()},
      {B::Spine(), B::Chest()},
      {B::Hips(), B::Spine()},
      {B::LeftShoulder(), B::LeftUpperArm()},
      {B::RightShoulder(), B::RightUpperArm()},
      {B::LeftUpperArm(), B::LeftLowerArm(), 0},
      {B::RightUpperArm(), B::RightLowerArm(), 1},
      {B::LeftLowerArm(), B::LeftHand(), 0},
      {B::RightLowerArm(), B::RightHand(), 1},
      {B::LeftHand(), -1, 0},
      {B::RightHand(), -1, 1},
      {B::LeftUpperLeg(), B::LeftLowerLeg(), 2},
      {B::RightUpperLeg(), B::RightLowerLeg(), 3},
      {B::LeftLowerLeg(), B::LeftFoot(), 2},
      {B::RightLowerLeg(), B::RightFoot(), 3},
      {B::LeftFoot(), -1, 2},
      {B::RightFoot(), -1, 3}};
  std::vector<api::Ref<pm::map::Transform>> bones;
  std::vector<sheet::Segment> segments;
  for (const Carrier& c : carriers) {
    const auto from = bone_ref(c.bone);
    const auto to = c.to >= 0 ? bone_ref(c.to) : from;
    if (!from || !to) return fail("sheet", "the body lacks a bone the sheet follows"), false;
    bones.push_back(from);
    segments.push_back({on_sheet(phasmo::Transform::get_position(from)), on_sheet(phasmo::Transform::get_position(to))});
  }
  // The head's line runs up to the middle of the head, which its sphere covers.
  segments[0].to = on_sheet({h.x, h.y + kHeadCentreAboveBone, h.z});
  const float cap = sheet::cap_distance(shape);
  // A sphere's offset from its bone, in the world as the body stands: `share` of the line from joint `from` to joint
  // `to`. On `from`'s bone it lies along the line; on `to`'s, past it (the palm past the wrist).
  const auto along = [&](int32_t from, int32_t to, float share) {
    const phasmo::Vector3 a = phasmo::Transform::get_position(bone(from)), b = phasmo::Transform::get_position(bone(to));
    return phasmo::Vector3{(b.x - a.x) * share, (b.y - a.y) * share, (b.z - a.z) * share};
  };
  // A capsule over the limb from one joint to the next: hung on the near joint, its centre halfway along the limb as the
  // body stands, running along it, so it turns with the limb (api::ClothSphere).
  const auto limb = [&](int32_t from, int32_t to, float radius) {
    const phasmo::Vector3 run = along(from, to, 1.0f);
    const float metres = std::sqrt(run.x * run.x + run.y * run.y + run.z * run.z);
    return api::ClothSphere{bone_ref(from), radius, {run.x * 0.5f, run.y * 0.5f, run.z * 0.5f}, run, metres};
  };
  std::vector<int> chains;
  for (const Carrier& c : carriers) chains.push_back(c.chain);
  std::vector<api::ClothWeight> weights;
  for (const sheet::Weight& near : sheet::skin_sheet(m, segments, chains, cap)) {
    api::ClothWeight w;
    for (int k = 0; k < 4; ++k) {
      w.bone[k] = near.bone[k];
      w.weight[k] = near.weight[k];
    }
    weights.push_back(w);
  }
  api::ClothMesh mesh{vertices, normals, uv, m.triangles, coefficients};
  mesh.bones = bones;
  mesh.weights = weights;
  // The part of the sheet that hangs and folds keeps clear of itself (sheet::self_collision_points).
  const std::vector<uint32_t> folding = sheet::self_collision_points(m, shape);
  mesh.selfCollision = folding;
  api::ClothSettings settings = kCloth;
  settings.selfCollisionDistance = sheet::self_collision_distance(m, folding);
  const api::ClothSphere colliders[] = {
      {head, shape.headRadius, {0, kHeadCentreAboveBone, 0}},
      limb(B::Hips(), B::Neck(), kTorso),
      {bone_ref(B::LeftShoulder()), kShoulder, phasmo::Vector3{}},
      {bone_ref(B::RightShoulder()), kShoulder, phasmo::Vector3{}},
      limb(B::LeftUpperArm(), B::LeftLowerArm(), kArm),
      limb(B::RightUpperArm(), B::RightLowerArm(), kArm),
      limb(B::LeftLowerArm(), B::LeftHand(), kForearm),
      limb(B::RightLowerArm(), B::RightHand(), kForearm),
      {bone_ref(B::LeftHand()), kHand, along(B::LeftLowerArm(), B::LeftHand(), kPalmAlong)},
      {bone_ref(B::RightHand()), kHand, along(B::RightLowerArm(), B::RightHand(), kPalmAlong)},
      limb(B::LeftUpperLeg(), B::LeftLowerLeg(), kThigh),
      limb(B::RightUpperLeg(), B::RightLowerLeg(), kThigh),
      limb(B::LeftLowerLeg(), B::LeftFoot(), kShin),
      limb(B::RightLowerLeg(), B::RightFoot(), kShin)};
  if (!api::add_cloth(anchor.raw(), mesh, material, settings, colliders, g.cloth, &why)) return fail("cloth", why), false;
  return true;
}

// The figure's inverse kinematics (Final IK, which the game ships), as games bend an animated body to the world: a
// full-body solver whose hands reach for what the figure touches and whose body follows them, a grounder on it that
// sets each foot on the ground under it and lowers the hips to the lower foot on stairs and slopes, and a look-at on
// the spine and head. Final IK's execution order runs the full body, then the look-at, after the Animator, as Final IK
// asks when two solvers bend the same bones. The hands and head are at no weight until reach or look_at asks.
bool build_ik() {
  namespace B = phasmo::HumanBodyBones;
  void* rootT = phasmo::GameObject::get_transform(g.root);
  void* refs = phasmo::BipedReferences::type.make();
  void* spine = phasmo::Transform::type.make_array(2);
  void* none = phasmo::Transform::type.make_array(0);
  if (!refs || !spine || !none) return fail("ik", "no BipedReferences could be made"), false;
  phasmo::BipedReferences::ctor(refs);
  api::RefArray{spine}.set(0, bone(B::Spine()));
  api::RefArray{spine}.set(1, bone(B::Chest()));
  using R = phasmo::BipedReferences;
  R::root.set(refs, rootT);
  R::pelvis.set(refs, bone(B::Hips()));
  R::leftThigh.set(refs, bone(B::LeftUpperLeg()));
  R::leftCalf.set(refs, bone(B::LeftLowerLeg()));
  R::leftFoot.set(refs, bone(B::LeftFoot()));
  R::rightThigh.set(refs, bone(B::RightUpperLeg()));
  R::rightCalf.set(refs, bone(B::RightLowerLeg()));
  R::rightFoot.set(refs, bone(B::RightFoot()));
  R::leftUpperArm.set(refs, bone(B::LeftUpperArm()));
  R::leftForearm.set(refs, bone(B::LeftLowerArm()));
  R::leftHand.set(refs, bone(B::LeftHand()));
  R::rightUpperArm.set(refs, bone(B::RightUpperArm()));
  R::rightForearm.set(refs, bone(B::RightLowerArm()));
  R::rightHand.set(refs, bone(B::RightHand()));
  R::head.set(refs, bone(B::Head()));
  R::spine.set(refs, spine);
  R::eyes.set(refs, none);

  void* body = phasmo::GameObject::AddComponent(g.root, phasmo::FullBodyBipedIK::type.type_object());
  if (!body) return fail("ik", "no FullBodyBipedIK could be added"), false;
  phasmo::FullBodyBipedIK::SetReferences(body, refs, nullptr);
  void* solver = phasmo::FullBodyBipedIK::solver.get(body);
  if (!solver) return fail("ik", "the full-body solver is missing"), false;
  phasmo::IKSolver::Initiate(solver, rootT);
  g.fullBody = body;

  void* grounder = phasmo::GameObject::AddComponent(g.root, phasmo::GrounderFBBIK::type.type_object());
  void* grounding = grounder ? phasmo::Grounder::solver.get(grounder) : nullptr;
  if (!grounding) return fail("ik", "no GrounderFBBIK could be added"), false;
  phasmo::GrounderFBBIK::ik.set(grounder, body);
  int32_t ground = 0;
  for (const int32_t layer : {phasmo::Layers::Default.index(), phasmo::Layers::Floor.index(),
                              phasmo::Layers::DefaultNoNavigation.index(), phasmo::Layers::StaticProps.index()})
    if (layer >= 0 && layer < 32) ground |= 1 << layer;
  phasmo::Grounding::layers.set(grounding, ground);

  void* look = phasmo::GameObject::AddComponent(g.root, phasmo::LookAtIK::type.type_object());
  void* lookSolver = look ? phasmo::LookAtIK::solver.get(look) : nullptr;
  if (!lookSolver) return fail("ik", "no LookAtIK could be added"), false;
  if (!phasmo::IKSolverLookAt::SetChain(lookSolver, spine, bone(B::Head()), none, rootT))
    return fail("ik", "the look-at chain is not valid"), false;
  phasmo::IKSolverLookAt::headWeight.set(lookSolver, 1.0f);
  phasmo::IKSolverLookAt::bodyWeight.set(lookSolver, kLookBody);
  phasmo::IKSolverLookAt::clampWeight.set(lookSolver, kLookClamp);
  phasmo::IKSolver::IKPositionWeight.set(lookSolver, 0.0f);
  g.lookAt = look;

  void* order = phasmo::GameObject::AddComponent(g.root, phasmo::IKExecutionOrder::type.type_object());
  void* list = phasmo::IK::type.make_array(2);
  if (!order || !list) return fail("ik", "no IKExecutionOrder could be added"), false;
  api::RefArray{list}.set(0, body);
  api::RefArray{list}.set(1, look);
  phasmo::IKExecutionOrder::IKComponents.set(order, list);
  phasmo::IKExecutionOrder::animator.set(order, g.animator);
  g.order = order;
  return true;
}

// The sheet hangs from its anchor, so when the root is moved a long way in one frame what the cloth had accumulated
// from where it was is forgotten (squatter_fall.h root_jumped): the sheet comes with the body instead of being dragged
// across the room after it (Unity's Cloth.ClearTransformMotion, its own answer to moving a cloth's transform).
void clear_cloth_motion() {
  if (api::alive(g.cloth.cloth)) phasmo::Cloth::ClearTransformMotion(g.cloth.cloth);
}

// Final IK's LateUpdate, for every model that has an IKExecutionOrder: on the figure's own, the pass after the
// animation runs first, so the IK bends the pose the pass leaves.
void detour_ik_late_update(api::Original<phasmo::IKExecutionOrder::LateUpdate> original, void* order) {
  if (is_own_ik(order, g.order)) {
    const auto now = std::chrono::steady_clock::now();
    const float dt = g_lastPass == decltype(g_lastPass){} ? 0.0f : std::chrono::duration<float>(now - g_lastPass).count();
    g_lastPass = now;
    // The frame the engine just took, and what the sheet is made of: the only way to see the lag the user reports after
    // a get-up, since nothing else in the mod runs once a frame.
    if (fall_watch(g.falling, seconds(), g.watchedUntil) && dt * 1000.0f > kFrameWarnMs) {
      ++g_slowFrames;  // every slow frame counts, even though the line is held to one a second
      if (seconds() - g_frameWarnAt >= 1.0f) {
        g_frameWarnAt = seconds();
        PM_LOG("squatter: a %.0f ms frame while its body %s (%d sheet points, %d colliders, %d slow frames this trip)",
               dt * 1000.0f, g.falling ? "is falling" : "has just got up", g.sheetPoints,
               static_cast<int>(g.cloth.colliders.size()), g_slowFrames);
      }
    }
    if (!g.falling) inertialize();
    if (g_after) g_after(dt);
    if (!ik_runs(order, g.order, g.falling)) return;  // physics has the body: no IK bends it
  }
  original(order);
}

// Final IK's Update, for every model with an IKExecutionOrder: it puts the solvers' bones back in their stored pose each
// frame (IKExecutionOrder.Update's note in the map), which would stand a falling body back up, so it is skipped for the
// figure's own while it falls.
void detour_ik_update(api::Original<phasmo::IKExecutionOrder::Update> original, void* order) {
  if (ik_runs(order, g.order, g.falling)) original(order);
}

// The full-body solver's effector for `hand`, or null.
void* effector_of(int hand) {
  void* solver = api::alive(g.fullBody) ? phasmo::FullBodyBipedIK::solver.get(g.fullBody) : nullptr;
  if (!solver) return nullptr;
  return hand == 0 ? phasmo::IKSolverFullBodyBiped::get_leftHandEffector(solver)
                   : phasmo::IKSolverFullBodyBiped::get_rightHandEffector(solver);
}

}  // namespace

bool load(const std::filesystem::path& assets, std::string& why) {
  unload();
  if (assets.empty()) return why = "the mod has no assets folder", false;
  // Every optional entry the sheet needs, so a build lacking one fails the start rather than every contract's figure.
  if (!api::cloth_available(&why) || !api::material_available(&why)) return false;
  void* bundle = api::load_bundle(assets / kBundleFile, &why);
  if (!bundle) return why = std::string(kBundleFile) + ": " + why, false;
  g_bundle = bundle;
  void* controller = api::load_controller(bundle, kController);
  std::string missing;
  const std::vector<const char*> states = all_states();
  if (!controller) {
    why = std::string(kBundleFile) + " has no " + kController;
  } else if (!api::controller_has_states(controller, states, &missing)) {
    why = std::string(kController) + " lacks the state " + missing;
  } else {
    return true;
  }
  unload();
  return false;
}

void unload() {
  destroy();
  if (api::alive(g_bundle)) api::unload_bundle(g_bundle, false);
  g_bundle = nullptr;
}

void create(phasmo::Vector3 at) {
  if (check() || g_failed) return;
  if (!api::alive(g_bundle)) return fail("bundle", "the bundle is not loaded");
  std::string why;
  void* copy = api::copy_investigator_body("Squatter", &why);
  if (!copy) return fail("body", why);
  g.root = copy;
  g.animator = phasmo::Component::GetComponent(phasmo::GameObject::get_transform(copy),
                                               phasmo::Animator::type.type_object());
  void* controller = api::load_controller(g_bundle, kController);
  if (!api::use_controller(g.animator, controller)) {
    clear();
    return fail("animator", "the body has no Animator or the bundle no controller");
  }
  // Root motion on, so the Animator works out each clip's own step and turn (clip_step, clip_turn), which a roll, a trip
  // and a turn on the spot move the Squatter by (user, 2026-11-09: it rolled in place). Every client puts the figure back
  // where the ghost is, facing its own way, each frame (place), so the Animator's own move of it never shows.
  phasmo::Animator::set_applyRootMotion(g.animator.get(), true);
  place(at, 0.0f);
  // The sheet is laid over the body as it stands: the standing clip's first pose, posed now, not whatever pose the copy
  // was taken in (user, 2026-11-09: the sheet sat off the head and the arms came out of it).
  if (api::play_state(g.animator, kStandStates[0])) {
    g.playing = kStandStates[0];
    api::pose_now(g.animator);
  }
  take_pose_bones();
  // What the sheet covers is never drawn, as games hide what a costume covers, so no arm or hand ever shows through it
  // (user, 2026-11-09); its bones still shape the sheet. The head still draws, since it is a person under a bedsheet
  // (user, 2026-11-09). The sheet, added next, draws.
  api::hide_renderers(g.root, kShownParts);
  if (!build_sheet() || !build_ik()) return clear();
  // The ragdoll a fall turns physical, built standing; without it (logged) a fall plays its clip as recorded.
  ragdoll::build(g.animator);
}

void destroy() {
  clear();
  g_failed = false;
}

void place(phasmo::Vector3 at, float yaw) {
  if (!check()) return;
  void* t = phasmo::GameObject::get_transform(g.root);
  const phasmo::Vector3 was = phasmo::Transform::get_position(t);
  const phasmo::Quaternion turn{0, std::sin(yaw / 2), 0, std::cos(yaw / 2)};
  phasmo::Transform::set_position(t, &at);
  phasmo::Transform::set_rotation(t, &turn);
  const float dx = at.x - was.x, dy = at.y - was.y, dz = at.z - was.z;
  if (root_jumped(std::sqrt(dx * dx + dy * dy + dz * dz))) clear_cloth_motion();
}

// Changes to `state` by inertialization (user, 2026-11-09: no pose snaps or floats between clips): the state plays at
// once, posed this frame, and the old pose's difference from its first pose, turns and places, dies away in the pass
// after the animation. The mods' tick, where this runs, comes before that pass in every frame (PhotonHandler.LateUpdate
// runs at script order 0, Final IK's IKExecutionOrder at 9996, read from the game's MonoScripts on 47ffa885), so the
// bones read here are the old clip's pose as the Animator set it this frame, before the pass adds what an earlier change
// still leaves (PoseInertia::begin carries that over).
void blend_to(const char* state) {
  if (!check()) return;
  const char* was = g.playing;
  const auto from = read_pose();
  const auto fromAt = read_places();
  if (!api::play_state(g.animator, state)) return;
  api::pose_now(g.animator);
  g.playing = state;
  const auto to = read_pose();
  const auto toAt = read_places();
  g_inertia.begin(from, to, fromAt, toAt, seconds());
  warn_pose_jump(was, state, fromAt, toAt);
}

void play(Move m, uint32_t variant) { blend_to(state_for(m, variant)); }

void play_act(Act a) { blend_to(state_of(a)); }

void set_pace(Move m, float speed) {
  if (!check()) return;
  static const int32_t kSpeed = phasmo::Animator::StringToHash(api::make_string("Speed"));
  static const int32_t kPlayRate = phasmo::Animator::StringToHash(api::make_string("PlayRate"));
  phasmo::Animator::SetFloatID(g.animator, kSpeed, std::max(speed, 0.0f));
  phasmo::Animator::SetFloatID(g.animator, kPlayRate, play_rate(m, speed));
}

Hand nearer_hand(phasmo::Vector3 at) {
  if (!check()) return Hand::Right;
  const auto away = [&](int32_t which) {
    void* b = bone(which);
    if (!b) return 1e9f;
    const phasmo::Vector3 p = phasmo::Transform::get_position(b);
    return std::hypot(p.x - at.x, p.z - at.z);
  };
  return away(phasmo::HumanBodyBones::LeftUpperArm()) < away(phasmo::HumanBodyBones::RightUpperArm()) ? Hand::Left
                                                                                                      : Hand::Right;
}

void reach(Hand hand, phasmo::Vector3 at, float weight) {
  if (!check()) return;
  for (int i = 0; i < 2; ++i) {
    void* effector = effector_of(i);
    if (!effector) continue;
    const bool reaching = static_cast<int>(hand) == i && weight > 0.0f;
    if (reaching) phasmo::IKEffector::position.set(effector, at);
    phasmo::IKEffector::positionWeight.set(effector, reaching ? std::clamp(weight, 0.0f, 1.0f) : 0.0f);
  }
}

void look_at(phasmo::Vector3 at, float weight) {
  if (!check() || !api::alive(g.lookAt)) return;
  void* solver = phasmo::LookAtIK::solver.get(g.lookAt);
  if (!solver) return;
  if (weight > 0.0f) phasmo::IKSolver::IKPosition.set(solver, at);
  phasmo::IKSolver::IKPositionWeight.set(solver, std::clamp(weight, 0.0f, 1.0f));
}

void play_clip(const char* state) { blend_to(state); }

void snap_to(const char* state) {
  if (!check()) return;
  if (api::play_state(g.animator, state)) {
    g.playing = state;
    api::pose_now(g.animator);
    forget_inertia();
  }
}

float clip_turn() {
  if (!check()) return 0.0f;
  const phasmo::Quaternion q = phasmo::Animator::get_deltaRotation(g.animator.get());
  return 2.0f * std::atan2(q.y, q.w);
}

phasmo::Vector3 clip_step() { return check() ? phasmo::Animator::get_deltaPosition(g.animator.get()) : phasmo::Vector3{}; }

void* head() { return check() ? bone(phasmo::HumanBodyBones::Head()) : nullptr; }

bool ready() { return check(); }

bool fall(phasmo::Vector3 velocity) {
  if (!check() || !ragdoll::built()) return false;
  forget_inertia();
  void* chest = bone(phasmo::HumanBodyBones::Chest());
  const phasmo::Quaternion facing = phasmo::Transform::get_rotation(phasmo::GameObject::get_transform(g.root));
  g.fallChest = chest ? phasmo::Transform::get_rotation(chest) : facing;
  g.fallFront = qrot(facing, {0, 0, 1});
  g_slowFrames = 0;
  g.watchedUntil = 0.0f;
  // The sheet keeps its own sway through the fall. It cannot spread: every point is limited to kHemSway from where the
  // body carries it, and the ragdoll's colliders go with the bones. What spread it did take was the 2 m of extra
  // freedom the old slack gave every point, and that went in the same round (user, 2026-11-10: pinning every point
  // instead left the sheet frozen against the body until the get-up finished, and one huge frame as it let go).
  phasmo::Behaviour::set_enabled(g.animator, false);  // it would set the bones over physics every frame
  ragdoll::set_physical(true, velocity);
  g.falling = true;
  return true;
}

bool falling() { return check() && g.falling; }

std::optional<phasmo::Quaternion> body_rotation() {
  if (!check()) return std::nullopt;
  phasmo::Quaternion q{0, 0, 0, 0};
  phasmo::Animator::get_bodyRotationInternal_Injected(g.animator, &q);
  if (q.x == 0 && q.y == 0 && q.z == 0 && q.w == 0) return std::nullopt;  // not read
  return q;
}

void turn_root(float yaw) {
  if (!check()) return;
  void* hips = bone(phasmo::HumanBodyBones::Hips());
  const phasmo::Vector3 at = phasmo::Transform::get_position(phasmo::GameObject::get_transform(g.root));
  const phasmo::Vector3 hipsAt = hips ? phasmo::Transform::get_position(hips) : at;
  const phasmo::Quaternion hipsTurn = hips ? phasmo::Transform::get_rotation(hips) : phasmo::Quaternion{0, 0, 0, 1};
  place(at, yaw);
  if (hips) {
    phasmo::Transform::set_position(hips, &hipsAt);
    phasmo::Transform::set_rotation(hips, &hipsTurn);
  }
  clear_cloth_motion();  // the root turned under a body that stayed put: the sheet turns with it, not after it
}

bool feet(phasmo::Vector3& left, phasmo::Vector3& right) {
  if (!check()) return false;
  void* l = bone(phasmo::HumanBodyBones::LeftFoot());
  void* r = bone(phasmo::HumanBodyBones::RightFoot());
  if (!l || !r) return false;
  left = phasmo::Transform::get_position(l);
  right = phasmo::Transform::get_position(r);
  return true;
}

float fall_speed() { return falling() ? ragdoll::fastest() : 0.0f; }

Landing landing() {
  if (!check()) return {};
  void* hips = bone(phasmo::HumanBodyBones::Hips());
  void* head = bone(phasmo::HumanBodyBones::Head());
  void* chest = bone(phasmo::HumanBodyBones::Chest());
  Landing l;
  if (hips) l.hips = phasmo::Transform::get_position(hips);
  l.head = head ? phasmo::Transform::get_position(head) : l.hips;
  // The front it had, turned as far as the chest has turned since the fall began.
  l.front = chest ? qrot(qmul(phasmo::Transform::get_rotation(chest), qinv(g.fallChest)), g.fallFront) : g.fallFront;
  return l;
}

void rise(const char* state, phasmo::Vector3 at, float yaw, float blendSeconds) {
  if (!check()) return;
  void* hips = bone(phasmo::HumanBodyBones::Hips());
  const phasmo::Vector3 hipsAt = hips ? phasmo::Transform::get_position(hips) : at;
  const phasmo::Quaternion hipsTurn = hips ? phasmo::Transform::get_rotation(hips) : phasmo::Quaternion{0, 0, 0, 1};
  ragdoll::set_physical(false, {});
  g.falling = false;
  // Its frames are timed through this clip and for kFallWatchTailSeconds after it, which is where the frame the user
  // feels as a spike sits (squatter_fall.h fall_watch).
  g.watchedUntil = seconds() + std::max(0.0f, seconds_of(state)) + kFallWatchTailSeconds;
  // The root moves under the body, which stays where it lies.
  place(at, yaw);
  if (hips) {
    phasmo::Transform::set_position(hips, &hipsAt);
    phasmo::Transform::set_rotation(hips, &hipsTurn);
  }
  clear_cloth_motion();  // the root went under the body, which stayed where it lay: the sheet goes with the body
  const auto from = read_pose();
  const auto fromAt = read_places();
  phasmo::Behaviour::set_enabled(g.animator, true);
  if (!api::play_state(g.animator, state)) return forget_inertia();
  api::pose_now(g.animator);
  g.playing = state;
  const auto to = read_pose();
  const auto toAt = read_places();
  g_inertia.begin(from, to, fromAt, toAt, seconds(), blendSeconds);
  warn_pose_jump("lying", state, fromAt, toAt);
}

void set_after_animation(AfterAnimation fn) {
  g_after = fn;
  g_lastPass = {};
}

bool create_hooks() {
  return api::hook<phasmo::IKExecutionOrder::LateUpdate>(&detour_ik_late_update, "IKExecutionOrder.LateUpdate",
                                                         api::Twins::CanonicalOnly) &&
         api::hook<phasmo::IKExecutionOrder::Update>(&detour_ik_update, "IKExecutionOrder.Update",
                                                     api::Twins::CanonicalOnly);
}

}  // namespace pm::custom::squatter::figure
