#include "jfg/renderer/frame_diagnostics_state.hpp"
#include "jfg/renderer/presentation_policy.hpp"
#include "jfg/renderer/video_settings.hpp"
#include "jfg/renderer/weapon_shortcut_hud.hpp"
#include "jfg/renderer/renderer_diagnostics.hpp"
#include <iostream>
#include "jfg/renderer/actor_lod_settings.hpp"
#include "jfg/renderer/shadow_settings.hpp"
#include "jfg/renderer/native_blur_mode.hpp"
#include "jfg/renderer/fog_settings.hpp"
int main() {
  unsigned failures = 0;
  auto check = [&](bool ok) {
    if (!ok)
      ++failures;
  };
  jfg::RendererResultHistory resultHistory;
  check(resultHistory.observe(0, 0) == jfg::RendererLogDecision::record);
  for (unsigned i=0; i<10000; ++i) check(resultHistory.observe(0, 0) == jfg::RendererLogDecision::unchanged);
  check(resultHistory.observe(0, 0x887a0005U) == jfg::RendererLogDecision::record);
  check(resultHistory.observe(0, 0) == jfg::RendererLogDecision::record);
  for (unsigned i=3; i<jfg::RendererResultHistory::maximum_changes; ++i)
    check(resultHistory.observe(0, i) == jfg::RendererLogDecision::record);
  check(resultHistory.observe(0, 0xffffffffU) == jfg::RendererLogDecision::limit);
  check(resultHistory.observe(0, 0) == jfg::RendererLogDecision::unchanged);
  check(resultHistory.observe(3, 0xfffffc14U) == jfg::RendererLogDecision::record);
  check(resultHistory.observe(6, 0) == jfg::RendererLogDecision::unchanged);
  check(jfg::load_shadow_quality({})==jfg::ShadowQuality::original);
  check(jfg::parse_shadow_quality("version=1\nshadow_quality=enhanced\n")==jfg::ShadowQuality::enhanced);
  check(jfg::parse_shadow_quality(jfg::serialize_shadow_quality(jfg::ShadowQuality::enhanced))==jfg::ShadowQuality::enhanced);
  check(!jfg::parse_shadow_quality("version=1\nshadow_quality=enhanced\nshadow_quality=original\n"));
  check(!jfg::parse_shadow_quality("version=2\nshadow_quality=enhanced\n"));
  check(jfg::load_actor_lod({})==jfg::ActorLod::original);
  for(auto value:{jfg::ActorLod::original,jfg::ActorLod::high}) {
    check(jfg::parse_actor_lod(jfg::serialize_actor_lod(value))==value);
    jfg::configure_actor_lod(value);check(jfg::actor_lod_preference().load()==value);
  }
  for(const auto* bad:{"","version=2\nactor_lod=high\n","version=1\nactor_lod=2\n",
                       "version=1\nactor_lod=high\nactor_lod=original\n"})
    check(!jfg::parse_actor_lod(bad));
  jfg::configure_actor_lod(jfg::ActorLod::original);
  const std::string base="version=1\nmode=original\nfps=60\nvsync=1\n";
  check(jfg::parse_video_settings(base)->weapon_shortcuts);
  auto shortcuts=jfg::VideoSettings{};shortcuts.weapon_shortcuts=false;
  check(!jfg::parse_video_settings(jfg::serialize_video_settings(shortcuts))->weapon_shortcuts);
  check(!jfg::parse_video_settings(base+"weapon_shortcuts=2\n"));
  check(!jfg::parse_video_settings(base+"weapon_shortcuts=0\nweapon_shortcuts=1\n"));
  check(jfg::weapon_shortcut_opacity(46)==255 && jfg::weapon_shortcut_opacity(-30)==0);
  check(jfg::weapon_shortcut_opacity(37)>jfg::weapon_shortcut_opacity(30));
  const auto& pad=jfg::controller_dpad_texture();
  check(!pad[0] && pad[20*40+20] && pad[20*40+20]!=pad[20*40+25]);
  // Include transparent texels on all sides. The same opaque edge gap must
  // survive changing the width and height of the assigned weapon.
  for (auto ink : {jfg::WeaponIconBounds{1, 1, 30, 21}, jfg::WeaponIconBounds{8, 6, 20, 17}}) {
    jfg::WeaponHudIcon sprite{32, 22, {}, ink};
    const float edge = jfg::weapon_pad_ink_radius + jfg::weapon_slot_gap;
    const auto up = jfg::weapon_slot_rect(sprite, 0), right = jfg::weapon_slot_rect(sprite, 1);
    const auto down = jfg::weapon_slot_rect(sprite, 2), left = jfg::weapon_slot_rect(sprite, 3);
    const float scale = up.width / sprite.width;
    check(std::abs(up.y + ink.bottom * scale + edge) < 0.001f);
    check(std::abs(right.x + ink.left * scale - edge) < 0.001f);
    check(std::abs(down.y + ink.top * scale - edge) < 0.001f);
    check(std::abs(left.x + ink.right * scale + edge) < 0.001f);
    check(std::abs(up.x + (ink.left + ink.right) * scale / 2.0f) < 0.001f);
    check(std::abs(right.y + (ink.top + ink.bottom) * scale / 2.0f) < 0.001f);
    check(jfg::weapon_pad_y + up.y + ink.top * scale >= 83.0f);
  }
  check(jfg::weapon_slot_gap == 2.5f);
  auto art = std::make_shared<jfg::WeaponHudArt>();
  (*art)[0] = {32, 22, {}, {0, 0, 29, 22}};
  for (float aspect : {1.0f, 0.75f}) {
    jfg::WeaponShortcutHud hud{art, {0, 0, 0, 0}, 255, aspect};
    const auto rect = jfg::weapon_slot_rect((*art)[0], 3);
    check(std::abs(jfg::weapon_pad_center_x(hud) + rect.x * aspect - jfg::weapon_panel_left) < 0.001f);
  }
  for (unsigned rate : {50U, 60U}) {
    jfg::WeaponShortcutIdle idle;
    std::array<std::uint8_t,4> slots{2, 9, 0, 0};
    auto alpha = [&](unsigned vi) { return idle.opacity(vi, rate, 1, slots); };
    check(alpha(0) == 255 && alpha(2 * rate) == 255);
    check(alpha(2 * rate + rate / 6) < 200 && alpha(2 * rate + rate / 6) > 170);
    idle.sample_input(3 * rate, 0xA010, true); // fire, aim and an action
    check(alpha(3 * rate) == 102);
    idle.sample_input(4 * rate, 0x0100, true); // tap even if already selected
    check(alpha(4 * rate) == 255);
    idle.sample_input(7 * rate, 0x0100, true); // still held
    check(alpha(7 * rate) == 102);
    idle.sample_input(8 * rate, 0, true);
    idle.sample_input(8 * rate + 1, 0x0100, true);
    check(alpha(8 * rate + 1) == 255);
    slots[2] = 2;
    check(alpha(12 * rate) == 255 && alpha(15 * rate) == 102);
    idle.sample_input(16 * rate, 0, false); // leave gameplay
    check(alpha(16 * rate + 1) == 255);
  }
  for (auto mode : {jfg::FrameRateMode::original, jfg::FrameRateMode::custom,
                    jfg::FrameRateMode::unlimited}) {
    for (bool vsync : {false, true}) {
      const jfg::VideoSettings settings{mode, 360, vsync};
      auto loaded =
          jfg::parse_video_settings(jfg::serialize_video_settings(settings));
      check(loaded && loaded->mode == mode && loaded->fps == 360 &&
            loaded->vsync == vsync);
    }
  }
  check(!jfg::parse_video_settings(
      "version=2\nmode=unlimited\nfps=360\nvsync=0\n"));
  check(!jfg::parse_video_settings(
      "version=1\nmode=custom\nfps=360\nvsync=1\nvsync=0\n"));
  check(!jfg::parse_video_settings("version=1\nmode=custom\nfps=0\nvsync=1\n"));
  check(!jfg::parse_video_settings(
      "version=1\nmode=custom\nfps=1001\nvsync=1\n"));
  check(!jfg::parse_video_settings("mode=custom\nfps=360\nvsync=1\n"));
  check(!jfg::parse_video_fps({}));
  check(!jfg::parse_video_fps("360junk"));
  check(!jfg::parse_video_fps("-60"));
  check(!jfg::parse_video_fps("999999999999999999999999"));
  check(jfg::parse_video_fps("60") == 60U);
  check(jfg::parse_video_fps("1000") == 1000U);
  auto original = jfg::load_video_settings({});
  check(original && original->mode == jfg::FrameRateMode::original &&
        original->vsync);
  check(original && original->blur == jfg::BlurMode::reduced);
  const std::string legacy = "version=1\nmode=custom\nfps=120\nvsync=1\n";
  auto migrated = jfg::parse_video_settings(legacy);
  check(migrated && migrated->graphics_api == jfg::GraphicsApi::automatic);
  for (auto api : {jfg::GraphicsApi::automatic, jfg::GraphicsApi::d3d12, jfg::GraphicsApi::vulkan}) {
    jfg::VideoSettings choice{}; choice.graphics_api = api;
    const auto roundtrip = jfg::parse_video_settings(jfg::serialize_video_settings(choice));
    check(roundtrip && roundtrip->graphics_api == api);
    check(jfg::parse_video_settings(legacy + "graphics_api=" + std::string(jfg::graphics_api_name(api)) + "\r\n")->graphics_api == api);
  }
  for (const char* bad : {"", "D3D12", "metal", "3", "vulkan ", "../vulkan"})
    check(!jfg::parse_video_settings(legacy + "graphics_api=" + bad + "\n"));
  check(!jfg::parse_video_settings(legacy + "graphics_api=auto\ngraphics_api=vulkan\n"));
  auto invalidApi = jfg::VideoSettings{}; invalidApi.graphics_api = static_cast<jfg::GraphicsApi>(3);
  check(!jfg::valid_video_settings(invalidApi));
  check(migrated && migrated->blur == jfg::BlurMode::reduced);
  for (auto blur : {jfg::BlurMode::off, jfg::BlurMode::reduced, jfg::BlurMode::original}) {
    jfg::VideoSettings choice{jfg::FrameRateMode::custom, 120, true, blur};
    auto restored = jfg::parse_video_settings(jfg::serialize_video_settings(choice));
    check(restored && restored->blur == blur && restored->fps == 120);
    jfg::configure_native_blur(blur);
    check(jfg::native_blur_render_mode() == (blur == jfg::BlurMode::off ? 5U : 4U));
    check(jfg::configured_blur_color(0xffffff80U) == jfg::blur_color_word(blur, 0xffffff80U));
  }
  check(!jfg::parse_video_settings(legacy + "blur=unknown\n"));
  check(!jfg::parse_video_settings(legacy + "blur=off\nblur=original\n"));
  check(!jfg::valid_video_settings({jfg::FrameRateMode::custom, 120, true, static_cast<jfg::BlurMode>(3)}));
  for (unsigned alpha = 0; alpha < 256; ++alpha) {
    const auto byte = static_cast<std::uint8_t>(alpha);
    check(jfg::blur_source_alpha(jfg::BlurMode::off, byte) == 255);
    check(jfg::blur_source_alpha(jfg::BlurMode::original, byte) == alpha);
    const auto reduced = jfg::blur_source_alpha(jfg::BlurMode::reduced, byte);
    check(reduced >= alpha && reduced >= 191);
    check((jfg::blur_color_word(jfg::BlurMode::reduced, 0x12345600U | alpha) & 0xffffff00U) == 0x12345600U);
    if (alpha) check(reduced >= jfg::blur_source_alpha(jfg::BlurMode::reduced, static_cast<std::uint8_t>(alpha-1)));
  }
  check(jfg::blur_source_alpha(jfg::BlurMode::reduced, 128) == 223);
  check(jfg::blur_source_alpha(jfg::BlurMode::reduced, 255) == 255);
  check(migrated && migrated->fog_percent==100);
  for(unsigned percent:{0U,25U,50U,75U,100U}) {
    jfg::VideoSettings choice{};choice.fog_percent=percent;
    const auto restored=jfg::parse_video_settings(jfg::serialize_video_settings(choice));
    check(restored&&restored->fog_percent==percent);
    jfg::configure_fog_strength(percent);
    check(jfg::fog_strength_preference().load()==percent);
    check(jfg::fog_coefficients(0x03e8fc18U,percent)==
      ((std::uint32_t(10*percent)<<16)|std::uint16_t(-int(10*percent))));
  }
  check(jfg::fog_coefficients(0x81234567U,100)==0x81234567U);
  check(jfg::parse_video_settings(legacy+"remove_fog=1\n")->fog_percent==0);
  check(jfg::parse_video_settings(legacy+"remove_fog=0\n")->fog_percent==100);
  for(const auto* bad:{"fog_percent=101\n","fog_percent=-1\n","fog_percent=50x\n","remove_fog=1\nfog_percent=50\n"})
    check(!jfg::parse_video_settings(legacy+bad));
  jfg::configure_fog_strength(100);
  jfg::configure_native_blur(jfg::BlurMode::reduced);
  jfg::configure_presentation_policy(true, false);
  check(jfg::presentation_target(360, 240) == 240);
  jfg::configure_presentation_policy(false, false);
  check(jfg::presentation_target(360, 240) == 360);
  jfg::configure_presentation_policy(true, true);
  check(jfg::presentation_target(60, 240) == 240);
  jfg::configure_presentation_policy(false, true);
  check(jfg::presentation_unlimited());
  check(jfg::presentation_target(60, 240) == jfg::kUnlimitedPresentation);
  jfg::configure_presentation_policy(true, false);
  // Boss capture: one 3D submission and one blur submission per two VI.
  // Starting at tick zero is valid, and duplicate passes must not reset age.
  jfg::FrameDiagnosticState diagnostics;
  diagnostics.scene(0);
  const auto first_time = diagnostics.scene_time.load();
  diagnostics.scene(0);
  check(diagnostics.scenes.load() == 1 && diagnostics.scene_time.load() == first_time);
  for (std::uint64_t tick = 2; tick <= 60; tick += 2) {
    diagnostics.scene(tick);
    diagnostics.scene(tick);
  }
  check(diagnostics.scenes.load() == 31 && diagnostics.vi.load() == 60);
  std::cout << "Video settings checks: " << failures << " failures\n";
  return failures ? 1 : 0;
}
