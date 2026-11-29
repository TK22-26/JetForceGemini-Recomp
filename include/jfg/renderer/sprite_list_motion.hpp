#pragma once
#include "jfg/renderer/interpolation_history.hpp"
namespace jfg {
struct SpriteRow {
    unsigned matrix, asset;
    PresentationMatrix transform;
    float x() const { return transform[12]/transform[15]; }
    float y() const { return transform[13]/transform[15]; }
};
struct SpriteRows {
    PresentationSpriteClip clip;
    std::vector<SpriteRow> rows;
};
inline std::optional<SpriteRow> sprite_row(unsigned matrix,unsigned asset,const PresentationMesh& mesh) {
    const auto& m=mesh.matrix;
    if (!(m[15]>0.001f) || !std::isfinite(m[12]/m[15]) || !std::isfinite(m[13]/m[15])) return {};
    float left=INFINITY,top=INFINITY,right=-INFINITY,bottom=-INFINITY;
    for (const auto& p:mesh.positions) {
        const float w=p[0]*m[3]+p[1]*m[7]+p[2]*m[11]+m[15];
        if (!(w>0.001f)) return {};
        const float x=(p[0]*m[0]+p[1]*m[4]+p[2]*m[8]+m[12])/w;
        const float y=(p[0]*m[1]+p[1]*m[5]+p[2]*m[9]+m[13])/w;
        if (!std::isfinite(x) || !std::isfinite(y)) return {};
        left=(std::min)(left,x);right=(std::max)(right,x);
        top=(std::min)(top,y);bottom=(std::max)(bottom,y);
    }
    if (right<=left || bottom<=top) return {};
    return SpriteRow{matrix,asset,m};
}
// Each gun occupies a regularly spaced slot. The artwork can be shorter than
// a single scroll step. Match slot origins and carry the original scale and pose.
inline unsigned match_rotated_sprite_rows(const SpriteRows& old,const SpriteRows& now,
        const std::vector<PresentationMesh>& meshes,PresentationHistoryFrame& frame) {
    if (!frame.source_interval || !old.clip.same_list(now.clip) ||
        old.rows.size()<3 || now.rows.size()<3) return 0;
    auto ordered=[](const auto& rows) {
        std::vector<const SpriteRow*> sorted;
        for (const auto& row:rows) sorted.push_back(&row);
        std::sort(sorted.begin(),sorted.end(),[](auto a,auto b){return a->y()<b->y();});
        return sorted;
    };
    const auto before=ordered(old.rows),after=ordered(now.rows);
    const float pitch=(before.back()->y()-before.front()->y())/float(before.size()-1);
    if (!(pitch>0.0f)) return 0;
    const float tolerance=pitch*0.025f;
    const auto regular=[&](const auto& rows) {
        for (std::size_t i=1;i<rows.size();++i)
            if (std::abs(rows[i]->y()-rows[i-1]->y()-pitch)>tolerance ||
                std::abs(rows[i]->x()-rows[i-1]->x())>tolerance) return false;
        return true;
    };
    if (!regular(before) || !regular(after)) return 0;

    // At most one row enters or leaves at each end. Test the three possible
    // rank alignments against the artwork so fast scrolls can pass half a row.
    struct Alignment { int offset; float shift; };
    std::optional<Alignment> alignment;
    for (int offset=-1;offset<=1;++offset) {
        const std::size_t old_start=offset>0?1U:0U, new_start=offset<0?1U:0U;
        const auto common=(std::min)(before.size()-old_start,after.size()-new_start);
        if (before.size()-common>1 || after.size()-common>1) continue;
        const float shift=after[new_start]->y()-before[old_start]->y();
        if (std::abs(shift)>=pitch) continue;
        std::optional<unsigned> first_asset;
        bool distinct_assets=false,reordered=false,consistent=true;
        std::size_t retained=0;
        for (std::size_t j=0;j<common;++j) {
            const auto* a=before[old_start+j];
            const auto* b=after[new_start+j];
            if (std::abs(b->y()-a->y()-shift)>tolerance || std::abs(b->x()-a->x())>tolerance) {
                consistent=false;
                break;
            }
            if (a->asset!=b->asset) continue;
            ++retained;
            if (!first_asset) first_asset=a->asset;
            else if (a->asset!=*first_asset) distinct_assets=true;
            reordered |= (a-old.rows.data())!=(b-now.rows.data());
        }
        if (!consistent || !distinct_assets) continue;
        // Rapid presses can replace a single icon before draw order changes.
        if (!reordered && (retained+1!=after.size() || std::abs(shift)<=tolerance)) continue;
        if (alignment) return 0;
        alignment=Alignment{offset,shift};
    }
    if (!alignment) return 0;
    for (const auto* row:after)
        if (row->matrix>=meshes.size() || row->matrix>=frame.transforms.size()) return 0;
    unsigned restored=0;
    for (std::size_t i=0;i<after.size();++i) {
        const auto& row=*after[i];
        auto& tr=frame.transforms[row.matrix];
        if (tr.matched) continue;
        const auto& mesh=meshes[row.matrix];
        if (!mesh.eligible || !mesh.complete_local_topology) continue;
        auto projected=row.transform;
        const auto prior=static_cast<std::ptrdiff_t>(i)+alignment->offset;
        if (prior>=0 && static_cast<std::size_t>(prior)<before.size())
            projected=before[static_cast<std::size_t>(prior)]->transform;
        else {
            // A copy entering the clip comes from one scroll step away. The
            // duplicate at the far end belongs to a different visible row.
            projected[13]-=alignment->shift*projected[15];
        }
        struct Previous {PresentationMatrix matrix;std::optional<RigidPresentationPose> rigid_pose;};
        if (continuous_presentation_motion(Previous{projected,{}},mesh)) {
            tr.previous=projected;tr.matched=true;++restored;
        }
    }
    return restored;
}
} // namespace jfg
