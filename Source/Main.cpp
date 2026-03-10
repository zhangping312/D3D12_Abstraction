//***************************************************************************************
// Main.cpp
// 
// Application entry point.
// Registers all levels and starts the main application loop.
//***************************************************************************************

#include "Core/Application.hpp"
#include "Level/LevelManager.hpp"
#include <iostream>

// Chapter 4
#include "Levels/Level_Ch04_InitDirect3D.hpp"

// Chapter 6
#include "Levels/Level_Ch06_Box.hpp"

// Chapter 7
#include "Levels/Level_Ch07_Shapes.hpp"
#include "Levels/Level_Ch07_LandAndWaves.hpp"

// Chapter 8
#include "Levels/Level_Ch08_LitColumns.hpp"
#include "Levels/Level_Ch08_LitWaves.hpp"

// Chapter 9
#include "Levels/Level_Ch09_Crate.hpp"
#include "Levels/Level_Ch09_TexWaves.hpp"

// Chapter 10
#include "Levels/Level_Ch10_Blend.hpp"

// Chapter 11
#include "Levels/Level_Ch11_Stencil.hpp"

// Chapter 12
#include "Levels/Level_Ch12_TreeBillboards.hpp"

// Chapter 13
#include "Levels/Level_Ch13_VecAdd.hpp"
#include "Levels/Level_Ch13_Blur.hpp"
#include "Levels/Level_Ch13_WavesCS.hpp"
#include "Levels/Level_Ch13_SobelFilter.hpp"

// Chapter 14
#include "Levels/Level_Ch14_BasicTessellation.hpp"
#include "Levels/Level_Ch14_BezierPatch.hpp"

// Chapter 15
#include "Levels/Level_Ch15_CameraAndDynamicIndexing.hpp"

// Chapter 16
#include "Levels/Level_Ch16_InstancingAndCulling.hpp"

// Chapter 17
#include "Levels/Level_Ch17_Picking.hpp"

// Chapter 18
#include "Levels/Level_Ch18_CubeMap.hpp"
#include "Levels/Level_Ch18_DynamicCube.hpp"

// Chapter 19
#include "Levels/Level_Ch19_NormalMap.hpp"

// Chapter 20
#include "Levels/Level_Ch20_Shadows.hpp"

// Chapter 21
#include "Levels/Level_Ch21_SSAO.hpp"

// Chapter 22
#include "Levels/Level_Ch22_Quaternions.hpp"

// Chapter 23
#include "Levels/Level_Ch23_SkinnedMesh.hpp"

using namespace Framework;

