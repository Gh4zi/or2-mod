-- Compile the native objects once. The platform packagers control final
-- link order, startup objects and the format accepted by the device.
return function(port, out)
    local function required(name)
        return assert(os.getenv(name), "Run premake5 --port=" .. port .. " package to set " .. name)
    end
    project "or2-console"
    kind "StaticLib"
    files { "platforms/" .. port .. "/source/*.cpp" }
    if port ~= "switch" then files { "src/client/component/input.cpp" } end
    defines { "OR2_HAVE_VORBIS=1", "OUTRUN_WITH_FFMPEG=1" }
    includedirs { out .. "/generated" }
    buildoptions { "-ffp-contract=off", "-fno-fast-math", "-ffunction-sections", "-fdata-sections" }
    dofile("tools/premake/engine.lua")(true)
    if os.getenv("OR2_ENHANCEMENTS") == "OFF" then
        defines { "OR2_ENHANCEMENTS=0" }
    else
        defines { "OR2_ENHANCEMENTS=1" }
    end
    if port == "switch" then
        local sdk = required("DEVKITPRO")
        local source = "platforms/switch/source/"
        includedirs { sdk .. "/portlibs/switch/include", sdk .. "/libnx/include", source }
        defines { "__SWITCH__", "OR2_NATIVE_RENDERER=1", "OR2_NO_TRANSLATIONS=1",
                  "OR2_X87_CHEAP_RENDER=1", "OR2_RENDER_WORKER_DISABLED=1", "OR2_SWITCH_RELEASE=1" }
        buildoptions { "-march=armv8-a+crc+crypto", "-mtune=cortex-a57", "-mtp=soft",
                       "-fPIE", "-std=gnu++17", "-fno-rtti", "-flto" }
        files { "src/client/game/platform/render_capture_jpeg.cpp" }
        removefiles { "src/**_tr.cpp", "src/**_vulkan.cpp",
                      "src/client/component/enhancements/fsr.cpp", "src/client/component/enhancements/fsr_motion.cpp" }
        for _, unit in ipairs({"switch_d3d9*", "switch_ffp_observed_up", "switch_pixel_uniform_usage",
                "switch_world_early", "switch_native_course", "switch_native_pass_backend",
                "switch_native_vs96", "switch_prepared_pass", "switch_surface_batch", "pc_soft_d3d9"}) do
            removefiles { source .. unit .. ".cpp" }
        end
    elseif port == "ps4" then
        local bundle = required("OR2_PS4_SDK")
        local sdk = bundle .. "/sdk"
        local ps5 = "platforms/ps5/source/"
        defines { "__PS4__", "PS4", "__ORBIS__", "_BSD_SOURCE=1", "OR2_PS4=1", "OR2_X87_FAST=1" }
        buildoptions { "--target=x86_64-pc-freebsd12-elf", "-fPIC", "-funwind-tables",
            '-isysroot "' .. sdk .. '"', '-isystem "' .. sdk .. '/include/c++/v1"',
            '-isystem "' .. bundle .. '/orbis-compat/include"', '-isystem "' .. sdk .. '/include"',
            "-include orbis_prefix.h" }
        includedirs { required("OR2_PS4_PORTS") .. "/include", sdk .. "/include/SDL2", ps5 }
        for _, unit in ipairs({"ps5", "renderer", "audio", "setup_display", "pack_http"}) do
            files { ps5 .. unit .. ".cpp" }
        end
        filter "files:platforms/ps5/source/ps5.cpp"
            defines { "main=or2_ps4_main" }
        filter {}
        if os.getenv("OR2_PS4_VULKAN") ~= "OFF" then
            defines { "OR2_PS4_VULKAN=1", "OR2_PS5_VULKAN=1", "OR2_VK_WINDOW=1", "OR2_PS5_RELAY=1" }
            local render = "src/client/component/render/"
            includedirs { render .. "vulkan", bundle .. "/mesa/include" }
            files { render .. "d3d9_relay.cpp", render .. "vulkan/*.cpp" }
            removefiles { render .. "vulkan/vk_typed.cpp" }
        end
    elseif port == "vita" then
        filter "configurations:Release"
            optimize "On"
            symbols "On"
        filter {}
        defines { "__vita__=1", "OR2_VITA=1", "OR2_NO_TRANSLATIONS=1",
                  "OR2_X87_CHEAP_RENDER=1", "OR2_X87_CHEAP=1", "OR2_F24_OFF=1" }
        buildoptions { "-mcpu=cortex-a9", "-mfpu=neon", "-mfloat-abi=hard", "-mthumb",
                       "-fno-rtti", "-std=gnu++17" }
        local optimized = os.getenv("OR2_VITA_OPT") == "ON"
        includedirs { required("OR2_VITA_FFMPEG") .. "/include", "platforms/vita/source" }
        if os.getenv("OR2_VITA_VITAGL") then
            includedirs { os.getenv("OR2_VITA_VITAGL") .. "/include" }
        end
        removefiles { "src/**_tr.cpp", "src/**_vulkan.cpp" }
        files { "src/client/game/platform/render_capture_jpeg.cpp" }
        if not optimized then return end
        defines { "OR2_VITA_OPT=1" }
        local opt = out .. "/opt/"
        local includes = { "platforms/vita/opt/src" }
        for _, dir in ipairs({"game","loader","component"}) do
            table.insert(includes, opt .. "src/client/" .. dir)
        end
        table.insert(includes, opt .. "src/common")
        for _, dir in ipairs(includes) do
            buildoptions { '-iquote "' .. path.getabsolute(dir) .. '"' }
        end
        includedirs(includes)
        files { "platforms/vita/opt/src/platform/*.cpp" }
        for _, unit in ipairs(os.matchfiles(opt .. "src/**.cpp")) do
            local original = path.getrelative(path.getabsolute(opt), path.getabsolute(unit))
            removefiles { original }
            files { unit }
        end
    end
end
