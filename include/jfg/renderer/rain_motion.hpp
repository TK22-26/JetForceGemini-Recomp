#pragma once
#include "rain_presentation.hpp"
#include "rain_line_raster.hpp"
namespace jfg::rain {
struct OverlayPixel {
    std::uint32_t before_after = 0, clear = 0, premultiplied = 0;
};
class RainMotion {
    std::vector<OverlayPixel> overlay_;
    std::vector<unsigned> touched_;
    // Continuously falling particles share the frame's native translation.
    // A wrapped/recycled slot can have the same index but a different motion.
    std::array<float,3> displacement_{};
    RainInterval frames_;
    std::vector<const ProjectedDrop*> matches_;
    static unsigned blend_channels(unsigned previous,unsigned source,unsigned opacity) {
        return (source*opacity + previous*(255U-opacity) + 127U)/255U;
    }
    void append(unsigned offset,unsigned color) {
        auto& pixel=overlay_[offset];
        if (!pixel.before_after && !pixel.premultiplied) touched_.push_back(offset);
        const unsigned blend_shift=color&31U;
        const unsigned opacity=blend_shift ? (255U+(1U<<(blend_shift-1U)))>>blend_shift : 255U;
        unsigned result=blend_channels(pixel.premultiplied&255U,255U,opacity);
        for (unsigned shift : {8U,16U,24U}) {
            const unsigned rgb5 = ((color>>shift)&255U)>>3U;
            result |= blend_channels((pixel.premultiplied>>shift)&255U,(rgb5*255U+15U)/31U,opacity)<<shift;
        }
        pixel.premultiplied=result;
    }
    void match(const RainInterval& frames) {
        frames_=frames;
        matches_.assign(frames.current->drops.size(),nullptr);
        std::array<std::vector<float>,3> translations;
        const auto& prev=frames.previous->drops;
        auto first=prev.begin();
        for (std::size_t i=0;i<matches_.size();++i) {
            const auto& drop=frames.current->drops[i];
            while (first!=prev.end() && first->slot<drop.slot) ++first;
            if (first==prev.end() || first->slot!=drop.slot) continue;
            matches_[i]=&*first;
            for (unsigned k=0;k<3;++k)
                translations[k].push_back(drop.world[k]-first->world[k]);
        }
        for (unsigned k=0;k<3;++k) {
            auto& list=translations[k];
            if (list.empty()) {displacement_[k]=0; continue;}
            auto mid=list.begin()+list.size()/2;
            std::nth_element(list.begin(),mid,list.end());
            displacement_[k]=*mid;
        }
    }
public:
    const std::vector<OverlayPixel>* sample(const RainInterval& frames,float alpha,unsigned& moving,
                                            const std::vector<RainPixel>* reticle=nullptr) {
        moving=0;
        const bool rain=frames.previous && frames.current && !frames.current->edits.empty() &&
            !frames.current->drops.empty();
        if ((!rain && !reticle) || !(alpha>=0.0f && (alpha<1.0f || (alpha==1.0f && reticle && !rain)))) return {};
        if (overlay_.empty()) overlay_.resize(screen_pixels);
        if (rain && (frames_.current!=frames.current || frames_.previous!=frames.previous)) match(frames);
        for (unsigned i:touched_) overlay_[i]={};
        touched_.clear();
        if (rain) for (const auto& e:frames.current->edits) {
            touched_.push_back(e.offset);
            overlay_[e.offset]={std::uint32_t(e.before)|(std::uint32_t(e.after)<<16),unsigned(e.clear),0};
        }
        if (rain) for (std::size_t i=0;i<frames.current->drops.size();++i) {
            const auto& d=frames.current->drops[i];
            spatial::LineArguments stroke{0,screen_width,screen_height,d.x0,d.y0,d.x1,d.y1,d.color};
            const auto* last=matches_[i];
            if (last) {
                bool continuous=true;
                for (unsigned k=0;k<3;++k) {
                    const auto error=(d.world[k]-last->world[k])-displacement_[k];
                    if (!std::isfinite(error) || std::abs(error)>1.0f) continuous=false;
                }
                if (continuous) {
                    const auto interpolate=[alpha](int a,int b) {return int(std::lround(float(a)+static_cast<float>(b-a)*alpha));};
                    stroke.x0=interpolate(last->x0,d.x0);stroke.y0=interpolate(last->y0,d.y0);
                    stroke.x1=interpolate(last->x1,d.x1);stroke.y1=interpolate(last->y1,d.y1);
                    ++moving;
                }
            }
            spatial::visit_line_pixels(stroke,[&](int x,int y) {append(unsigned(y)*screen_width+unsigned(x),d.color);});
        }
        if (rain && !moving) {
            for (unsigned i:touched_) overlay_[i]={};
            touched_.clear();
        }
        if (reticle) for (const auto& e:*reticle) {
            auto& p=overlay_[e.offset];
            if (!p.before_after) {
                if (!p.premultiplied) touched_.push_back(e.offset);
                p.before_after=unsigned(e.before)|(unsigned(e.after)<<16);
                p.clear=e.clear;
            } else if ((p.before_after>>16)==e.before) {
                p.before_after=(p.before_after&65535U)|(unsigned(e.after)<<16);
            } else if ((p.before_after&65535U)==e.after) {
                p.before_after=(p.before_after&0xffff0000U)|e.before;
                p.clear=e.clear;
            } else return nullptr;
        }
        return moving || reticle ? &overlay_ : nullptr;
    }
};
} // namespace jfg::rain
