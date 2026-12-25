#include <source_port/native_world.h>
#include <source_port/world_texture_bank.h>
#include <source_port/city_matrix.h>
#include <source_port/memory.h>
#include <source_port/diagnostics.h>
#include <sys/file/filesys.h>
#include <algorithm>
#include <cstring>
#include <cmath>
#include <tuple>

namespace SourcePort {
namespace {
template<typename T> bool read(ResourceReader& in,T* out,size_t count=1){
    if(count>in.Remaining()/sizeof(T))return false;
    auto* p=in.Bytes(sizeof(T)*count);
    if(!p)return false;
    std::memcpy(out,p,sizeof(T)*count);
    return true;
}
bool page_valid(const CityPage& p){
    if(p.vertical>1||p.count<2||p.count>64||(p.count&(p.count-1))||
       !p.levels||p.levels>5||p.width<8||p.height<8||p.width>1024||p.height>1024||
       (p.width&(p.width-1))||(p.height&(p.height-1)))return false;
    unsigned w=p.width,h=p.height;
    (p.vertical?h:w)/=p.count*2;
    if((std::min(w,h)>>(p.levels-1))<8)return false;
    size_t bytes=0;
    for(unsigned i=0;i<p.levels;++i)bytes+=(p.width>>i)*(p.height>>i)/2;
    return bytes==p.bytes;
}
}
void CityBake::BuildCells(const SceneAsset& asset){
    if(spans.empty()||!cells.empty())return;
    // Keep material ranges in original sector order within a 1024-unit
    // cube. A large wall may extend past the cube, so cull its true bounds.
    struct Item { int x,y,z; unsigned ordinal; };
    const auto bin=[](float v){return int(std::floor(std::clamp(v/1024.f,-1000000.f,1000000.f)));};
    std::vector<Item> order;
    order.reserve(spans.size());
    for(unsigned i=0;i<spans.size();++i){
        const auto& p=spans[i].part;
        if(p.count>4096||p.elements>12288)continue;
        const auto& m=asset.materials[p.material];
        const auto base=FindWorldBasePasses(m);
        WorldDrawState state;
        SetWorldMaterialState(state,m,base.diffuse,base.diffuse,base.opacity,false,true,false);
        if(!state.opaque||!state.depth_write||state.environment||state.blend||m.sorted)continue;
        order.push_back({bin(p.center[0]),bin(p.center[1]),bin(p.center[2]),i});
    }
    const auto key=[](const Item& i){return std::tie(i.x,i.y,i.z);};
    std::sort(order.begin(),order.end(),[&](const Item& a,const Item& b){
        if(key(a)!=key(b))return key(a)<key(b);
        return std::tie(spans[a.ordinal].part.group,a.ordinal)<std::tie(spans[b.ordinal].part.group,b.ordinal);
    });
    for(size_t begin=0;begin<order.size();){
        auto& cell=cells.emplace_back();
        cell.id=cells.size()-1;
        Mth::CBBox box;
        box.Reset();
        unsigned last=0;
        auto at=begin;
        while(at<order.size()&&key(order[at])==key(order[begin])&&at-begin<64){
            auto& span=spans[order[at].ordinal];
            const auto& p=span.part;
            const bool start=p.group!=last;
            const unsigned v=start?(cell.vertices+3)&~3u:cell.vertices;
            const unsigned j=start?(cell.indices+7)&~7u:cell.indices;
            if(v+p.count>4096||j+p.elements>12288)break;
            if(start){
                span.range=++cell.ranges;
                span.start=v;
            }
            span.member=cell.members.size();
            cell.members.push_back(&span);
            last=p.group;
            cell.vertices=v+p.count;
            cell.indices=j+p.elements;
            const Mth::Vector c(p.center[0],p.center[1],p.center[2],1),h(p.half[0],p.half[1],p.half[2],0);
            box.AddPoint(c-h);box.AddPoint(c+h);
            ++at;
        }
        cell.center=(box.GetMax()+box.GetMin())*.5f;
        cell.half=(box.GetMax()-box.GetMin())*.5f;
        for(unsigned axis=0;axis<3;++axis)cell.half[axis]+=.25f;
        begin=at;
    }
    // cells can reallocate until partitioning has finished.
    for(const auto& cell:cells)
        for(const auto* span:cell.members)spans[span-spans.data()].cell=&cell;
}
bool CityCell::Write(SourceRenderVertex* v,uint16* idx,SourceIndexRange* out)const{
    unsigned vpos=0,ipos=0,n=0;
    for(const auto* span:members){
        const auto& p=span->part;
        if(span->range){
            const auto next=(ipos+7)&~7u;
            if(n>=ranges||span->range!=n+1||span->start<vpos||span->start>vertices||next>indices)return false;
            std::fill(v+vpos,v+span->start,SourceRenderVertex{});
            std::fill(idx+ipos,idx+next,uint16(0));
            vpos=span->start;ipos=next;
            out[n++]={vpos,0,ipos,0,0,0};
        }
        if(!n||p.count>vertices-vpos||p.elements>indices-ipos)return false;
        if(p.flags&32)std::copy_n(span->vertices,p.count,v+vpos);
        else for(unsigned k=0;k<p.count;++k){
            auto vertex=span->vertices[k];
            vertex.v=1.f-vertex.v;
            v[vpos+k]=vertex;
        }
        for(unsigned k=0;k<p.elements;++k)idx[ipos+k]=uint16(vpos+span->indices[k]-p.base);
        out[n-1].vertex_count+=p.count;
        out[n-1].index_count+=p.elements;
        vpos+=p.count;ipos+=p.elements;
    }
    return vpos==vertices&&ipos==indices&&n==ranges;
}
const CitySpan* CityBake::Sector(size_t id)const{
    const auto at=std::lower_bound(spans.begin(),spans.end(),id,
        [](const CitySpan& s,size_t key){return s.part.sector<key;});
    return at!=spans.end()&&at->part.sector==id?&*at:nullptr;
}
std::shared_ptr<CityBake> CityBake::Parse(const ResourceBytes& bytes,SceneSignature scene,const SceneAsset& asset){
    if(bytes.size()>MaxBytes||bytes.size()<sizeof(CityHeader))return {};
    ResourceReader in(bytes.data(),bytes.size(),nullptr);
    CityHeader h;
    if(!read(in,&h)||h.magic!=CityHeader{}.magic||h.scene_size!=scene.size||h.scene_crc!=scene.checksum||
       !h.pages||h.pages>512||!h.links||h.links>asset.materials.size()||
       !h.draws||h.draws>32768||!h.groups||h.groups>h.draws||
       !h.vertices||h.vertices>400000||!h.indices||h.indices>1500000||
       WorldTextureChecksum(bytes.data()+sizeof h,bytes.size()-sizeof h)!=h.body_crc)return {};
    auto result=std::make_shared<CityBake>();
    result->header=h;
    result->pages.resize(h.pages);
    size_t atlas_size=0;
    for(auto& page:result->pages){
        auto& p=page.info;
        if(!read(in,&p)||!page_valid(p)||p.bytes>in.Remaining()||(atlas_size+=p.bytes)>6u*1024*1024)return {};
        page.payload.resize(p.bytes);
        if(!read(in,page.payload.data(),p.bytes))return {};
    }
    if(in.Remaining()!=h.links*sizeof(CityLink)+h.draws*sizeof(CityPart)+
            h.vertices*sizeof(SourceRenderVertex)+h.indices*sizeof(uint16))return {};
    result->links.resize(h.links);
    if(!read(in,result->links.data(),h.links))return {};
    std::vector<bool> linked(asset.materials.size());
    for(const auto& l:result->links){
        if(l.material>=asset.materials.size()||l.page>=h.pages||
           l.tile>=result->pages[l.page].info.count||linked[l.material])return {};
        const auto& m=asset.materials[l.material];
        if(m.passes.size()!=1||!l.key||m.passes.front().texture!=l.key||m.sorted||m.grass||m.z_bias||
           m.alpha_cutoff>1||!m.color_wibble.empty())return {};
        const auto& pass=m.passes.front();
        if(pass.u_address||pass.v_address||pass.flags&(1|2|8|(1<<11))||
           (pass.alpha&0xffffff)||!pass.animation.empty())return {};
        linked[l.material]=true;
    }
    auto& spans=result->spans;
    spans.resize(h.draws);
    unsigned last=0,next=0;
    for(auto& span:spans){
        auto& p=span.part;
        if(!read(in,&p)||p.sector>=asset.sectors.size()||p.material>=asset.materials.size()||
           !p.group||p.group>h.groups||!p.count||p.count>65536||p.base>65536-p.count||
           !p.elements||p.elements%3||p.first>h.vertices||p.count>h.vertices-p.first||
           p.index>h.indices||p.elements>h.indices-p.index||!(p.flags&1)||(p.flags&~63u)||
           (!(p.flags&16)&&p.elements!=p.count)||bool(p.flags&32)!=linked[p.material])return {};
        const auto& sector=asset.sectors[p.sector];
        if(!next){if(&span!=spans.data()&&p.sector<=last)return {};last=p.sector;}
        if(p.sector!=last||p.mesh!=next||p.mesh>=sector.meshes.size())return {};
        next=(p.mesh+1==sector.meshes.size()?0:p.mesh+1);
        const auto& m=asset.materials[p.material];
        const auto base=FindWorldBasePasses(m);
        if(sector.meshes[p.mesh].material!=m.checksum||base.diffuse>=m.passes.size()||
           !m.passes[base.diffuse].texture||m.passes[base.diffuse].flags&(1|2|8|(1<<11))||
           !m.passes[base.diffuse].animation.empty()||
           m.checksum==0xf0c4e94a||m.checksum==0xf0c4e936||m.checksum==0xf0c4e90e||m.checksum==0x10110010)return {};
        for(unsigned j=0;j<3;++j)if(!std::isfinite(p.center[j])||!std::isfinite(p.half[j])||
             p.half[j]<0||!std::isfinite(p.normal[j]))return {};
        if(!std::isfinite(p.offset)||!std::isfinite(p.error))return {};
    }
    if(next)return {};
    result->vertices.resize(h.vertices);
    result->indices.resize(h.indices);
    if(!read(in,result->vertices.data(),h.vertices)||!read(in,result->indices.data(),h.indices)||
       !in.Ok()||in.Remaining()||!source_graphics_vertices_finite(result->vertices.data(),h.vertices))return {};
    unsigned total=0;
    for(auto& s:spans){
        const auto& p=s.part;
        if(p.elements>h.indices-total)return {};
        total+=p.elements;
        s.vertices=result->vertices.data()+p.first;
        s.indices=result->indices.data()+p.index;
        for(unsigned j=0;j<p.elements;++j)
            if(unsigned(s.indices[j])-p.base>=p.count)return {};
    }
    return total==h.indices?result:nullptr;
}
std::shared_ptr<CityBake> CityBake::Load(const char* path,SceneSignature signature,const SceneAsset& scene){
    auto* file=File::Open(path,"rb");
    if(!file)return {};
    const auto size=File::GetFileSize(file);
    const auto available=Mem::Manager::sHandle().BottomUpHeap()->ParentRegion()->MemAvailable();
    const bool enough=size>0&&size<=long(MaxBytes)&&available>2*size+5*1024*1024;
    // Keep the temporary SD image opposite the long-lived vertex storage.
    ResourceBytes bytes;
    if(enough){
        RootHeapScope scratch(RootHeapDirection::TopDown);
        bytes.resize(size);
    }
    RootHeapScope resident;
    const bool ok=enough&&File::Read(bytes.data(),1,bytes.size(),file)==bytes.size();
    File::Close(file);
    auto pack=ok?Parse(bytes,signature,scene):nullptr;
    Log("WORLD_BAKE %s path=%s bytes=%u available=%u",pack?"loaded":"rejected",path,unsigned(size),unsigned(available));
    return pack;
}
bool StaticWorldMaterials::InstallAtlas(const SceneAsset& asset,const Nx::CTexDict& dict,CityBake& pack){
    std::vector<Slot> slots(asset.materials.size());
    std::vector<std::unique_ptr<Nx::CNativeTexture>> pages;
    const ResourceBytes* source=nullptr;
    for(const auto& l:pack.links){
        auto* t=dynamic_cast<Nx::CNativeTexture*>(dict.GetTexture(l.key));
        if(!t||!t->compressed_group_||t->dirty_||t->target_||!StaticAtlas::Compatible(t->compressed_entry_))return false;
        if(!source){
            source=t->compressed_group_.get();
            if(WorldTextureChecksum(source->data(),source->size())!=pack.header.texture_crc)return false;
        }
        const auto& e=t->compressed_entry_;
        const auto& p=pack.pages[l.page].info;
        if(t->compressed_group_.get()!=source||p.levels!=e.levels||
           p.width!=e.width*(p.vertical?1:2*p.count)||p.height!=e.height*(p.vertical?2*p.count:1))return false;
        slots[l.material]={nullptr,source,t->Revision(),short(2*l.tile),bool(p.vertical)};
    }
    [[maybe_unused]] unsigned bytes=0,tiles=0;
    for(const auto& page:pack.pages){
        const auto& p=page.info;
        auto t=std::make_unique<Nx::CNativeTexture>();
        t->gpu_=source_graphics_texture_create_mips(p.width,p.height,SOURCE_TEXTURE_ETC1,p.levels,
                                                    page.payload.data(),p.bytes);
        if(!t->gpu_)return false;
        (p.vertical?t->v_scale_:t->u_scale_)=1.f/(2*p.count);
        pages.push_back(std::move(t));bytes+=p.bytes;tiles+=p.count;
    }
    for(const auto& l:pack.links)slots[l.material].page=pages[l.page].get();
    slots_=std::move(slots);pages_=std::move(pages);
    pack.pages.clear();pack.links.clear();
    return true;
}
}
