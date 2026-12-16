#pragma once
#include "crop.hpp"
#include <cmath>

namespace presentation {
constexpr std::uint8_t readyDim=125;
constexpr std::uint8_t dragDim=162;
constexpr std::uint8_t darkness(bool dragging) { return dragging?dragDim:readyDim; }
constexpr unsigned motionMs=300;

// Closed-form, underdamped spring with zero initial velocity. The animation
// is time-based, so skipped frames never slow it down.
inline float springOffset(unsigned ms) {
    if(ms>=motionMs) return 0.f;
    constexpr float decay=16.f, frequency=19.f;
    const float t=ms/1000.f;
    return std::exp(-decay*t)*(std::cos(frequency*t)+decay/frequency*std::sin(frequency*t));
}

inline unsigned coverage(float distance) {
    return unsigned(255*std::clamp(0.5f-distance,0.f,1.f)+0.5f);
}
inline float distance(snip::Rect r,float x,float y,float radius) {
    radius=std::min(radius,0.5f*std::min(r.width(),r.height()));
    const float dx=std::max(r.left+radius-x,x-(r.right-radius));
    const float dy=std::max(r.top+radius-y,y-(r.bottom-radius));
    if(dx<=0 || dy<=0) return std::max(dx,dy)-radius;
    return std::sqrt(dx*dx+dy*dy)-radius;
}
// Premultiplied BGRA, as required by Win32 AlphaBlend.
inline std::uint32_t composite(std::uint32_t below,unsigned r,unsigned g,unsigned b,unsigned a) {
    if(a==0) return below;
    if(a==255) return 0xff000000u|(r<<16)|(g<<8)|b;
    const unsigned inverse=255-a;
    const auto channel=[&](unsigned shift,unsigned src) {
        return ((below>>shift&255u)*inverse+src*a+127u)/255u;
    };
    return channel(24,255)<<24 | channel(16,r)<<16 | channel(8,g)<<8 | channel(0,b);
}
struct Backdrop {
    const std::uint32_t* pixels=nullptr;
    int width=0, height=0;
    bool valid() const { return pixels && width>0 && height>0; }
    std::uint32_t get(int x,int y) const {
        return pixels[std::size_t(std::clamp(y,0,height-1))*width+std::clamp(x,0,width-1)];
    }
};
struct RGB { unsigned r,g,b; };

inline RGB refract(Backdrop source,int x,int y,snip::Rect body,float depth,int scale) {
    // At the perimeter, bend the sampled rays back toward the panel center.
    // A cross filter softens detail behind type, with no full-screen blur.
    int sx=x, sy=y;
    // The old math rounds to zero through the central area. There is no
    // reason to compute the bend or call lround when edge has reached zero.
    if(depth>-12.f*scale) {
        const float edge=std::clamp(1.f+depth/(12.f*scale),0.f,1.f);
        const float nx=2.f*(x+0.5f-body.left)/std::max(1,body.width())-1.f;
        const float ny=2.f*(y+0.5f-body.top)/std::max(1,body.height())-1.f;
        const auto bend=4.f*scale*edge*edge;
        sx-=int(std::lround(nx*bend)); sy-=int(std::lround(ny*bend));
    }
    const int tap=3*scale;
    std::uint32_t a,b,c,d,e;
    if(sx>=tap && sy>=tap && sx<source.width-tap && sy<source.height-tap) {
        const auto row=source.pixels+std::size_t(sy)*source.width;
        const auto pitch=std::size_t(source.width)*tap;
        a=row[sx]; b=row[sx-tap]; c=row[sx+tap];
        d=(row-pitch)[sx]; e=(row+pitch)[sx];
    } else {
        a=source.get(sx,sy); b=source.get(sx-tap,sy); c=source.get(sx+tap,sy);
        d=source.get(sx,sy-tap); e=source.get(sx,sy+tap);
    }
    // Six 8-bit channel values fit well below 16 bits, so R and B can
    // accumulate together without any carries into the other channel.
    constexpr std::uint32_t rb=0x00ff00ffu, g=0x0000ff00u;
    const auto sumRB=2*(a&rb)+(b&rb)+(c&rb)+(d&rb)+(e&rb);
    const auto sumG=2*(a&g)+(b&g)+(c&g)+(d&g)+(e&g);
    return {(sumRB>>16)/6,(sumG>>8)/6,(sumRB&0xffffu)/6};
}

inline std::uint32_t panelPixel(int x,int y,snip::Rect body,snip::Rect tile,snip::Rect key,
                                int radius,int smallRadius,int hairline,int shadowDepth,
                                Backdrop source={}) {
    const float cx=x+0.5f,cy=y+0.5f;
    const float d=distance(body,cx,cy,float(radius));
    std::uint32_t pixel=0;
    if(d>-0.5f) {
        const auto shade=distance(body,cx,cy-shadowDepth*0.42f,float(radius));
        const auto fade=std::clamp(1.0f-shade/std::max(1,shadowDepth),0.f,1.f);
        pixel=composite(pixel,0,0,0,unsigned(95.f*fade*fade));
    }
    const auto outside=coverage(d);
    if(outside) {
        const float u=std::clamp((cx-body.left)/std::max(1,body.width()),0.f,1.f);
        const float v=std::clamp((cy-body.top)/std::max(1,body.height()),0.f,1.f);
        const auto fill=coverage(d+hairline);
        if(source.valid()) {
            const auto background=refract(source,x,y,body,d,hairline);
            // The broad tint is deliberately capped under text. Most of the
            // glass expression belongs at the perimeter and behind the icon.
            const float edge=std::clamp(1.f+d/(9.f*hairline),0.f,1.f);
            const unsigned local=unsigned(7+7*edge);
            const unsigned r=21+background.r*local/100;
            const unsigned g=27+background.g*local/100;
            const unsigned b=37+background.b*local/100;
            pixel=composite(pixel,r,g,b,outside*232/255);
            // Top/left specular rim. Fade to a quieter cool detail below.
            const float sweep=std::clamp(1.f-v*1.14f+0.1f*(1.f-u),0.f,1.f);
            pixel=composite(pixel,207,227,251,(outside-fill)*unsigned(62+127*sweep)/255);
            // Distinct inner glint, not an opaque frame covering the refraction.
            const float line=std::max(0.f,1.f-std::abs(d+2.35f*hairline)/(1.45f*hairline));
            pixel=composite(pixel,169,208,248,unsigned(line*54.f*(0.25f+0.75f*sweep)));
            const float veil=std::max(0.f,1.f-4.f*v)*(0.6f+0.4f*(1.f-u));
            pixel=composite(pixel,154,187,238,unsigned(fill*0.07f*veil));
        } else {
            // Opaque fallback has a quiet outline and the same type layout.
            pixel=composite(pixel,62,70,83,outside);
            pixel=composite(pixel,25,30,39,fill);
        }
    }
    const auto layer=[&](snip::Rect r,unsigned rr,unsigned gg,unsigned bb,unsigned edge) {
        if(r.empty() || x<r.left-1 || x>r.right || y<r.top-1 || y>r.bottom) return;
        const auto q=distance(r,cx,cy,float(smallRadius));
        pixel=composite(pixel,edge,edge+7,edge+15,coverage(q)*(source.valid()?174:255)/255);
        pixel=composite(pixel,rr,gg,bb,coverage(q+hairline)*(source.valid()?201:255)/255);
    };
    layer(tile,47,63,83,98);
    layer(key,46,54,69,87);
    return pixel;
}
} // namespace presentation

