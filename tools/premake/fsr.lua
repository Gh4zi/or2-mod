return function(out)
    local src = "src/client/component/enhancements/"
    local gen = out .. "/generated/fsr/"
    local sdk = (os.getenv("OR2_FSR_SDK_ROOT") or "work/deps/fsr/3.1") .. "/sdk/"
    local shared = sdk .. "src/shared/"
    local components = sdk .. "src/components/"
    project "outrun_fsr31_vulkan"
        kind "StaticLib"
        defines { "OR2_FSR_VULKAN=1" }
        includedirs { gen .. "include", src .. "fsr_build", sdk .. "include", shared, components .. "fsr3upscaler" }
        buildoptions { "-include", path.getabsolute(src .. "fsr_build/ffx_portability.hpp") }
        files { src .. "fsr_vulkan.cpp", gen .. "ffx_fsr3upscaler.cpp", gen .. "ffx_vk_upscaling.cpp",
                gen .. "fsr31_blobs.cpp", shared .. "ffx_assert.cpp", shared .. "ffx_message.cpp",
                shared .. "ffx_breadcrumbs_list.cpp", shared .. "ffx_object_management.cpp" }
        if os.getenv("OR2_PS5_FSR4") == "ON" then
            files { src .. "fsr4_vulkan.cpp", gen .. "fsr4_blobs.cpp" }
        end
        if os.getenv("OR2_FSR_FRAMEGEN") == "ON" then
            includedirs { components .. "frameinterpolation", components .. "opticalflow" }
            files { src .. "frame_generation_vulkan.cpp", gen .. "frame_generation_blobs.cpp",
                    gen .. "ffx_frameinterpolation.cpp", gen .. "ffx_opticalflow.cpp" }
        end
end
