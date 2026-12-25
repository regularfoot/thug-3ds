#include <source_port/city_matrix.h>
#include <source_port/stereo.h>
#include <source_port/audio.h>
#include <source_port/native_renderer.h>
#include <source_port/application_os.h>
#include <source_port/input_os.h>
#include <source_port/native_world.h>
#include <source_port/native_occlusion.h>
#include <source_port/native_projection.h>
#include <source_port/native_diagnostics.h>
#include <gfx/gfxman.h>
#include <source_port/native_particles.h>
#include <source_port/native_ui.h>
#include <source_port/graphics.h>
#include <source_port/texture_cache.h>
#include <source_port/thread_os.h>
#include <source_port/memory.h>
#include <source_port/clock_os.h>
#include <source_port/logic_timing.h>
#include <source_port/timer_state.h>
#include <source_port/diagnostics.h>
#include <source_port/render_options.h>
#include <source_port/launch_paths.h>
#include <source_port/input.h>
#include <gfx/nx.h>
#include <gfx/nxviewman.h>
#include <gfx/nxviewport.h>
#include <gfx/nxparticlemgr.h>
#include <gfx/nxweather.h>
#include <gfx/nxmiscfx.h>
#include <sys/timer.h>
#include <algorithm>
#include <unordered_set>
#include <cstring>
#ifdef __3DS__
#include <sk/modules/skate/skate.h>
#include <sk/modules/skate/gamemode.h>
#include <sk/objects/skater.h>
#include <gel/components/modelcomponent.h>
#endif
namespace {
#ifdef __3DS__
unsigned long long frame_us(uint64 ticks) {
    return SourcePort::ScaleClockTicks(ticks,source_clock_frequency(),1000000);
}
// An opt-in crossover run on one simulation. Four nine-frame blocks per
// quartet use ON, OFF, OFF, ON; omit the first frame of each block and
// the first quartet at each camera to let the GPU and scene settle.
struct VancouverTrial {
    static constexpr unsigned fountain_start=720,block=9,quartet=4*block;
    struct Sample {
        unsigned step,period_us,effects_us,draws,world_elements;
        SourcePort::AmbientEffectCounts fx;
    };
    std::vector<Sample> samples;
    static bool Hidden(unsigned step){
        const auto phase=((step-1)/block)%4;
        return phase==1||phase==2;
    }
    static bool Measured(unsigned step){
        if(!step||step>SourcePort::PerformanceRouteLength)return false;
        const unsigned local=step>fountain_start?step-fountain_start:step;
        return local>quartet&&(local-1)%block!=0;
    }
    static void FountainView(SourcePort::WorldView& view){
        // Fish fountain row in retail VC.qb, centred at (5410, 52, 1394).
        // Only the diagnostic render view moves. Simulation keeps its camera.
        view.position.Set(5410,190,2180,1);
        view.axes[Z].Set(0,0.15f,1,0);view.axes[Z].Normalize();
        view.axes[X].Set(1,0,0,0);view.axes[Y]=Mth::CrossProduct(view.axes[Z],view.axes[X]);
    }
    void Report()const{
        SourcePort::NativeHeapScope storage;
        for(bool fountain:{false,true})for(bool hidden:{false,true}){
            std::vector<unsigned> periods;
            uint64 elapsed=0,effect=0,draws=0,world=0,particles=0,weather=0,legacy=0,other=0,visible=0;
            std::array<unsigned,SourcePort::PerformanceRouteLength/quartet> block_us{};
            for(const auto& row:samples){
                if((row.step>fountain_start)!=fountain||Hidden(row.step)!=hidden)continue;
                periods.push_back(row.period_us);
                elapsed+=row.period_us;effect+=row.effects_us;draws+=row.draws;world+=row.world_elements;
                particles+=row.fx.fountain_elements;weather+=row.fx.weather_elements;visible+=row.fx.fountain_visible;
                legacy+=row.fx.legacy_elements;other+=row.fx.other_particle_elements;
                block_us[(row.step-1)/quartet]+=row.period_us;
            }
            if(periods.empty())continue;
            std::sort(periods.begin(),periods.end());
            const auto n=unsigned(periods.size());
            SourcePort::Log("VC_AMBIENT area=%s hidden=%u frames=%u elapsed_us=%llu p50_us=%u p99_us=%u effects_us=%llu draw_calls=%llu world_elements=%llu fountain_visible=%llu fountain_elements=%llu weather_elements=%llu legacy_elements=%llu other_particle_elements=%llu",
                fountain?"fountain":"route",unsigned(hidden),n,elapsed,periods[(n-1)/2],periods[(99*n+99)/100-1],
                effect,draws,world,visible,particles,weather,legacy,other);
            for(unsigned q=0;q<block_us.size();++q)if(block_us[q])
                SourcePort::Log("VC_AMBIENT_PAIR quartet=%u hidden=%u elapsed_us=%u",q,unsigned(hidden),block_us[q]);
        }
    }
};
// Moscow camera 4 from the recorded retail route. Every block first sweeps
// the same 120-degree arc in 30 warm-up frames, then samples it in 60.
struct TurnTrial {
    static constexpr unsigned block=90;
    struct Sample {unsigned us,upload,submit,pose,loads,evictions,draws,reused,groups,fx,wet,music,blocks,strip_runs,saved_indices,worker_items,window_savings;};
    std::array<std::vector<Sample>,16> samples;
    struct Presentation {SourcePresentSample frame; unsigned period;};
    std::array<std::vector<Presentation>,2> presentations;
    void AddPresentation(unsigned tag){
        if(!tag||(tag-1)%block<30)return;
        SourcePresentSample frame{},previous{};
        Dbg_MsgAssert(source_graphics_present_sample(tag,&frame) && source_graphics_present_sample(tag-1,&previous) &&
            frame.swap_tick>previous.swap_tick,("Missing consecutive presentations %u",tag));
        const unsigned mode=SourcePort::FrameOverlapEnabled(tag);
        Dbg_MsgAssert(frame.deferred==mode,("Frame overlap mode mismatch at %u",tag));
        SourcePort::NativeHeapScope storage;
        presentations[mode].push_back({frame,unsigned(frame_us(frame.swap_tick-previous.swap_tick))});
    }
    void ReportPresentations(){
        for(unsigned mode=0;mode<2;++mode){
            const auto& measured=presentations[mode];
            if(measured.empty())continue;
            uint64 cpu=0,geometry=0,tail=0,hold=0,draws=0;
            unsigned active=0,geom_active=0,started=0;
            for(const auto& row:measured){
                const auto& f=row.frame;
                draws+=f.draws;cpu+=f.cpu_overlap;geometry+=f.geometry_overlap;tail+=f.draw_tail;hold+=f.hold_after_draw;
                active+=f.cpu_overlap!=0;geom_active+=f.geometry_overlap!=0;started+=f.next_cpu_started;
            }
            SourcePort::Log("OVERLAP_RESULT mask=%u frames=%u draws=%llu next_cpu=%u cpu_active=%u geom_active=%u cpu_us=%llu geom_us=%llu tail_us=%llu hold_us=%llu",
                mode,unsigned(measured.size()),draws,started,active,geom_active,frame_us(cpu),frame_us(geometry),frame_us(tail),frame_us(hold));
            for(std::size_t i=0;i<measured.size();i+=24){
                char values[288]{};size_t used=0;
                for(auto j=i;j<std::min(i+24,measured.size());++j)
                    used+=std::snprintf(values+used,sizeof(values)-used," %u",measured[j].period);
                SourcePort::Log("PRESENT_TIMES mask=%u%s",mode,values);
            }
        }
    }
    struct TailFrame {
        unsigned period,geometry,upload,submit,visual,audio_fx,music,audio_blocks,draws,loads,evictions,fx_batches,extra_walls;
        bool walls_enabled;
    };
    std::unique_ptr<SourcePort::WorldOcclusion> reference_visibility;
    std::vector<TailFrame> tail_frames;
    std::vector<uint64> uploaded_runs;
    unsigned fx_batches=0,extra_walls=0;
    bool walls_enabled=false;
    void InitTail(){
        if(SourcePort::DenseWallReference()){
            reference_visibility=std::make_unique<SourcePort::WorldOcclusion>();
            SourcePort::Log("DENSE_WALL_REFERENCE no_authored_walls=1");
        }
        tail_frames.reserve(SourcePort::PerformanceRouteLength);
        uploaded_runs.reserve(8192);
    }
    void ReportTail()const{
        SourcePort::NativeHeapScope storage;
        std::unordered_set<uint64> seen;
        std::size_t index=0;
        const auto* city=SourcePort::DenseDrawScene();
        if(!city)city="NY";
        for(unsigned i=0;i<tail_frames.size();++i){
            const auto& r=tail_frames[i];
            unsigned repeats=0;
            for(unsigned j=0;j<r.loads;++j){
                Dbg_Assert(index<uploaded_runs.size());
                if(!seen.insert(uploaded_runs[index++]).second)++repeats;
            }
            SourcePort::Log("%s_TAIL step=%u retain=%u omit=%u us=%u geom=%u upload=%u submit=%u visual=%u sound=%u music=%u draws=%u loads=%u repeats=%u evict=%u fx_batches=%u dense_walls=%u extra_walls=%u audio_blocks=%u",
                city,i+1,unsigned(SourcePort::KeepTurnBuffers()),unsigned(SourcePort::OmitTurnEffects(i+1)),
                r.period,r.geometry,r.upload,r.submit,r.visual,r.audio_fx,r.music,r.draws,r.loads,repeats,r.evictions,r.fx_batches,unsigned(r.walls_enabled),r.extra_walls,r.audio_blocks);
        }
        Dbg_Assert(index==uploaded_runs.size());
    }
    uint64 geometry_us[2]{},command_us[2]{};
    unsigned saved_groups=0,window_savings=0;
    Mth::Vector reference_position,reference_back;
    bool have_reference=false;
    void Camera(SourcePort::WorldView& view,unsigned step,bool moscow){
        unsigned k=(step-1)%block;
        const unsigned phase=k<30?2*k:k-30;
        const int half=phase<=30?int(phase):60-int(phase);
        const float angle=(4*half-60)*float(Mth::PI)/180.f;
        if(!have_reference){
            reference_position=view.position;reference_back=view.axes[Z];have_reference=true;
        }
        view.position=reference_position;
        view.axes.Ident();
        view.axes[Z]=reference_back;
        const auto* trial_city=SourcePort::DenseDrawScene();
        if(trial_city && std::strcmp(trial_city,"HI")==0){
            // Above the original TRG_Restart_Player1, facing inland.
            view.position.Set(-2203.36f,128.f,2605.69f,1);
            view.axes[Z].Set(-.45f,.16f,.88f,0);
        }else if(trial_city && std::strcmp(trial_city,"VC")==0){
            VancouverTrial::FountainView(view);
        }else if(!moscow && (SourcePort::CompareCityCpu()||SourcePort::CityTailTrial())){
            // Use the recorded pose even if the live player has moved slightly
            // before the benchmark's first tick.
            view.position.Set(4687.4f,133.4f,-6409.3f,1.f);
            view.axes[Z].Set(.98385f,.1790f,0.f,0.f);
        }else if(moscow){
            view.position.Set(-2911.3f,77.4f,784.2f,1.f);
            view.axes[Z].Set(-.988f,.1505f,.0362f,0);
        }
        view.axes[Z].Normalize();
        view.axes[X]=Mth::CrossProduct(Mth::Vector(0,1,0,0),view.axes[Z]);view.axes[X].Normalize();
        view.axes[Y]=Mth::CrossProduct(view.axes[Z],view.axes[X]);view.axes.RotateY(angle);
        view.hfov=72.f;
    }
    void Record(unsigned step,unsigned period,unsigned geometry,unsigned upload,unsigned submit,unsigned pose,unsigned visual,
                const SourcePort::WorldResidencyStats& resident,unsigned reused,unsigned worker_items){
        if(SourcePort::CityTailTrial()){
            const auto mix=SourcePort::CurrentAudioMixTicks();
            tail_frames.push_back({period,geometry,upload,submit,visual,unsigned(frame_us(mix.effects)),unsigned(frame_us(mix.streams)),mix.blocks,
                source_graphics_frame_draw_calls(),unsigned(resident.uploads),unsigned(resident.evictions),fx_batches,extra_walls,walls_enabled});
            return;
        }
        if(SourcePort::CompareFrameOverlap()){
            AddPresentation(step-1);
            if(step==SourcePort::PerformanceRouteLength)AddPresentation(step);
        }
        if((step-1)%block<30)return;
        unsigned mode=SourcePort::TurnOptions(step);
        if(SourcePort::CompareCityCpu()){
            mode=SourcePort::CityCpuFast(step);
            geometry_us[mode]+=geometry;
            command_us[mode]+=frame_us(source_graphics_command_ticks());
        }else if(SourcePort::CompareFrameOverlap())mode=SourcePort::FrameOverlapEnabled(step);
        else if(SourcePort::CompareManhattanFrame())mode=SourcePort::ManhattanFrameOptions(step);
        else if(SourcePort::CompareSourceStrips())mode=SourcePort::SourceStripsEnabled(step);
        else if(SourcePort::CompareStereoCityTurns())mode=SourcePort::UseOptimizedFramePath(step);
        auto& rows=samples[mode];
        SourcePort::NativeHeapScope storage;
        if(rows.empty())rows.reserve(120);
        const auto audio=SourcePort::CurrentAudioMixTicks();
        rows.push_back({period,upload,submit,pose,unsigned(resident.uploads),unsigned(resident.evictions),
            source_graphics_frame_draw_calls(),reused,saved_groups,unsigned(frame_us(audio.effects)),
            unsigned(frame_us(audio.reverb)),unsigned(frame_us(audio.streams)),audio.blocks,unsigned(resident.strip_runs),unsigned(resident.strip_saved_indices),worker_items,window_savings});
    }
    void Report(){
        if(SourcePort::CityTailTrial()){
            // The trace is larger than a journal page. Flush once after timing
            // has stopped so reporting cannot overwrite the startup metadata.
            Dbg_Assert(SourcePort::CheckpointDiagnosticLog());
            ReportTail();return;
        }
        if(SourcePort::CompareFrameOverlap())ReportPresentations();
        for(unsigned mask=0;mask<samples.size();++mask){
            auto& rows=samples[mask];if(rows.empty())continue;
            std::sort(rows.begin(),rows.end(),[](const auto& a,const auto& b){return a.us<b.us;});
            uint64 total=0,upload=0,submit=0,pose=0,loads=0,evictions=0,draws=0,reused=0,groups=0,fx=0,wet=0,music=0,blocks=0;
            unsigned late=0,peak_loads=0;
            uint64 strips=0,saved_indices=0,worker_items=0;unsigned worker_frames=0,window_calls=0;
            for(const auto& r:rows){
                total+=r.us;upload+=r.upload;submit+=r.submit;pose+=r.pose;loads+=r.loads;evictions+=r.evictions;
                draws+=r.draws;reused+=r.reused;groups+=r.groups;fx+=r.fx;wet+=r.wet;music+=r.music;blocks+=r.blocks;
                window_calls+=r.window_savings;
                worker_items+=r.worker_items;worker_frames+=r.worker_items!=0;
                strips+=r.strip_runs;saved_indices+=r.saved_indices;
                peak_loads=std::max(peak_loads,r.loads);
                late+=r.us>33333;
            }
            const unsigned n=rows.size();
            auto percentile=[&](unsigned p){return rows[(n*p+99)/100-1].us;};
            if(SourcePort::CompareCityCpu())
                SourcePort::Log("CITY_CPU mask=%u frames=%u geometry_us=%llu commands_us=%llu",mask,n,
                    (unsigned long long)geometry_us[mask],(unsigned long long)command_us[mask]);
            if(SourcePort::CompareManhattanFrame()||SourcePort::CompareCityCpu()){
                SourcePort::Log("FRAME_SORT mask=%u worker_frames=%u worker_items=%llu window_calls=%u",mask,worker_frames,worker_items,window_calls);
                for(unsigned first=0;first<n;first+=24){
                    char times[288]{};std::size_t used=0;
                    for(unsigned k=first;k<std::min(n,first+24);++k)
                        used+=std::snprintf(times+used,sizeof(times)-used," %u",rows[k].us);
                    SourcePort::Log("FRAME_TIMES mask=%u%s",mask,times);
                }
            }
            SourcePort::Log("TURN_RESULT mask=%u frames=%u total_us=%llu p50=%u p95=%u p99=%u max=%u late=%u upload_us=%llu submit_us=%llu pose_us=%llu loads=%llu evictions=%llu draws=%llu reused=%llu groups=%llu fx_us=%llu wet_us=%llu music_us=%llu audio_blocks=%llu peak_loads=%u strip_runs=%llu saved_indices=%llu",
                mask,n,total,percentile(50),percentile(95),percentile(99),rows.back().us,late,upload,submit,pose,loads,evictions,draws,reused,groups,fx,wet,music,blocks,peak_loads,strips,saved_indices);
        }
    }
};
struct RouteProfile {
    static constexpr unsigned window_size=30;
    uint32 scene=0;
    unsigned frames=0, late=0, early_frames=0, skin_draws=0;
    uint64 previous_tick=0, previous_vblank=0, elapsed=0, window_sum=0, worst_window=0;
    uint64 geometry=0, pose=0, upload=0, ui=0, submit=0, max_period=0;
    uint64 draw_calls=0,world_packets=0,source_batches=0,triangle_elements=0;
    uint64 static_hits=0,static_uploads=0,static_evictions=0;
    // Five settings in mirrored nine-frame blocks. Rotate their order every
    // 90 frames so no setting always owns the first or last camera segment.
    bool compare_city=false;
    struct CityCase {uint64 us=0,uploads=0,prefix=0,samples=0,replays=0,early=0;unsigned frames=0;};
    std::array<CityCase,8> city_cases{};
    unsigned Options(unsigned step)const{
        if(!running||!compare_city||!step)return 7;
        constexpr unsigned options[]={0,1,2,4,7};
        const unsigned block=(step-1)/9,slot=block%10;
        return options[((slot<5?slot:9-slot)+block/10)%5];
    }
    unsigned max_uploads=0;
    uint64 prefix_hits=0,ped_samples=0,ped_replays=0,ped_visible=0,ped_far=0;
    struct RouteView {unsigned step=0; float position[3]{},backward[3]{};};
    static constexpr unsigned view_interval=180;
    std::array<RouteView,(SourcePort::PerformanceRouteLength+view_interval-1)/view_interval> views{};
    std::array<uint64,window_size> window{};
    std::array<unsigned,251> periods{};
    SourceGraphicsWait waits{};
    bool running=false,stereo=false;

