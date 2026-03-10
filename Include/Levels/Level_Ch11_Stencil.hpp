//***************************************************************************************
// Level_Ch11_Stencil.hpp
// 
// Chapter 11: Stenciling - Stencil Demo
// Demonstrates stencil buffer for planar reflections and shadows.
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
    class Level_Ch11_Stencil : public Level
    {
    public:
        Level_Ch11_Stencil() = default;
        ~Level_Ch11_Stencil() override = default;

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

        LEVEL_CLASS_TYPE(Level_Ch11_Stencil)
        const char* GetDescription() const override 
        { return "Chapter 11: Stencil buffer for planar reflections and shadows"; }

    private:
        void UpdateCamera(const GameTimer& timer);
        void UpdateObjectCBs(const GameTimer& timer);
        void UpdateMaterialCBs(const GameTimer& timer);
        void UpdateMainPassCB(const GameTimer& timer);
        void UpdateReflectedPassCB(const GameTimer& timer);

        void LoadTextures();
        void BuildRootSignature();
        void BuildDescriptorHeaps();
        void BuildShadersAndInputLayout();
        void BuildRoomGeometry();
        void BuildSkullGeometry();
        void BuildPSOs();
        void BuildFrameResources();
        void BuildMaterials();
        void BuildRenderItems();
        void DrawRenderItems(ID3D12GraphicsCommandList* cmdList, const std::vector<RenderItem*>& items);

        std::array<const CD3DX12_STATIC_SAMPLER_DESC, 6> GetStaticSamplers();

    private:
        std::vector<UniquePtr<FrameResource>> m_FrameResources;
        FrameResource* m_CurrFrameResource = nullptr;
        int m_CurrFrameResourceIndex = 0;

        UINT m_CbvSrvDescriptorSize = 0;

        ComPtr<ID3D12RootSignature> m_RootSignature;
        ComPtr<ID3D12DescriptorHeap> m_SrvDescriptorHeap;

        std::unordered_map<std::string, UniquePtr<MeshGeometry>> m_Geometries;
        std::unordered_map<std::string, UniquePtr<Material>> m_Materials;
        std::unordered_map<std::string, UniquePtr<Texture>> m_Textures;
        std::unordered_map<std::string, ComPtr<ID3DBlob>> m_Shaders;
        std::unordered_map<std::string, ComPtr<ID3D12PipelineState>> m_PSOs;

        std::vector<D3D12_INPUT_ELEMENT_DESC> m_InputLayout;

        // Render items by layer
        RenderItem* m_SkullRitem = nullptr;
        RenderItem* m_ReflectedSkullRitem = nullptr;
        RenderItem* m_ShadowedSkullRitem = nullptr;

        std::vector<UniquePtr<RenderItem>> m_AllRitems;
        std::vector<RenderItem*> m_OpaqueRitems;
        std::vector<RenderItem*> m_MirrorRitems;
        std::vector<RenderItem*> m_ReflectedRitems;
        std::vector<RenderItem*> m_TransparentRitems;
        std::vector<RenderItem*> m_ShadowRitems;

        PassConstants m_MainPassCB;
        PassConstants m_ReflectedPassCB;

        DirectX::XMFLOAT3 m_SkullTranslation = { 0.0f, 1.0f, -5.0f };

        DirectX::XMFLOAT3 m_EyePos = { 0.0f, 0.0f, 0.0f };
        DirectX::XMFLOAT4X4 m_View = MathHelper::Identity4x4();
        DirectX::XMFLOAT4X4 m_Proj = MathHelper::Identity4x4();

        float m_Theta = 1.24f * DirectX::XM_PI;
        float m_Phi = 0.42f * DirectX::XM_PI;
        float m_Radius = 12.0f;
        POINT m_LastMousePos = {};
    };
} // namespace Framework
