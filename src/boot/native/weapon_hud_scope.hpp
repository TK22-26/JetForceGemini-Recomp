#pragma once
#include "runtime_services.hpp"
#include "weapon_hud_art.hpp"

namespace jfg::boot::native::detail {
inline constexpr auto weapon_hud_update=game_overlay_token("overlay.hud.weaponBannerUpdate");
inline constexpr auto weapon_select=game_code("game.controlSelectWeapon");
inline constexpr auto weapon_flags=game_member("layout.playerControl.weaponBannerFlags");
inline constexpr auto favorite_array=game_member("layout.saveGame.weaponShortcuts");

inline bool controller_shortcut_view(const State& state,unsigned port) {
    if(port>=4 || !jfg::show_controller_weapon_shortcuts.load(std::memory_order_relaxed))return false;
    if(state.input_replay_loaded)return state.pc_frames[port].input_device==1;
    return state.pc_devices[port]>=0 && state.controller_ports.samples[port].connected;
}
inline bool native_favorite_caller(std::uint32_t caller) {
    // Each original character handler enters selection from a distinct call
    // when recalling a favorite. Cycling and keyboard requests use other sites.
    constexpr std::array modules{OriginalModule::vela_control,OriginalModule::juno_control,OriginalModule::lupus_control};
    constexpr std::array sections{game_module(modules[0]),game_module(modules[1]),game_module(modules[2])};
    constexpr std::array returns{game_overlay_site("weaponShortcut.vela.return",modules[0]),
        game_overlay_site("weaponShortcut.juno.return",modules[1]),game_overlay_site("weaponShortcut.lupus.return",modules[2])};
    for(unsigned i=0;i<sections.size();++i)
        if(caller==static_cast<std::uint32_t>(section_addresses[sections[i]])+returns[i])return true;
    return false;
}

class WeaponShortcutScope {
    State& state_;
    recomp_context& context_;
    std::uint32_t control_=0;
    std::uint8_t pulse_=0;
    bool favorite_=false, show_=false;
public:
    WeaponShortcutScope(State& state,std::uint32_t target,recomp_context& cpu):state_(state),context_(cpu) {
        if(target==game_code("game.controlPlayer")) {
            state.favorite_control=0;
            return;
        }
        if(target!=weapon_hud_update && target!=weapon_select)return;
        NativeGameMemory ram({state.rdram,kRdramSize});
        if(target==weapon_select) {
            const auto control=static_cast<std::uint32_t>(cpu.r5);
            if(ram.valid(control,0x590) && controller_shortcut_view(state,jfg::mod::pc_input_port(ram,ram.u8(control))) &&
               native_favorite_caller(static_cast<std::uint32_t>(cpu.r31))) {
                control_=control;favorite_=true;
            }
            return;
        }
        // This routine runs only when the single-player ammo HUD is actually drawn.
        const auto actor=jfg::mod::pc_player_for_port(ram,0);
        if(!actor || game_view(ram).u8(game_data_ref("globals.pauseActive")))return;
        const auto control=ram.u32(actor+game_member("layout.actor.control"));
        if(!ram.valid(control,0x590))return;
        show_=controller_shortcut_view(state,0);
        if(!show_) {
            if(state.gameplay_trace)control_=control;
            return;
        }
        if(!state.weapon_hud_art_checked) {
            state.weapon_hud_art_checked=true;
            try {
                state.weapon_hud_art=load_weapon_hud_art(jfg::game::RomAssetView({state.rom,state.rom_size},
                    kRomAssetDirectory,jfg::game::linked::descriptor.revision));
            } catch(const std::runtime_error&) { /* Incomplete art leaves the stock selector active. */ }
        }
        if(!state.weapon_hud_art)return;
        control_=control;
        if(state.favorite_control==control && state.vi_retraces-state.favorite_vi<=8) {
            pulse_=ram.u8(control+weapon_flags)&0x30U;
            if(pulse_)ram.put8(control+weapon_flags,ram.u8(control+weapon_flags)&~pulse_);
        }
    }
    ~WeaponShortcutScope() {
        if(!control_)return;
        if(favorite_) {
            if(context_.r2) {state_.favorite_control=control_;state_.favorite_vi=state_.vi_retraces;}
            return;
        }
        NativeGameMemory ram({state_.rdram,kRdramSize});
        if(pulse_)ram.put8(control_+weapon_flags,ram.u8(control_+weapon_flags)|pulse_);
        const auto position_bits=game_view(ram).u32(game_data_ref("hud.weaponBannerPosition"));
        if(!show_) {
            state_.gameplay_trace.event("weapon-selector-stock",{state_.vi_retraces,
                jfg::mod::pc_player_weapon(ram,control_),position_bits,state_.pc_frames[0].input_device});
            return;
        }
        const auto game=game_view(ram).u32(game_data_ref("globals.selectedPlayer"));
        const auto inv=jfg::mod::pc_player_inventory(ram,control_);
        if(!ram.valid(game,favorite_array+4U) || !inv)return;
        const auto owned=ram.u16(inv+game_member("layout.saveCharacter.weapons"));
        auto& hud=state_.cutscene_prompt.weapon_shortcuts;
        const auto position=std::bit_cast<float>(position_bits);
        hud.art=state_.weapon_hud_art;
        const auto canvas=jfg::game_display_canvas(game_view(ram).u32(game_data_ref("globals.frontendDisplayFlags")));
        // The N64 widescreen mode stretches a native HUD texel horizontally.
        hud.horizontal_scale=static_cast<float>(canvas.height)/240.0f;
        for(unsigned slot=0;slot<4;++slot) {
            const auto id=ram.u8(game+favorite_array+slot);
            hud.slots[slot]=id<15 && (owned&(1U<<id))?id:255;
        }
        const auto idle = state_.weapon_shortcut_idle.opacity(state_.vi_retraces,
            initial_tv_mode() == 0U ? 50U : 60U, control_, hud.slots);
        hud.opacity = static_cast<std::uint8_t>((jfg::weapon_shortcut_opacity(position) * idle + 127) / 255);
        state_.gameplay_trace.event("weapon-shortcut-hud",{state_.vi_retraces,hud.opacity,pulse_,
            ram.u8(inv+game_member("layout.saveCharacter.selectedWeapon")),owned,
            hud.slots[0],hud.slots[1],hud.slots[2],hud.slots[3],std::bit_cast<std::uint32_t>(position)});
    }
};
}