    std::unique_ptr<VancouverTrial> ambient;
    std::unique_ptr<TurnTrial> turn;
    void Begin(uint32 level,bool has_stereo) {
        *this={};
        scene=level;
        compare_city=SourcePort::CompareCityOptions();
        if(level==Crc::GenerateCRCFromString("VC")&&SourcePort::CompareVancouverAmbient()){
            SourcePort::NativeHeapScope storage;
            ambient=std::make_unique<VancouverTrial>();
            ambient->samples.reserve(SourcePort::PerformanceRouteLength);
        }
        const auto* trial_city=SourcePort::DenseDrawScene();
        if((trial_city && level==Crc::GenerateCRCFromString(trial_city))||
           (level==Crc::GenerateCRCFromString("RU")&&SourcePort::MoscowTurnTrial())||
           (level==Crc::GenerateCRCFromString("NY")&&SourcePort::ManhattanTurnTrial())){
            SourcePort::NativeHeapScope storage;
            turn=std::make_unique<TurnTrial>();
            if(SourcePort::CityTailTrial())turn->InitTail();
        }
        stereo=has_stereo;
        running=true;
        previous_tick=source_clock_now();
        previous_vblank=Tmr::GetVblanks();
        SourcePort::StartPerformanceRoute();
        SourcePort::Log("PERF_ROUTE_BEGIN scene=%08x eyes=%u",scene,stereo?2:1);
    }
    void SampleView(unsigned step,const SourcePort::WorldView& view) {
        if(!step||step>SourcePort::PerformanceRouteLength||(step-1)%view_interval)return;
        auto& sample=views[(step-1)/view_interval];
        sample.step=step;
        for(unsigned axis=0;axis<3;++axis){
            sample.position[axis]=view.position[axis];
            sample.backward[axis]=view.axes[Z][axis];
        }
    }
    void Record(uint64 geometry_ticks,uint64 pose_ticks,uint64 upload_ticks,uint64 ui_ticks,uint64 submit_ticks,
                unsigned skin_count,std::size_t early_packets,unsigned batches,const SourcePort::WorldResidencyStats& cache,unsigned elements,
                uint64 effects_ticks,const SourcePort::AmbientEffectCounts& fx,const SourcePort::WorldDetailStats& detail) {
        const auto now=source_clock_now(), vblank=Tmr::GetVblanks();
        const auto period=now-previous_tick;
        const unsigned step=SourcePort::PerformanceRouteStep();
        if(turn&&step)turn->Record(step,unsigned(frame_us(period)),unsigned(frame_us(geometry_ticks)),unsigned(frame_us(upload_ticks)),
            unsigned(frame_us(submit_ticks)),unsigned(frame_us(pose_ticks)),unsigned(frame_us(effects_ticks)),cache,detail.shared_positions,detail.worker_items);
        if(ambient&&VancouverTrial::Measured(step))
            ambient->samples.push_back({step,unsigned(frame_us(period)),unsigned(frame_us(effects_ticks)),source_graphics_frame_draw_calls(),elements,fx});
        if(compare_city&&step&&(step-1)%9>=2){
            auto& c=city_cases[Options(step)];
            ++c.frames;c.us+=frame_us(period);c.uploads+=cache.uploads;c.prefix+=cache.prefix_hits;
            c.samples+=detail.ped_samples;c.replays+=detail.ped_replays;c.early+=early_packets!=0;
        }
        late+=(vblank-previous_vblank>2);
        previous_tick=now;
        previous_vblank=vblank;
        elapsed+=period;
        max_period=std::max(max_period,period);
        ++periods[std::min<unsigned long long>(periods.size()-1,frame_us(period)/1000)];
        const auto slot=frames%window_size;
        window_sum+=period;
        window_sum-=window[slot];
        window[slot]=period;
        ++frames;
        early_frames+=early_packets>0;
        skin_draws+=skin_count;
        draw_calls+=source_graphics_frame_draw_calls();
        source_batches+=batches;
        world_packets+=cache.draws;
        static_hits+=cache.hits;
        static_uploads+=cache.uploads;prefix_hits+=cache.prefix_hits;
        ped_visible+=detail.ped_visible;ped_far+=detail.ped_far;
        ped_samples+=detail.ped_samples;ped_replays+=detail.ped_replays;
        static_evictions+=cache.evictions;
        max_uploads=std::max(max_uploads,unsigned(cache.uploads));
        triangle_elements+=elements;
        if(frames>=window_size)worst_window=std::max(worst_window,window_sum);
        geometry+=geometry_ticks;
        pose+=pose_ticks;
        upload+=upload_ticks;
        ui+=ui_ticks;
        submit+=submit_ticks;
        const auto wait=source_graphics_frame_wait();
        waits.fill+=wait.fill;
        waits.draw+=wait.draw;
        waits.transfer+=wait.transfer;
        waits.swap+=wait.swap;
    }
    unsigned Percentile(unsigned percent) const {
        unsigned target=(frames*percent+99)/100;
        for(unsigned ms=0;ms<periods.size();++ms) {
            if(target<=periods[ms])return ms;
            target-=periods[ms];
        }
        return periods.size()-1;
    }
    void Finish(bool complete) {
        if(!running)return;
        // An interrupted stereo route may have uploads for an unfinished frame.
        if(turn && (complete || !SourcePort::CityTailTrial()))turn->Report();
        if(frames) SourcePort::Log("PERF_ROUTE scene=%08x eyes=%u complete=%u frames=%u elapsed_us=%llu p50_ms=%u p99_ms=%u max_us=%llu worst_30_us=%llu late_slots=%u geometry_us=%llu pose_us=%llu upload_us=%llu ui_us=%llu submit_us=%llu fill_us=%llu draw_wait_us=%llu transfer_us=%llu swap_us=%llu skin_draws=%u early_frames=%u",
            scene,stereo?2:1,unsigned(complete),frames,frame_us(elapsed),Percentile(50),Percentile(99),frame_us(max_period),frame_us(worst_window),late,
            frame_us(geometry)/frames,frame_us(pose)/frames,frame_us(upload)/frames,frame_us(ui)/frames,frame_us(submit)/frames,
            frame_us(waits.fill)/frames,frame_us(waits.draw)/frames,frame_us(waits.transfer)/frames,frame_us(waits.swap)/frames,
            skin_draws,early_frames);
        if(frames){
            for(unsigned i=0;i<city_cases.size();++i){
                const auto& c=city_cases[i];
                if(c.frames)SourcePort::Log("PERF_CITY_CASE scene=%08x mask=%u frames=%u elapsed_us=%llu uploads=%llu prefix=%llu samples=%llu replays=%llu early=%llu",
                    scene,i,c.frames,c.us,c.uploads,c.prefix,c.samples,c.replays,c.early);
            }
            SourcePort::Log("PERF_CITY_OPT scene=%08x prefix_hits=%llu ped_visible=%llu ped_far=%llu ped_samples=%llu ped_replays=%llu early_frames=%u",scene,prefix_hits,ped_visible,ped_far,ped_samples,ped_replays,early_frames);
            SourcePort::Log("PERF_ROUTE_WORK scene=%08x eyes=%u frames=%u draw_calls=%llu world_packets=%llu source_batches=%llu triangle_elements=%llu",
                scene,stereo?2:1,frames,draw_calls,world_packets,source_batches,triangle_elements);
            SourcePort::Log("PERF_ROUTE_CACHE scene=%08x frames=%u static_hits=%llu static_uploads=%llu static_evictions=%llu max_frame_uploads=%u",
                scene,frames,static_hits,static_uploads,static_evictions,max_uploads);
            for(const auto& view:views)if(view.step)
                SourcePort::Log("PERF_ROUTE_VIEW step=%u x=%.1f y=%.1f z=%.1f back_x=%.4f back_y=%.4f back_z=%.4f",
                    view.step,view.position[0],view.position[1],view.position[2],view.backward[0],view.backward[1],view.backward[2]);
        }
        if(ambient&&complete)ambient->Report();
        running=false;
        SourcePort::StopPerformanceRoute();
        SourcePort::RequestDiagnosticCheckpoint();
    }
};
#endif
struct FrameProfile {
    enum Phase {Shadow,Logic,Geometry,Projection,Effects,Upload,UI,Submit,Count};
    uint64 start=0,mark=0,previous_end=0,gap=0,ticks[Count]{};
    unsigned frame=0,batches=0,vertices=0,elements=0,large_frames=0,occluded_meshes=0,occluded_triangles=0,grouped_draws_saved=0;
    float far_clip=0;
    Mth::Vector camera_position;
    SourcePort::WorldDetailStats detail;
    SourcePort::WorldResidencyStats resident;
    SourcePort::AmbientEffectCounts ambient;
    void Begin(){auto now=source_clock_now();gap=previous_end?now-previous_end:0;start=mark=now;std::fill_n(ticks,Count,0);batches=vertices=elements=occluded_meshes=occluded_triangles=grouped_draws_saved=0;far_clip=0;detail={};resident={};ambient={};}
    void End(Phase phase){auto now=source_clock_now();ticks[phase]+=now-mark;mark=now;}
    void Report(float slider){
        auto end=source_clock_now();previous_end=end;++frame;
        // Bounded controller-owned measurements; no per-frame heap/file owner.
        const bool stalled=end-start+gap>=source_clock_frequency()/4;
        if(!stalled&&frame>4&&frame%32&&!(batches>=128&&large_frames++<8))return;
        auto us=[](uint64 ticks){return (unsigned long long)SourcePort::ScaleClockTicks(ticks,source_clock_frequency(),1000000);};
        auto& memory=Mem::Manager::sHandle();auto* bottom=memory.BottomUpHeap();auto* top=memory.TopDownHeap();SourceGraphicsStats gpu{};
        int stats=source_graphics_stats(&gpu);
        SourcePort::ReportLogicTiming(frame,stalled);
        if(detail.local_parts)
            SourcePort::Log("LOCAL_SKATER_DRAW n=%u parts=%u triangles=%u arrays=%u",frame,detail.local_parts,detail.local_triangles,detail.local_array_parts);
        if(occluded_meshes)SourcePort::Log("OCCLUSION n=%u meshes=%u triangles=%u",frame,occluded_meshes,occluded_triangles);
        if(detail.meshes)SourcePort::Log("DISTANT_DETAIL n=%u meshes=%u triangles=%u",frame,detail.meshes,detail.triangles);
        if(detail.flat_meshes)SourcePort::Log("WORLD_FLAT n=%u opaque_meshes=%u",frame,detail.flat_meshes);
        if(detail.lod_meshes)SourcePort::Log("WORLD_LOD n=%u meshes=%u triangles_saved=%u",
            frame,detail.lod_meshes,detail.lod_triangles_saved);
        if(detail.partition_skipped)SourcePort::Log("WORLD_CELLS n=%u sectors_skipped=%u",frame,detail.partition_skipped);
        if(detail.distant_prop_sectors)SourcePort::Log("CITY_DETAIL n=%u sectors=%u",frame,detail.distant_prop_sectors);
        if(detail.range_meshes)SourcePort::Log("WORLD_PROP_RANGE n=%u meshes=%u triangles=%u",frame,detail.range_meshes,detail.range_triangles);
        if(detail.backface_meshes)SourcePort::Log("WORLD_BACKFACES n=%u meshes=%u triangles=%u",frame,detail.backface_meshes,detail.backface_triangles);
        if(detail.occluded_sectors)SourcePort::Log("WORLD_CELL_OCCLUSION n=%u sectors=%u",frame,detail.occluded_sectors);
        if(detail.material_meshes)SourcePort::Log("WORLD_MATERIALS n=%u meshes=%u groups=%u",frame,detail.material_meshes,detail.material_groups);
        SourcePort::Log("GEOMETRY_WORK n=%u gather_us=%llu sort_us=%llu coalesce_us=%llu group_us=%llu pose_us=%llu static_budget=%zu",
            frame,us(detail.gather_ticks),us(detail.sort_ticks),us(detail.coalesce_ticks),us(detail.group_ticks),us(detail.pose_ticks),resident.budget);
        if(stalled||frame<=4||frame%128==0) {
            SourcePort::Log("HEAP_BLOCKS n=%u bottom_max=%d top_max=%d",frame,bottom->LargestFreeBlock(),top->LargestFreeBlock());
            SourcePort::ReportOldConsoleHeap();
        }
        if(far_clip>0&&source_application_os_is_old_3ds())
            SourcePort::Log("WORLD_CAMERA n=%u x=%.0f y=%.0f z=%.0f",frame,camera_position[X],camera_position[Y],camera_position[Z]);
        if(detail.ped_samples||detail.ped_replays||resident.prefix_hits)
            SourcePort::Log("CITY_OPT n=%u prefix_hits=%zu ped_samples=%u ped_replays=%u",frame,resident.prefix_hits,detail.ped_samples,detail.ped_replays);
        if(grouped_draws_saved)SourcePort::Log("DRAW_GROUP n=%u screen_disjoint_saved=%u",frame,grouped_draws_saved);
        if(!stats&&gpu.local_vertex_bindings>gpu.vertex_bindings)
            SourcePort::Log("GPU_BINDINGS n=%u actual=%u local_base=%u",frame,gpu.vertex_bindings,gpu.local_vertex_bindings);
        if(!stats&&gpu.rgba8_texture_bytes>gpu.texture_bytes)
            SourcePort::Log("GPU_TEXTURES n=%u actual=%u rgba8=%u",frame,gpu.texture_bytes,gpu.rgba8_texture_bytes);
        if(!stats&&gpu.mip_textures)
            SourcePort::Log("WORLD_MIPS n=%u textures=%u extra_bytes=%u",frame,gpu.mip_textures,gpu.mip_bytes);
        if(!stats&&(gpu.etc1_textures||gpu.etc1a4_textures))
            SourcePort::Log("TEXTURE_ETC n=%u etc1=%u etc1_bytes=%u etc1a4=%u etc1a4_bytes=%u",
                frame,gpu.etc1_textures,gpu.etc1_bytes,gpu.etc1a4_textures,gpu.etc1a4_bytes);
        if(!stats&&gpu.gpu_complete_frame_us)
            SourcePort::Log("GPU_FRAME n=%u previous_frame_queue_us=%u",frame,gpu.gpu_complete_frame_us);
        if(!stats && (gpu.framebuffer_barriers || gpu.texture_barriers))
            SourcePort::Log("PICA_BARRIERS n=%u framebuffer=%u texture=%u", frame,
                gpu.framebuffer_barriers, gpu.texture_barriers);
        if(!stats)
            SourcePort::Log("DRAW_WORK n=%u draws=%u clip_updates=%u stereo_planned=%u offset_binds=%u slider=%.3f iod=%.3f",
                frame,gpu.draw_calls,gpu.clip_updates,gpu.planned_packets,gpu.offset_bindings,slider,source_stereo_iod(slider));
        SourcePort::Log("FRAME n=%u total_us=%llu gap_us=%llu shadow_us=%llu logic_us=%llu geometry_us=%llu projection_us=%llu effects_us=%llu upload_us=%llu ui_us=%llu submit_us=%llu batches=%u vertices=%u triangle_vertices=%u bottom=%d top=%d region_free=%d gpu_vertices=%u gpu_textures=%u gpu_stats=%d gpu_chunks=%u gpu_cmd_peak=%u gpu_linear_free=%u gpu_vram_free=%u static_bytes=%u static_meshes=%u static_hits=%u static_uploads=%u static_evictions=%u streamed_meshes=%u world_packets=%u stream_vertices=%u stream_uploads=%u indexed_meshes=%u static_indexed_runs=%u stream_indices=%u far_clip=%.0f eyes=%u gpu_wait_us=%llu gpu_previous_draw_us=%u",
            frame,us(end-start),us(gap),us(ticks[Shadow]),us(ticks[Logic]),us(ticks[Geometry]),us(ticks[Projection]),us(ticks[Effects]),us(ticks[Upload]),us(ticks[UI]),us(ticks[Submit]),batches,vertices,elements,bottom->mUsedMem.m_count,top->mUsedMem.m_count,bottom->ParentRegion()->MemAvailable(),gpu.vertex_bytes,gpu.texture_bytes,stats,gpu.command_recycles,gpu.command_peak_words,gpu.linear_free,gpu.vram_free,unsigned(resident.bytes),unsigned(resident.meshes),unsigned(resident.hits),unsigned(resident.uploads),unsigned(resident.evictions),unsigned(resident.streamed),unsigned(resident.draws),unsigned(resident.stream_vertices),unsigned(resident.stream_uploads),unsigned(resident.indexed_meshes),unsigned(resident.static_indexed_runs),unsigned(resident.stream_indices),far_clip,gpu.eyes,us(gpu.wait_ticks),gpu.gpu_previous_draw_us);
    }
};
struct Renderer {
    SourcePort::WorldMeshRetention mesh_retention{4*1024*1024};
    SourcePort::WorldMeshRetention old_mesh_retention{1536*1024};
    std::vector<std::unique_ptr<SourcePort::NativeWorldBatch>> worlds;
    std::vector<SourcePort::WorldBatch> batches;
    SourcePort::WorldOcclusion occlusion;
    std::unique_ptr<SourcePort::WorldOcclusion> subway_tiles;
    SourcePort::NativeUIBatch ui;std::vector<SourceDrawPacket> packets;
    bool frame=false,letterbox=false;
    float stereo=0;
    bool reported_local_frame=false;
    FrameProfile profile;
#ifdef __3DS__
    RouteProfile route;
    std::unique_ptr<SourceFrameWorker,decltype(&source_frame_worker_destroy)> sort_worker{nullptr,source_frame_worker_destroy};
    bool tried_sort_worker=false;
    uint32 benchmark_scene=0;
    bool watch_moscow=false,vancouver_early=false,route_started=false;
    uint64 moscow_checkpoint=0;
    unsigned moscow_peak_geometry=0,moscow_peak_lists=0,moscow_peak_words=0,
        moscow_peak_draws=0,moscow_peak_elements=0;
#endif
};
std::unique_ptr<Renderer> renderer;
bool old_slam_city(){
    if(!source_application_os_is_old_3ds())return false;
    static const auto slam=Crc::GenerateCRCFromString("SJ");
    return Nx::CEngine::sGetScene(slam)!=nullptr;
}
SourcePort::WorldView viewport(Nx::CViewport* port,unsigned index){
    auto* camera=port->GetCamera();Dbg_Assert(camera);SourcePort::WorldView view;view.axes=camera->GetMatrix();view.position=camera->GetPos();view.hfov=camera->GetAdjustedHFOV();
    view.aspect=port->GetAspectRatio();view.near_clip=camera->GetNearClipPlane();view.far_clip=camera->GetFarClipPlane();view.viewport=index;
    view.performance=source_render_options()->performance;
    view.x=std::clamp(int(port->GetOriginX()*400),0,399);view.y=std::clamp(int(port->GetOriginY()*240),0,239);
    view.width=std::clamp(int(port->GetWidth()*400),1,400-int(view.x));view.height=std::clamp(int(port->GetHeight()*240),1,240-int(view.y));
    return view; // original letterboxing overlays bars; it does not squeeze the world viewport
}
void letterbox(std::vector<SourcePort::UIQuad>& quads){
    for(float top:{0.f,392.f}){SourcePort::UIQuad q;q.priority=1e9f;SourceRenderVertex a{0,top,0,0,0,0,255,0,0},b=a,c=a,d=a;b.y+=56;c.y+=56;c.x=640;d.x=640;q.vertices={a,b,c,a,c,d};quads.push_back(q);}
}
}
namespace SourcePort {
bool WorldRendererReady(){Dbg_Assert(source_thread_is_controller());return renderer!=nullptr;}
bool WorldRendererFrameOpen(){Dbg_Assert(source_thread_is_controller());return renderer&&renderer->frame;}
void OpenWorldRenderer(){Dbg_Assert(source_thread_is_controller()&&GraphicsReady()&&!renderer);renderer=std::make_unique<Renderer>();
    const auto* p=source_render_options();Log("RENDER performance=%d detailed_shadows=%d blur=%d secondary_passes=%d dynamic_lighting=%d texture_limit=%u menu_size=400x240 ui_size=400x240 far_clip=original_camera",p->performance,p->detailed_shadows,p->motion_blur,p->secondary_passes,p->dynamic_lighting,p->texture_limit);}
void ReleaseWorldSceneBuffers(){
    Dbg_Assert(source_thread_is_controller());
    if(!renderer)return;
    // Scene changes can occur after the current GPU packets were prepared.
    // Their resident owners must survive until submit, but the optional CPU
    // retention must release its references before the next menu allocates.
    renderer->mesh_retention.Clear();
    renderer->old_mesh_retention.Clear();
    if(renderer->frame&&!renderer->packets.empty())return;
    renderer->packets.clear();
    // Drop the batches and their owners before the next scene, but reuse the
    // Old 3DS native allocation: menu images can fragment the freed block
    // before the very first frontend frame tries to reserve it again.
    if(source_application_os_is_old_3ds()) renderer->batches.clear();
    else decltype(renderer->batches){}.swap(renderer->batches);
    renderer->worlds.clear();
    renderer->reported_local_frame=false;
#ifdef __3DS__
    renderer->route.Finish(false);
    renderer->route_started=false;
    renderer->moscow_checkpoint=0;
    renderer->moscow_peak_geometry=renderer->moscow_peak_lists=renderer->moscow_peak_words=
        renderer->moscow_peak_draws=renderer->moscow_peak_elements=0;
#endif
}
void CloseWorldRenderer(){Dbg_Assert(source_thread_is_controller()&&renderer&&!renderer->frame);Dbg_Assert(source_graphics_wait()==0);renderer.reset();ResetTextureCacheIndex();}
}
namespace Nx {
void CEngine::s_plat_pre_render(){
    Dbg_Assert(SourcePort::WorldRendererReady()&&SourcePort::GraphicsReady()&&!renderer->frame);
    SourcePort::MarkDiagnosticFrame(renderer->profile.frame+1,SourcePort::DiagnosticFramePhase::Logic);
#ifdef __3DS__
    Dbg_Assert(source_graphics_overlap_phase(0)==0);
    SourcePort::LoadStartupSaveWhenReady();
#endif
    renderer->profile.Begin();source_graphics_reset_frame_timing();SourcePort::RootHeapScope scratch(SourcePort::RootHeapDirection::TopDown);if(source_render_options()->detailed_shadows)SourcePort::RenderOriginalShadowTargets(Tmr::GetTime());renderer->packets.clear();renderer->frame=true;renderer->profile.End(FrameProfile::Shadow);auto next=renderer->profile.frame+1;SourcePort::BeginLogicTiming(next<=4||next%32==0||(SourcePort::MoscowTurnTrial()&&SourcePort::PerformanceRouteStep()));
}
void CEngine::s_plat_render_world(){
    Dbg_Assert(renderer&&renderer->frame);
    Dbg_Assert(source_graphics_overlap_phase(1)==0);
    uint32 now=Tmr::GetTime();int count=CViewportManager::sGetNumActiveViewports();
    SourcePort::RootHeapScope scratch(SourcePort::RootHeapDirection::TopDown);
    SourcePort::EndLogicTiming();
    renderer->profile.End(FrameProfile::Logic);
    SourcePort::MarkDiagnosticFrame(renderer->profile.frame+1,SourcePort::DiagnosticFramePhase::Geometry);
    if(renderer->worlds.size()>unsigned(count))renderer->worlds.resize(count);
    while(renderer->worlds.size()<unsigned(count))renderer->worlds.push_back(std::make_unique<SourcePort::NativeWorldBatch>());
    renderer->stereo=source_graphics_slider();Dbg_Assert(std::isfinite(renderer->stereo)&&renderer->stereo>=0&&renderer->stereo<=1);
    const Nx::CModel* local_model=nullptr;
    bool local_arrays=false;
    bool strip_city=false, city_stereo=false;
    bool level_dense_walls=false, trial_dense_walls=false;
    const bool full_old=SourcePort::FullOldFreeSkate();
    const bool old_arena=old_slam_city();
#ifdef __3DS__
    bool vancouver=sGetScene(Crc::GenerateCRCFromString("VC"))!=nullptr;
    const auto options=renderer->route.Options(SourcePort::PerformanceRouteStep());
    renderer->watch_moscow=false;
    renderer->vancouver_early=false;
    renderer->benchmark_scene=0;
    auto* game=Mdl::Skate::Instance();
    const bool old_gameplay=count==1 && SourcePort::OldFreeSkate() && !game->GetGameMode()->IsFrontEnd();
    if(old_gameplay){
        level_dense_walls=vancouver || sGetScene(Crc::GenerateCRCFromString("HI")) || sGetScene(Crc::GenerateCRCFromString("NY"));
        static const auto moscow=Crc::GenerateCRCFromString("RU");
        renderer->watch_moscow=sGetScene(moscow)!=nullptr || old_arena;
        if(auto* skater=game->GetLocalSkater())
            if(auto* component=GetModelComponentFromObject(skater))local_model=component->GetModel();
    }
    if(source_application_os_is_new_3ds()){
        auto* skate=Mdl::Skate::Instance();
        if(!skate->GetGameMode()->IsFrontEnd()){
            if(auto* skater=skate->GetLocalSkater())
                if(auto* component=GetModelComponentFromObject(skater)) local_model=component->GetModel();
            static const auto moscow=Crc::GenerateCRCFromString("RU");
            local_arrays=sGetScene(moscow)!=nullptr;
            static const auto manhattan=Crc::GenerateCRCFromString("NY");
            strip_city=count==1&&(local_arrays||sGetScene(manhattan));
            city_stereo=strip_city&&renderer->stereo>0;
            if(count==1 && renderer->stereo>0 && !strip_city){
                static const auto hawaii=Crc::GenerateCRCFromString("HI");
                level_dense_walls=vancouver || sGetScene(hawaii)!=nullptr;
            }
            renderer->vancouver_early=vancouver && count==1 && (options&1);
            renderer->watch_moscow=local_arrays || vancouver ||
                sGetScene(Crc::GenerateCRCFromString("SE"))!=nullptr;
            if(local_model&&count==1&&SourcePort::PerformanceRouteEnabled()) {
                const auto* trial_city=SourcePort::DenseDrawScene();
                if(trial_city && sGetScene(Crc::GenerateCRCFromString(trial_city))){
                    renderer->benchmark_scene=Crc::GenerateCRCFromString(trial_city);
                    trial_dense_walls=renderer->stereo>0;
                }else if(local_arrays)renderer->benchmark_scene=moscow;
                else for(const auto* name:{"NY","SC2","VN","VC","SE"}) {
                    const auto key=Crc::GenerateCRCFromString(name);
                    if(sGetScene(key)){renderer->benchmark_scene=key;break;}
                }
            }
        }
    }
#endif
    for(int i=0;i<count;++i){auto* port=CViewportManager::sGetActiveViewport(i);if(!port||!port->GetCamera())continue;auto view=viewport(port,i);
        if(i==0){renderer->profile.far_clip=view.far_clip;renderer->profile.camera_position=view.position;}
#ifdef __3DS__
        if(i==0 && renderer->route.running && renderer->route.turn){
            const auto step=SourcePort::PerformanceRouteStep();
            if(step){
                if(step==1 || (!SourcePort::CityTailTrial() && (step-1)%TurnTrial::block==0))
                    renderer->worlds[i]->Release();
                if(SourcePort::CityTailTrial())view.upload_trace=&renderer->route.turn->uploaded_runs;
                // Adjacent, untimed game-camera captures exercise the visible
                // player before a long comparison on the scripted city turn.
                if(SourcePort::CompareStereoCityTurns()&&(step==4||step==5))
                    Gfx::Manager::Instance()->ScreenShot(step==4?"skater_cpu":"skater_gpu");
                else renderer->route.turn->Camera(view,step,local_arrays);
                if(SourcePort::CompareManhattanFrame() && step<=290 && (step-1)%90==19){
                    static const char* names[]={"ny_control","ny_groups","ny_core","ny_both"};
                    Gfx::Manager::Instance()->ScreenShot(names[SourcePort::ManhattanFrameOptions(step)]);
                }else if(!SourcePort::CompareManhattanFrame()&&SourcePort::CompareStereoCityTurns()&&(step==20||step==110))
                    Gfx::Manager::Instance()->ScreenShot(step==20?"turn_before":"turn_after");
            }
        }
        if(vancouver){
            view.hide_vancouver_ambient=!full_old&&SourcePort::HideVancouverAmbient();
            if(full_old)view.ambient_counts=&renderer->profile.ambient;
            auto& route=renderer->route;
            if(route.running&&route.ambient&&i==0){
                const auto step=SourcePort::PerformanceRouteStep();
                if(step&&step<=SourcePort::PerformanceRouteLength){
                    view.hide_vancouver_ambient=VancouverTrial::Hidden(step);
                    view.ambient_counts=&renderer->profile.ambient;
                    if(step>VancouverTrial::fountain_start)VancouverTrial::FountainView(view);
                }
            }
        }
        if(i==0&&renderer->route.running)renderer->route.SampleView(SourcePort::PerformanceRouteStep(),view);
#endif
        auto& batches=renderer->batches;
        if (source_application_os_is_old_3ds() && !batches.capacity()) {
            SourcePort::NativeHeapScope storage;
            batches.reserve(1400);
        }
        auto& occlusion=renderer->occlusion;
        bool lite=false;
#ifdef __3DS__
        lite=SourcePort::ReducedNewScenery() && count==1 && local_model &&
             !game->GetGameMode()->IsFrontEnd() && view.performance;
#endif
        const bool fast_city=city_stereo && SourcePort::UseOptimizedFramePath(SourcePort::PerformanceRouteStep());
        view.use_source_strips=city_stereo&&SourcePort::SourceStripsEnabled(SourcePort::PerformanceRouteStep());
        view.prepare_source_strips=strip_city&&(SourcePort::CompareSourceStrips()||SourcePort::SourceStripsEnabled(0));
        bool old_skate=false;
#ifdef __3DS__
        old_skate=old_gameplay && local_model && view.performance;
#endif
        source_graphics_fast_index_commands(fast_city || old_skate || lite);
        view.refine_static_leaves=old_skate || lite || (fast_city && SourcePort::CityCpuFast(SourcePort::PerformanceRouteStep()));
        // Both city turns revisit still-owned geometry after more than 120 frames.
        // Leave pressure eviction and the two memory reserves active.
        view.keep_turn_buffers=(fast_city || lite) && SourcePort::KeepTurnBuffers();
        // Moscow uses the same CPU gather, with its existing GPU submission path.
        source_graphics_city_cpu(view.refine_static_leaves && !local_arrays,SourcePort::CompareCityCpu());
        // Citro3D's tilted projection has a horizontal view-space translation
        // of (iod / 2) * tan(hfov / 2). Use the same stereo sample as submit.
        const float eye_shift=.5f*source_stereo_iod(renderer->stereo)*std::tan(view.hfov*float(Mth::PI)/360.f);
        view.stereo_eye_shift=eye_shift;
        const bool level_walls=level_dense_walls || (fast_city && !local_arrays);
        const bool use_walls=(level_walls || trial_dense_walls) && SourcePort::UseDenseWalls(level_walls,SourcePort::PerformanceRouteStep());
        const auto* wall_direction=use_walls ? &view.axes[Z] : nullptr;
        const auto extra_walls=occlusion.Prepare(view.position,view.axes[X],i,eye_shift,wall_direction);
        view.occlusion=&occlusion;
#ifdef __3DS__
        if(view.upload_trace){
            auto& trial=*renderer->route.turn;
            trial.extra_walls=extra_walls;
            trial.walls_enabled=use_walls;
            // An empty volume set bypasses wall culling while keeping the
            // same frustum, LOD and the hardware depth test for reference images.
            if(trial.reference_visibility)view.occlusion=trial.reference_visibility.get();
        }
#else
        (void)extra_walls;
#endif
        if(view.performance){
            const bool old_console = source_application_os_is_old_3ds();
            if(!old_console&&SourcePort::CpuMeshCacheEnabled())view.mesh_retention=&renderer->mesh_retention;
            view.direct_partition_gather=!old_console || old_skate;
            // Reuse the proven two-eye conservative bounds in mono, too.
            // Full resolution and camera distance are unchanged.
            view.backface_static=true;
            view.occlude_static_cells=true;
            view.static_detail_pixels=old_console ? 8.f : 6.f;
            if(!old_console)view.static_prop_radius=4000.f;
            view.small_props_only=true;
            if(city_stereo)view.city_prop_radius=3500.f;
            if(fast_city){
                view.prune_occluders=true;
                view.city_stereo_fast=true;
                view.static_prop_radius=1600.f;
                view.city_prop_radius=1500.f;
                view.static_detail_pixels=12.f;
            }
            view.reclaim_cold_topology=old_console;
            view.static_lod_pixels=2.5f;
            view.static_lod_min_distance=1350.f;
            if(fast_city){view.static_lod_pixels=4.f;view.static_lod_min_distance=900.f;}
            // Use existing seam-checked reduced meshes, keeping the draw radius
            // and the per-eye viewport unchanged. Only the LOD threshold moves.
            if(fast_city && CITY_TEST(CITY_LOD)){view.static_lod_pixels=9.f;view.static_lod_min_distance=450.f;}
            view.local_model=local_model;
            view.local_arrays=local_arrays;
#ifdef __3DS__
            if(city_stereo&&!local_arrays){
                const unsigned frame_options=SourcePort::ManhattanFrameOptions(SourcePort::PerformanceRouteStep());
                view.wide_static_groups=(frame_options&1)!=0;
                if(frame_options&2){
                    if(!renderer->tried_sort_worker){
                        renderer->tried_sort_worker=true;
                        renderer->sort_worker.reset(source_frame_worker_create());
                        SourcePort::Log("FRAME_SORT_WORKER affinity=%d",renderer->sort_worker?source_frame_worker_core(renderer->sort_worker.get()):-1);
                    }
                    view.sort_worker=renderer->sort_worker.get();
                }
            }
            view.profile_pose=renderer->route.running||renderer->profile.frame<4||(renderer->profile.frame+1)%32==0;
            if(count==1&&local_model&&!old_console){
                const auto trial=SourcePort::TurnOptions(SourcePort::PerformanceRouteStep());
                view.defer_cold_runs=(local_arrays||fast_city)&&city_stereo&&(trial&SourcePort::CacheAdmission);
                view.group_opaque_disjoint=!fast_city&&city_stereo&&(trial&SourcePort::OpaqueGroups);
                view.reuse_pose_vertices=(trial&SourcePort::SharedPose)!=0;
            }
            if(count==1&&local_model){
                view.reuse_static_prefix=(options&2)&&(vancouver||city_stereo||local_arrays)&&SourcePort::ReuseStaticPrefix();
                view.distant_ped_poses=(options&4)&&SourcePort::DistantPedPoses();
                view.vancouver_early=renderer->vancouver_early;
            }
            view.gpu_skin=count==1&&(local_arrays||fast_city)&&SourcePort::GpuSkinningEnabled();
            view.test_player_skin=view.gpu_skin&&(fast_city||SourcePort::TestPlayerSkinning());
            if(old_skate){
                view.prune_occluders=true;
                view.reuse_pose_vertices=true;
                view.distant_ped_poses=full_old;
                view.gpu_skin=true;
                view.test_player_skin=true;
                view.old_player_lod=true;
                view.keep_turn_buffers=true;
                view.defer_cold_runs=true;
                view.reuse_static_prefix=SourcePort::ReuseStaticPrefix();
                view.local_arrays=sGetScene(Crc::GenerateCRCFromString("RU"))!=nullptr;
            }
            if(lite){
                view.reduced_new_scenery=true;
                view.prune_occluders=true;
                view.static_detail_pixels=36.f;
                view.static_lod_pixels=8.f;
                view.static_lod_min_distance=450.f;
                view.defer_cold_runs=true;
                view.reuse_static_prefix=SourcePort::ReuseStaticPrefix();
                view.distant_ped_poses=SourcePort::DistantPedPoses();
            }
            if(old_console && !game->GetGameMode()->IsFrontEnd()){
                // Both profiles keep the camera's authored clip planes. Only
                // the optional short profile adds the old radial cutoffs.
                const bool compact=source_input_compact_view();
                if(compact){
                    switch(game->m_requested_level){
                        case 0x09a44ec8: view.static_world_radius=3800.f; break; // Slam City Jam
                        case 0x0d0f0229: view.static_world_radius=1550.f; break; // Vancouver
                        case 0x7276630a: case 0x9db7727c: view.static_world_radius=1950.f; break; // NY, RU
                        case 0x399bd4e8: view.static_world_radius=2000.f; break; // Hawaii
                        case 0x8ca30405: case 0xa7ff414b: view.static_world_radius=2800.f; break; // School II, Hangar
                        default: view.static_world_radius=2200.f; break;
                    }
                    view.preserve_arena_landmarks=old_arena;
                    view.static_prop_radius=old_arena?1500.f:1150.f;
                }
                view.static_detail_pixels=old_skate&&!compact?36.f:16.f;
                view.static_lod_pixels=8.f;
                view.static_lod_min_distance=450.f;
                view.mesh_retention=&renderer->old_mesh_retention;
            }
#endif
            view.detail_stats=&renderer->profile.detail;
        }
        const bool material_sorted=SourcePort::GatherNativeWorld(view,now,batches,view.performance);
        // Slam City Jam is an indoor arena: keep its background black even if
        // a sky scene is present. Other levels retain their original sky.
        if (old_arena) {
            batches.erase(std::remove_if(batches.begin(),batches.end(),
                [](const auto& batch){return batch.sky;}),batches.end());
        }
#ifdef __3DS__
        if (old_gameplay && i==0 && (renderer->profile.frame+1)%128==0) {
            const auto sky_batches=std::count_if(batches.begin(),batches.end(),
                [](const auto& batch){return batch.sky;});
            SourcePort::Log("OLD_SKY arena=%d original_batches=%u view=%s world_radius=%.0f prop_radius=%.0f",old_arena,unsigned(sky_batches),
                source_input_compact_view()?"short":"original",view.static_world_radius,view.static_prop_radius);
        }
#endif
        if(strip_city&&!local_arrays&&view.performance&&view.position[Y]<0){
            if(!renderer->subway_tiles)renderer->subway_tiles=std::make_unique<SourcePort::WorldOcclusion>();
            renderer->profile.occluded_meshes+=renderer->subway_tiles->CullBehindSubwayTiles(view,batches);
        }
        renderer->profile.occluded_meshes+=occlusion.HiddenMeshes();
        renderer->profile.occluded_triangles+=occlusion.HiddenTriangles();
        renderer->profile.End(FrameProfile::Geometry);
        std::vector<SourcePort::WorldBatch> splats;if(source_render_options()->detailed_shadows)SourcePort::GatherOriginalProjectedShadows(view,now,splats);if(full_old||!source_application_os_is_old_3ds()){SourcePort::EffectRenderScope effects(view,splats);TextureSplatRender();}
        renderer->profile.End(FrameProfile::Projection);
        auto transparent=std::find_if(batches.begin(),batches.end(),[](const auto& b){return !b.sky&&!b.opaque;});
        std::size_t sorted_prefix=material_sorted?std::size_t(transparent-batches.begin()):0;
        batches.insert(transparent,std::make_move_iterator(splats.begin()),std::make_move_iterator(splats.end()));
        const auto before_effects=batches.size();
        if((full_old||!source_application_os_is_old_3ds()) && !SourcePort::OmitTurnEffects(SourcePort::PerformanceRouteStep())){
            SourcePort::EffectRenderScope effects(view,batches);
            ShatterRender();
            const auto legacy_begin=batches.size();
            render_particles();
            if(view.ambient_counts)for(auto j=legacy_begin;j<batches.size();++j)
                view.ambient_counts->legacy_elements+=unsigned(batches[j].ElementCount());
            Dbg_Assert(mp_particle_manager&&mp_weather);
            mp_particle_manager->RenderParticles();
            if((full_old||source_render_options()->atmospheric_effects)&&!view.hide_vancouver_ambient){
                const auto weather_begin=batches.size();
                mp_weather->Render();
                if(view.ambient_counts)for(auto j=weather_begin;j<batches.size();++j)
                    view.ambient_counts->weather_elements+=unsigned(batches[j].ElementCount());
            }
        }
#ifdef __3DS__
        if(old_gameplay && i==0 && (renderer->profile.frame+1)%128==0)
            SourcePort::Log("OLD_FREE_SKATE ambient=%s ped_parts=%u fx_batches=%u fountains=%u water_elements=%u",
                full_old?"full":"compact",renderer->profile.detail.ped_visible,unsigned(batches.size()-before_effects),
                renderer->profile.ambient.fountain_visible,renderer->profile.ambient.fountain_elements);
        if(view.upload_trace)renderer->route.turn->fx_batches=unsigned(batches.size()-before_effects);
#else
        (void)before_effects;
#endif
        renderer->profile.End(FrameProfile::Effects);if(view.performance){
            // Snapshot/Shatter retains complete original CPU data; omit its
            // environment layers only at presentation, together with world reflections.
            const auto environment=[](const auto& b){return b.environment;};
            const auto first=std::find_if(batches.begin(),batches.end(),environment);
            sorted_prefix=std::min(sorted_prefix,std::size_t(first-batches.begin()));
            batches.erase(std::remove_if(first,batches.end(),environment),batches.end());
            const auto coalesce_started=source_clock_now();
            SourcePort::CoalesceOpaqueWorldBatches(batches,sorted_prefix);
            const auto group_started=source_clock_now();
            unsigned saved=SourcePort::GroupScreenDisjointWorldBatches(view,batches,true,CITY_TEST(CITY_DENSE));
            const unsigned window_savings=view.wide_static_groups?SourcePort::GroupStaticMaterialWindows(view,batches):0;
            saved+=window_savings;
            renderer->profile.grouped_draws_saved+=saved;
#ifdef __3DS__
            if(renderer->route.turn){renderer->route.turn->saved_groups=saved;renderer->route.turn->window_savings=window_savings;}
#endif
            renderer->profile.detail.coalesce_ticks+=group_started-coalesce_started;
            renderer->profile.detail.group_ticks+=source_clock_now()-group_started;
        }
        renderer->profile.batches+=batches.size();
        for(const auto& b:batches){
            renderer->profile.vertices+=b.VertexCount();
            renderer->profile.elements+=b.ElementCount();
        }
        std::vector<SourceDrawPacket> additional_view;
        auto& packets=renderer->packets.empty()?renderer->packets:additional_view;
        SourcePort::MarkDiagnosticFrame(renderer->profile.frame+1,SourcePort::DiagnosticFramePhase::Upload);
        bool prepared=renderer->worlds[i]->Prepare(view,batches,packets);Dbg_MsgAssert(prepared,("Original world GPU upload failed errno=%d",errno));
        auto residency=renderer->worlds[i]->ResidencyStats();auto& total=renderer->profile.resident;total.bytes+=residency.bytes;total.meshes+=residency.meshes;total.hits+=residency.hits;total.prefix_hits+=residency.prefix_hits;total.uploads+=residency.uploads;total.evictions+=residency.evictions;total.streamed+=residency.streamed;total.draws+=residency.draws;total.stream_vertices+=residency.stream_vertices;total.stream_uploads+=residency.stream_uploads;total.indexed_meshes+=residency.indexed_meshes;total.static_indexed_runs+=residency.static_indexed_runs;total.stream_indices+=residency.stream_indices;total.budget+=residency.budget;
        total.strip_runs+=residency.strip_runs;total.strip_saved_indices+=residency.strip_saved_indices;
        renderer->packets.insert(renderer->packets.end(),additional_view.begin(),additional_view.end());
        batches.clear();
        renderer->profile.End(FrameProfile::Upload);
    }
}
void CEngine::s_plat_post_render(){
    Dbg_Assert(renderer&&renderer->frame);
    SourcePort::MarkDiagnosticFrame(renderer->profile.frame+1,SourcePort::DiagnosticFramePhase::HUD);
    float stereo=renderer->stereo;
    // The retail renderer clears ordinary frames even when a script asks
    // to disable color clearing. Its blur has a separate history buffer.
    uint32 clear_color=(renderer->letterbox || source_application_os_is_old_3ds())?0x000000ff:0x506070ff;
#ifdef __3DS__
    // Behind an authored sky this also fills its uncovered pixels; levels
    // without one get a cheap blue backdrop instead of black void. Preserve
    // the arena, frontend and letterbox clears.
    if (source_application_os_is_old_3ds() && !renderer->letterbox && !old_slam_city() &&
        !Mdl::Skate::Instance()->GetGameMode()->IsFrontEnd()) clear_color=0x85bce0ff;
#endif
    std::size_t early=0;
#ifdef __3DS__
    if(source_application_os_is_new_3ds()&&SourcePort::EarlyGeometryEnabled()&&(!renderer->watch_moscow||renderer->vancouver_early)&&
       CViewportManager::sGetNumActiveViewports()==1&&Mdl::Skate::Instance()->GetLocalSkater()&&
       !Mdl::Skate::Instance()->GetGameMode()->IsFrontEnd()&&!renderer->letterbox){
        early=source_graphics_early_prefix(renderer->packets.data(),renderer->packets.size(),stereo>0?2:1);
        if(renderer->vancouver_early){
            // Preserve the sky preamble and require actual static scenery in this prefix.
            while(early && renderer->packets[early-1].early_opaque!=2)--early;
        }
        if(early==renderer->packets.size())early=0;
        if(early){
            SourcePort::MarkDiagnosticFrame(renderer->profile.frame+1,SourcePort::DiagnosticFramePhase::Submit);
            Dbg_MsgAssert(source_graphics_submit_early(renderer->packets.data(),early,clear_color,stereo,renderer->vancouver_early)==0,
                ("Early opaque GPU submit failed errno=%d",errno));
            renderer->profile.End(FrameProfile::Submit);
        }
    }
#endif
    SourcePort::RootHeapScope scratch(SourcePort::RootHeapDirection::TopDown);
    SourcePort::MarkDiagnosticFrame(renderer->profile.frame+1,SourcePort::DiagnosticFramePhase::HUD);
    std::vector<SourcePort::UIQuad> quads;
    SourcePort::GatherNativeUI(quads);
    if(renderer->letterbox)letterbox(quads);
    renderer->profile.End(FrameProfile::UI);
    if(early){
        SourcePort::MarkDiagnosticFrame(renderer->profile.frame+1,SourcePort::DiagnosticFramePhase::Submit);
        Dbg_MsgAssert(source_graphics_wait_early()==0,("Early opaque GPU fence failed errno=%d",errno));
        renderer->profile.End(FrameProfile::Submit);
    }
    std::vector<SourceDrawPacket> ui;
    SourcePort::MarkDiagnosticFrame(renderer->profile.frame+1,SourcePort::DiagnosticFramePhase::Upload);
    Dbg_Assert(renderer->ui.Prepare(quads,ui));
    renderer->packets.insert(renderer->packets.end(),ui.begin(),ui.end());
    renderer->profile.End(FrameProfile::UI);
    const auto& packets=renderer->packets;
    SourcePort::MarkDiagnosticFrame(renderer->profile.frame+1,SourcePort::DiagnosticFramePhase::Submit);
    int result;
#ifdef __3DS__
    const unsigned step=SourcePort::PerformanceRouteStep();
    const bool trial=SourcePort::CompareFrameOverlap()&&renderer->route.running;
    const bool defer=SourcePort::FrameOverlapEnabled(step) && stereo>0 && CViewportManager::sGetNumActiveViewports()==1 && source_application_os_is_new_3ds() &&
        sGetScene(Crc::GenerateCRCFromString("NY")) && !renderer->letterbox &&
        !Mdl::Skate::Instance()->GetGameMode()->IsFrontEnd();
    source_graphics_next_present(trial?step:0,defer);
#endif
    if(early)result=source_graphics_submit_remaining(packets.data()+early,packets.size()-early,stereo);
#ifdef __3DS__
    else if(source_application_os_is_old_3ds() && !Mdl::Skate::Instance()->GetGameMode()->IsFrontEnd()){
        result=renderer->watch_moscow ? source_graphics_submit_bounded(packets.data(),packets.size(),clear_color,stereo)
                                     : source_graphics_submit(packets.data(),packets.size(),clear_color,stereo);
        static bool reported=false;
        if(!reported && result==0){
            SourcePort::Log("OLD_WORLD_TARGET width=400 height=240 hud=400x240");
            reported=true;
        }
    }else if(renderer->watch_moscow)result=source_graphics_submit_bounded(packets.data(),packets.size(),clear_color,stereo);
#endif
    else result=source_graphics_submit(packets.data(),packets.size(),clear_color,stereo);
    Dbg_MsgAssert(result==0,("Original frame GPU submit failed errno=%d",errno));
#ifdef __3DS__
    if(trial&&step==SourcePort::PerformanceRouteLength)Dbg_Assert(source_graphics_drain_present()==0);
#endif
    renderer->profile.End(FrameProfile::Submit);
    renderer->frame=false;renderer->profile.Report(stereo);SourcePort::FinishNativeDiagnostics();
    if(renderer->profile.frame<=4||renderer->profile.frame%32==0){
        const auto& cache=source_application_os_is_old_3ds()?renderer->old_mesh_retention:renderer->mesh_retention;
        SourcePort::Log("CPU_MESH_CACHE n=%u bytes=%zu meshes=%zu hits=%u builds=%u",renderer->profile.frame,
            cache.Bytes(),cache.Meshes(),
            renderer->profile.detail.retained_hits,renderer->profile.detail.retained_builds);
    }
    SourcePort::MarkDiagnosticFrame(renderer->profile.frame,SourcePort::DiagnosticFramePhase::Idle);
#ifdef __3DS__
    auto& profile=renderer->profile;
    if(renderer->route.running) {
        const auto step=SourcePort::PerformanceRouteStep();
        if(!step||renderer->route.scene!=renderer->benchmark_scene||renderer->route.stereo!=(stereo>0))renderer->route.Finish(false);
        else {
            renderer->route.Record(profile.ticks[FrameProfile::Geometry],profile.detail.pose_ticks,
                profile.ticks[FrameProfile::Upload],profile.ticks[FrameProfile::UI],profile.ticks[FrameProfile::Submit],profile.detail.skin_draws,early,
                profile.batches,profile.resident,profile.elements,profile.ticks[FrameProfile::Effects],profile.ambient,profile.detail);
            if(step==SourcePort::PerformanceRouteLength)renderer->route.Finish(true);
        }
    }else if(renderer->benchmark_scene&&!renderer->route_started&&profile.detail.local_parts) {
        renderer->route_started=true;
        renderer->route.Begin(renderer->benchmark_scene,stereo>0);
    }
    const auto now=source_clock_now();
    if(profile.frame%32==0 && source_graphics_frame_lists().pipelined)
        SourcePort::Log("CITY_PIPELINE n=%u splits=%u lists=%u",profile.frame,
            source_graphics_frame_lists().pipelined,source_graphics_frame_lists().count);
    if(renderer->watch_moscow) {
        const auto lists=source_graphics_frame_lists();
        renderer->moscow_peak_geometry=std::max(renderer->moscow_peak_geometry,profile.elements);
        renderer->moscow_peak_lists=std::max(renderer->moscow_peak_lists,lists.count);
        renderer->moscow_peak_words=std::max(renderer->moscow_peak_words,lists.peak_words);
        renderer->moscow_peak_draws=std::max(renderer->moscow_peak_draws,lists.peak_draws);
        renderer->moscow_peak_elements=std::max(renderer->moscow_peak_elements,lists.peak_elements);
    }
    if(renderer->watch_moscow&&now-renderer->moscow_checkpoint>=5*source_clock_frequency()) {
        renderer->moscow_checkpoint=now;
        const auto wait=source_graphics_frame_wait();
        SourcePort::Log("MOSCOW_PRESENT n=%u eyes=%u skater_parts=%u triangles=%u arrays=%u draw_wait_us=%llu transfer_us=%llu skin_draws=%u early_packets=%zu",
            profile.frame,stereo>0?2:1,profile.detail.local_parts,profile.detail.local_triangles,
            profile.detail.local_array_parts,frame_us(wait.draw),frame_us(wait.transfer),profile.detail.skin_draws,early);
        SourcePort::Log("MOSCOW_GPU n=%u eyes=%u frame_elements_peak=%u list_count_peak=%u list_words_peak=%u list_draws_peak=%u list_elements_peak=%u",
            profile.frame,stereo>0?2:1,renderer->moscow_peak_geometry,renderer->moscow_peak_lists,
            renderer->moscow_peak_words,renderer->moscow_peak_draws,renderer->moscow_peak_elements);
        // Keep regular samples in the rolling RAM journal. A bulk append on
        // the game's SD card can block soundtrack reads for several seconds.
    }
    if (renderer->profile.frame == 1) SourcePort::BootPhase("first_engine_frame");
    // Old 3DS has no stereo benchmark to flush the journal at the end of a
    // test route. Publish a sample so the level-load check can observe play.
    if (profile.frame % 128 == 0 && SourcePort::PerformanceRouteEnabled() && !source_application_os_is_new_3ds())
        SourcePort::RequestDiagnosticCheckpoint();
    if (source_application_os_is_new_3ds() && renderer->profile.detail.local_parts &&
        !renderer->reported_local_frame){
        renderer->reported_local_frame=true;
        SourcePort::Log("LOCAL_SKATER_FIRST_FRAME n=%u parts=%u triangles=%u",renderer->profile.frame,
            renderer->profile.detail.local_parts,renderer->profile.detail.local_triangles);
    }
#endif
}
void CEngine::s_plat_set_color_buffer_clear(bool){
    // Match the original PC/Xbox callback, which leaves clearing enabled.
    Dbg_Assert(renderer);
}
void CEngine::s_plat_set_letterbox(bool on){Dbg_Assert(renderer);renderer->letterbox=on;}
bool CEngine::s_plat_is_visible(Mth::Vector& sphere,float radius){
    for(int i=0;i<CViewportManager::sGetNumActiveViewports();++i){auto* port=CViewportManager::sGetActiveViewport(i);if(port&&port->GetCamera()){auto copy=sphere;copy[3]=radius;if(SourcePort::SphereVisible(viewport(port,i),copy))return true;}}return false;
}
}
