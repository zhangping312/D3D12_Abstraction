//***************************************************************************************
// Level_Ch08_LitWaves.hpp
// 
// Chapter 8: Lighting - Lit Waves Demo
// Demonstrates basic lighting with directional lights on waves.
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
    class Level_Ch08_LitWaves : public Level
    {
    public:
        Level_Ch08_LitWaves() = default;
        ~Level_Ch08_LitWaves() override = default;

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

        LEVEL_CLASS_TYPE(Level_Ch08_LitWaves)
        const char* GetDescription() const override 
        { return "Chapter 8: Directional lighting on waves and terrain"; }

    private:
        void OnKeyboardInput(const GameTimer& timer);
        void UpdateCamera(const GameTimer& timer);
        void UpdateObjectCBs(const GameTimer& timer);
        void UpdateMaterialCBs(const GameTimer& timer);
        void UpdateMainPassCB(const GameTimer& timer);
        void UpdateWaves(const GameTimer& timer);

        void BuildRootSignature();
        void BuildShadersAndInputLayout();
        void BuildLandGeometry();
        void BuildWavesGeometryBuffers();
        void BuildPSOs();
        void BuildFrameResources();
        void BuildMaterials();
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
        std::unordered_map<std::string, UniquePtr<Material>> m_Materials;
        std::unordered_map<std::string, ComPtr<ID3DBlob>> m_Shaders;
        std::unordered_map<std::string, ComPtr<ID3D12PipelineState>> m_PSOs;
        std::vector<D3D12_INPUT_ELEMENT_DESC> m_InputLayout;

        RenderItem* m_WavesRitem = nullptr;
        std::vector<UniquePtr<RenderItem>> m_AllRitems;
        std::vector<RenderItem*> m_OpaqueRitems;

        UniquePtr<Waves> m_Waves;
        PassConstants m_MainPassCB;

        DirectX::XMFLOAT3 m_EyePos = { 0.0f, 0.0f, 0.0f };
        DirectX::XMFLOAT4X4 m_View = MathHelper::Identity4x4();
        DirectX::XMFLOAT4X4 m_Proj = MathHelper::Identity4x4();

        float m_Theta = 1.5f * DirectX::XM_PI;
        float m_Phi = DirectX::XM_PIDIV2 - 0.1f;
        float m_Radius = 50.0f;

        float m_SunTheta = 1.25f * DirectX::XM_PI;
        float m_SunPhi = DirectX::XM_PIDIV4;

        POINT m_LastMousePos = {};
    };
} // namespace Framework
