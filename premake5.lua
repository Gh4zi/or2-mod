newoption { trigger = "ps5", description = "Generate the PS5 Vulkan static libraries" }
newoption {
    trigger = "port", value = "NAME", description = "Select the OR2-Mod target",
    allowed = {
        {"host", "Control and race checks"}, {"linux", "Linux Vulkan"},
        {"mac", "macOS Metal"}, {"windows", "Windows Direct3D 11"},
        {"xbox", "Xbox desktop test client"}, {"android", "Android ARM64 Vulkan"},
        {"ps5", "PlayStation 5 Vulkan"}, {"ps4", "PlayStation 4 SDK"},
        {"switch", "Nintendo Switch SDK"}, {"vita", "PlayStation Vita SDK"}
    }
}
local port = _OPTIONS.port or (_OPTIONS.ps5 and "ps5" or "host")
local out = "build/" .. port
local sdk = { ps4 = "bash tools/console.sh ps4", switch = "make -C platforms/switch",
              vita = "bash tools/vita.sh" }
newaction {
    trigger = "package", description = "Run the selected SDK build and packaging tools",
    execute = function()
        local command = sdk[port] or ({ps5="bash tools/console.sh ps5",
            android="bash platforms/android/build.sh"})[port]
        assert(command, "Select a console or Android with --port")
        local result, _, code = os.execute(command)
        assert(result == 0 or (result == true and (code == nil or code == 0)), "Build failed")
    end
}
if _ACTION == "package" then return end
if sdk[port] then error("Use premake5 --port=" .. port .. " package") end
workspace "OR2-Mod"
    location(out)
    configurations { "Debug", "Release" }
    language "C++"
    cppdialect "C++17"
    includedirs { "src", "src/common", "src/client/game", "src/client/component", "src/client/loader" }
    objdir(out .. "/obj/%{cfg.buildcfg}/%{prj.name}")
    targetdir(out .. "/bin/%{cfg.buildcfg}")
    filter "configurations:Debug"
        symbols "On"
    filter "configurations:Release"
        optimize "Speed"
    filter {}
if port == "ps5" then
    local function required(name)
        return assert(os.getenv(name), "Run tools/build_ps5_vulkan.sh to set " .. name)
    end
    local media = required("OR2_MEDIA_ROOT")
    includedirs { media .. "/include", media .. "/include/SDL2", required("OR2_RADV_ROOT") .. "/include" }
    defines { "OR2_PS5=1", "OR2_X87_FAST=1", "OR2_HAVE_VORBIS=1", "OUTRUN_WITH_FFMPEG=1" }
    buildoptions { "-ffp-contract=off", "-fno-fast-math", "-ffunction-sections", "-fdata-sections" }
    if os.getenv("OR2_GAMEPLAY_DIAGNOSTICS") == "ON" then defines { "OR2_GAMEPLAY_DIAGNOSTICS=1" } end
    defines { os.getenv("OR2_ENHANCEMENTS") == "OFF" and "OR2_ENHANCEMENTS=0" or "OR2_ENHANCEMENTS=1" }
    dofile("tools/premake/engine.lua")()
    dofile("tools/premake/ps5.lua")()
elseif port ~= "host" then
    dofile("tools/premake/client.lua")(port, out)
else
    project "control-tests"
        kind "ConsoleApp"
        files { "src/client/game/control.cpp", "tools/tests/test_control.cpp" }
    project "race-check"
        kind "StaticLib"
        defines { "OR2_ENHANCEMENTS=1" }
        files { "src/client/game/platform/race_requests.cpp", "src/client/game/platform/race_traffic.cpp", "src/client/game/platform/race_traffic_runtime.cpp" }
end
