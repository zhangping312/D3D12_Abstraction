//***************************************************************************************
// Level_Ch13_WavesCS.cpp
// 
// Chapter 13: The Compute Shader - Waves Simulation Demo
// Based on WavesCSApp.cpp by Frank Luna (C) 2015 All Rights Reserved.
//***************************************************************************************

#include "Levels/Level_Ch13_WavesCS.hpp"
#include "Core/Application.hpp"
#include "Graphics/D3D12Helpers.hpp"

#ifdef HAS_IMGUI
#include <imgui.h>
#endif

using namespace DirectX;

namespace Framework
{
    void Level_Ch13_WavesCS::OnLoad(Application* app)
    {
        Level::OnLoad(app);

        // Initialize waves parameters
        float dx = 1.0f;
        float dt = 0.03f;
        float speed = 4.0f;
        float damping = 0.2f;

        m_NumRows = 256;
        m_NumCols = 256;
        m_VertexCount = m_NumRows * m_NumCols;
        m_TriangleCount = (m_NumRows - 1) * (m_NumCols - 1) * 2;

        m_TimeStep = dt;
        m_SpatialStep = dx;

        float d = damping * dt + 2.0f;
        float e = (speed * speed) * (dt * dt) / (dx * dx);
        m_K1 = (damping * dt - 2.0f) / d;
        m_K2 = (4.0f - 8.0f * e) / d;
        m_K3 = (2.0f * e) / d;

        m_tBase = 0.0f;

        ThrowIfFailed(app->GetCommandList()->Reset(app->GetCommandAllocator(), nullptr));

        // Initialize camera
        m_Camera.SetPosition(0.0f, 50.0f, -100.0f);

        LoadTextures();
        BuildRootSignature();
        BuildWavesRootSignature();
        BuildDescriptorHeaps();
        BuildShadersAndInputLayout();
        BuildLandGeometry();
        BuildWavesGeometry();
        BuildBoxGeometry();
        BuildMaterials();
        BuildRenderItems();
        BuildFrameResources();
        BuildPSOs();

        ThrowIfFailed(app->GetCommandList()->Close());
        ID3D12CommandList* cmdsLists[] = { app->GetCommandList() };
        app->GetCommandQueue()->ExecuteCommandLists(_countof(cmdsLists), cmdsLists);

        app->FlushCommandQueue();
    }

    void Level_Ch13_WavesCS::OnUnload()
    {
        if (m_App) m_App->FlushCommandQueue();

        m_RootSignature.Reset();
        m_WavesRootSignature.Reset();
        m_SrvDescriptorHeap.Reset();

        m_WavesPrevSol.Reset();
        m_WavesCurrSol.Reset();
        m_WavesNextSol.Reset();
        m_WavesUploadBuffer.Reset();

        for (auto& pso : m_PSOs)
            pso.second.Reset();
        m_PSOs.clear();

        for (auto& shader : m_Shaders)
            shader.second.Reset();
        m_Shaders.clear();

        m_FrameResources.clear();
        m_Geometries.clear();
        m_Materials.clear();
        m_Textures.clear();
        m_AllRitems.clear();

        for (int i = 0; i < (int)RenderLayer::Count; ++i)
            m_RitemLayer[i].clear();

        Level::OnUnload();
    }

    void Level_Ch13_WavesCS::OnResize(uint32 width, uint32 height)
    {
        m_Camera.SetLens(0.25f * MathHelper::Pi, (float)width / height, 1.0f, 1000.0f);
    }

    void Level_Ch13_WavesCS::Update(const GameTimer& timer)
    {
        // Cycle through the circular frame resource array
        m_CurrFrameResourceIndex = (m_CurrFrameResourceIndex + 1) % FrameResourceCount;
        m_CurrFrameResource = m_FrameResources[m_CurrFrameResourceIndex].get();

        // Wait if GPU hasn't finished processing this frame resource
        if (m_CurrFrameResource->Fence != 0 && 
            m_App->GetFence()->GetCompletedValue() < m_CurrFrameResource->Fence)
        {
            HANDLE eventHandle = CreateEventEx(nullptr, nullptr, false, EVENT_ALL_ACCESS);
            ThrowIfFailed(m_App->GetFence()->SetEventOnCompletion(m_CurrFrameResource->Fence, eventHandle));
            WaitForSingleObject(eventHandle, INFINITE);
            CloseHandle(eventHandle);
        }

        UpdateWaves(timer);
        UpdateObjectCBs(timer);
        UpdateMaterialCBs(timer);
        UpdateMainPassCB(timer);
    }

