//***************************************************************************************
// Level_Ch20_Shadows.hpp
// 
// Chapter 20: Shadow Mapping - Demonstrates real-time shadow mapping
//***************************************************************************************

#pragma once

#include "Level/Level.hpp"
#include "Graphics/D3D12Helpers.hpp"
#include "Graphics/UploadBuffer.hpp"
#include "Graphics/FrameResource.hpp"
#include "Graphics/RenderItem.hpp"
#include "Graphics/Camera.hpp"
#include "Math/MathHelper.hpp"

namespace Framework
{
    class Level_Ch20_Shadows : public Level
    {
    public:
        Level_Ch20_Shadows() = default;
        ~Level_Ch20_Shadows() override = default;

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

        LEVEL_CLASS_TYPE(Level_Ch20_Shadows)
        const char* GetDescription() const override 
        { return "Chapter 20: Shadow mapping with directional light"; }

    private:
        void UpdateObjectCBs(const GameTimer& timer);
        void UpdateMaterialBuffer(const GameTimer& timer);
        void UpdateMainPassCB(const GameTimer& timer);
        void UpdateShadowPassCB(const GameTimer& timer);
        void UpdateShadowTransform(const GameTimer& timer);

        void LoadTextures();
        void BuildRootSignature();
        void BuildDescriptorHeaps();
        void BuildShadersAndInputLayout();
        void BuildShapeGeometry();
        void BuildSkullGeometry();
        void BuildShadowMapResources();
        void BuildPSOs();
        void BuildFrameResources();
        void BuildMaterials();
        void BuildRenderItems();
        void DrawRenderItems(ID3D12GraphicsCommandList* cmdList, const std::vector<RenderItem*>& items);
        void DrawSceneToShadowMap();

        std::array<const CD3DX12_STATIC_SAMPLER_DESC, 7> GetStaticSamplers();

    private:
        std::vector<UniquePtr<FrameResource>> m_FrameResources;
        FrameResource* m_CurrFrameResource = nullptr;
        int m_CurrFrameResourceIndex = 0;

        ComPtr<ID3D12RootSignature> m_RootSignature;
        ComPtr<ID3D12DescriptorHeap> m_SrvDescriptorHeap;
        ComPtr<ID3D12DescriptorHeap> m_ShadowDsvHeap;

        std::unordered_map<std::string, UniquePtr<MeshGeometry>> m_Geometries;
        std::unordered_map<std::string, UniquePtr<Material>> m_Materials;
        std::unordered_map<std::string, UniquePtr<Texture>> m_Textures;
        std::unordered_map<std::string, ComPtr<ID3DBlob>> m_Shaders;
        std::unordered_map<std::string, ComPtr<ID3D12PipelineState>> m_PSOs;

        std::vector<D3D12_INPUT_ELEMENT_DESC> m_InputLayout;

        std::vector<UniquePtr<RenderItem>> m_AllRitems;
        std::vector<RenderItem*> m_OpaqueRitems;
        RenderItem* m_SkyRitem = nullptr;

        PassConstants m_MainPassCB;
        PassConstants m_ShadowPassCB;

        Camera m_Camera;
        POINT m_LastMousePos = {};

        // Shadow map
        ComPtr<ID3D12Resource> m_ShadowMap;
        D3D12_CPU_DESCRIPTOR_HANDLE m_ShadowMapSrv;
        D3D12_CPU_DESCRIPTOR_HANDLE m_ShadowMapDsv;
        UINT m_ShadowMapWidth = 2048;
        UINT m_ShadowMapHeight = 2048;
        int m_ShadowMapHeapIndex = 0;
        int m_SkyTexHeapIndex = 0;
        int m_NullCubeSrvIndex = 0;

        // Light transforms
        DirectX::XMFLOAT3 m_LightDir = { 0.57735f, -0.57735f, 0.57735f };
        DirectX::XMFLOAT4X4 m_LightView = MathHelper::Identity4x4();
        DirectX::XMFLOAT4X4 m_LightProj = MathHelper::Identity4x4();
        DirectX::XMFLOAT4X4 m_ShadowTransform = MathHelper::Identity4x4();
        
        DirectX::BoundingSphere m_SceneBounds;
        float m_LightRotationAngle = 0.0f;
    };
} // namespace Framework
