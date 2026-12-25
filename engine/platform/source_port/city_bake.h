#pragma once
#include <source_port/static_atlas.h>
#include <source_port/graphics_os.h>
#include <core/allmath.h>
#include <memory>

namespace Nx {class CNativeGeom;}
namespace SourcePort {
// 3WB stores fixed-width little-endian records only, never native pointers,
// std::vector layouts or object identities. Both supported CPUs are LE.
struct CityHeader {
    uint32 magic=0x31425733,scene_size=0,scene_crc=0,texture_crc=0;
    uint32 pages=0,links=0,draws=0,groups=0,vertices=0,indices=0,body_crc=0;
};
struct CityPage {
    uint32 width,height,levels,count,vertical,bytes;
};
struct CityLink {uint32 material,page,tile,key;};
struct CityPart {
    uint32 sector,mesh,material,flags,group,first,count,index,elements,base;
    float center[3],half[3],normal[3],offset,error;
};
static_assert(sizeof(CityHeader)==44 && sizeof(CityPage)==24 && sizeof(CityLink)==16 && sizeof(CityPart)==84);
struct CitySpan;
// Built from the validated file, never serialized. Material ranges share
// one GPU vertex base per spatial cell. Only a visible prefix of a range
// can use its GPU start address without changing draw order.
struct CityCell {
    std::vector<const CitySpan*> members;
    Mth::Vector center{0,0,0,1},half{0,0,0,0};
    unsigned id=0,vertices=0,indices=0,ranges=0;
    mutable uint64 view_stamp=0;
    mutable unsigned planes=0x3f;
    mutable bool visible=false;
    bool Write(SourceRenderVertex*,uint16*,SourceIndexRange*)const;
};
struct CitySpan {
    CityPart part;
    const SourceRenderVertex* vertices=nullptr;
    const uint16* indices=nullptr;
    const CityCell* cell=nullptr;
    unsigned member=0,range=0,start=0;
};
struct CityBake {
    CityHeader header;
    struct Page { CityPage info; ResourceBytes payload; };
    std::vector<Page> pages;
    std::vector<CityLink> links;
    std::vector<CitySpan> spans;
    std::vector<CityCell> cells;
    void BuildCells(const SceneAsset&);
    std::vector<SourceRenderVertex> vertices;
    std::vector<uint16> indices;
    static constexpr unsigned MaxBytes=12u*1024*1024;
    static std::shared_ptr<CityBake> Load(const char*,SceneSignature,const SceneAsset&);
    static std::shared_ptr<CityBake> Parse(const ResourceBytes&,SceneSignature,const SceneAsset&);
    const CitySpan* Sector(size_t id)const;
#ifndef __3DS__
    bool AddSector(const Nx::CNativeGeom&,unsigned);
    ResourceBytes Encode();
#endif
};
}
