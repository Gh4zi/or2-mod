newoption { trigger = "msvc-deps", description = "Build pinned Windows and Xbox static libraries" }
if _OPTIONS["msvc-deps"] then
    dofile("tools/premake/codecs.lua")
    return
end
newoption { trigger = "uwp", description = "Compile the Xbox engine for UWP packaging" }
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
newoption { trigger = "suite", description = "Generate the extended Linux test projects" }
newoption { trigger = "vita-tests", description = "Generate Vita checks on Linux" }
newoption { trigger = "platform-tests", description = "Select a desktop platform test or one Vita host check", value = "NAME" }
local port = _OPTIONS.port or (_OPTIONS.ps5 and "ps5" or "host")
newoption { trigger = "software", description = "Build the PS5 diagnostic ELF" }
local software = _OPTIONS.software
if software and port ~= "ps5" then error("--software requires --port=ps5") end
local out = "build/" .. port .. (software and "-software" or "")
if _OPTIONS.suite then
    assert(port == "host", "--suite requires the host target")
    out = os.getenv("OR2_TEST_BUILD") or "build/tests"
end
if _OPTIONS["vita-tests"] then
    assert(port == "host" and not _OPTIONS.suite, "Use --vita-tests on its own")
    out = "build/vita-tests"
end
if _OPTIONS["platform-tests"] and not _OPTIONS["vita-tests"] then
    assert(port == "windows" or port == "mac" or port == "linux", "Select a desktop --port")
    out = "build/" .. port .. "-tests"
end
local sdk = { ps4 = "bash tools/console.sh ps4", switch = "bash tools/switch.sh",
              vita = "bash tools/vita.sh" }
newaction {
    trigger = "package", description = "Run the selected SDK build and packaging tools",
    execute = function()
        local command = sdk[port] or ({ps5=software and "bash tools/console.sh ps5 software" or "bash tools/console.sh ps5",
            mac="sh platforms/mac/build.sh", xbox="python platforms/xbox/package.py",
            android="bash platforms/android/build.sh"})[port]
        assert(command, "Select a console, macOS or Android with --port")
        local result, _, code = os.execute(command)
        assert(result == 0 or (result == true and (code == nil or code == 0)), "Build failed")
    end
}
if _ACTION == "package" then return end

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
if _OPTIONS["vita-tests"] then
    dofile("tools/premake/tests.lua")(out, "vita-tests", _OPTIONS["platform-tests"])
elseif _OPTIONS.suite then
    dofile("tools/premake/tests.lua")(out)
elseif sdk[port] then
    dofile("tools/premake/console.lua")(port, out)
elseif port == "ps5" then
    local function required(name)
        return assert(os.getenv(name), "Run tools/build_ps5_vulkan.sh to set " .. name)
    end
    local media = required("OR2_MEDIA_ROOT")
    includedirs { media .. "/include", media .. "/include/SDL2" }
    if not software then includedirs { required("OR2_RADV_ROOT") .. "/include" } end
    defines { "OR2_PS5=1", "OR2_X87_FAST=1", "OR2_HAVE_VORBIS=1", "OUTRUN_WITH_FFMPEG=1" }
    buildoptions { "-fexceptions", "-fcxx-exceptions", "-frtti", "-ffp-contract=off", "-fno-fast-math", "-ffunction-sections", "-fdata-sections" }
    if os.getenv("OR2_GAMEPLAY_DIAGNOSTICS") == "ON" then defines { "OR2_GAMEPLAY_DIAGNOSTICS=1" } end
    defines { os.getenv("OR2_ENHANCEMENTS") == "OFF" and "OR2_ENHANCEMENTS=0" or "OR2_ENHANCEMENTS=1" }
    local fsr = not software and os.getenv("OR2_PS5_FSR") == "ON" and os.getenv("OR2_ENHANCEMENTS") ~= "OFF"
    if fsr then
        defines { "OR2_PS5_FSR=1", "OR2_VK_FSR=1" }
        if os.getenv("OR2_PS5_FSR4") == "ON" then defines { "OR2_FSR4_VULKAN=1" } end
        if os.getenv("OR2_FSR_FRAMEGEN") == "ON" then defines { "OR2_FSR_FRAMEGEN=1" } end
        dofile("tools/premake/fsr.lua")(out)
    end
    dofile("tools/premake/engine.lua")()
    dofile("tools/premake/ps5.lua")(software)
elseif port == "windows" and _OPTIONS["platform-tests"] == "fxaa" then
    project "test_fxaa_gpu"
        kind "ConsoleApp"
        architecture "x86_64"
        toolset "clang"
        files { "tools/tests/test_fxaa_gpu.cpp" }
        links { "d3d11", "d3dcompiler" }
elseif port ~= "host" then
    dofile("tools/premake/client.lua")(port, out)
    if _OPTIONS["platform-tests"] then
        dofile("tools/premake/platform-tests.lua")(port, _OPTIONS["platform-tests"])
    end
else
    project "control-tests"
        kind "ConsoleApp"
        files { "src/client/game/control.cpp", "tools/tests/test_control.cpp" }
    project "race-check"
        kind "StaticLib"
        defines { "OR2_ENHANCEMENTS=1" }
        files { "src/client/game/platform/race_requests.cpp", "src/client/game/platform/race_traffic.cpp", "src/client/game/platform/race_traffic_runtime.cpp" }
end
