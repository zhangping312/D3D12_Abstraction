//***************************************************************************************
// Level_Ch14_BasicTessellation.hpp
// 
// Chapter 14: Basic Tessellation - Demonstrates hardware tessellation
//***************************************************************************************

#pragma once

#include "Level/Level.hpp"
#include "Graphics/D3D12Helpers.hpp"
#include "Graphics/UploadBuffer.hpp"
#include "Graphics/FrameResource.hpp"
#include "Graphics/RenderItem.hpp"
#include "Math/MathHelper.hpp"

namespace Framework
{
    class Level_Ch14_BasicTessellation : public Level
    {
    public:
        Level_Ch14_BasicTessellation() = default;
        ~Level_Ch14_BasicTessellation() override = default;

        void OnLoad(Application* app) override;
        void OnUnload() override;
        void OnResize(uint32 width, uint32 height) override;
        void Update(const GameTimer& timer) override;
        void Render(const GameTimer& timer) override;
        void OnGUI() override;
        void OnMouseDown(WPARAM btnState, int x, int y) override;
        void OnMouseUp(WPARAM btnState, int x, int y) override;
        void OnMouseMove(WPARAM btnState, int x, int y) override;

        LEVEL_CLASS_TYPE(Level_Ch14_BasicTessellation)
        const char* GetDescription() const override 
        { return "Chapter 14: Basic tessellation with quad patch"; }

    private:
        void UpdateObjectCBs(const GameTimer& timer);
        void UpdateMainPassCB(const GameTimer& timer);

        void BuildRootSignature();
        void BuildDescriptorHeaps();
        void BuildShadersAndInputLayout();
        void BuildQuadPatchGeometry();
        void BuildPSOs();
        void BuildFrameResources();
        void BuildRenderItems();
        void DrawRenderItems(ID3D12GraphicsCommandList* cmdList, const std::vector<RenderItem*>& items);

    private:
        std::vector<UniquePtr<FrameResource>> m_FrameResources;
        FrameResource* m_CurrFrameResource = nullptr;
        int m_CurrFrameResourceIndex = 0;

        ComPtr<ID3D12RootSignature> m_RootSignature;

        std::unordered_map<std::string, UniquePtr<MeshGeometry>> m_Geometries;
        std::unordered_map<std::string, ComPtr<ID3DBlob>> m_Shaders;
        std::unordered_map<std::string, ComPtr<ID3D12PipelineState>> m_PSOs;

        std::vector<D3D12_INPUT_ELEMENT_DESC> m_InputLayout;

        std::vector<UniquePtr<RenderItem>> m_AllRitems;
        std::vector<RenderItem*> m_OpaqueRitems;

        PassConstants m_MainPassCB;

        DirectX::XMFLOAT3 m_EyePos = { 0.0f, 0.0f, 0.0f };
        DirectX::XMFLOAT4X4 m_View = MathHelper::Identity4x4();
        DirectX::XMFLOAT4X4 m_Proj = MathHelper::Identity4x4();

        float m_Theta = 1.5f * DirectX::XM_PI;
        float m_Phi = 0.2f * DirectX::XM_PI;
        float m_Radius = 15.0f;

        POINT m_LastMousePos = {};
    };
} // namespace Framework
