-- D3D12 Framework
-- xmake build configuration

set_project("D3D12Framework")
set_version("1.0.0")
set_xmakever("2.7.0")

-- C++ Standard
set_languages("c++20")

-- Build modes
add_rules("mode.debug", "mode.release")

-- Windows specific
if is_plat("windows") then
    add_defines("UNICODE", "_UNICODE")
    add_defines("NOMINMAX")
    add_defines("WIN32_LEAN_AND_MEAN")
end

-- ImGui third party library
local imgui_dir = "ThirdParty/imgui"
local has_imgui = os.isdir(imgui_dir)

-- Main target
target("D3D12Framework")
    set_kind("binary")
    
    -- Source files
    add_files("Source/**.cpp")
    add_headerfiles("Include/**.hpp", "Include/**.h")
    
    -- Include directories
    add_includedirs("Include")
    
    -- Link DirectX 12 libraries
    add_links("d3d12", "dxgi", "d3dcompiler", "dxguid", "gdi32")
    
    -- ImGui support
    if has_imgui then
        add_files(imgui_dir .. "/imgui.cpp")
        add_files(imgui_dir .. "/imgui_demo.cpp")
        add_files(imgui_dir .. "/imgui_draw.cpp")
        add_files(imgui_dir .. "/imgui_tables.cpp")
        add_files(imgui_dir .. "/imgui_widgets.cpp")
        add_files(imgui_dir .. "/backends/imgui_impl_win32.cpp")
        add_files(imgui_dir .. "/backends/imgui_impl_dx12.cpp")
        add_includedirs(imgui_dir, imgui_dir .. "/backends")
        add_defines("HAS_IMGUI")
    end
    
    -- Debug/Release defines
    if is_mode("debug") then
        add_defines("_DEBUG")
        set_symbols("debug")
        set_optimize("none")
        -- Enable Edit and Continue for MSVC
        if is_plat("windows") then
            add_cxflags("/ZI")
            add_ldflags("/INCREMENTAL")
            -- Use console subsystem in debug mode for easier debugging
            add_ldflags("/SUBSYSTEM:CONSOLE")
        end
    else
        add_defines("NDEBUG")
        set_symbols("hidden")
        set_optimize("fastest")
        -- Use Windows subsystem in release mode (no console)
        if is_plat("windows") then
            add_ldflags("/SUBSYSTEM:WINDOWS")
        end
    end
    
    -- Copy assets after build
    after_build(function (target)
        local target_dir = path.directory(target:targetfile())
        local assets_src = path.join(os.projectdir(), "Assets")
        local assets_dst = path.join(target_dir, "Assets")
        
        if os.isdir(assets_src) then
            print("Copying Assets to " .. assets_dst)
            os.cp(assets_src .. "/*", assets_dst)
        end
    end)

target_end()

--
-- Helper tasks
--

-- Clean build files
task("clean-all")
    on_run(function ()
        os.rm("build")
        os.rm(".xmake")
        print("Cleaned all build files.")
    end)
    set_menu {
        usage = "xmake clean-all",
        description = "Clean all build files including .xmake cache"
    }

-- Generate Visual Studio project
task("vs")
    on_run(function ()
        os.exec("xmake project -k vsxmake -m \"debug,release\"")
        print("Visual Studio project generated in vsxmake2022/")
    end)
    set_menu {
        usage = "xmake vs",
        description = "Generate Visual Studio solution"
    }
