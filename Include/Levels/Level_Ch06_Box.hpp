//***************************************************************************************
// Level_Ch06_Box.hpp
// 
// Chapter 6: Drawing in Direct3D - Box Demo
// Demonstrates drawing a colored box using vertex/index buffers.
//***************************************************************************************

#pragma once

#include "Level/Level.hpp"
#include "Graphics/D3D12Helpers.hpp"
#include "Graphics/UploadBuffer.hpp"
#include "Math/MathHelper.hpp"

namespace Framework
{
    class Level_Ch06_Box : public Level
    {
    public:
        Level_Ch06_Box() = default;
        ~Level_Ch06_Box() override = default;

        void OnLoad(Application* app) override;
        void OnUnload() override;
        void OnResize(uint32 width, uint32 height) override;

        void Update(const GameTimer& timer) override;
        void Render(const GameTimer& timer) override;
        void OnGUI() override;

        void OnMouseDown(WPARAM btnState, int x, int y) override;
        void OnMouseUp(WPARAM btnState, int x, int y) override;
        void OnMouseMove(WPARAM btnState, int x, int y) override;

        LEVEL_CLASS_TYPE(Level_Ch06_Box)
        
        const char* GetDescription() const override 
        { 
            return "Chapter 6: Drawing in Direct3D - Colored Box with vertex/index buffers"; 
        }

    private:
        struct Vertex
        {
            DirectX::XMFLOAT3 Pos;
            DirectX::XMFLOAT4 Color;
        };

        struct ObjectConstants
        {
            DirectX::XMFLOAT4X4 WorldViewProj = MathHelper::Identity4x4();
        };

        void BuildDescriptorHeaps();
        void BuildConstantBuffers();
        void BuildRootSignature();
        void BuildShadersAndInputLayout();
        void BuildBoxGeometry();
        void BuildPSO();

    private:
        ComPtr<ID3D12RootSignature>  m_RootSignature = nullptr;
        ComPtr<ID3D12DescriptorHeap> m_CbvHeap       = nullptr;

        UniquePtr<UploadBuffer<ObjectConstants>> m_ObjectCB = nullptr;
        UniquePtr<MeshGeometry> m_BoxGeo = nullptr;

        ComPtr<ID3DBlob> m_VsByteCode = nullptr;
        ComPtr<ID3DBlob> m_PsByteCode = nullptr;

        std::vector<D3D12_INPUT_ELEMENT_DESC> m_InputLayout;

        ComPtr<ID3D12PipelineState> m_PSO = nullptr;

        DirectX::XMFLOAT4X4 m_World = MathHelper::Identity4x4();
        DirectX::XMFLOAT4X4 m_View  = MathHelper::Identity4x4();
        DirectX::XMFLOAT4X4 m_Proj  = MathHelper::Identity4x4();

        float m_Theta  = 1.5f * DirectX::XM_PI;
        float m_Phi    = DirectX::XM_PIDIV4;
        float m_Radius = 5.0f;

        POINT m_LastMousePos = {};
    };

} // namespace Framework