//=============================================================================
// RegisterAllLevels - Register all available levels/demos
//=============================================================================
void RegisterAllLevels()
{
    auto& mgr = LevelManager::Instance();

    // Chapter 4: Direct3D Initialization
    mgr.RegisterLevel<Level_Ch04_InitDirect3D>(
        "Basic D3D12 initialization with screen clear");

    // Chapter 6: Drawing in Direct3D
    mgr.RegisterLevel<Level_Ch06_Box>(
        "Drawing a colored box with vertex/index buffers");

    // Chapter 7: Drawing in Direct3D Part II
    mgr.RegisterLevel<Level_Ch07_Shapes>(
        "Drawing multiple geometric shapes (box, cylinder, sphere, grid)");
    mgr.RegisterLevel<Level_Ch07_LandAndWaves>(
        "Procedural terrain with dynamic wave simulation");

    // Chapter 8: Lighting
    mgr.RegisterLevel<Level_Ch08_LitColumns>(
        "Lighting with columns and directional light");
    mgr.RegisterLevel<Level_Ch08_LitWaves>(
        "Lighting with dynamic waves and terrain");

    // Chapter 9: Texturing
    mgr.RegisterLevel<Level_Ch09_Crate>(
        "Basic texture mapping on a crate");
    mgr.RegisterLevel<Level_Ch09_TexWaves>(
        "Textured waves with animated UV coordinates");

    // Chapter 10: Blending
    mgr.RegisterLevel<Level_Ch10_Blend>(
        "Alpha blending with transparent water and wire fence");

    // Chapter 11: Stenciling
    mgr.RegisterLevel<Level_Ch11_Stencil>(
        "Stencil buffer for mirror reflections and planar shadows");

    // Chapter 12: The Geometry Shader
    mgr.RegisterLevel<Level_Ch12_TreeBillboards>(
        "Geometry shader for tree billboards");

    // Chapter 13: The Compute Shader
    mgr.RegisterLevel<Level_Ch13_VecAdd>(
        "Compute shader for GPU vector addition");
    mgr.RegisterLevel<Level_Ch13_Blur>(
        "Compute shader Gaussian blur post-processing");
    mgr.RegisterLevel<Level_Ch13_WavesCS>(
        "GPU-based wave simulation using compute shader");
    mgr.RegisterLevel<Level_Ch13_SobelFilter>(
        "Sobel edge detection using compute shader");

    // Chapter 14: The Tessellation Stages
    mgr.RegisterLevel<Level_Ch14_BasicTessellation>(
        "Basic hardware tessellation with quad patches");
    mgr.RegisterLevel<Level_Ch14_BezierPatch>(
        "Bezier surface patch tessellation");

    // Chapter 15: First Person Camera and Dynamic Indexing
    mgr.RegisterLevel<Level_Ch15_CameraAndDynamicIndexing>(
        "First person camera with WASD controls and dynamic indexing");

    // Chapter 16: Instancing and Frustum Culling
    mgr.RegisterLevel<Level_Ch16_InstancingAndCulling>(
        "Hardware instancing with frustum culling");

    // Chapter 17: Picking
    mgr.RegisterLevel<Level_Ch17_Picking>(
        "Object picking with ray-mesh intersection");

    // Chapter 18: Cube Mapping
    mgr.RegisterLevel<Level_Ch18_CubeMap>(
        "Environment mapping with static cube map");
    mgr.RegisterLevel<Level_Ch18_DynamicCube>(
        "Dynamic environment mapping (render-to-cube-map)");

    // Chapter 19: Normal Mapping
    mgr.RegisterLevel<Level_Ch19_NormalMap>(
        "Normal mapping for surface detail");

    // Chapter 20: Shadow Mapping
    mgr.RegisterLevel<Level_Ch20_Shadows>(
        "Shadow mapping with PCF filtering");

    // Chapter 21: Ambient Occlusion
    mgr.RegisterLevel<Level_Ch21_SSAO>(
        "Screen-Space Ambient Occlusion");

    // Chapter 22: Quaternions
    mgr.RegisterLevel<Level_Ch22_Quaternions>(
        "Quaternion rotations and animation");

    // Chapter 23: Character Animation
    mgr.RegisterLevel<Level_Ch23_SkinnedMesh>(
        "Skeletal animation with skinned mesh");
}

//=============================================================================
// AppMain - Common application entry point logic
//=============================================================================
int AppMain(HINSTANCE hInstance)
{
    // Enable run-time memory check for debug builds
#if defined(DEBUG) || defined(_DEBUG)
    _CrtSetDbgFlag(_CRTDBG_ALLOC_MEM_DF | _CRTDBG_LEAK_CHECK_DF);
#endif

    try
    {
        // Register all available levels
        RegisterAllLevels();

        // Create application with default config
        ApplicationConfig config;
        config.Title  = L"D3D12 Framework - Introduction to 3D Game Programming with DirectX 12";
        config.Width  = 1280;
        config.Height = 720;

        Application app(hInstance, config);

        // Load the first level by default
        auto& levels = LevelManager::Instance().GetRegisteredLevels();
        if (!levels.empty())
        {
            LevelManager::Instance().LoadLevel(levels[0].Name, &app);
        }

        // Run the main loop
        return app.Run();
    }
    catch (DxException& e)
    {
        std::wcerr << L"DxException: " << e.ToString() << std::endl;
        MessageBox(nullptr, e.ToString().c_str(), L"HR Failed", MB_OK);
        return -1;
    }
    catch (std::exception& e)
    {
        std::cerr << "Exception: " << e.what() << std::endl;
        MessageBoxA(nullptr, e.what(), "Exception", MB_OK);
        return -1;
    }
}

//=============================================================================
// Entry Points
// Debug mode:   Console application (main)
// Release mode: Windows GUI application (WinMain)
//=============================================================================
#if defined(DEBUG) || defined(_DEBUG)
// Console entry point for Debug mode
int main(int argc, char* argv[])
{
    std::cout << "=== D3D12 Framework (Debug Mode) ===" << std::endl;
    std::cout << "Press Left/Right arrow keys to switch levels" << std::endl;
    std::cout << "Press ESC to exit" << std::endl;
    std::cout << "=====================================" << std::endl;
    return AppMain(GetModuleHandle(nullptr));
}
#else
// Windows GUI entry point for Release mode
int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE prevInstance, PSTR cmdLine, int showCmd)
{
    return AppMain(hInstance);
}
#endif
