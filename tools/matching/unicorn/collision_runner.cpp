// Native collision-response runner for tools/matching/unicorn/compare_collision.py
// and compare_wall_response.py.
// Build (MSVC 14.44 x64, from the repository root):
//   cl /nologo /std:c++20 /EHsc /O2 /MD /W3 /D_CRT_SECURE_NO_WARNINGS ^
//      /I src\client\game /I src\common /I src\client\component /I src\client\loader ^
//      tools\matching\unicorn\collision_runner.cpp src\client\game\driving\*.cpp /Fe:collision_runner.exe
// (the ExeCopy/exe_image hooks are stubbed below because no image is installed).
#include "driving/pc_wall_rebound.hpp"
#include "driving/pc_wall_response.hpp"
#include "driving/pc_contact.hpp"
#include "driving/pc_crash.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <stdexcept>
using namespace outrun::driving;
#include "system/exe_image.hpp"
namespace outrun::platform {
bool exe_image_loaded(){return false;}
const std::uint8_t* exe_image_bytes(std::uint32_t,std::uint32_t){throw std::runtime_error("no image");}
ExeCopy::ExeCopy(std::uint8_t*,std::uint32_t,std::uint32_t){}
}
static std::vector<std::uint8_t> readfile(const char* p,std::size_t n){
    std::vector<std::uint8_t> v(n,0);FILE* f=std::fopen(p,"rb");if(!f){std::perror(p);std::exit(2);}
    std::size_t r=std::fread(v.data(),1,n,f);(void)r;std::fclose(f);return v;
}
static void writefile(const char* p,const std::uint8_t* d,std::size_t n){
    FILE* f=std::fopen(p,"wb");std::fwrite(d,1,n,f);std::fclose(f);
}
// Shared 0x4000-byte context layout, identical to collision_oracle.py CTX_*.
namespace ctx {
constexpr std::size_t size=0x4000;
constexpr std::size_t records=0x0000, descriptors=0x0200, fallback=0x0210;
constexpr std::size_t crush=0x0220, friction=0x1220, choices=0x2220, selection=0x2320;
constexpr std::size_t save=0x2420, sound_entries=0x3420, sound_state=0x34a0, stage_cache=0x34a8;
constexpr std::size_t scalars=0x34b0;
constexpr std::size_t s_level=scalars+0x00, s_slot=scalars+0x01, s_sound_control=scalars+0x02;
constexpr std::size_t s_enabled=scalars+0x03, s_rotation_odd=scalars+0x08, s_rotation_even=scalars+0x0c;
constexpr std::size_t s_mode=scalars+0x10, s_clock=scalars+0x14, s_count=scalars+0x18;
constexpr std::size_t s_angle=scalars+0x1c, s_normal=scalars+0x20, s_packed=scalars+0x2c;
constexpr std::size_t s_index=scalars+0x30, s_value=scalars+0x34, s_command=scalars+0x38, s_stage_id=scalars+0x3c;
constexpr std::size_t stack=0x3500, matrix=0x3600;
}
struct CtxViews {
    Bytes b;
    PcStageViews stages;
    WallResponseContext response;
    PcRouteContext route;
    WallReboundContext rebound;
    PcMatrixStack ms;
};
static PcStageViews make_stages(Bytes b){
    PcStageViews s{b.sub(ctx::records,4*0x78),b.i32(ctx::s_count),{},b.sub(ctx::fallback,4)};
    for(unsigned k=0;k<4;++k)s.descriptors.push_back(b.sub(ctx::descriptors+4*k,4));
    return s;
}
static WallResponseContext make_response(Bytes b){
    return {make_stages(b),b.sub(ctx::crush,0x1000),b.sub(ctx::friction,0x1000),
            b.u8(ctx::s_level),b.f32(ctx::s_rotation_odd),b.f32(ctx::s_rotation_even)};
}
static PcRouteContext make_route(Bytes b){
    return {b.sub(ctx::choices,0x100),b.sub(ctx::selection,0x100),b.sub(ctx::save,0x1000),
            b.u8(ctx::s_slot),b.u32(ctx::s_mode),b.u32(ctx::s_clock),
            {b.u8(ctx::s_enabled),b.u8(ctx::s_enabled+1),b.u8(ctx::s_enabled+2)}};
}
int main(int argc,char** argv){try{
    if(argc<2)return 2;
    if(std::strcmp(argv[1],"timer")==0){
        if(argc<5)return 2;
        auto ev=readfile(argv[2],0x1000);
        Bytes e{ev.data(),ev.size()};
        set_collision_timer(e,std::atoi(argv[3]),static_cast<std::uint8_t>(std::strtoul(argv[4],nullptr,10)));
        writefile("out_ev.bin",ev.data(),ev.size());
        return 0;
    }
    if(std::strcmp(argv[1],"rebound")==0){
        if(argc<4)return 2;
        auto ev=readfile(argv[2],0x1000);
        Bytes e{ev.data(),ev.size()};
        calc_rebound_heading(e,static_cast<std::int16_t>(std::atoi(argv[3])));
        writefile("out_ev.bin",ev.data(),ev.size());
        return 0;
    }
    if(std::strcmp(argv[1],"reboundf")==0){
        if(argc<4)return 2;
        auto ev=readfile(argv[2],0x1000);
        Bytes e{ev.data(),ev.size()};
        calc_rebound_heading_float(e,static_cast<std::int16_t>(std::atoi(argv[3])));
        writefile("out_ev.bin",ev.data(),ev.size());
        return 0;
    }
    if(std::strcmp(argv[1],"dir")==0){
        if(argc<6)return 2;
        float out[2]={0,0};
        Bytes x{reinterpret_cast<std::uint8_t*>(&out[0]),4};
        Bytes z{reinterpret_cast<std::uint8_t*>(&out[1]),4};
        pc_direction_xz(std::strtof(argv[2],nullptr),std::strtof(argv[3],nullptr),
                        std::strtof(argv[4],nullptr),std::strtof(argv[5],nullptr),x,z);
        std::uint32_t xb,zb;std::memcpy(&xb,&out[0],4);std::memcpy(&zb,&out[1],4);
        std::printf("%08x %08x\n",xb,zb);
        return 0;
    }
    if(std::strcmp(argv[1],"contact")==0){
        if(argc<3)return 2;
        auto wk=readfile(argv[2],0x1000);
        Bytes w{wk.data(),wk.size()};
        contact_matrix(w);
        writefile("out_wk.bin",wk.data(),wk.size());
        return 0;
    }
    if(std::strcmp(argv[1],"maxvel")==0){
        if(argc<3)return 2;
        auto wk=readfile(argv[2],0x1000);
        Bytes w{wk.data(),wk.size()};
        const bool r=maximum_velocity_check(w);
        writefile("out_wk.bin",wk.data(),wk.size());
        std::printf("%d\n",r?1:0);
        return 0;
    }
    if(std::strcmp(argv[1],"impact")==0){
        if(argc<5)return 2;
        auto m=readfile(argv[2],12), wa=readfile(argv[3],12), mx=readfile(argv[4],64);
        std::vector<std::uint8_t> arena(64*8,0);
        std::memcpy(arena.data(),mx.data(),64);
        PcMatrixStack ms{Bytes{arena.data(),arena.size()},0,0,8};
        CourseVec3 motion{},wall{};
        std::memcpy(&motion,m.data(),12);std::memcpy(&wall,wa.data(),12);
        const long double r=calc_wall_impact_angle(motion,wall,ms,0);
        double d=static_cast<double>(r);std::uint64_t bits;std::memcpy(&bits,&d,8);
        std::printf("%016llx\n",(unsigned long long)bits);
        return 0;
    }
    // ---- Batch 4: wall response chain (shared ctx buffer) ----
    if(std::strcmp(argv[1],"stagefind")==0){
        if(argc<3)return 2;
        auto c=readfile(argv[2],ctx::size);Bytes b{c.data(),c.size()};
        auto v=pc_find_stage_record(make_stages(b),b.u32(ctx::s_stage_id));
        writefile("out_ctx.bin",c.data(),c.size());
        std::printf("%u\n",v?static_cast<unsigned>(*v):0xffffffffu);return 0;
    }
    if(std::strcmp(argv[1],"stagenum")==0){
        if(argc<3)return 2;
        auto c=readfile(argv[2],ctx::size);Bytes b{c.data(),c.size()};
        const auto v=pc_stage_number(make_stages(b),b.u32(ctx::s_stage_id));
        writefile("out_ctx.bin",c.data(),c.size());
        std::printf("%08x\n",static_cast<std::uint32_t>(v));return 0;
    }
    if(std::strcmp(argv[1],"stageprop")==0){
        if(argc<3)return 2;
        auto c=readfile(argv[2],ctx::size);Bytes b{c.data(),c.size()};
        const auto v=pc_stage_property(make_stages(b),b.u32(ctx::s_stage_id),b.sub(ctx::stage_cache,8));
        writefile("out_ctx.bin",c.data(),c.size());
        std::printf("%08x\n",v);return 0;
    }
    if(std::strcmp(argv[1],"crush")==0||std::strcmp(argv[1],"frictioncheck")==0){
        if(argc<4)return 2;
        auto ev=readfile(argv[2],0x1000), c=readfile(argv[3],ctx::size);
        Bytes e{ev.data(),ev.size()}, b{c.data(),c.size()};
        const auto pos=static_cast<std::uint16_t>(std::strtoul(argv[4],nullptr,10));
        const auto resp=make_response(b);
        const bool r=std::strcmp(argv[1],"crush")==0?check_crush_entrapment_length(e,pos,resp)
                                                    :check_friction_entrapment_length(e,pos,resp);
        writefile("out_ev.bin",ev.data(),ev.size());
        writefile("out_ctx.bin",c.data(),c.size());
        std::printf("%d\n",r?1:0);return 0;
    }
    if(std::strcmp(argv[1],"pack")==0){
        if(argc<3)return 2;
        auto c=readfile(argv[2],ctx::size);Bytes b{c.data(),c.size()};
        const auto r=pc_pack_route(make_route(b).choices);
        writefile("out_ctx.bin",c.data(),c.size());
        std::printf("%08x\n",r);return 0;
    }
    if(std::strcmp(argv[1],"unpack")==0){
        if(argc<3)return 2;
        auto c=readfile(argv[2],ctx::size);Bytes b{c.data(),c.size()};
        pc_unpack_route(make_route(b).choices,b.u32(ctx::s_packed));
        writefile("out_ctx.bin",c.data(),c.size());return 0;
    }
    if(std::strcmp(argv[1],"saveroute")==0){
        if(argc<3)return 2;
        auto c=readfile(argv[2],ctx::size);Bytes b{c.data(),c.size()};
        const auto r=make_route(b);
        pc_save_route_progress(r.save,r.slot,b.u32(ctx::s_packed),b.u32(ctx::s_clock));
        writefile("out_ctx.bin",c.data(),c.size());return 0;
    }
    if(std::strcmp(argv[1],"setchoice")==0){
        if(argc<3)return 2;
        auto c=readfile(argv[2],ctx::size);Bytes b{c.data(),c.size()};
        auto r=make_route(b);
        pc_set_route_choice(r,b.i32(ctx::s_index),b.u32(ctx::s_value));
        writefile("out_ctx.bin",c.data(),c.size());return 0;
    }
    if(std::strcmp(argv[1],"getchoice")==0){
        if(argc<3)return 2;
        auto c=readfile(argv[2],ctx::size);Bytes b{c.data(),c.size()};
        auto r=make_route(b);
        const auto v=pc_get_route_choice(r,b.i32(ctx::s_index));
        writefile("out_ctx.bin",c.data(),c.size());
        std::printf("%08x\n",v);return 0;
    }
    if(std::strcmp(argv[1],"enqueue")==0){
        if(argc<3)return 2;
        auto c=readfile(argv[2],ctx::size);Bytes b{c.data(),c.size()};
        auto r=make_route(b);
        PcSoundQueue q{b.sub(ctx::sound_entries,0x80),b.sub(ctx::sound_state,8),b.u8(ctx::s_sound_control)};
        pc_enqueue_sound(q,b.u32(ctx::s_command));
        writefile("out_ctx.bin",c.data(),c.size());return 0;
    }
    if(std::strcmp(argv[1],"frictionstatus")==0){
        if(argc<4)return 2;
        auto ev=readfile(argv[2],0x1000), wk=readfile(argv[3],0x1000), c=readfile(argv[4],ctx::size);
        Bytes e{ev.data(),ev.size()}, w{wk.data(),wk.size()}, b{c.data(),c.size()};
        PcMatrixStack ms{b.sub(ctx::matrix,0x400),b.i32(ctx::stack),b.i32(ctx::stack+4),b.i32(ctx::stack+8)};
        calc_friction_status(e,w,b.f32(ctx::s_angle),ms,make_response(b));
        writefile("out_ev.bin",ev.data(),ev.size());
        writefile("out_wk.bin",wk.data(),wk.size());
        writefile("out_ctx.bin",c.data(),c.size());return 0;
    }
    if(std::strcmp(argv[1],"reboundstatus")==0){
        if(argc<4)return 2;
        auto ev=readfile(argv[2],0x1000), wk=readfile(argv[3],0x1000), c=readfile(argv[4],ctx::size);
        Bytes e{ev.data(),ev.size()}, w{wk.data(),wk.size()}, b{c.data(),c.size()};
        auto response=make_response(b);
        auto route=make_route(b);
        PcSoundQueue q{b.sub(ctx::sound_entries,0x80),b.sub(ctx::sound_state,8),b.u8(ctx::s_sound_control)};
        WallReboundContext wc{response,b.sub(ctx::stage_cache,8),route,q};
        const CourseProbe normal{b.f32(ctx::s_normal),b.f32(ctx::s_normal+4),b.f32(ctx::s_normal+8)};
        cw_rebound_status(e,w,normal,wc);
        writefile("out_ev.bin",ev.data(),ev.size());
        writefile("out_wk.bin",wk.data(),wk.size());
        writefile("out_ctx.bin",c.data(),c.size());return 0;
    }
    return 2;
}catch(const std::exception& e){std::fprintf(stderr,"EXC %s\n",e.what());return 3;}}
