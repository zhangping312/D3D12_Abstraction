//***************************************************************************************
// Level_Ch13_VecAdd.cpp
// 
// Chapter 13: The Compute Shader - Vector Addition Demo
// Based on VecAddApp.cpp by Frank Luna (C) 2015 All Rights Reserved.
//***************************************************************************************

#include "Levels/Level_Ch13_VecAdd.hpp"
#include "Core/Application.hpp"

#ifdef HAS_IMGUI
#include <imgui.h>
#endif

using namespace DirectX;

namespace Framework
{
    void Level_Ch13_VecAdd::OnLoad(Application* app)
    {
        Level::OnLoad(app);

        ThrowIfFailed(app->GetCommandList()->Reset(app->GetCommandAllocator(), nullptr));

        BuildBuffers();
        BuildRootSignature();
        BuildShadersAndPSO();

        ThrowIfFailed(app->GetCommandList()->Close());
        ID3D12CommandList* cmdsLists[] = { app->GetCommandList() };
        app->GetCommandQueue()->ExecuteCommandLists(_countof(cmdsLists), cmdsLists);

        app->FlushCommandQueue();

        // Execute compute work
        DoComputeWork();
    }

    void Level_Ch13_VecAdd::OnUnload()
    {
        if (m_App) m_App->FlushCommandQueue();

        m_RootSignature.Reset();
        m_PSO.Reset();
        m_Shader.Reset();
        m_InputBufferA.Reset();
        m_InputBufferB.Reset();
        m_OutputBuffer.Reset();
        m_ReadBackBuffer.Reset();
        m_ResultData.clear();
        m_InputA.clear();
        m_InputB.clear();

        Level::OnUnload();
    }

    void Level_Ch13_VecAdd::OnResize(uint32 width, uint32 height)
    {
        // No resize handling needed for compute demo
    }

    void Level_Ch13_VecAdd::Update(const GameTimer& timer)
    {
        // No update needed - compute is done once at load
    }

    void Level_Ch13_VecAdd::Render(const GameTimer& timer)
    {
        auto cmdAlloc = m_App->GetCommandAllocator();
        auto cmdList = m_App->GetCommandList();
        auto cmdQueue = m_App->GetCommandQueue();

        ThrowIfFailed(cmdAlloc->Reset());
        ThrowIfFailed(cmdList->Reset(cmdAlloc, nullptr));

        auto viewport = m_App->GetScreenViewport();
        auto scissorRect = m_App->GetScissorRect();
        cmdList->RSSetViewports(1, &viewport);
        cmdList->RSSetScissorRects(1, &scissorRect);

        auto barrier = CD3DX12_RESOURCE_BARRIER::Transition(
            m_App->CurrentBackBuffer(),
            D3D12_RESOURCE_STATE_PRESENT,
            D3D12_RESOURCE_STATE_RENDER_TARGET);
        cmdList->ResourceBarrier(1, &barrier);

        FLOAT clearColor[] = { 0.05f, 0.1f, 0.15f, 1.0f };
        cmdList->ClearRenderTargetView(m_App->CurrentBackBufferView(), clearColor, 0, nullptr);
        cmdList->ClearDepthStencilView(m_App->DepthStencilView(),
            D3D12_CLEAR_FLAG_DEPTH | D3D12_CLEAR_FLAG_STENCIL, 1.0f, 0, 0, nullptr);

        auto currentBackBufferView = m_App->CurrentBackBufferView();
        auto depthStencilView = m_App->DepthStencilView();
        cmdList->OMSetRenderTargets(1, &currentBackBufferView, true, &depthStencilView);

        barrier = CD3DX12_RESOURCE_BARRIER::Transition(
            m_App->CurrentBackBuffer(),
            D3D12_RESOURCE_STATE_RENDER_TARGET,
            D3D12_RESOURCE_STATE_PRESENT);
        cmdList->ResourceBarrier(1, &barrier);

        ThrowIfFailed(cmdList->Close());

        ID3D12CommandList* cmdsLists[] = { cmdList };
        cmdQueue->ExecuteCommandLists(_countof(cmdsLists), cmdsLists);

        m_App->Present();
        m_App->FlushCommandQueue();
    }

