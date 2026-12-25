return function(software)
project "OutRun2006-PS5"
    kind "StaticLib"
    includedirs { "platforms/ps5/source", "src/client/component/render/vulkan", "build/ps5/generated" }
    files {
        "platforms/ps5/source/main.cpp", "platforms/ps5/source/platform_api.cpp", "platforms/ps5/source/storage.cpp",
        "platforms/ps5/source/renderer.cpp", "platforms/ps5/source/sdl_backend.cpp", "platforms/ps5/source/audio.cpp",
        "platforms/ps5/source/setup_display.cpp", "platforms/ps5/source/pack_http.cpp", "src/client/component/input/*.cpp",
        "src/client/component/render/vulkan/*.cpp", "src/client/component/render/d3d9_relay.cpp"
    }
    defines { "OR2_PS5_PAYLOAD=1" }
    if software then
        removefiles { "src/client/component/render/vulkan/*.cpp", "src/client/component/render/d3d9_relay.cpp" }
        return
    end
    defines { "OR2_PS5_NATIVE_TITLE=1", "OR2_PS5_VULKAN=1", "OR2_PS5_RELAY=1", "OR2_VK_TYPED=1" }
    if os.getenv("OR2_PS5_MENU_TRACE") == "ON" then defines { "OR2_PS5_MENU_TRACE=1" } end
    filter "files:platforms/ps5/source/main.cpp"
        defines { "main=or2_ps5_main" }
    filter {}
end
