//***************************************************************************************
// Level_Ch07_Shapes.hpp
// 
// Chapter 7: Drawing in Direct3D Part II - Shapes Demo
// Demonstrates drawing multiple geometric shapes.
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
    class Level_Ch07_Shapes : public Level
    {
    public:
        Level_Ch07_Shapes() = default;
        ~Level_Ch07_Shapes() override = default;

        void OnLoad(Application* app) override;
        void OnUnload() override;
        void OnResize(uint32 width, uint32 height) override;
        void Update(const GameTimer& timer) override;
        void Render(const GameTimer& timer) override;
        void OnGUI() override;
        void OnMouseDown(WPARAM btnState, int x, int y) override;
        void OnMouseUp(WPARAM btnState, int x, int y) override;
        void OnMouseMove(WPARAM btnState, int x, int y) override;
        void OnKeyDown(WPARAM key) override;

        LEVEL_CLASS_TYPE(Level_Ch07_Shapes)
        const char* GetDescription() const override 
        { return "Chapter 7: Drawing multiple geometric shapes (box, cylinder, sphere, grid)"; }

    private:
        void OnKeyboardInput(const GameTimer& timer);
        void BuildDescriptorHeaps();
        void BuildConstantBufferViews();
        void BuildRootSignature();
        void BuildShadersAndInputLayout();
        void BuildShapeGeometry();
        void BuildPSOs();
        void BuildFrameResources();
        void BuildRenderItems();
        void DrawRenderItems(ID3D12GraphicsCommandList* cmdList, const std::vector<RenderItem*>& items);
        void UpdateObjectCBs(const GameTimer& timer);
        void UpdateMainPassCB(const GameTimer& timer);
        void UpdateCamera(const GameTimer& timer);

    private:
        std::vector<UniquePtr<FrameResource>> m_FrameResources;
        FrameResource* m_CurrFrameResource = nullptr;
        int m_CurrFrameResourceIndex = 0;

        ComPtr<ID3D12RootSignature> m_RootSignature;
        ComPtr<ID3D12DescriptorHeap> m_CbvHeap;
        std::unordered_map<std::string, UniquePtr<MeshGeometry>> m_Geometries;
        std::unordered_map<std::string, ComPtr<ID3DBlob>> m_Shaders;
        std::unordered_map<std::string, ComPtr<ID3D12PipelineState>> m_PSOs;
        std::vector<D3D12_INPUT_ELEMENT_DESC> m_InputLayout;
        std::vector<UniquePtr<RenderItem>> m_AllRitems;
        std::vector<RenderItem*> m_OpaqueRitems;

        PassConstants m_MainPassCB;
        uint32 m_PassCbvOffset = 0;
        bool m_IsWireframe = false;

        DirectX::XMFLOAT3 m_EyePos = { 0.0f, 0.0f, 0.0f };
        DirectX::XMFLOAT4X4 m_View = MathHelper::Identity4x4();
        DirectX::XMFLOAT4X4 m_Proj = MathHelper::Identity4x4();

        float m_Theta = 1.5f * DirectX::XM_PI;
        float m_Phi = 0.2f * DirectX::XM_PI;
        float m_Radius = 15.0f;
        POINT m_LastMousePos = {};
    };
} // namespace Framework
