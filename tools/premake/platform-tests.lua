return function(port, name)
    local tests = {
        windows = { platform = true, transparency = true, appearance_transition = true, hlsl_cache_shutdown = true },
        linux = { vulkan = true, vk_typed = true },
        mac = { metal = true, metal_d3d9 = true, game_display = true, sdl = true, codecs = true }
    }
    assert(tests[port][name], "Unknown platform test for " .. port)
    local root = "platforms/" .. port .. "/"
    kind "ConsoleApp"
    targetname("test_" .. port .. "_" .. name)
    removefiles { root .. "source/entry.cpp", root .. "source/main.cpp", root .. "source/winmain.cpp" }
    files { root .. "tests/test_" .. name .. (name == "metal" and ".mm" or ".cpp") }
    if name == "vk_typed" then
        defines { 'OR2_TYPED_CATALOGUE="' .. path.getabsolute("tools/switch_typed_programs.txt") .. '"' }
    elseif name == "sdl" then
        files { root .. "source/sdl_services.cpp" }
    end
end
