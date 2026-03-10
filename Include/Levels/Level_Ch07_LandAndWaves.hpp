//***************************************************************************************
// Level_Ch07_LandAndWaves.hpp
// 
// Chapter 7: Drawing in Direct3D Part II - Land and Waves Demo
// Demonstrates dynamic vertex buffers with procedural terrain and waves.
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
    class Level_Ch07_LandAndWaves : public Level
    {
    public:
        Level_Ch07_LandAndWaves() = default;
        ~Level_Ch07_LandAndWaves() override = default;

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

        LEVEL_CLASS_TYPE(Level_Ch07_LandAndWaves)
        const char* GetDescription() const override 
        { return "Chapter 7: Procedural terrain with dynamic wave simulation"; }

    private:
        void OnKeyboardInput(const GameTimer& timer);
        void UpdateCamera(const GameTimer& timer);
        void UpdateObjectCBs(const GameTimer& timer);
        void UpdateMainPassCB(const GameTimer& timer);
        void UpdateWaves(const GameTimer& timer);

        void BuildRootSignature();
        void BuildShadersAndInputLayout();
        void BuildLandGeometry();
        void BuildWavesGeometryBuffers();
        void BuildPSOs();
        void BuildFrameResources();
        void BuildRenderItems();
        void DrawRenderItems(ID3D12GraphicsCommandList* cmdList, const std::vector<RenderItem*>& items);

        float GetHillsHeight(float x, float z) const;
        DirectX::XMFLOAT3 GetHillsNormal(float x, float z) const;

    private:
        std::vector<UniquePtr<FrameResource>> m_FrameResources;
        FrameResource* m_CurrFrameResource = nullptr;
        int m_CurrFrameResourceIndex = 0;

        ComPtr<ID3D12RootSignature> m_RootSignature;
        std::unordered_map<std::string, UniquePtr<MeshGeometry>> m_Geometries;
        std::unordered_map<std::string, ComPtr<ID3DBlob>> m_Shaders;
        std::unordered_map<std::string, ComPtr<ID3D12PipelineState>> m_PSOs;
        std::vector<D3D12_INPUT_ELEMENT_DESC> m_InputLayout;

        RenderItem* m_WavesRitem = nullptr;
        std::vector<UniquePtr<RenderItem>> m_AllRitems;
        std::vector<RenderItem*> m_OpaqueRitems;

        UniquePtr<Waves> m_Waves;
        PassConstants m_MainPassCB;

        bool m_IsWireframe = false;
        DirectX::XMFLOAT3 m_EyePos = { 0.0f, 0.0f, 0.0f };
        DirectX::XMFLOAT4X4 m_View = MathHelper::Identity4x4();
        DirectX::XMFLOAT4X4 m_Proj = MathHelper::Identity4x4();

        float m_Theta = 1.5f * DirectX::XM_PI;
        float m_Phi = DirectX::XM_PIDIV2 - 0.1f;
        float m_Radius = 50.0f;
        POINT m_LastMousePos = {};
    };
} // namespace Framework
