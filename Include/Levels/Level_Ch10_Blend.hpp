//***************************************************************************************
// Level_Ch10_Blend.hpp
// 
// Chapter 10: Blending - Blend Demo
// Demonstrates alpha blending with transparent water and alpha-tested fence.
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
    class Level_Ch10_Blend : public Level
    {
    public:
        Level_Ch10_Blend() = default;
        ~Level_Ch10_Blend() override = default;

        void OnLoad(Application* app) override;
        void OnUnload() override;
        void OnResize(uint32 width, uint32 height) override;
        void Update(const GameTimer& timer) override;
        void Render(const GameTimer& timer) override;
        void OnGUI() override;
        void OnMouseDown(WPARAM btnState, int x, int y) override;
        void OnMouseUp(WPARAM btnState, int x, int y) override;
        void OnMouseMove(WPARAM btnState, int x, int y) override;

        LEVEL_CLASS_TYPE(Level_Ch10_Blend)
        const char* GetDescription() const override 
        { return "Chapter 10: Alpha blending with transparent water and alpha-tested fence"; }

    private:
        void UpdateCamera(const GameTimer& timer);
        void AnimateMaterials(const GameTimer& timer);
        void UpdateObjectCBs(const GameTimer& timer);
        void UpdateMaterialCBs(const GameTimer& timer);
        void UpdateMainPassCB(const GameTimer& timer);
        void UpdateWaves(const GameTimer& timer);

        void LoadTextures();
        void BuildRootSignature();
        void BuildDescriptorHeaps();
        void BuildShadersAndInputLayout();
        void BuildLandGeometry();
        void BuildWavesGeometry();
        void BuildBoxGeometry();
        void BuildPSOs();
        void BuildFrameResources();
        void BuildMaterials();
        void BuildRenderItems();
        void DrawRenderItems(ID3D12GraphicsCommandList* cmdList, const std::vector<RenderItem*>& items);

        float GetHillsHeight(float x, float z) const;
        DirectX::XMFLOAT3 GetHillsNormal(float x, float z) const;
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

        RenderItem* m_WavesRitem = nullptr;
        std::vector<UniquePtr<RenderItem>> m_AllRitems;
        std::vector<RenderItem*> m_OpaqueRitems;
        std::vector<RenderItem*> m_TransparentRitems;
        std::vector<RenderItem*> m_AlphaTestedRitems;

        UniquePtr<Waves> m_Waves;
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
