// Native collision-response runner for tools/matching/unicorn/compare_collision.py.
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
    return 2;
}catch(const std::exception& e){std::fprintf(stderr,"EXC %s\n",e.what());return 3;}}
