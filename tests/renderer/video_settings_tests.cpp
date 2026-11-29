#include "jfg/renderer/frame_diagnostics_state.hpp"
#include "jfg/renderer/presentation_policy.hpp"
#include "jfg/renderer/live_video.hpp"
#include "jfg/renderer/weapon_shortcut_hud.hpp"
#include "jfg/renderer/renderer_diagnostics.hpp"
#include <iostream>
#include "jfg/renderer/actor_lod_settings.hpp"
#include "jfg/renderer/shadow_settings.hpp"
#include "jfg/runtime/original_bug_fixes.hpp"
#include <chrono>
#include "jfg/renderer/native_blur_mode.hpp"
#include "jfg/renderer/fog_settings.hpp"
int main() {
  unsigned failures = 0;
  auto check = [&](bool ok) {
    if (!ok)
      ++failures;
  };
  for (const unsigned sequence : {0U, 1U, 32767U, 32768U}) {
    for (unsigned choice = 0; choice < 3; ++choice) {
      for (const unsigned fps : {60U, 144U, 1000U}) {
        jfg::VideoSettings setting;
        setting.mode = jfg::FrameRateMode(choice);
        setting.blur = jfg::BlurMode(2U - choice);
        setting.graphics_api = jfg::GraphicsApi(choice);
        setting.fps = fps;
        setting.vsync = choice != 1U;
        const auto request = jfg::live_video::pack(setting, sequence);
        const auto decoded = jfg::live_video::unpack(request);
        check((request >> 17) == (sequence & 32767U) && decoded &&
              decoded->mode == setting.mode && decoded->fps == fps && decoded->vsync == setting.vsync &&
              decoded->graphics_api == setting.graphics_api && decoded->blur == setting.blur);
      }
    }
  }
  for (const auto invalid : {0U, 59U, 1001U, 60U | (3U << 10), 60U | (3U << 13), 60U | (3U << 15)})
    check(!jfg::live_video::unpack(invalid));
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
  {
    const auto sandbox = std::filesystem::temp_directory_path() /
        ("jfg-original-fixes-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::filesystem::create_directory(sandbox);
    const auto file = sandbox / jfg::original_bug_fixes_file;
    check(jfg::load_original_bug_fixes(sandbox) == true);
    std::ofstream(file, std::ios::binary) << "version=1\r\n";
    check(jfg::load_original_bug_fixes(sandbox) == true);
    for (bool enabled : {false,true}) {
      std::ofstream(file, std::ios::binary) << jfg::serialize_original_bug_fixes(enabled);
      check(jfg::load_original_bug_fixes(sandbox) == enabled);
    }
    std::ofstream(file, std::ios::binary) << "version=1\nfix_native_bugs=0\nfix_native_bugs=1\n";
    check(!jfg::load_original_bug_fixes(sandbox).has_value());
    std::filesystem::remove(file);
    std::filesystem::remove(sandbox);
  }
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
    const float scale = up.width / static_cast<float>(sprite.width);
    check(std::abs(up.y + static_cast<float>(ink.bottom) * scale + edge) < 0.001f);
    check(std::abs(right.x + static_cast<float>(ink.left) * scale - edge) < 0.001f);
    check(std::abs(down.y + static_cast<float>(ink.top) * scale - edge) < 0.001f);
    check(std::abs(left.x + static_cast<float>(ink.right) * scale + edge) < 0.001f);
    check(std::abs(up.x + static_cast<float>(ink.left + ink.right) * scale / 2.0f) < 0.001f);
    check(std::abs(right.y + static_cast<float>(ink.top + ink.bottom) * scale / 2.0f) < 0.001f);
    check(jfg::weapon_pad_y + up.y + static_cast<float>(ink.top) * scale >= 83.0f);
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
  using Action = jfg::QueuedPresentation;
  check(jfg::queued_presentation(false, false, 8U, false) == Action::skip_request);
  check(jfg::queued_presentation(false, false, 8U, true) == Action::display);
  check(jfg::queued_presentation(false, false, 6U, false, false) == Action::display);
  check(jfg::queued_presentation(false, false, 6U, false, true) == Action::skip_request);
  check(jfg::queued_presentation(false, false, 6U, true, true) == Action::display);
  check(jfg::queued_presentation(true, false, 6U, false, false) == Action::skip_sequence);
  {
    jfg::DeviceFieldQueue queue;
    // Millisecond clock with a 16 ms field. The long update followed by a
    // short update retains their difference plus the active scanout.
    queue.observe(10, 1000, {1, 16, 1000});
    queue.observe(11, 2000, {6, 96, 1000});
    queue.observe(12, 3000, {9, 144, 1000});
    const jfg::PresentationInterval measured{3, 60, 48, 1000};
    queue.displayed(12, 4000, 125, 5, measured);
    check(queue.input_deadline() == 28000);
    queue.displayed(11, 5000, 125, 7, measured);
    check(queue.input_deadline() == 28000);
    queue.displayed(12, 6000, 125, 1, measured);
    check(queue.input_deadline() == 6000);
    check(queue.expired_intermediates(11, 58000, 120, 4) == 0U);
    check(queue.expired_intermediates(11, 59334, 120, 4) == 1U);
    check(queue.expired_intermediates(10, 3001, 120, 4) == 4U);
    queue.observe(13, 60000, {15, 240, 1000});
    check(queue.input_deadline() == 0);
    check(queue.expired_intermediates(12, 68334, 120, 4) == 1U);
    queue.observe(0, 70000);
    queue.observe(25, 80000, {18, 288, 1000});
    check(queue.expired_intermediates(12, 100000, 120, 4) == 0U);
  }
  {
    jfg::DeviceFieldQueue queue;
    const jfg::PresentationInterval four_fields{4, 60, 64, 1000};
    queue.observe(1, 1000, {1, 16, 1000});
    queue.sampled(2000);
    queue.sampled(9000);
    queue.observe(2, 13000, {5, 80, 1000});
    queue.displayed(2, 16000, 125, 5, four_fields);
    check(queue.input_deadline() == 45000); // 40 ms ready minus 11 ms to produce the screen.
    queue.sampled(18000);
    queue.observe(3, 20000, {9, 144, 1000});
    queue.displayed(3, 21000, 125, 5, four_fields);
    check(queue.input_deadline() == 50000); // Recent longer work still owns the reserve.
    queue.observe(0, 30000);
    queue.observe(21, 31000, {1, 16, 1000});
    queue.sampled(32000);
    queue.observe(22, 33000, {5, 80, 1000});
    queue.displayed(22, 34000, 125, 5, four_fields);
    check(queue.input_deadline() == 66000); // A fresh run leaves at least one output slot.
    queue.observe(24, 40000, {9, 144, 1000});
    queue.displayed(24, 41000, 125, 5, four_fields);
    check(queue.input_deadline() == 65000); // A discontinuity restores the original field reserve.
  }
  {
    // A production spike older than one second no longer owns the reserve.
    jfg::DeviceFieldQueue queue;
    const jfg::PresentationInterval four_fields{4, 60, 64, 1000};
    queue.observe(1, 1000, {1, 16, 1000});
    queue.sampled(2000);
    queue.observe(2, 13000, {5, 80, 1000}); // 11 ms of work ending at Count 80.
    queue.sampled(18000);
    queue.observe(3, 20000, {9, 1200, 1000}); // 2 ms of work; the spike is 1.12 s old.
    queue.displayed(3, 21000, 125, 5, four_fields);
    check(queue.input_deadline() == 53000); // 40 ms ready minus one 8 ms output slot.
  }
  jfg::DeviceFieldQueue fields;
  fields.observe(41U, 1000U);
  check(fields.expired_intermediates(41U, 100000U, 120U, 6U) == 0U);
  fields.observe(42U, 90000U);
  check(fields.expired_intermediates(41U, 98333U, 120U, 6U) == 0U);
  check(fields.expired_intermediates(41U, 98334U, 120U, 6U) == 1U);
  check(fields.expired_intermediates(41U, 110000U, 120U, 1U) == 1U);
  fields.observe(43U, 111000U);
  check(fields.expired_intermediates(41U, 111001U, 120U, 3U) == 3U);
  fields.observe(0U, 112000U);
  check(fields.expired_intermediates(42U, 120000U, 120U, 6U) == 0U);
  fields.observe(46U, 150000U);
  check(fields.expired_intermediates(43U, 250000U, 120U, 6U) == 0U);
  for (const bool edits : {false, true}) {
    check(jfg::queued_presentation(false, false, 1U, edits) == Action::skip_sequence);
    check(jfg::queued_presentation(true, false, 8U, edits) == Action::skip_sequence);
    check(jfg::queued_presentation(false, true, 8U, edits) == Action::skip_sequence);
    check(jfg::queued_presentation(false, false, jfg::kUnlimitedPresentation, edits) == Action::skip_sequence);
  }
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
