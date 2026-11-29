#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

namespace jfg {
struct WeaponIconBounds {
    unsigned left{}, top{}, right{}, bottom{}; // Opaque texels, exclusive right/bottom.
};

struct WeaponHudIcon {
    unsigned width{}, height{};
    std::vector<std::uint16_t> pixels;
    WeaponIconBounds ink;
};
using WeaponHudArt = std::array<WeaponHudIcon,15>;
struct WeaponShortcutHud {
    std::shared_ptr<const WeaponHudArt> art;
    std::array<std::uint8_t,4> slots{255,255,255,255}; // Up, right, down, left.
    std::uint8_t opacity{};
    float horizontal_scale=1.0f;
};

// The straight left border of the original ammo panel in native HUD coordinates.
inline constexpr float weapon_panel_left = 20.0f;
inline constexpr float weapon_pad_size = 21.0f;
inline constexpr float weapon_pad_ink_radius = weapon_pad_size * 19.0f / 40.0f;
inline constexpr float weapon_slot_gap = 2.5f;
inline constexpr float weapon_icon_max_height = 11.0f;
inline constexpr float weapon_pad_y = 76.0f + 7.0f + weapon_icon_max_height +
                                      weapon_slot_gap + weapon_pad_ink_radius;

struct WeaponHudRect {
    float x, y, width, height;
};

// Anchor the inward-facing opaque edge to its arm. ROM textures have alignment
// padding, so aligning the full texture would leave some weapons off-center.
inline float weapon_icon_scale(const WeaponIconBounds& ink) {
    return std::min({0.5f, 18.0f / static_cast<float>(ink.right - ink.left),
                     weapon_icon_max_height / static_cast<float>(ink.bottom - ink.top)});
}

inline float weapon_pad_center_x(const WeaponShortcutHud& hud) {
    float left_slot_width = 18.0f; // Reserve the slot when its assignment is unavailable.
    const auto left = hud.slots[3];
    if (hud.art && left < hud.art->size()) {
        const auto& ink = (*hud.art)[left].ink;
        if (ink.right > ink.left && ink.bottom > ink.top)
            left_slot_width = static_cast<float>(ink.right - ink.left) * weapon_icon_scale(ink);
    }
    return weapon_panel_left + (left_slot_width + weapon_slot_gap + weapon_pad_ink_radius) * hud.horizontal_scale;
}

inline WeaponHudRect weapon_slot_rect(const WeaponHudIcon& icon, unsigned slot) {
    const auto& ink = icon.ink;
    const float width = static_cast<float>(ink.right - ink.left);
    const float height = static_cast<float>(ink.bottom - ink.top);
    const float scale = weapon_icon_scale(ink);
    const float inner_edge = weapon_pad_ink_radius + weapon_slot_gap;
    float x = -width * scale / 2.0f;
    float y = -height * scale / 2.0f;
    switch (slot) {
        case 0: y = -inner_edge - height * scale; break; // Up
        case 1: x = inner_edge; break;                   // Right
        case 2: y = inner_edge; break;                   // Down
        case 3: x = -inner_edge - width * scale; break;  // Left
    }
    return {x - static_cast<float>(ink.left) * scale, y - static_cast<float>(ink.top) * scale, static_cast<float>(icon.width) * scale, static_cast<float>(icon.height) * scale};
}

inline const std::array<std::uint16_t,40*40>& controller_dpad_texture() {
    static const auto texture=[] {
        std::array<std::uint16_t,40*40> texels{};
        const auto cross=[](float x,float y) {
            return std::max(std::abs(x),std::abs(y))<=19.0f &&
                   std::min(std::abs(x),std::abs(y))<=7.0f;
        };
        for (unsigned row = 0; row < 40U; ++row) for (unsigned col = 0; col < 40U; ++col) {
            const float x=static_cast<float>(col)-19.5f,y=static_cast<float>(row)-19.5f;
            if(!cross(x,y))continue;
            int shade=81-static_cast<int>((x+y)*0.17f);
            if(!cross(x+2,y) || !cross(x,y+2))shade=44;
            if(!cross(x-2,y) || !cross(x,y-2))shade=109;
            if(!cross(x+1,y) || !cross(x,y+1))shade=35;
            const float radius=std::hypot(x,y);
            if(radius<=4.3f) {
                // Concave center catches the light on its lower-right lip.
                shade=radius>3.2f ? (x+y>0?98:49) : 67+static_cast<int>((x+y)*1.4f);
            }
            const float along=std::max(std::abs(x),std::abs(y));
            const float across=std::min(std::abs(x),std::abs(y));
            // Base 9.6 texels, altitude sqrt(3)/2 times the base.
            const float edge=(16.8f-along)*0.57735027f-across;
            if(along>=16.8f-8.313844f && edge>=0)
                shade=along<9.6f?54 : edge<1.0f?99:68;
            const auto level=static_cast<unsigned>(shade)>>3;
            texels[row*40+col]=static_cast<std::uint16_t>((level<<11)|(level<<6)|(level<<1)|1);
        }
        return texels;
    }();
    return texture;
}
class WeaponShortcutIdle {
    std::uint64_t wake_vi_{};
    std::uint16_t held_{};
    std::array<std::uint8_t,4> slots_{};
    std::uint32_t actor_{};
    bool shown_{};

public:
    void sample_input(std::uint64_t vi, std::uint16_t buttons, bool in_gameplay) {
        const auto directions = static_cast<std::uint16_t>(buttons & 0x0F00U);
        if (!in_gameplay) shown_ = false;
        else if (directions & ~held_) wake_vi_ = vi;
        held_ = directions;
    }

    std::uint8_t opacity(std::uint64_t vi, unsigned vi_rate, std::uint32_t actor,
                         const std::array<std::uint8_t,4>& slots) {
        if (!shown_ || slots != slots_ || actor != actor_) {
            wake_vi_ = vi;
            shown_ = true;
            slots_ = slots;
            actor_ = actor;
        }
        const auto elapsed = vi - wake_vi_;
        const unsigned hold = 2 * vi_rate;
        if (elapsed <= hold) return 255;
        const float fade = std::min(1.0f, static_cast<float>(elapsed - hold) * 3.0f / static_cast<float>(vi_rate));
        return static_cast<std::uint8_t>(std::lround(255.0f - 153.0f * fade));
    }
};

inline std::uint8_t weapon_shortcut_opacity(float banner) {
    if(!std::isfinite(banner) || banner < -30.01f || banner > 46.01f)return 0;
    return static_cast<std::uint8_t>(std::lround(255.0f*std::clamp((banner-25.0f)/21.0f,0.0f,1.0f)));
}
}
