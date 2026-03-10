//***************************************************************************************
// Level_Ch16_InstancingAndCulling.hpp
// 
// Chapter 16: Instancing and Frustum Culling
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
    // Instance data for instanced rendering
    struct InstanceData
    {
        DirectX::XMFLOAT4X4 World = MathHelper::Identity4x4();
        DirectX::XMFLOAT4X4 TexTransform = MathHelper::Identity4x4();
        UINT MaterialIndex;
        UINT InstancePad0;
        UINT InstancePad1;
        UINT InstancePad2;
    };

    // Bounding box for culling
    struct BoundingInfo
    {
        DirectX::BoundingBox Bounds;
        DirectX::XMFLOAT4X4 World;
        bool Visible = true;
    };

    class Level_Ch16_InstancingAndCulling : public Level
    {
    public:
        Level_Ch16_InstancingAndCulling() = default;
        ~Level_Ch16_InstancingAndCulling() override = default;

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

        LEVEL_CLASS_TYPE(Level_Ch16_InstancingAndCulling)
        const char* GetDescription() const override 
        { return "Chapter 16: Hardware instancing with frustum culling"; }

    private:
        void UpdateInstanceData(const GameTimer& timer);
        void UpdateMaterialBuffer(const GameTimer& timer);
        void UpdateMainPassCB(const GameTimer& timer);

        void LoadTextures();
        void BuildRootSignature();
        void BuildDescriptorHeaps();
        void BuildShadersAndInputLayout();
        void BuildSkullGeometry();
        void BuildPSOs();
        void BuildFrameResources();
        void BuildMaterials();
        void BuildRenderItems();

        std::array<const CD3DX12_STATIC_SAMPLER_DESC, 6> GetStaticSamplers();

    private:
        // Custom frame resource for this level with instance buffer
        struct Ch16FrameResource
        {
            ComPtr<ID3D12CommandAllocator> CmdListAlloc;
            UniquePtr<UploadBuffer<PassConstants>> PassCB;
            UniquePtr<UploadBuffer<MaterialConstants>> MaterialCB;
            UniquePtr<UploadBuffer<ObjectConstants>> ObjectCB;
            UniquePtr<UploadBuffer<InstanceData>> InstanceBuffer;
            uint64 Fence = 0;
        };

        std::vector<UniquePtr<Ch16FrameResource>> m_FrameResources;
        Ch16FrameResource* m_CurrFrameResource = nullptr;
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

        std::vector<InstanceData> m_InstanceData;
        DirectX::BoundingFrustum m_CamFrustum;
        DirectX::BoundingBox m_SkullBounds;
        
        bool m_FrustumCullingEnabled = true;
        UINT m_VisibleInstanceCount = 0;

        Camera m_Camera;
        POINT m_LastMousePos = {};
    };
} // namespace Framework
