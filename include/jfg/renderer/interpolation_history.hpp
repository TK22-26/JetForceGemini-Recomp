#pragma once
#include "jfg/renderer/enhanced_shadow.hpp"
#include "jfg/renderer/presentation_cadence.hpp"
#include "jfg/renderer/rigid_camera.hpp"
#include <array>
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace jfg {
// Experimental presentation only. Zero preserves the original renderer.
inline std::optional<unsigned> parse_render_fps(std::string_view value) noexcept {
    if (value.empty() || value == "0") return 0U;
    unsigned rate = 0;
    const auto result = std::from_chars(value.data(), value.data() + value.size(), rate);
    if (result.ec != std::errc{} || result.ptr != value.data() + value.size() ||
        rate < 60U || rate > 1000U) return std::nullopt;
    return rate;
}
using PresentationMatrix = std::array<float, 16>;
struct PresentationMesh {
    // Exact vertex positions and local triangle indices, not a guest address.
    std::vector<std::uint32_t> key;
    std::vector<std::array<float, 3>> positions;
    PresentationMatrix matrix{};
    bool eligible = true;
    // A cross-slot triangle has no complete per-slot topology key. Such a
    // mesh may follow a proven shared transform, but cannot anchor history.
    bool complete_local_topology = true;
    // The on-screen aiming sight can legitimately cross the viewport in one update.
    bool controller_sight = false;
    std::optional<RigidPresentationPose> rigid_pose;
    std::optional<std::array<std::uint64_t,2>> camera_owner;
    std::optional<RigidPresentationPose> camera_pose;
    std::optional<RigidPresentationPose> camera_motion_pose;
    // A keyed sprite's clip-space offset to its actor's own previous position
    // (PresentationSpriteIdentity::birth_clip): its first scene's previous pose.
    std::optional<std::array<float,4>> birth_translation;
    void reset_for_draw() {
        key.clear();
        positions.clear();
        matrix={};
        eligible=true;
        complete_local_topology=true;
        controller_sight=false;
        rigid_pose.reset();
        camera_owner.reset();
        camera_pose.reset();
        camera_motion_pose.reset();
        birth_translation.reset();
    }
};
// F3DDKR may reload one numeric transform into several RT64 matrix slots.
// Equal finite transforms still define one triangle space. Keep incomplete
// local topology out of shape matching; another complete mesh must anchor the
// shared cohort. Actually different/invalid transforms retain endpoint safety.
inline bool allow_shared_matrix_triangle(PresentationMesh& a,
    PresentationMesh& b, PresentationMesh& c) {
    bool equal = a.matrix == b.matrix && a.matrix == c.matrix;
    for(float value:a.matrix) equal = equal && std::isfinite(value);
    if(!equal) {
        a.eligible=b.eligible=c.eligible=false;
        return false;
    }
    a.complete_local_topology=b.complete_local_topology=c.complete_local_topology=false;
    return true;
}
// Original vertex and texture-coordinate DMA addresses distinguish native
// foreground faces that intentionally use different matrices at adjacent
// corners. Include the ownership mask so exchanging two corners is a cut.
inline bool bind_foreground_triangle(const std::array<PresentationMesh*,3>& meshes,
    const std::array<std::array<std::uint32_t,2>,3>& corners) {
    for (const auto& corner : corners)
        if (corner[0] == 0 || corner[1] == 0) return false;
    for (std::size_t i = 0; i < meshes.size(); ++i) {
        if (std::find(meshes.begin(), meshes.begin()+i, meshes[i]) != meshes.begin()+i) continue;
        auto& key = meshes[i]->key;
        key.push_back(0xFFFFFFFDU);
        for (std::size_t j = 0; j < corners.size(); ++j)
            key.insert(key.end(), {corners[j][0], corners[j][1],
                static_cast<std::uint32_t>(meshes[j] == meshes[i])});
    }
    return true;
}
// Known sprite lifetimes own their transform independently of animated local
// dimensions, texture tiling and triangle connectivity. These keys interpolate
// only the anchor matrix, not correspondence between the sprite's vertices.
// Unknown geometry retains exact shape matching; changed lifetime/asset/camera,
// ambiguous owners and discontinuous motion still fail closed.
inline void bind_presentation_billboard(PresentationMesh &mesh,
    const std::array<std::uint64_t, 4> &owner) {
    const auto coordinate_words = mesh.positions.size() * 3U;
    if (owner[0] == 0U || owner[3] == 0U ||
        mesh.key.size() < coordinate_words + 2U ||
        mesh.key[coordinate_words] != 0xFFFFFFFFU)
        return;
    mesh.key.clear();
    mesh.key.push_back(0x42494C4CU);
    for (auto value : owner) {
        mesh.key.push_back(static_cast<std::uint32_t>(value));
        mesh.key.push_back(static_cast<std::uint32_t>(value >> 32U));
    }
}
// Keep exact rigid geometry, but disambiguate identical assets by actor,
// model instance and camera. Unknown objects retain conservative shape matching.
inline void bind_presentation_rigid(PresentationMesh &mesh,
    const std::array<std::uint64_t, 4> &owner) {
    if (!owner[0] || !owner[3] || mesh.key.empty()) return;
    mesh.key.push_back(0x52494744U);
    for (auto value : owner) {
        mesh.key.push_back(static_cast<std::uint32_t>(value));
        mesh.key.push_back(static_cast<std::uint32_t>(value >> 32U));
    }
}
struct PresentationTransform {
    PresentationMatrix previous{};
    bool matched = false;
    // Semantic skin vertices already carry world-space endpoint motion.
    // Keep the current joint transform and interpolate the shared camera.
    bool semantic_vertices = false;
    PresentationMatrix current_world{}, previous_camera{}, current_camera{};
    // Current over previous clip W at the native aiming glyph's model origin.
    float sight_depth_ratio = 1.0f;
    float matrix_weight(float phase) const noexcept {
        if (sight_depth_ratio==1.0f || phase<=0.0f || phase>=1.0f) return phase;
        // Solve the perspective divide for a linear fraction of screen travel.
        return phase/(phase+(1.0f-phase)*sight_depth_ratio);
    }
};
struct PresentationSpriteClip {
    unsigned pair, projection;
    int left, top, right, previous_bottom, bottom;

    bool same_list(const PresentationSpriteClip& other) const noexcept {
        return left == other.left && top == other.top && right == other.right;
    }
    int at(float alpha) const noexcept {
        if (!(alpha >= 0.0f && alpha < 1.0f)) return bottom;
        return previous_bottom + static_cast<int>(std::lround(float(bottom - previous_bottom) * alpha));
    }
};
namespace reticle { struct Frame; }
struct PresentationReticle {
    std::shared_ptr<const reticle::Frame> strokes{};
    bool matched=false;
};
struct PresentationHistoryFrame {
    PresentationReticle reticle{};
    std::vector<PresentationSpriteClip> sprite_clips;
    std::shared_ptr<const EnhancedShadowFrame> enhanced_shadows;
    std::vector<PresentationTransform> transforms;
    std::uint64_t tick = 0;
    PresentationInterval source_interval;
    unsigned vi_rate = 60; // Explicitly overwritten by the session history.
    bool scene = false;
    bool defer_to_blur = false;
    std::uint32_t blur_source = 0, blur_target = 0;
    // Submission identity owns a world/effect pair; the VI clock can advance
    // between their two display lists without creating a different game frame.
    std::uint64_t presentation_serial = 0, blur_parent_serial = 0;
    // Populated only by the explicit private matching observer.
    std::vector<unsigned> debug_reasons;
    std::vector<PresentationMatrix> debug_previous;
    std::array<std::uint64_t,6> debug_cameras{};
    float debug_projection_delta=0.0f;
    std::vector<std::array<RigidPresentationPose,2>> debug_camera_rejections;
};
template<class Previous>
inline bool continuous_presentation_motion(const Previous& old,
                                          const PresentationMesh& current) noexcept {
    for (float value : old.matrix) if (!std::isfinite(value)) return false;
    for (float value : current.matrix) if (!std::isfinite(value)) return false;
    for (const auto& point : current.positions)
        for (float value : point) if (!std::isfinite(value)) return false;
    if (old.rigid_pose && current.rigid_pose &&
        stationary_rigid_camera_motion(*old.rigid_pose, *current.rigid_pose))
        return true;
    bool visible = false;
    for (const auto& point : current.positions) {
        const auto project = [&](const PresentationMatrix& matrix) {
            std::array<float, 4> clip{};
            for (std::size_t c = 0; c < 4; ++c)
                clip[c] = point[0]*matrix[c] + point[1]*matrix[4+c] +
                    point[2]*matrix[8+c] + matrix[12+c];
            return clip;
        };
        const auto a = project(old.matrix), b = project(current.matrix);
        if (!std::isfinite(a[3]) || !std::isfinite(b[3])) return false;
        if (a[3] <= 0.001f && b[3] <= 0.001f) continue;
        if (a[3] <= 0.001f || b[3] <= 0.001f) return false;
        visible = true;
        // The controller sight has a native draw identity. Its model transform
        // can change sharply as the aim point moves between near and far scenery.
        if (!current.controller_sight && (b[3]/a[3] < 0.5f || b[3]/a[3] > 2.0f)) return false;
        for (std::size_t c = 0; c < 2; ++c) {
            const float movement = b[c]/b[3] - a[c]/a[3];
            if (!std::isfinite(movement) ||
                (!current.controller_sight && std::abs(movement)>0.35f)) return false;
        }
    }
    return visible;
}
// One previous scene; no references into guest or RT64 ring-buffer storage.
// Unique shapes anchor shared transforms. Ambiguous groups, invalid cadence
// and jumps use endpoints.
// This conservative prototype does not replace semantic actor identities.
class PresentationHistory {
    struct HistoryEndpoint {
        PresentationMatrix matrix;
        std::optional<RigidPresentationPose> rigid_pose;
    };
    struct ShapeEntry {
        std::vector<std::uint32_t> key;
        HistoryEndpoint endpoint;
        std::uint64_t hash=0;
        std::size_t count=0;
    };
    // Retain two contiguous tables instead of allocating ordered-map nodes for
    // every shape in every scene. A hash only chooses a probe sequence: complete
    // keys still establish identity, and duplicate keys cannot anchor history.
    // Rebuild all slot indices before reusing either table's storage.
    struct Shapes {
        static constexpr std::size_t empty=std::size_t(-1);
        std::vector<ShapeEntry> entries;
        std::vector<std::size_t> slots;
        std::size_t used = 0;
        static std::uint64_t hash_key(const std::vector<std::uint32_t>& key) {
            std::uint64_t value=0xcbf29ce484222325ULL;
            for(auto word:key){value^=word;value*=0x100000001b3ULL;}
            return value;
        }
        void clear(std::size_t maximum) {
            if(maximum>empty/4U)throw std::length_error("shape history capacity");
            std::size_t capacity=16U;while(capacity<maximum*2U)capacity*=2U;
            if(capacity>slots.size())slots.resize(capacity);
            std::fill(slots.begin(),slots.end(),empty);
            // Retain each key's allocation too. Only freshly rebuilt slots
            // expose entries; unused high-water storage cannot match a shape.
            used=0;entries.reserve(maximum);
        }
        std::size_t insert(const PresentationMesh& mesh) {
            const auto hash=hash_key(mesh.key);auto slot=hash&(slots.size()-1U);
            while(slots[slot]!=empty){auto& entry=entries[slots[slot]];
                if(entry.hash==hash && entry.key==mesh.key){++entry.count;return slots[slot];}
                slot=(slot+1U)&(slots.size()-1U);
            }
            const auto index=used++;slots[slot]=index;
            if(index==entries.size())entries.emplace_back();
            auto& entry=entries[index];entry.key=mesh.key;
            entry.endpoint={mesh.matrix,mesh.rigid_pose};entry.hash=hash;entry.count=1U;
            return index;
        }
        const HistoryEndpoint* find(const ShapeEntry& key) const {
            if(slots.empty())return nullptr;
            auto slot=key.hash&(slots.size()-1U);
            while(slots[slot]!=empty){const auto& entry=entries[slots[slot]];
                if(entry.hash==key.hash && entry.key==key.key)return entry.count==1U?&entry.endpoint:nullptr;
                slot=(slot+1U)&(slots.size()-1U);
            }
            return nullptr;
        }
    };
public:
    void set_vi_rate(unsigned rate) {
        if(rate!=50U && rate!=60U)throw std::invalid_argument("Unsupported presentation VI clock");
        if(rate!=vi_rate_) { *this=PresentationHistory{};vi_rate_=rate; }
    }
    unsigned vi_rate() const noexcept {return vi_rate_;}
    bool has_continuous_cadence(std::uint64_t tick, bool scene) const {
        const auto delta = tick > previous_tick_ ? tick - previous_tick_ : 0U;
        return scene && previous_tick_ != 0U && delta >= 1U && delta <= max_continuous_presentation_fields;
    }
    PresentationHistoryFrame record(const std::vector<PresentationMesh>& meshes,
                                    std::uint64_t tick, bool scene, bool diagnostic = false,
                                    PresentationFieldTime field_time = {}) {
        PresentationHistoryFrame result;
        result.scene = scene;
        result.tick = tick;
        result.vi_rate = vi_rate_;
        result.transforms.resize(meshes.size());
        if (diagnostic) {
            result.debug_reasons.resize(meshes.size());
            result.debug_previous.resize(meshes.size());
        }
        if (!scene) return result;
        const auto delta = tick > previous_tick_ ? tick - previous_tick_ : 0U;
        // Real scene intervals vary when an update misses a retrace. Use
        // the actual bounded interval; cadence changes alone are not cuts.
        // Shape/lifetime, pose, finite-coordinate and motion checks below
        // still reject discontinuities. Long gaps and repeated ticks hold.
        if (has_continuous_cadence(tick, scene))
            result.source_interval = PresentationInterval::between(static_cast<unsigned>(delta),
                vi_rate_, previous_field_, field_time);
        next_.clear(meshes.size());
        std::vector<std::size_t> indices(meshes.size(),Shapes::empty);
        for(std::size_t i=0;i<meshes.size();++i) {
            const auto& mesh=meshes[i];
            if(mesh.eligible && mesh.complete_local_topology && !mesh.key.empty())
                indices[i]=next_.insert(mesh);
        }
        for(std::size_t i=0;i<meshes.size();++i) {
            const auto& mesh=meshes[i];
            const auto index=indices[i];
            const bool duplicate=index!=Shapes::empty && next_.entries[index].count!=1U;
            if(index==Shapes::empty || duplicate) {
                if(diagnostic)result.debug_reasons[i]=(!mesh.eligible?1U:0U)|(mesh.key.empty()?2U:0U)|
                    (!mesh.complete_local_topology?256U:0U)|(duplicate?4U:0U);
                continue;
            }
            const auto* old=previous_.find(next_.entries[index]);
            if(diagnostic) {
                if(!old)result.debug_reasons[i]|=8U;
                else result.debug_previous[i]=old->matrix;
                if(!result.source_interval)result.debug_reasons[i]|=16U;
                else if(old && !continuous_presentation_motion(*old,mesh))result.debug_reasons[i]|=32U;
            }
            if(result.source_interval && old && continuous_presentation_motion(*old,mesh))
                result.transforms[i]={old->matrix,true};
            else if(result.source_interval && !old && mesh.birth_translation) {
                // New keyed sprite: start from its actor's previous position, as
                // if it had already been travelling. Keep the projected-motion
                // bound used for semantic vertices; a larger jump is a cut.
                auto previous=mesh.matrix;
                for(unsigned c=0;c<4;++c)previous[12+c]+=(*mesh.birth_translation)[c];
                const float cw=mesh.matrix[15],pw=previous[15];
                bool continuous=std::isfinite(pw) && cw>0.001f && pw>0.001f && pw/cw>=0.5f && pw/cw<=2.0f;
                for(unsigned c=0;c<2 && continuous;++c)
                    continuous=std::abs(mesh.matrix[12+c]/cw-previous[12+c]/pw)<=0.35f;
                if(continuous)result.transforms[i]={previous,true};
                if(diagnostic && continuous)result.debug_reasons[i]|=512U;
            }
        }
        // Scenery visibility changes can replace every exact geometry key.
        // A byte-bound camera lifetime provides its own endpoint, independent
        // of those batches. Validate the shared operands once per owner; all
        // claims must agree, and actual cuts/projection changes still hold.
        using CameraKey=std::array<std::uint64_t,2>;
        std::map<CameraKey,std::optional<HistoryEndpoint>> cameras;
        std::map<CameraKey,std::optional<RigidPresentationPose>> camera_sources;
        const PresentationMatrix identity{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
        for(const auto& mesh:meshes) if(mesh.camera_owner) {
            const auto& motion_pose=mesh.camera_motion_pose?mesh.camera_motion_pose:mesh.camera_pose;
            bool valid=mesh.eligible && mesh.camera_pose && motion_pose &&
                motion_pose->world==identity && (*mesh.camera_owner)[0] && (*mesh.camera_owner)[1];
            for(const auto& point:mesh.positions)for(float value:point)
                valid=valid && std::isfinite(value);
            auto [source,source_fresh]=camera_sources.emplace(*mesh.camera_owner,mesh.camera_pose);
            valid=valid && (source_fresh || source->second==mesh.camera_pose);
            auto [found,fresh]=cameras.emplace(*mesh.camera_owner,std::nullopt);
            if(fresh) {
                if(valid && rigid_pose_matches_matrix(*mesh.camera_pose,mesh.matrix))
                    found->second=HistoryEndpoint{mesh.matrix,motion_pose};
            } else if(!valid || !found->second || found->second->matrix!=mesh.matrix ||
                      found->second->rigid_pose!=motion_pose) found->second.reset();
        }
        std::map<CameraKey,PresentationMatrix> camera_anchors;
        // A validated camera discontinuity is stronger evidence than a
        // distant shape's small projected displacement. Without this veto,
        // one far triangle can anchor all near scenery across a real cut.
        std::set<PresentationMatrix> camera_cuts;
        for(const auto& [key,current]:cameras) {
            if(diagnostic)++result.debug_cameras[0];
            if(!current)continue;
            if(diagnostic)++result.debug_cameras[1];
            const auto prior=previous_cameras_.find(key);
            if(prior==previous_cameras_.end()) {
                if(diagnostic)++result.debug_cameras[5];
                continue;
            }
            const auto& old_pose=*prior->second.rigid_pose;
            const auto& new_pose=*current->rigid_pose;
            const bool motion=continuous_owned_camera_motion(old_pose,new_pose);
            if(diagnostic) {
                if(!motion)result.debug_camera_rejections.push_back({old_pose,new_pose});
                if(motion)++result.debug_cameras[2];
                else if(old_pose.projection!=new_pose.projection) {
                    ++result.debug_cameras[3];
                    for(unsigned component:{0U,5U})if(old_pose.projection[component]!=0.0f)
                        result.debug_projection_delta=(std::max)(result.debug_projection_delta,
                            std::abs(new_pose.projection[component]/old_pose.projection[component]-1.0f));
                } else ++result.debug_cameras[4];
            }
            if(result.source_interval && motion)camera_anchors.emplace(key,prior->second.matrix);
            if(result.source_interval && !motion)camera_cuts.insert(current->matrix);
        }
        previous_cameras_.clear();
        for(const auto& entry:cameras)if(entry.second)
            previous_cameras_.emplace(entry.first,*entry.second);
        // A single F3DDKR matrix can feed many vertex batches. Matching or
        // rejecting those batches independently tears their shared edges.
        // One unambiguous shape anchors the whole current matrix; conflicting
        // history or an unsafe batch holds every member at the endpoint.
        struct Cohort {
            PresentationMatrix previous{};
            bool anchored = false;
            bool blocked = false;
        };
        std::map<PresentationMatrix, Cohort> cohorts;
        const auto finite_matrix = [](const PresentationMatrix& matrix) {
            for (float value : matrix) if (!std::isfinite(value)) return false;
            return true;
        };
        for (std::size_t i = 0; i < meshes.size(); ++i) {
            const auto& mesh = meshes[i];
            if (mesh.positions.empty() || !finite_matrix(mesh.matrix)) continue;
            auto& cohort = cohorts[mesh.matrix];
            cohort.blocked = cohort.blocked || !mesh.eligible || camera_cuts.find(mesh.matrix) != camera_cuts.end();
            if (result.transforms[i].matched) {
                const auto& previous = result.transforms[i].previous;
                if (cohort.anchored && cohort.previous != previous)
                    cohort.blocked = true;
                cohort.previous = previous;
                cohort.anchored = true;
            }
        }
        // Supplement an unanchored cohort only. Unusable semantic metadata
        // cannot invalidate an independently proved geometry anchor. Gather
        // all camera claims first so disagreement never depends on mesh order.
        std::map<PresentationMatrix,std::optional<PresentationMatrix>> extra;
        for(const auto& mesh:meshes) {
            if(!mesh.camera_owner || mesh.positions.empty() || !finite_matrix(mesh.matrix))continue;
            const auto& cohort=cohorts.at(mesh.matrix);
            if(cohort.anchored || cohort.blocked)continue;
            const auto anchor=camera_anchors.find(*mesh.camera_owner);
            if(anchor==camera_anchors.end())continue;
            auto [found,fresh]=extra.emplace(mesh.matrix,anchor->second);
            if(!fresh && found->second && *found->second!=anchor->second)found->second.reset();
        }
        for(const auto& [matrix,anchor]:extra)if(anchor) {
            auto& cohort=cohorts.at(matrix);
            cohort.previous=*anchor;cohort.anchored=true;
        }
        for (std::size_t i = 0; i < meshes.size(); ++i) {
            const auto& mesh = meshes[i];
            if (mesh.positions.empty() || !finite_matrix(mesh.matrix)) continue;
            const auto& cohort = cohorts.at(mesh.matrix);
            auto& transform=result.transforms[i];
            transform={cohort.previous,cohort.anchored && !cohort.blocked};
            if (mesh.controller_sight && transform.matched && cohort.previous[15]>0.0f && mesh.matrix[15]>0.0f) {
                const float ratio=mesh.matrix[15]/cohort.previous[15];
                if (std::isfinite(ratio) && ratio>0.0f) transform.sight_depth_ratio=ratio;
            }
            if(diagnostic) result.debug_reasons[i]|=(cohort.blocked?64U:0U)|(!cohort.anchored?128U:0U);
        }
        std::swap(previous_,next_);
        previous_field_ = field_time;
        previous_tick_ = tick;
        return result;
    }
private:
    Shapes previous_,next_;
    std::map<std::array<std::uint64_t,2>,HistoryEndpoint> previous_cameras_;
    PresentationFieldTime previous_field_{};
    std::uint64_t previous_tick_ = 0;
    unsigned vi_rate_ = 60U; // Generic fixtures; native composition always supplies its rate.
};
} // namespace jfg
