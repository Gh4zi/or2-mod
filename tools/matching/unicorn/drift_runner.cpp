// Native drift-transition runner for tools/matching/unicorn/compare_drift.py.
// Build (MSVC 14.44 x64, from the repository root):
//   cl /nologo /std:c++20 /EHsc /O2 /MD /W3 /D_CRT_SECURE_NO_WARNINGS ^
//      /I src\client\game /I src\common /I src\client\component /I src\client\loader ^
//      tools\matching\unicorn\drift_runner.cpp src\client\game\driving\*.cpp /Fe:drift_runner.exe
// (the ExeCopy/exe_image hooks are stubbed below because no image is installed).
#include "driving/pc_common_control.hpp"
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
int main(int argc,char** argv){
    if(argc<2)return 2;
    if(std::strcmp(argv[1],"slip")==0){
        if(argc<6){std::fprintf(stderr,"slip ev wk pa gate [assist]\n");return 2;}
        auto ev=readfile(argv[2],0x1000), wk=readfile(argv[3],0x1000), pa=readfile(argv[4],0x4000);
        SlipAngleInputs in{};
        in.assist_gate=static_cast<std::uint32_t>(std::strtoul(argv[5],nullptr,10));
        in.assist_state=argc>6?std::strtof(argv[6],nullptr):0.0f;
        Bytes e{ev.data(),ev.size()}, w{wk.data(),wk.size()}, p{pa.data(),pa.size()};
        slip_angle_ctrl(e,w,p,in);
        writefile("out_ev.bin",ev.data(),ev.size());
        writefile("out_wk.bin",wk.data(),wk.size());
        return 0;
    }
    if(std::strcmp(argv[1],"rgc")==0){
        if(argc<9){std::fprintf(stderr,"rgc ev wk pa v1 v2 o1 o2\n");return 2;}
        auto ev=readfile(argv[2],0x1000), wk=readfile(argv[3],0x1000), pa=readfile(argv[4],0x4000);
        RearGripInputs in{};
        in.volume1=std::atoi(argv[5]); in.volume2=std::atoi(argv[6]);
        in.old_volume1=std::atoi(argv[7]); in.old_volume2=std::atoi(argv[8]);
        Bytes e{ev.data(),ev.size()}, w{wk.data(),wk.size()}, p{pa.data(),pa.size()};
        rear_grip_ctrl(e,w,p,in);
        writefile("out_ev.bin",ev.data(),ev.size());
        writefile("out_wk.bin",wk.data(),wk.size());
        return 0;
    }
    if(std::strcmp(argv[1],"curve")==0){
        if(argc<5){std::fprintf(stderr,"curve ev pa index\n");return 2;}
        auto ev=readfile(argv[2],0x1000), pa=readfile(argv[3],0x4000);
        Bytes e{ev.data(),ev.size()}, p{pa.data(),pa.size()};
        const float r=rear_grip_curve_4a3260(e,p,std::atoi(argv[4]));
        std::uint32_t bits;std::memcpy(&bits,&r,4);
        std::printf("%08x\n",bits);
        return 0;
    }
    if(std::strcmp(argv[1],"corner")==0){
        if(argc<5){std::fprintf(stderr,"corner ev wk pa [matrix.bin]\n");return 2;}
        auto ev=readfile(argv[2],0x1000), wk=readfile(argv[3],0x1000), pa=readfile(argv[4],0x4000);
        std::vector<std::uint8_t> arena(64*32,0);
        if(argc>5){auto m=readfile(argv[5],64);std::memcpy(arena.data(),m.data(),64);}
        PcMatrixStack ms{Bytes{arena.data(),arena.size()},0,0,32};
        Bytes e{ev.data(),ev.size()}, w{wk.data(),wk.size()}, p{pa.data(),pa.size()};
        cornering_ctrl(e,w,p,ms);
        writefile("out_ev.bin",ev.data(),ev.size());
        writefile("out_wk.bin",wk.data(),wk.size());
        writefile("out_ms.bin",arena.data(),arena.size());
        std::printf("%d %td %d\n",ms.depth,ms.current_offset,ms.capacity);
        return 0;
    }
    return 2;
}
