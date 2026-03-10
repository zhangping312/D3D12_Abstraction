//***************************************************************************************
// Level_Ch10_Blend.cpp
// 
// Chapter 10: Blending - Blend Demo
// Based on BlendApp.cpp by Frank Luna (C) 2015 All Rights Reserved.
//***************************************************************************************

#include "Levels/Level_Ch10_Blend.hpp"
#include "Core/Application.hpp"
#include "Graphics/GeometryGenerator.hpp"
#include "Graphics/DDSTextureLoader.hpp"

#ifdef HAS_IMGUI
#include <imgui.h>
#endif

using namespace DirectX;

namespace Framework
{
    void Level_Ch10_Blend::OnLoad(Application* app)
    {
        Level::OnLoad(app);

        ThrowIfFailed(app->GetCommandList()->Reset(app->GetCommandAllocator(), nullptr));

        m_CbvSrvDescriptorSize = app->GetDevice()->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);

        m_Waves = MakeUnique<Waves>(128, 128, 1.0f, 0.03f, 4.0f, 0.2f);

        LoadTextures();
        BuildRootSignature();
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

    void Level_Ch10_Blend::OnUnload()
    {
        if (m_App) m_App->FlushCommandQueue();

        m_FrameResources.clear();
        m_AllRitems.clear();
        m_OpaqueRitems.clear();
        m_TransparentRitems.clear();
        m_AlphaTestedRitems.clear();
        m_WavesRitem = nullptr;
        m_Waves.reset();
        m_Geometries.clear();
        m_Materials.clear();
        m_Textures.clear();
        m_Shaders.clear();
        m_PSOs.clear();
        m_SrvDescriptorHeap.Reset();
        m_RootSignature.Reset();

        Level::OnUnload();
    }

    void Level_Ch10_Blend::OnResize(uint32 width, uint32 height)
    {
        XMMATRIX P = XMMatrixPerspectiveFovLH(0.25f * MathHelper::Pi, m_App->GetAspectRatio(), 1.0f, 1000.0f);
        XMStoreFloat4x4(&m_Proj, P);
    }

    void Level_Ch10_Blend::Update(const GameTimer& timer)
    {
        UpdateCamera(timer);

        m_CurrFrameResourceIndex = (m_CurrFrameResourceIndex + 1) % NumFrameResources;
        m_CurrFrameResource = m_FrameResources[m_CurrFrameResourceIndex].get();

        if (m_CurrFrameResource->Fence != 0 && m_App->GetFence()->GetCompletedValue() < m_CurrFrameResource->Fence)
        {
            HANDLE eventHandle = CreateEventEx(nullptr, nullptr, false, EVENT_ALL_ACCESS);
            ThrowIfFailed(m_App->GetFence()->SetEventOnCompletion(m_CurrFrameResource->Fence, eventHandle));
            WaitForSingleObject(eventHandle, INFINITE);
            CloseHandle(eventHandle);
        }

        AnimateMaterials(timer);
        UpdateObjectCBs(timer);
        UpdateMaterialCBs(timer);
        UpdateMainPassCB(timer);
        UpdateWaves(timer);
    }

