#include "renderer_game_fixture.hpp"
#include "jfg/renderer/hidden_ship_thrusters.hpp"
#include "jfg/renderer/keyboard_presentation.hpp"
#include "jfg/renderer/enhanced_shadow_footprint.hpp"
#include "jfg/renderer/tracer_presentation.hpp"
#include "jfg/renderer/attached_effect_history.hpp"
#include "jfg/renderer/camera_trig_precision.hpp"
#include "jfg/renderer/camera_helper_presentation.hpp"
#include "jfg/renderer/door_indicator_presentation.hpp"
#include "jfg/runtime/rt64_overlay_address.hpp"
#include "jfg/renderer/glass_uv_history.hpp"
#include "jfg/renderer/beam_uv_history.hpp"
#include "jfg/renderer/shadow_uv_history.hpp"
#include "jfg/renderer/shadow_presentation.hpp"
#include "jfg/renderer/presentation_identity.hpp"
#include "jfg/renderer/semantic_presentation.hpp"
#include <cstdlib>
#include <limits>
#include <random>
#include <source_location>
#include <cstdio>
static void require(bool v,const std::source_location location=std::source_location::current()) {
  if (!v) {
    std::fprintf(stderr,"Semantic presentation check failed at line %u\n",location.line());
    std::abort();
  }
}
int main() {
  {
    // A HUD transform can share the sight matrix. Only the target display
    // list's four triangle records and its twelve DKR vertices own the sight.
    std::vector<std::uint8_t> bytes(0x4000);
    jfg::PresentationIdentityTracker tracker{jfg::test::renderer_layout};
    constexpr unsigned matrix=0x80001000U,vertices=0xD011C0U,triangles=vertices+120U;
    const auto resolve=[](unsigned address){return address-0xD00000U;};
    tracker.aim_sight(bytes,matrix,vertices,triangles,3,7,100,27);
    const auto scene=tracker.capture(bytes,102,resolve);
    require(scene.aim_sights.size()==1U);
    const auto& sight=scene.aim_sights.front();
    require(sight.player==3 && sight.weapon==7 && sight.matrix==0x1000U && sight.draw_serial==27);
    for (unsigned corner=0;corner<12;++corner)
      require(sight.owns_corner(0x11C0U+10U*corner,0x1238U+16U*(corner/3U)+4U*(1U+corner%3U)));
    require(!sight.owns_corner(0x11C1U,0x123CU));
    require(!sight.owns_corner(0x1238U,0x123CU));
    require(!sight.owns_corner(0x11C0U,0x1238U));
    require(!sight.owns_corner(0x11C0U,0x127CU));
    require(tracker.capture(bytes,102,[](unsigned a){return a;}).aim_sights.empty());
    bytes[0x1000]=1;
    require(tracker.capture(bytes,103,resolve).aim_sights.empty());
    bytes[0x1000]=0;
    require(tracker.capture(bytes,107,resolve).aim_sights.empty());
  }

  {
    // Synthetic two-pose mesh wider than its legacy mask. A metadata batch has
    // deliberately invalid joint bytes; it must not become shadow geometry.
    std::vector<std::uint8_t> data(0x100000);
    const auto w8=[&](unsigned a,unsigned v){data[a^3U]=std::uint8_t(v);};
    const auto w16=[&](unsigned a,unsigned v){w8(a,v>>8);w8(a+1,v);};
    const auto w32=[&](unsigned a,unsigned v){std::memcpy(data.data()+a,&v,4);};
    w32(0x140,0x200);w32(0x16c,0x300);w8(0x21f,1);
    w32(0x300,0x400);w32(0x400,0x500);w32(0x404,0x600);
    w32(0x410,0x900);w32(0x414,0xa00);w8(0x54e,1);w8(0x54f,1);
    w16(0x512,4);w16(0x514,2);w16(0x516,2);w32(0x524,0x700);
    w32(0x520,0xb00);w8(0xb01,0);w8(0xb02,1);w8(0xb03,2);
    for(unsigned a:{0x900U,0xa00U})for(unsigned k:{0U,5U,10U,15U})w16(a+k*2,1);
    w16(0xa00+12*2,10); // Previous pose reaches ten units further.
    const std::array<std::array<int,3>,3> xyz{{{-25,10,-25},{25,10,-25},{0,10,25}}};
    for(unsigned i=0;i<3;++i)for(unsigned c=0;c<3;++c)w16(0x600+i*10+c*2,unsigned(xyz[i][c]));
    w8(0x704,3);w8(0x705,3);w16(0x716,3);w16(0x718,1);
    w32(0x71c,0);w8(0x711,255);w8(0x714,255); // Degenerate helper face, independent of flags.
    w16(0x726,4);w16(0x728,2);
    jfg::PresentationGuestView view(data);
    const std::array<std::array<float,2>,4> small{{{17,17},{-17,17},{-17,-17},{17,-17}}};
    auto result=jfg::enhanced_shadow_footprint(jfg::test::renderer_layout,view,0x100,small,{0,0},{-10,10});
    require(result&&result->expanded&&result->vertices==3);
    require(result->points[2][0]<=-28&&result->points[0][0]>=38);
    const std::array<std::array<float,2>,4> large{{{100,100},{-100,100},{-100,-100},{100,-100}}};
    result=jfg::enhanced_shadow_footprint(jfg::test::renderer_layout,view,0x100,large,{0,0},{0,0});
    require(result&&!result->expanded&&result->points==large);
    result=jfg::enhanced_shadow_footprint(jfg::test::renderer_layout,view,0x100,small,{1,0},{-100,0});
    require(result&&result->points[0][0]>=148); // Receiver height/light projection.
    w8(0x701,2);require(!jfg::enhanced_shadow_footprint(jfg::test::renderer_layout,view,0x100,small,{0,0},{0,0}));w8(0x701,0);
    // Native batch ranges are authoritative; no guessed adjacent header count.
    w16(0x514,0);
    require(jfg::enhanced_shadow_footprint(jfg::test::renderer_layout,view,0x100,small,{0,0},{0,0}).has_value());
    w16(0x514,2);
    {
      auto relocated=jfg::test::renderer_layout;
      relocated.header_modelCount=0x25U;relocated.instance_model=0x20U;
      relocated.instance_vertices=0x24U;relocated.instance_palette0=0x28U;
      relocated.instance_palette1=0x2cU;relocated.model_skinned=0x58U;
      relocated.model_boneCount=0x59U;relocated.model_vertexCount=0x40U;
      relocated.model_batchCount=0x42U;relocated.model_faces=0x44U;
      relocated.model_batches=0x48U;
      const auto original=data;
      w8(0x21f,0);w8(0x225,1);w32(0x400,0);w32(0x404,0);w32(0x410,0);w32(0x414,0);
      w32(0x420,0x500);w32(0x424,0x600);w32(0x428,0x900);w32(0x42c,0xa00);
      w8(0x54e,0);w8(0x54f,0);w16(0x512,0);w16(0x516,0);w32(0x520,0);w32(0x524,0);
      w8(0x558,1);w8(0x559,1);w16(0x540,4);w16(0x542,2);w32(0x544,0xb00);w32(0x548,0x700);
      const auto moved=jfg::enhanced_shadow_footprint(relocated,view,0x100,small,{0,0},{-10,10});
      require(moved&&moved->vertices==3&&moved->expanded);
      require(!jfg::enhanced_shadow_footprint(jfg::test::renderer_layout,view,0x100,small,{0,0},{0,0}));
      data=original;
    }
    const auto packed=data;
    const auto packed_bounds=jfg::enhanced_shadow_footprint(jfg::test::renderer_layout,view,0x100,small,{0,0},{-10,10});
    // Receiver sizing can run before conversion, with either/both banks float.
    for(unsigned bank=0;bank<2;++bank) {
      const unsigned address=bank?0xa00U:0x900U;
      for(unsigned k=0;k<16;++k)w32(address+k*4U,std::bit_cast<unsigned>(
          (k==0||k==5||k==10||k==15)?1.0f:(bank&&k==12?10.0f:0.0f)));
      w32(0xa2ed0,bank+1);w32(0xfa658+bank*8,address);w16(0xfa65c+bank*8,1);
      // Native float matrices leave the fourth-column padding undefined.
      for(unsigned k:{3U,7U,11U,15U})w32(address+k*4U,0x7fc00000U);
      const auto mixed=jfg::enhanced_shadow_footprint(jfg::test::renderer_layout,view,0x100,small,{0,0},{-10,10});
      require(mixed&&packed_bounds&&mixed->points==packed_bounds->points);
    }
    w32(0x900+20U,std::bit_cast<unsigned>(std::numeric_limits<float>::quiet_NaN()));
    require(!jfg::enhanced_shadow_footprint(jfg::test::renderer_layout,view,0x100,small,{0,0},{0,0}));
    data=packed;
    // Freshly allocated identity floats are not queued or rendered poses.
    for(unsigned k=0;k<16;++k)w32(0x900+k*4U,std::bit_cast<unsigned>(
        (k==0||k==5||k==10||k==15)?1.0f:0.0f));
    require(!jfg::enhanced_shadow_footprint(jfg::test::renderer_layout,view,0x100,small,{0,0},{0,0}));
    data=packed;
    const auto stack=0x1000U,points=stack+0x54U;
    w32(stack+0x74,0x100);w16(stack+0x80,0);w16(stack+0x82,0);
    for(unsigned i=0;i<4;++i)for(unsigned c=0;c<2;++c)w32(points+i*8+c*4,std::bit_cast<unsigned>(small[i][c]));
    const auto before=data;
    require(!jfg::enhanced_shadow_receiver_query(jfg::test::renderer_layout,data,0x80020954,0x8001e5d0,stack,4,points,false));
    require(data==before); // Original mode is byte-identical.
    require(!jfg::enhanced_shadow_receiver_query(jfg::test::renderer_layout,data,0x80020954,0x8001e5d4,stack,4,points,true));
    require(data==before);
    const auto rounding=std::fegetround();std::fesetround(FE_DOWNWARD);
    result=jfg::enhanced_shadow_receiver_query(jfg::test::renderer_layout,data,0x80020954,0x8001e5d0,stack,4,points,true);
    require(result&&result->expanded&&std::fegetround()==FE_DOWNWARD);std::fesetround(rounding);
    for(unsigned i=0;i<data.size();++i)if(i<points||i>=points+32)require(data[i]==before[i]);
  }

  {
    jfg::ShadowClipGeometry clip;
    clip.receiver={{{-100,0,-100},{100,0,-100},{0,0,100}}};
    clip.projector={{{-10,-10},{10,-10},{10,10},{-10,10}}};
    const auto key=jfg::shadow_receiver_key(clip,123);
    require(key!=0 && jfg::shadow_corner_identity(clip,{-10,0,-10})==0x200U);
    clip.projector[0][0]+=2;clip.projector[3][0]+=2;
    require(jfg::shadow_receiver_key(clip,123)==key);
    require(jfg::shadow_corner_identity(clip,{-8,0,-10})==0x200U);
    require(jfg::shadow_corner_identity(clip,{3,0,2})==0U);
    require(jfg::shadow_corner_identity(clip,{100,0,-100})==0x101U);
    clip.projector={{{-20,-110},{20,-110},{20,-90},{-20,-90}}};
    require(jfg::shadow_corner_identity(clip,{20,0,-100})==0x301U);
    require(jfg::shadow_corner_identity(clip,{-20,0,-100})==0x303U);
    clip.receiver[0][0]+=1;require(jfg::shadow_receiver_key(clip,123)!=key);
    clip.receiver[0][0]=std::numeric_limits<float>::infinity();
    require(jfg::shadow_receiver_key(clip,123)==0U);
    const jfg::PresentationMatrix unit{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    const jfg::PresentationMatrix lens{1.125f,0,0,0,0,1.5f,0,0,0,0,-1,-1,0,0,-10,0};
    jfg::PresentationSceneIdentity shadow_scene;
    jfg::PresentationCameraIdentity shadow_camera;
    shadow_camera.matrix=0x1000;shadow_camera.identity=1;shadow_camera.generation=2;
    shadow_camera.pose={unit,unit,lens};shadow_camera.pose_valid=true;
    shadow_scene.cameras.push_back(shadow_camera);
    require(jfg::presentation_shadow_camera(shadow_scene,lens)!=nullptr);
    shadow_camera.matrix=0x2000;shadow_scene.cameras.push_back(shadow_camera);
    require(jfg::presentation_shadow_camera(shadow_scene,lens)!=nullptr);
    shadow_scene.cameras.back().identity=3;
    require(jfg::presentation_shadow_camera(shadow_scene,lens)==nullptr);
    shadow_scene.cameras.back().pose_valid=false;
    require(jfg::presentation_shadow_camera(shadow_scene,lens)!=nullptr);
    auto different=lens;different[12]=30;
    require(jfg::presentation_shadow_camera(shadow_scene,different)==nullptr);
    require(jfg::presentation_shadow_camera(shadow_scene,unit)==nullptr); // Unknown orthographic path.
    jfg::PresentationShadowIdentity range;range.vertices=0x2000;range.corners={1,2,3,4};
    shadow_scene.shadows.push_back(range);range.vertices=0x3000;shadow_scene.shadows.push_back(range);
    require(jfg::presentation_shadow_vertex(shadow_scene,0x2000)!=nullptr);
    require(jfg::presentation_shadow_vertex(shadow_scene,0x201e)!=nullptr);
    require(jfg::presentation_shadow_vertex(shadow_scene,0x1fff)==nullptr);
    require(jfg::presentation_shadow_vertex(shadow_scene,0x2001)==nullptr);
    require(jfg::presentation_shadow_vertex(shadow_scene,0x2028)==nullptr);
    require(jfg::presentation_shadow_vertex(shadow_scene,0x301e)!=nullptr);
    {
      jfg::ShadowUvHistory uv_history;
      const auto make=[](float x,float z,float shift,unsigned corner,bool matched,bool camera_only) {
        jfg::ShadowUvSample s{{11,22,33,44,0x53484144U,corner},{x*0.5f+10-shift,z*0.5f+10},matched};
        s.position={x,z};s.position_valid=true;s.camera_only=camera_only;return s;
      };
      std::vector<jfg::ShadowUvSample> first{make(0,0,0,0,true,false),make(20,0,0,1,true,false),make(0,20,0,2,true,false)};
      uv_history.record(first,100,true);
      // Clipping replaced every logical corner; geometry must stay on its
      // current floor, while the prior affine projector supplies correct UVs.
      std::vector<jfg::ShadowUvSample> next{make(2,0,1,3,false,true),make(20,2,1,4,false,true),make(2,20,1,5,false,true)};
      const auto motion=uv_history.record(next,102,true);
      for(const auto& d:motion)require(std::abs(d[0]+1.0f)<0.0001f && std::abs(d[1])<0.0001f);
      for(auto& v:next)v.uv[0]-=100;
      for(const auto& d:uv_history.record(next,104,true))require(d[0]==0 && d[1]==0);
      for(const auto& d:uv_history.record(first,108,false))require(d[0]==0 && d[1]==0);
      auto conflicting=first;conflicting.push_back(first[0]);conflicting.back().uv[0]+=1;
      uv_history.record(conflicting,110,true);
      for(const auto& d:uv_history.record(next,112,true))require(d[0]==0 && d[1]==0);
      // A tiny old receiver clip cannot predict a far-away new corner from
      // amplified 1/32-texel rounding, even when its UV delta is small.
      jfg::ShadowUvHistory narrow;
      std::vector<jfg::ShadowUvSample> small{make(0,0,0,0,true,false),make(2,0,0,1,true,false),make(0,2,0,2,true,false)};
      narrow.record(small,100,true);
      const auto bounded=narrow.record(next,102,true);
      require(bounded[1][0]==0 && bounded[1][1]==0 && bounded[2][0]==0 && bounded[2][1]==0);
      auto replacement=next;for(auto& v:replacement)v.key[0]++;
      for(const auto& d:uv_history.record(replacement,114,true))require(d[0]==0 && d[1]==0);
    }
    // A quantized camera and its full-precision source both validate, but the
    // decal must use the actual floor product, including its depth rounding.
    shadow_scene.cameras.resize(1);
    auto& source_camera=shadow_scene.cameras.front();
    source_camera.pose.projection[10]=-1.0013341903686523f;
    source_camera.pose.projection[14]=-20.013341903686523f;
    auto emitted=source_camera.pose.projection;
    for(auto& value:emitted)value=std::trunc(value*65536.0f)/65536.0f;
    require(emitted!=source_camera.pose.projection);
    require(jfg::rigid_pose_matches_matrix(source_camera.pose,emitted));
    const std::array<float,3> floor_point{1331.0f,3.0f,882.0f};
    const auto decal=jfg::shadow_presentation_vertex(shadow_scene,0x2000,emitted,floor_point);
    require(decal.has_value() && decal->sample.valid);
    require(decal->sample.camera==emitted && decal->sample.world==floor_point);
    require(decal->sample.camera!=source_camera.pose.projection);
    shadow_scene.shadows.front().history_valid=false;
    require(jfg::presentation_shadow_vertex(shadow_scene,0x2000)!=nullptr);
    require(!jfg::shadow_presentation_vertex(shadow_scene,0x2000,emitted,floor_point));
    shadow_scene.shadows.front().history_valid=true;
    auto invalid=emitted;invalid[0]+=0.1f;
    require(!jfg::shadow_presentation_vertex(shadow_scene,0x2000,invalid,floor_point));
    require(!jfg::shadow_presentation_vertex(shadow_scene,0x2001,emitted,floor_point));

    // Fractional receiver motion must retain the native lift and must map
    // back to the exact packed point, including negative/truncated values.
    const std::array<float,3> raw_point{30.55f,-102.75f,-104.81f};
    const std::array<float,3> packed_point{30.0f,-100.0f,-104.0f};
    const auto precise=jfg::shadow_precise_position(raw_point,2.0f,packed_point);
    require(precise.has_value() && (*precise)[0]==raw_point[0] && (*precise)[1]==-100.75f);
    require(!jfg::shadow_precise_position(raw_point,0.0f,packed_point));
    require(!jfg::shadow_precise_position(raw_point,-2.0f,packed_point));
    require(!jfg::shadow_precise_position(raw_point,2.0f,{31.0f,-100.0f,-104.0f}));
    require(!jfg::shadow_precise_position({32768.0f,0,0},2.0f,{0,2,0}));
    require(!jfg::shadow_precise_position({NAN,0,0},2.0f,{0,2,0}));
    shadow_scene.shadows.front().precise_positions={*precise};
    const auto smooth_decal=jfg::shadow_presentation_vertex(shadow_scene,0x2000,emitted,packed_point);
    require(smooth_decal && smooth_decal->sample.world==*precise && smooth_decal->sample.camera==emitted);
    // Stale or mismatched fractional data never changes the emitted point.
    const auto native_decal=jfg::shadow_presentation_vertex(shadow_scene,0x2000,emitted,floor_point);
    require(native_decal && native_decal->sample.world==floor_point);

    jfg::ShadowUvHistory uv;
    jfg::ShadowUvSample a{{41,2,3,4,0x53484144U,0x200U},{16,24},true};
    const auto record=[&](auto rows,unsigned tick,bool continuous=true) {
      return uv.record(std::span<const jfg::ShadowUvSample>(rows),tick,continuous);
    };
    require(record(std::array{a},100)[0]==std::array<float,2>{0,0});
    auto b=a;b.uv={20,30};
    require(record(std::array{b},102)[0]==std::array<float,2>{4,6});
    // A clamped mask must not take the short path across a 32-texel wrap.
    b.uv={60,10};require(record(std::array{b},104)[0]==std::array<float,2>{40,-20});
    b.geometry_matched=false;b.uv={64,12};
    require(record(std::array{b},106)[0]==std::array<float,2>{0,0});
    b.geometry_matched=true;b.uv={68,14};
    require(record(std::array{b},108,false)[0]==std::array<float,2>{0,0});
    auto seam=b;seam.uv[0]+=1;
    require(record(std::array{b,seam},110)[0]==std::array<float,2>{0,0});
    require(record(std::array{b},112)[0]==std::array<float,2>{0,0});
    b.key[0]++;require(record(std::array{b},114)[0]==std::array<float,2>{0,0});
    b.uv[0]+=1;require(record(std::array{b},130)[0]==std::array<float,2>{0,0});
  }

  {
    const jfg::PresentationMatrix identity{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    const jfg::PresentationMatrix projection{1.125f,0,0,0,0,1.5f,0,0,0,0,-1,-1,0,0,-10,0};
    jfg::PresentationTracerIdentity tracer{};
    tracer.lifetime=17;tracer.camera=3;tracer.actor=0x80100000;
    tracer.control=0x80110000;tracer.header=0x80120000;tracer.vertices=0x180000;
    tracer.pose.view=identity;tracer.pose.projection=projection;
    tracer.matrix=0xFAB38;
    jfg::PresentationSceneIdentity scene{};scene.tracers.push_back(tracer);
    require(jfg::presentation_tracer_batch(scene,tracer.matrix,0x180000,4));
    require(jfg::presentation_tracer_batch(scene,tracer.matrix,0x180014,2));
    require(!jfg::presentation_tracer_batch(scene,tracer.matrix,0x180014,3));
    require(!jfg::presentation_tracer_batch(scene,tracer.matrix+64,0x180000,4));
    require(!jfg::presentation_tracer_batch(scene,tracer.matrix,0x180001,1));
    scene.tracers.push_back(tracer);
    require(!jfg::presentation_tracer_batch(scene,tracer.matrix,0x180000,4));
    const auto previous=jfg::tracer_presentation_vertex(tracer,0x180000,projection,{10,20,-200});
    require(previous && previous->sample.world==std::array<float,3>{10,20,-200});
    // A turning/translating camera and a moving projectile must retain separate
    // world and camera endpoints even when their transient buffer addresses flip.
    tracer.pose.view={0.8f,0,0.6f,0,0,1,0,0,-0.6f,0,0.8f,0,40,-12,10,1};
    tracer.vertices=0x181000;
    const std::array<float,3> expected{20,20,-200};
    std::array<float,3> local{};
    for(unsigned col=0;col<3;++col) {
      local[col]=tracer.pose.view[12+col];
      for(unsigned row=0;row<3;++row)local[col]+=expected[row]*tracer.pose.view[row*4+col];
    }
    const auto current=jfg::tracer_presentation_vertex(tracer,0x181000,projection,local);
    require(current && current->sample.key==previous->sample.key);
    for(unsigned c=0;c<3;++c)require(std::abs(current->sample.world[c]-expected[c])<0.0001f);
    for(unsigned col=0;col<4;++col) {
      float original=projection[12+col],reconstructed=current->sample.camera[12+col];
      for(unsigned row=0;row<3;++row) {
        original+=local[row]*projection[row*4+col];
        reconstructed+=current->sample.world[row]*current->sample.camera[row*4+col];
      }
      require(std::abs(original-reconstructed)<0.001f);
    }
    // Same-camera movement has quarter-frame world positions at120FPS.
    tracer.pose.view=identity;
    const auto next=jfg::tracer_presentation_vertex(tracer,0x181000,projection,expected);
    jfg::SemanticPresentationHistory tracer_history;
    require(!tracer_history.record({previous->sample},100,true,true)[0].matched);
    const auto endpoint=tracer_history.record({next->sample},102,true,true)[0];
    require(endpoint.matched);
    for(float phase:{0.0f,0.25f,0.5f,0.75f,1.0f})
      require(endpoint.world[0]+(next->sample.world[0]-endpoint.world[0])*phase==10+10*phase);
    tracer.lifetime++;
    const auto reused=jfg::tracer_presentation_vertex(tracer,0x181000,projection,expected);
    require(!tracer_history.record({reused->sample},104,true,true)[0].matched);
    require(!jfg::tracer_presentation_vertex(tracer,0x181001,projection,expected));
    require(!jfg::tracer_presentation_vertex(tracer,0x181028,projection,expected));
    auto bad=projection;bad[0]+=1;
    require(!jfg::tracer_presentation_vertex(tracer,0x181000,bad,expected));
    tracer.pose.view[0]=0;
    require(!jfg::tracer_presentation_vertex(tracer,0x181000,projection,expected));
    tracer.pose.view=identity;tracer.pose.view[12]=std::numeric_limits<float>::quiet_NaN();
    require(!jfg::tracer_presentation_vertex(tracer,0x181000,projection,expected));
  }
  {
    std::array<float,1025> table{};
    for(unsigned i=0;i<table.size();++i)table[i]=static_cast<float>(i)/1024.0f;
    const auto read=[&](unsigned i){require(i<table.size());return table[i];};
    for(unsigned angle=0;angle<65536U;++angle) {
      const auto value=jfg::camera_precision_sine(angle,read);require(value.has_value());
      const unsigned phase=(angle&0x4000U)?0x4000U-(angle&0x3FFFU):(angle&0x3FFFU);
      const float expected=static_cast<float>(phase)/16384.0f*((angle&0x8000U)?-1.0f:1.0f);
      require(*value==expected);
    }
    require(jfg::camera_precision_call(jfg::test::renderer_layout,true,0x80049C34,0x8004A1B4,0x800FA638,0x800FAF78));
    require(jfg::camera_precision_call(jfg::test::renderer_layout,true,0x80049C30,0x80049F4C,0x800FA638,0x800F2A08));
    require(!jfg::camera_precision_call(jfg::test::renderer_layout,true,0x80049C30,0x8004A1B4,0x800FA638,0x800FAF78));
    require(!jfg::camera_precision_call(jfg::test::renderer_layout,true,0x80049C34,0x8004A1B4,0x80100000,0x800FAF78));
    require(!jfg::camera_precision_call(jfg::test::renderer_layout,true,0x80049C34,0x8004A1B4,0x800FA638,0x800FAAB0));
    // Disabling native bug fixes bypasses either camera matrix path.
    require(!jfg::camera_precision_call(jfg::test::renderer_layout,false,0x80049C34,0x8004A1B4,0x800FA638,0x800FAF78));
    require(!jfg::camera_precision_call(jfg::test::renderer_layout,false,0x80049C30,0x80049F4C,0x800FA638,0x800F2A08));
    // Model/world matrices and unrelated return addresses remain native.
    require(!jfg::camera_precision_call(jfg::test::renderer_layout,true,0x80049C34,0x8004A1B4,0x800FA638,0x800F2A08));
    require(!jfg::camera_precision_call(jfg::test::renderer_layout,true,0x80049C34,0x80048D84,0x800FA638,0x800FAF78));
    table[1]=std::numeric_limits<float>::quiet_NaN();
    require(!jfg::camera_precision_sine(1,read));
  }
  // Ship engine cones use the ship palette, but own two custom vertex
  // buffers. Buffer parity must not lose the hull's semantic provenance.
  {
    std::vector<std::uint8_t> bytes(0x100000U,0);
    const auto put8=[&](unsigned a,unsigned v){bytes[(a&0xFFFFFFU)^3U]=static_cast<std::uint8_t>(v);};
    const auto put32=[&](unsigned a,unsigned v){for(unsigned i=0;i<4;++i)put8(a+i,v>>(24-i*8));};
    constexpr unsigned actor=0x80001000U,header=0x80002000U,models=0x80003000U;
    constexpr unsigned instance=0x80004000U,model=0x80005000U,control=0x80006000U;
    constexpr unsigned cone=0x80007000U,other=0x80008000U;
    const auto setup=[&] {
      std::fill(bytes.begin(),bytes.end(),std::uint8_t{0});
      put32(0x800F2CA4U,0x80000100U);put32(0x800F2CA8U,1);put32(0x80000100U,actor);
      put32(actor+0x40,header);put32(actor+0x6c,models);put32(actor+0x68,control);
      put8(actor+0x49,95);put8(header+0x1f,1);put32(models,instance);put32(instance,model);
      put32(instance+4,0x80009000U);put8(model+0x13,4);put8(model+0x4e,1);put8(model+0x4f,4);
      put32(instance+0x10,0x8000A000U);put32(instance+0x14,0x8000A100U);
      for (unsigned i=0;i<2;++i) {
        const auto c=i?other:cone,e=control+i*12U;
        put32(e,c);put8(e+4,192);put8(e+11,1);
        put32(c+0x10,c+0x28);put32(c+8,c+0x2a8);put32(c+12,c+0x3fc);
        put8(c+0x14,1);put8(c+0x16,i);
      }
    };
    setup();jfg::PresentationIdentityTracker tracker{jfg::test::renderer_layout};
    const auto scene=tracker.capture(bytes,10);require(scene.cones.size()==2);
    const auto lifetime=scene.cones[0].lifetime;
    for (unsigned matrix:{0xA040U,0xA140U}) for(unsigned buffer:{0x72A8U,0x73FCU}) {
      const auto v=jfg::presentation_vertex_identity(scene,matrix,buffer+130);
      require(v.owner && !v.geometry && v.cone && v.cone->allocation==cone && v.vertex==13);
      std::array<jfg::PresentationVertexIdentity,20> batch{};
      jfg::presentation_vertex_identities(scene,matrix,buffer+130,batch);
      for(unsigned i=0;i<batch.size();++i) {
        const auto expected=jfg::presentation_vertex_identity(scene,matrix,buffer+(13+i)*10U);
        require(batch[i].cone==expected.cone && batch[i].vertex==expected.vertex);
      }
    }
    const auto engine2=jfg::presentation_vertex_identity(scene,0xA040,0x82A8);
    require(engine2.cone && engine2.cone->allocation==other);
    require(!jfg::presentation_vertex_identity(scene,0xA080,0x72A8).cone); // Wrong bone.
    require(!jfg::presentation_vertex_identity(scene,0xA040,0x72A9).cone); // Misaligned.
    require(!jfg::presentation_vertex_identity(scene,0xA040,0x7550).cone); // Past allocation.
    auto foreign=scene;foreign.cones[0].actor+=4;
    require(!jfg::presentation_vertex_identity(foreign,0xA040,0x72A8).cone);
    foreign=scene;foreign.cones[0].lifetime+=1;
    require(!jfg::presentation_vertex_identity(foreign,0xA040,0x72A8).cone);
    foreign=scene;foreign.cones[0].instance+=4;
    require(!jfg::presentation_vertex_identity(foreign,0xA040,0x72A8).cone);
    foreign=scene;foreign.cones.push_back(foreign.cones[0]);
    require(!jfg::presentation_vertex_identity(foreign,0xA040,0x72A8).cone);
    tracker.retire(actor);require(tracker.capture(bytes,12).cones[0].lifetime!=lifetime);
    for(unsigned bad=0;bad<7;++bad) {
      setup();
      if(bad==0)put8(actor+0x49,94);
      if(bad==1)put8(actor+0x3a,1);
      if(bad==2)put32(cone+8,0x8000FFFFU);
      if(bad==3)put8(cone+0x16,2);
      if(bad==4)put8(cone+0x14,2);
      if(bad==5)put8(control+11,4);
      if(bad==6)put32(cone+12,cone+0x2a8);
      const auto broken=tracker.capture(bytes,14);
      require(!jfg::presentation_vertex_identity(broken,0xA040,0x72A8).cone);
    }
  }
  // A path start exposes the camera controller exactly like an animated prop.
  // Two departure actors can coexist. Only the hidden owner's callback
  // sees an empty cone list, and the original list survives the draw.
  {
    const auto& layout = jfg::test::renderer_layout;
    std::vector<std::uint8_t> bytes(0x1000);
    std::array<std::uint8_t, 0x50> code{};
    const auto put = [&](unsigned at, unsigned word) {
      for (unsigned i=0;i<4;i++) code[at+i] = static_cast<std::uint8_t>(word >> (24-8*i));
    };
    put(0,0x27BDFE88); put(0x30,0x80CF003A); put(0x34,0x8CCE006C);
    put(0x44,0x8CD00068); put(0x4C,0x00C0B025);
    constexpr unsigned actor=0x80000100, list=0x80000300, cone=0x80000500;
    const auto store = [&](unsigned at,unsigned word) {std::memcpy(bytes.data()+(at&0xffff),&word,4);};
    store(actor+layout.actor_type,95U<<16);store(actor+layout.actor_control,list);store(list,cone);
    jfg::HiddenShipThrusters scope;
    require(!scope.hide(layout,bytes,actor,code));
    bytes[((actor+layout.actor_flags)&0xffff)^3U]=4;
    const auto before=bytes;
    require(scope.hide(layout,bytes,actor,code));require(jfg::PresentationGuestView(bytes).u32(list)==0);
    scope.restore();require(bytes==before);
    code[0x44]^=1;require(!scope.hide(layout,bytes,actor,code));require(bytes==before);
  }
  // Only the known camera helper must fail the native object-draw gate. Its
  // whole state (including path flags/pose) must survive draw and unwinding.
  {
    std::vector<std::uint8_t> bytes(0x10000U,0);
    const auto put8=[&](unsigned a,unsigned v){bytes[(a&0xFFFFFFU)^3U]=static_cast<std::uint8_t>(v);};
    const auto put32=[&](unsigned a,unsigned v){for(unsigned i=0;i<4;++i)put8(a+i,v>>(24-i*8));};
    constexpr unsigned draw=0x8000DB94U,actor=0x80000100U,header=0x80000300U;
    const auto setup=[&] {
      std::fill(bytes.begin(),bytes.end(),std::uint8_t{0});
      put32(draw,0x27BDFFE8U);put32(draw+0x14,0x84EE0006U);put32(draw+0x1c,0x31CF0C00U);
      put32(actor+0x48,0x002F001EU);put32(actor+0x40,header);
      constexpr char name[]="AnimCamera";
      for(unsigned i=0;i<sizeof(name);++i)put8(header+4+i,static_cast<std::uint8_t>(name[i]));
      put8(actor+7,2);put32(actor+12,0xC4893800U);put32(actor+0x68,0x80000400U);
    };
    const jfg::PresentationGuestView ram(bytes);
    setup();const auto original=bytes;
    require((ram.u16(actor+6)&0xC00U)==0); // Old native path would draw the mesh.
    {
      {jfg::CameraHelperPresentationScope off(jfg::test::renderer_layout,bytes,draw,actor,false);require(!off.applied());}
      jfg::CameraHelperPresentationScope scope(jfg::test::renderer_layout,bytes,draw,actor);require(scope.applied());
      require(ram.u16(actor+6)==0x402);
      auto expected=original;expected[((actor+6)&0xFFFFFFU)^3U]=4;
      require(bytes==expected); // No pose, control, list or script writes.
      {jfg::CameraHelperPresentationScope nested(jfg::test::renderer_layout,bytes,draw,actor);require(!nested.applied());}
      require(bytes==expected);
      scope.restore();scope.restore();require(bytes==original);
    }
    require(bytes==original);
    try {jfg::CameraHelperPresentationScope scope(jfg::test::renderer_layout,bytes,draw,actor);throw 1;}
    catch(int) {}
    require(bytes==original);
    for(unsigned scenario=0;scenario<9;++scenario) {
      setup();unsigned target=draw,a=actor;
      if(scenario==0)put32(actor+0x48,0x002F0256U); // Same behavior, visible animated prop.
      if(scenario==1)put32(actor+0x48,0x002E001EU);
      if(scenario==2)put8(header+4,'X');
      if(scenario==3)put8(header+14,'X'); // Reject a non-terminated lookalike name.
      if(scenario==4)put32(actor+0x40,0xFFFFFFFFU);
      if(scenario==5)put32(draw+0x1c,0);
      if(scenario==6)target=0x800767ECU; // Never change path/simulation calls.
      if(scenario==7)a=0xFFFFFFFFU;
      if(scenario==8)a=actor+1;
      const auto before=bytes;
      {jfg::CameraHelperPresentationScope scope(jfg::test::renderer_layout,bytes,target,a);require(!scope.applied());}
      require(bytes==before);
    }
    for(unsigned flags:{0x400U,0x800U,0xC00U}) {
      setup();put8(actor+6,flags>>8);const auto before=bytes;
      {jfg::CameraHelperPresentationScope scope(jfg::test::renderer_layout,bytes,draw,actor);require(!scope.applied());}
      require(bytes==before);
    }
  }
  {
    jfg::PresentationMatrix collapsed{};
    collapsed[12]=-44.875F;collapsed[13]=-213.5F;collapsed[14]=1342;collapsed[15]=1;
    require(jfg::semantic_point_collapse(collapsed));
    auto not_collapsed=collapsed;not_collapsed[0]=1.0F/65536.0F;
    require(!jfg::semantic_point_collapse(not_collapsed));
    not_collapsed=collapsed;not_collapsed[15]=0;
    require(!jfg::semantic_point_collapse(not_collapsed));
    not_collapsed=collapsed;not_collapsed[12]=std::numeric_limits<float>::infinity();
    require(!jfg::semantic_point_collapse(not_collapsed));
    const jfg::PresentationMatrix camera{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    std::vector<jfg::SemanticPresentationSample> original(6);
    for(unsigned i=0;i<6;++i) {
      original[i].key={1,2,3,4,i<3?0U:21U,i};
      original[i].camera=camera;
      original[i].world=i<3?std::array<float,3>{float(i)*0.01F,0,0}:
          std::array<float,3>{-44.875F,-213.5F,1342};
      original[i].valid=i<3;
      original[i].point_collapsed=i>=3;
    }
    const std::array<std::uint32_t,6> triangles{0,1,2,3,4,5};
    auto samples=original;
    require(jfg::exclude_collapsed_semantic_samples(samples,triangles)==3);
    jfg::SemanticPresentationHistory history;
    (void)history.record(samples,10,true,true);
    auto moved=original;
    for(unsigned i=0;i<3;++i)moved[i].world[0]+=0.01F;
    require(jfg::exclude_collapsed_semantic_samples(moved,triangles)==3);
    const auto result=history.record(moved,12,true,true);
    for(unsigned i=0;i<3;++i)require(result[i].matched);
    for(unsigned i=3;i<6;++i)require(!result[i].matched && !moved[i].key[0]);

    // A hidden point connected to visible geometry must still reject the
    // actor, preserving the safeguard against interpolated seam gaps.
    samples=original;
    const std::array<std::uint32_t,9> connected{0,1,2,3,4,5,3,1,2};
    require(jfg::exclude_collapsed_semantic_samples(samples,connected)==2);
    require(samples[3].key[0]!=0);
    const auto held=history.record(samples,14,true,true);
    for(unsigned i=0;i<3;++i)require(!held[i].matched);

    samples=original;samples[4].world[0]+=1.0F;
    require(jfg::exclude_collapsed_semantic_samples(samples,triangles)==0);
    samples=original;samples[4].key[0]=2;
    require(jfg::exclude_collapsed_semantic_samples(samples,triangles)==0);
    samples=original;samples[4].point_collapsed=false;
    require(jfg::exclude_collapsed_semantic_samples(samples,triangles)==0);
    samples=original;
    const std::array<std::uint32_t,3> invalid{3,4,100};
    require(jfg::exclude_collapsed_semantic_samples(samples,invalid)==0);
    require(samples[3].key==original[3].key);
    const std::array<std::uint32_t,2> incomplete{3,4};
    require(jfg::exclude_collapsed_semantic_samples(samples,incomplete)==0);
  }
  // Reproduce the native opaque/transparent boundary without changing saved
  // actor state. Hidden, locked and animating indicators must remain native.
  {
    std::vector<std::uint8_t> bytes(0x1000U,0);
    const auto put8=[&](unsigned a,unsigned v){bytes[(a&0xFFFFFFU)^3U]=static_cast<std::uint8_t>(v);};
    const auto put32=[&](unsigned a,unsigned v){for(unsigned i=0;i<4;++i)put8(a+i,v>>(24-i*8));};
    constexpr unsigned actor=0x80000100U,control=0x80000300U;
    put8(actor+0x49U,67);put32(actor+0x68U,control);
    put8(control+8U,1);put32(actor+0x28U,0x3F800000U);
    jfg::PresentationGuestView ram(bytes);
    for(unsigned alpha=0;alpha<=255;++alpha) {
      put8(actor+0x39U,alpha);const auto original=bytes;
      { jfg::DoorIndicatorPresentationScope scope(bytes,jfg::test::renderer_layout,actor);
        require(ram.u8(actor+0x39U)==(alpha==0?0:255));
        require(scope.applied()==(alpha>0 && alpha<255));
        if(alpha%2==0)scope.restore();
      }
      require(bytes==original);
    }
    // Relocate the qualified common actor members independently of the fixture.
    // Stale legacy offsets must not keep a marker on the presentation path.
    {
      auto relocated=jfg::test::renderer_layout;
      relocated.actor_type=0x50U;relocated.actor_control=0x74U;relocated.actor_animationFrame=0x2CU;
      put8(actor+0x39U,254U);put8(actor+0x51U,67U);
      put32(actor+0x74U,control);put32(actor+0x2CU,0x3F800000U);
      put8(actor+0x49U,0U);put32(actor+0x68U,0U);put32(actor+0x28U,0U);
      const auto before=bytes;
      {jfg::DoorIndicatorPresentationScope scope(bytes,relocated,actor);require(scope.applied());}
      require(bytes==before);
      {jfg::DoorIndicatorPresentationScope stale(bytes,jfg::test::renderer_layout,actor);require(!stale.applied());}
    }
    for(unsigned scenario=0;scenario<5;++scenario) {
      put8(actor+0x39U,254);put8(actor+0x49U,67);put8(control+8U,1);
      put8(actor+0x93U,0);put32(actor+0x28U,0x3F800000U);put32(actor+0x68U,control);
      if(scenario==0)put8(control+8U,0);
      if(scenario==1)put32(actor+0x28U,0x3F000000U);
      if(scenario==2)put8(actor+0x49U,78);
      if(scenario==3)put8(actor+0x93U,6);
      if(scenario==4)put32(actor+0x68U,0x80800000U);
      const auto original=bytes;
      { jfg::DoorIndicatorPresentationScope scope(bytes,jfg::test::renderer_layout,actor);require(!scope.applied()); }
      require(bytes==original);
    }
    const auto original=bytes;
    for(unsigned invalid:{0U,0x80000FFCU,0xFFFFFFFFU}) {
      jfg::DoorIndicatorPresentationScope scope(bytes,jfg::test::renderer_layout,invalid);require(!scope.applied());
    }
    require(bytes==original);
  }

  // Compare the batch algorithm with the independent scalar definition,
  // including overlaps, palette ambiguity, LOD ownership and wrapped ranges.
  {
    std::mt19937 random(0x4a464742U);
    // mt19937 emits 32-bit values; result_type is wider on LP64 hosts.
    const auto random32 = [&]() { return static_cast<std::uint32_t>(random()); };
    jfg::PresentationSceneIdentity scene;
    std::array<jfg::PresentationVertexIdentity,33> batch;
    std::size_t geometry_cases=0;
    const auto check=[&](std::uint32_t matrix,std::uint32_t source,std::size_t count) {
      auto output=std::span<jfg::PresentationVertexIdentity>(batch).first(count);
      jfg::presentation_vertex_identities(scene,matrix,source,output);
      for(std::size_t i=0;i<count;++i) {
        const auto expected=jfg::presentation_vertex_identity(scene,matrix,
            source+static_cast<std::uint32_t>(i*10U));
        geometry_cases+=expected.geometry!=nullptr;
        require(output[i].owner==expected.owner && output[i].geometry==expected.geometry &&
                output[i].joint==expected.joint && output[i].vertex==expected.vertex);
      }
    };
    for(unsigned trial=0;trial<256;++trial) {
      scene.models.clear();
      for(unsigned i=0;i<32;++i) {
        jfg::PresentationModelIdentity model;
        model.actor=random32()%4U;model.lifetime=random32()%3U;
        model.palettes={0x1000U+(random32()%8U)*64U,random32()%2U?0U:0x1000U+(random32()%8U)*64U};
        model.bone_count=random32()%16U;
        model.vertices=0x4000U+(random32()%64U)*10U+(trial%7U==0?1U:0U);
        model.vertex_count=random32()%64U;
        if(trial%2U==0) {
          model.actor=i%4U;model.lifetime=1;
          model.palettes={i<4U?0x1000U+i*1024U:0U,0U};model.bone_count=8U;
        }
        if(trial%11U==0)model.vertex_count=0x80000000U+random32()%64U;
        if(trial%13U==0)model.bone_count=0x80000000U+random32()%16U;
        scene.models.push_back(model);
      }
      for(unsigned pass=0;pass<2;++pass) {
        for(const auto& model:scene.models)
          for(unsigned count:{0U,1U,16U,32U,33U})
            check(model.palettes[0]+(random32()%8U)*64U,model.vertices-(random32()%8U)*10U,count);
        check(0x1000U,0xfffffff0U,32);
        check(0x1001U,0x4000U,32);
        std::reverse(scene.models.begin(),scene.models.end());
      }
    }
    scene.models.clear();check(0,0,32);require(geometry_cases>1000U);
  }

  // Caller-owned output must reset stale matches, positions and cameras on
  // every call, including same-size, smaller and offscreen submissions.
  {
    jfg::SemanticPresentationHistory history;
    jfg::SemanticPresentationSample point{{1,2,3,4,5,6},{0,0,0},
        {1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},true};
    std::vector<jfg::SemanticPresentationPrevious> output(64);
    history.record_into({point},10,true,true,output);
    require(output.size()==1 && !output[0].matched);
    history.record_into({point},12,true,true,output);
    require(output[0].matched && output[0].camera==point.camera);
    const auto capacity=output.capacity();
    history.record_into({point},13,false,false,output);
    require(!output[0].matched && output[0].camera==jfg::PresentationMatrix{} &&
            output[0].world==std::array<float,3>{} && output.capacity()==capacity);
    history.record_into({point},14,true,true,output);
    require(output[0].matched);
    history.record_into({},16,true,true,output);
    require(output.empty() && output.capacity()==capacity);
    history.record_into({point},18,true,true,output);
    require(!output[0].matched);
  }

  // Reusing storage must preserve identity through growth, reordered subsets,
  // offscreen passes and empty scenes; stale slots must not revive old actors.
  {
    jfg::SemanticPresentationHistory history;
    std::vector<jfg::SemanticPresentationSample> points(512);
    for (std::size_t i=0;i<points.size();++i) {
      auto& point=points[i];point.key={i+1,1,2,3,4,i};
      point.camera={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
      point.world={float(i%17)*0.001f,0,0};point.valid=true;
    }
    (void)history.record(points,10,true,true);
    auto old=points;for(auto& point:points)point.world[0]+=0.01f;
    auto result=history.record(points,12,true,true);
    for(std::size_t i=0;i<points.size();++i)
      require(result[i].matched && result[i].world==old[i].world);
    for(std::size_t i=512;i<2048;++i) {
      auto point=points[i%512];point.key[0]=i+1;point.key[5]=i;points.push_back(point);
    }
    result=history.record(points,14,true,true);
    for(std::size_t i=0;i<points.size();++i)require(result[i].matched==(i<512));
    std::reverse(points.begin(),points.end());points.resize(256);
    result=history.record(points,16,true,true);
    for(const auto& point:result)require(point.matched);
    (void)history.record({},17,false,false);
    result=history.record(points,18,true,true);
    for(const auto& point:result)require(point.matched);
    (void)history.record({},20,true,true);
    result=history.record(points,22,true,true);
    for(const auto& point:result)require(!point.matched);
  }

  const jfg::PresentationMatrix identity{1, 0, 0, 0, 0, 1, 0, 0,
                                         0, 0, 1, 0, 0, 0, 0, 1};
  // An explicitly owned engine cone can appear on a continuously moving
  // ship without holding its hull. Unknown topology remains all-or-nothing.
  {
    const jfg::EffectAttachmentKey key{700,2,3,0,4};
    const jfg::EffectAttachmentPose old_pose{identity,identity};
    auto new_pose=old_pose;new_pose.world[12]=10;
    jfg::EffectAttachmentFrames old_frames,new_frames;
    jfg::observe_effect_attachment(old_frames,key,old_pose);
    jfg::observe_effect_attachment(new_frames,key,new_pose);
    jfg::SemanticPresentationSample body{{700,2,3,4,0,0},{0,0,100},identity,true};
    auto moved=body;moved.world[0]=10;
    auto cone=moved;cone.key[2]=0x8010000080200000ULL;cone.world[0]=11;
    const jfg::AttachedEffectVertex vertex{cone,key,{1,0,100}};
    jfg::AttachedEffectHistory attachments;
    require(attachments.record(old_frames,{},10,true,true).empty());
    const auto births=attachments.record(new_frames,{vertex},12,true,true);
    require(births.size()==1 && births.begin()->second.matched);
    require(births.begin()->second.world==std::array<float,3>{1,0,100});
    jfg::SemanticCameraFrames cameras{{4,{1,{identity,identity,identity},identity}}};
    const auto run=[&](std::vector<jfg::SemanticPresentationSample> after,
                       const jfg::SemanticBirthEndpoints* provided,
                       const jfg::SemanticCameraFrames* next_cameras) {
      jfg::SemanticPresentationHistory history;
      (void)history.record({body},10,true,true,nullptr,nullptr,&cameras);
      return history.record(after,12,true,true,nullptr,nullptr,next_cameras,provided);
    };
    const auto good=run({moved,cone},&births,&cameras);
    require(good[0].matched && good[1].matched);
    for(unsigned fps:{120U,360U}) for(unsigned step=0;step<=fps/30U;++step) {
      const float alpha=float(step)/float(fps/30U);
      const float hull=good[0].world[0]*(1-alpha)+moved.world[0]*alpha;
      const float flame=good[1].world[0]*(1-alpha)+cone.world[0]*alpha;
      require(std::abs(flame-hull-1)<0.00001f);
    }
    for(const auto& point:run({moved,cone},nullptr,&cameras))require(!point.matched);
    for(const auto& point:run({moved,cone},&births,nullptr))require(!point.matched);
    auto generation=cameras;generation[4].generation=2;
    for(const auto& point:run({moved,cone},&births,&generation))require(!point.matched);
    auto bad_body=moved;bad_body.valid=false;
    for(const auto& point:run({bad_body,cone},&births,&cameras))require(!point.matched);
    auto duplicate=cone;duplicate.world[1]=1;
    for(const auto& point:run({moved,cone,duplicate},&births,&cameras))require(!point.matched);
    auto relocated=cone;relocated.world[0]=1000;
    for(const auto& point:run({moved,relocated},&births,&cameras))require(!point.matched);
    // Recycled actor/model/instance, stale cadence and contradictory anchors
    // cannot supply an earlier pose even if allocation addresses coincide.
    for(unsigned component:{0U,1U,2U,3U,4U}) {
      jfg::AttachedEffectHistory h;(void)h.record(old_frames,{},10,true,true);
      auto changed=vertex;changed.attachment[component]++;
      require(h.record(new_frames,{changed},12,true,true).empty());
    }
    jfg::AttachedEffectHistory stale;(void)stale.record(old_frames,{},10,true,true);
    require(stale.record(new_frames,{vertex},18,true,true).empty());
    auto conflicting=new_frames;auto other=new_pose;other.world[12]=20;
    jfg::observe_effect_attachment(conflicting,key,other);
    jfg::observe_effect_attachment(conflicting,key,new_pose);
    require(!conflicting[key]);
    jfg::AttachedEffectHistory conflict;(void)conflict.record(old_frames,{},10,true,true);
    require(conflict.record(conflicting,{vertex},12,true,true).empty());
    auto singular=old_pose;singular.world[0]=0;
    jfg::EffectAttachmentFrames invalid;
    jfg::observe_effect_attachment(invalid,key,singular);require(!invalid[key]);
    auto nonfinite=old_pose;nonfinite.world[5]=std::numeric_limits<float>::infinity();
    jfg::observe_effect_attachment(invalid,key,nonfinite);require(!invalid[key]);
  }
  // A near-plane vertex can move a large screen distance during a tiny,
  // valid camera move. Procedural bridges/beams use owned camera operands, while
  // character joints and real camera/model/deformation cuts remain strict.
  for(const auto kind:{0x42524944U,0x4245414dU,0x53484f43U,0x54524143U}) {
    jfg::RigidPresentationPose pose{identity,identity,identity};
    pose.projection[11]=1;pose.projection[15]=0;
    jfg::SemanticPresentationSample old{{90,2,3,4,kind,0},
        {1,0,0.01f},pose.projection,true};
    auto moved=old;moved.camera[12]=0.1f;moved.world[1]=0.05f;
    require(!jfg::semantic_motion_continuous(old,moved));
    jfg::SemanticRigidPoses poses{{90,pose}};
    jfg::SemanticPresentationHistory bridge;
    (void)bridge.record({old},10,true,true,nullptr,&poses);
    poses[90].view[12]=0.1f;
    require(bridge.record({moved},12,true,true,nullptr,&poses)[0].matched);
    auto jump=moved;jump.world[1]=200;
    require(!bridge.record({jump},14,true,true,nullptr,&poses)[0].matched);
    jfg::SemanticPresentationHistory camera_cut;
    (void)camera_cut.record({old},10,true,true,nullptr,&poses);
    poses[90].view[12]=1000;
    require(!camera_cut.record({moved},12,true,true,nullptr,&poses)[0].matched);
    jfg::SemanticPresentationHistory invalid_camera;
    poses[90]=pose;
    (void)invalid_camera.record({old},10,true,true,nullptr,&poses);
    auto nan_camera=moved;nan_camera.camera[0]=std::numeric_limits<float>::quiet_NaN();
    poses[90].view[12]=0.1f;
    require(!invalid_camera.record({nan_camera},12,true,true,nullptr,&poses)[0].matched);
    old.key[4]=moved.key[4]=1;
    jfg::SemanticPresentationHistory character;
    poses[90]=pose;
    (void)character.record({old},10,true,true,nullptr,&poses);
    poses[90].view[12]=0.1f;
    require(!character.record({moved},12,true,true,nullptr,&poses)[0].matched);
  }
  // A large character remains visible while an extremity crosses the camera
  // plane. Camera movement must not freeze every joint at the current phase.
  {
    const auto multiply=[](const auto& a,const auto& b) {
      jfg::PresentationMatrix out{};
      for(unsigned r=0;r<4;++r)for(unsigned c=0;c<4;++c)
        for(unsigned k=0;k<4;++k)out[r*4+c]+=a[r*4+k]*b[k*4+c];
      return out;
    };
    jfg::RigidPresentationPose old_pose;
    old_pose.world=old_pose.view=identity;
    old_pose.projection={1,0,0,0,0,1,0,0,0,0,1,1,0,0,-1,0};
    auto new_pose=old_pose;
    const float angle=0.10f,c=std::cos(angle),s=std::sin(angle);
    new_pose.view={c,0,-s,0,0,1,0,0,s,0,c,0,0,0,0,1};
    const auto old_camera=multiply(old_pose.view,old_pose.projection);
    const auto new_camera=multiply(new_pose.view,new_pose.projection);
    require(jfg::rigid_pose_matches_matrix(old_pose,old_camera));
    require(jfg::rigid_pose_matches_matrix(new_pose,new_camera));
    require(jfg::continuous_owned_camera_motion(old_pose,new_pose));
    jfg::SemanticPresentationSample body{{901,2,3,4,0,0},{0,0,100},old_camera,true};
    auto extremity=body;extremity.key[4]=1;extremity.world={100,0,5};
    const std::vector before{body,extremity};
    auto after=before;for(auto& point:after)point.camera=new_camera;
    require(jfg::semantic_motion_continuous(before[0],after[0]));
    require(!jfg::semantic_motion_continuous(before[1],after[1]));
    jfg::SemanticCameraFrames cameras{{4,{10,old_pose,old_camera}}};
    const auto run=[&](auto changed,auto next_camera, bool expected) {
      jfg::SemanticPresentationHistory h;
      cameras[4]={10,old_pose,old_camera};
      require(!h.record(before,100,true,true,nullptr,nullptr,&cameras)[0].matched);
      cameras[4]=next_camera;
      jfg::SemanticPresentationDiagnostics why;
      const auto result=h.record(changed,102,true,true,&why,nullptr,&cameras);
      for(const auto& point:result)require(point.matched==expected);
      return result;
    };
    const jfg::SemanticCameraFrame next{10,new_pose,new_camera};
    auto result=run(after,next,true);
    require(result[0].world==before[0].world && result[1].world==before[1].world);
    require(result[0].camera==old_camera && result[1].camera==old_camera);
    // At every output phase the camera and both joints share one continuous
    // endpoint pair (120 and 360 FPS), including the off-screen extremity.
    for(unsigned output_rate:{120U,360U}) {
      const unsigned phases=output_rate/30U;
      float last_x=0;bool have_last=false;
      for(unsigned phase=0;phase<=phases;++phase) {
        const float alpha=float(phase)/float(phases);
        const float x=100.0f*(old_camera[8]*(1-alpha)+new_camera[8]*alpha);
        const float w=100.0f*(old_camera[11]*(1-alpha)+new_camera[11]*alpha);
        require(std::isfinite(x/w));
        if(have_last)require(x/w>last_x);
        last_x=x/w;have_last=true;
      }
    }
    auto changed=after;changed[1].world[0]+=200;
    (void)run(changed,next,false); // actual world relocation poisons all joints
    {
      // A new tracer (Mizar eye beam) takes its birth endpoint from its actor's
      // own previous position instead of holding still for one source interval.
      // Without that endpoint it is held exactly as before.
      const jfg::PresentationMatrix tb_camera{1,0,0,0,0,1,0,0,0,0,1,1,0,0,0,0};
      const jfg::SemanticPresentationSample tb_anchor{{951,1,2,9,7,0},{0,0,1000},tb_camera,true};
      const jfg::SemanticPresentationSample tb_born{{952,1,2,9,0x54524143U,0},{100,0,1000},tb_camera,true};
      jfg::SemanticBirthEndpoints tb_births;
      jfg::SemanticPresentationPrevious tb_endpoint{};
      tb_endpoint.world={10,0,1000};tb_endpoint.camera=tb_camera;tb_endpoint.matched=true;
      tb_births[tb_born.key]=tb_endpoint;
      jfg::SemanticPresentationHistory tb_with;
      (void)tb_with.record({tb_anchor},100,true,true);
      const auto tb_result=tb_with.record({tb_anchor,tb_born},102,true,true,nullptr,nullptr,nullptr,&tb_births);
      require(tb_result[1].matched && tb_result[1].world[0]==10);
      jfg::SemanticPresentationHistory tb_without;
      (void)tb_without.record({tb_anchor},100,true,true);
      require(!tb_without.record({tb_anchor,tb_born},102,true,true)[1].matched);
      // A birth endpoint that would jump across the screen is still a cut.
      tb_births[tb_born.key].world={900,0,1000};
      jfg::SemanticPresentationHistory tb_far;
      (void)tb_far.record({tb_anchor},100,true,true);
      require(!tb_far.record({tb_anchor,tb_born},102,true,true,nullptr,nullptr,nullptr,&tb_births)[1].matched);
    }
    {
      // A large actor's few fast extremities (first Mizar claw slam: ~3 of
      // ~1,000 vertices step 130-470 units) are articulated motion, not a
      // relocation: the whole actor keeps one interpolated phase.
      std::vector<jfg::SemanticPresentationSample> large;
      for(unsigned v=0;v<9;++v) {
        auto point=body;point.key[0]=902;point.key[5]=v;point.world={150.0f*float(v),0,100};
        large.push_back(point);
      }
      const auto record_pair=[&](const auto& first,const auto& second) {
        jfg::SemanticPresentationHistory h;
        cameras[4]={10,old_pose,old_camera};
        (void)h.record(first,100,true,true,nullptr,nullptr,&cameras);
        cameras[4]=next;
        return h.record(second,102,true,true,nullptr,nullptr,&cameras);
      };
      auto slam=large;for(auto& point:slam)point.camera=new_camera;
      slam[8].world[0]+=300;slam.push_back(slam[8]); // includes an identical UV clone
      auto with_clone=large;with_clone.push_back(large[8]);
      for(const auto& point:record_pair(with_clone,slam))require(point.matched);
      auto teleport=large;
      for(auto& point:teleport) {point.camera=new_camera;point.world[0]+=1600;}
      for(const auto& point:record_pair(large,teleport))require(!point.matched);
      auto beyond=large;for(auto& point:beyond)point.camera=new_camera;
      beyond[8].world[0]+=800; // more than half of the actor's extent
      for(const auto& point:record_pair(large,beyond))require(!point.matched);
      // Only a few owned vertices of a large actor (a claw part) move together.
      // The game's own root step decides: root still -> articulation; root
      // jump -> relocation; unknown root -> the bulk median rule (a cut here).
      std::vector<jfg::SemanticPresentationSample> part;
      for(unsigned v=0;v<3;++v) {
        auto point=body;point.key[0]=903;point.key[1]=(std::uint64_t(0x80100000U)<<32U)|1U;
        point.key[5]=v;point.world={300.0f*float(v),0,100};part.push_back(point);
      }
      auto swung=part;for(auto& point:swung) {point.camera=new_camera;point.world[0]+=150;}
      const auto record_steps=[&](const std::map<std::uint32_t,float>* steps) {
        jfg::SemanticPresentationHistory h;
        cameras[4]={10,old_pose,old_camera};
        (void)h.record(part,100,true,true,nullptr,nullptr,&cameras,nullptr,steps);
        cameras[4]=next;
        return h.record(swung,102,true,true,nullptr,nullptr,&cameras,nullptr,steps);
      };
      const std::map<std::uint32_t,float> root_still{{0x80100000U,10.0f}},root_jump{{0x80100000U,500.0f}};
      for(const auto& point:record_steps(&root_still))require(point.matched);
      for(const auto& point:record_steps(&root_jump))require(!point.matched);
      for(const auto& point:record_steps(nullptr))require(!point.matched);
    }
    changed=after;changed[1].valid=false;
    (void)run(changed,next,false);
    changed=after;changed[1].key[5]++; // missing logical vertex
    const auto held_geometry=run(changed,next,false);
    for(std::size_t i=0;i<held_geometry.size();++i) {
      require(held_geometry[i].camera_only);
      require(held_geometry[i].world==changed[i].world);
      require(held_geometry[i].camera==old_camera);
    }
    // The whole actor uses one camera phase; actual geometry motion/camera
    // cuts, invalid samples and conflicting clones do not acquire a fallback.
    auto bad_geometry=changed;bad_geometry[0].valid=false;
    for(const auto& v:run(bad_geometry,next,false))require(!v.camera_only);
    auto jumped_geometry=changed;jumped_geometry[0].world[0]+=200;
    for(const auto& v:run(jumped_geometry,next,false))require(!v.camera_only);
    auto mixed_camera=changed;mixed_camera[1].camera[12]+=0.01f;
    for(const auto& v:run(mixed_camera,next,false))require(!v.camera_only);
    auto cut_camera=next;cut_camera.pose.view[12]=1000;
    for(const auto& v:run(changed,cut_camera,false))require(!v.camera_only);
    auto duplicates=changed;duplicates.push_back(changed[0]);
    duplicates.back().world[0]+=0.1f;
    for(const auto& v:run(duplicates,next,false))require(!v.camera_only);

    changed=after;changed[1].key[2]++; // changed model
    (void)run(changed,next,false);
    changed=after;changed[1].world[0]=std::numeric_limits<float>::quiet_NaN();
    (void)run(changed,next,false);
    changed=after;changed.push_back(after[1]);changed.back().world[1]+=1;
    (void)run(changed,next,false); // conflicting duplicate
    auto generation=next;generation.generation++;
    (void)run(after,generation,false);
    auto camera_cut=next;camera_cut.pose.view[12]=1000;
    camera_cut.matrix=multiply(camera_cut.pose.view,camera_cut.pose.projection);
    changed=after;for(auto& point:changed)point.camera=camera_cut.matrix;
    (void)run(changed,camera_cut,false);
    auto zoom_cut=next;zoom_cut.pose.projection[0]*=2;zoom_cut.pose.projection[5]*=2;
    zoom_cut.matrix=multiply(zoom_cut.pose.view,zoom_cut.pose.projection);
    changed=after;for(auto& point:changed)point.camera=zoom_cut.matrix;
    (void)run(changed,zoom_cut,false);
    auto stale=next;stale.matrix[0]+=0.1f;
    (void)run(after,stale,false); // operands must belong to the emitted matrix
    jfg::SemanticPresentationHistory unknown;
    (void)unknown.record(before,100,true,true);
    require(!unknown.record(after,102,true,true)[0].matched);
    jfg::SemanticPresentationHistory gap;
    cameras[4]={10,old_pose,old_camera};
    (void)gap.record(before,100,true,true,nullptr,nullptr,&cameras);
    cameras[4]=next;
    require(!gap.record(after,110,true,true,nullptr,nullptr,&cameras)[0].matched);
  }
  jfg::SemanticPresentationSample a{
      {1, 2, 3, 4, 5, 6}, {0, 0, 0}, identity, true};
  auto b = a;
  b.world[0] = 0.1f;
  b.camera[12] = 0.02f;
  jfg::SemanticPresentationHistory history;
  require(!history.record({a, a}, 100, true, false)[0].matched);
  auto current = history.record({b, b}, 102, true, true);
  require(current[0].matched && current[1].matched &&
          current[0].world == a.world);
  history.record({}, 103, false,
                 false); // Offscreen work cannot consume the scene history.
  a = b;
  a.world[0] = 0.2f;
  require(history.record({a}, 104, true, true)[0].matched);
  auto cut = a;
  cut.camera[12] = 2.0f;
  require(!history.record({cut}, 106, true, true)[0].matched);
  auto different = a;
  different.key[3]++;
  require(!history.record({different}, 108, true, true)[0].matched);
  require(history.record({different}, 110, true, true)[0].matched);
  different.key[0]++; // Reused actor address, new lifetime.
  require(!history.record({different}, 112, true, true)[0].matched);
  require(!history.record({different}, 200, true, true)[0].matched);

  jfg::SemanticPresentationHistory coherent;
  a.world = {0, 0, 0};
  a.camera = identity;
  b = a;
  b.key[4]++; // A second joint of the same actor.
  coherent.record({a, b}, 100, true, false);
  a.world[0] = 0.1f;
  b.world[0] = 0.1f;
  b.valid = false;
  auto blocked = coherent.record({a, b}, 102, true, true);
  require(!blocked[0].matched && !blocked[1].matched);
  b.valid = true;
  require(!coherent.record({a, b}, 104, true, true)[0].matched);
  current = coherent.record({a, b}, 106, true, true);
  require(current[0].matched && current[1].matched);
  auto duplicate = a;
  duplicate.world[0] = 0.2f;
  current = coherent.record({a, b, duplicate}, 108, true, true);
  require(!current[0].matched && !current[1].matched);
  require(!coherent.record({a, b}, 110, true, true)[0].matched);
  a.world[0] = std::numeric_limits<float>::quiet_NaN();
  require(!coherent.record({a, b}, 112, true, true)[0].matched);
  // A nonfinite vertex poisons the entire stored actor endpoint even if that
  // vertex is culled in the next scene. Valid visible parts must not reuse it.
  require(!coherent.record({b}, 114, true, true)[0].matched);
  require(coherent.record({b}, 116, true, true)[0].matched);

  // Synthetic guest layout: changing palette buffers keeps identity; frees,
  // absent actors, level changes and camera selection invalidate ownership.
  std::vector<std::uint8_t> ram(8U * 1024U * 1024U);
  const auto w32 = [&](std::uint32_t at, std::uint32_t value) {
    std::memcpy(ram.data() + (at & 0xffffffU), &value, 4);
  };
  const auto w8 = [&](std::uint32_t at, std::uint8_t value) {
    ram[(at & 0xffffffU) ^ 3U] = value;
  };
  w32(0x800FB114U, 1);
  w32(0x800F2CA4U, 0x80130000U);
  w32(0x800F2CA8U, 1);
  w32(0x80130000U, 0x80100000U);
  w32(0x80100040U, 0x80110000U);
  w32(0x8010006CU, 0x80120000U);
  w8(0x8011001FU, 1);
  w32(0x80120000U, 0x80140000U);
  w32(0x80140000U, 0x80150000U);
  w8(0x8015004EU, 1);
  w8(0x8015004FU, 2);
  w8(0x80150013U, 3);
  w32(0x80140004U, 0x80160000U);
  w32(0x80140010U, 0x80170000U);
  w32(0x80140014U, 0x80170100U);
  w32(0x80180000U, 0x80190000U);
  w32(0x800FA630U, 1);
  w32(0x800FA634U, 0);
  jfg::PresentationIdentityTracker tracker{jfg::test::renderer_layout};
  tracker.camera(ram, 0x80180000U, 100);
  const auto first = tracker.capture(ram, 100);
  require(first.models.size() == 1 && first.models[0].bone_count == 2 &&
          first.models[0].vertex_count == 3);
  require(first.cameras.size() == 1 && first.cameras[0].matrix == 0x190000U);
  require(tracker.capture(ram, 102).models[0].lifetime ==
          first.models[0].lifetime);
  tracker.retire(0x80100000U);
  const auto reused = tracker.capture(ram, 104);
  require(reused.models[0].lifetime != first.models[0].lifetime);
  require(first.models[0].palettes[0] ==
          0x170000U); // Retained task metadata is immutable.
  w32(0x800F2CA8U, 0);
  tracker.capture(ram, 106);
  w32(0x800F2CA8U, 1);
  require(tracker.capture(ram, 108).models[0].lifetime !=
          reused.models[0].lifetime);
  require(tracker.capture(ram, 108)
              .cameras.empty()); // Stale camera buffer ownership expires.
  w32(0x800FB114U, 2);
  require(tracker.capture(ram, 110).models[0].lifetime !=
          reused.models[0].lifetime);
  w8(0x801000A0U, 1);
  require(tracker.capture(ram, 112).models.empty());
  w8(0x801000A0U, 0);
  w32(0x800F2CA8U, 257);
  require(tracker.capture(ram, 114).models.empty());
  // Frontend models are registered outside the world object array. Repeated
  // keyboard shapes need native joint/vertex ownership, including bank swaps.
  {
    const auto saved_ram=ram;
    auto layout=jfg::test::renderer_layout;
    layout.frontend_mode=0x801f0000U;layout.keyboard_key_actor=0x801f0004U;
    w8(layout.frontend_mode,24U);w32(layout.keyboard_key_actor,0x80100000U);
    w32(layout.object_count,0U);
    // Native KeyboardKeys has 51 variants, outside the ordinary actor cap.
    w8(0x8011001fU,51U);
    for (unsigned i=1;i<51U;++i) w32(0x80120000U+i*4U,0U);
    jfg::PresentationIdentityTracker keyboard{layout};
    const auto key_scene=keyboard.capture(ram,120);
    require(key_scene.models.size()==1U);
    const auto key0=jfg::presentation_vertex_identity(key_scene,0x170000U,0x160000U);
    const auto key1=jfg::presentation_vertex_identity(key_scene,0x170040U,0x160000U);
    const auto bank1=jfg::presentation_vertex_identity(key_scene,0x170100U,0x160000U);
    require(key0.owner && key0.geometry && key1.owner && bank1.owner);
    require(key0.joint==0U && key1.joint==1U && bank1.joint==key0.joint);
    require(key0.owner->lifetime==bank1.owner->lifetime);
    require(keyboard.capture(ram,122).models[0].lifetime==key0.owner->lifetime);
    // A duplicate registration cannot create ambiguous owners.
    w32(layout.object_count,1U);
    require(keyboard.capture(ram,124).models.size()==1U);
    w32(layout.object_count,0U);w8(layout.frontend_mode,23U);
    require(keyboard.capture(ram,126).models.empty());
    w8(layout.frontend_mode,24U);
    require(keyboard.capture(ram,128).models[0].lifetime!=key0.owner->lifetime);
    keyboard.retire(0x80100000U);
    require(keyboard.capture(ram,130).models[0].lifetime!=key0.owner->lifetime);
    w8(0x8011001fU,128U);
    require(keyboard.capture(ram,132).models.empty());
    w8(0x8011001fU,51U);
    w32(layout.keyboard_key_actor,0xfffffff0U);
    require(keyboard.capture(ram,134).models.empty());
    ram=saved_ram;
  }
  // Camera snapshots must retain captured operands and reject buffer reuse.
  w32(0x800F2CA8U,1);w32(0x80180000U,0x80190000U);
  tracker.camera(ram,0x80180000U,114);
  for(unsigned i=0;i<16;++i) {
    w32(0x800FAF78U+i*4U,0x3f800000U);w32(0x800FAA70U+i*4U,0x40000000U);
    w32(0x80190000U+i*4U,i+17U);
  }
  tracker.camera_completed(ram,0x80190000U,114);
  const auto captured_camera=tracker.capture(ram,114);
  require(captured_camera.cameras.size()==1 && captured_camera.cameras[0].pose_valid);
  require(captured_camera.cameras[0].generation!=0);
  w32(0x800FAF78U,0x40800000U);
  require(tracker.capture(ram,115).cameras[0].pose.view[0]==1.0f);
  w32(0x80190004U,999U);
  require(!tracker.capture(ram,115).cameras[0].pose_valid);
  // Reflections own a distinct pose history, independent of scratch address
  // parity. The tracker accepts only live actors and the exact emitted bytes.
  {
    const auto saved_ram=ram;
    jfg::PresentationIdentityTracker reflected{jfg::test::renderer_layout};
    w32(0x800FB114U,2);w32(0x800F2CA8U,1);w8(0x801000A0U,0);
    for(unsigned i=0;i<16U;++i) {
      const auto one=(i%5U==0U)?0x3f800000U:0U;
      w32(0x801a0000U+i*4U,one);w32(0x801a0100U+i*4U,one);
      w32(0x800FAF78U+i*4U,one);w32(0x800FAA70U+i*4U,one);
      w32(0x80190000U+i*4U,i+100U);w32(0x80190100U+i*4U,i+100U);
    }
    w32(0x801a0114U,0xbf800000U); // Reflect Y.
    w32(0x801a0134U,0x42480000U); // Plane translation 50.
    reflected.reflection(ram,0x80190000U,0x80100000U,0x801a0000U,0x801a0100U,120);
    const auto first_reflection=reflected.capture(ram,120);
    require(first_reflection.reflections.size()==1);
    const auto& original=first_reflection.reflections[0];
    require(original.adjustment[0]==1 && original.adjustment[5]==-1 && original.adjustment[13]==50);
    require(original.actor==0x80100000U && original.lifetime==first_reflection.models[0].lifetime);
    require(original.camera.identity!=first.cameras[0].identity);
    require(original.presentation_lifetime()!=original.lifetime);
    jfg::SemanticPresentationSample direct;
    direct.key={original.lifetime,2,3,4,0,0};direct.valid=true;
    direct.camera={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    auto mirror=direct;mirror.key[0]=original.presentation_lifetime();
    mirror.key[3]=original.camera.identity;
    jfg::SemanticPresentationHistory independent;
    independent.record({direct},120,true,true);
    auto histories=independent.record({direct,mirror},122,true,true);
    require(histories[0].matched && !histories[1].matched);
    histories=independent.record({direct,mirror},124,true,true);
    require(histories[0].matched && histories[1].matched);
    require(independent.record({direct},126,true,true)[0].matched);

    w32(0x801a0134U,0x42c80000U); // Stack reuse cannot change an immutable task.
    require(reflected.capture(ram,121).reflections[0].adjustment[13]==50);
    reflected.reflection(ram,0x80190100U,0x80100000U,0x801a0000U,0x801a0100U,122);
    auto next=reflected.capture(ram,122);
    require(next.reflections.size()==2 && next.reflections[1].lifetime==original.lifetime &&
            next.reflections[1].camera.identity==original.camera.identity);
    w32(0x80190000U,999U);
    require(reflected.capture(ram,122).reflections.size()==1);
    require(reflected.capture(ram,129).reflections.empty());
    reflected.reflection(ram,0x80190100U,0x80100000U,0x801a0000U,0x801a0100U,130);
    reflected.retire(0x80100000U);
    require(reflected.capture(ram,130).reflections.empty());
    reflected.reflection(ram,0x80190100U,0x80100000U,0x801a0000U,0x801a0100U,132);
    next=reflected.capture(ram,132);
    require(next.reflections.size()==1 && next.reflections[0].lifetime!=original.lifetime);
    w32(0x800FB114U,3);
    require(reflected.capture(ram,134).reflections.empty());
    reflected.reflection(ram,0x80190101U,0x80100000U,0x801a0000U,0x801a0100U,134);
    require(reflected.capture(ram,134).reflections.empty());
    reflected.reflection(ram,0x80190100U,0x80100200U,0x801a0000U,0x801a0100U,134);
    require(reflected.capture(ram,134).reflections.empty());
    ram=saved_ram;
  }
  {
    const auto saved_ram=ram;
    jfg::PresentationIdentityTracker shadows{jfg::test::renderer_layout};
    w32(0x800FB114U,2);w32(0x800F2CA8U,1);w8(0x801000A0U,0);
    const auto wf=[&](unsigned address,float v){w32(address,std::bit_cast<unsigned>(v));};
    w32(0x801a0200U,0x80100000U);w32(0x801a0204U,0x801c0000U);w32(0x801a0208U,0x801a1000U);
    const std::array<std::array<float,3>,3> floor{{{-100,0,-100},{100,0,-100},{0,0,100}}};
    const std::array<std::array<float,2>,4> quad{{{-10,-10},{10,-10},{10,10},{-10,10}}};
    for(unsigned i=0;i<3;++i)for(unsigned c=0;c<3;++c)wf(0x801a0400U+i*16U+c*4U,floor[i][c]);
    for(unsigned i=0;i<4;++i)for(unsigned c=0;c<2;++c)wf(0x801a0500U+i*8U+c*4U,quad[i][c]);
    w32(0x800A0EB0U,0x801b0000U);w32(0x800A0EBCU,4);
    w8(0x800F45F0U,4);w8(0x800F45F1U,15);
    for(unsigned i=0;i<4;++i) {
      w8(0x800F45F2U+i,static_cast<std::uint8_t>(i));
      wf(0x800F35E8U+i*32U,quad[i][0]);wf(0x800F35ECU+i*32U,0);
      wf(0x800F35F0U+i*32U,quad[i][1]);
    }
    const auto emit=[&](unsigned tick) {
      shadows.shadow_begin(ram);w32(0x800F45E8U,0);
      const auto clip=shadows.shadow_clip(ram,0x801a0200U,0x801a0400U,3,0x801a0500U,4);
      require(clip.has_value());shadows.shadow_clipped(ram,*clip,4);
      w32(0x800F45E8U,1);
      shadows.shadow(ram,0x801a0200U,0x801a0300U,0,0,tick);
    };
    emit(140);auto first_shadow=shadows.capture(ram,140);
    require(first_shadow.shadows.size()==1 && first_shadow.shadows[0].corners.size()==4);
    const auto life=first_shadow.shadows[0].lifetime;
    require(life!=first_shadow.models[0].lifetime);
    w32(0x800A0EB0U,0x801b1000U);emit(142);
    auto second=shadows.capture(ram,142);
    require(second.shadows.size()==2 && second.shadows[1].lifetime==life);
    w8(0x801b0000U,99);require(shadows.capture(ram,142).shadows.size()==1);
    require(shadows.capture(ram,149).shadows.empty());
    emit(150);shadows.retire(0x80100000U);require(shadows.capture(ram,150).shadows.empty());
    emit(152);require(shadows.capture(ram,152).shadows[0].lifetime!=life);
    // Native packet ownership does not depend on prior clip-corner history.
    shadows.shadow_begin(ram);
    shadows.shadow(ram,0x801a0200U,0x801a0300U,0,0,153);
    const auto no_history=shadows.capture(ram,153);
    require(no_history.shadows.size()==1 && !no_history.shadows[0].history_valid);
    require(jfg::presentation_shadow_vertex(no_history,0x1b1000U)!=nullptr);
    // Sprite shadow classification comes from the native object dispatch,
    // never from a missing model. Capture the authored size and actor lifetime.
    const auto sprite_header=jfg::PresentationGuestView(ram).u32(0x80100040U);
    w8(sprite_header+0x1EU,1);w8(0x801a030CU,4);
    wf(0x801a0300U,1.6f);w32(sprite_header+0x6CU,0xFF9C000AU); // -100/+10 receiver search, not sprite size.
    wf(0x8010000CU,100);wf(0x80100010U,20);wf(0x80100014U,-50);
    emit(154);const auto sprite_scene=shadows.capture(ram,154);
    require(sprite_scene.shadows.size()==1);
    const auto proxy=sprite_scene.shadows[0].sprite_caster;
    require(proxy.valid && proxy.actor==0x80100000U && proxy.lifetime!=0);
    require(proxy.current==std::array<float,4>{100,20,-50,16} && proxy.vertical==16);
    require(proxy.previous==proxy.current && proxy.previous_vertical==proxy.vertical);
    w8(0x801a030CU,0);emit(156);
    require(!shadows.capture(ram,156).shadows[0].sprite_caster.valid);
    w8(0x801a030CU,4);w8(sprite_header+0x1EU,0);emit(158);
    require(!shadows.capture(ram,158).shadows[0].sprite_caster.valid);
    w32(0x800FB114U,3);require(shadows.capture(ram,160).shadows.empty());
    require(!shadows.shadow_clip(ram,0x801a0200U,0x801a0400U,2,0x801a0500U,4));
    ram=saved_ram;
  }
  // Byte-swapped access must remain bounded even for a partial final word.
  const std::array<std::uint8_t, 5> truncated{0, 1, 2, 3, 4};
  const jfg::PresentationGuestView short_ram(truncated);
  require(short_ram.u8(4) == 0 && short_ram.u8(1) == 2);
  require(short_ram.u32(4) == 0 && short_ram.u32(0x81100000U) == 0);
  w32(0x800F2CA8U, 1);
  w8(0x8015004FU, 128);
  require(
      tracker.capture(ram, 116).models.empty()); // Guest bone count is signed.
  // Goldwood drones: compact LOD geometry shares the full model's palette.
  // A second identical enemy must not acquire the first one's vertices.
  jfg::PresentationSceneIdentity scene;
  scene.models.push_back(
      {1, 0x1000, 0x2000, 0x3000, {0x4000, 0x5000}, 0x6000, 20, 2});
  scene.models.push_back({1, 0x1000, 0x2100, 0x3100, {}, 0x7000, 8, 2});
  scene.models.push_back(
      {2, 0x1100, 0x2200, 0x3000, {0x8000, 0x9000}, 0xa000, 20, 2});
  scene.models.push_back({2, 0x1100, 0x2300, 0x3100, {}, 0xb000, 8, 2});
  auto vertex = jfg::presentation_vertex_identity(scene, 0x4040, 0x701e);
  require(vertex.owner && vertex.geometry && vertex.geometry->model == 0x3100 &&
          vertex.geometry->instance == 0x2100 && vertex.joint == 1 &&
          vertex.vertex == 3);
  vertex = jfg::presentation_vertex_identity(scene, 0x5040, 0x701e);
  require(vertex.geometry &&
          vertex.geometry->instance == 0x2100); // palette swap
  require(!jfg::presentation_vertex_identity(scene, 0x4040, 0xb01e).geometry);
  require(!jfg::presentation_vertex_identity(scene, 0x4040, 0x701f).geometry);
  require(!jfg::presentation_vertex_identity(scene, 0x4041, 0x701e).owner);
  scene.models.push_back(scene.models[0]);
  const auto ambiguous_palette = jfg::presentation_vertex_identity(scene, 0x4040, 0x701e);
  require(ambiguous_palette.owner && !ambiguous_palette.geometry);

  // Compact instances still appear in the task identity snapshot. Their
  // inline vertex bytes are not treated as pointers to a private palette.
  w8(0x8015004FU, 2);
  w8(0x8011001FU, 2);
  w32(0x80120004U, 0x80140100U);
  w32(0x80140100U, 0x80150100U);
  w32(0x80140104U, 0x80160100U);
  w8(0x8015014EU, 1);
  w8(0x8015014FU, 2);
  w8(0x80150113U, 3);
  w32(0x80140110U, 0xffff0001U);
  w32(0x80140114U, 0x00140020U);
  const auto lod = tracker.capture(ram, 118);
  require(lod.models.size() == 2 && lod.models[1].palettes[0] == 0 &&
          lod.models[1].vertices == 0x160100U);
  vertex = jfg::presentation_vertex_identity(lod, 0x170040U, 0x16010aU);
  require(vertex.geometry && vertex.geometry->instance == 0x80140100U &&
          vertex.vertex == 1);

  // Inline compact vertices can accidentally look like in-range pointers.
  // Their overlap with the palette fields must still prevent ownership.
  w32(0x80140104U, 0x80140110U);
  w32(0x80140110U, 0x80171000U);
  w32(0x80140114U, 0x80171100U);
  const auto inline_lod = tracker.capture(ram, 118);
  require(inline_lod.models.size() == 2 &&
          inline_lod.models[1].palettes[0] == 0);

  // Identical billboard assets retain distinct actor lifetimes. Address
  // reuse, object frees, expiry and level changes cannot reuse old ownership.
  w32(0x80180000U, 0x80190000U);
  tracker.sprite(ram, 0x80180000U, 0x80100000U, 0x801a0000U, 118);
  auto sprites = tracker.capture(ram, 118);
  require(sprites.sprites.size() == 1 &&
          sprites.sprites[0].anchor == 0x190000U &&
          sprites.sprites[0].lifetime == sprites.models[0].lifetime);
  const auto old_sprite = sprites.sprites[0].lifetime;
  tracker.retire(0x80100000U);
  require(tracker.capture(ram, 120).sprites.empty());
  tracker.sprite(ram, 0x80180000U, 0x80100000U, 0x801a0000U, 120);
  sprites = tracker.capture(ram, 120);
  require(sprites.sprites.size() == 1 &&
          sprites.sprites[0].lifetime != old_sprite);
  require(tracker.capture(ram, 127).sprites.empty());
  tracker.sprite(ram, 0x80180000U, 0x80100000U, 0x801a0000U, 128);
  w32(0x800FB114U, 3);
  require(tracker.capture(ram, 128).sprites.empty());
  // Multiple pickups with the same asset are separate owners, including
  // a sprite-only actor with no model array. Freeing one preserves the other.
  w32(0x800F2CA8U, 2);
  w32(0x80130004U, 0x80100200U);
  w32(0x80100240U, 0x80110200U);
  w32(0x8010026CU, 0);
  w8(0x8011021FU, 0);
  w32(0x80180004U, 0x80190010U);
  tracker.sprite(ram, 0x80180000U, 0x80100000U, 0x801a0000U, 130);
  tracker.sprite(ram, 0x80180004U, 0x80100200U, 0x801a0000U, 130);
  sprites = tracker.capture(ram, 130);
  require(sprites.sprites.size() == 2 &&
          sprites.sprites[0].sprite == sprites.sprites[1].sprite &&
          sprites.sprites[0].actor != sprites.sprites[1].actor &&
          sprites.sprites[0].lifetime != sprites.sprites[1].lifetime);
  tracker.retire(0x80100000U);
  sprites = tracker.capture(ram, 132);
  require(sprites.sprites.size() == 1 && sprites.sprites[0].actor == 0x80100200U);
  scene.models.resize(3);
  scene.models.push_back(scene.models[1]);
  scene.models.back().instance++;
  require(!jfg::presentation_vertex_identity(scene, 0x4040, 0x701e).geometry);
  // Pool particles share assets but never lifetimes. Free and immediate
  // reuse between captures must invalidate the old interpolation history.
  tracker.particles_clear();
  tracker.retire(0x80100200U);
  w8(0x801b002dU, 2);
  w32(0x801b004cU, 0x801c0000U);
  tracker.particle_sprite(ram,0x80180000U,0x801b0000U,0x801c0000U,134);
  require(tracker.capture(ram,134).sprites.empty()); // no observed allocation
  tracker.particle_allocate(ram,0x801b0000U);
  tracker.particle_sprite(ram,0x80180000U,0x801b0000U,0x801c0000U,134);
  sprites = tracker.capture(ram,134);
  require(sprites.sprites.size()==1 && sprites.sprites[0].actor==0x801b0000U);
  const auto particle_lifetime = sprites.sprites[0].lifetime;
  w8(0x801b00a5U,2);
  w32(0x801b00c4U,0x801c0000U);
  tracker.particle_allocate(ram,0x801b0078U);
  tracker.particle_sprite(ram,0x80180004U,0x801b0078U,0x801c0000U,134);
  sprites = tracker.capture(ram,134);
  require(sprites.sprites.size()==2 &&
          sprites.sprites[0].lifetime!=sprites.sprites[1].lifetime);
  tracker.particle_retire(0x801b0000U);
  tracker.particle_allocate(ram,0x801b0000U);
  require(tracker.capture(ram,136).sprites.size()==1);
  tracker.particle_sprite(ram,0x80180000U,0x801b0000U,0x801c0000U,136);
  sprites=tracker.capture(ram,136);
  require(sprites.sprites.size()==2 && sprites.sprites[0].lifetime!=particle_lifetime);
  w32(0x801b004cU,0x801c0100U); // asset changed without a fresh anchor
  require(tracker.capture(ram,136).sprites.size()==1);
  tracker.particle_sprite(ram,0x80180000U,0x801b0000U,0x801c0000U,136);
  require(tracker.capture(ram,136).sprites.size()==1);
  require(tracker.capture(ram,143).sprites.empty()); // stale anchors
  tracker.particle_allocate(ram,0); // failed allocation cannot mint ownership
  w8(0x801b00a5U,0x80); // a freed slot is never captured
  tracker.particle_sprite(ram,0x80180004U,0x801b0078U,0x801c0000U,144);
  require(tracker.capture(ram,144).sprites.empty());
  w8(0x801b00a5U,2);
  tracker.particle_sprite(ram,0x80180004U,0x801b0078U,0x801c0000U,144);
  require(tracker.capture(ram,144).sprites.size()==1);
  tracker.particles_clear();
  require(tracker.capture(ram,144).sprites.empty());
  tracker.particle_allocate(ram,0x801b0078U);
  tracker.particle_sprite(ram,0x80180004U,0x801b0078U,0x801c0000U,144);
  w32(0x800FB114U,4);
  require(tracker.capture(ram,144).sprites.empty());

  {
    // RegionID reorders the same 20 sparkles as the camera turns. The
    // temporary stack transform and emitted anchor order are not identity.
    const auto saved_ram=ram;
    auto region_layout=jfg::test::renderer_layout;region_layout.regionControl_active=0x10U;
    jfg::PresentationIdentityTracker marker{region_layout};
    w8(0x801D000FU,0);
    w32(0x800F2CA8U,1);w8(0x80100049U,136);
    w32(0x80100068U,0x801D0000U);w8(0x801D0010U,128);
    w32(0x801100ACU,0x801C0000U);w32(0x801C0000U,0x801A0000U);
    const auto emit=[&](unsigned slot,unsigned anchor,std::uint64_t tick) {
      w32(0x80180000U,0x80190000U+anchor*16U);
      marker.region_sprite(ram,0x80180000U,0x80100000U,0x801D0000U,
          slot,0x801A0000U,tick);
    };
    for(unsigned slot=0;slot<20;++slot)emit(slot,slot,150);
    const auto marker_first=marker.capture(ram,150);
    require(marker_first.sprites.size()==20);
    jfg::PresentationIdentityTracker former_layout{jfg::test::renderer_layout};
    former_layout.region_sprite(ram,0x80180000U,0x80100000U,0x801D0000U,0,0x801A0000U,150);
    require(former_layout.capture(ram,150).sprites.empty());
    std::map<unsigned,std::array<std::uint64_t,4>> keys;
    for(const auto& sprite:marker_first.sprites) {
      require(sprite.actor==0x80100000U && sprite.control==0x801D0000U);
      keys[sprite.sub_id]=jfg::presentation_sprite_key(sprite,7);
    }
    require(keys.size()==20 && keys[1]!=keys[20]);
    for(unsigned slot=0;slot<20;++slot)emit(slot,19-slot,152);
    const auto sorted=marker.capture(ram,152);
    require(sorted.sprites.size()==20 && sorted.sprites.front().sub_id==20);
    for(const auto& sprite:sorted.sprites)
      require(jfg::presentation_sprite_key(sprite,7)==keys[sprite.sub_id]);
    emit(20,0,152);require(marker.capture(ram,152).sprites.size()==19);
    w8(0x801D0010U,0);require(marker.capture(ram,154).sprites.empty());
    w8(0x801D0010U,255);emit(0,0,156);
    w32(0x80100068U,0x801D0200U);require(marker.capture(ram,156).sprites.empty());
    w32(0x80100068U,0x801D0000U);emit(0,0,158);
    marker.retire(0x80100000U);require(marker.capture(ram,158).sprites.empty());
    emit(0,0,160);const auto marker_reused=marker.capture(ram,160);
    require(marker_reused.sprites.size()==1 && jfg::presentation_sprite_key(marker_reused.sprites[0],7)!=keys[1]);
    w8(0x80100049U,67);emit(0,0,162);require(marker.capture(ram,162).sprites.empty());
    w8(0x80100049U,136);w32(0x801C0000U,0x801A0100U);
    emit(0,0,164);require(marker.capture(ram,164).sprites.empty());
    w32(0x801C0000U,0x801A0000U);emit(0,0,166);
    require(marker.capture(ram,173).sprites.empty());
    ram=saved_ram;
  }
  {
    // Mizar's two eye sprites share an actor but own independent histories.
    // Direct draws bind the emitted anchor, never its rotating scratch address.
    const auto saved_ram=ram;
    w32(0x800FB114U,80);w32(0x800F2CA8U,1);
    w32(0x80130000U,0x80100000U);w8(0x801000A0U,0);
    w8(0x8011001FU,0);w32(0x8010006CU,0);
    w32(0x80100068U,0x801D0000U);
    w32(0x801100ACU,0x801C0000U);
    w32(0x801C0000U,0x801A0000U);w32(0x801C0004U,0x801A0100U);
    jfg::PresentationIdentityTracker direct{jfg::test::renderer_layout};
    const auto emit=[&](unsigned anchor,unsigned slot,unsigned index,std::uint64_t tick) {
      direct.direct_sprite(ram,anchor,0x80100000U,0x801A0000U+index*256U,index,slot,tick);
    };
    emit(0x80190000U,0x101U,0,150);emit(0x80190010U,0x102U,1,150);
    const auto direct_first=direct.capture(ram,150);
    require(direct_first.sprites.size()==2);
    const auto glow=jfg::presentation_sprite_key(direct_first.sprites[0],7);
    const auto flare=jfg::presentation_sprite_key(direct_first.sprites[1],7);
    require(glow!=flare && glow!=jfg::presentation_sprite_key(direct_first.sprites[0],8));
    // Same actor/slot survives a new anchor and native frame.
    w8(0x80190000U,9);w8(0x80190010U,9);
    emit(0x80190100U,0x101U,0,152);emit(0x80190110U,0x102U,1,152);
    auto next=direct.capture(ram,152);
    require(next.sprites.size()==2 && jfg::presentation_sprite_key(next.sprites[0],7)==glow &&
            jfg::presentation_sprite_key(next.sprites[1],7)==flare);
    // Reusing scratch, changing control, invalid assets and allocation reuse
    // must never borrow an earlier effect's interpolation history.
    w8(0x80190100U,17);require(direct.capture(ram,152).sprites.size()==1);
    w32(0x80100068U,0x801D0100U);require(direct.capture(ram,152).sprites.empty());
    emit(0x80190100U,0x100U,0,154);next=direct.capture(ram,154);
    require(next.sprites.size()==1 && jfg::presentation_sprite_key(next.sprites[0],7)!=glow);
    w32(0x801C0000U,0x801A0200U);emit(0x80190100U,0x100U,0,154);
    require(direct.capture(ram,154).sprites.empty());
    w32(0x801C0000U,0x801A0000U);emit(0x80190100U,0x101U,0,156);
    next=direct.capture(ram,156);require(next.sprites.size()==1);
    const auto before_retire=jfg::presentation_sprite_key(next.sprites[0],7);
    direct.retire(0x80100000U);emit(0x80190100U,0x101U,0,158);
    require(jfg::presentation_sprite_key(direct.capture(ram,158).sprites[0],7)!=before_retire);
    require(direct.capture(ram,165).sprites.empty());
    emit(0x80190100U,0x101U,0,166);w32(0x800F2CA8U,0);
    require(direct.capture(ram,166).sprites.empty());
    ram=saved_ram;
  }
  {
    const auto saved_ram=ram;
    w32(0x800FB114U,80);w32(0x800F2CA8U,1);
    w32(0x80130000U,0x80100000U);w8(0x801000A0U,0);
    w8(0x8011001FU,0);w32(0x8010006CU,0);
    w32(0x80100068U,0x801A0000U);w32(0x800FA634U,0);
    jfg::PresentationIdentityTracker tracer_tracker{jfg::test::renderer_layout};
    tracer_tracker.tracer(ram,0x80100000U,0x801B0000U,0x80190000U,150);
    const auto tracer_first=tracer_tracker.capture(ram,150);
    require(tracer_first.tracers.size()==1);
    const auto tracer_lifetime=tracer_first.tracers[0].lifetime;
    require(tracer_first.tracers[0].vertices==0x1B0000U);
    tracer_tracker.tracer(ram,0x80100000U,0x801B0100U,0x80190000U,152);
    auto tracer_second=tracer_tracker.capture(ram,152);
    require(tracer_second.tracers.size()==2 &&
            tracer_second.tracers[1].lifetime==tracer_lifetime);
    w8(0x801B0000U,9); // Scratch buffer reused; retained snapshot is immutable.
    require(tracer_tracker.capture(ram,152).tracers.size()==1);
    require(tracer_first.tracers[0].vertices==0x1B0000U);
    w32(0x80190000U,27); // Exact emitted matrix ownership is required.
    require(tracer_tracker.capture(ram,152).tracers.empty());
    tracer_tracker.tracer(ram,0x80100000U,0x801B0000U,0x80190000U,154);
    require(tracer_tracker.capture(ram,161).tracers.empty());
    tracer_tracker.tracer(ram,0x80100000U,0x801B0000U,0x80190000U,162);
    w32(0x80100068U,0x801A0100U);
    require(tracer_tracker.capture(ram,162).tracers.empty());
    tracer_tracker.retire(0x80100000U);
    tracer_tracker.tracer(ram,0x80100000U,0x801B0000U,0x80190000U,164);
    tracer_second=tracer_tracker.capture(ram,164);
    require(tracer_second.tracers.size()==1 &&
            tracer_second.tracers[0].lifetime!=tracer_lifetime);
    w32(0x800F2CA8U,0);
    require(tracer_tracker.capture(ram,166).tracers.empty());
    w32(0x800F2CA8U,1);
    tracer_tracker.tracer(ram,0x80100000U,0x801B0000U,0x80190000U,168);
    w32(0x800FB114U,81);
    require(tracer_tracker.capture(ram,168).tracers.empty());
    tracer_tracker.tracer(ram,0x80100000U,0x803FFFF0U,0x80190000U,170);
    // This synthetic RAM is8MiB; use an unequivocally out-of-range stream.
    tracer_tracker.tracer(ram,0x80100000U,0x807FFFF0U,0x80190000U,170);
    require(tracer_tracker.capture(ram,170).tracers.size()==1);
    ram=saved_ram;
  }
  // Two-frame rigid matrix buffers preserve actor/model identity, while
  // overwritten memory, freed actors and changed camera/level must not.
  w32(0x800FB114U, 5); w32(0x800F2CA8U, 1);
  w8(0x801000A0U, 0); w8(0x8011001FU, 1);
  w32(0x80120000U, 0x80140000U); w32(0x80140000U,0x80150000U);
  w32(0x80140004U,0x80160000U); w8(0x80150013U,3);
  w8(0x8015004EU,0); w8(0x8015004FU,0);
  w32(0x800FA630U,1); w32(0x800FA634U,0);
  w32(0x800FAAB0U,0x3f800000U); w32(0x800FAF78U,0x40000000U);w32(0x800FAA70U,0x40400000U);
  jfg::PresentationIdentityTracker rigid_tracker{jfg::test::renderer_layout};
  rigid_tracker.rigid(ram,0x80190000U,0x80100000U,200);
  auto rigid_scene=rigid_tracker.capture(ram,200);
  require(rigid_scene.rigids[0].pose.world[0]==1 && rigid_scene.rigids[0].pose.view[0]==2 && rigid_scene.rigids[0].pose.projection[0]==3);
  w32(0x800FAAB0U,0x40800000U); // Scratch is reused; captured operands remain immutable.
  require(rigid_tracker.capture(ram,200).rigids[0].pose.world[0]==1);
  require(rigid_scene.rigids.size()==1 && rigid_scene.models.size()==1);
  const auto rigid_key=jfg::presentation_rigid_key(rigid_scene,0x190000U,0x160000U,3);
  require(rigid_key[0]!=0 && rigid_key[3]!=0 && rigid_key[2]==0x80150000U);
  require(jfg::presentation_rigid_key(rigid_scene,0x190000U,0x160001U,1)[0]==0);
  require(jfg::presentation_rigid_key(rigid_scene,0x190000U,0x160000U,4)[0]==0);
  require(jfg::presentation_rigid_key(rigid_scene,0x190000U,0x160000U,0)[0]==0);
  {
    // A custom-printed draw's own world matrix (objPrintCustomObject ->
    // mathMtxCatF -> mathMtxF2L; Mizar's shock sphere) owns static vertex
    // batches outside any model. Every batch under that verified matrix
    // shares one key; an ordinary camPushModelMtx owner still needs geometry.
    w32(0x801A0000U,0x40A00000U);
    jfg::PresentationIdentityTracker custom{jfg::test::renderer_layout};
    custom.rigid(ram,0x80192000U,0x80100000U,200,0,0x801A0000U);
    const auto custom_scene=custom.capture(ram,200);
    require(custom_scene.rigids.size()==1 && custom_scene.rigids[0].custom && custom_scene.rigids[0].pose.world[0]==5);
    const auto custom_first=jfg::presentation_rigid_key(custom_scene,0x192000U,0x170000U,8);
    const auto custom_second=jfg::presentation_rigid_key(custom_scene,0x192000U,0x1700B0U,16);
    require(custom_first[0]!=0 && custom_first[3]!=0 && custom_first==custom_second && (custom_first[2]&0xFFFFFFFFU)==0x43555354U);
    require(jfg::presentation_rigid_key(rigid_scene,0x190000U,0x170000U,3)[0]==0);
    require(jfg::presentation_rigid_key(custom_scene,0x192000U,0x170000U,0)[0]==0);
    // An actor with no model instances (US LightBeam shards) is keyed by its
    // own verified camPushModelMtx matrix, like a custom draw.
    w8(0x8011001FU,0);
    jfg::PresentationIdentityTracker shard{jfg::test::renderer_layout};
    shard.rigid(ram,0x80190000U,0x80100000U,200);
    const auto shard_scene=shard.capture(ram,200);
    require(shard_scene.rigids.size()==1 && !shard_scene.rigids[0].custom && shard_scene.models.empty());
    const auto shard_key=jfg::presentation_rigid_key(shard_scene,0x190000U,0x170000U,8);
    require(shard_key[0]!=0 && shard_key[3]!=0 && (shard_key[2]&0xFFFFFFFFU)==0x43555354U &&
            shard_key==jfg::presentation_rigid_key(shard_scene,0x190000U,0x170050U,4));
    w8(0x8011001FU,1);
  }
  {
    // The same key actor/model is drawn repeatedly. Native key indices must
    // distinguish identical geometry, independent of matrix address/draw order.
    jfg::PresentationIdentityTracker keys{jfg::test::renderer_layout};
    keys.rigid(ram,0x80191000U,0x80100000U,200,1);
    keys.rigid(ram,0x80191100U,0x80100000U,200,2);
    auto keys_first_scene=keys.capture(ram,200);
    const auto key_one=jfg::presentation_rigid_key(keys_first_scene,0x191000U,0x160000U,3);
    const auto key_two=jfg::presentation_rigid_key(keys_first_scene,0x191100U,0x160000U,3);
    require(key_one[0] && key_two[0] && key_one!=key_two);
    keys.rigid(ram,0x80191200U,0x80100000U,202,2);
    keys.rigid(ram,0x80191300U,0x80100000U,202,1);
    auto keys_second_scene=keys.capture(ram,202);
    require(jfg::presentation_rigid_key(keys_second_scene,0x191200U,0x160000U,3)==key_two);
    require(jfg::presentation_rigid_key(keys_second_scene,0x191300U,0x160000U,3)==key_one);
    w32(0x80191200U,0xdeadbeefU);
    require(!jfg::presentation_rigid_key(keys.capture(ram,202),0x191200U,0x160000U,3)[0]);
    keys.retire(0x80100000U);
    keys.rigid(ram,0x80191300U,0x80100000U,204,1);
    require(jfg::presentation_rigid_key(keys.capture(ram,204),0x191300U,0x160000U,3)!=key_one);
    require(keys.capture(ram,211).rigids.empty());
  }
  {
    using Scope=jfg::KeyboardPresentationScope;
    std::uint32_t key_context=Scope::inactive;
    {
      Scope key(key_context,true,true,24,52,40);require(key_context==40);
      { Scope nested(key_context,false,false,0,0,0);require(key_context==40); }
      { Scope other(key_context,true,false,24,52,2);require(key_context==Scope::inactive); }
      require(key_context==40);
    }
    require(key_context==Scope::inactive);
    { Scope invalid(key_context,true,true,24,52,41);require(key_context==Scope::inactive); }
    { Scope screen(key_context,true,true,23,52,2);require(key_context==Scope::inactive); }
    { Scope model(key_context,true,true,24,51,2);require(key_context==Scope::inactive); }
  }
  rigid_tracker.rigid(ram,0x80190100U,0x80100000U,202);
  rigid_scene=rigid_tracker.capture(ram,202);
  require(jfg::presentation_rigid_key(rigid_scene,0x190100U,0x160000U,3)==rigid_key);
  w32(0x80190000U,123); // old transient buffer now belongs to other work
  require(rigid_tracker.capture(ram,202).rigids.size()==1);
  rigid_tracker.rigid(ram,0x80190200U,0x80100200U,202); // not in live actor list
  require(rigid_tracker.capture(ram,202).rigids.size()==1);
  require(rigid_tracker.capture(ram,209).rigids.empty());
  rigid_tracker.retire(0x80100000U);
  rigid_tracker.rigid(ram,0x80190000U,0x80100000U,210);
  rigid_scene=rigid_tracker.capture(ram,210);
  const auto reused_rigid=jfg::presentation_rigid_key(rigid_scene,0x190000U,0x160000U,3);
  require(reused_rigid[0]!=0 && reused_rigid[0]!=rigid_key[0]);
  rigid_scene.models.push_back(rigid_scene.models[0]);
  require(jfg::presentation_rigid_key(rigid_scene,0x190000U,0x160000U,3)[0]==0);
  w32(0x800FA634U,1);
  rigid_tracker.rigid(ram,0x80190000U,0x80100000U,212);
  rigid_scene=rigid_tracker.capture(ram,212);
  require(jfg::presentation_rigid_key(rigid_scene,0x190000U,0x160000U,3)[3]!=rigid_key[3]);
  w32(0x800FB114U,6);
  require(rigid_tracker.capture(ram,214).rigids.empty());
  rigid_tracker.rigid(ram,0x80190001U,0x80100000U,216);
  require(rigid_tracker.capture(ram,216).rigids.empty());
  {
    const auto saved_ram=ram;
    w32(0x800FB114U,7);w32(0x800F2CA8U,1);w8(0x8011001FU,0);
    w32(0x8010006CU,0);w8(0x80100048U,0);w8(0x80100049U,40);
    w32(0x80100068U,0x801a0000U);w32(0x801a0190U,0x801b0000U);w8(0x801a01daU,0);
    jfg::PresentationIdentityTracker wave_tracker{jfg::test::renderer_layout};
    wave_tracker.rigid(ram,0x80190000U,0x80100000U,220);
    auto wave_scene=wave_tracker.capture(ram,220);require(wave_scene.shockwaves.size()==1);
    auto owner=jfg::presentation_rigid_owner(wave_scene,0x190000U);require(owner);
    require(jfg::presentation_shockwave_batch(wave_scene,*owner,0x1a0000U,20));
    require(!jfg::presentation_shockwave_batch(wave_scene,*owner,0x1a0000U,21));
    require(!jfg::presentation_shockwave_batch(wave_scene,*owner,0x1a0001U,1));
    const auto lifetime=wave_scene.shockwaves[0].lifetime;
    w8(0x801a01daU,1);wave_tracker.rigid(ram,0x80190000U,0x80100000U,222);
    wave_scene=wave_tracker.capture(ram,222);owner=jfg::presentation_rigid_owner(wave_scene,0x190000U);
    require(wave_scene.shockwaves.size()==1 && wave_scene.shockwaves[0].lifetime==lifetime);
    require(jfg::presentation_shockwave_batch(wave_scene,*owner,0x1a00c8U,20));
    require(!jfg::presentation_shockwave_batch(wave_scene,*owner,0x1a0000U,20));
    wave_tracker.retire(0x80100000U);wave_tracker.rigid(ram,0x80190000U,0x80100000U,224);
    require(wave_tracker.capture(ram,224).shockwaves[0].lifetime!=lifetime);
    w8(0x801a01daU,2);require(wave_tracker.capture(ram,224).shockwaves.empty());
    w8(0x801a01daU,0);w8(0x80100049U,39);require(wave_tracker.capture(ram,224).shockwaves.empty());
    ram=saved_ram;
  }
  {
    const auto saved_ram = ram;
    // A grounded severed body has no model array. Its explicit baked DMA
    // ranges must acquire the same rigid camera interpolation as live actors.
    w32(0x800FB114U,7); w32(0x800F2CA8U,1);
    w8(0x8011001FU,0); w32(0x8010006CU,0);
    w8(0x80100048U,0); w8(0x80100049U,64);
    w32(0x80100068U,0x801a0000U);
    w32(0x801a0004U,0x801b0000U);
    w32(0x801a000cU,0x801c0000U);
    w32(0x801a0010U,0x801c0100U);
    for (const auto dl : {0x801c0000U,0x801c0100U}) {
      w32(dl,0xE7000000U);w32(dl+4,0);
      w32(dl+8,0x04180026U);w32(dl+12,0x001b0000U);
      w32(dl+16,0x04180026U);w32(dl+20,0x001b001eU);
      w32(dl+24,0xB8000000U);w32(dl+28,0);
    }
    jfg::PresentationIdentityTracker limb_tracker{jfg::test::renderer_layout};
    limb_tracker.rigid(ram,0x80190000U,0x80100000U,220);
    auto limbs=limb_tracker.capture(ram,220);
    require(limbs.models.empty() && limbs.limbs.size()==1 &&
        limbs.limbs[0].ranges.size()==2);
    const auto key=jfg::presentation_rigid_key(limbs,0x190000U,0x1b0000U,3);
    require(key[0]!=0 && key[3]!=0);
    require(jfg::presentation_rigid_key(limbs,0x190000U,0x1b001eU,3)==key);
    require(jfg::presentation_rigid_key(limbs,0x190000U,0x1b0001U,3)[0]==0);
    require(jfg::presentation_rigid_key(limbs,0x190000U,0x1b0000U,4)[0]==0);
    require(jfg::presentation_rigid_key(limbs,0x190000U,0x1b003cU,1)[0]==0);
    limb_tracker.rigid(ram,0x80190100U,0x80100000U,222);
    require(jfg::presentation_rigid_key(limb_tracker.capture(ram,222),
        0x190100U,0x1b0000U,3)==key); // transient matrix buffer swap
    limb_tracker.retire(0x80100000U);
    limb_tracker.rigid(ram,0x80190000U,0x80100000U,224);
    require(jfg::presentation_rigid_key(limb_tracker.capture(ram,224),
        0x190000U,0x1b0000U,3)[0]!=key[0]); // same addresses, new lifetime
    w32(0x801c000cU,0x001afff6U);
    require(limb_tracker.capture(ram,224).limbs.empty()); // before allocation
    w32(0x801c000cU,0x001b0001U);
    require(limb_tracker.capture(ram,224).limbs.empty()); // misaligned vertex
    w32(0x801c000cU,0x001b0000U);w32(0x801c0008U,0x06000000U);
    require(limb_tracker.capture(ram,224).limbs.empty()); // unproven nested list
    w32(0x801c0008U,0x04180026U);w32(0x801c0018U,0);w32(0x801c0118U,0);
    require(limb_tracker.capture(ram,224).limbs.empty()); // no terminator
    w32(0x801c0018U,0xB8000000U);w32(0x801c0118U,0xB8000000U);
    w8(0x80100049U,63);
    require(limb_tracker.capture(ram,224).limbs.empty()); // only native limb path
    ram = saved_ram;
  }
  {
    jfg::BeamUvHistory beam_history;
    jfg::BeamUvSample sample{{1,2,3,4,0x4245414dU,4,0x1004},{31,31.875F},true};
    std::array samples{sample};
    require(beam_history.record(samples,100,true)[0]==std::array<float,2>{});
    samples[0].uv[1]=0;
    auto v=beam_history.record(samples,102,true)[0];
    require(v==std::array<float,2>{0,0.125F});
    // The 120 FPS phases stay on the short scroll through a 32-texel wrap.
    require(samples[0].uv[1]-v[1]*0.75F==-0.09375F);
    require(samples[0].uv[1]-v[1]*0.25F==-0.03125F);
    require(beam_history.record(samples,102,true)[0]==std::array<float,2>{});
    auto seam=samples[0];seam.key[6]+=4;seam.uv[1]+=16;
    std::array seams{samples[0],seam};
    beam_history.record(seams,104,true);
    for(auto& s:seams)s.uv[1]+=0.125F;
    const auto separate=beam_history.record(seams,106,true);
    require(separate[0][1]==0.125F && separate[1][1]==0.125F);
    auto conflict=seams[0];conflict.uv[1]+=1;
    std::array bad{seams[0],conflict};
    require(beam_history.record(bad,108,true)[0]==std::array<float,2>{});
    require(beam_history.record(seams,110,true)[0]==std::array<float,2>{});
    for(auto& s:seams)s.uv[1]+=0.125F;
    require(beam_history.record(seams,112,false)[0]==std::array<float,2>{}); // Cut.
    for(auto& s:seams){s.uv[1]+=0.125F;s.geometry_matched=false;}
    require(beam_history.record(seams,114,true)[0]==std::array<float,2>{});
    for(auto& s:seams){s.geometry_matched=true;s.key[0]++;}
    require(beam_history.record(seams,116,true)[0]==std::array<float,2>{}); // Reused actor.
    seams[0].uv[0]+=1;
    require(beam_history.record(seams,118,true)[0]==std::array<float,2>{}); // Material seam changed.
    require(beam_history.record(seams,130,true)[0]==std::array<float,2>{}); // Missing scenes.
    require(beam_history.record(seams,120,true)[0]==std::array<float,2>{}); // Rewind.
    beam_history.clear();require(beam_history.record(seams,122,true)[0]==std::array<float,2>{});
  }
  {
    jfg::GlassUvHistory glass_history;
    jfg::GlassUvSample glass_sample{{1,2,3,4,5},{31.5F,8.0F},{32,32}};
    std::array samples{glass_sample};
    require(glass_history.record(samples,100)[0]==std::array<float,2>{});
    samples[0].uv={0.5F,10.0F};
    const auto velocity=glass_history.record(samples,102)[0];
    require(velocity==std::array<float,2>{1,2});
    // At half phase the reflected coordinate is the shortest wrapped midpoint.
    require(samples[0].uv[0]-velocity[0]*0.5F==0.0F);
    require(glass_history.record(samples,102)[0]==std::array<float,2>{});
    samples[0].key[0]++;
    require(glass_history.record(samples,104)[0]==std::array<float,2>{});
    samples[0].uv={2,12};
    require(glass_history.record(samples,106)[0]==std::array<float,2>{1.5F,2});
    auto glass_duplicate=samples[0];glass_duplicate.uv[0]+=1;
    std::array conflicting{samples[0],glass_duplicate};
    const auto rejected=glass_history.record(conflicting,108);
    require(rejected[0]==std::array<float,2>{} && rejected[1]==std::array<float,2>{});
    require(glass_history.record(samples,110)[0]==std::array<float,2>{});
    samples[0].uv={5,14};
    require(glass_history.record(samples,120)[0]==std::array<float,2>{}); // Missing scene.
    glass_history.clear();require(glass_history.record(samples,122)[0]==std::array<float,2>{});
    samples[0].period={0,32};
    require(glass_history.record(samples,124)[0]==std::array<float,2>{});
  }
  // Intact glass shares one quad across panes. Actor lifetime and control
  // own its motion even when the triangle/UV buffer flips. Shards and invalid
  // selectors must never keep that intact-pane key.
  {
    w8(0x80100048U,0);w8(0x80100049U,78);
    w32(0x80100068U,0x801D0000U);
    w32(0x80100088U,1);w32(0x8010008CU,0);
    w32(0x801D000CU,0x801E0000U);
    w32(0x801D0004U,0x801E0100U);w32(0x801D0008U,0x801E0200U);
    rigid_tracker.rigid(ram,0x80190000U,0x80100000U,218);
    auto panes=rigid_tracker.capture(ram,218);
    require(panes.glass.size()==1);
    // Real intact glass refers to a linked overlay constant, while F3DDKR
    // sees the translated copy in its expanded RDRAM snapshot.
    w32(0x801D000CU,0x86501134U);
    require(rigid_tracker.capture(ram,218).glass.empty());
    const auto resolve_glass=[](std::uint32_t address) {
      return jfg::translate_rt64_overlay_address(address,4U*1024U*1024U,
          {0x86500000U,0x1200U,0x00400000U});
    };
    auto expanded_ram=ram;expanded_ram.resize(8U*1024U*1024U);
    const auto resolved_panes=rigid_tracker.capture(expanded_ram,218,resolve_glass);
    require(resolved_panes.glass.size()==1);
    require(resolved_panes.glass[0].vertices==0x00401134U);
    require(jfg::presentation_rigid_key(resolved_panes,0x190000U,0x00401134U,4)[0]);
    w32(0x801D000CU,0x865011F0U); // Incomplete quad at the overlay boundary.
    expanded_ram=ram;expanded_ram.resize(8U*1024U*1024U);
    require(rigid_tracker.capture(expanded_ram,218,resolve_glass).glass.empty());
    w32(0x801D000CU,0x86501200U);
    expanded_ram=ram;expanded_ram.resize(8U*1024U*1024U);
    require(rigid_tracker.capture(expanded_ram,218,resolve_glass).glass.empty());
    w32(0x801D000CU,0x801E0000U);
    panes=rigid_tracker.capture(ram,218);
    const auto key=jfg::presentation_rigid_key(panes,0x190000U,0x1E0000U,4);
    require(key[0] && key[3]);
    w32(0x8010008CU,1);
    rigid_tracker.rigid(ram,0x80190100U,0x80100000U,220);
    panes=rigid_tracker.capture(ram,220);
    require(jfg::presentation_rigid_key(panes,0x190100U,0x1E0000U,4)==key);
    require(!jfg::presentation_rigid_key(panes,0x190100U,0x1E0001U,1)[0]);
    require(!jfg::presentation_rigid_key(panes,0x190100U,0x1E0000U,5)[0]);
    auto second=panes.glass[0];second.actor+=0x200U;second.lifetime++;
    panes.glass.push_back(second); // Shared source must not cause cross-pane ambiguity.
    require(jfg::presentation_rigid_key(panes,0x190100U,0x1E0000U,4)==key);
    panes.glass.push_back(panes.glass[0]);
    require(!jfg::presentation_rigid_key(panes,0x190100U,0x1E0000U,4)[0]);
    w32(0x8010008CU,2);require(rigid_tracker.capture(ram,220).glass.empty());
    w32(0x8010008CU,0);w32(0x80100088U,0);
    require(rigid_tracker.capture(ram,220).glass.empty());
    w32(0x80100088U,0xFFFFFFFFU);
    require(rigid_tracker.capture(ram,220).glass.empty());
    w32(0x80100088U,1);w32(0x801D0004U,0);
    require(rigid_tracker.capture(ram,220).glass.empty());
    w32(0x80100068U,0);
  }
  // Bending bridge geometry has stable actor/model/vertex ownership, even
  // when its vertex buffer changes. No other behavior gets this path.
  w8(0x80100048U,0);w8(0x80100049U,55);
  rigid_tracker.rigid(ram,0x80190000U,0x80100000U,218);
  auto bridge_scene=rigid_tracker.capture(ram,218);
  require(bridge_scene.models[0].deforming_bridge && bridge_scene.rigids.size()==1);
  const auto* bridge=jfg::presentation_bridge_vertices(
      bridge_scene,bridge_scene.rigids[0],0x16000aU,2);
  require(bridge && bridge->instance==0x80140000U);
  const auto bridge_lifetime=bridge->lifetime;
  require(!jfg::presentation_bridge_vertices(bridge_scene,bridge_scene.rigids[0],0x16000aU,3));
  require(!jfg::presentation_bridge_vertices(bridge_scene,bridge_scene.rigids[0],0x160001U,1));
  require(!jfg::presentation_bridge_vertices(bridge_scene,bridge_scene.rigids[0],0x160000U,0));
  auto wrong_bridge_owner=bridge_scene.rigids[0];++wrong_bridge_owner.actor;
  require(!jfg::presentation_bridge_vertices(bridge_scene,wrong_bridge_owner,0x160000U,1));
  wrong_bridge_owner=bridge_scene.rigids[0];++wrong_bridge_owner.lifetime;
  require(!jfg::presentation_bridge_vertices(bridge_scene,wrong_bridge_owner,0x160000U,1));
  w32(0x80140004U,0x80161000U);
  bridge_scene=rigid_tracker.capture(ram,218);
  bridge=jfg::presentation_bridge_vertices(bridge_scene,bridge_scene.rigids[0],0x16100aU,2);
  require(bridge && bridge->lifetime==bridge_lifetime && bridge->instance==0x80140000U);
  require(!jfg::presentation_bridge_vertices(bridge_scene,bridge_scene.rigids[0],0x16000aU,1));
  bridge_scene.models.push_back(bridge_scene.models[0]);
  require(!jfg::presentation_bridge_vertices(bridge_scene,bridge_scene.rigids[0],0x16100aU,1));
  w8(0x80100049U,54);bridge_scene=rigid_tracker.capture(ram,218);
  require(!jfg::presentation_bridge_vertices(bridge_scene,bridge_scene.rigids[0],0x16100aU,1));
  w32(0x80140004U,0x80160000U);
  // Procedural beam vertices retain their logical index across the two DMA
  // buffers, but never bind another owner, stale matrix or malformed state.
  w8(0x80100048U,0); w8(0x80100049U,68);
  w32(0x80100068U,0x801d0000U);
  w8(0x801d00ccU,1);w8(0x801d00cdU,0);w8(0x801d00cfU,6);
  rigid_tracker.rigid(ram,0x80190000U,0x80100000U,220);
  auto beam_scene=rigid_tracker.capture(ram,220);
  require(beam_scene.beams.size()==1 && beam_scene.rigids.size()==1);
  const auto* beam=jfg::presentation_beam_vertex(beam_scene,beam_scene.rigids[0],0x1d0046U);
  require(beam && (0x1d0046U-beam->vertices)/10U==7U);
  require(!jfg::presentation_beam_vertex(beam_scene,beam_scene.rigids[0],0x1d0050U));
  require(!jfg::presentation_beam_vertex(beam_scene,beam_scene.rigids[0],0x1d0001U));
  const auto beam_life=beam->lifetime;
  w8(0x801d00cdU,1);
  beam_scene=rigid_tracker.capture(ram,222);
  beam=jfg::presentation_beam_vertex(beam_scene,beam_scene.rigids[0],0x1d0096U);
  require(beam && beam->lifetime==beam_life && (0x1d0096U-beam->vertices)/10U==7U);
  require(!jfg::presentation_beam_vertex(beam_scene,beam_scene.rigids[0],0x1d0046U));
  auto wrong_owner=beam_scene.rigids[0];++wrong_owner.actor;
  require(!jfg::presentation_beam_vertex(beam_scene,wrong_owner,0x1d0050U));
  wrong_owner=beam_scene.rigids[0];++wrong_owner.lifetime;
  require(!jfg::presentation_beam_vertex(beam_scene,wrong_owner,0x1d0050U));
  beam_scene.beams.push_back(beam_scene.beams[0]);
  require(!jfg::presentation_beam_vertex(beam_scene,beam_scene.rigids[0],0x1d0050U));
  w8(0x801d00cdU,2);require(rigid_tracker.capture(ram,224).beams.empty());
  w8(0x801d00cdU,0);w8(0x801d00cfU,8);require(rigid_tracker.capture(ram,224).beams.empty());
  w8(0x801d00cfU,6);w8(0x801d00ccU,0);require(rigid_tracker.capture(ram,224).beams.empty());
  w8(0x801d00ccU,1);w8(0x80100049U,67);require(rigid_tracker.capture(ram,224).beams.empty());
  w8(0x80100049U,68);rigid_tracker.retire(0x80100000U);
  require(rigid_tracker.capture(ram,226).beams[0].lifetime!=beam_life);
  require(rigid_tracker.capture(ram,226).rigids.empty());
  return 0;
}
