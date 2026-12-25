return function(inline)
    if not inline then
        project "outrun_ps5_engine"
        kind "StaticLib"
    end
    files {
        "src/driving/*.cpp", "src/platform/*.cpp", "src/system/*.cpp", "src/runtime/*.cpp",
        "src/asset_views.cpp", "src/pc_pmt.cpp", "src/ports/pecompact_memory.cpp",
        "src/render/native_mesh_source.cpp", "src/render/native_material_source.cpp",
        "src/render/native_model_submission.cpp", "src/render/native_model_asset.cpp",
        "src/render/native_model_parameters.cpp", "src/render/native_sprite_geometry.cpp",
        "src/render/native_sprite_submission.cpp", "src/render/pmt_texture_source.cpp",
        "src/render/texture_decode.cpp"
    }
    removefiles { "src/platform/render_capture_jpeg.cpp" }
    vpaths {
        ["client/network"] = { "src/platform/pc_network*.cpp", "src/enhancements/online_extras.cpp" },
        ["client/race"] = "src/platform/race_*.cpp",
        ["client/frontend"] = "src/platform/frontend_*.cpp",
        ["game/driving"] = "src/driving/*.cpp"
    }
    if os.getenv("OR2_ENHANCEMENTS") == "OFF" then
        files { "src/enhancements/video.cpp", "src/enhancements/gpu_backend.cpp" }
    else
        files { "src/enhancements/*.cpp" }
    end
end