    void Level_Ch13_WavesCS::Render(const GameTimer& timer)
    {
        auto cmdAlloc = m_CurrFrameResource->CmdListAlloc;
        auto cmdList = m_App->GetCommandList();

        ThrowIfFailed(cmdAlloc->Reset());
        ThrowIfFailed(cmdList->Reset(cmdAlloc.Get(), m_PSOs["opaque"].Get()));

        auto viewport = m_App->GetScreenViewport();
        auto scissorRect = m_App->GetScissorRect();
        cmdList->RSSetViewports(1, &viewport);
        cmdList->RSSetScissorRects(1, &scissorRect);

        auto barrier = CD3DX12_RESOURCE_BARRIER::Transition(
            m_App->CurrentBackBuffer(),
            D3D12_RESOURCE_STATE_PRESENT,
            D3D12_RESOURCE_STATE_RENDER_TARGET);
        cmdList->ResourceBarrier(1, &barrier);

        FLOAT clearColor[] = { 0.7f, 0.85f, 0.95f, 1.0f };
        cmdList->ClearRenderTargetView(m_App->CurrentBackBufferView(), clearColor, 0, nullptr);
        cmdList->ClearDepthStencilView(m_App->DepthStencilView(),
            D3D12_CLEAR_FLAG_DEPTH | D3D12_CLEAR_FLAG_STENCIL, 1.0f, 0, 0, nullptr);

        auto currentBackBufferView = m_App->CurrentBackBufferView();
        auto depthStencilView = m_App->DepthStencilView();
        cmdList->OMSetRenderTargets(1, &currentBackBufferView, true, &depthStencilView);

        ID3D12DescriptorHeap* descriptorHeaps[] = { m_SrvDescriptorHeap.Get() };
        cmdList->SetDescriptorHeaps(_countof(descriptorHeaps), descriptorHeaps);

        cmdList->SetGraphicsRootSignature(m_RootSignature.Get());

        auto passCB = m_CurrFrameResource->PassCB->Resource();
        cmdList->SetGraphicsRootConstantBufferView(2, passCB->GetGPUVirtualAddress());

        // Draw opaque items
        DrawRenderItems(cmdList, m_RitemLayer[(int)RenderLayer::Opaque]);

        // Draw transparent items with alpha
        cmdList->SetPipelineState(m_PSOs["alphaTested"].Get());
        DrawRenderItems(cmdList, m_RitemLayer[(int)RenderLayer::AlphaTested]);

        cmdList->SetPipelineState(m_PSOs["transparent"].Get());
        DrawRenderItems(cmdList, m_RitemLayer[(int)RenderLayer::Transparent]);

        barrier = CD3DX12_RESOURCE_BARRIER::Transition(
            m_App->CurrentBackBuffer(),
            D3D12_RESOURCE_STATE_RENDER_TARGET,
            D3D12_RESOURCE_STATE_PRESENT);
        cmdList->ResourceBarrier(1, &barrier);

        ThrowIfFailed(cmdList->Close());

        ID3D12CommandList* cmdsLists[] = { cmdList };
        m_App->GetCommandQueue()->ExecuteCommandLists(_countof(cmdsLists), cmdsLists);

        m_App->Present();

        m_CurrFrameResource->Fence = ++m_App->GetCurrentFence();
        m_App->GetCommandQueue()->Signal(m_App->GetFence(), m_App->GetCurrentFence());
    }

    void Level_Ch13_WavesCS::OnGUI()
    {
#ifdef HAS_IMGUI
        ImGui::Begin("Chapter 13: Waves (Compute Shader)");
        ImGui::Text("GPU-based Wave Simulation");
        ImGui::Separator();

        ImGui::Text("Grid Size: %d x %d", m_NumRows, m_NumCols);
        ImGui::Text("Vertices: %d", m_VertexCount);
        ImGui::Text("Triangles: %d", m_TriangleCount);
        ImGui::Separator();

        ImGui::Text("Wave Parameters:");
        ImGui::Text("  Time Step: %.4f", m_TimeStep);
        ImGui::Text("  Spatial Step: %.2f", m_SpatialStep);
        ImGui::Text("  K1: %.4f, K2: %.4f, K3: %.4f", m_K1, m_K2, m_K3);

        ImGui::Separator();
        ImGui::Checkbox("Wireframe", &m_IsWireframe);
        ImGui::Text("Controls: WASD to move, Mouse to look");
        ImGui::End();
#endif
    }

    void Level_Ch13_WavesCS::OnMouseDown(WPARAM btnState, int x, int y)
    {
        m_LastMousePos.x = x;
        m_LastMousePos.y = y;
        SetCapture(m_App->GetMainWnd());
    }

    void Level_Ch13_WavesCS::OnMouseUp(WPARAM btnState, int x, int y)
    {
        ReleaseCapture();
    }

    void Level_Ch13_WavesCS::OnMouseMove(WPARAM btnState, int x, int y)
    {
        if ((btnState & MK_LBUTTON) != 0)
        {
            float dx = XMConvertToRadians(0.25f * static_cast<float>(x - m_LastMousePos.x));
            float dy = XMConvertToRadians(0.25f * static_cast<float>(y - m_LastMousePos.y));
            m_Camera.Pitch(dy);
            m_Camera.RotateY(dx);
        }

        m_LastMousePos.x = x;
        m_LastMousePos.y = y;
    }

    void Level_Ch13_WavesCS::OnKeyDown(WPARAM key)
    {
        const float dt = 0.016f;
        switch (key)
        {
        case 'W': m_Camera.Walk(50.0f * dt); break;
        case 'S': m_Camera.Walk(-50.0f * dt); break;
        case 'A': m_Camera.Strafe(-50.0f * dt); break;
        case 'D': m_Camera.Strafe(50.0f * dt); break;
        }
    }

    void Level_Ch13_WavesCS::BuildRootSignature()
    {
        CD3DX12_DESCRIPTOR_RANGE texTable;
        texTable.Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 0);

        CD3DX12_ROOT_PARAMETER slotRootParameter[4];
        slotRootParameter[0].InitAsDescriptorTable(1, &texTable, D3D12_SHADER_VISIBILITY_PIXEL);
        slotRootParameter[1].InitAsConstantBufferView(0);
        slotRootParameter[2].InitAsConstantBufferView(1);
        slotRootParameter[3].InitAsConstantBufferView(2);

        auto staticSamplers = GetStaticSamplers();

        CD3DX12_ROOT_SIGNATURE_DESC rootSigDesc(4, slotRootParameter,
            (UINT)staticSamplers.size(), staticSamplers.data(),
            D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT);

        ComPtr<ID3DBlob> serializedRootSig = nullptr;
        ComPtr<ID3DBlob> errorBlob = nullptr;
        HRESULT hr = D3D12SerializeRootSignature(&rootSigDesc, D3D_ROOT_SIGNATURE_VERSION_1,
            serializedRootSig.GetAddressOf(), errorBlob.GetAddressOf());

        if (errorBlob != nullptr)
            OutputDebugStringA((char*)errorBlob->GetBufferPointer());
        ThrowIfFailed(hr);

