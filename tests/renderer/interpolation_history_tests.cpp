#include "jfg/renderer/interpolation_history.hpp"
#include "jfg/renderer/sprite_list_motion.hpp"
#include "jfg/renderer/interpolation_bridge.hpp"
#include <cstdlib>
#include <limits>
static void require(bool value) { if (!value) std::abort(); }
int main() {
    {
        jfg::PresentationMesh sight;
        sight.positions={{{0,0,0}},{{0.01f,0.01f,0}}};
        sight.matrix={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
        sight.key={1,2,3};
        auto moved=sight;moved.matrix[13]=0.81f;
        jfg::PresentationHistory ordinary;
        ordinary.record({sight},10,true);
        require(!ordinary.record({moved},14,true).transforms[0].matched);
        sight.controller_sight=moved.controller_sight=true;
        jfg::PresentationHistory aiming;
        aiming.record({sight},10,true);
        require(aiming.record({moved},14,true).transforms[0].matched);
        // Raw model displacement and depth can change by more than the
        // scenery thresholds while the same four sight triangles remain onscreen.
        auto flick=moved;
        flick.matrix[12]=8.0f;
        flick.matrix[15]=3.0f;
        require(jfg::continuous_presentation_motion(moved,flick));
        jfg::PresentationHistory depth_history;
        depth_history.record({moved},30,true);
        const auto forward=depth_history.record({flick},34,true).transforms[0];
        const auto backward=depth_history.record({moved},38,true).transforms[0];
        require(forward.matched && backward.matched);
        for (float phase:{0.0f,0.125f,0.5f,0.875f,1.0f}) {
            const float a=forward.matrix_weight(phase), b=backward.matrix_weight(phase);
            // Interpolate clip X and W, then perform the same perspective divide as the GPU.
            const float x=8.0f*a/(1.0f-a+3.0f*a);
            const float y=8.0f*(1.0f-b)/(3.0f*(1.0f-b)+b);
            require(std::abs(x-(8.0f/3.0f)*phase)<0.00001f);
            require(std::abs(y-(8.0f/3.0f)*(1.0f-phase))<0.00001f);
        }
        flick.controller_sight=false;
        require(!jfg::continuous_presentation_motion(moved,flick));
        flick.controller_sight=true;
        flick.matrix[15]=-1.0f;
        require(!jfg::continuous_presentation_motion(moved,flick));
        sight.key.push_back(78);
        require(!aiming.record({sight},18,true).transforms[0].matched);
        // The same RT64 slot can hold an unrelated HUD sprite on the very next draw.
        moved.reset_for_draw();
        require(!moved.controller_sight && moved.key.empty() && moved.positions.empty());
        moved.key={1,2,3};
        moved.positions=sight.positions;
        moved.matrix=sight.matrix;
        moved.matrix[13]=0.81f;
        require(!ordinary.record({sight},18,true).transforms[0].matched);
        require(!ordinary.record({moved},22,true).transforms[0].matched);
    }
    {
        const jfg::PresentationSpriteClip clip{0,1,92,288,220,600,600};
        jfg::SpriteRows previous{clip,{}},current{clip,{}};
        std::vector<jfg::PresentationMesh> meshes(4);
        jfg::PresentationHistoryFrame frame;
        frame.source_interval={4,60};
        frame.transforms.resize(4);
        for (unsigned i=0;i<4;++i) {
            const float y=0.14f*static_cast<float>(i);
            previous.rows.push_back({i,i%3,
                {0.1f,0,0,0,0,0.09f,0,0,0,0,1,0,-0.6f,y,0,1}});
        }
        for (unsigned i=0;i<4;++i) {
            const auto& old=previous.rows[(i+3)%4];
            const float y=old.y()+0.03f;
            auto& mesh=meshes[i];
            mesh.positions={{{0,0,0}},{{1,1,0}}};
            mesh.matrix={0.1f,0,0,0,0,0.09f,0,0,0,0,1,0,-0.6f,y,0,1};
            mesh.complete_local_topology=true;
            current.rows.push_back(*jfg::sprite_row(i,old.asset==0?8U:old.asset,mesh));
        }
        require(jfg::match_rotated_sprite_rows(previous,current,meshes,frame)==4);
        for(unsigned i=0;i<4;++i)
            require(std::abs(frame.transforms[i].previous[13]-previous.rows[(i+3)%4].y())<1.0e-5f);
        frame.transforms.assign(4,{});
        auto wrapped=current;
        wrapped.rows.front().transform[13]+=0.6f;
        require(!jfg::match_rotated_sprite_rows(previous,wrapped,meshes,frame));
        auto different_clip=current;
        different_clip.clip.left++;
        require(!jfg::match_rotated_sprite_rows(previous,different_clip,meshes,frame));
        current.rows[2].asset=99;
        require(!jfg::match_rotated_sprite_rows(previous,current,meshes,frame));
    }
    {
        const jfg::PresentationSpriteClip clip{0,1,92,288,220,600,600};
        jfg::SpriteRows old{clip,{}},now{clip,{}};
        std::vector<jfg::PresentationMesh> meshes(4);
        jfg::PresentationHistoryFrame frame;
        frame.transforms.resize(4);
        frame.source_interval={3,60};
        for (unsigned i=0;i<4;++i) {
            auto& mesh=meshes[i];
            mesh.positions={{{0,0,0}},{{1,1,0}}};
            mesh.matrix={0.1f,0,0,0,0,0.1f,0,0,0,0,1,0,-0.6f,0.12f*static_cast<float>(i),0,1};
            const auto prior=mesh.matrix;
            old.rows.push_back(*jfg::sprite_row(i,i%3,mesh));
            mesh.matrix[13]+=0.04f;
            now.rows.push_back(*jfg::sprite_row(i,i==2?7U:i%3,mesh));
            if (i!=2) frame.transforms[i]={prior,true};
        }
        require(jfg::match_rotated_sprite_rows(old,now,meshes,frame)==1);
        require(frame.transforms[2].previous==old.rows[2].transform);
        frame.transforms[2]={};
        now.rows[1].asset=8U;
        require(!jfg::match_rotated_sprite_rows(old,now,meshes,frame));
    }
    {
        // Two different weapons establish the signed displacement around the half-slot boundary.
        const jfg::PresentationSpriteClip clip{0,1,92,288,220,600,600};
        for (float travel:{13.0f,13.5f,14.0f}) {
            jfg::SpriteRows old{clip,{}},now{clip,{}};
            std::vector<jfg::PresentationMesh> meshes(4);
            jfg::PresentationHistoryFrame frame;
            frame.source_interval={3,60};
            frame.transforms.resize(4);
            const unsigned prior_assets[]{1,2,3,1},new_assets[]{3,1,4,3};
            for (unsigned i=0;i<4;++i) {
                auto& mesh=meshes[i];
                mesh.positions={{{0,0,0}},{{1,1,0}}};
                mesh.matrix={0.1f,0,0,0,0,0.1f,0,0,0,0,1,0,-0.6f,(27.0f*static_cast<float>(i)-32.0f)/200.0f,0,1};
                old.rows.push_back(*jfg::sprite_row(i,prior_assets[i],mesh));
                mesh.matrix[13]+=(travel-27.0f)/200.0f;
                now.rows.push_back(*jfg::sprite_row(i,new_assets[i],mesh));
            }
            require(jfg::match_rotated_sprite_rows(old,now,meshes,frame)==4);
            for (unsigned i=0;i<4;++i)
                require(std::abs(frame.transforms[i].previous[13]-(now.rows[i].y()-travel/200.0f))<1e-5f);
        }
    }
    {
        // Moving downward recycles the last row to the leading edge. The three
        // remaining rows overlap their previous positions at a different sorted rank.
        const jfg::PresentationSpriteClip clip{0,1,92,288,220,600,600};
        jfg::SpriteRows old{clip,{}},now{clip,{}};
        for (unsigned i=0;i<4;++i) {
            const float y=0.12f*static_cast<float>(i);
            old.rows.push_back({i,i+1,
                {0.1f,0,0,0,0,0.08f,0,0,0,0,1,0,-0.6f,y,0,1}});
        }
        std::vector<jfg::PresentationMesh> meshes(4);
        const unsigned assets[]={2,3,5,3};
        const int ranks[]={1,2,0,-1};
        for (unsigned i=0;i<4;++i) {
            const float y=0.12f*static_cast<float>(ranks[i])+0.025f;
            auto& m=meshes[i];m.positions={{{0,0,0}},{{1,1,0}}};
            m.matrix={0.1f,0,0,0,0,0.08f,0,0,0,0,1,0,-0.6f,y,0,1};
            now.rows.push_back(*jfg::sprite_row(i,assets[i],m));
        }
        jfg::PresentationHistoryFrame frame;frame.source_interval={4,60};frame.transforms.resize(4);
        require(jfg::match_rotated_sprite_rows(old,now,meshes,frame)==4);
        for (unsigned i=0;i<4;++i)
            require(std::abs(frame.transforms[i].previous[13]-0.12f*static_cast<float>(ranks[i]))<1.0e-5f);
        // One unchanged weapon keeps its draw slot. Its independent row motion
        // still corroborates the unchanged weapon that switched draw slots.
        std::swap(now.rows[1],now.rows[2]);
        frame.transforms.assign(4,{});
        require(jfg::match_rotated_sprite_rows(old,now,meshes,frame)==4);
        // Narrow icons need not overlap their previous pixels during a rapid scroll.
        for (auto& mesh:meshes) mesh.positions[1][1]=0.01f;
        for (auto& row:now.rows) row=*jfg::sprite_row(row.matrix,row.asset,meshes[row.matrix]);
        old.rows.pop_back();
        frame.transforms.assign(4,{});
        require(jfg::match_rotated_sprite_rows(old,now,meshes,frame)==4);
    }
    {
        jfg::PresentationHistory history;
        constexpr unsigned hz = 46'875'000;
        history.record({}, 10, true, false, {11, 7'835'200, hz});
        history.record({}, 12, false, false, {13, 9'402'240, hz});
        const auto frame = history.record({}, 14, true, false, {15, 10'969'280, hz});
        require(frame.source_interval.ticks == 4);
        require(frame.source_interval.elapsed_cycles == 3'134'080);
        require(frame.source_interval.count_frequency == hz);
        const auto cut = history.record({}, 29, true, false, {30, 22'722'080, hz});
        require(!cut.source_interval);
    }
    {
        const jfg::PresentationInterval pal{3U,50U};
        int counters=0;
        jfg::record_presentation_sequence(&counters,103U,pal);
        require(jfg::presentation_sequence_interval(&counters)==pal);
        auto frame=std::make_shared<jfg::PresentationHistoryFrame>();
        frame->scene=true;frame->source_interval=pal;
        require(jfg::workload_presentation_interval(frame,pal.rate_hint())==pal);
        require(!jfg::workload_presentation_interval(frame,0U)); // Failed blur pair.
        frame->defer_to_blur=true;
        require(!jfg::workload_presentation_interval(frame,pal.rate_hint()));
        frame->defer_to_blur=false;frame->scene=false;
        require(!jfg::workload_presentation_interval(frame,pal.rate_hint()));
        require(jfg::workload_presentation_interval(nullptr,30U)==jfg::PresentationInterval{1U,30U});
        jfg::publish_presentation_snapshot(&counters,frame);
        jfg::publish_presentation_snapshot(&counters,nullptr);
        require(!jfg::presentation_sequence_interval(&counters));
    }
    {
        jfg::PresentationMesh mesh;
        mesh.key={1U};mesh.positions={{{0.0f,0.0f,0.0f}}};
        mesh.matrix={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
        jfg::PresentationHistory history;history.set_vi_rate(50U);
        history.record({mesh},100U,true);
        std::uint64_t tick=100U;
        for (unsigned delta : {3U,4U,6U,2U,5U,1U}) {
            tick+=delta;mesh.matrix[12]+=0.01f;
            auto frame=history.record({mesh},tick,true);
            require(frame.source_interval==jfg::PresentationInterval{delta,50U});
            require(frame.transforms[0].matched);
        }
        require(!history.record({mesh},tick,true).source_interval);
        require(!history.record({mesh},tick+7U,true).source_interval);
    }

    {
        int owner=0;auto frame=std::make_shared<jfg::PresentationHistoryFrame>();
        frame->tick=103U;frame->scene=true;frame->vi_rate=50U;
        jfg::publish_presentation_snapshot(&owner,frame);
        require(!jfg::presentation_next_scene_due(100U,7U,120U));
        require(jfg::presentation_next_scene_due(100U,8U,120U)==103U);
        const jfg::PresentationSpriteClip opening{1,4,92,288,220,488,552};
        require(opening.at(0.0f)==488 && opening.at(0.5f)==520 && opening.at(1.0f)==552);
        auto closing=opening;
        std::swap(closing.previous_bottom,closing.bottom);
        require(opening.same_list(closing) && closing.at(0.25f)==536);
        ++closing.left;
        require(!opening.same_list(closing));
        require(!jfg::presentation_next_scene_due(100U,8U,120U,{5U,50U}));
        frame->vi_rate=60U;require(jfg::presentation_next_scene_due(100U,6U,120U)==103U);
        require(!jfg::presentation_next_scene_due(100U,8U,120U,{5U,60U}));
        frame->scene=false;require(!jfg::presentation_next_scene_due(100U,8U,120U));
        jfg::publish_presentation_snapshot(&owner,nullptr);
    }
    {
        jfg::PresentationHistory pal;pal.set_vi_rate(50U);
        require(pal.record({},100,true).source_interval.rate_hint()==0U);
        auto frame=pal.record({},102,true);require(frame.source_interval.rate_hint()==25U && frame.vi_rate==50U);
        require(pal.record({},107,true).source_interval.rate_hint()==10U);
        require(pal.record({},110,true).source_interval == jfg::PresentationInterval{3U,50U});
        pal.set_vi_rate(60U);require(pal.record({},112,true).source_interval.rate_hint()==0U);
        require(pal.record({},115,true).source_interval.rate_hint()==20U);
        bool rejected=false;try {pal.set_vi_rate(0U);}catch(const std::invalid_argument&) {rejected=true;}
        require(rejected && pal.vi_rate()==60U);
    }

    // The worker's preflight gate must equal the gate recorded by geometry,
    // including offscreen passes, repeat ticks, cadence changes and resets.
    {
        jfg::PresentationHistory history;
        for (const auto tick : {10ULL, 12ULL, 12ULL, 15ULL, 20ULL, 26ULL, 30ULL, 29ULL, 31ULL}) {
            const bool expected = history.has_continuous_cadence(tick, true);
            require(!history.has_continuous_cadence(tick, false));
            require(history.record({}, tick, false).source_interval.rate_hint() == 0U);
            require((history.record({}, tick, true).source_interval.rate_hint() != 0U) == expected);
        }
    }

    // A captured stationary bridge near cancellation. Guest concatenation is
    // world * (view * projection), with single-precision paired sums.
    // Reassociation in double rejects this valid signed 16.16 endpoint.
    {
        jfg::RigidPresentationPose precise{{0.0f,0.0f,0.796875f,0.0f,-0.0f,0.796875f,0.0f,0.0f,-0.796875f,-0.0f,0.0f,0.0f,1331.0f,0.0f,882.0f,1.0f},{-0.99926477670669556f,-0.0f,0.038340121507644653f,0.0f,-0.0f,1.0f,0.0f,0.0f,-0.038340121507644653f,0.0f,-0.99926477670669556f,0.0f,1368.890380859375f,-40.010002136230469f,1518.405029296875f,1.0f},{1.5415109395980835f,0.0f,0.0f,0.0f,0.0f,2.0553479194641113f,0.0f,0.0f,0.0f,0.0f,-1.0013341903686523f,-1.0f,0.0f,0.0f,-20.013341903686523f,0.0f}};
        auto endpoint=std::array<float,16>{-0.0471038818359375f,0.0f,0.7973480224609375f,0.796295166015625f,0.0f,1.637847900390625f,0.0f,0.0f,1.2274932861328125f,0.0f,0.0305938720703125f,0.030548095703125f,7.789031982421875f,-82.234466552734375f,-709.01556396484375f,-688.084228515625f};
        require(jfg::rigid_pose_matches_matrix(precise,endpoint));
        endpoint[12]+=0.01f;
        require(!jfg::rigid_pose_matches_matrix(precise,endpoint));
        endpoint[12]=std::numeric_limits<float>::infinity();
        require(!jfg::rigid_pose_matches_matrix(precise,endpoint));
    }

    // A stationary owned bridge must not stop at source cadence merely
    // because one of its vertices crosses the camera plane during a small pan.
    const std::array<float,16> identity{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    const std::array<float,16> perspective{1,0,0,0,0,1,0,0,0,0,1,1,0,0,-1,0};
    jfg::PresentationMesh bridge;
    bridge.key={10,11,12}; bridge.positions={{{1,0,0.005f}},{{0,0,10}}};
    bridge.matrix=perspective;
    auto pan=bridge; pan.matrix[14]=-1.01f; pan.matrix[15]=-0.01f;
    require(!jfg::continuous_presentation_motion(bridge,pan));
    jfg::RigidPresentationPose pose{identity,identity,perspective};
    auto next_pose=pose; next_pose.view[14]=-0.01f;
    require(jfg::rigid_pose_matches_matrix(pose,bridge.matrix));
    require(jfg::rigid_pose_matches_matrix(next_pose,pan.matrix));
    bridge.rigid_pose=pose; pan.rigid_pose=next_pose;
    require(jfg::continuous_presentation_motion(bridge,pan));
    jfg::PresentationHistory bridge_history;
    bridge_history.record({bridge},200,true);
    require(bridge_history.record({pan},202,true).transforms[0].matched);
    {
        auto camera_a=bridge,camera_b=pan;
        camera_a.rigid_pose.reset();camera_b.rigid_pose.reset();
        camera_a.camera_owner=camera_b.camera_owner=std::array<std::uint64_t,2>{77,1};
        camera_a.camera_pose=pose;camera_b.camera_pose=next_pose;camera_b.key={45,46};
        auto camera_part=camera_b;camera_part.key={51,52};
        camera_part.complete_local_topology=false;
        jfg::PresentationHistory direct;direct.record({camera_a},300,true);
        auto camera_result=direct.record({camera_b,camera_part},302,true);
        require(camera_result.transforms[0].matched && camera_result.transforms[1].matched);
        require(camera_result.transforms[0].previous==camera_a.matrix);
        auto wrong_camera=camera_part;wrong_camera.camera_pose->view[0]=2;
        jfg::PresentationHistory conflict;conflict.record({camera_a},300,true);
        camera_result=conflict.record({camera_b,wrong_camera},302,true);
        require(!camera_result.transforms[0].matched && !camera_result.transforms[1].matched);
        jfg::PresentationHistory reversed;reversed.record({camera_a},300,true);
        camera_result=reversed.record({wrong_camera,camera_b},302,true);
        require(!camera_result.transforms[0].matched && !camera_result.transforms[1].matched);
        auto camera_cut=camera_b;camera_cut.camera_pose->view[12]=300;camera_cut.matrix[12]=300;
        jfg::PresentationHistory cut_history;cut_history.record({camera_a},300,true);
        require(!cut_history.record({camera_cut},302,true).transforms[0].matched);
        auto new_camera=camera_b;new_camera.camera_owner->at(0)++;
        jfg::PresentationHistory new_history;new_history.record({camera_a},300,true);
        require(!new_history.record({new_camera},302,true).transforms[0].matched);
        auto bad_camera_vertex=camera_b;bad_camera_vertex.positions[0][0]=std::numeric_limits<float>::infinity();
        jfg::PresentationHistory bad_history;bad_history.record({camera_a},300,true);
        require(!bad_history.record({bad_camera_vertex},302,true).transforms[0].matched);
        auto anchored_a=camera_a,anchored_b=camera_a;
        anchored_a.positions=anchored_b.positions={{{0,0,10}}};
        anchored_b.camera_pose->projection[0]=2.0f; // Doesn't describe emitted bytes.
        jfg::PresentationHistory fallback_history;fallback_history.record({anchored_a},300,true);
        require(fallback_history.record({anchored_b},302,true).transforms[0].matched);
        jfg::PresentationHistory gap_history;gap_history.record({camera_a},300,true);
        gap_history.record({},302,true);
        require(!gap_history.record({camera_b},304,true).transforms[0].matched);
    }
    // A camera-relative sky retains native product operands; folding them
    // is only a continuity representation. Changing native claims must fail
    // even when the folded claim happens to agree.
    {
        auto a=bridge,b=pan;a.rigid_pose.reset();b.rigid_pose.reset();
        a.camera_owner=b.camera_owner=std::array<std::uint64_t,2>{88,0x534B590000000001ULL};
        a.camera_pose=pose;b.camera_pose=next_pose;
        a.camera_pose->world[12]=1000;a.camera_pose->view[12]=-1000;
        b.camera_pose->world[12]=1001;b.camera_pose->view[12]=-1001;
        a.camera_motion_pose=pose;b.camera_motion_pose=next_pose;b.key={601};
        require(jfg::rigid_pose_matches_matrix(*a.camera_pose,a.matrix));
        require(jfg::rigid_pose_matches_matrix(*b.camera_pose,b.matrix));
        jfg::PresentationHistory sky;sky.record({a},300,true);
        require(sky.record({b},302,true).transforms[0].matched);
        auto corrupt=b;corrupt.camera_pose->world[12]+=1;
        jfg::PresentationHistory bad;bad.record({a},300,true);
        require(!bad.record({corrupt},302,true).transforms[0].matched);
        corrupt.key={602};
        jfg::PresentationHistory conflict;conflict.record({a},300,true);
        const auto disagree=conflict.record({b,corrupt},302,true);
        require(!disagree.transforms[0].matched&&!disagree.transforms[1].matched);
        auto cut=b;cut.camera_motion_pose->view[12]=300;
        jfg::PresentationHistory cuts;cuts.record({a},300,true);
        require(!cuts.record({cut},302,true).transforms[0].matched);
        auto retired=b;retired.camera_owner->at(0)++;
        jfg::PresentationHistory lifetime;lifetime.record({a},300,true);
        require(!lifetime.record({retired},302,true).transforms[0].matched);
    }
    // A distant triangle can barely move on screen across a real camera cut.
    // Its matching shape must not drag every near mesh sharing that camera.
    {
        auto far_a=bridge,far_b=bridge;
        far_a.rigid_pose.reset(); far_b.rigid_pose.reset();
        far_a.positions=far_b.positions={{{0,0,10000}},{{10,0,10000}},{{0,10,10000}}};
        far_a.camera_owner=far_b.camera_owner=std::array<std::uint64_t,2>{92,1};
        far_a.camera_pose=pose;far_b.camera_pose=pose;
        far_b.camera_pose->view[12]=300;far_b.matrix[12]=300;
        require(jfg::continuous_presentation_motion(far_a,far_b));
        require(!jfg::continuous_owned_camera_motion(*far_a.camera_pose,*far_b.camera_pose));
        jfg::PresentationHistory cut_veto;cut_veto.record({far_a},300,true);
        require(!cut_veto.record({far_b},302,true).transforms[0].matched);
        auto near_b=far_b;near_b.key={901};near_b.camera_owner.reset();
        near_b.camera_pose.reset();near_b.positions={{{1,0,10}}};
        jfg::PresentationHistory shared_cut;shared_cut.record({far_a},300,true);
        const auto blocked=shared_cut.record({far_b,near_b},302,true);
        require(!blocked.transforms[0].matched && !blocked.transforms[1].matched);
        auto smooth_b=far_b;smooth_b.camera_pose->view[12]=10;smooth_b.matrix[12]=10;
        jfg::PresentationHistory smooth;smooth.record({far_a},300,true);
        require(smooth.record({smooth_b},302,true).transforms[0].matched);
        // An independent camera/matrix remains eligible in the same scene.
        auto other_a=far_a,other_b=smooth_b;
        other_a.camera_owner=other_b.camera_owner=std::array<std::uint64_t,2>{92,2};
        other_a.key=other_b.key={902};
        jfg::PresentationHistory multiple;multiple.record({far_a,other_a},300,true);
        const auto split=multiple.record({far_b,other_b},302,true);
        require(!split.transforms[0].matched && split.transforms[1].matched);
    }
    auto teleported=next_pose; teleported.view[12]=300;
    require(!jfg::stationary_rigid_camera_motion(pose,teleported));
    auto turn=pose; turn.view[0]=turn.view[10]=0; turn.view[2]=1;turn.view[8]=-1;
    require(!jfg::stationary_rigid_camera_motion(pose,turn));
    auto changed_model=next_pose; changed_model.world[12]=0.5f;
    require(!jfg::stationary_rigid_camera_motion(pose,changed_model));
    require(!jfg::rigid_pose_matches_matrix(changed_model,pan.matrix));
    auto zoom=next_pose; zoom.projection[0]=2;
    require(!jfg::stationary_rigid_camera_motion(pose,zoom));
    {
        auto small_zoom=next_pose;
        small_zoom.projection[0]*=1.01f;small_zoom.projection[5]*=1.01f;
        require(!jfg::stationary_rigid_camera_motion(pose,small_zoom));
        require(jfg::continuous_owned_camera_motion(pose,small_zoom));
        require(jfg::continuous_owned_camera_motion(small_zoom,pose));
        auto aspect=small_zoom;aspect.projection[5]=pose.projection[5];
        require(!jfg::continuous_owned_camera_motion(pose,aspect));
        auto depth=small_zoom;depth.projection[14]+=0.01f;
        require(!jfg::continuous_owned_camera_motion(pose,depth));
        auto abrupt=small_zoom;abrupt.projection[0]=abrupt.projection[5]=1.03f;
        require(!jfg::continuous_owned_camera_motion(pose,abrupt));
        auto reflected=small_zoom;reflected.projection[11]*=-1.0f;
        require(!jfg::continuous_owned_camera_motion(pose,reflected));
        auto nonfinite=small_zoom;nonfinite.projection[0]=std::numeric_limits<float>::infinity();
        require(!jfg::continuous_owned_camera_motion(pose,nonfinite));
        auto moving_cut=small_zoom;moving_cut.view[12]=300;
        require(!jfg::continuous_owned_camera_motion(pose,moving_cut));
        auto first=bridge,last=pan;
        first.rigid_pose.reset();last.rigid_pose.reset();
        first.camera_owner=last.camera_owner=std::array<std::uint64_t,2>{78,1};
        first.camera_pose=pose;last.camera_pose=small_zoom;
        last.matrix[0]*=1.01f;last.matrix[5]*=1.01f;last.key={501};
        jfg::PresentationHistory zoom_history;zoom_history.record({first},300,true);
        require(zoom_history.record({last},302,true).transforms[0].matched);
    }
    auto singular=next_pose;singular.view[0]=0;
    require(!jfg::stationary_rigid_camera_motion(pose,singular));
    auto table_view=next_pose;table_view.view[5]=table_view.view[10]=0.9993437f;
    require(jfg::stationary_rigid_camera_motion(pose,table_view));
    auto scaled_view=next_pose;scaled_view.view[5]=0.99f;
    require(!jfg::stationary_rigid_camera_motion(pose,scaled_view));

    auto nan=next_pose;nan.view[12]=std::numeric_limits<float>::quiet_NaN();
    require(!jfg::stationary_rigid_camera_motion(pose,nan));
    require(!jfg::rigid_pose_matches_matrix(nan,pan.matrix));
    auto recycled=pan;recycled.key.push_back(99);
    require(!bridge_history.record({recycled},204,true).transforms[0].matched);
    auto invalid_vertex=pan;invalid_vertex.positions[0][0]=std::numeric_limits<float>::infinity();
    require(!jfg::continuous_presentation_motion(bridge,invalid_vertex));

    require(jfg::parse_render_fps("") == 0U);
    require(jfg::parse_render_fps("60") == 60U);
    require(jfg::parse_render_fps("360") == 360U);
    require(jfg::parse_render_fps("1000") == 1000U);
    for (auto text : {"59", "1001", "-60", "60hz", " 60", "999999999999"})
        require(!jfg::parse_render_fps(text));
    jfg::PresentationMesh a;
    a.key = {1,2,3}; a.positions = {{{0,0,0}}, {{0.1f,0,0}}, {{0,0.1f,0}}};
    a.matrix = {1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    jfg::PresentationHistory history;
    require(!history.record(std::vector<jfg::PresentationMesh>{a},100,true).transforms[0].matched);
    auto b=a; b.matrix[12]=0.1f;
    const auto second=history.record(std::vector<jfg::PresentationMesh>{b},102,true);
    require(second.source_interval.rate_hint()==30 && second.transforms[0].matched);
    require(second.transforms[0].previous==a.matrix);
    history.record({},103,false);
    b.matrix[12]=0.2f;
    require(history.record(std::vector<jfg::PresentationMesh>{b},104,true).transforms[0].matched);
    auto cut=b; cut.matrix[12]=1;
    require(!history.record(std::vector<jfg::PresentationMesh>{cut},106,true).transforms[0].matched);
    std::vector<jfg::PresentationMesh> duplicates{cut,cut};
    const auto duplicate=history.record(duplicates,108,true);
    require(!duplicate.transforms[0].matched && !duplicate.transforms[1].matched);
    require(!history.record(std::vector<jfg::PresentationMesh>{cut},110,true).transforms[0].matched);
    require(history.record(std::vector<jfg::PresentationMesh>{cut},112,true).transforms[0].matched);
    require(!history.record(std::vector<jfg::PresentationMesh>{cut},200,true).transforms[0].matched);
    cut.key.push_back(9);
    require(!history.record(std::vector<jfg::PresentationMesh>{cut},202,true).transforms[0].matched);
    auto invalid=cut; invalid.matrix[0]=std::numeric_limits<float>::quiet_NaN();
    require(!history.record(std::vector<jfg::PresentationMesh>{invalid},204,true).transforms[0].matched);
    // Two touching batches share one transform. A changed/cull-split batch
    // must follow the same motion as its exact-geometry anchor.
    auto left=a; auto right=a; right.key={4,5,6};
    jfg::PresentationHistory coherent;
    coherent.record({left,right},100,true);
    left.matrix[12]=right.matrix[12]=0.1f;
    right.key.push_back(7); // Topology changed; the transform did not split.
    auto together=coherent.record({left,right},102,true);
    require(together.transforms[0].matched && together.transforms[1].matched);
    require(together.transforms[0].previous==together.transforms[1].previous);
    const auto midpoint=[&](size_t i) {
        return 0.5f*together.transforms[i].previous[12]+0.05f;
    };
    require(midpoint(0)==midpoint(1));

    // Unsafe mixed-transform geometry holds the entire shared transform.
    jfg::PresentationHistory blocked;
    blocked.record({a,a},100,true);
    auto distinct=a; distinct.key={4,5,6};
    blocked.record({a,distinct},102,true);
    left=a; left.matrix[12]=0.1f;
    distinct.matrix=left.matrix; distinct.eligible=false;
    const auto held=blocked.record({left,distinct},104,true);
    require(!held.transforms[0].matched && !held.transforms[1].matched);

    // Different old transforms converging at the same matrix are ambiguous.
    jfg::PresentationHistory conflict;
    right=a; right.key={4,5,6}; right.matrix[12]=0.2f;
    conflict.record({a,right},100,true);
    right.matrix[12]=left.matrix[12]=0.1f;
    const auto ambiguous=conflict.record({left,right},102,true);
    require(!ambiguous.transforms[0].matched && !ambiguous.transforms[1].matched);
    // A changing 30/20 Hz cadence is valid motion. Shadow submissions do
    // not consume the scene's previous timestamp; cuts still reject it.
    jfg::PresentationHistory variable;
    auto moving=a;
    variable.record({moving},100,true);
    moving.matrix[12]=0.05f;
    require(variable.record({moving},102,true).source_interval.rate_hint()==30);
    variable.record({},103,false);
    moving.matrix[12]=0.10f;
    const auto slower=variable.record({moving},105,true);
    require(slower.source_interval.rate_hint()==20 && slower.transforms[0].matched);
    require(slower.transforms[0].previous[12]==0.05f);
    moving.matrix[12]=0.15f;
    const auto faster=variable.record({moving},107,true);
    require(faster.source_interval.rate_hint()==30 && faster.transforms[0].matched);
    require(faster.transforms[0].previous[12]==0.10f);
    moving.matrix[12]=1.0f;
    require(!variable.record({moving},110,true).transforms[0].matched);
    require(variable.record({moving},114,true).transforms[0].matched);
    require(variable.record({moving},118,true).source_interval.rate_hint()==15);
    // A missed update and recovery are timing changes, not camera cuts.
    // These intervals occur in the owner's later-cave capture.
    jfg::PresentationHistory missed;
    auto late=a;
    std::uint64_t tick=1000;
    missed.record({late},tick,true);
    for (const unsigned interval : {2U,4U,2U,1U,3U,6U,2U}) {
        tick+=interval;late.matrix[12]+=0.01f;
        const auto sample=missed.record({late},tick,true);
        require(sample.source_interval.rate_hint()==60U/interval && sample.transforms[0].matched);
        require(sample.transforms[0].previous[12]<late.matrix[12]);
    }
    late.matrix[12]+=1.0f;
    require(!missed.record({late},tick+4U,true).transforms[0].matched);
    require(!missed.record({late},tick+40U,true).transforms[0].matched);
    require(!missed.record({late},tick+40U,true).transforms[0].matched);
    // A living sprite can change dimensions without becoming another object.
    // Its anchor still interpolates across animated tiling; free/reuse holds.
    auto sprite = a;
    sprite.positions = {{{0,0,0}}};
    sprite.key = {0,0,0,0xFFFFFFFFU,1,0,0,0};
    sprite.matrix[12] = 0;
    auto resized = sprite;
    resized.positions[0][0] = 0.05f;
    resized.key[0] = 123;
    resized.matrix[12] = 0.1f;
    jfg::bind_presentation_billboard(sprite,{71,72,73,74});
    jfg::bind_presentation_billboard(resized,{71,72,73,74});
    jfg::PresentationHistory sprite_history;
    sprite_history.record({sprite},100,true);
    require(sprite_history.record({resized},102,true).transforms[0].matched);
    auto reused_sprite = a;
    reused_sprite.positions = {{{0,0,0}}};
    reused_sprite.key = {0,0,0,0xFFFFFFFFU,1,0,0,0};
    jfg::bind_presentation_billboard(reused_sprite,{75,72,73,74});
    require(!sprite_history.record({reused_sprite},104,true).transforms[0].matched);
    // A texture frame can add another triangle cell without changing the
    // native sprite/anchor. Only the transform is interpolated here.
    auto tiled_sprite = a;
    tiled_sprite.positions = {{{0,0,0}},{{0.05f,0,0}},{{0,0.05f,0}}};
    tiled_sprite.key = {0,0,0,123,0,0,0,456,0,0xFFFFFFFFU,3,0,1,2};
    tiled_sprite.matrix[12] = 0.2f;
    jfg::bind_presentation_billboard(tiled_sprite,{71,72,73,74});
    jfg::PresentationHistory topology_history;
    topology_history.record({resized},100,true);
    require(topology_history.record({tiled_sprite},102,true).transforms[0].matched);
    // Logging must not make the previously missing sprite match work.
    jfg::PresentationHistory logged_sprite, plain_sprite;
    logged_sprite.record({resized},100,true,true);
    plain_sprite.record({resized},100,true,false);
    const auto logged_frame=logged_sprite.record({tiled_sprite},102,true,true);
    const auto plain_frame=plain_sprite.record({tiled_sprite},102,true,false);
    require(logged_frame.source_interval.rate_hint()==plain_frame.source_interval.rate_hint() &&
            logged_frame.transforms[0].matched==plain_frame.transforms[0].matched &&
            logged_frame.transforms[0].previous==plain_frame.transforms[0].previous);
    auto other_asset = a; other_asset.positions = {{{0,0,0}}};
    other_asset.key = {0,0,0,0xFFFFFFFFU,1,0,0,0};
    jfg::bind_presentation_billboard(other_asset,{71,72,99,74});
    require(!topology_history.record({other_asset},104,true).transforms[0].matched);
    auto other_camera = a; other_camera.positions = {{{0,0,0}}};
    other_camera.key = {0,0,0,0xFFFFFFFFU,1,0,0,0};
    jfg::bind_presentation_billboard(other_camera,{71,72,99,75});
    require(!topology_history.record({other_camera},106,true).transforms[0].matched);
    auto teleport_sprite = tiled_sprite; teleport_sprite.matrix[12] = 2.0f;
    jfg::PresentationHistory sprite_cut;
    sprite_cut.record({tiled_sprite},100,true);
    require(!sprite_cut.record({teleport_sprite},102,true).transforms[0].matched);
    // Two conflicting transforms claiming one sprite remain ambiguous.
    auto conflicting_sprite = tiled_sprite; conflicting_sprite.matrix[12]=0.21f;
    jfg::PresentationHistory sprite_ambiguity;
    sprite_ambiguity.record({tiled_sprite},100,true);
    auto sprite_conflict=sprite_ambiguity.record({tiled_sprite,conflicting_sprite},102,true);
    require(!sprite_conflict.transforms[0].matched && !sprite_conflict.transforms[1].matched);
    auto unknown = a;
    const auto original_key = unknown.key;
    jfg::bind_presentation_billboard(unknown,{0,72,73,74});
    require(unknown.key == original_key);

    // Identical rigid crates need actor identity; draw order is not identity.
    auto crate_a=a, crate_b=a;
    crate_a.matrix[12]=0.0f; crate_b.matrix[12]=0.1f;
    jfg::PresentationHistory unbound_crates;
    unbound_crates.record({crate_a,crate_b},100,true);
    const auto unbound=unbound_crates.record({crate_b,crate_a},102,true);
    require(!unbound.transforms[0].matched && !unbound.transforms[1].matched);
    jfg::bind_presentation_rigid(crate_a,{101,102,103,104});
    jfg::bind_presentation_rigid(crate_b,{201,202,103,104});
    jfg::PresentationHistory rigid_history;
    rigid_history.record({crate_a,crate_b},100,true);
    crate_a.matrix[12]=0.01f; crate_b.matrix[12]=0.11f;
    const auto rigid_frame=rigid_history.record({crate_b,crate_a},102,true);
    require(rigid_frame.transforms[0].matched && rigid_frame.transforms[1].matched);
    require(rigid_frame.transforms[0].previous[12]==0.1f &&
            rigid_frame.transforms[1].previous[12]==0.0f);
    auto changed_crate=a;
    changed_crate.matrix[12]=0.02f;
    jfg::bind_presentation_rigid(changed_crate,{301,102,103,104});
    require(!rigid_history.record({changed_crate},104,true).transforms[0].matched);
    jfg::PresentationHistory rigid_geometry;
    rigid_geometry.record({crate_a},100,true);
    crate_a.key.push_back(17); // identity cannot authorize different geometry
    require(!rigid_geometry.record({crate_a},102,true).transforms[0].matched);
    // Reproduced camera stall: equal matrices in distinct slots were marked
    // ineligible, poisoning the whole scenery cohort. Incomplete cross-slot
    // geometry can follow a complete anchor, but cannot invent one itself.
    {
        auto anchor=a, cross_left=a, cross_right=a;
        anchor.key={901};cross_left.key={902};cross_right.key={903};
        anchor.matrix=cross_left.matrix=cross_right.matrix=identity;
        anchor.positions=cross_left.positions=cross_right.positions={{{0,0,0}}};
        require(jfg::allow_shared_matrix_triangle(cross_left,cross_right,cross_left));
        require(cross_left.eligible && cross_right.eligible &&
            !cross_left.complete_local_topology && !cross_right.complete_local_topology);
        jfg::PresentationHistory shared;
        shared.record({anchor,cross_left,cross_right},100,true);
        anchor.matrix[12]=cross_left.matrix[12]=cross_right.matrix[12]=0.1f;
        const auto frame=shared.record({anchor,cross_left,cross_right},102,true);
        for(const auto& transform:frame.transforms)
            require(transform.matched && transform.previous==identity);
        jfg::PresentationHistory unanchored;
        unanchored.record({cross_left,cross_right},100,true);
        const auto no_anchor=unanchored.record({cross_left,cross_right},102,true);
        require(!no_anchor.transforms[0].matched && !no_anchor.transforms[1].matched);
        auto different=cross_right;different.matrix[12]+=0.01f;
        require(!jfg::allow_shared_matrix_triangle(cross_left,different,cross_left));
        require(!cross_left.eligible && !different.eligible);
        require(!shared.record({anchor,cross_left,different},104,true).transforms[0].matched);
        auto invalid_cross=a;invalid_cross.matrix[0]=std::numeric_limits<float>::infinity();
        auto invalid2=invalid_cross;
        require(!jfg::allow_shared_matrix_triangle(invalid_cross,invalid2,invalid_cross));
        invalid_cross=a;invalid_cross.matrix[0]=std::numeric_limits<float>::quiet_NaN();
        invalid2=invalid_cross;
        require(!jfg::allow_shared_matrix_triangle(invalid_cross,invalid2,invalid_cross));
    }
    {
        const std::array<std::array<std::uint32_t,2>,3> source{{{12,44},{24,48},{36,52}}};
        jfg::PresentationMesh foreground_left, foreground_right, other_left, other_right;
        require(jfg::bind_foreground_triangle({&foreground_left,&foreground_right,&foreground_left},source));
        require(foreground_left.key.size()==10 && foreground_right.key.size()==10 && foreground_left.key!=foreground_right.key);
        require(jfg::bind_foreground_triangle({&other_left,&other_right,&other_left},source));
        require(foreground_left.key==other_left.key && foreground_right.key==other_right.key);
        other_left.key.clear();other_right.key.clear();
        require(jfg::bind_foreground_triangle({&other_right,&other_left,&other_left},source));
        require(foreground_left.key!=other_left.key && foreground_right.key!=other_right.key);
        auto missing=source;
        missing[1][1]=0;
        auto before=foreground_left.key;
        require(!jfg::bind_foreground_triangle({&foreground_left,&foreground_right,&foreground_left},missing));
        require(foreground_left.key==before);
    }
    // Reusing and growing a probe table must not retain old slot indices or
    // turn duplicate shapes into anchors. These keys share low hash bits.
    {
        std::vector<jfg::PresentationMesh> shapes;
        for (unsigned i=0;i<96;++i) {
            auto shape=a;shape.key={i*65536U+1U};shape.matrix=identity;
            shape.matrix[12]=static_cast<float>(i)*0.001f;
            shape.positions={{{0,0,1}}};shapes.push_back(shape);
        }
        jfg::PresentationHistory reused;
        reused.record(shapes,100,true);
        for(const auto& transform:reused.record(shapes,102,true).transforms)
            require(transform.matched);
        const auto duplicate_frame=reused.record({shapes[0],shapes[0]},104,true);
        require(!duplicate_frame.transforms[0].matched && !duplicate_frame.transforms[1].matched);
        require(!reused.record({shapes[0]},106,true).transforms[0].matched);
        require(reused.record({shapes[0]},108,true).transforms[0].matched);
        reused.record({},110,true);
        for(const auto& transform:reused.record(shapes,112,true).transforms)
            require(!transform.matched);
        std::reverse(shapes.begin(),shapes.end());
        for(const auto& transform:reused.record(shapes,114,true).transforms)
            require(transform.matched);
    }
    {
        // A new keyed sprite (Mizar fireball/eye sprite) starts from its actor's
        // own previous position instead of holding for one source interval.
        jfg::PresentationMesh sb_scenery;
        sb_scenery.positions={{{0,0,0}}};sb_scenery.key={7U};
        sb_scenery.matrix={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
        jfg::PresentationMesh sb_born;
        sb_born.positions={{{0,0,0}},{{1,0,0}}};sb_born.key={0x42494C4CU,5U,6U};
        sb_born.matrix={1,0,0,0,0,1,0,0,0,0,1,0,0.2f,0,0,1};
        sb_born.birth_translation=std::array<float,4>{-0.1f,0,0,0};
        jfg::PresentationHistory sb_births;
        sb_births.record({sb_scenery},200,true);
        const auto sb_first=sb_births.record({sb_scenery,sb_born},202,true).transforms[1];
        require(sb_first.matched && sb_first.previous[12]==0.1f && sb_first.previous[15]==1.0f);
        // No birth offset: sb_held at the endpoint as before.
        auto sb_plain=sb_born;sb_plain.birth_translation.reset();
        jfg::PresentationHistory sb_held;
        sb_held.record({sb_scenery},200,true);
        require(!sb_held.record({sb_scenery,sb_plain},202,true).transforms[1].matched);
        // A birth offset that would sb_jump across the screen is still a sb_cut.
        auto sb_jump=sb_born;sb_jump.birth_translation=std::array<float,4>{-0.9f,0,0,0};
        jfg::PresentationHistory sb_cut;
        sb_cut.record({sb_scenery},200,true);
        require(!sb_cut.record({sb_scenery,sb_jump},202,true).transforms[1].matched);
    }
  return 0;
}
