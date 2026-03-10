//***************************************************************************************
// Prerequisites.hpp
// 
// Common includes, type definitions, and forward declarations for the Framework.
// Following DiligentEngine coding standards.
//***************************************************************************************

#pragma once

//=============================================================================
// Platform Detection
//=============================================================================
#if defined(_WIN32) || defined(_WIN64)
    #define PLATFORM_WINDOWS 1
#else
    #error "Unsupported platform"
#endif

//=============================================================================
// Debug Configuration
//=============================================================================
#if defined(DEBUG) || defined(_DEBUG)
    #define FW_DEBUG 1
    #define _CRTDBG_MAP_ALLOC
    #include <crtdbg.h>
#endif

//=============================================================================
// Windows Headers
//=============================================================================
#ifndef WIN32_LEAN_AND_MEAN
    #define WIN32_LEAN_AND_MEAN
#endif

#ifndef NOMINMAX
    #define NOMINMAX
#endif

#include <windows.h>
#include <windowsx.h>
#include <wrl/client.h>

//=============================================================================
// DirectX 12 Headers
//=============================================================================
#include <dxgi1_6.h>
#include <d3d12.h>
#include <D3Dcompiler.h>
#include <DirectXMath.h>
#include <DirectXPackedVector.h>
#include <DirectXColors.h>
#include <DirectXCollision.h>

//=============================================================================
// C++ Standard Library
//=============================================================================
#include <string>
#include <string_view>
#include <memory>
#include <vector>
#include <array>
#include <unordered_map>
#include <map>
#include <functional>
#include <algorithm>
#include <cstdint>
#include <cassert>
#include <stdexcept>
#include <fstream>
#include <sstream>
#include <filesystem>

//=============================================================================
// Type Aliases
//=============================================================================
namespace Framework
{
    // Integral types
    using int8   = std::int8_t;
    using int16  = std::int16_t;
    using int32  = std::int32_t;
    using int64  = std::int64_t;
    using uint8  = std::uint8_t;
    using uint16 = std::uint16_t;
    using uint32 = std::uint32_t;
    using uint64 = std::uint64_t;

    // Floating point types
    using float32 = float;
    using float64 = double;

    // Smart pointer aliases
    template<typename T>
    using UniquePtr = std::unique_ptr<T>;

    template<typename T>
    using SharedPtr = std::shared_ptr<T>;

    template<typename T>
    using WeakPtr = std::weak_ptr<T>;

    // COM pointer alias
    template<typename T>
    using ComPtr = Microsoft::WRL::ComPtr<T>;

    // Factory functions
    template<typename T, typename... Args>
    UniquePtr<T> MakeUnique(Args&&... args)
    {
        return std::make_unique<T>(std::forward<Args>(args)...);
    }

    template<typename T, typename... Args>
    SharedPtr<T> MakeShared(Args&&... args)
    {
        return std::make_shared<T>(std::forward<Args>(args)...);
    }
}

//=============================================================================
// Macros
//=============================================================================
#define FW_NONCOPYABLE(ClassName) \
    ClassName(const ClassName&) = delete; \
    ClassName& operator=(const ClassName&) = delete;

#define FW_NONMOVABLE(ClassName) \
    ClassName(ClassName&&) = delete; \
    ClassName& operator=(ClassName&&) = delete;

#define FW_DEFAULT_MOVABLE(ClassName) \
    ClassName(ClassName&&) = default; \
    ClassName& operator=(ClassName&&) = default;

#define FW_SAFE_RELEASE(x) { if(x) { (x)->Release(); (x) = nullptr; } }

//=============================================================================
// Assertion Macros
//=============================================================================
#if FW_DEBUG
    #define FW_ASSERT(condition, message) \
        do { \
            if (!(condition)) { \
                OutputDebugStringA("Assertion failed: " #condition "\n"); \
                OutputDebugStringA(message); \
                OutputDebugStringA("\n"); \
                __debugbreak(); \
            } \
        } while(false)
#else
    #define FW_ASSERT(condition, message) ((void)0)
#endif

#define FW_VERIFY(condition, message) \
    do { \
        if (!(condition)) { \
            throw std::runtime_error(message); \
        } \
    } while(false)

//=============================================================================
// Pragma Linking
//=============================================================================
#pragma comment(lib, "d3d12.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "d3dcompiler.lib")
#pragma comment(lib, "dxguid.lib")
