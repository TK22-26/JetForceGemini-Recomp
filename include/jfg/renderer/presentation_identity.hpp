#pragma once
#include "jfg/game/record_layouts.hpp"
#include "jfg/renderer/game_layout.hpp"
#include "jfg/renderer/presentation_cadence.hpp"
#include "jfg/renderer/rigid_camera.hpp"
#include "jfg/renderer/shadow_geometry.hpp"
#include "jfg/renderer/enhanced_shadow.hpp"
#include <array>
#include <algorithm>
#include <bitset>
#include <limits>
#include <bit>
#include <cstdint>
#include <cstring>
#include <map>
#include <set>
#include <optional>
#include <span>
#include <vector>

namespace jfg {
// Host-only identity for the explicitly composed guest revision. No writes to simulation RAM.
// Addresses locate a sample; lifetime + model + bone identify what it means.
struct PresentationModelIdentity {
  std::uint64_t lifetime = 0;
  std::uint32_t actor = 0, instance = 0, model = 0;
  std::array<std::uint32_t, 2> palettes{};
  std::uint32_t vertices = 0, vertex_count = 0, bone_count = 0;
  bool deforming_bridge = false; // US hitBridgeControl (behavior 55).
  bool animated_ship = false; // US animship, used only for attached effects.
};
struct PresentationCameraIdentity {
  std::uint32_t matrix = 0;
  std::uint64_t identity = 0;
  std::uint64_t generation = 0;
  RigidPresentationPose pose;
  bool pose_valid = false;
  // Sky uses native operands for byte validation, folded model/view only for motion.
  std::optional<RigidPresentationPose> motion_pose;
};
// realReflectPrint emits an actor-specific adjusted camera for skinned models.
// Keep its mirror transform in world space and its ordinary camera separate.
struct PresentationReflectionIdentity {
  std::uint32_t matrix=0, actor=0;
  std::uint64_t lifetime=0;
  std::array<float,16> adjustment{};
  PresentationCameraIdentity camera;
  // Reflections appear/disappear independently of the directly drawn actor.
  // A separate presentation lifetime prevents a new mirror pass from freezing
  // ordinary model animation through the whole-actor history safeguard.
  std::uint64_t presentation_lifetime() const { return lifetime | (1ULL<<63U); }
};
struct PresentationSpriteIdentity {
  std::uint32_t anchor = 0, actor = 0, sprite = 0;
  std::uint64_t lifetime = 0;
  std::uint32_t sub_id = 0, control = 0;
  // Clip-space translation from this frame's anchor to where the actor was
  // before this update's movement (properties+0x0C, the game's own previous
  // position), through the current camera. A new sprite's first scene uses it
  // as its previous pose instead of holding still for one source interval.
  std::array<float,4> birth_clip{};
  bool birth_valid = false;
};
inline std::array<std::uint64_t,4> presentation_sprite_key(
    const PresentationSpriteIdentity& sprite,std::uint64_t camera) {
  return {sprite.lifetime,(std::uint64_t(sprite.sub_id)<<32U)|sprite.actor,
      (std::uint64_t(sprite.control)<<32U)|sprite.sprite,camera};
}
// A rigid object's transient combined matrix is bound to its actor lifetime.
// The address locates this task's sample; it is never the history key.
struct PresentationRigidIdentity {
  std::uint32_t matrix = 0, actor = 0;
  std::uint64_t lifetime = 0, camera = 0;
  RigidPresentationPose pose;
  std::uint32_t sub_id = 0;
  // Bound from objPrintCustomObject's own mathMtxCatF/mathMtxF2L world matrix.
  bool custom = false;
  // Clip offset to the actor's own previous position (properties+0x0C). A
  // newly keyed custom or model-less draw (e.g. LightBeam shards) starts from
  // there instead of holding still for its first interval.
  std::array<float,4> birth_clip{};
  bool birth_valid = false;
};
// US behavior 68 / beamDraw: two eight-vertex buffers in actor control data.
// The physical buffer alternates; actor lifetime, control allocation and shape
// flags identify the same logical vertices across scenes.
struct PresentationBeamIdentity {
  std::uint64_t lifetime = 0;
  std::uint32_t actor = 0, control = 0, header = 0, vertices = 0, flags = 0;
};
// US behavior 78 / glassDraw: intact panes use a shared four-vertex quad,
// outside the actor's model vertex allocations. The control allocation and
// actor lifetime own this custom draw; the vertex address only locates it.
struct PresentationGlassIdentity {
  std::uint64_t lifetime = 0;
  std::uint32_t actor = 0, control = 0, header = 0, vertices = 0;
  std::array<float,2> texture_period{};
};
// US behavior 64 / objPrintSeveredLimb draws baked body-part vertices with
// no model instances. The live actor/control allocation owns the geometry;
// display-list DMA ranges delimit it without guessing allocation sizes.
struct PresentationLimbIdentity {
  std::uint64_t lifetime = 0;
  std::uint32_t actor = 0, control = 0, header = 0, vertices = 0;
  std::vector<std::array<std::uint32_t,2>> ranges;
};
// US animshipDrawThrusters attaches separately allocated fxDrawCone geometry
// to a model bone. Both alternating buffers represent the same logical mesh.
struct PresentationConeIdentity {
  std::uint64_t lifetime = 0;
  std::uint32_t actor = 0, instance = 0, control = 0, allocation = 0;
  std::array<std::uint32_t,2> vertices{};
  std::uint32_t vertex_count = 0, joint = 0;
};
// US objDrawTracer emits a transient four-vertex view-space quad.
// The live projectile/control allocation owns it; task bytes bind scratch reuse.
// US behavior 40 / shockwaveDraw: two alternating 20-vertex rings at
// control+0 and control+200. Radius changes in local vertices each scene.
struct PresentationShockwaveIdentity {
  std::uint64_t lifetime=0;
  std::uint32_t actor=0,control=0,header=0,vertices=0,texture=0;
};
struct PresentationTracerIdentity {
  std::uint64_t lifetime=0, camera=0;
  std::uint32_t actor=0, control=0, header=0, vertices=0, matrix=0;
  RigidPresentationPose pose{};
  // The game's own previous position of this actor (properties+0x0C, the
  // position before this update's movement) minus its current position. A
  // new tracer's first scene uses it as a birth endpoint, so the beam enters
  // from where it was instead of holding still for one source interval.
  std::array<float,3> previous_offset{};
  bool previous_offset_valid=false;
};
struct PresentationShadowIdentity {
  EnhancedShadowProxy sprite_caster;
  std::uint64_t lifetime=0, receiver=0, projection=0;
  std::uint32_t actor=0, vertices=0, texture=0;
  std::vector<unsigned> corners;
  // Unquantized X/Z used by the native projector when it computes UVs.
  std::vector<std::array<float,2>> uv_positions;
  std::vector<std::array<float,3>> precise_positions;
  float receiver_lift=0;
  std::array<float,2> light_shear{};
  bool light_valid=true;
  // Exact producer ownership survives missing clip-corner history.
  bool history_valid=true;
  float opacity=1;
};
struct PresentationCameraFade { std::uint32_t actor=0; float opacity=0; };
struct PresentationAimSight {
  std::uint32_t matrix=0, vertices=0, triangles=0, player=0, weapon=0, level=0;
  std::uint64_t draw_serial=0;
  bool owns_corner(std::uint32_t vertex,std::uint32_t triangle_uv) const {
    const auto v=vertex-vertices,uv=triangle_uv-triangles;
    return v<120U && v%10U==0 && uv<64U && uv%4U==0 && uv%16U!=0;
  }
};
struct PresentationSceneIdentity {
  std::vector<PresentationAimSight> aim_sights;
  std::vector<PresentationCameraFade> camera_fades;
  std::vector<PresentationShadowIdentity> shadows;
  std::vector<PresentationModelIdentity> models;
  std::vector<PresentationConeIdentity> cones;
  std::vector<PresentationCameraIdentity> cameras;
  std::vector<PresentationReflectionIdentity> reflections;
  std::vector<PresentationSpriteIdentity> sprites;
  std::vector<PresentationRigidIdentity> rigids;
  std::vector<PresentationBeamIdentity> beams;
  std::vector<PresentationTracerIdentity> tracers;
  std::vector<PresentationShockwaveIdentity> shockwaves;
  std::vector<PresentationGlassIdentity> glass;
  // Actor root step this update: |previous - current position| from the game's
  // properties+0x0C previous position (relocation evidence for interpolation).
  std::map<std::uint32_t,float> actor_steps;
  std::vector<PresentationLimbIdentity> limbs;
  PresentationFieldTime field_time{};
};
// capture() emits nonoverlapping ranges in address order. The address only
// finds this scene's polygon; its actor/receiver lifetime owns history.
inline const PresentationShadowIdentity* presentation_shadow_vertex(
    const PresentationSceneIdentity& scene,std::uint32_t source) {
  auto it=std::upper_bound(scene.shadows.begin(),scene.shadows.end(),source,
      [](std::uint32_t address,const auto& shadow){return address<shadow.vertices;});
  if(it==scene.shadows.begin())return nullptr;
  --it;
  return (source-it->vertices)%10U==0U &&
      (source-it->vertices)/10U<it->corners.size()?&*it:nullptr;
}
// Gameplay can retain a copied camera matrix in overlay storage. Accept it
// only when the complete decoded product matches one unambiguous captured
// camera pose; equal buffer copies are not different cameras.
inline const PresentationCameraIdentity* presentation_shadow_camera(
    const PresentationSceneIdentity& scene,const std::array<float,16>& matrix) {
  const PresentationCameraIdentity* result=nullptr;
  for(const auto& camera:scene.cameras) {
    if(!camera.pose_valid || !rigid_pose_matches_matrix(camera.pose,matrix))continue;
    if(result && (result->identity!=camera.identity ||
       result->generation!=camera.generation || result->pose!=camera.pose))return nullptr;
    result=&camera;
  }
  return result;
}
// A reduced-detail mesh can use the main model's bone palette. Resolve
// palette ownership first, then the vertex stream within that same actor.
struct PresentationVertexIdentity {
  const PresentationModelIdentity *owner = nullptr, *geometry = nullptr;
  std::uint32_t joint = 0, vertex = 0;
  const PresentationConeIdentity* cone = nullptr;
};
inline void presentation_cone_vertex(const PresentationSceneIdentity& scene,
    std::uint32_t source, PresentationVertexIdentity& result) {
  if (!result.owner || result.geometry) return;
  for (const auto& cone:scene.cones) {
    if (cone.actor!=result.owner->actor || cone.lifetime!=result.owner->lifetime ||
        cone.instance!=result.owner->instance || cone.joint!=result.joint) continue;
    for (const auto base:cone.vertices) {
      if (!base || source<base || (source-base)%10U ||
          (source-base)/10U>=cone.vertex_count) continue;
      // An ambiguous custom allocation is never a provenance fallback.
      if (result.cone) {result.cone=nullptr;return;}
      result.cone=&cone;result.vertex=(source-base)/10U;
    }
  }
}
inline PresentationVertexIdentity
presentation_vertex_identity(const PresentationSceneIdentity &scene,
                             std::uint32_t matrix, std::uint32_t source) {
  PresentationVertexIdentity result;
  for (const auto &model : scene.models)
    for (const auto palette : model.palettes) {
      if (!palette || matrix < palette ||
          matrix - palette >= model.bone_count * 64U ||
          (matrix - palette) % 64U)
        continue;
      if (result.owner && result.owner != &model)
        // Preserve invalid semantic provenance so this mesh holds its
        // endpoint instead of falling back to an ambiguous shape match.
        return result;
      result.owner = &model;
      result.joint = (matrix - palette) / 64U;
    }
  if (!result.owner)
    return result;
  for (const auto &model : scene.models) {
    if (model.actor != result.owner->actor ||
        model.lifetime != result.owner->lifetime || source < model.vertices ||
        source - model.vertices >= model.vertex_count * 10U ||
        (source - model.vertices) % 10U)
      continue;
    if (result.geometry) {
      result.geometry = nullptr;
      return result;
    }
    result.geometry = &model;
    result.vertex = (source - model.vertices) / 10U;
  }
  presentation_cone_vertex(scene,source,result);
  return result;
}
// F3DDKR DMA supplies at most 32 consecutive ten-byte vertices with one
// palette matrix. Resolve palette ownership once, then intersect model ranges
// with the batch. Preserve first-owner/first-vertex and ambiguous provenance
// exactly as the scalar lookup; a third overlap cannot revive a rejected key.
inline void presentation_vertex_identities(const PresentationSceneIdentity& scene,
    std::uint32_t matrix, std::uint32_t source,
    std::span<PresentationVertexIdentity> result) {
  if(result.empty())return;
  if(result.size()>32U || std::uint64_t(source)+(result.size()-1U)*10U>
      (std::numeric_limits<std::uint32_t>::max)()) {
    for(std::size_t i=0;i<result.size();++i)
      result[i]=presentation_vertex_identity(scene,matrix,
          source+static_cast<std::uint32_t>(i*10U));
    return;
  }
  PresentationVertexIdentity owner;
  for(const auto& model:scene.models)for(const auto palette:model.palettes) {
    if(!palette || matrix<palette || matrix-palette>=model.bone_count*64U ||
       (matrix-palette)%64U)continue;
    if(owner.owner && owner.owner!=&model) {
      std::fill(result.begin(),result.end(),owner);return;
    }
    owner.owner=&model;owner.joint=(matrix-palette)/64U;
  }
  std::fill(result.begin(),result.end(),owner);
  if(!owner.owner)return;
  std::bitset<32> ambiguous;
  for(const auto& model:scene.models) {
    if(model.actor!=owner.owner->actor || model.lifetime!=owner.owner->lifetime)continue;
    const auto first=source<model.vertices
        ? (std::uint64_t(model.vertices)-source+9U)/10U : 0U;
    if(first>=result.size())continue;
    const auto offset=std::uint64_t(source)+first*10U-model.vertices;
    // Keep the scalar contract's uint32 multiplication, including overflow.
    const auto bytes=model.vertex_count*10U;
    if(offset>=bytes || offset%10U)continue;
    const auto end=(std::min)(std::uint64_t(result.size()),first+(bytes-offset+9U)/10U);
    for(auto i=first;i<end;++i) {
      if(ambiguous[i])continue;
      auto& vertex=result[i];
      if(vertex.geometry) {vertex.geometry=nullptr;ambiguous.set(i);continue;}
      vertex.geometry=&model;
      vertex.vertex=static_cast<std::uint32_t>(offset/10U+i-first);
    }
  }
  if (!scene.cones.empty()) for (std::size_t i=0;i<result.size();++i)
    if (!ambiguous[i]) presentation_cone_vertex(scene,
        source+static_cast<std::uint32_t>(i*10U),result[i]);
}
inline const PresentationRigidIdentity* presentation_rigid_owner(
    const PresentationSceneIdentity& scene, std::uint32_t matrix) {
  const PresentationRigidIdentity* owner=nullptr;
  for (const auto& rigid:scene.rigids) if(rigid.matrix==matrix) {
    if(owner) return nullptr;
    owner=&rigid;
  }
  return owner;
}
inline const PresentationShockwaveIdentity* presentation_shockwave_batch(
    const PresentationSceneIdentity& scene, const PresentationRigidIdentity& owner,
    std::uint32_t source,std::uint32_t count) {
  if(!owner.lifetime || !owner.camera || !count)return nullptr;
  const PresentationShockwaveIdentity* found=nullptr;
  for(const auto& wave:scene.shockwaves) {
    if(wave.actor!=owner.actor || wave.lifetime!=owner.lifetime ||
       source<wave.vertices || source-wave.vertices>=200U ||
       (source-wave.vertices)%10U || count>(200U-(source-wave.vertices))/10U)continue;
    if(found)return nullptr;
    found=&wave;
  }
  return found;
}
inline const PresentationBeamIdentity* presentation_beam_vertex(
    const PresentationSceneIdentity& scene, const PresentationRigidIdentity& owner,
    std::uint32_t source) {
  const PresentationBeamIdentity* found = nullptr;
  for (const auto& beam:scene.beams) {
    if (beam.actor!=owner.actor || beam.lifetime!=owner.lifetime ||
        source<beam.vertices || source-beam.vertices>=80U ||
        (source-beam.vertices)%10U) continue;
    if (found) return nullptr;
    found=&beam;
  }
  return found;
}
// A bridge bends by changing local vertices, independently of its rigid pose.
// Resolve a whole DMA range against one current actor/model allocation. The
// buffer address locates samples; model instance + logical index own history.
inline const PresentationModelIdentity* presentation_bridge_vertices(
    const PresentationSceneIdentity& scene, const PresentationRigidIdentity& owner,
    std::uint32_t source, std::uint32_t count) {
  if (!owner.lifetime || !owner.camera || !count) return nullptr;
  const PresentationModelIdentity* found = nullptr;
  for (const auto& model:scene.models) {
    if (model.actor!=owner.actor || model.lifetime!=owner.lifetime ||
        source<model.vertices || (source-model.vertices)%10U) continue;
    const auto first=(source-model.vertices)/10U;
    if (first>=model.vertex_count || count>model.vertex_count-first) continue;
    if (found || !model.deforming_bridge) return nullptr;
    found=&model;
  }
  return found;
}
inline std::array<std::uint64_t, 4> presentation_rigid_key(
    const PresentationSceneIdentity &scene, std::uint32_t matrix,
    std::uint32_t source, std::uint32_t count) {
  const auto* owner = presentation_rigid_owner(scene, matrix);
  if (!owner || !owner->lifetime || !owner->camera || !count) return {};
  // Identical intact glass quads cannot anchor shape-only history: every
  // pane has the same local geometry. Bind only a proven live custom range,
  // retaining exact geometry/topology in the eventual rigid history key.
  const PresentationGlassIdentity* pane = nullptr;
  for (const auto& candidate : scene.glass) {
    if (candidate.actor != owner->actor ||
        candidate.lifetime != owner->lifetime || source < candidate.vertices ||
        (source - candidate.vertices) % 10U) continue;
    const auto first = (source - candidate.vertices) / 10U;
    if (first >= 4U || count > 4U - first) continue;
    if (pane) return {};
    pane = &candidate;
  }
  if (pane)
    return {owner->lifetime,
            (std::uint64_t(owner->actor) << 32U) | pane->control,
            (std::uint64_t(pane->header) << 32U) | 0x474C4153U,
            owner->camera};
  const PresentationLimbIdentity* limb = nullptr;
  for (const auto& candidate : scene.limbs) {
    if (candidate.actor != owner->actor || candidate.lifetime != owner->lifetime)
      continue;
    const bool contains = std::any_of(candidate.ranges.begin(),candidate.ranges.end(),
        [&](const auto& range) {
          return source >= range[0] && (source-range[0])%10U == 0U &&
              (source-range[0])/10U < range[1] &&
              count <= range[1]-(source-range[0])/10U;
        });
    if (!contains) continue;
    if (limb) return {};
    limb = &candidate;
  }
  if (limb)
    return {owner->lifetime,
            (std::uint64_t(owner->actor)<<32U) | limb->control,
            (std::uint64_t(limb->header)<<32U) | limb->vertices,
            owner->camera};
  const PresentationModelIdentity *geometry = nullptr;
  for (const auto &model : scene.models) {
    if (model.actor != owner->actor || model.lifetime != owner->lifetime ||
        source < model.vertices || (source - model.vertices) % 10U) continue;
    const auto first = (source - model.vertices) / 10U;
    if (first >= model.vertex_count || count > model.vertex_count - first) continue;
    if (geometry) return {};
    geometry = &model;
  }
  // A custom-printed actor (e.g. Mizar's shock sphere) draws static vertex
  // batches outside any model. Its exact emitted matrix, live actor and pose
  // product are already verified, so the actor's own custom matrix keys every
  // batch drawn under it: one key per actor lifetime and camera, so batches of
  // the same draw never conflict. The same holds for an actor with no model
  // instances at all drawing under its own verified camPushModelMtx matrix
  // (US LightBeam: the purple shards Mizar's eye beam throws along the
  // floor, 4- and 8-vertex batches). An actor that has model instances still
  // needs a geometry match, so a stray batch never borrows its model key; so
  // does an actor with limb or glass identities, whose exact ranges decide.
  const auto same_owner = [&](const auto& item) {
    return item.actor == owner->actor && item.lifetime == owner->lifetime;
  };
  const bool modelless = std::none_of(scene.models.begin(), scene.models.end(), same_owner) &&
      std::none_of(scene.limbs.begin(), scene.limbs.end(), same_owner) &&
      std::none_of(scene.glass.begin(), scene.glass.end(), same_owner);
  if (!geometry && (owner->custom || modelless))
    return {owner->lifetime, std::uint64_t(owner->actor) << 32U,
            (std::uint64_t(owner->sub_id) << 32U) | 0x43555354U, owner->camera};
  if (!geometry) return {};
  return {owner->lifetime, (std::uint64_t(owner->actor) << 32U) | geometry->instance,
          (std::uint64_t(owner->sub_id) << 32U) | geometry->model, owner->camera};
}
class PresentationGuestView {
public:
  explicit PresentationGuestView(std::span<const std::uint8_t> data)
      : data_(data) {}
  static std::uint32_t physical(std::uint32_t address) {
    return address & 0x00FFFFFFU;
  }
  bool valid(std::uint32_t address, std::size_t size) const {
    const auto p = physical(address);
    const auto segment = address & 0xFF000000U;
    return (segment == 0U || segment == 0x80000000U ||
            segment == 0xA0000000U) &&
           p != 0U && p <= data_.size() && size <= data_.size() - p;
  }
  std::uint8_t u8(std::uint32_t address) const {
    const auto offset = physical(address) ^ 3U;
    return valid(address, 1) && offset < data_.size() ? data_[offset] : 0;
  }
  std::uint16_t u16(std::uint32_t address) const {
    return static_cast<std::uint16_t>(valid(address, 2)
               ? (std::uint16_t(u8(address)) << 8U) | u8(address + 1U)
               : 0);
  }
  std::uint32_t u32(std::uint32_t address) const {
    if (!valid(address, 4) || (address & 3U))
      return 0;
    std::uint32_t word = 0;
    std::memcpy(&word, data_.data() + physical(address), 4);
    return word;
  }

private:
  std::span<const std::uint8_t> data_;
};
// modMakeLimbModel emits two linear lists with absolute vertex DMA addresses.
// Reject malformed/unterminated lists, branches, matrix/segment/offset changes,
// and vertices outside the bounded baked stream. Material counted calls (07)
// do not contain geometry. Opaque/transparent lists may name the same ranges.
inline std::vector<std::array<std::uint32_t,2>> presentation_limb_ranges(
    const PresentationGuestView& ram, std::uint32_t vertices,
    const std::array<std::uint32_t,2>& lists) {
  std::vector<std::array<std::uint32_t,2>> ranges;
  if (!ram.valid(vertices,10U)) return {};
  const auto base = PresentationGuestView::physical(vertices);
  for (const auto list : lists) {
    if ((list&7U) || !ram.valid(list,8U)) return {};
    bool ended=false;
    for (std::uint32_t i=0;i<1024U;++i) {
      if (list>UINT32_MAX-i*8U || !ram.valid(list+i*8U,8U)) return {};
      const auto word=ram.u32(list+i*8U), address=ram.u32(list+i*8U+4U);
      const auto op=word>>24U;
      if (op==0xB8U) {ended=true;break;}
      if (op==0x06U || op==0x02U || op==0xBFU || op==0xBCU) return {};
      if (op!=0x04U) continue;
      const auto count=(word>>19U)&0x1FU;
      const auto source=PresentationGuestView::physical(address);
      if (!count || !ram.valid(address,count*10U) || source<base ||
          (source-base)%10U || source-base>81920U-count*10U) return {};
      ranges.push_back({source,count});
      if (ranges.size()>512U) return {};
    }
    if (!ended) return {};
  }
  std::sort(ranges.begin(),ranges.end());
  ranges.erase(std::unique(ranges.begin(),ranges.end()),ranges.end());
  return ranges;
}
class PresentationIdentityTracker {
  RendererGameLayout layout_;
public:
  explicit PresentationIdentityTracker(const RendererGameLayout& layout):layout_(layout) {}
  // The target overlay calls the normal matrix builder for the four center triangles.
  // Keep the native matrix bytes so a reused display-list arena cannot own the sight.
  void aim_sight(std::span<const std::uint8_t> data,std::uint32_t matrix,std::uint32_t vertices,
                 std::uint32_t triangles,std::uint32_t player,std::uint32_t weapon,std::uint64_t tick,
                 std::uint64_t draw_serial=0) {
    const PresentationGuestView ram(data);
    level(ram.u32(layout_.level));
    if (!ram.valid(matrix,64) || (matrix&7U)) return;
    const auto address=PresentationGuestView::physical(matrix);
    auto& entry=aim_sights_[address];
    entry.owner={address,vertices,triangles,player,weapon,level_,draw_serial};
    entry.tick=tick;
    for (unsigned i=0;i<16;++i) entry.words[i]=ram.u32(matrix+i*4U);
  }
  void retire(std::uint32_t actor) {
    actors_.erase(actor);
    for(auto it=shadows_.begin();it!=shadows_.end();)
      if(it->second.identity.actor==actor)it=shadows_.erase(it);else ++it;
    for(auto it=shadow_lifetimes_.begin();it!=shadow_lifetimes_.end();)
      if(it->first[0]==actor)it=shadow_lifetimes_.erase(it);else ++it;
    for(auto it=reflections_.begin();it!=reflections_.end();)
      if(it->second.identity.actor==actor)it=reflections_.erase(it);else ++it;
    if(sky_actor_==actor){sky_actor_=0;sky_lifetime_={};}
    for(auto it=tracers_.begin();it!=tracers_.end();)
      if(it->second.identity.actor==actor)it=tracers_.erase(it);else ++it;
    for (auto it = rigids_.begin(); it != rigids_.end();)
      if (it->second.actor == actor) it = rigids_.erase(it); else ++it;
    for (auto it = sprites_.begin(); it != sprites_.end();)
      if (it->second.actor == actor)
        it = sprites_.erase(it);
      else
        ++it;
  }
  // US particle slots are 0x78 bytes. Allocation/free hooks distinguish
  // immediate slot reuse even when it occurs between two captured scenes.
  void particle_retire(std::uint32_t particle) {
    particle = PresentationGuestView::physical(particle);
    particles_.erase(particle);
    particle_emitters_.erase(particle);
    for (auto it = particle_sprites_.begin(); it != particle_sprites_.end();)
      if (it->second.particle == particle)
        it = particle_sprites_.erase(it);
      else
        ++it;
  }
  void particles_clear() {
    particles_.clear();
    particle_sprites_.clear();
    particle_emitters_.clear();
  }
  // emitter: partAllocate's sixth argument, the actor that spawned the
  // particle (US Mizar fight: MineFragment rocks, MizarBoss, MizarEyeBeam).
  void particle_allocate(std::span<const std::uint8_t> data,
                         std::uint32_t particle, std::uint32_t emitter = 0) {
    const PresentationGuestView ram(data);
    level(ram.u32(layout_.level));
    particle_retire(particle);
    if (!ram.valid(particle, 0x78U) || ram.u16(particle + 0x2CU) != 2U)
      return;
    if (particles_.size() >= 4096U)
      particles_clear();
    const auto physical = PresentationGuestView::physical(particle);
    particles_[physical] = ++serial_;
    if (emitter && !(emitter & 3U) && ram.valid(emitter, 0xA1U))
      particle_emitters_[physical] = {emitter, serial_};
  }
  // Only the verified partDraw billboard caller uses this layout. Particle
  // asset ownership is independent of nearby pickup actors and their assets.
  void particle_sprite(std::span<const std::uint8_t> data,
                       std::uint32_t output_pointer, std::uint32_t particle,
                       std::uint32_t asset, std::uint64_t tick) {
    const PresentationGuestView ram(data);
    level(ram.u32(layout_.level));
    const auto address = ram.u32(output_pointer);
    const auto physical = PresentationGuestView::physical(particle);
    const auto live = particles_.find(physical);
    if (live == particles_.end() || !ram.valid(address, 10) ||
        !ram.valid(particle, 0x78U) || ram.u16(particle + 0x2CU) != 2U ||
        !asset || ram.u32(particle + 0x4CU) != asset)
      return;
    if (particle_sprites_.size() >= 4096U)
      particle_sprites_.clear();
    particle_sprites_[PresentationGuestView::physical(address)] =
        {physical, asset, live->second, tick};
  }
  // camDoSprite emits one world-space anchor at *a2 for the actor in a3.
  // Record addresses only; capture binds them to the actor's live lifetime.
  void sprite(std::span<const std::uint8_t> data, std::uint32_t output_pointer,
              std::uint32_t actor, std::uint32_t asset, std::uint64_t tick) {
    const PresentationGuestView ram(data);
    level(ram.u32(layout_.level));
    const auto address = ram.u32(output_pointer);
    if (!ram.valid(address, 10) || !ram.valid(actor, 0xA1U))
      return;
    if (sprites_.size() >= 4096U)
      sprites_.clear();
    sprites_[PresentationGuestView::physical(address)] = {
        actor, asset, ram.u32(actor + layout_.actor_header), ram.u32(actor + layout_.actor_models), tick};
  }
  // Qualified regionidDraw sorts 20 persistent sparkle slots by distance, then
  // calls camDoSprite with a temporary ObjectTransform on its stack. The
  // sorted slot, not draw order or that temporary address, owns the sprite.
  void region_sprite(std::span<const std::uint8_t> data,
      std::uint32_t output_pointer, std::uint32_t actor,
      std::uint32_t control, std::uint32_t index, std::uint32_t asset,
      std::uint64_t tick) {
    const PresentationGuestView ram(data);
    level(ram.u32(layout_.level));
    const auto address=ram.u32(output_pointer);
    const auto physical=PresentationGuestView::physical(address);
    sprites_.erase(physical); // Scratch reuse cannot retain a prior owner.
    if(index>=20U || !ram.valid(address,10U) || !ram.valid(actor,0xA1U) ||
       ram.u16(actor+layout_.actor_type)!=136U || ram.u32(actor+layout_.actor_control)!=control ||
       (control&3U) || !ram.valid(control,0x154U) || !ram.u8(control+layout_.regionControl_active))return;
    const auto header=ram.u32(actor+layout_.actor_header);
    const auto assets=ram.u32(header+layout_.objectHeader_assets);
    if(!ram.valid(header,0xB0U) || !ram.valid(assets,4U) ||
       !ram.valid(asset,8U) || ram.u32(assets)!=asset)return;
    if(sprites_.size()>=4096U)sprites_.clear();
    sprites_[physical]={actor,asset,header,ram.u32(actor+layout_.actor_models),tick,index+1U,control};
  }
  // Qualified custom Mizar draws use camDoSpriteDirect: its asset is a3,
  // and its actor remains in the caller's saved register. Bind the completed
  // ten-byte anchor, with distinct effect slots and exact scratch validation.
  void direct_sprite(std::span<const std::uint8_t> data,std::uint32_t anchor,
      std::uint32_t actor,std::uint32_t asset,std::uint32_t asset_index,
      std::uint32_t sub_id,std::uint64_t tick) {
    const PresentationGuestView ram(data);level(ram.u32(layout_.level));
    const auto physical=PresentationGuestView::physical(anchor);
    sprites_.erase(physical);
    if(!ram.valid(anchor,10U) || !ram.valid(actor,0xA1U) ||
       asset_index>1U || sub_id<0x100U || sub_id>0x102U)return;
    const auto header=ram.u32(actor+layout_.actor_header);
    if(!ram.valid(header,0xB0U))return;
    const auto assets=ram.u32(header+layout_.objectHeader_assets);
    if(!ram.valid(assets,(asset_index+1U)*4U) || !ram.valid(asset,8U) ||
       ram.u32(assets+asset_index*4U)!=asset)return;
    if(sprites_.size()>=4096U)sprites_.clear();
    Sprite record{actor,asset,header,ram.u32(actor+layout_.actor_models),tick,
        sub_id,ram.u32(actor+layout_.actor_control)};
    record.direct=true;
    for(unsigned i=0;i<10U;++i)record.anchor[i]=ram.u8(anchor+i);
    sprites_[physical]=record;
  }
  // US camPushModelMtx (0x80041CA0), and module 122 ShirukenPushMtx
  // (0x07A00F38), consume ObjectTransform* in a2 and
  // write a combined model/camera matrix at the entry value of *a1. Observe
  // after it returns. capture() accepts only an exact live actor and unchanged
  // emitted matrix bytes, so unrelated transforms/buffer reuse cannot bind.
  // world_source: a custom draw's own float world matrix (objPrintCustomObject
  // -> mathMtxCatF(world, camera) -> mathMtxF2L, e.g. Mizar's shock sphere),
  // instead of camPushModelMtx's layout_.world_matrix scratch. The same
  // emitted-byte, live-actor and decoder product checks bind it.
  void rigid(std::span<const std::uint8_t> data, std::uint32_t matrix,
             std::uint32_t actor, std::uint64_t tick, std::uint32_t sub_id = 0,
             std::uint32_t world_source = 0) {
    const PresentationGuestView ram(data);
    level(ram.u32(layout_.level));
    const auto physical = PresentationGuestView::physical(matrix);
    rigids_.erase(physical);
    const auto number = ram.u32(layout_.camera_number), mode = ram.u32(layout_.camera_mode);
    const auto world = world_source ? world_source : layout_.world_matrix;
    if (!ram.valid(matrix, 64U) || (matrix & 3U) || !ram.valid(world, 64U) || (world & 3U) ||
        !ram.valid(actor, 0xA1U) || number > 3U) return;
    if (rigids_.size() >= 4096U) rigids_.clear();
    Rigid binding{actor, ram.u32(actor + layout_.actor_header), ram.u32(actor + layout_.actor_models),
                  tick, (std::uint64_t(mode) << 32U) | (number + 1U), {}};
    for (unsigned i = 0; i < 16; ++i) binding.words[i] = ram.u32(matrix + i*4U);
    // US camPushModelMtx constructs model at layout_.world_matrix, concatenates it
    // with view/projection (layout_.view_matrix/layout_.projection_matrix), then emits fixed MVP.
    // Capture before another object reuses these scratch globals. The matrix
    // byte/lifetime checks below and decoder product check bind the operands.
    for (unsigned i=0;i<16;++i) {
      binding.pose.world[i]=std::bit_cast<float>(ram.u32(world+i*4U));
      binding.pose.view[i]=std::bit_cast<float>(ram.u32(layout_.view_matrix+i*4U));
      binding.pose.projection[i]=std::bit_cast<float>(ram.u32(layout_.projection_matrix+i*4U));
    }
    binding.sub_id = sub_id;
    binding.custom = world_source != 0U;
    rigids_[physical] = binding;
  }
  // (previous - current) actor position, through view*projection, as a
  // clip-space row offset. properties+0x0C..0x14 is the position before this
  // update's movement (spawn point on the first update). Bounded; finite only.
  bool actor_birth_clip(const PresentationGuestView& ram, std::uint32_t actor,
                        std::array<float,4>& clip) const {
    clip={};
    const auto properties=ram.u32(actor+layout_.actor_properties);
    if(!ram.valid(actor,0xA1U) || (properties&3U) || !ram.valid(properties,0x18U))return false;
    std::array<double,3> offset{};double distance2=0;
    for(unsigned c=0;c<3;++c) {
      const float current=std::bit_cast<float>(ram.u32(actor+(c==0?layout_.actor_x:c==1?layout_.actor_y:layout_.actor_z)));
      const float previous=std::bit_cast<float>(ram.u32(properties+0x0CU+c*4U));
      if(!std::isfinite(current) || !std::isfinite(previous))return false;
      offset[c]=double(previous)-current;distance2+=offset[c]*offset[c];
    }
    if(distance2>256.0*256.0)return false;
    return world_offset_clip(ram,offset,clip);
  }
  // A world-space offset through the current view*projection, as a clip row.
  bool world_offset_clip(const PresentationGuestView& ram, const std::array<double,3>& offset,
                         std::array<float,4>& clip) const {
    clip={};
    std::array<double,16> view{},projection{};
    for(unsigned i=0;i<16;++i) {
      view[i]=std::bit_cast<float>(ram.u32(layout_.view_matrix+i*4U));
      projection[i]=std::bit_cast<float>(ram.u32(layout_.projection_matrix+i*4U));
      if(!std::isfinite(view[i]) || !std::isfinite(projection[i]))return false;
    }
    for(unsigned col=0;col<4;++col) {
      double value=0;
      for(unsigned row=0;row<3;++row) {
        double vp=0;
        for(unsigned k=0;k<4;++k)vp+=view[row*4+k]*projection[k*4+col];
        value+=offset[row]*vp;
      }
      clip[col]=static_cast<float>(value);
      if(!std::isfinite(clip[col]))return false;
    }
    return true;
  }
  // Observe verified objPrintCustomObject and custom Mizar eye-beam callers,
  // after exactly four native vertices and their projection DMA are emitted.
  void tracer(std::span<const std::uint8_t> data, std::uint32_t actor,
              std::uint32_t vertices, std::uint32_t matrix, std::uint64_t tick) {
    const PresentationGuestView ram(data);
    level(ram.u32(layout_.level));
    vertices=PresentationGuestView::physical(vertices);
    matrix=PresentationGuestView::physical(matrix);
    tracers_.erase(vertices);
    const auto number=ram.u32(layout_.camera_number), mode=ram.u32(layout_.camera_mode);
    if(!ram.valid(actor,0xA1U) || !ram.valid(vertices,40U) ||
       !ram.valid(matrix,64U) || (matrix&3U) || (vertices&1U) || number>3U)
      return;
    const auto control=ram.u32(actor+layout_.actor_control);
    if(!control || !ram.valid(control,0x20U))return;
    if(tracers_.size()>=1024U)tracers_.clear();
    Tracer record{};
    record.tick=tick;record.models=ram.u32(actor+layout_.actor_models);
    record.identity.actor=actor;record.identity.control=control;
    record.identity.header=ram.u32(actor+layout_.actor_header);
    record.identity.vertices=vertices;record.identity.matrix=matrix;
    record.identity.camera=(std::uint64_t(mode)<<32U)|(number+1U);
    // properties+0x0C..0x14 holds the actor's position before this update's
    // movement (US Mizar fireballs, rocks and eye beams: equal to the prior
    // update's position in every consecutive pair; on the first update, the
    // spawn point). Bound the step; anything else gives no birth endpoint.
    if(const auto properties=ram.u32(actor+layout_.actor_properties);
       !(properties&3U) && ram.valid(properties,0x18U)) {
      double distance2=0;bool finite=true;
      for(unsigned c=0;c<3;++c) {
        const float current=std::bit_cast<float>(ram.u32(actor+(c==0?layout_.actor_x:c==1?layout_.actor_y:layout_.actor_z)));
        const float previous=std::bit_cast<float>(ram.u32(properties+0x0CU+c*4U));
        const float delta=previous-current;
        finite=finite && std::isfinite(current) && std::isfinite(previous) && std::isfinite(delta);
        record.identity.previous_offset[c]=delta;distance2+=double(delta)*delta;
      }
      record.identity.previous_offset_valid=finite && distance2<=256.0*256.0;
    }
    // Native corners are decoded back into world space before presentation.
    // The remaining camera pose has an identity world transform.
    record.identity.pose.world={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    for(unsigned i=0;i<40U;++i)record.vertices[i]=ram.u8(vertices+i);
    for(unsigned i=0;i<16U;++i) {
      record.matrix[i]=ram.u32(matrix+i*4U);
      record.identity.pose.view[i]=std::bit_cast<float>(ram.u32(layout_.view_matrix+i*4U));
      record.identity.pose.projection[i]=std::bit_cast<float>(ram.u32(layout_.projection_matrix+i*4U));
    }
    tracers_[vertices]=record;
  }
  // US shadow projection clips each receiver triangle, then packs all
  // resulting polygons into alternating shared DMA buffers. Observe the
  // original triangle before clipping overwrites its stack scratch storage.
  void shadow_begin(std::span<const std::uint8_t> data) {
    level(PresentationGuestView(data).u32(layout_.level));shadow_clips_.clear();
  }
  std::optional<ShadowClipGeometry> shadow_clip(std::span<const std::uint8_t> data,
      std::uint32_t descriptor, std::uint32_t points, unsigned count,
      std::uint32_t projector, unsigned sides) const {
    const PresentationGuestView ram(data);
    if(count!=3U || sides!=4U || !ram.valid(points,48U) ||
       !ram.valid(projector,32U) || !ram.valid(descriptor,12U))return {};
    ShadowClipGeometry clip;
    for(unsigned i=0;i<3;++i)for(unsigned j:{0U,2U})
      clip.receiver[i][j]=std::bit_cast<float>(ram.u32(points+i*16U+j*4U));
    for(unsigned i=0;i<4;++i)for(unsigned j=0;j<2;++j) {
      clip.projector[i][j]=std::bit_cast<float>(ram.u32(projector+i*8U+j*4U));
      if(!std::isfinite(clip.projector[i][j]))return {};
    }
    clip.receiver_key=shadow_receiver_key(clip,ram.u32(descriptor+8U));
    if(!clip.receiver_key)return {};
    return clip;
  }
  void shadow_clipped(std::span<const std::uint8_t> data,
      const ShadowClipGeometry& clip,unsigned count) {
    const PresentationGuestView ram(data);
    const auto polygon=ram.u32(layout_.shadow_polygon_count);
    if(count>=3U && count<=8U && polygon<256U)shadow_clips_[polygon]=clip;
  }
  std::size_t shadow_record_count(std::uint32_t actor) const {
    return static_cast<std::size_t>(std::count_if(shadows_.begin(),shadows_.end(),[&](const auto& r){return r.second.identity.actor==actor;}));
  }
  void shadow(std::span<const std::uint8_t> data,std::uint32_t descriptor,
      std::uint32_t control,std::uint32_t light,std::uint32_t first,
      std::uint64_t tick) {
    const PresentationGuestView ram(data);
    level(ram.u32(layout_.level));
    const auto actor=ram.u32(descriptor),base=ram.u32(layout_.shadow_vertices);
    const auto last=ram.u32(layout_.shadow_batches),polygons=ram.u32(layout_.shadow_polygon_count);
    if(last<first || last-first>256U || polygons>256U || (base&1U) ||
       first>10000U || !ram.valid(base,static_cast<std::size_t>(last)*10U) ||
       !ram.valid(actor,0xA1U) || !ram.valid(control,0x10U))return;
    // Reused vertex bytes must never retain another actor's provenance.
    const auto begin=PresentationGuestView::physical(base)+first*10U,end=begin+(last-first)*10U;
    for(auto it=shadows_.begin();it!=shadows_.end();) {
      const auto a=it->first;const auto b=a+it->second.bytes.size();
      if(a<end && begin<b)it=shadows_.erase(it);else ++it;
    }
    unsigned cursor=first;
    for(unsigned i=0;i<polygons;++i) {
      const auto polygon=layout_.shadow_polygons+i*12U;
      const auto count=ram.u8(polygon),flags=ram.u8(polygon+1U);
      if(count<3U || count>8U || cursor>last || count>last-cursor)return;
      const auto found=shadow_clips_.find(i);
      {
        Shadow record;
        record.tick=tick;record.header=ram.u32(actor+layout_.actor_header);record.models=ram.u32(actor+layout_.actor_models);
        record.control=control;
        auto& id=record.identity;
        id.actor=actor;id.vertices=PresentationGuestView::physical(base)+cursor*10U;
        id.opacity=float(ram.u8(id.vertices+9U))/255.0f;
        id.texture=ram.u32(descriptor+4U);
        id.receiver=found!=shadow_clips_.end()?found->second.receiver_key:0;
        id.receiver_lift=std::bit_cast<float>(ram.u32(descriptor+0x14U));
        id.projection=(std::uint64_t(control)<<32U)|light;
        // US objPrint dispatches header+0x1E == 1 to the sprite renderer
        // (0x8000DEA0..0x8000DED8). These actors have no model instances.
        // shadowProject uses control.scale * 10 for the horizontal extent
        // (0x8001E288..0x8001E2AC). Sprite objects have no volumetric mesh:
        // Enhanced defines a spherical shadow proxy at the native sprite origin,
        // with that authored footprint radius. Header+0x6C/+0x6E are receiver
        // search limits, NOT caster dimensions; they must not shape this proxy.
        // Custom-drawn effect actors whose header declares no model instances
        // (US Mizar eye-beam craters, behavior 113) cast an original shadow but
        // have no mesh either; the same authored-footprint proxy is their only
        // caster, so Enhanced shades them instead of omitting it (GH-064).
        // Their actor+models word aliases the control block, so the header's
        // model count, not that pointer, decides.
        const bool sprite_render=ram.valid(record.header,0x70U) &&
            ram.u8(record.header+layout_.header_renderKind)==1U &&
            (ram.u8(control+layout_.shadowControl_flags)&4U);
        const bool modelless=ram.valid(record.header,0x20U) &&
            ram.u8(record.header+layout_.header_modelCount)==0U;
        if(sprite_render || modelless) {
          auto& proxy=id.sprite_caster;proxy.actor=actor;proxy.projection=id.projection;
          for(unsigned c=0;c<3U;++c)proxy.current[c]=std::bit_cast<float>(ram.u32(actor+layout_.actor_x+c*4U));
          proxy.current[3]=std::bit_cast<float>(ram.u32(control+layout_.shadowControl_scale))*10.0f;
          proxy.vertical=proxy.current[3];
          proxy.previous=proxy.current;proxy.previous_vertical=proxy.vertical;
          proxy.valid=proxy.vertical>0.0f && proxy.vertical<10000.0f &&
              proxy.current[3]>0.0f && proxy.current[3]<10000.0f;
          for(const auto x:proxy.current)proxy.valid=proxy.valid&&std::isfinite(x)&&std::abs(x)<1000000.0f;
        }
        id.light_valid=!light||ram.valid(light,6U);
        if(light&&id.light_valid)id.light_shear=shadow_light_shear(ram.u16(light),ram.u16(light+2U));
        bool valid=found!=shadow_clips_.end();
        for(unsigned v=0;v<count;++v) {
          const auto index=ram.u8(polygon+2U+v);
          const auto point=(flags&(1U<<v))?layout_.shadow_clipped+index*32U:layout_.shadow_unclipped+index*16U;
          std::array<float,3> position{};
          for(unsigned c=0;c<3;++c)position[c]=std::bit_cast<float>(ram.u32(point+c*4U));
          const auto corner=found!=shadow_clips_.end()?shadow_corner_identity(found->second,position):0U;
          id.corners.push_back(corner);valid=valid && corner!=0;
          id.uv_positions.push_back({position[0],position[2]});
          const auto vertex=base+(cursor+v)*10U;
          const std::array<float,3> packed{
              static_cast<float>(static_cast<std::int16_t>(ram.u16(vertex))),
              static_cast<float>(static_cast<std::int16_t>(ram.u16(vertex+2U))),
              static_cast<float>(static_cast<std::int16_t>(ram.u16(vertex+4U)))};
          const auto precise=shadow_precise_position(position,
              std::bit_cast<float>(ram.u32(descriptor+0x14U)),packed);
          id.precise_positions.push_back(precise.value_or(packed));
        }
        id.history_valid=valid;
        record.bytes.resize(count*10U);
        for(unsigned b=0;b<record.bytes.size();++b)record.bytes[b]=ram.u8(id.vertices+b);
        shadows_[id.vertices]=std::move(record);
      }
      cursor+=count;
    }
  }
  // Observe the pinned US realReflectPrint skeletal conversion after it
  // emits fixed output. The inverse actor and mirrored actor operands still
  // live in that call's stack frame. No simulation bytes are changed.
  void reflection(std::span<const std::uint8_t> data, std::uint32_t matrix,
      std::uint32_t actor, std::uint32_t inverse_actor,
      std::uint32_t mirrored_actor, std::uint64_t tick) {
    const PresentationGuestView ram(data);
    level(ram.u32(layout_.level));
    const auto physical=PresentationGuestView::physical(matrix);
    reflections_.erase(physical);
    const auto number=ram.u32(layout_.camera_number), mode=ram.u32(layout_.camera_mode);
    if(number>3U || (matrix&3U) || (inverse_actor&3U) || (mirrored_actor&3U) ||
       !ram.valid(matrix,64U) || !ram.valid(inverse_actor,64U) ||
       !ram.valid(mirrored_actor,64U) || !ram.valid(actor,0xA1U))return;
    if(reflections_.size()>=4096U)reflections_.clear();
    Reflection record{};
    record.header=ram.u32(actor+layout_.actor_header);record.models=ram.u32(actor+layout_.actor_models);record.tick=tick;
    auto& id=record.identity;id.matrix=physical;id.actor=actor;
    id.camera.identity=0x5246000000000000ULL | (std::uint64_t(mode)<<32U) | (number+1U);
    id.camera.generation=camera_generation_;id.camera.pose_valid=true;
    id.camera.pose.world={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    std::array<float,16> inverse{},mirrored{};
    for(unsigned i=0;i<16U;++i) {
      record.words[i]=ram.u32(matrix+i*4U);
      inverse[i]=std::bit_cast<float>(ram.u32(inverse_actor+i*4U));
      mirrored[i]=std::bit_cast<float>(ram.u32(mirrored_actor+i*4U));
      id.camera.pose.view[i]=std::bit_cast<float>(ram.u32(layout_.view_matrix+i*4U));
      id.camera.pose.projection[i]=std::bit_cast<float>(ram.u32(layout_.projection_matrix+i*4U));
    }
    // Preserve the guest's single-precision multiply/add grouping.
    for(unsigned row=0;row<4U;++row)for(unsigned col=0;col<4U;++col) {
      const volatile float t0=inverse[row*4]*mirrored[col],
          t1=inverse[row*4+1]*mirrored[4+col],
          t2=inverse[row*4+2]*mirrored[8+col],
          t3=inverse[row*4+3]*mirrored[12+col];
      const volatile float left=t1+t2,right=t0+t3;
      id.adjustment[row*4+col]=left+right;
    }
    reflections_[physical]=record;
  }
  // camSetProjMtx writes one camera MVP at *a1 and emits its DMA command.
  // Observe before the guest call; bind the record to the eventual task copy.
  void camera(std::span<const std::uint8_t> data, std::uint32_t output_pointer,
              std::uint64_t tick) {
    const PresentationGuestView ram(data);
    level(ram.u32(layout_.level));
    const auto number = ram.u32(layout_.camera_number), mode = ram.u32(layout_.camera_mode);
    const auto address = ram.u32(output_pointer);
    if (number > 3U || !ram.valid(address, 64))
      return;
    if (cameras_.size() >= 256U)
      cameras_.clear();
    cameras_[PresentationGuestView::physical(address)] = {
        (std::uint64_t(mode) << 32U) | (number + 1U), tick};
  }
  // Capture camera operands after camSetProjMtx emits the fixed matrix, before
  // another object reuses the guest scratch matrices. Bind to exact bytes.
  void camera_completed(std::span<const std::uint8_t> data,
                        std::uint32_t matrix, std::uint64_t tick) {
    const PresentationGuestView ram(data);
    const auto found=cameras_.find(PresentationGuestView::physical(matrix));
    if (found==cameras_.end() || !ram.valid(matrix,64U) || (matrix&3U)) return;
    auto& camera=found->second;
    camera.tick=tick;
    camera.pose.world={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    for (unsigned i=0;i<16;++i) {
      camera.words[i]=ram.u32(matrix+i*4U);
      camera.pose.view[i]=std::bit_cast<float>(ram.u32(layout_.view_matrix+i*4U));
      camera.pose.projection[i]=std::bit_cast<float>(ram.u32(layout_.projection_matrix+i*4U));
    }
    camera.pose_valid=true;
  }
  PresentationSceneIdentity capture(std::span<const std::uint8_t> data,
                                    std::uint64_t tick) {
    return capture(data,tick,[](std::uint32_t address) { return address; });
  }
  template<class ResolveGraphicsAddress>
  PresentationSceneIdentity capture(std::span<const std::uint8_t> data,
                                    std::uint64_t tick,
                                    ResolveGraphicsAddress&& resolve_graphics_address) {
    const PresentationGuestView ram(data);
    level(ram.u32(layout_.level));
    PresentationSceneIdentity result;
    for (auto it=aim_sights_.begin();it!=aim_sights_.end();) {
      const auto& entry=it->second;
      if (entry.tick>tick || tick-entry.tick>6U) {it=aim_sights_.erase(it);continue;}
      bool unchanged=true;
      for (unsigned i=0;i<16 && unchanged;++i)
        unchanged=ram.u32(it->first+i*4U)==entry.words[i];
      if (unchanged) {
        auto owner=entry.owner;
        owner.vertices=resolve_graphics_address(owner.vertices);
        owner.triangles=resolve_graphics_address(owner.triangles);
        if (ram.valid(owner.vertices,120) && ram.valid(owner.triangles,64)) {
          owner.vertices=PresentationGuestView::physical(owner.vertices);
          owner.triangles=PresentationGuestView::physical(owner.triangles);
          result.aim_sights.push_back(owner);
        }
      }
      ++it;
    }
    for (auto it = cameras_.begin(); it != cameras_.end();) {
      if (tick < it->second.tick || tick - it->second.tick > 6U)
        it = cameras_.erase(it);
      else {
        bool unchanged=it->second.pose_valid;
        for(unsigned i=0;i<16 && unchanged;++i)
          unchanged=ram.u32(it->first+i*4U)==it->second.words[i];
        result.cameras.push_back({it->first,it->second.identity,camera_generation_,
                                  it->second.pose,unchanged,std::nullopt});
        ++it;
      }
    }
    const auto list = ram.u32(layout_.objects), count = ram.u32(layout_.object_count);
    std::vector<std::uint32_t> scene_actors;
    if (count <= 256U && ram.valid(list, count * 4U))
      for (std::uint32_t i=0;i<count;++i) scene_actors.push_back(ram.u32(list+i*4U));
    // The repeated name-entry key object lives outside the world object list.
    // Its qualified global binds the ordinary model/vertex ownership; each
    // native key draw additionally supplies its own rigid sub-identity.
    // Leaving the screen retires this allocation lifetime.
    const auto keyboard_actor = layout_.frontend_mode && layout_.keyboard_key_actor &&
        ram.valid(layout_.frontend_mode,1U) && ram.u8(layout_.frontend_mode)==24U &&
        ram.valid(layout_.keyboard_key_actor,4U) ? ram.u32(layout_.keyboard_key_actor) : 0U;
    if (keyboard_actor) scene_actors.push_back(keyboard_actor);
    std::map<std::uint32_t, Lifetime> live;
    for (const auto actor:scene_actors) {
      if (!ram.valid(actor, 0xA1U) || ram.u8(actor + layout_.actor_deleted) != 0U ||
          live.contains(actor))
        continue;
      const auto header = ram.u32(actor + layout_.actor_header),
                 models = ram.u32(actor + layout_.actor_models);
      const auto model_count = ram.u8(header + layout_.header_modelCount);
      // KeyboardKeys contains the letter and keyboard variants (51 in PAL).
      // Its native signed-byte model count exceeds the gameplay-only cap.
      const auto model_limit = actor == keyboard_actor ? 127U : 16U;
      if (!ram.valid(header, 0x20U) || model_count > model_limit ||
          (model_count != 0U && !ram.valid(models, model_count * 4U)))
        continue;
      auto old = actors_.find(actor);
      const auto serial = old != actors_.end() &&
                                  old->second.header == header &&
                                  old->second.models == models
                              ? old->second.serial
                              : ++serial_;
      live[actor] = {serial, header, models};
      if (const auto properties = ram.u32(actor + layout_.actor_properties);
          !(properties & 3U) && ram.valid(properties, 0x18U)) {
        double distance2 = 0; bool finite = true;
        for (unsigned c = 0; c < 3; ++c) {
          const float current = std::bit_cast<float>(ram.u32(actor + (c == 0 ? layout_.actor_x : c == 1 ? layout_.actor_y : layout_.actor_z)));
          const float previous = std::bit_cast<float>(ram.u32(properties + 0x0CU + c * 4U));
          finite = finite && std::isfinite(current) && std::isfinite(previous);
          distance2 += (double(previous) - current) * (double(previous) - current);
        }
        if (finite && std::isfinite(distance2)) result.actor_steps[actor] = static_cast<float>(std::sqrt(distance2));
      }
      // Qualified objPrintCustomObject case 68 calls beamDraw. Its control
      // allocation contains 2 * 80 vertex bytes followed by state at +0xCC.
      // A malformed/disabled beam gets no procedural interpolation identity.
      const auto control=ram.u32(actor+layout_.actor_control);
      if (ram.u16(actor+layout_.actor_type)==64U && model_count==0U &&
          !(control&3U) && ram.valid(control,0x20U)) {
        const auto vertices=ram.u32(control+layout_.limbControl_vertices);
        auto ranges=presentation_limb_ranges(ram,vertices,
            {ram.u32(control+layout_.limbControl_opaqueCommands),ram.u32(control+layout_.limbControl_transparentCommands)});
        if (!ranges.empty())
          result.limbs.push_back({serial,actor,control,header,
              PresentationGuestView::physical(vertices),std::move(ranges)});
      }
      if(ram.u16(actor+layout_.actor_type)==40U && ram.valid(control,0x1DBU) &&
         !(control&3U) && ram.u8(control+layout_.shockwaveControl_bank)<=1U) {
        const auto texture=ram.u32(control+layout_.shockwaveControl_texture);
        if(ram.valid(texture,8U))
          result.shockwaves.push_back({serial,actor,control,header,
              PresentationGuestView::physical(control)+ram.u8(control+layout_.shockwaveControl_bank)*jfg::game::records::shockwave_vertex_bank_stride,texture});
      }
      if (ram.u16(actor+layout_.actor_type)==68U && ram.valid(control,0xD0U) &&
          (control&3U)==0U && ram.u8(control+layout_.beamControl_active)!=0U &&
          ram.u8(control+layout_.beamControl_bank)<=1U) {
        const auto flags=ram.u16(control+layout_.beamControl_flags);
        if (flags && !(flags&~7U))
          result.beams.push_back({serial,actor,control,header,
              PresentationGuestView::physical(control)+ram.u8(control+layout_.beamControl_bank)*jfg::game::records::beam_vertex_bank_stride,flags});
      }
      // The qualified transparent-object dispatcher binds behavior 78 to glassDraw
      // (0x06500DCC). Positive +0x88 selects the intact shared quad at
      // control+0x0C; after shattering it uses a different 120-vertex stream.
      // Restrict this identity to intact glass. Do not interpolate between
      // the pane and shards or across a control/lifetime replacement.
      if (ram.u16(actor + layout_.actor_type) == 78U && ram.valid(control, 0x60U) &&
          (control & 3U) == 0U &&
          std::bit_cast<std::int32_t>(ram.u32(actor + layout_.glassActor_health)) > 0 &&
          ram.u32(actor + layout_.actor_customBank) <= 1U) {
        // Intact quad vertices are a linked overlay constant. Resolve through
        // the renderer's exact overlay materialization map before validation;
        // masking the guest pointer does not locate the copied GPU vertices.
        const auto resolve_block=[&](std::uint32_t address,std::uint32_t bytes) {
          if(address>UINT32_MAX-(bytes-1U))return std::uint32_t{0};
          const auto first=resolve_graphics_address(address);
          const auto last=resolve_graphics_address(address+bytes-1U);
          return first<=UINT32_MAX-(bytes-1U) && last==first+bytes-1U ?
              first : std::uint32_t{0};
        };
        const auto vertices = resolve_block(ram.u32(control + layout_.glassControl_vertices),40U);
        const auto triangles = resolve_block(
            ram.u32(control + (ram.u32(actor + layout_.actor_customBank) ? layout_.glassControl_commands1 : layout_.glassControl_commands0)),32U);
        if (ram.valid(vertices, 40U) && ram.valid(triangles, 32U)) {
          const auto texture=ram.u32(control+layout_.glassControl_texture);
          const std::array<float,2> period=ram.valid(texture,2U) ?
            std::array<float,2>{float(ram.u8(texture)),float(ram.u8(texture+1U))} :
            std::array<float,2>{};
          result.glass.push_back({serial, actor, control, header,
                                 PresentationGuestView::physical(vertices),period});
        }
      }
      for (std::uint32_t j = 0; j < model_count; ++j) {
        const auto instance = ram.u32(models + j * 4U),
                   model = ram.u32(instance+layout_.instance_model);
        if (!ram.valid(instance, 8U) || !ram.valid(model, 0x80U))
          continue;
        const auto bones = ram.u8(model + layout_.model_boneCount);
        const auto vertices = ram.u16(model + layout_.model_vertexCount);
        const auto vertex_base = ram.u32(instance + layout_.instance_vertices);
        const auto p0 = ram.u32(instance + layout_.instance_palette0),
                   p1 = ram.u32(instance + layout_.instance_palette1);
        if (bones > 127U || vertices == 0U || vertices > 8192U ||
            !ram.valid(vertex_base, vertices * 10U))
          continue;
        // Compact LOD instances own vertices but share another instance's
        // palette. Words at +0x10/+0x14 can already be vertex data there.
        const auto source = PresentationGuestView::physical(vertex_base);
        const auto fields = PresentationGuestView::physical(instance) + layout_.instance_palette0;
        const bool inline_vertices =
            source < fields + 8U && source + vertices * 10U > fields;
        const bool palette = !inline_vertices && ram.u8(model + layout_.model_skinned) != 0U &&
                             bones != 0U && ram.valid(p0, bones * 64U) &&
                             ram.valid(p1, bones * 64U);
        result.models.push_back(
            {serial,
             actor,
             instance,
             model,
             {palette ? PresentationGuestView::physical(p0) : 0U,
              palette ? PresentationGuestView::physical(p1) : 0U},
             PresentationGuestView::physical(vertex_base),
             vertices,
             bones,
             ram.u16(actor + layout_.actor_type) == 55U,ram.u16(actor + layout_.actor_type) == 95U});
        // Module 73 animshipDrawThrusters uses the selected instance's bone
        // palette for up to sixteen 12-byte engine entries. fxAllocateCone
        // owns a header, triangle stream and two contiguous vertex buffers;
        // fxDrawCone selects +8/+12 with byte +0x16. Recognize that exact
        // allocation layout, never arbitrary vertices near a model.
        if (palette && ram.u16(actor+layout_.actor_type)==95U &&
            j==ram.u8(actor+layout_.actor_variant) && !(control&3U) && ram.valid(control,192U)) {
          for (std::uint32_t engine=0;engine<16U;++engine) {
            const auto entry=control+engine*12U, cone=ram.u32(entry);
            if (!cone) break;
            const auto joint=ram.u8(entry+11U);
            if (!ram.u8(entry+4U) || joint>=bones || (cone&3U) ||
                !ram.valid(cone,0x28U)) continue;
            const auto sides=ram.u8(cone+0x15U);
            const auto cone_vertices=sides ? sides+1U : 34U;
            const auto triangle_bytes=sides ? sides*16U : 0x280U;
            const auto bytes=0x28U+triangle_bytes+cone_vertices*20U;
            if (sides>30U || ram.u8(cone+0x14U)!=sides+1U ||
                ram.u8(cone+0x16U)>1U || !ram.valid(cone,bytes)) continue;
            const auto first=cone+0x28U+triangle_bytes;
            if (ram.u32(cone+0x10U)!=cone+0x28U ||
                ram.u32(cone+8U)!=first || ram.u32(cone+12U)!=first+cone_vertices*10U)
              continue;
            result.cones.push_back({serial,actor,instance,control,cone,
                {PresentationGuestView::physical(first),
                 PresentationGuestView::physical(first+cone_vertices*10U)},cone_vertices,joint});
          }
        }
      }
    }
    actors_ = std::move(live);
    for(auto it=shadows_.begin();it!=shadows_.end();) {
      auto& record=it->second;auto& id=record.identity;
      const auto actor=actors_.find(id.actor);
      bool unchanged=true;
      for(unsigned i=0;i<record.bytes.size() && unchanged;++i)
        unchanged=ram.u8(id.vertices+i)==record.bytes[i];
      if(tick<record.tick || tick-record.tick>6U || !unchanged || actor==actors_.end() ||
         actor->second.header!=record.header || actor->second.models!=record.models) {
        it=shadows_.erase(it);continue;
      }
      const std::array<std::uint64_t,3> key{id.actor,id.projection,id.receiver};
      auto& lifetime=shadow_lifetimes_[key];
      if(lifetime.actor!=actor->second.serial)lifetime={actor->second.serial,++serial_,tick};
      lifetime.tick=tick;id.lifetime=lifetime.serial;
      id.sprite_caster.lifetime=actor->second.serial;
      result.shadows.push_back(id);++it;
    }
    for(auto it=shadow_lifetimes_.begin();it!=shadow_lifetimes_.end();)
      if(tick<it->second.tick || tick-it->second.tick>6U)it=shadow_lifetimes_.erase(it);else ++it;
    for(auto it=reflections_.begin();it!=reflections_.end();) {
      const auto& record=it->second;const auto actor=actors_.find(record.identity.actor);
      bool unchanged=true;
      for(unsigned i=0;i<16U;++i)unchanged=unchanged && ram.u32(it->first+i*4U)==record.words[i];
      if(tick<record.tick || tick-record.tick>6U || !unchanged || actor==actors_.end() ||
         actor->second.header!=record.header || actor->second.models!=record.models)
        it=reflections_.erase(it);
      else {
        auto retained=record.identity;retained.lifetime=actor->second.serial;
        result.reflections.push_back(retained);++it;
      }
    }

    for(auto it=tracers_.begin();it!=tracers_.end();) {
      const auto& record=it->second;const auto& id=record.identity;
      const auto actor=actors_.find(id.actor);
      bool bytes_match=true;
      for(unsigned i=0;i<40U;++i)bytes_match=bytes_match && ram.u8(id.vertices+i)==record.vertices[i];
      for(unsigned i=0;i<16U;++i)bytes_match=bytes_match && ram.u32(id.matrix+i*4U)==record.matrix[i];
      if(tick<record.tick || tick-record.tick>6U || !bytes_match ||
         actor==actors_.end() || actor->second.header!=id.header ||
         actor->second.models!=record.models || ram.u32(id.actor+layout_.actor_control)!=id.control)
        it=tracers_.erase(it);
      else {
        auto retained=id;retained.lifetime=actor->second.serial;
        result.tracers.push_back(retained);++it;
      }
    }
    const auto sky=ram.u32(layout_.sky_actor);
    const auto sky_header=ram.u32(sky+0x40U),sky_models=ram.u32(sky+0x6CU);
    const auto sky_count=ram.u8(sky_header+layout_.header_modelCount);
    const bool sky_live=ram.valid(sky,0xA4U) && ram.valid(sky_header,0x20U) &&
        sky_count>0U && sky_count<=16U && ram.valid(sky_models,sky_count*4U);
    if(!sky_live){sky_actor_=0;sky_lifetime_={};}
    else if(sky_actor_!=sky || sky_lifetime_.header!=sky_header || sky_lifetime_.models!=sky_models) {
      sky_actor_=sky;sky_lifetime_={++serial_,sky_header,sky_models};
    }
    for (auto it = rigids_.begin(); it != rigids_.end();) {
      const auto &rigid = it->second;
      const auto actor = actors_.find(rigid.actor);
      bool bytes_match = true;
      for (unsigned i = 0; i < 16; ++i)
        bytes_match = bytes_match && ram.u32(it->first + i*4U) == rigid.words[i];
      // The sky is drawn before ordinary actors and follows a separate
      // allocation. Bind its exact emitted transform, not whichever triangle
      // happens to remain in front of the camera this frame. Folding its model
      // transform into the view lets the standard owned-camera continuity/cut
      // checks apply without weakening arbitrary near-plane geometry guards.
      if(sky_live && rigid.actor==sky_actor_ && rigid.header==sky_lifetime_.header &&
         rigid.models==sky_lifetime_.models && tick>=rigid.tick && tick-rigid.tick<=6U && bytes_match) {
        auto pose=rigid.pose;
        pose.world={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
        for(unsigned row=0;row<4;++row)for(unsigned col=0;col<4;++col) {
          const auto& a=rigid.pose.world;const auto& b=rigid.pose.view;
          const volatile float t0=a[row*4]*b[col],t1=a[row*4+1]*b[4+col],
              t2=a[row*4+2]*b[8+col],t3=a[row*4+3]*b[12+col];
          const volatile float left=t1+t2,right=t0+t3;pose.view[row*4+col]=left+right;
        }
        result.cameras.push_back({it->first,0x534B590000000000ULL|rigid.camera,
                                  sky_lifetime_.serial,rigid.pose,true,pose});
        ++it;continue;
      }
      if (tick < rigid.tick || tick - rigid.tick > 6U || !bytes_match ||
          actor == actors_.end() || actor->second.header != rigid.header ||
          actor->second.models != rigid.models) it = rigids_.erase(it);
      else {
        PresentationRigidIdentity id{it->first, rigid.actor, actor->second.serial, rigid.camera, rigid.pose, rigid.sub_id, rigid.custom};
        id.birth_valid = actor_birth_clip(ram, rigid.actor, id.birth_clip);
        result.rigids.push_back(id);
        ++it;
      }
    }
    for (auto it = sprites_.begin(); it != sprites_.end();) {
      const auto &sprite = it->second;
      const auto actor = actors_.find(sprite.actor);
      if (tick < sprite.tick || tick - sprite.tick > 6U ||
          actor == actors_.end() || actor->second.header != sprite.header ||
          actor->second.models != sprite.models ||
          (sprite.direct && (ram.u32(sprite.actor+layout_.actor_control)!=sprite.control ||
            !ram.valid(it->first,10U) || [&] {for(unsigned i=0;i<10U;++i)if(ram.u8(it->first+i)!=sprite.anchor[i])return true;return false;}())) ||
          (!sprite.direct && sprite.control && (ram.u32(sprite.actor+layout_.actor_control)!=sprite.control ||
           ram.u16(sprite.actor+layout_.actor_type)!=136U || !ram.u8(sprite.control+layout_.regionControl_active))))
        it = sprites_.erase(it);
      else {
        result.sprites.push_back(
            {it->first, sprite.actor, sprite.asset, actor->second.serial, sprite.sub_id, sprite.control});
        auto& born=result.sprites.back();
        born.birth_valid=actor_birth_clip(ram,sprite.actor,born.birth_clip);
        ++it;
      }
    }
    std::vector<std::pair<std::size_t, std::uint32_t>> particle_children;
    std::set<std::uint64_t> anchored_particles;
    for (auto it = particle_sprites_.begin(); it != particle_sprites_.end();) {
      const auto &sprite = it->second;
      const auto particle_live = particles_.find(sprite.particle);
      if (tick < sprite.tick || tick - sprite.tick > 6U ||
          particle_live == particles_.end() || particle_live->second != sprite.serial ||
          ram.u16(sprite.particle + 0x2CU) != 2U ||
          ram.u32(sprite.particle + 0x4CU) != sprite.asset)
        it = particle_sprites_.erase(it);
      else {
        result.sprites.push_back({it->first, sprite.particle | 0x80000000U,
                                  sprite.asset, sprite.serial});
        // A new particle (rock tail puff, explosion, breath cloud) travels with
        // the actor that emitted it for its first scene: the emitter's own
        // previous position gives its birth pose instead of a one-update hold.
        if (const auto emitter = particle_emitters_.find(sprite.particle);
            emitter != particle_emitters_.end() && emitter->second.serial == sprite.serial) {
          if (actors_.contains(emitter->second.actor)) {
            auto& born=result.sprites.back();
            born.birth_valid=actor_birth_clip(ram,emitter->second.actor,born.birth_clip);
          } else particle_children.push_back({result.sprites.size()-1U,
                                              PresentationGuestView::physical(emitter->second.actor)});
        }
        // F3DDKR anchors are ten bytes: signed 16-bit world x/y/z first.
        if (ram.valid(it->first, 6U) && !anchored_particles.contains(sprite.serial)) {
          anchored_particles.insert(sprite.serial);
          auto& track = particle_tracks_[sprite.serial];
          const std::array<float,3> position{
              float(static_cast<std::int16_t>(ram.u16(it->first))),
              float(static_cast<std::int16_t>(ram.u16(it->first + 2U))),
              float(static_cast<std::int16_t>(ram.u16(it->first + 4U)))};
          if (track.tick != tick) {
            track.previous = track.current; track.previous_tick = track.tick;
            track.current = position; track.tick = tick;
          }
        }
        ++it;
      }
    }
    // A particle spawned by another particle (spark from spark, cloud from
    // cloud) starts from where its emitting particle was one update earlier.
    for (const auto& [index, emitter] : particle_children) {
      const auto emitting = particles_.find(emitter);
      if (emitting == particles_.end()) continue;
      const auto track = particle_tracks_.find(emitting->second);
      if (track == particle_tracks_.end() || track->second.tick != tick || !track->second.previous_tick ||
          tick - track->second.previous_tick > 6U) continue;
      std::array<double,3> offset{}; double distance2 = 0;
      for (unsigned c = 0; c < 3; ++c) {
        offset[c] = double(track->second.previous[c]) - track->second.current[c];
        distance2 += offset[c] * offset[c];
      }
      if (distance2 > 256.0 * 256.0) continue;
      auto& born = result.sprites[index];
      born.birth_valid = world_offset_clip(ram, offset, born.birth_clip);
    }
    for (auto it = particle_tracks_.begin(); it != particle_tracks_.end();)
      if (tick > it->second.tick + 12U) it = particle_tracks_.erase(it); else ++it;
    return result;
  }

private:
  struct Lifetime {
    std::uint64_t serial;
    std::uint32_t header, models;
  };
  struct Camera {
    std::uint64_t identity, tick;
    std::array<std::uint32_t,16> words{};
    RigidPresentationPose pose{};
    bool pose_valid=false;
  };
  struct Sprite {
    std::uint32_t actor, asset, header, models;
    std::uint64_t tick;
    std::uint32_t sub_id=0, control=0;
    bool direct=false;
    std::array<std::uint8_t,10> anchor{};
  };
  struct Rigid {
    std::uint32_t actor, header, models;
    std::uint64_t tick, camera;
    std::array<std::uint32_t, 16> words;
    RigidPresentationPose pose{};
    std::uint32_t sub_id = 0;
    bool custom = false;
  };
  struct Shadow {
    PresentationShadowIdentity identity;
    std::uint32_t header=0,models=0,control=0;
    std::uint64_t tick=0;
    std::vector<std::uint8_t> bytes;
  };
  struct ShadowLifetime { std::uint64_t actor=0,serial=0,tick=0; };
  std::map<std::uint32_t,Shadow> shadows_;
  std::map<unsigned,ShadowClipGeometry> shadow_clips_;
  std::map<std::array<std::uint64_t,3>,ShadowLifetime> shadow_lifetimes_;
  struct Reflection {
    PresentationReflectionIdentity identity;
    std::uint32_t header=0,models=0;
    std::uint64_t tick=0;
    std::array<std::uint32_t,16> words{};
  };
  std::map<std::uint32_t,Reflection> reflections_;
  struct Tracer {
    PresentationTracerIdentity identity{};
    std::uint32_t models=0;
    std::uint64_t tick=0;
    std::array<std::uint8_t,40> vertices{};
    std::array<std::uint32_t,16> matrix{};
  };
  std::map<std::uint32_t,Tracer> tracers_;
  std::map<std::uint32_t, Rigid> rigids_;
  struct ParticleSprite {
    std::uint32_t particle, asset;
    std::uint64_t serial, tick;
  };
  std::map<std::uint32_t, std::uint64_t> particles_;
  // partAllocate's emitting actor (its sixth argument) per live particle slot.
  struct ParticleEmitter { std::uint32_t actor = 0; std::uint64_t serial = 0; };
  std::map<std::uint32_t, ParticleEmitter> particle_emitters_;
  // Per particle lifetime: its anchor's world position in the last two scenes.
  struct ParticleTrack { std::uint64_t tick = 0, previous_tick = 0; std::array<float,3> current{}, previous{}; };
  std::map<std::uint64_t, ParticleTrack> particle_tracks_;
  std::map<std::uint32_t, ParticleSprite> particle_sprites_;
  std::map<std::uint32_t, Sprite> sprites_;
  std::map<std::uint32_t, Lifetime> actors_;
  std::uint32_t sky_actor_=0;
  Lifetime sky_lifetime_{};
  struct AimMatrix {PresentationAimSight owner; std::uint64_t tick=0; std::array<std::uint32_t,16> words{};};
  std::map<std::uint32_t,AimMatrix> aim_sights_;
  std::map<std::uint32_t, Camera> cameras_;
  std::uint64_t serial_ = 0;
  std::uint32_t level_ = UINT32_MAX;
  std::uint64_t camera_generation_=0;
  void level(std::uint32_t current) {
    if (current != level_) {
      actors_.clear();
      sky_actor_=0;sky_lifetime_={};
      aim_sights_.clear();
      rigids_.clear();
      reflections_.clear();
      shadows_.clear();shadow_clips_.clear();shadow_lifetimes_.clear();
      tracers_.clear();
      cameras_.clear();
      sprites_.clear();
      particles_clear();
      level_ = current;
      camera_generation_=++serial_;
    }
  }
};
} // namespace jfg
