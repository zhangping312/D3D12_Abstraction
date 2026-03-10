//***************************************************************************************
// Level_Ch22_Quaternions.hpp
// 
// Chapter 22: Quaternions - Demonstrates quaternion-based rotations and animation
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
    class Level_Ch22_Quaternions : public Level
    {
    public:
        Level_Ch22_Quaternions() = default;
        ~Level_Ch22_Quaternions() override = default;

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

        LEVEL_CLASS_TYPE(Level_Ch22_Quaternions)
        const char* GetDescription() const override 
        { return "Chapter 22: Quaternion rotations and animation"; }

    private:
        void UpdateObjectCBs(const GameTimer& timer);
        void UpdateMaterialBuffer(const GameTimer& timer);
        void UpdateMainPassCB(const GameTimer& timer);

        void LoadTextures();
        void BuildRootSignature();
        void BuildDescriptorHeaps();
        void BuildShadersAndInputLayout();
        void BuildSkullGeometry();
        void BuildShapeGeometry();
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

        ComPtr<ID3D12RootSignature> m_RootSignature;
        ComPtr<ID3D12DescriptorHeap> m_SrvDescriptorHeap;

        std::unordered_map<std::string, UniquePtr<MeshGeometry>> m_Geometries;
        std::unordered_map<std::string, UniquePtr<Material>> m_Materials;
        std::unordered_map<std::string, UniquePtr<Texture>> m_Textures;
        std::unordered_map<std::string, ComPtr<ID3DBlob>> m_Shaders;
        std::unordered_map<std::string, ComPtr<ID3D12PipelineState>> m_PSOs;

        std::vector<D3D12_INPUT_ELEMENT_DESC> m_InputLayout;

        std::vector<UniquePtr<RenderItem>> m_AllRitems;
        std::vector<RenderItem*> m_OpaqueRitems;

        PassConstants m_MainPassCB;

        Camera m_Camera;
        POINT m_LastMousePos = {};

        // Animation
        RenderItem* m_SkullRitem = nullptr;
        float m_AnimTimePos = 0.0f;
        DirectX::XMFLOAT4 m_SkullRotation = { 0.0f, 0.0f, 0.0f, 1.0f };
        DirectX::XMFLOAT3 m_SkullTranslation = { 0.0f, 0.0f, 0.0f };
    };
} // namespace Framework