    void Level_Ch10_Blend::Render(const GameTimer& timer)
    {
        auto cmdListAlloc = m_CurrFrameResource->CmdListAlloc.Get();
        auto cmdList = m_App->GetCommandList();
        auto cmdQueue = m_App->GetCommandQueue();

        ThrowIfFailed(cmdListAlloc->Reset());
        ThrowIfFailed(cmdList->Reset(cmdListAlloc, m_PSOs["opaque"].Get()));

        auto viewport = m_App->GetScreenViewport();
        auto scissorRect = m_App->GetScissorRect();
        cmdList->RSSetViewports(1, &viewport);
        cmdList->RSSetScissorRects(1, &scissorRect);

        auto barrier = CD3DX12_RESOURCE_BARRIER::Transition(
            m_App->CurrentBackBuffer(),
            D3D12_RESOURCE_STATE_PRESENT,
            D3D12_RESOURCE_STATE_RENDER_TARGET);
        cmdList->ResourceBarrier(1, &barrier);

        // Use fog color as clear color
        XMFLOAT4 fogColor = { 0.7f, 0.7f, 0.7f, 1.0f };
        cmdList->ClearRenderTargetView(m_App->CurrentBackBufferView(), reinterpret_cast<float*>(&fogColor), 0, nullptr);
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
        DrawRenderItems(cmdList, m_OpaqueRitems);

        // Draw alpha tested items
        cmdList->SetPipelineState(m_PSOs["alphaTested"].Get());
        DrawRenderItems(cmdList, m_AlphaTestedRitems);

        // Draw transparent items
        cmdList->SetPipelineState(m_PSOs["transparent"].Get());
        DrawRenderItems(cmdList, m_TransparentRitems);

        barrier = CD3DX12_RESOURCE_BARRIER::Transition(
            m_App->CurrentBackBuffer(),
            D3D12_RESOURCE_STATE_RENDER_TARGET,
            D3D12_RESOURCE_STATE_PRESENT);
        cmdList->ResourceBarrier(1, &barrier);

        ThrowIfFailed(cmdList->Close());

        ID3D12CommandList* cmdsLists[] = { cmdList };
        cmdQueue->ExecuteCommandLists(_countof(cmdsLists), cmdsLists);

        m_App->Present();

        m_CurrFrameResource->Fence = ++m_App->GetCurrentFence();
        cmdQueue->Signal(m_App->GetFence(), m_App->GetCurrentFence());
    }

    void Level_Ch10_Blend::OnGUI()
    {
#ifdef HAS_IMGUI
        ImGui::Begin("Chapter 10: Blending");
        ImGui::Text("Demonstrates:");
        ImGui::BulletText("Alpha blending (transparent water)");
        ImGui::BulletText("Alpha testing (wire fence)");
        ImGui::BulletText("Fog effect");
        ImGui::Separator();
        ImGui::SliderFloat("Radius", &m_Radius, 5.0f, 150.0f);
        ImGui::End();
#endif
    }

    void Level_Ch10_Blend::OnMouseDown(WPARAM btnState, int x, int y)
    {
        m_LastMousePos.x = x;
        m_LastMousePos.y = y;
    }

    void Level_Ch10_Blend::OnMouseUp(WPARAM btnState, int x, int y) {}

    void Level_Ch10_Blend::OnMouseMove(WPARAM btnState, int x, int y)
    {
        if ((btnState & MK_LBUTTON) != 0)
        {
            float dx = XMConvertToRadians(0.25f * static_cast<float>(x - m_LastMousePos.x));
            float dy = XMConvertToRadians(0.25f * static_cast<float>(y - m_LastMousePos.y));

            m_Theta += dx;
            m_Phi += dy;
            m_Phi = MathHelper::Clamp(m_Phi, 0.1f, MathHelper::Pi - 0.1f);
        }
        else if ((btnState & MK_RBUTTON) != 0)
        {
            float dx = 0.2f * static_cast<float>(x - m_LastMousePos.x);
            float dy = 0.2f * static_cast<float>(y - m_LastMousePos.y);
            m_Radius += dx - dy;
            m_Radius = MathHelper::Clamp(m_Radius, 5.0f, 150.0f);
        }

        m_LastMousePos.x = x;
        m_LastMousePos.y = y;
    }

    void Level_Ch10_Blend::UpdateCamera(const GameTimer& timer)
    {
        m_EyePos.x = m_Radius * sinf(m_Phi) * cosf(m_Theta);
        m_EyePos.z = m_Radius * sinf(m_Phi) * sinf(m_Theta);
        m_EyePos.y = m_Radius * cosf(m_Phi);

        XMVECTOR pos = XMVectorSet(m_EyePos.x, m_EyePos.y, m_EyePos.z, 1.0f);
        XMVECTOR target = XMVectorZero();
        XMVECTOR up = XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);

