-- Called from the repository root. Generated projects live two levels below it.
return function(port, out)
    local android = port == "android"
    local d3d = port == "windows" or port == "xbox"
    local src = "platforms/" .. (android and "linux" or port) .. "/source"
    local gen = out .. "/generated"
    local function generate(command)
        if os.getenv("OR2_PROJECT_CHECK") == "1" then return end
        if not os.isdir(gen) then os.mkdir(gen) end
        local result = os.execute(command)
        assert(result == true or result == 0, "Shader generation failed: " .. command)
    end
    project "OR2-Mod"
    kind(android and "SharedLib" or (d3d and "WindowedApp" or "ConsoleApp"))
    cppdialect "C++20"
    includedirs { src, gen }
    defines { "OR2_ENHANCEMENTS=1", "OR2_X87_FAST=1" }
    files { "src/client/component/input.cpp", "src/client/component/render/d3d9_relay.cpp" }
    dofile("tools/premake/engine.lua")(true)
    filter "configurations:Release"
        optimize "Speed"
    filter {}
    if d3d then
        architecture "x86_64"
        toolset "clang"
        local deps = os.getenv("OR2_MSVC_DEPS") or ("work/deps/" .. port)
        includedirs { deps .. "/zlib/include", deps .. "/vorbis/include", deps .. "/ffmpeg/include" }
        libdirs { deps .. "/zlib/lib", deps .. "/vorbis/lib", deps .. "/ffmpeg/lib" }
        defines { "NOMINMAX", "WIN32_LEAN_AND_MEAN", "_CRT_SECURE_NO_WARNINGS",
                  "OR2_HAVE_VORBIS=1", "OUTRUN_WITH_FFMPEG=1" }
        buildoptions { "/bigobj", "/EHsc" }
        files { src .. "/*.cpp", "src/client/component/render/d3d11/d3d11_display.cpp",
                "src/client/component/render/d3d11/d3d11_d3d9.cpp", "src/client/component/render/hlsl_cache.cpp" }
        removefiles { src .. "/renderer_d3d12.cpp", src .. "/renderer_vulkan.cpp", src .. "/window_uwp.cpp" }
        generate("python tools/generate_hlsl_shaders.py " .. gen .. "/pc_hlsl_shaders.hpp")
        if port == "xbox" and _OPTIONS.uwp then
            -- OutRunXbox.vcxproj links the SDK and codec libraries into the app.
            kind "StaticLib"
            removefiles { src .. "/window_win32.cpp" }
            return
        end
        links { "d3d11", "dxgi", "d3dcompiler", "xaudio2", "bcrypt", "zlibstatic",
                "vorbisfile", "vorbis", "ogg" }
        for _, lib in ipairs({"avformat", "avcodec", "swscale", "swresample", "avutil"}) do
            linkoptions { '"' .. path.getabsolute(deps .. "/ffmpeg/lib/lib" .. lib .. ".a") .. '"' }
        end
        if port == "windows" then
            files { src .. "/OutRun2006.rc" }
            links { "xinput", "winhttp" }
            -- The translated online code (pc_network network_native) nests with a large frame per
            -- call: creating an account overflowed the default 1 MB main-thread stack (c00000fd).
            linkoptions { "/STACK:33554432" }
        else
            links { "windowsapp", "shell32" }
        end
        return
    end

    buildoptions { "-ffp-contract=off", "-fno-fast-math" }
    files { src .. "/*.cpp" }
    links { "z" }
    if not android then
        local pkg = os.getenv("PKG_CONFIG") or "pkg-config"
        local codecs = "sdl2 libavformat libavcodec libswscale libswresample libavutil vorbisfile vorbis ogg"
        buildoptions { "$(shell " .. pkg .. " --cflags " .. codecs .. ")" }
        linkoptions { "$(shell " .. pkg .. " --libs-only-L " .. codecs .. ")" }
        links { "SDL2", "avformat", "avcodec", "swscale", "swresample", "avutil", "vorbisfile", "vorbis", "ogg" }
        defines { "OUTRUN_WITH_FFMPEG=1", "OR2_HAVE_VORBIS=1" }
    end
    if port == "mac" then
        files { src .. "/*.mm" }
        removefiles { src .. "/main.mm", src .. "/sdl_services.cpp" }
        defines { "OR2_MAC_HOST=1" }
        links { "Metal.framework", "MetalFX.framework", "QuartzCore.framework", "Cocoa.framework" }
        filter "files:**.mm"
            buildoptions { "-fobjc-arc" }
        filter {}
        generate("python3 platforms/mac/tools/generate_metal_shaders.py " .. gen .. "/pc_metal_shaders.hpp")
        return
    end

    includedirs { "src/client/component/render/vulkan" }
    files { "src/client/component/render/vulkan/*.cpp" }
    defines { "OR2_VK_WINDOW=1", "OR2_VK_TYPED=1" }
    links { "vulkan", "dl" }
    if android then
        targetname "main"
        pic "On"
        files { "platforms/android/entry.cpp" }
        removefiles { src .. "/entry.cpp", src .. "/pack_http.cpp" }
        defines { "OR2_HAVE_VORBIS=1" }
        includedirs { "work/android/SDL/include", "work/android/codecs/include" }
        libdirs { "work/android/codecs/lib" }
        links { "vorbisfile", "vorbis", "ogg", "m" }
        libdirs { "work/android/jni/arm64-v8a" }
        links { "SDL2", "android", "log" }
        linkoptions { "-Wl,--no-undefined", "-Wl,-z,max-page-size=16384" }
    else
        defines { "OR2_VK_TEST_HOOKS=1" }
        links { "pthread" }
    end
    local args = " --compiler glslangValidator --validator spirv-val"
    generate("python3 tools/compile_vulkan_shaders.py " .. gen .. "/pc_vk_shaders.hpp" .. args ..
             " --optimizer spirv-opt --pipeline-states platforms/ps5/title/vulkan_pipeline_states.zlib")
    generate("python3 tools/compile_vulkan_typed_shaders.py " .. gen .. "/vk_typed_shaders.hpp" .. args)
end
