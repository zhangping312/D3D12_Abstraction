//***************************************************************************************
// Level_Ch13_VecAdd.hpp
// 
// Chapter 13: The Compute Shader - Vector Addition Demo
// Demonstrates basic compute shader usage for parallel vector addition
//***************************************************************************************

#pragma once

#include "Level/Level.hpp"
#include "Graphics/D3D12Helpers.hpp"
#include "Math/MathHelper.hpp"

namespace Framework
{
    // Data structure for compute shader
    struct VecData
    {
        DirectX::XMFLOAT3 v1;
        DirectX::XMFLOAT2 v2;
    };

    class Level_Ch13_VecAdd : public Level
    {
    public:
        Level_Ch13_VecAdd() = default;
        ~Level_Ch13_VecAdd() override = default;

        void OnLoad(Application* app) override;
        void OnUnload() override;
        void OnResize(uint32 width, uint32 height) override;
        void Update(const GameTimer& timer) override;
        void Render(const GameTimer& timer) override;
        void OnGUI() override;

        LEVEL_CLASS_TYPE(Level_Ch13_VecAdd)
        const char* GetDescription() const override 
        { return "Chapter 13: Compute Shader - Vector Addition (GPU parallel computation)"; }

    private:
        void BuildBuffers();
        void BuildRootSignature();
        void BuildShadersAndPSO();
        void DoComputeWork();

    private:
        ComPtr<ID3D12RootSignature> m_RootSignature;
        ComPtr<ID3D12PipelineState> m_PSO;
        ComPtr<ID3DBlob> m_Shader;

        ComPtr<ID3D12Resource> m_InputBufferA;
        ComPtr<ID3D12Resource> m_InputBufferB;
        ComPtr<ID3D12Resource> m_OutputBuffer;
        ComPtr<ID3D12Resource> m_ReadBackBuffer;

        static const int NumDataElements = 32;

        bool m_ComputeDone = false;
        std::vector<VecData> m_ResultData;
        std::vector<VecData> m_InputA;
        std::vector<VecData> m_InputB;
    };
} // namespace Framework
