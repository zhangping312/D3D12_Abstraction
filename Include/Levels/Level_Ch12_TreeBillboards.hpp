//***************************************************************************************
// Level_Ch12_TreeBillboards.hpp
// 
// Chapter 12: The Geometry Shader - Tree Billboards
// Demonstrates geometry shader for point sprite expansion.
//***************************************************************************************

#pragma once

#include "Level/Level.hpp"
#include "Graphics/D3D12Helpers.hpp"
#include "Graphics/UploadBuffer.hpp"
#include "Graphics/FrameResource.hpp"
#include "Graphics/RenderItem.hpp"
#include "Graphics/Waves.hpp"
#include "Math/MathHelper.hpp"

namespace Framework
{
    class Level_Ch12_TreeBillboards : public Level
    {
    public:
        Level_Ch12_TreeBillboards() = default;
        ~Level_Ch12_TreeBillboards() override = default;

        void OnLoad(Application* app) override;
        void OnUnload() override;
        void OnResize(uint32 width, uint32 height) override;
        void Update(const GameTimer& timer) override;
        void Render(const GameTimer& timer) override;
        void OnGUI() override;
        void OnMouseDown(WPARAM btnState, int x, int y) override;
        void OnMouseUp(WPARAM btnState, int x, int y) override;
        void OnMouseMove(WPARAM btnState, int x, int y) override;

        LEVEL_CLASS_TYPE(Level_Ch12_TreeBillboards)
        const char* GetDescription() const override 
        { return "Chapter 12: Geometry shader for tree billboards (point sprites)"; }

    private:
        void BuildResources();
        void UpdateCamera(const GameTimer& timer);
        void UpdateMainPassCB(const GameTimer& timer);

    private:
        std::vector<UniquePtr<FrameResource>> m_FrameResources;
        FrameResource* m_CurrFrameResource = nullptr;
        int m_CurrFrameResourceIndex = 0;

        ComPtr<ID3D12RootSignature> m_RootSignature;
        ComPtr<ID3D12DescriptorHeap> m_SrvDescriptorHeap;
        std::unordered_map<std::string, ComPtr<ID3DBlob>> m_Shaders;
        std::unordered_map<std::string, ComPtr<ID3D12PipelineState>> m_PSOs;
        PassConstants m_MainPassCB;

        DirectX::XMFLOAT3 m_EyePos = { 0.0f, 0.0f, 0.0f };
        DirectX::XMFLOAT4X4 m_View = MathHelper::Identity4x4();
        DirectX::XMFLOAT4X4 m_Proj = MathHelper::Identity4x4();

        float m_Theta = 1.5f * DirectX::XM_PI;
        float m_Phi = DirectX::XM_PIDIV2 - 0.1f;
        float m_Radius = 50.0f;
        POINT m_LastMousePos = {};
    };
} // namespace Framework
