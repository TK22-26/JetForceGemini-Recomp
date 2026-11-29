#pragma once
#include "jfg/game/rom_assets.hpp"
#include "jfg/renderer/weapon_shortcut_hud.hpp"
#include <span>

// RT64 supplies stb_image's bounded raw-DEFLATE decoder.
extern "C" int stbi_zlib_decode_noheader_buffer(char*,int,const char*,int);

namespace jfg::boot::native::detail {
inline std::shared_ptr<const WeaponHudArt> load_weapon_hud_art(const game::RomAssetView& assets) {
    using Bytes=std::span<const std::uint8_t>;
    const auto half=[](Bytes b,unsigned i) {return (unsigned(b[i])<<8)|b[i+1];};
    const auto word=[&](Bytes b,unsigned i) {return (half(b,i)<<16)|half(b,i+2);};
    const auto entry=[&](unsigned table,unsigned data,unsigned id)->Bytes {
        auto indices=assets.section(table),blob=assets.section(data);
        if(4U*id+8U>indices.size())return {};
        const auto a=word(indices,4U*id),z=word(indices,4U*id+4U);
        if(z<a || z>blob.size() || z-a>65536U)return {};
        return blob.subspan(a,z-a);
    };
    const auto items=assets.section(26);
    if(items.size()<50)return {};
    auto art=std::make_shared<WeaponHudArt>();
    for(unsigned i=0;i<art->size();++i) {
        const auto item=half(items,(10U+i)*2U);
        if((item&0xC000U)!=0x8000U)return {};
        auto sprite=entry(22,21,item&0x3FFFU);
        if(sprite.size()<4 || !half(sprite,2))return {};
        const auto id=half(sprite,0);
        auto texture=entry((id&0x8000U)?1:3,(id&0x8000U)?0:2,id&0x7FFFU);
        if(texture.size()<32)return {};
        std::array<std::uint8_t,8192> expanded{};
        if(texture[25]) {
            if(texture.size()<38)return {};
            const auto length=unsigned(texture[32])|(unsigned(texture[33])<<8)|
                (unsigned(texture[34])<<16)|(unsigned(texture[35])<<24);
            if(length<32 || length>expanded.size())return {};
            if(stbi_zlib_decode_noheader_buffer(reinterpret_cast<char*>(expanded.data()),int(length),
                reinterpret_cast<const char*>(texture.data()+37),int(texture.size()-37))!=int(length))return {};
            texture=Bytes(expanded).first(length);
        }
        auto& icon=(*art)[i];icon.width=texture[0];icon.height=texture[1];
        const auto format=texture[2]&15U;
        const unsigned bytes=format==0?4U:2U,stride=icon.width*bytes;
        if(format>1 || !icon.width || !icon.height || icon.width%4 || icon.width*icon.height>2048 ||
           32U+stride*icon.height>texture.size())return {};
        icon.pixels.resize(icon.width*icon.height);
        icon.ink = {icon.width, icon.height, 0, 0};
        for(unsigned y=0;y<icon.height;++y)for(unsigned x=0;x<icon.width;++x) {
            const auto at=32U+((y*stride+x*bytes)^((y&1)?2U*bytes:0U));
            const auto pixel=format==1?half(texture,at):
                ((texture[at]>>3)<<11)|((texture[at+1]>>3)<<6)|((texture[at+2]>>3)<<1)|(texture[at+3]>=128);
            icon.pixels[y*icon.width+x]=static_cast<std::uint16_t>(pixel);
            if (pixel & 1U) {
                icon.ink.left = std::min(icon.ink.left, x);
                icon.ink.top = std::min(icon.ink.top, y);
                icon.ink.right = std::max(icon.ink.right, x + 1);
                icon.ink.bottom = std::max(icon.ink.bottom, y + 1);
            }
        }
        if (!icon.ink.right) return {};
    }
    return art;
}
}
