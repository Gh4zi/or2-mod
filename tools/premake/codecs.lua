-- Pinned source archives are unpacked by deps/msvc.py.
local root = assert(os.getenv("OR2_MSVC_DEPS"), "Set OR2_MSVC_DEPS")
local build = root .. "/projects"
workspace "OR2-Codecs"
    location(build)
    configurations { "Release" }
    architecture "x86_64"
    language "C"
    kind "StaticLib"
    optimize "Speed"
    runtime "Release"
    staticruntime "Off"
    objdir(build .. "/obj/%{prj.name}")
    filter "system:windows"
        toolset "clang"
        defines { "_CRT_SECURE_NO_WARNINGS" }
    filter {}

local zlib = root .. "/zlib-1.3.1"
local ogg = root .. "/libogg-1.3.5"
local vorbis = root .. "/libvorbis-1.3.7"
project "zlibstatic"
    targetdir(root .. "/zlib/lib")
    includedirs { zlib }
    filter "system:not windows"
        defines { "HAVE_UNISTD_H" }
    filter {}
    files { zlib .. "/*.c" }

local function codec(name)
    project(name)
    targetdir(root .. "/vorbis/lib")
    includedirs { ogg .. "/include", vorbis .. "/include", vorbis .. "/lib" }
end
codec("ogg")
    files { ogg .. "/src/bitwise.c", ogg .. "/src/framing.c" }
codec("vorbis")
    files { vorbis .. "/lib/*.c" }
    for _, unit in ipairs({"barkmel", "psytune", "tone", "vorbisenc", "vorbisfile"}) do
        removefiles { vorbis .. "/lib/" .. unit .. ".c" }
    end
for _, name in ipairs({"vorbisfile", "vorbisenc"}) do
    codec(name)
    files { vorbis .. "/lib/" .. name .. ".c" }
end