        ThrowIfFailed(m_App->GetDevice()->CreateRootSignature(
            0, serializedRootSig->GetBufferPointer(), serializedRootSig->GetBufferSize(),
            IID_PPV_ARGS(&m_RootSignature)));
    }

    void Level_Ch13_WavesCS::BuildWavesRootSignature()
    {
        // Root signature for compute shader
        CD3DX12_ROOT_PARAMETER slotRootParameter[4];
        slotRootParameter[0].InitAsConstants(6, 0);
        slotRootParameter[1].InitAsShaderResourceView(0);
        slotRootParameter[2].InitAsShaderResourceView(1);
        slotRootParameter[3].InitAsUnorderedAccessView(0);

        CD3DX12_ROOT_SIGNATURE_DESC rootSigDesc(4, slotRootParameter, 0, nullptr,
            D3D12_ROOT_SIGNATURE_FLAG_NONE);

        ComPtr<ID3DBlob> serializedRootSig = nullptr;
        ComPtr<ID3DBlob> errorBlob = nullptr;
        HRESULT hr = D3D12SerializeRootSignature(&rootSigDesc, D3D_ROOT_SIGNATURE_VERSION_1,
            serializedRootSig.GetAddressOf(), errorBlob.GetAddressOf());

        if (errorBlob != nullptr)
            OutputDebugStringA((char*)errorBlob->GetBufferPointer());
        ThrowIfFailed(hr);

        ThrowIfFailed(m_App->GetDevice()->CreateRootSignature(
            0, serializedRootSig->GetBufferPointer(), serializedRootSig->GetBufferSize(),
            IID_PPV_ARGS(&m_WavesRootSignature)));
    }

    void Level_Ch13_WavesCS::BuildDescriptorHeaps()
    {
        // Create the SRV heap
        D3D12_DESCRIPTOR_HEAP_DESC srvHeapDesc = {};
        srvHeapDesc.NumDescriptors = 4;
        srvHeapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
        srvHeapDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
        ThrowIfFailed(m_App->GetDevice()->CreateDescriptorHeap(&srvHeapDesc, IID_PPV_ARGS(&m_SrvDescriptorHeap)));

        CD3DX12_CPU_DESCRIPTOR_HANDLE hDescriptor(m_SrvDescriptorHeap->GetCPUDescriptorHandleForHeapStart());

        auto grassTex = m_Textures["grassTex"]->Resource;
        auto waterTex = m_Textures["waterTex"]->Resource;
        auto fenceTex = m_Textures["fenceTex"]->Resource;

        D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc = {};
        srvDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        srvDesc.Format = grassTex->GetDesc().Format;
        srvDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        srvDesc.Texture2D.MostDetailedMip = 0;
        srvDesc.Texture2D.MipLevels = grassTex->GetDesc().MipLevels;
        srvDesc.Texture2D.ResourceMinLODClamp = 0.0f;

        m_App->GetDevice()->CreateShaderResourceView(grassTex.Get(), &srvDesc, hDescriptor);

        hDescriptor.Offset(1, m_App->GetCbvSrvUavDescriptorSize());

        srvDesc.Format = waterTex->GetDesc().Format;
        srvDesc.Texture2D.MipLevels = waterTex->GetDesc().MipLevels;
        m_App->GetDevice()->CreateShaderResourceView(waterTex.Get(), &srvDesc, hDescriptor);

        hDescriptor.Offset(1, m_App->GetCbvSrvUavDescriptorSize());

        srvDesc.Format = fenceTex->GetDesc().Format;
        srvDesc.Texture2D.MipLevels = fenceTex->GetDesc().MipLevels;
        m_App->GetDevice()->CreateShaderResourceView(fenceTex.Get(), &srvDesc, hDescriptor);
    }

    void Level_Ch13_WavesCS::BuildShadersAndInputLayout()
    {
        m_Shaders["standardVS"] = D3DUtil::CompileShader(L"Assets/Shaders/Ch10/Default.hlsl", nullptr, "VS", "vs_5_0");
        m_Shaders["opaquePS"] = D3DUtil::CompileShader(L"Assets/Shaders/Ch10/Default.hlsl", nullptr, "PS", "ps_5_0");

        // Compute shader for waves
        m_Shaders["wavesUpdateCS"] = D3DUtil::CompileShader(L"Assets/Shaders/Ch13/WaveSim.hlsl", nullptr, "UpdateWavesCS", "cs_5_0");
        m_Shaders["wavesDisturbCS"] = D3DUtil::CompileShader(L"Assets/Shaders/Ch13/WaveSim.hlsl", nullptr, "DisturbWavesCS", "cs_5_0");

        m_InputLayout =
        {
            { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
            { "NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
            { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 24, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 }
        };
    }

    void Level_Ch13_WavesCS::BuildLandGeometry()
    {
        GeometryGenerator geoGen;
        GeometryGenerator::MeshData grid = geoGen.CreateGrid(160.0f, 160.0f, 50, 50);

        std::vector<TexVertex> vertices(grid.Vertices.size());
        for (size_t i = 0; i < grid.Vertices.size(); ++i)
        {
            auto& p = grid.Vertices[i].Position;
            vertices[i].Pos = p;
            vertices[i].Pos.y = GetHillsHeight(p.x, p.z);
            vertices[i].Normal = GetHillsNormal(p.x, p.z);
            vertices[i].TexC = grid.Vertices[i].TexC;
        }

        const UINT vbByteSize = (UINT)vertices.size() * sizeof(TexVertex);

        std::vector<std::uint16_t> indices = grid.GetIndices16();
        const UINT ibByteSize = (UINT)indices.size() * sizeof(std::uint16_t);

        auto geo = std::make_unique<MeshGeometry>();
        geo->Name = "landGeo";

        ThrowIfFailed(D3DCreateBlob(vbByteSize, &geo->VertexBufferCPU));
        CopyMemory(geo->VertexBufferCPU->GetBufferPointer(), vertices.data(), vbByteSize);

        ThrowIfFailed(D3DCreateBlob(ibByteSize, &geo->IndexBufferCPU));
        CopyMemory(geo->IndexBufferCPU->GetBufferPointer(), indices.data(), ibByteSize);

        geo->VertexBufferGPU = D3DUtil::CreateDefaultBuffer(m_App->GetDevice(),
            m_App->GetCommandList(), vertices.data(), vbByteSize, geo->VertexBufferUploader);

        geo->IndexBufferGPU = D3DUtil::CreateDefaultBuffer(m_App->GetDevice(),
            m_App->GetCommandList(), indices.data(), ibByteSize, geo->IndexBufferUploader);

        geo->VertexByteStride = sizeof(TexVertex);
        geo->VertexBufferByteSize = vbByteSize;
        geo->IndexFormat = DXGI_FORMAT_R16_UINT;
        geo->IndexBufferByteSize = ibByteSize;

        SubmeshGeometry submesh;
        submesh.IndexCount = (UINT)indices.size();
        submesh.StartIndexLocation = 0;
        submesh.BaseVertexLocation = 0;

        geo->DrawArgs["grid"] = submesh;
        m_Geometries[geo->Name] = std::move(geo);
    }

    void Level_Ch13_WavesCS::BuildWavesGeometry()
    {
        // Create index buffer for waves grid
        std::vector<std::uint32_t> indices(3 * m_TriangleCount);
        int m = m_NumRows;
        int n = m_NumCols;

        int k = 0;
        for (int i = 0; i < m - 1; ++i)
        {
            for (int j = 0; j < n - 1; ++j)
            {
                indices[k] = i * n + j;
                indices[k + 1] = i * n + j + 1;
                indices[k + 2] = (i + 1) * n + j;

                indices[k + 3] = (i + 1) * n + j;
                indices[k + 4] = i * n + j + 1;
                indices[k + 5] = (i + 1) * n + j + 1;

                k += 6;
            }
        }

        UINT ibByteSize = (UINT)indices.size() * sizeof(std::uint32_t);

        auto geo = std::make_unique<MeshGeometry>();
        geo->Name = "waterGeo";

        geo->VertexBufferCPU = nullptr;
        geo->VertexBufferGPU = nullptr;

        ThrowIfFailed(D3DCreateBlob(ibByteSize, &geo->IndexBufferCPU));
        CopyMemory(geo->IndexBufferCPU->GetBufferPointer(), indices.data(), ibByteSize);

        geo->IndexBufferGPU = D3DUtil::CreateDefaultBuffer(m_App->GetDevice(),
            m_App->GetCommandList(), indices.data(), ibByteSize, geo->IndexBufferUploader);

        geo->VertexByteStride = sizeof(TexVertex);
        geo->VertexBufferByteSize = m_VertexCount * sizeof(TexVertex);
        geo->IndexFormat = DXGI_FORMAT_R32_UINT;
        geo->IndexBufferByteSize = ibByteSize;

        SubmeshGeometry submesh;
        submesh.IndexCount = (UINT)indices.size();
        submesh.StartIndexLocation = 0;
        submesh.BaseVertexLocation = 0;

        geo->DrawArgs["grid"] = submesh;
        m_Geometries[geo->Name] = std::move(geo);

        // Create GPU buffers for wave simulation
        UINT64 wavesBufferSize = m_VertexCount * sizeof(XMFLOAT3);

        auto heapProps = CD3DX12_HEAP_PROPERTIES(D3D12_HEAP_TYPE_DEFAULT);
        auto bufferDesc = CD3DX12_RESOURCE_DESC::Buffer(wavesBufferSize, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);

        ThrowIfFailed(m_App->GetDevice()->CreateCommittedResource(
            &heapProps, D3D12_HEAP_FLAG_NONE, &bufferDesc,
            D3D12_RESOURCE_STATE_COMMON, nullptr, IID_PPV_ARGS(&m_WavesPrevSol)));

        ThrowIfFailed(m_App->GetDevice()->CreateCommittedResource(
            &heapProps, D3D12_HEAP_FLAG_NONE, &bufferDesc,
            D3D12_RESOURCE_STATE_COMMON, nullptr, IID_PPV_ARGS(&m_WavesCurrSol)));

        ThrowIfFailed(m_App->GetDevice()->CreateCommittedResource(
            &heapProps, D3D12_HEAP_FLAG_NONE, &bufferDesc,
            D3D12_RESOURCE_STATE_COMMON, nullptr, IID_PPV_ARGS(&m_WavesNextSol)));

        // Initialize wave positions
        std::vector<XMFLOAT3> initialData(m_VertexCount);
        float halfWidth = (n - 1) * m_SpatialStep * 0.5f;
        float halfDepth = (m - 1) * m_SpatialStep * 0.5f;
        for (int i = 0; i < m; ++i)
        {
            float z = halfDepth - i * m_SpatialStep;
            for (int j = 0; j < n; ++j)
            {
                float x = -halfWidth + j * m_SpatialStep;
                initialData[i * n + j] = XMFLOAT3(x, 0.0f, z);
            }
        }

        auto uploadHeapProps = CD3DX12_HEAP_PROPERTIES(D3D12_HEAP_TYPE_UPLOAD);
        auto uploadBufferDesc = CD3DX12_RESOURCE_DESC::Buffer(wavesBufferSize);
        ThrowIfFailed(m_App->GetDevice()->CreateCommittedResource(
            &uploadHeapProps, D3D12_HEAP_FLAG_NONE, &uploadBufferDesc,
            D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&m_WavesUploadBuffer)));

        XMFLOAT3* mappedData = nullptr;
        ThrowIfFailed(m_WavesUploadBuffer->Map(0, nullptr, reinterpret_cast<void**>(&mappedData)));
        memcpy(mappedData, initialData.data(), wavesBufferSize);
        m_WavesUploadBuffer->Unmap(0, nullptr);

        // Copy to GPU buffers
        m_App->GetCommandList()->CopyResource(m_WavesPrevSol.Get(), m_WavesUploadBuffer.Get());
        m_App->GetCommandList()->CopyResource(m_WavesCurrSol.Get(), m_WavesUploadBuffer.Get());
    }

    void Level_Ch13_WavesCS::BuildBoxGeometry()
    {
        GeometryGenerator geoGen;
        GeometryGenerator::MeshData box = geoGen.CreateBox(8.0f, 8.0f, 8.0f, 3);

        std::vector<TexVertex> vertices(box.Vertices.size());
        for (size_t i = 0; i < box.Vertices.size(); ++i)
        {
            auto& p = box.Vertices[i].Position;
            vertices[i].Pos = p;
            vertices[i].Normal = box.Vertices[i].Normal;
            vertices[i].TexC = box.Vertices[i].TexC;
        }

        const UINT vbByteSize = (UINT)vertices.size() * sizeof(TexVertex);

        std::vector<std::uint16_t> indices = box.GetIndices16();
        const UINT ibByteSize = (UINT)indices.size() * sizeof(std::uint16_t);

        auto geo = std::make_unique<MeshGeometry>();
        geo->Name = "boxGeo";

        ThrowIfFailed(D3DCreateBlob(vbByteSize, &geo->VertexBufferCPU));
        CopyMemory(geo->VertexBufferCPU->GetBufferPointer(), vertices.data(), vbByteSize);

        ThrowIfFailed(D3DCreateBlob(ibByteSize, &geo->IndexBufferCPU));
        CopyMemory(geo->IndexBufferCPU->GetBufferPointer(), indices.data(), ibByteSize);

        geo->VertexBufferGPU = D3DUtil::CreateDefaultBuffer(m_App->GetDevice(),
            m_App->GetCommandList(), vertices.data(), vbByteSize, geo->VertexBufferUploader);

        geo->IndexBufferGPU = D3DUtil::CreateDefaultBuffer(m_App->GetDevice(),
            m_App->GetCommandList(), indices.data(), ibByteSize, geo->IndexBufferUploader);

        geo->VertexByteStride = sizeof(TexVertex);
        geo->VertexBufferByteSize = vbByteSize;
        geo->IndexFormat = DXGI_FORMAT_R16_UINT;
        geo->IndexBufferByteSize = ibByteSize;

        SubmeshGeometry submesh;
        submesh.IndexCount = (UINT)indices.size();
        submesh.StartIndexLocation = 0;
        submesh.BaseVertexLocation = 0;

        geo->DrawArgs["box"] = submesh;
        m_Geometries[geo->Name] = std::move(geo);
    }

    void Level_Ch13_WavesCS::BuildPSOs()
    {
        D3D12_GRAPHICS_PIPELINE_STATE_DESC opaquePsoDesc = {};
        opaquePsoDesc.InputLayout = { m_InputLayout.data(), (UINT)m_InputLayout.size() };
        opaquePsoDesc.pRootSignature = m_RootSignature.Get();
        opaquePsoDesc.VS = { m_Shaders["standardVS"]->GetBufferPointer(), m_Shaders["standardVS"]->GetBufferSize() };
        opaquePsoDesc.PS = { m_Shaders["opaquePS"]->GetBufferPointer(), m_Shaders["opaquePS"]->GetBufferSize() };
        opaquePsoDesc.RasterizerState = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);
        opaquePsoDesc.BlendState = CD3DX12_BLEND_DESC(D3D12_DEFAULT);
        opaquePsoDesc.DepthStencilState = CD3DX12_DEPTH_STENCIL_DESC(D3D12_DEFAULT);
        opaquePsoDesc.SampleMask = UINT_MAX;
        opaquePsoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        opaquePsoDesc.NumRenderTargets = 1;
        opaquePsoDesc.RTVFormats[0] = m_App->GetBackBufferFormat();
        opaquePsoDesc.SampleDesc.Count = m_App->Get4xMsaaState() ? 4 : 1;
        opaquePsoDesc.SampleDesc.Quality = m_App->Get4xMsaaState() ? (m_App->Get4xMsaaQuality() - 1) : 0;
        opaquePsoDesc.DSVFormat = m_App->GetDepthStencilFormat();

        ThrowIfFailed(m_App->GetDevice()->CreateGraphicsPipelineState(&opaquePsoDesc, IID_PPV_ARGS(&m_PSOs["opaque"])));

        // Alpha tested PSO
        D3D12_GRAPHICS_PIPELINE_STATE_DESC alphaTestedPsoDesc = opaquePsoDesc;
        alphaTestedPsoDesc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
        ThrowIfFailed(m_App->GetDevice()->CreateGraphicsPipelineState(&alphaTestedPsoDesc, IID_PPV_ARGS(&m_PSOs["alphaTested"])));

        // Transparent PSO
        D3D12_GRAPHICS_PIPELINE_STATE_DESC transparentPsoDesc = opaquePsoDesc;
        D3D12_RENDER_TARGET_BLEND_DESC transparencyBlendDesc;
        transparencyBlendDesc.BlendEnable = true;
        transparencyBlendDesc.LogicOpEnable = false;
        transparencyBlendDesc.SrcBlend = D3D12_BLEND_SRC_ALPHA;
        transparencyBlendDesc.DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
        transparencyBlendDesc.BlendOp = D3D12_BLEND_OP_ADD;
        transparencyBlendDesc.SrcBlendAlpha = D3D12_BLEND_ONE;
        transparencyBlendDesc.DestBlendAlpha = D3D12_BLEND_ZERO;
        transparencyBlendDesc.BlendOpAlpha = D3D12_BLEND_OP_ADD;
        transparencyBlendDesc.LogicOp = D3D12_LOGIC_OP_NOOP;
        transparencyBlendDesc.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
        transparentPsoDesc.BlendState.RenderTarget[0] = transparencyBlendDesc;
        ThrowIfFailed(m_App->GetDevice()->CreateGraphicsPipelineState(&transparentPsoDesc, IID_PPV_ARGS(&m_PSOs["transparent"])));

        // Compute shader PSOs
        D3D12_COMPUTE_PIPELINE_STATE_DESC wavesUpdatePSO = {};
        wavesUpdatePSO.pRootSignature = m_WavesRootSignature.Get();
        wavesUpdatePSO.CS = { m_Shaders["wavesUpdateCS"]->GetBufferPointer(), m_Shaders["wavesUpdateCS"]->GetBufferSize() };
        wavesUpdatePSO.Flags = D3D12_PIPELINE_STATE_FLAG_NONE;
        ThrowIfFailed(m_App->GetDevice()->CreateComputePipelineState(&wavesUpdatePSO, IID_PPV_ARGS(&m_PSOs["wavesUpdate"])));

        D3D12_COMPUTE_PIPELINE_STATE_DESC wavesDisturbPSO = {};
        wavesDisturbPSO.pRootSignature = m_WavesRootSignature.Get();
        wavesDisturbPSO.CS = { m_Shaders["wavesDisturbCS"]->GetBufferPointer(), m_Shaders["wavesDisturbCS"]->GetBufferSize() };
        wavesDisturbPSO.Flags = D3D12_PIPELINE_STATE_FLAG_NONE;
        ThrowIfFailed(m_App->GetDevice()->CreateComputePipelineState(&wavesDisturbPSO, IID_PPV_ARGS(&m_PSOs["wavesDisturb"])));
    }

    void Level_Ch13_WavesCS::BuildFrameResources()
    {
        for (int i = 0; i < FrameResourceCount; ++i)
        {
            m_FrameResources.push_back(std::make_unique<FrameResource>(
                m_App->GetDevice(), 1, (UINT)m_AllRitems.size(), (UINT)m_Materials.size(), m_VertexCount));
        }
    }

    void Level_Ch13_WavesCS::BuildMaterials()
    {
        auto grass = std::make_unique<Material>();
        grass->Name = "grass";
        grass->MatCBIndex = 0;
        grass->DiffuseSrvHeapIndex = 0;
        grass->DiffuseAlbedo = XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f);
        grass->FresnelR0 = XMFLOAT3(0.01f, 0.01f, 0.01f);
        grass->Roughness = 0.125f;

        auto water = std::make_unique<Material>();
        water->Name = "water";
        water->MatCBIndex = 1;
        water->DiffuseSrvHeapIndex = 1;
        water->DiffuseAlbedo = XMFLOAT4(1.0f, 1.0f, 1.0f, 0.5f);
        water->FresnelR0 = XMFLOAT3(0.2f, 0.2f, 0.2f);
        water->Roughness = 0.0f;

        auto wirefence = std::make_unique<Material>();
        wirefence->Name = "wirefence";
        wirefence->MatCBIndex = 2;
        wirefence->DiffuseSrvHeapIndex = 2;
        wirefence->DiffuseAlbedo = XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f);
        wirefence->FresnelR0 = XMFLOAT3(0.1f, 0.1f, 0.1f);
        wirefence->Roughness = 0.25f;

        m_Materials[grass->Name] = std::move(grass);
        m_Materials[water->Name] = std::move(water);
        m_Materials[wirefence->Name] = std::move(wirefence);
    }

    void Level_Ch13_WavesCS::BuildRenderItems()
    {
        auto wavesRitem = std::make_unique<RenderItem>();
        wavesRitem->World = MathHelper::Identity4x4();
        XMStoreFloat4x4(&wavesRitem->TexTransform, XMMatrixScaling(5.0f, 5.0f, 1.0f));
        wavesRitem->ObjCBIndex = 0;
        wavesRitem->Mat = m_Materials["water"].get();
        wavesRitem->Geo = m_Geometries["waterGeo"].get();
        wavesRitem->PrimitiveType = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
        wavesRitem->IndexCount = wavesRitem->Geo->DrawArgs["grid"].IndexCount;
        wavesRitem->StartIndexLocation = wavesRitem->Geo->DrawArgs["grid"].StartIndexLocation;
        wavesRitem->BaseVertexLocation = wavesRitem->Geo->DrawArgs["grid"].BaseVertexLocation;
        m_WavesRitem = wavesRitem.get();
        m_RitemLayer[(int)RenderLayer::Transparent].push_back(wavesRitem.get());
        m_AllRitems.push_back(std::move(wavesRitem));

        auto gridRitem = std::make_unique<RenderItem>();
        gridRitem->World = MathHelper::Identity4x4();
        XMStoreFloat4x4(&gridRitem->TexTransform, XMMatrixScaling(5.0f, 5.0f, 1.0f));
        gridRitem->ObjCBIndex = 1;
        gridRitem->Mat = m_Materials["grass"].get();
        gridRitem->Geo = m_Geometries["landGeo"].get();
        gridRitem->PrimitiveType = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
        gridRitem->IndexCount = gridRitem->Geo->DrawArgs["grid"].IndexCount;
        gridRitem->StartIndexLocation = gridRitem->Geo->DrawArgs["grid"].StartIndexLocation;
        gridRitem->BaseVertexLocation = gridRitem->Geo->DrawArgs["grid"].BaseVertexLocation;
        m_RitemLayer[(int)RenderLayer::Opaque].push_back(gridRitem.get());
        m_AllRitems.push_back(std::move(gridRitem));

        auto boxRitem = std::make_unique<RenderItem>();
        XMStoreFloat4x4(&boxRitem->World, XMMatrixTranslation(3.0f, 2.0f, -9.0f));
        boxRitem->ObjCBIndex = 2;
        boxRitem->Mat = m_Materials["wirefence"].get();
        boxRitem->Geo = m_Geometries["boxGeo"].get();
        boxRitem->PrimitiveType = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
        boxRitem->IndexCount = boxRitem->Geo->DrawArgs["box"].IndexCount;
        boxRitem->StartIndexLocation = boxRitem->Geo->DrawArgs["box"].StartIndexLocation;
        boxRitem->BaseVertexLocation = boxRitem->Geo->DrawArgs["box"].BaseVertexLocation;
        m_RitemLayer[(int)RenderLayer::AlphaTested].push_back(boxRitem.get());
        m_AllRitems.push_back(std::move(boxRitem));
    }

    void Level_Ch13_WavesCS::LoadTextures()
    {
        auto grassTex = std::make_unique<Texture>();
        grassTex->Name = "grassTex";
        grassTex->Filename = L"Assets/Textures/grass.dds";
        ThrowIfFailed(CreateDDSTextureFromFile12(m_App->GetDevice(),
            m_App->GetCommandList(), grassTex->Filename.c_str(),
            grassTex->Resource, grassTex->UploadHeap));
        m_Textures[grassTex->Name] = std::move(grassTex);

        auto waterTex = std::make_unique<Texture>();
        waterTex->Name = "waterTex";
        waterTex->Filename = L"Assets/Textures/water1.dds";
        ThrowIfFailed(CreateDDSTextureFromFile12(m_App->GetDevice(),
            m_App->GetCommandList(), waterTex->Filename.c_str(),
            waterTex->Resource, waterTex->UploadHeap));
        m_Textures[waterTex->Name] = std::move(waterTex);

        auto fenceTex = std::make_unique<Texture>();
        fenceTex->Name = "fenceTex";
        fenceTex->Filename = L"Assets/Textures/WireFence.dds";
        ThrowIfFailed(CreateDDSTextureFromFile12(m_App->GetDevice(),
            m_App->GetCommandList(), fenceTex->Filename.c_str(),
            fenceTex->Resource, fenceTex->UploadHeap));
        m_Textures[fenceTex->Name] = std::move(fenceTex);
    }

    void Level_Ch13_WavesCS::UpdateObjectCBs(const GameTimer& timer)
    {
        auto currObjectCB = m_CurrFrameResource->ObjectCB.get();
        for (auto& e : m_AllRitems)
        {
            if (e->NumFramesDirty > 0)
            {
                XMMATRIX world = XMLoadFloat4x4(&e->World);
                XMMATRIX texTransform = XMLoadFloat4x4(&e->TexTransform);

                ObjectConstants objConstants;
                XMStoreFloat4x4(&objConstants.World, XMMatrixTranspose(world));
                XMStoreFloat4x4(&objConstants.TexTransform, XMMatrixTranspose(texTransform));

                currObjectCB->CopyData(e->ObjCBIndex, objConstants);

                e->NumFramesDirty--;
            }
        }
    }

    void Level_Ch13_WavesCS::UpdateMaterialCBs(const GameTimer& timer)
    {
        auto currMaterialCB = m_CurrFrameResource->MaterialCB.get();
        for (auto& e : m_Materials)
        {
            Material* mat = e.second.get();
            if (mat->NumFramesDirty > 0)
            {
                XMMATRIX matTransform = XMLoadFloat4x4(&mat->MatTransform);

                MaterialConstants matConstants;
                matConstants.DiffuseAlbedo = mat->DiffuseAlbedo;
                matConstants.FresnelR0 = mat->FresnelR0;
                matConstants.Roughness = mat->Roughness;
                XMStoreFloat4x4(&matConstants.MatTransform, XMMatrixTranspose(matTransform));

                currMaterialCB->CopyData(mat->MatCBIndex, matConstants);

                mat->NumFramesDirty--;
            }
        }
    }

    void Level_Ch13_WavesCS::UpdateMainPassCB(const GameTimer& timer)
    {
        m_Camera.UpdateViewMatrix();

        XMMATRIX view = m_Camera.GetView();
        XMMATRIX proj = m_Camera.GetProj();

        XMMATRIX viewProj = XMMatrixMultiply(view, proj);
        XMVECTOR detView = XMMatrixDeterminant(view);
        XMVECTOR detProj = XMMatrixDeterminant(proj);
        XMVECTOR detViewProj = XMMatrixDeterminant(viewProj);
        XMMATRIX invView = XMMatrixInverse(&detView, view);
        XMMATRIX invProj = XMMatrixInverse(&detProj, proj);
        XMMATRIX invViewProj = XMMatrixInverse(&detViewProj, viewProj);

        XMStoreFloat4x4(&m_MainPassCB.View, XMMatrixTranspose(view));
        XMStoreFloat4x4(&m_MainPassCB.InvView, XMMatrixTranspose(invView));
        XMStoreFloat4x4(&m_MainPassCB.Proj, XMMatrixTranspose(proj));
        XMStoreFloat4x4(&m_MainPassCB.InvProj, XMMatrixTranspose(invProj));
        XMStoreFloat4x4(&m_MainPassCB.ViewProj, XMMatrixTranspose(viewProj));
        XMStoreFloat4x4(&m_MainPassCB.InvViewProj, XMMatrixTranspose(invViewProj));
        m_MainPassCB.EyePosW = m_Camera.GetPosition3f();
        m_MainPassCB.RenderTargetSize = XMFLOAT2((float)m_App->GetClientWidth(), (float)m_App->GetClientHeight());
        m_MainPassCB.InvRenderTargetSize = XMFLOAT2(1.0f / m_App->GetClientWidth(), 1.0f / m_App->GetClientHeight());
        m_MainPassCB.NearZ = 1.0f;
        m_MainPassCB.FarZ = 1000.0f;
        m_MainPassCB.TotalTime = timer.TotalTime();
        m_MainPassCB.DeltaTime = timer.DeltaTime();
        m_MainPassCB.AmbientLight = { 0.25f, 0.25f, 0.35f, 1.0f };

        m_MainPassCB.Lights[0].Direction = { 0.57735f, -0.57735f, 0.57735f };
        m_MainPassCB.Lights[0].Strength = { 0.9f, 0.9f, 0.8f };
        m_MainPassCB.Lights[1].Direction = { -0.57735f, -0.57735f, 0.57735f };
        m_MainPassCB.Lights[1].Strength = { 0.3f, 0.3f, 0.3f };
        m_MainPassCB.Lights[2].Direction = { 0.0f, -0.707f, -0.707f };
        m_MainPassCB.Lights[2].Strength = { 0.15f, 0.15f, 0.15f };

        auto currPassCB = m_CurrFrameResource->PassCB.get();
        currPassCB->CopyData(0, m_MainPassCB);
    }

    void Level_Ch13_WavesCS::UpdateWaves(const GameTimer& timer)
    {
        // Update wave simulation using compute shader
        static float t = 0.0f;
        t += timer.DeltaTime();

        // Disturb waves periodically
        if (t >= 0.25f)
        {
            int i = MathHelper::Rand(4, m_NumRows - 5);
            int j = MathHelper::Rand(4, m_NumCols - 5);
            float r = MathHelper::RandF(0.2f, 0.5f);

            // Execute disturb compute shader
            auto cmdAlloc = m_CurrFrameResource->CmdListAlloc;
            auto cmdList = m_App->GetCommandList();

            cmdList->SetPipelineState(m_PSOs["wavesDisturb"].Get());
            cmdList->SetComputeRootSignature(m_WavesRootSignature.Get());

            UINT disturbData[4] = { (UINT)i, (UINT)j, *(UINT*)&r, 0 };
            cmdList->SetComputeRoot32BitConstants(0, 4, disturbData, 0);
            cmdList->SetComputeRootShaderResourceView(1, m_WavesCurrSol->GetGPUVirtualAddress());
            cmdList->SetComputeRootUnorderedAccessView(3, m_WavesCurrSol->GetGPUVirtualAddress());

            t = 0.0f;
        }

        // Update water material texture coordinates
        auto waterMat = m_Materials["water"].get();
        float& tu = waterMat->MatTransform(3, 0);
        float& tv = waterMat->MatTransform(3, 1);
        tu += 0.1f * timer.DeltaTime();
        tv += 0.02f * timer.DeltaTime();
        if (tu >= 1.0f) tu -= 1.0f;
        if (tv >= 1.0f) tv -= 1.0f;
        waterMat->NumFramesDirty = FrameResourceCount;
    }

    void Level_Ch13_WavesCS::DrawRenderItems(ID3D12GraphicsCommandList* cmdList, const std::vector<RenderItem*>& ritems)
    {
        UINT objCBByteSize = D3DUtil::CalcConstantBufferByteSize(sizeof(ObjectConstants));
        UINT matCBByteSize = D3DUtil::CalcConstantBufferByteSize(sizeof(MaterialConstants));

        auto objectCB = m_CurrFrameResource->ObjectCB->Resource();
        auto matCB = m_CurrFrameResource->MaterialCB->Resource();

        for (size_t i = 0; i < ritems.size(); ++i)
        {
            auto ri = ritems[i];

            if (ri->Geo->VertexBufferGPU)
            {
                auto vbv = ri->Geo->VertexBufferView();
                cmdList->IASetVertexBuffers(0, 1, &vbv);
            }
            auto ibv = ri->Geo->IndexBufferView();
            cmdList->IASetIndexBuffer(&ibv);
            cmdList->IASetPrimitiveTopology(ri->PrimitiveType);

            CD3DX12_GPU_DESCRIPTOR_HANDLE tex(m_SrvDescriptorHeap->GetGPUDescriptorHandleForHeapStart());
            tex.Offset(ri->Mat->DiffuseSrvHeapIndex, m_App->GetCbvSrvUavDescriptorSize());

            D3D12_GPU_VIRTUAL_ADDRESS objCBAddress = objectCB->GetGPUVirtualAddress() + ri->ObjCBIndex * objCBByteSize;
            D3D12_GPU_VIRTUAL_ADDRESS matCBAddress = matCB->GetGPUVirtualAddress() + ri->Mat->MatCBIndex * matCBByteSize;

            cmdList->SetGraphicsRootDescriptorTable(0, tex);
            cmdList->SetGraphicsRootConstantBufferView(1, objCBAddress);
            cmdList->SetGraphicsRootConstantBufferView(3, matCBAddress);

            cmdList->DrawIndexedInstanced(ri->IndexCount, 1, ri->StartIndexLocation, ri->BaseVertexLocation, 0);
        }
    }

    std::array<const CD3DX12_STATIC_SAMPLER_DESC, 6> Level_Ch13_WavesCS::GetStaticSamplers()
    {
        const CD3DX12_STATIC_SAMPLER_DESC pointWrap(
            0, D3D12_FILTER_MIN_MAG_MIP_POINT, D3D12_TEXTURE_ADDRESS_MODE_WRAP, D3D12_TEXTURE_ADDRESS_MODE_WRAP, D3D12_TEXTURE_ADDRESS_MODE_WRAP);
        const CD3DX12_STATIC_SAMPLER_DESC pointClamp(
            1, D3D12_FILTER_MIN_MAG_MIP_POINT, D3D12_TEXTURE_ADDRESS_MODE_CLAMP, D3D12_TEXTURE_ADDRESS_MODE_CLAMP, D3D12_TEXTURE_ADDRESS_MODE_CLAMP);
        const CD3DX12_STATIC_SAMPLER_DESC linearWrap(
            2, D3D12_FILTER_MIN_MAG_MIP_LINEAR, D3D12_TEXTURE_ADDRESS_MODE_WRAP, D3D12_TEXTURE_ADDRESS_MODE_WRAP, D3D12_TEXTURE_ADDRESS_MODE_WRAP);
        const CD3DX12_STATIC_SAMPLER_DESC linearClamp(
            3, D3D12_FILTER_MIN_MAG_MIP_LINEAR, D3D12_TEXTURE_ADDRESS_MODE_CLAMP, D3D12_TEXTURE_ADDRESS_MODE_CLAMP, D3D12_TEXTURE_ADDRESS_MODE_CLAMP);
        const CD3DX12_STATIC_SAMPLER_DESC anisotropicWrap(
            4, D3D12_FILTER_ANISOTROPIC, D3D12_TEXTURE_ADDRESS_MODE_WRAP, D3D12_TEXTURE_ADDRESS_MODE_WRAP, D3D12_TEXTURE_ADDRESS_MODE_WRAP, 0.0f, 8);
        const CD3DX12_STATIC_SAMPLER_DESC anisotropicClamp(
            5, D3D12_FILTER_ANISOTROPIC, D3D12_TEXTURE_ADDRESS_MODE_CLAMP, D3D12_TEXTURE_ADDRESS_MODE_CLAMP, D3D12_TEXTURE_ADDRESS_MODE_CLAMP, 0.0f, 8);

        return { pointWrap, pointClamp, linearWrap, linearClamp, anisotropicWrap, anisotropicClamp };
    }

    float Level_Ch13_WavesCS::GetHillsHeight(float x, float z) const
    {
        return 0.3f * (z * sinf(0.1f * x) + x * cosf(0.1f * z));
    }

    DirectX::XMFLOAT3 Level_Ch13_WavesCS::GetHillsNormal(float x, float z) const
    {
        XMFLOAT3 n(
            -0.03f * z * cosf(0.1f * x) - 0.3f * cosf(0.1f * z),
            1.0f,
            -0.3f * sinf(0.1f * x) + 0.03f * x * sinf(0.1f * z));

        XMVECTOR unitNormal = XMVector3Normalize(XMLoadFloat3(&n));
        XMStoreFloat3(&n, unitNormal);
        return n;
    }

} // namespace Framework
