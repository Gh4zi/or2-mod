-- Extended Linux checks. Keep the small default host build independent of game assets.
return function(out, manifest, selected)
    local input = assert(io.open("tools/premake/" .. (manifest or "targets") .. ".json", "r"))
    local catalog = json.decode(input:read("*a"))
    input:close()
    local projects = catalog.projects
    local enhanced = os.getenv("OR2_ENHANCEMENTS") ~= "OFF"

    local function dependencies(target)
        local result, seen = {}, {}
        local function visit(name)
            if seen[name] then return end
            seen[name] = true
            local dep = projects[name]
            if dep then
                for _, child in ipairs(dep.links or {}) do visit(child) end
            end
            table.insert(result, 1, name)
        end
        if target.runtime then visit("outrun_native_runtime") end
        for _, name in ipairs(target.links or {}) do visit(name) end
        return result
    end

    targetdir(out)
    if manifest == "vita-tests" then
        local reference = os.getenv("OR2_QUEUE_REFERENCE")
        if reference then
            projects.node_radius_check = {
                files = { "platforms/vita/tests/node_radius_check.cpp", reference,
                    "build/vita-tests/opt/src/client/game/platform/pc_render_queue.cpp",
                    "src/client/game/driving/pc_matrix_stack.cpp", "src/client/game/driving/pc_driving.cpp",
                    "src/client/game/driving/pc_d3dx.cpp", "src/client/game/driving/pc_x87.cpp" },
                includes = { "build/vita-tests/opt/src", "platforms/vita/opt/src" },
                defines = { "OR2_ENHANCEMENTS=0", "OR2_X87_FAST=1", "OR2_X87_CHEAP=1",
                            "OR2_X87_CHEAP_RENDER=1", "OR2_F24_OFF=1" },
                options = { "-ffunction-sections", "-fdata-sections" },
                linkoptions = { "-Wl,--gc-sections",
                    "-Wl,--wrap=_ZN6outrun7driving16pc_matrix_vectorERKNS0_13PcMatrixStackERKNS0_11CourseProbeE" }
            }
        end
        local overlay = not selected
        if selected then
            local target = assert(projects[selected], "Unknown Vita host check: " .. selected)
            projects = { [selected] = target }
            for _, paths in ipairs({target.files or {}, target.includes or {}}) do
                for _, name in ipairs(paths) do
                    if name:find(out .. "/opt/", 1, true) == 1 then overlay = true end
                end
            end
        end
        if overlay then
            local ok = os.execute("python3 platforms/vita/opt/apply_patches.py . build/vita-tests/opt")
            assert(ok == true or ok == 0, "Vita overlay failed")
        end
    else
        defines { enhanced and "OR2_ENHANCEMENTS=1" or "OR2_ENHANCEMENTS=0" }
    end
    if os.getenv("OR2_DEV_REPLAY") == "ON" then defines { "OR2_DEV_REPLAY=1" } end
    if os.getenv("OR2_GAMEPLAY_DIAGNOSTICS") == "ON" then
        defines { "OR2_GAMEPLAY_DIAGNOSTICS=1" }
        -- Surface census checks need the host-only render state capture path.
        if manifest ~= "vita-tests" then defines { "OR2_DEV_HOST_HOOKS=1" } end
    end
    if os.getenv("OR2_X87_FAST") == "ON" then defines { "OR2_X87_FAST=1" } end
    filter "files:**/game_ref_tr.cpp"
        defines { "OR2_TR_COVERAGE" }
    filter {}

    local names = {}
    for name, target in pairs(projects) do
        if not target.optional or os.getenv(target.optional) == "ON" then
            table.insert(names, name)
        end
    end
    table.sort(names)
    for _, name in ipairs(names) do
        local target = projects[name]
        project(name)
        kind(target.lib and "StaticLib" or "ConsoleApp")
        if target.shared then files(catalog.shared) end
        files(target.files or { "tools/tests/" .. name .. ".cpp" })
        if name == "audio_mix_optimized" then
            -- Use the Vita declarations when compiling the shared comparison fixture.
            buildoptions { '-iquote "' .. path.getabsolute(out .. "/opt/src/client/game") .. '"' }
        end
        if name == "test_ps5_input" then includedirs { "platforms/ps5/source" } end
        if target.includes then includedirs(target.includes) end
        if target.defines then defines(target.defines) end
        if target.options then buildoptions(target.options) end
        if target.linkoptions then linkoptions(target.linkoptions) end
        if not target.lib then links(dependencies(target)) end
        if not enhanced and target.shared then
            for _, source in ipairs(catalog.shared) do
                if source:match("^src/client/component/enhancements/") and
                   not source:match("/video.cpp$") and not source:match("/gpu_backend.cpp$") then
                    removefiles { source }
                end
            end
            files { "src/client/component/enhancements/video.cpp", "src/client/component/enhancements/gpu_backend.cpp" }
        end
        if name == "host_nro" and os.getenv("OR2_VITA_HOST") == "1" then
            for _, unit in ipairs({"render_worker", "vita_audio_lock", "vita_audio_options",
                                   "vita_at3_stub", "psp_stage_data", "psp_stage_runtime", "vita_actor_pack"}) do
                files { "src/client/game/platform/" .. unit .. ".cpp" }
            end
        end
        if name == "compare_pc" then
            filter "files:**/compat32.S"
                buildcommands { "cc -c %{file.abspath} -o %{cfg.objdir}/compat32.o" }
                buildoutputs { "%{cfg.objdir}/compat32.o" }
            filter {}
        end
    end
end
