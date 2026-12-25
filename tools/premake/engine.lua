return function(inline)
    if not inline then
        project "outrun_ps5_engine"
        kind "StaticLib"
    end
    files {
        "src/client/game/driving/*.cpp", "src/client/game/platform/*.cpp", "src/common/system/*.cpp", "src/client/loader/runtime/*.cpp",
        "src/client/game/asset_views.cpp", "src/client/game/pc_pmt.cpp", "src/client/loader/ports/pecompact_memory.cpp",
        "src/client/component/render/native_mesh_source.cpp", "src/client/component/render/native_material_source.cpp",
        "src/client/component/render/native_model_submission.cpp", "src/client/component/render/native_model_asset.cpp",
        "src/client/component/render/native_model_parameters.cpp", "src/client/component/render/native_sprite_geometry.cpp",
        "src/client/component/render/native_sprite_submission.cpp", "src/client/component/render/pmt_texture_source.cpp",
        "src/client/component/render/texture_decode.cpp"
    }
    removefiles { "src/client/game/platform/render_capture_jpeg.cpp" }
    vpaths {
        ["client/network"] = { "src/client/game/platform/pc_network*.cpp", "src/client/component/enhancements/online_extras.cpp" },
        ["client/race"] = "src/client/game/platform/race_*.cpp",
        ["client/frontend"] = "src/client/game/platform/frontend_*.cpp",
        ["game/driving"] = "src/client/game/driving/*.cpp"
    }
    if os.getenv("OR2_ENHANCEMENTS") == "OFF" then
        files { "src/client/component/enhancements/video.cpp", "src/client/component/enhancements/gpu_backend.cpp" }
    else
        files { "src/client/component/enhancements/*.cpp" }
    end
end
