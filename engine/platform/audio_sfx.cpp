#include <source_port/city_matrix.h>
// Native sound-device layer beneath the WHOLE original CSfxManager. Resource
// keys, positional volume, event IDs, priorities and control IDs stay original.
#include <core/defines.h>
#include <gel/soundfx/soundfx.h>
#include <gel/music/music.h>
#include <source_port/audio.h>
#include <source_port/memory.h>
#include <strings.h>
#include <source_port/application_os.h>
#include <source_port/thread_os.h>
#include <sys/file/filesys.h>
#include <gel/soundfx/sdl/ima.h>
#include "audio_internal.h"
#include <algorithm>
#include <cmath>
#include <vector>
namespace {
constexpr std::size_t budget=24*1024*1024;
constexpr int OldEffectVoices = 12;
SourcePort::Voice voices[NUM_VOICES];
std::size_t bytes_loaded=0;
void controller() { Dbg_Assert(source_thread_is_controller()); }
class EffectStorageScope {
public:
    EffectStorageScope(){
        // Console SFX live in sound RAM; native PCM lives in the original
        // root region. Reuse its top-down PRE/level holes instead of growing
        // the permanent bottom-up frontier past already freed level storage.
        // Never inherit a temporary player's heap or escape the 64MiB arena.
        auto& memory=Mem::Manager::sHandle();memory.PushContext(memory.TopDownHeap());
    }
    ~EffectStorageScope(){Mem::Manager::sHandle().PopContext();}
};
uint32 u32(const unsigned char* p) { return uint32(p[0])|(uint32(p[1])<<8)|(uint32(p[2])<<16)|(uint32(p[3])<<24); }
bool wave(const char* name,std::vector<unsigned char>& raw,unsigned& rate,bool& loop,std::size_t& offset,std::size_t& size,bool& xbox_ima) {
    void* file=File::Open(name,"rb"); if (!file) return false;
    auto length=File::GetFileSize(file);
    bool ok=length>=44 && length<=8*1024*1024;
    if (ok) { raw.resize(length); ok=File::Read(raw.data(),1,raw.size(),file)==raw.size(); }
    File::Close(file); if (!ok || std::memcmp(raw.data(),"RIFF",4) || std::memcmp(raw.data()+8,"WAVE",4)) return false;
    bool format=false,data=false; loop=xbox_ima=false;
    for (std::size_t at=12;at+8<=raw.size();) {
        auto n=u32(raw.data()+at+4); const auto* tag=raw.data()+at;
        at+=8; if (n>raw.size()-at) return false;
        if (!std::memcmp(tag,"fmt ",4)) {
            if (format || n<16) return false;
            rate=u32(raw.data()+at+4); format=rate>=8000 && rate<=96000;
            xbox_ima=u32(raw.data()+at)==0x00010069 && u32(raw.data()+at+12)==0x00040024;
        } else if (!std::memcmp(tag,"data",4)) { if (data) return false; offset=at; size=n; data=true; }
        else if (!std::memcmp(tag,"smpl",4) && n>=32) loop=u32(raw.data()+at+28)!=0;
        at+=n;
        // The original loose writer omits odd RIFF padding; retail PRE WAVs
        // can include it. Accept only the actual bounded next chunk position.
        if ((n&1) && at<raw.size() && raw[at]==0) ++at;
    }
    return format && data && size;
}
}
namespace SourcePort {
// The level loader already validates these compressed bytes. Keep frequently
// restarted wheel and impact sounds with the level instead of reopening its
// archive on every terrain transition. Other samples stay disk-backed.
bool KeepOldSkatingEffect(const char* name, std::size_t bytes, std::size_t used, int free_after_read) {
    constexpr std::size_t limit=2304*1024;
    if (free_after_read<6*1024*1024 || used>=limit || !bytes || bytes>limit-used) return false;
    const char* leaf=name;
    for (const char* p=name; *p; ++p) if (*p=='/' || *p=='\\') leaf=p+1;
    if (!strcasecmp(leaf,"wheels01")) return true;
    const auto category=[&](const char* folder, std::size_t n) {
        return !strncasecmp(name,folder,n) && (name[n]=='/' || name[n]=='\\');
    };
    if (category("terrains",8)) return !strncasecmp(leaf,"roll",4) || bytes<=40*1024;
    if (category("shared",6) || category("skater",6)) {
        const auto subfolder=[&](const char* folder, std::size_t n) {
            const char* part=name+7;
            return std::size_t(leaf-part)==n+1 && !strncasecmp(part,folder,n) &&
                   (part[n]=='/' || part[n]=='\\');
        };
        if (category("shared",6)) {
            if (subfolder("water",5) && !strcasecmp(leaf,"FallWater")) return bytes<=48*1024;
            return !strncasecmp(name+7,"menu",4) && bytes<=24*1024;
        }
        // Several bail impacts can fire in one QB update. Keep these short
        // samples and footsteps in the same bounded ADPCM bank as wheels.
        return bytes<=24*1024 && (leaf==name+7 || subfolder("bails",5) || subfolder("walking",7));
    }
    // Local map SFX such as rotating turrets, flags and fountains.
    return leaf-name==3 && bytes<=128*1024;
}
std::shared_ptr<Sample> LoadEffect(const char* name) {
    controller(); if (!name || std::strlen(name)>100) return {};
    EffectStorageScope storage;
    char path[128]; std::snprintf(path,sizeof(path),"sounds/pcm/%s.pcm",name);
    bool archive=File::Exist(path);
    if (!archive) std::snprintf(path,sizeof(path),"sounds/%s.snd",name);
    std::vector<unsigned char> raw; unsigned rate=0; bool loop=false,xbox_ima=false; std::size_t offset=0,size=0;
    if (!wave(path,raw,rate,loop,offset,size,xbox_ima)) return {};
    auto sample=std::make_shared<Sample>(); sample->rate=rate; sample->looping=loop;
    if (archive) {
        if(raw.capacity()>budget-bytes_loaded){errno=ENOMEM;return {};}
        // Keep the exact original Xbox ADPCM WAV, not an entire expanded PCM
        // bank. Every active voice has its own bounded decoder and loop state.
        if (xbox_ima && size%36==0) {
            for (std::size_t at=offset;at<offset+size;at+=36)
                if (raw[at+2]>88 || raw[at+3]) return {};
            sample->ima_offset=offset;
            sample->ima_bytes=size;
        } else {
            MediaDecoder decoder;if(!decoder.OpenMemory(raw.data(),raw.size()))return {};
            sample->rate=decoder.Rate();
        }
        DiskResourceSlice slice;
        if (source_application_os_is_old_3ds() && FindDiskResourceSlice(path, slice)) {
            const int free=Mem::Manager::sHandle().TopDownHeap()->ParentRegion()->MemAvailable();
            const bool extra_bank=EngineArenaCapacity()>32*1024*1024 && free>=8*1024*1024 &&
                bytes_loaded+raw.capacity()<=4*1024*1024;
            if (sample->ima_bytes && (extra_bank || KeepOldSkatingEffect(name,raw.capacity(),bytes_loaded,free)))
                sample->encoded=std::move(raw);
            else sample->disk=std::move(slice);
        } else sample->encoded=std::move(raw);
    } else {
        // These PC loose SNDs are the original raw-nibble IMA stream, despite
        // stale PCM tags in their RIFF headers. Use the actual source decoder.
        if (size> (budget-bytes_loaded)/4) { errno=ENOMEM; return {}; }
        sample->mono.resize(size*2);
        IMA::IMA decoder(raw.data()+offset,size);
        for (auto& v:sample->mono) v=decoder.Fetch();
    }
    if (sample->mono.empty()&&sample->encoded.empty()&&!sample->disk) return {};
    return sample;
}
void MixEffects(float* output,std::size_t frames) {
    const auto gain = Sfx::gSfxVolume * .01f;
    const bool old=source_application_os_is_old_3ds();
    const int count = old ? OldEffectVoices : NUM_VOICES;
    // Preserve all controller handles. Rank mono effects by peak channel
    // gain once per device block. Music and dialogue use MixStreams.
    constexpr int audible=4;
    int selected[audible]={-1,-1,-1,-1};
    float levels[audible]={};
    unsigned mask=0;
    if(old){
        for(int i=0;i<count;++i){
            const auto& v=voices[i];
            if(!v.playing || v.paused)continue;
            const float level=std::max(std::abs(v.left),std::abs(v.right))*std::abs(gain);
            if(level<=levels[audible-1])continue;
            int j=audible-1;
            while(j && level>levels[j-1]){
                levels[j]=levels[j-1]; selected[j]=selected[j-1]; --j;
            }
            levels[j]=level;selected[j]=i;
        }
        for(int i:selected)if(i>=0)mask|=1u<<i;
    }
    for (int i=0;i<count;++i) {
        auto& voice=voices[i];
        if(!old || (mask&(1u<<i)) || !voice.SkipEffect(frames))
            voice.Mix(output,frames,gain);
        if (!voice.playing && voice.disk_bytes) {
            voice.stream.reset();
            voice.disk_bytes.reset();
        }
    }
}
}
namespace Sfx {
class CXBSound {
public:
    std::shared_ptr<SourcePort::Sample> sample;
    explicit CXBSound(std::shared_ptr<SourcePort::Sample> s):sample(std::move(s)) { bytes_loaded+=sample->Bytes(); }
    ~CXBSound() { bytes_loaded-=sample->Bytes(); }
};
struct Owned { PlatformWaveInfo* info; CXBSound* sound; };
static std::vector<Owned> owners;
float gSfxVolume=100;
void InitSoundFX(CSfxManager*) { SourcePort::OpenAudio(); }
bool LoadSoundPlease(const char* name,uint32,PlatformWaveInfo* info,bool permanent) {
    controller(); Dbg_Assert(info && !info->p_sound_data);
    EffectStorageScope storage;
    auto decoded=SourcePort::LoadEffect(name); if (!decoded) return false;
    auto* sound=new CXBSound(std::move(decoded));
    info->p_sound_data=sound; info->looping=sound->sample->looping; info->permanent=permanent;
    owners.push_back({info,sound}); return true;
}
int PlaySoundPlease(PlatformWaveInfo* info,sVolume* volume,float pitch) {
    controller(); if (!SourcePort::AudioReady() || !info || !info->p_sound_data || !std::isfinite(pitch) || pitch<=0 || pitch>400) return -1;
    const bool old_console = source_application_os_is_old_3ds();
    const int max_voices = old_console ? OldEffectVoices : NUM_VOICES;
    for (int i=0;i<max_voices;++i) if (!voices[i].playing) {
        auto& v=voices[i]; v.stream.reset(); v.disk_bytes.reset(); v.sample=info->p_sound_data->sample; v.rate=v.sample->rate; v.pitch=pitch;
        SourcePort::VolumePair(volume,v.left,v.right);
        v.paused=false; v.Begin(); return v.playing?i:-1;
    }
    return -1;
}
void StopSoundPlease(int which) {
    controller(); if (which<0 || which>=NUM_VOICES) return;
    voices[which].playing=voices[which].prepared=false;voices[which].stream.reset();voices[which].disk_bytes.reset();voices[which].sample.reset();
}
void StopAllSoundFX() {
    // Level scripts own the soundtrack and explicitly stop it at transitions.
    controller(); Pcm::StopStreams();
    for (int i=0;i<NUM_VOICES;++i) StopSoundPlease(i);
}
bool VoiceIsOn(int which) { controller(); return which>=0 && which<NUM_VOICES && voices[which].playing; }
void SetVoiceParameters(int which,sVolume* volume,float pitch) {
    controller(); if (which<0 || which>=NUM_VOICES || !voices[which].playing) return;
    if (pitch!=0) { Dbg_Assert(std::isfinite(pitch) && pitch>0 && pitch<=400); voices[which].pitch=pitch; }
    SourcePort::VolumePair(volume,voices[which].left,voices[which].right);
}
void PauseSoundsPlease() { controller(); for (auto& v:voices) v.left=v.right=0; }
void SetVolumePlease(float level) { controller(); Dbg_Assert(std::isfinite(level) && level>=0 && level<=100); gSfxVolume=level; }
void SetReverbPlease(float level,int mode,bool instant) { SourcePort::SetNativeReverb(level,mode,instant); }
void PerFrameUpdate() { if (SourcePort::AudioReady()) SourcePort::PumpAudio(); }
int GetMemAvailable() { controller(); return int(budget-bytes_loaded); }
void CleanUpSoundFX() {
    StopAllSoundFX(); SetReverbPlease(0);
    for (auto i=owners.begin();i!=owners.end();) {
        if (!i->info->permanent) { i->info->p_sound_data=nullptr; delete i->sound; i=owners.erase(i); }
        else ++i;
    }
    NumWavesInTable=0;
}
void MixSoundFX(char* buffer,size_t size) { controller(); SourcePort::MixEffects(reinterpret_cast<float*>(buffer),size/(sizeof(float)*2)); }
}
namespace SourcePort {
void ReleasePermanentAudio() {
    for (int i=0;i<NUM_VOICES;++i) Sfx::StopSoundPlease(i);
    for (auto& o:Sfx::owners) { o.info->p_sound_data=nullptr; delete o.sound; }
    std::vector<Sfx::Owned>().swap(Sfx::owners); Sfx::NumWavesInPermTable=Sfx::NumWavesInTable=0;
    Dbg_Assert(!bytes_loaded);
}
}
