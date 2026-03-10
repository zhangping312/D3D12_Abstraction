//***************************************************************************************
// Level_Ch13_WavesCS.hpp
// 
// Chapter 13: The Compute Shader - Waves Simulation Demo
// Demonstrates using compute shaders for real-time wave simulation
//***************************************************************************************

#pragma once

#include "Level/Level.hpp"
#include "Graphics/D3D12Helpers.hpp"
#include "Graphics/FrameResource.hpp"
#include "Graphics/GeometryGenerator.hpp"
#include "Graphics/RenderItem.hpp"
#include "Graphics/Camera.hpp"
#include "Graphics/DDSTextureLoader.hpp"
#include "Math/MathHelper.hpp"

namespace Framework
{
    class Level_Ch13_WavesCS : public Level
    {
    public:
        Level_Ch13_WavesCS() = default;
        ~Level_Ch13_WavesCS() override = default;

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

        LEVEL_CLASS_TYPE(Level_Ch13_WavesCS)
        const char* GetDescription() const override 
        { return "Chapter 13: Compute Shader - GPU Wave Simulation"; }

    private:
        void BuildRootSignature();
        void BuildWavesRootSignature();
        void BuildDescriptorHeaps();
        void BuildShadersAndInputLayout();
        void BuildLandGeometry();
        void BuildWavesGeometry();
        void BuildBoxGeometry();
        void BuildPSOs();
        void BuildFrameResources();
        void BuildMaterials();
        void BuildRenderItems();

        void LoadTextures();
        void UpdateObjectCBs(const GameTimer& timer);
        void UpdateMaterialCBs(const GameTimer& timer);
        void UpdateMainPassCB(const GameTimer& timer);
        void UpdateWaves(const GameTimer& timer);

        void DrawRenderItems(ID3D12GraphicsCommandList* cmdList, const std::vector<RenderItem*>& ritems);

        std::array<const CD3DX12_STATIC_SAMPLER_DESC, 6> GetStaticSamplers();

        float GetHillsHeight(float x, float z) const;
        DirectX::XMFLOAT3 GetHillsNormal(float x, float z) const;

    private:
        static const int FrameResourceCount = 3;
        std::vector<std::unique_ptr<FrameResource>> m_FrameResources;
        FrameResource* m_CurrFrameResource = nullptr;
        int m_CurrFrameResourceIndex = 0;

        ComPtr<ID3D12RootSignature> m_RootSignature;
        ComPtr<ID3D12RootSignature> m_WavesRootSignature;

        ComPtr<ID3D12DescriptorHeap> m_SrvDescriptorHeap;

        std::unordered_map<std::string, std::unique_ptr<MeshGeometry>> m_Geometries;
        std::unordered_map<std::string, std::unique_ptr<Material>> m_Materials;
        std::unordered_map<std::string, std::unique_ptr<Texture>> m_Textures;
        std::unordered_map<std::string, ComPtr<ID3DBlob>> m_Shaders;
        std::unordered_map<std::string, ComPtr<ID3D12PipelineState>> m_PSOs;

        std::vector<D3D12_INPUT_ELEMENT_DESC> m_InputLayout;

        std::vector<std::unique_ptr<RenderItem>> m_AllRitems;
        std::vector<RenderItem*> m_RitemLayer[(int)RenderLayer::Count];
        RenderItem* m_WavesRitem = nullptr;

        PassConstants m_MainPassCB;

        // Waves compute shader resources
        ComPtr<ID3D12Resource> m_WavesPrevSol;
        ComPtr<ID3D12Resource> m_WavesCurrSol;
        ComPtr<ID3D12Resource> m_WavesNextSol;
        ComPtr<ID3D12Resource> m_WavesUploadBuffer;

        UINT m_NumRows = 256;
        UINT m_NumCols = 256;
        UINT m_VertexCount = 0;
        UINT m_TriangleCount = 0;

        float m_K1 = 0.0f;
        float m_K2 = 0.0f;
        float m_K3 = 0.0f;

        float m_TimeStep = 0.0f;
        float m_SpatialStep = 0.0f;

        float m_tBase = 0.0f;

        Camera m_Camera;
        POINT m_LastMousePos;

        bool m_IsWireframe = false;
    };
} // namespace Framework
