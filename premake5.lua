newoption { trigger = "ps5", description = "Generate the PS5 Vulkan static libraries" }
local ps5 = _OPTIONS.ps5
local out = ps5 and "build/ps5" or "build/host"
workspace "OR2-Mod"
    location(out)
    configurations { "Debug", "Release" }
    language "C++"
    cppdialect "C++17"
    includedirs { "src" }
    objdir(out .. "/obj/%{cfg.buildcfg}/%{prj.name}")
    targetdir(out .. "/bin/%{cfg.buildcfg}")
    filter "configurations:Debug"
        symbols "On"
    filter "configurations:Release"
        optimize "Speed"
    filter {}
if ps5 then
    local function required(name)
        return assert(os.getenv(name), "Run tools/build_ps5_vulkan.sh to set " .. name)
    end
    local media = required("OR2_MEDIA_ROOT")
    includedirs { media .. "/include", media .. "/include/SDL2", required("OR2_RADV_ROOT") .. "/include" }
    defines { "OR2_PS5=1", "OR2_X87_FAST=1", "OR2_HAVE_VORBIS=1", "OUTRUN_WITH_FFMPEG=1" }
    buildoptions { "-ffp-contract=off", "-fno-fast-math", "-ffunction-sections", "-fdata-sections" }
    if os.getenv("OR2_GAMEPLAY_DIAGNOSTICS") == "ON" then defines { "OR2_GAMEPLAY_DIAGNOSTICS=1" } end
    defines { os.getenv("OR2_ENHANCEMENTS") == "OFF" and "OR2_ENHANCEMENTS=0" or "OR2_ENHANCEMENTS=1" }
    dofile("build_scripts/engine.lua")()
    dofile("build_scripts/ps5.lua")()
else
    project "control-tests"
        kind "ConsoleApp"
        files { "src/client/game/control.cpp", "tests/test_control.cpp" }
    project "race-check"
        kind "StaticLib"
        defines { "OR2_ENHANCEMENTS=1" }
        files { "src/platform/race_requests.cpp", "src/platform/race_traffic.cpp", "src/platform/race_traffic_runtime.cpp" }
end