    void Level_Ch13_VecAdd::OnGUI()
    {
#ifdef HAS_IMGUI
        ImGui::Begin("Chapter 13: Vector Addition (Compute Shader)");
        ImGui::Text("GPU Parallel Vector Addition Demo");
        ImGui::Separator();

        if (m_ComputeDone && !m_ResultData.empty())
        {
            ImGui::Text("Computed %d vector additions on GPU", NumDataElements);
            ImGui::Separator();
            
            ImGui::BeginChild("Results", ImVec2(0, 300), true);
            ImGui::Columns(4, "resultcolumns");
            ImGui::Text("Index"); ImGui::NextColumn();
            ImGui::Text("Input A (v1.x)"); ImGui::NextColumn();
            ImGui::Text("Input B (v1.x)"); ImGui::NextColumn();
            ImGui::Text("Output (v1.x)"); ImGui::NextColumn();
            ImGui::Separator();

            for (int i = 0; i < (int)m_ResultData.size() && i < 16; ++i)
            {
                ImGui::Text("%d", i); ImGui::NextColumn();
                ImGui::Text("%.2f", m_InputA[i].v1.x); ImGui::NextColumn();
                ImGui::Text("%.2f", m_InputB[i].v1.x); ImGui::NextColumn();
                ImGui::Text("%.2f", m_ResultData[i].v1.x); ImGui::NextColumn();
            }
            ImGui::Columns(1);
            ImGui::EndChild();

            if (m_ResultData.size() > 16)
                ImGui::Text("... and %d more entries", (int)m_ResultData.size() - 16);
        }
        else
        {
            ImGui::Text("Computing...");
        }

        ImGui::Separator();
        ImGui::TextWrapped("This demo shows how compute shaders can perform "
            "parallel computations on the GPU. Each thread group processes "
            "multiple data elements simultaneously.");
        ImGui::End();
#endif
    }

    void Level_Ch13_VecAdd::BuildBuffers()
    {
        // Initialize input data
        m_InputA.resize(NumDataElements);
        m_InputB.resize(NumDataElements);

        for (int i = 0; i < NumDataElements; ++i)
        {
            m_InputA[i].v1 = XMFLOAT3((float)i, (float)i, (float)i);
            m_InputA[i].v2 = XMFLOAT2((float)i, 0.0f);

            m_InputB[i].v1 = XMFLOAT3((float)(i * 2), (float)(i * 2), (float)(i * 2));
            m_InputB[i].v2 = XMFLOAT2((float)(i * 2), 0.0f);
        }

        UINT64 byteSize = NumDataElements * sizeof(VecData);

        // Create input buffers
        auto heapProps = CD3DX12_HEAP_PROPERTIES(D3D12_HEAP_TYPE_DEFAULT);
        auto bufferDesc = CD3DX12_RESOURCE_DESC::Buffer(byteSize, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);

        ThrowIfFailed(m_App->GetDevice()->CreateCommittedResource(
            &heapProps,
            D3D12_HEAP_FLAG_NONE,
            &bufferDesc,
            D3D12_RESOURCE_STATE_COMMON,
            nullptr,
            IID_PPV_ARGS(&m_InputBufferA)));

        ThrowIfFailed(m_App->GetDevice()->CreateCommittedResource(
            &heapProps,
            D3D12_HEAP_FLAG_NONE,
            &bufferDesc,
            D3D12_RESOURCE_STATE_COMMON,
            nullptr,
            IID_PPV_ARGS(&m_InputBufferB)));

        ThrowIfFailed(m_App->GetDevice()->CreateCommittedResource(
            &heapProps,
            D3D12_HEAP_FLAG_NONE,
            &bufferDesc,
            D3D12_RESOURCE_STATE_UNORDERED_ACCESS,
            nullptr,
            IID_PPV_ARGS(&m_OutputBuffer)));

        // Create readback buffer
        auto readbackHeapProps = CD3DX12_HEAP_PROPERTIES(D3D12_HEAP_TYPE_READBACK);
        auto readbackDesc = CD3DX12_RESOURCE_DESC::Buffer(byteSize);

        ThrowIfFailed(m_App->GetDevice()->CreateCommittedResource(
            &readbackHeapProps,
            D3D12_HEAP_FLAG_NONE,
            &readbackDesc,
            D3D12_RESOURCE_STATE_COPY_DEST,
            nullptr,
            IID_PPV_ARGS(&m_ReadBackBuffer)));

        // Upload input data
        m_InputBufferA = D3DUtil::CreateDefaultBuffer(m_App->GetDevice(), m_App->GetCommandList(),
            m_InputA.data(), byteSize, m_InputBufferA);

        m_InputBufferB = D3DUtil::CreateDefaultBuffer(m_App->GetDevice(), m_App->GetCommandList(),
            m_InputB.data(), byteSize, m_InputBufferB);
    }

