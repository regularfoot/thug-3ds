#pragma once
#include <source_port/texture_cache.h>
#include <algorithm>
#include <cmath>
#include <cstring>

namespace SourcePort::StaticAtlas {
// Keep one repeat axis intact and every original mip. Each slot holds two periods,
// rotated by half a period. A seam at U=0/1 then samples the source's own
// opposite edge, including in the last 8-pixel mip.
constexpr short Invalid = -32768;
inline short Period(float low,float high) {
    if (!(low>=-16384.f && high<=16384.f && low<=high)) return Invalid;
    const float base=std::floor((low+high)*.5f);
    return low-base>=-.35f && high-base<=1.35f ? short(base) : Invalid;
}
inline short Origin(const std::vector<SourceRenderVertex>& vertices,bool vertical=false) {
    if (vertices.empty()) return Invalid;
    float low=16384.f,high=-16384.f;
    for (const auto& v:vertices) {
        const float u=vertical?v.v:v.u;
        if(!std::isfinite(u))return Invalid;
        low=std::min(low,u);
        high=std::max(high,u);
    }
    return Period(low,high);
}
inline bool Compatible(const TextureCacheEntry& entry) {
    const auto valid=[](unsigned n){return n>=8 && n<=128 && !(n&(n-1));};
    if (entry.format!=SOURCE_TEXTURE_ETC1 || !valid(entry.width) || !valid(entry.height) ||
        entry.width!=entry.sample_width || entry.height!=entry.sample_height ||
        !entry.levels || entry.levels>5 || (std::min(entry.width,entry.height)>>(entry.levels-1))<8)
        return false;
    size_t bytes=0;
    for (unsigned l=0;l<entry.levels;++l) bytes+=((entry.width>>l)*(entry.height>>l))/2;
    return bytes==entry.bytes;
}
// PICA stores the four ETC1 blocks of an 8x8 tile in TL, TR, BL, BR order.
inline size_t Block(unsigned w,unsigned x,unsigned y) {
    return (((y/2)*(w/8)+x/2)*4+(y%2)*2+x%2)*8;
}
inline bool Place(ResourceBytes& page,unsigned slots,unsigned slot,
                  const ResourceBytes& source,const TextureCacheEntry& e,bool vertical=false) {
    if (!Compatible(e) || slots<2 || slots>1024/(2*(vertical?e.height:e.width)) || (slots&(slots-1)) ||
        slot>=slots || e.offset>source.size() || e.bytes>source.size()-e.offset ||
        page.size()!=2*slots*e.bytes) return false;
    auto* out=page.data();
    const auto* in=source.data()+e.offset;
    for (unsigned level=0;level<e.levels;++level) {
        const unsigned w=e.width>>level,h=e.height>>level;
        const unsigned stride=vertical?w:2*w*slots;
        const unsigned dx=vertical?0:slot*w/2,dy=vertical?slot*h/2:0;
        for (unsigned y=0;y<(vertical?h/2:h/4);++y) for (unsigned x=0;x<(vertical?w/4:w/2);++x) {
            const unsigned sx=vertical?x:(x+w/8)%(w/4),sy=vertical?(y+h/8)%(h/4):y;
            std::memcpy(out+Block(stride,x+dx,y+dy),in+Block(w,sx,sy),8);
        }
        in+=w*h/2;
        out+=w*h*slots;
    }
    return true;
}
}
