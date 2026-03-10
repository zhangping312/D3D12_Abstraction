//***************************************************************************************
// Level_Ch04_InitDirect3D.hpp
// 
// Chapter 4: Direct3D Initialization Demo
// Demonstrates basic D3D12 initialization with a clear color.
//***************************************************************************************

#pragma once

#include "Level/Level.hpp"

namespace Framework
{
    class Level_Ch04_InitDirect3D : public Level
    {
    public:
        Level_Ch04_InitDirect3D() = default;
        ~Level_Ch04_InitDirect3D() override = default;

        void OnLoad(Application* app) override;
        void OnUnload() override;
        void OnResize(uint32 width, uint32 height) override;

        void Update(const GameTimer& timer) override;
        void Render(const GameTimer& timer) override;
        void OnGUI() override;

        LEVEL_CLASS_TYPE(Level_Ch04_InitDirect3D)
        
        const char* GetDescription() const override 
        { 
            return "Chapter 4: Direct3D Initialization - Basic D3D12 setup with clear color"; 
        }

    private:
        DirectX::XMFLOAT4 m_ClearColor = { 0.1f, 0.1f, 0.2f, 1.0f };
    };

} // namespace Framework