    void Level_Ch13_VecAdd::BuildRootSignature()
    {
        CD3DX12_ROOT_PARAMETER slotRootParameter[3];
        slotRootParameter[0].InitAsShaderResourceView(0);  // Input A
        slotRootParameter[1].InitAsShaderResourceView(1);  // Input B
        slotRootParameter[2].InitAsUnorderedAccessView(0); // Output

        CD3DX12_ROOT_SIGNATURE_DESC rootSigDesc(3, slotRootParameter, 0, nullptr,
            D3D12_ROOT_SIGNATURE_FLAG_NONE);

        ComPtr<ID3DBlob> serializedRootSig = nullptr;
        ComPtr<ID3DBlob> errorBlob = nullptr;
        HRESULT hr = D3D12SerializeRootSignature(&rootSigDesc, D3D_ROOT_SIGNATURE_VERSION_1,
            serializedRootSig.GetAddressOf(), errorBlob.GetAddressOf());

        if (errorBlob != nullptr)
            OutputDebugStringA(reinterpret_cast<char*>(errorBlob->GetBufferPointer()));
        ThrowIfFailed(hr);

        ThrowIfFailed(m_App->GetDevice()->CreateRootSignature(
            0, serializedRootSig->GetBufferPointer(), serializedRootSig->GetBufferSize(),
            IID_PPV_ARGS(&m_RootSignature)));
    }

    void Level_Ch13_VecAdd::BuildShadersAndPSO()
    {
        // Simple inline compute shader for vector addition
        const char* shaderCode = R"(
            struct Data
            {
                float3 v1;
                float2 v2;
            };

            StructuredBuffer<Data> gInputA : register(t0);
            StructuredBuffer<Data> gInputB : register(t1);
            RWStructuredBuffer<Data> gOutput : register(u0);

            [numthreads(32, 1, 1)]
            void CS(int3 dtid : SV_DispatchThreadID)
            {
                gOutput[dtid.x].v1 = gInputA[dtid.x].v1 + gInputB[dtid.x].v1;
                gOutput[dtid.x].v2 = gInputA[dtid.x].v2 + gInputB[dtid.x].v2;
            }
        )";

        ComPtr<ID3DBlob> errorBlob;
        HRESULT hr = D3DCompile(shaderCode, strlen(shaderCode), "VecAddCS", nullptr, nullptr,
            "CS", "cs_5_0", D3DCOMPILE_DEBUG | D3DCOMPILE_SKIP_OPTIMIZATION, 0, &m_Shader, &errorBlob);

        if (FAILED(hr))
        {
            if (errorBlob)
                OutputDebugStringA(reinterpret_cast<char*>(errorBlob->GetBufferPointer()));
            ThrowIfFailed(hr);
        }

        D3D12_COMPUTE_PIPELINE_STATE_DESC psoDesc = {};
        psoDesc.pRootSignature = m_RootSignature.Get();
        psoDesc.CS = { m_Shader->GetBufferPointer(), m_Shader->GetBufferSize() };
        psoDesc.Flags = D3D12_PIPELINE_STATE_FLAG_NONE;

        ThrowIfFailed(m_App->GetDevice()->CreateComputePipelineState(&psoDesc, IID_PPV_ARGS(&m_PSO)));
    }

    void Level_Ch13_VecAdd::DoComputeWork()
    {
        auto cmdAlloc = m_App->GetCommandAllocator();
        auto cmdList = m_App->GetCommandList();
        auto cmdQueue = m_App->GetCommandQueue();

        ThrowIfFailed(cmdAlloc->Reset());
        ThrowIfFailed(cmdList->Reset(cmdAlloc, m_PSO.Get()));

        cmdList->SetComputeRootSignature(m_RootSignature.Get());

        cmdList->SetComputeRootShaderResourceView(0, m_InputBufferA->GetGPUVirtualAddress());
        cmdList->SetComputeRootShaderResourceView(1, m_InputBufferB->GetGPUVirtualAddress());
        cmdList->SetComputeRootUnorderedAccessView(2, m_OutputBuffer->GetGPUVirtualAddress());

        cmdList->Dispatch(1, 1, 1);

        // Copy results to readback buffer
        auto barrier = CD3DX12_RESOURCE_BARRIER::Transition(m_OutputBuffer.Get(),
            D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_COPY_SOURCE);
        cmdList->ResourceBarrier(1, &barrier);

        cmdList->CopyResource(m_ReadBackBuffer.Get(), m_OutputBuffer.Get());

        ThrowIfFailed(cmdList->Close());

        ID3D12CommandList* cmdsLists[] = { cmdList };
        cmdQueue->ExecuteCommandLists(_countof(cmdsLists), cmdsLists);

        m_App->FlushCommandQueue();

        // Read back results
        VecData* mappedData = nullptr;
        D3D12_RANGE readRange = { 0, NumDataElements * sizeof(VecData) };
        ThrowIfFailed(m_ReadBackBuffer->Map(0, &readRange, reinterpret_cast<void**>(&mappedData)));

        m_ResultData.resize(NumDataElements);
        memcpy(m_ResultData.data(), mappedData, NumDataElements * sizeof(VecData));

        D3D12_RANGE writeRange = { 0, 0 };
        m_ReadBackBuffer->Unmap(0, &writeRange);

        m_ComputeDone = true;
    }

} // namespace Framework