        XMMATRIX view = XMMatrixLookAtLH(pos, target, up);
        XMStoreFloat4x4(&m_View, view);
    }

    void Level_Ch10_Blend::AnimateMaterials(const GameTimer& timer)
    {
        auto waterMat = m_Materials["water"].get();

        float& tu = waterMat->MatTransform(3, 0);
        float& tv = waterMat->MatTransform(3, 1);

        tu += 0.1f * timer.DeltaTime();
        tv += 0.02f * timer.DeltaTime();

        if (tu >= 1.0f) tu -= 1.0f;
        if (tv >= 1.0f) tv -= 1.0f;

        waterMat->NumFramesDirty = NumFrameResources;
    }

    void Level_Ch10_Blend::UpdateObjectCBs(const GameTimer& timer)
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

    void Level_Ch10_Blend::UpdateMaterialCBs(const GameTimer& timer)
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

    void Level_Ch10_Blend::UpdateMainPassCB(const GameTimer& timer)
    {
        XMMATRIX view = XMLoadFloat4x4(&m_View);
        XMMATRIX proj = XMLoadFloat4x4(&m_Proj);

        XMMATRIX viewProj = XMMatrixMultiply(view, proj);
        auto detView = XMMatrixDeterminant(view);
        auto detProj = XMMatrixDeterminant(proj);
        auto detViewProj = XMMatrixDeterminant(viewProj);
        XMMATRIX invView = XMMatrixInverse(&detView, view);
        XMMATRIX invProj = XMMatrixInverse(&detProj, proj);
        XMMATRIX invViewProj = XMMatrixInverse(&detViewProj, viewProj);

        XMStoreFloat4x4(&m_MainPassCB.View, XMMatrixTranspose(view));
        XMStoreFloat4x4(&m_MainPassCB.InvView, XMMatrixTranspose(invView));
        XMStoreFloat4x4(&m_MainPassCB.Proj, XMMatrixTranspose(proj));
        XMStoreFloat4x4(&m_MainPassCB.InvProj, XMMatrixTranspose(invProj));
        XMStoreFloat4x4(&m_MainPassCB.ViewProj, XMMatrixTranspose(viewProj));
        XMStoreFloat4x4(&m_MainPassCB.InvViewProj, XMMatrixTranspose(invViewProj));
        m_MainPassCB.EyePosW = m_EyePos;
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

    void Level_Ch10_Blend::UpdateWaves(const GameTimer& timer)
    {
        static float t_base = 0.0f;
        if ((timer.TotalTime() - t_base) >= 0.25f)
        {
            t_base += 0.25f;
            int i = MathHelper::Rand(4, m_Waves->RowCount() - 5);
            int j = MathHelper::Rand(4, m_Waves->ColumnCount() - 5);
            float r = MathHelper::RandF(0.2f, 0.5f);
            m_Waves->Disturb(i, j, r);
        }

        m_Waves->Update(timer.DeltaTime());

        auto currWavesVB = m_CurrFrameResource->WavesVB.get();
        for (int i = 0; i < m_Waves->VertexCount(); ++i)
        {
            Vertex v;
            v.Pos = m_Waves->Position(i);
            v.Color = XMFLOAT4(Colors::Blue);
            currWavesVB->CopyData(i, v);
        }

        m_WavesRitem->Geo->VertexBufferGPU = currWavesVB->Resource();
    }

    void Level_Ch10_Blend::LoadTextures()
    {
        auto grassTex = MakeUnique<Texture>();
        grassTex->Name = "grassTex";
        grassTex->Filename = L"Assets/Textures/grass.dds";
        ThrowIfFailed(DirectX::CreateDDSTextureFromFile12(m_App->GetDevice(),
            m_App->GetCommandList(), grassTex->Filename.c_str(),
            grassTex->Resource, grassTex->UploadHeap));

        auto waterTex = MakeUnique<Texture>();
        waterTex->Name = "waterTex";
        waterTex->Filename = L"Assets/Textures/water1.dds";
        ThrowIfFailed(DirectX::CreateDDSTextureFromFile12(m_App->GetDevice(),
            m_App->GetCommandList(), waterTex->Filename.c_str(),
            waterTex->Resource, waterTex->UploadHeap));

        auto fenceTex = MakeUnique<Texture>();
        fenceTex->Name = "fenceTex";
        fenceTex->Filename = L"Assets/Textures/WireFence.dds";
        ThrowIfFailed(DirectX::CreateDDSTextureFromFile12(m_App->GetDevice(),
            m_App->GetCommandList(), fenceTex->Filename.c_str(),
            fenceTex->Resource, fenceTex->UploadHeap));

        m_Textures[grassTex->Name] = std::move(grassTex);
        m_Textures[waterTex->Name] = std::move(waterTex);
        m_Textures[fenceTex->Name] = std::move(fenceTex);
    }

    void Level_Ch10_Blend::BuildRootSignature()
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
            OutputDebugStringA(reinterpret_cast<char*>(errorBlob->GetBufferPointer()));
        ThrowIfFailed(hr);

        ThrowIfFailed(m_App->GetDevice()->CreateRootSignature(
            0, serializedRootSig->GetBufferPointer(), serializedRootSig->GetBufferSize(),
            IID_PPV_ARGS(&m_RootSignature)));
    }

    void Level_Ch10_Blend::BuildDescriptorHeaps()
    {
        D3D12_DESCRIPTOR_HEAP_DESC srvHeapDesc = {};
        srvHeapDesc.NumDescriptors = 3;
        srvHeapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
        srvHeapDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
        ThrowIfFailed(m_App->GetDevice()->CreateDescriptorHeap(&srvHeapDesc, IID_PPV_ARGS(&m_SrvDescriptorHeap)));

        CD3DX12_CPU_DESCRIPTOR_HANDLE hDescriptor(m_SrvDescriptorHeap->GetCPUDescriptorHandleForHeapStart());

        auto grassTex = m_Textures["grassTex"]->Resource;
        auto waterTex = m_Textures["waterTex"]->Resource;
        auto fenceTex = m_Textures["fenceTex"]->Resource;

        D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc = {};
        srvDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        srvDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        srvDesc.Texture2D.MostDetailedMip = 0;
        srvDesc.Texture2D.MipLevels = -1;

        srvDesc.Format = grassTex->GetDesc().Format;
        m_App->GetDevice()->CreateShaderResourceView(grassTex.Get(), &srvDesc, hDescriptor);

        hDescriptor.Offset(1, m_CbvSrvDescriptorSize);
        srvDesc.Format = waterTex->GetDesc().Format;
        m_App->GetDevice()->CreateShaderResourceView(waterTex.Get(), &srvDesc, hDescriptor);

        hDescriptor.Offset(1, m_CbvSrvDescriptorSize);
        srvDesc.Format = fenceTex->GetDesc().Format;
        m_App->GetDevice()->CreateShaderResourceView(fenceTex.Get(), &srvDesc, hDescriptor);
    }

    void Level_Ch10_Blend::BuildShadersAndInputLayout()
    {
        const D3D_SHADER_MACRO defines[] = { "FOG", "1", NULL, NULL };
        const D3D_SHADER_MACRO alphaTestDefines[] = { "FOG", "1", "ALPHA_TEST", "1", NULL, NULL };

        m_Shaders["standardVS"] = D3DUtil::CompileShader(L"Assets/Shaders/Ch10/Default.hlsl", defines, "VS", "vs_5_0");
        m_Shaders["opaquePS"] = D3DUtil::CompileShader(L"Assets/Shaders/Ch10/Default.hlsl", defines, "PS", "ps_5_0");
        m_Shaders["alphaTestedPS"] = D3DUtil::CompileShader(L"Assets/Shaders/Ch10/Default.hlsl", alphaTestDefines, "PS", "ps_5_0");

        m_InputLayout =
        {
            { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
            { "NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
            { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 24, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 }
        };
    }

    void Level_Ch10_Blend::BuildLandGeometry()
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

        auto geo = MakeUnique<MeshGeometry>();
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

    void Level_Ch10_Blend::BuildWavesGeometry()
    {
        std::vector<std::uint16_t> indices(3 * m_Waves->TriangleCount());

        int m = m_Waves->RowCount();
        int n = m_Waves->ColumnCount();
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

        UINT vbByteSize = m_Waves->VertexCount() * sizeof(Vertex);
        UINT ibByteSize = (UINT)indices.size() * sizeof(std::uint16_t);

        auto geo = MakeUnique<MeshGeometry>();
        geo->Name = "waterGeo";

        geo->VertexBufferCPU = nullptr;
        geo->VertexBufferGPU = nullptr;

        ThrowIfFailed(D3DCreateBlob(ibByteSize, &geo->IndexBufferCPU));
        CopyMemory(geo->IndexBufferCPU->GetBufferPointer(), indices.data(), ibByteSize);

        geo->IndexBufferGPU = D3DUtil::CreateDefaultBuffer(m_App->GetDevice(),
            m_App->GetCommandList(), indices.data(), ibByteSize, geo->IndexBufferUploader);

        geo->VertexByteStride = sizeof(Vertex);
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

    void Level_Ch10_Blend::BuildBoxGeometry()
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

        auto geo = MakeUnique<MeshGeometry>();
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

    void Level_Ch10_Blend::BuildPSOs()
    {
        D3D12_GRAPHICS_PIPELINE_STATE_DESC opaquePsoDesc = {};
        opaquePsoDesc.InputLayout = { m_InputLayout.data(), static_cast<UINT>(m_InputLayout.size()) };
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

        // Alpha tested PSO
        D3D12_GRAPHICS_PIPELINE_STATE_DESC alphaTestedPsoDesc = opaquePsoDesc;
        alphaTestedPsoDesc.PS = { m_Shaders["alphaTestedPS"]->GetBufferPointer(), m_Shaders["alphaTestedPS"]->GetBufferSize() };
        alphaTestedPsoDesc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
        ThrowIfFailed(m_App->GetDevice()->CreateGraphicsPipelineState(&alphaTestedPsoDesc, IID_PPV_ARGS(&m_PSOs["alphaTested"])));
    }

    void Level_Ch10_Blend::BuildFrameResources()
    {
        for (int i = 0; i < NumFrameResources; ++i)
        {
            m_FrameResources.push_back(MakeUnique<FrameResource>(
                m_App->GetDevice(), 1,
                static_cast<uint32>(m_AllRitems.size()),
                static_cast<uint32>(m_Materials.size()),
                m_Waves->VertexCount()));
        }
    }

    void Level_Ch10_Blend::BuildMaterials()
    {
        auto grass = MakeUnique<Material>();
        grass->Name = "grass";
        grass->MatCBIndex = 0;
        grass->DiffuseSrvHeapIndex = 0;
        grass->DiffuseAlbedo = XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f);
        grass->FresnelR0 = XMFLOAT3(0.01f, 0.01f, 0.01f);
        grass->Roughness = 0.125f;

        auto water = MakeUnique<Material>();
        water->Name = "water";
        water->MatCBIndex = 1;
        water->DiffuseSrvHeapIndex = 1;
        water->DiffuseAlbedo = XMFLOAT4(1.0f, 1.0f, 1.0f, 0.5f);
        water->FresnelR0 = XMFLOAT3(0.1f, 0.1f, 0.1f);
        water->Roughness = 0.0f;

        auto wirefence = MakeUnique<Material>();
        wirefence->Name = "wirefence";
        wirefence->MatCBIndex = 2;
        wirefence->DiffuseSrvHeapIndex = 2;
        wirefence->DiffuseAlbedo = XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f);
        wirefence->FresnelR0 = XMFLOAT3(0.1f, 0.1f, 0.1f);
        wirefence->Roughness = 0.25f;

        m_Materials["grass"] = std::move(grass);
        m_Materials["water"] = std::move(water);
        m_Materials["wirefence"] = std::move(wirefence);
    }

    void Level_Ch10_Blend::BuildRenderItems()
    {
        auto wavesRitem = MakeUnique<RenderItem>();
        wavesRitem->World = MathHelper::Identity4x4();
        XMStoreFloat4x4(&wavesRitem->TexTransform, XMMatrixScaling(5.0f, 5.0f, 1.0f));
        wavesRitem->ObjCBIndex = 0;
        wavesRitem->Mat = m_Materials["water"].get();
        wavesRitem->Geo = m_Geometries["waterGeo"].get();
        wavesRitem->PrimitiveType = D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
        wavesRitem->IndexCount = wavesRitem->Geo->DrawArgs["grid"].IndexCount;
        wavesRitem->StartIndexLocation = wavesRitem->Geo->DrawArgs["grid"].StartIndexLocation;
        wavesRitem->BaseVertexLocation = wavesRitem->Geo->DrawArgs["grid"].BaseVertexLocation;

        m_WavesRitem = wavesRitem.get();
        m_TransparentRitems.push_back(wavesRitem.get());
        m_AllRitems.push_back(std::move(wavesRitem));

        auto gridRitem = MakeUnique<RenderItem>();
        gridRitem->World = MathHelper::Identity4x4();
        XMStoreFloat4x4(&gridRitem->TexTransform, XMMatrixScaling(5.0f, 5.0f, 1.0f));
        gridRitem->ObjCBIndex = 1;
        gridRitem->Mat = m_Materials["grass"].get();
        gridRitem->Geo = m_Geometries["landGeo"].get();
        gridRitem->PrimitiveType = D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
        gridRitem->IndexCount = gridRitem->Geo->DrawArgs["grid"].IndexCount;
        gridRitem->StartIndexLocation = gridRitem->Geo->DrawArgs["grid"].StartIndexLocation;
        gridRitem->BaseVertexLocation = gridRitem->Geo->DrawArgs["grid"].BaseVertexLocation;

        m_OpaqueRitems.push_back(gridRitem.get());
        m_AllRitems.push_back(std::move(gridRitem));

        auto boxRitem = MakeUnique<RenderItem>();
        XMStoreFloat4x4(&boxRitem->World, XMMatrixTranslation(3.0f, 2.0f, -9.0f));
        boxRitem->ObjCBIndex = 2;
        boxRitem->Mat = m_Materials["wirefence"].get();
        boxRitem->Geo = m_Geometries["boxGeo"].get();
        boxRitem->PrimitiveType = D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
        boxRitem->IndexCount = boxRitem->Geo->DrawArgs["box"].IndexCount;
        boxRitem->StartIndexLocation = boxRitem->Geo->DrawArgs["box"].StartIndexLocation;
        boxRitem->BaseVertexLocation = boxRitem->Geo->DrawArgs["box"].BaseVertexLocation;

        m_AlphaTestedRitems.push_back(boxRitem.get());
        m_AllRitems.push_back(std::move(boxRitem));
    }

    void Level_Ch10_Blend::DrawRenderItems(ID3D12GraphicsCommandList* cmdList, const std::vector<RenderItem*>& items)
    {
        UINT objCBByteSize = D3DUtil::CalcConstantBufferByteSize(sizeof(ObjectConstants));
        UINT matCBByteSize = D3DUtil::CalcConstantBufferByteSize(sizeof(MaterialConstants));

        auto objectCB = m_CurrFrameResource->ObjectCB->Resource();
        auto matCB = m_CurrFrameResource->MaterialCB->Resource();

        for (size_t i = 0; i < items.size(); ++i)
        {
            auto ri = items[i];

            auto vbv = ri->Geo->VertexBufferView();
            auto ibv = ri->Geo->IndexBufferView();
            cmdList->IASetVertexBuffers(0, 1, &vbv);
            cmdList->IASetIndexBuffer(&ibv);
            cmdList->IASetPrimitiveTopology(ri->PrimitiveType);

            CD3DX12_GPU_DESCRIPTOR_HANDLE tex(m_SrvDescriptorHeap->GetGPUDescriptorHandleForHeapStart());
            tex.Offset(ri->Mat->DiffuseSrvHeapIndex, m_CbvSrvDescriptorSize);

            D3D12_GPU_VIRTUAL_ADDRESS objCBAddress = objectCB->GetGPUVirtualAddress() + ri->ObjCBIndex * objCBByteSize;
            D3D12_GPU_VIRTUAL_ADDRESS matCBAddress = matCB->GetGPUVirtualAddress() + ri->Mat->MatCBIndex * matCBByteSize;

            cmdList->SetGraphicsRootDescriptorTable(0, tex);
            cmdList->SetGraphicsRootConstantBufferView(1, objCBAddress);
            cmdList->SetGraphicsRootConstantBufferView(3, matCBAddress);

            cmdList->DrawIndexedInstanced(ri->IndexCount, 1, ri->StartIndexLocation, ri->BaseVertexLocation, 0);
        }
    }

    float Level_Ch10_Blend::GetHillsHeight(float x, float z) const
    {
        return 0.3f * (z * sinf(0.1f * x) + x * cosf(0.1f * z));
    }

    XMFLOAT3 Level_Ch10_Blend::GetHillsNormal(float x, float z) const
    {
        XMFLOAT3 n(
            -0.03f * z * cosf(0.1f * x) - 0.3f * cosf(0.1f * z),
            1.0f,
            -0.3f * sinf(0.1f * x) + 0.03f * x * sinf(0.1f * z));

        XMVECTOR unitNormal = XMVector3Normalize(XMLoadFloat3(&n));
        XMStoreFloat3(&n, unitNormal);

        return n;
    }

    std::array<const CD3DX12_STATIC_SAMPLER_DESC, 6> Level_Ch10_Blend::GetStaticSamplers()
    {
        const CD3DX12_STATIC_SAMPLER_DESC pointWrap(0, D3D12_FILTER_MIN_MAG_MIP_POINT, D3D12_TEXTURE_ADDRESS_MODE_WRAP, D3D12_TEXTURE_ADDRESS_MODE_WRAP, D3D12_TEXTURE_ADDRESS_MODE_WRAP);
        const CD3DX12_STATIC_SAMPLER_DESC pointClamp(1, D3D12_FILTER_MIN_MAG_MIP_POINT, D3D12_TEXTURE_ADDRESS_MODE_CLAMP, D3D12_TEXTURE_ADDRESS_MODE_CLAMP, D3D12_TEXTURE_ADDRESS_MODE_CLAMP);
        const CD3DX12_STATIC_SAMPLER_DESC linearWrap(2, D3D12_FILTER_MIN_MAG_MIP_LINEAR, D3D12_TEXTURE_ADDRESS_MODE_WRAP, D3D12_TEXTURE_ADDRESS_MODE_WRAP, D3D12_TEXTURE_ADDRESS_MODE_WRAP);
        const CD3DX12_STATIC_SAMPLER_DESC linearClamp(3, D3D12_FILTER_MIN_MAG_MIP_LINEAR, D3D12_TEXTURE_ADDRESS_MODE_CLAMP, D3D12_TEXTURE_ADDRESS_MODE_CLAMP, D3D12_TEXTURE_ADDRESS_MODE_CLAMP);
        const CD3DX12_STATIC_SAMPLER_DESC anisotropicWrap(4, D3D12_FILTER_ANISOTROPIC, D3D12_TEXTURE_ADDRESS_MODE_WRAP, D3D12_TEXTURE_ADDRESS_MODE_WRAP, D3D12_TEXTURE_ADDRESS_MODE_WRAP, 0.0f, 8);
        const CD3DX12_STATIC_SAMPLER_DESC anisotropicClamp(5, D3D12_FILTER_ANISOTROPIC, D3D12_TEXTURE_ADDRESS_MODE_CLAMP, D3D12_TEXTURE_ADDRESS_MODE_CLAMP, D3D12_TEXTURE_ADDRESS_MODE_CLAMP, 0.0f, 8);

        return { pointWrap, pointClamp, linearWrap, linearClamp, anisotropicWrap, anisotropicClamp };
    }

} // namespace Framework
