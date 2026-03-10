//***************************************************************************************
// Level_Ch16_InstancingAndCulling.cpp
// 
// Chapter 16: Instancing and Frustum Culling
// Based on InstancingAndCullingApp.cpp by Frank Luna (C) 2015 All Rights Reserved.
//***************************************************************************************

#include "Levels/Level_Ch16_InstancingAndCulling.hpp"
#include "Core/Application.hpp"
#include "Graphics/GeometryGenerator.hpp"
#include "Graphics/DDSTextureLoader.hpp"
#include <fstream>

#ifdef HAS_IMGUI
#include <imgui.h>
#endif

using namespace DirectX;

namespace Framework
{
    void Level_Ch16_InstancingAndCulling::OnLoad(Application* app)
    {
        Level::OnLoad(app);

        ThrowIfFailed(app->GetCommandList()->Reset(app->GetCommandAllocator(), nullptr));

        m_Camera.SetPosition(0.0f, 2.0f, -15.0f);

        LoadTextures();
        BuildRootSignature();
        BuildDescriptorHeaps();
        BuildShadersAndInputLayout();
        BuildSkullGeometry();
        BuildMaterials();
        BuildRenderItems();
        BuildFrameResources();
        BuildPSOs();

        ThrowIfFailed(app->GetCommandList()->Close());
        ID3D12CommandList* cmdsLists[] = { app->GetCommandList() };
        app->GetCommandQueue()->ExecuteCommandLists(_countof(cmdsLists), cmdsLists);

        app->FlushCommandQueue();
    }

    void Level_Ch16_InstancingAndCulling::OnUnload()
    {
        if (m_App) m_App->FlushCommandQueue();

        m_FrameResources.clear();
        m_AllRitems.clear();
        m_OpaqueRitems.clear();
        m_InstanceData.clear();
        m_Geometries.clear();
        m_Materials.clear();
        m_Textures.clear();
        m_Shaders.clear();
        m_PSOs.clear();
        m_SrvDescriptorHeap.Reset();
        m_RootSignature.Reset();

        Level::OnUnload();
    }

    void Level_Ch16_InstancingAndCulling::OnResize(uint32 width, uint32 height)
    {
        m_Camera.SetLens(0.25f * MathHelper::Pi, m_App->GetAspectRatio(), 1.0f, 1000.0f);
        
        // Update frustum
        BoundingFrustum::CreateFromMatrix(m_CamFrustum, m_Camera.GetProj());
    }

    void Level_Ch16_InstancingAndCulling::Update(const GameTimer& timer)
    {
        m_CurrFrameResourceIndex = (m_CurrFrameResourceIndex + 1) % NumFrameResources;
        m_CurrFrameResource = m_FrameResources[m_CurrFrameResourceIndex].get();

        if (m_CurrFrameResource->Fence != 0 && m_App->GetFence()->GetCompletedValue() < m_CurrFrameResource->Fence)
        {
            HANDLE eventHandle = CreateEventEx(nullptr, nullptr, false, EVENT_ALL_ACCESS);
            ThrowIfFailed(m_App->GetFence()->SetEventOnCompletion(m_CurrFrameResource->Fence, eventHandle));
            WaitForSingleObject(eventHandle, INFINITE);
            CloseHandle(eventHandle);
        }

        UpdateInstanceData(timer);
        UpdateMaterialBuffer(timer);
        UpdateMainPassCB(timer);
    }

    void Level_Ch16_InstancingAndCulling::Render(const GameTimer& timer)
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

        cmdList->ClearRenderTargetView(m_App->CurrentBackBufferView(), Colors::LightSteelBlue, 0, nullptr);
        cmdList->ClearDepthStencilView(m_App->DepthStencilView(),
            D3D12_CLEAR_FLAG_DEPTH | D3D12_CLEAR_FLAG_STENCIL, 1.0f, 0, 0, nullptr);

        auto currentBackBufferView = m_App->CurrentBackBufferView();
        auto depthStencilView = m_App->DepthStencilView();
        cmdList->OMSetRenderTargets(1, &currentBackBufferView, true, &depthStencilView);

        ID3D12DescriptorHeap* descriptorHeaps[] = { m_SrvDescriptorHeap.Get() };
        cmdList->SetDescriptorHeaps(_countof(descriptorHeaps), descriptorHeaps);

        cmdList->SetGraphicsRootSignature(m_RootSignature.Get());

        auto passCB = m_CurrFrameResource->PassCB->Resource();
        cmdList->SetGraphicsRootConstantBufferView(1, passCB->GetGPUVirtualAddress());

        auto matBuffer = m_CurrFrameResource->MaterialCB->Resource();
        cmdList->SetGraphicsRootShaderResourceView(2, matBuffer->GetGPUVirtualAddress());

        cmdList->SetGraphicsRootDescriptorTable(3, m_SrvDescriptorHeap->GetGPUDescriptorHandleForHeapStart());

        // Draw instanced
        for (auto ri : m_OpaqueRitems)
        {
            auto vbv = ri->Geo->VertexBufferView();
            auto ibv = ri->Geo->IndexBufferView();
            cmdList->IASetVertexBuffers(0, 1, &vbv);
            cmdList->IASetIndexBuffer(&ibv);
            cmdList->IASetPrimitiveTopology(ri->PrimitiveType);

        auto instanceBuffer = m_CurrFrameResource->InstanceBuffer->Resource();
        cmdList->SetGraphicsRootShaderResourceView(0, instanceBuffer->GetGPUVirtualAddress());

            cmdList->DrawIndexedInstanced(ri->IndexCount, m_VisibleInstanceCount, 
                ri->StartIndexLocation, ri->BaseVertexLocation, 0);
        }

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

    void Level_Ch16_InstancingAndCulling::OnGUI()
    {
#ifdef HAS_IMGUI
        ImGui::Begin("Chapter 16: Instancing & Culling");
        ImGui::Checkbox("Frustum Culling", &m_FrustumCullingEnabled);
        ImGui::Separator();
        ImGui::Text("Total Instances: %d", (int)m_InstanceData.size());
        ImGui::Text("Visible Instances: %d", m_VisibleInstanceCount);
        ImGui::Text("Culled: %d", (int)m_InstanceData.size() - m_VisibleInstanceCount);
        ImGui::Separator();
        ImGui::Text("Controls:");
        ImGui::BulletText("WASD: Move camera");
        ImGui::BulletText("Mouse: Look around");
        ImGui::End();
#endif
    }

    void Level_Ch16_InstancingAndCulling::OnMouseDown(WPARAM btnState, int x, int y)
    {
        m_LastMousePos.x = x;
        m_LastMousePos.y = y;
    }

    void Level_Ch16_InstancingAndCulling::OnMouseUp(WPARAM btnState, int x, int y) {}

    void Level_Ch16_InstancingAndCulling::OnMouseMove(WPARAM btnState, int x, int y)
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

    void Level_Ch16_InstancingAndCulling::OnKeyDown(WPARAM key)
    {
        const float dt = 0.25f;
        if (key == 'W') m_Camera.Walk(10.0f * dt);
        if (key == 'S') m_Camera.Walk(-10.0f * dt);
        if (key == 'A') m_Camera.Strafe(-10.0f * dt);
        if (key == 'D') m_Camera.Strafe(10.0f * dt);
        if (key == '1') m_FrustumCullingEnabled = !m_FrustumCullingEnabled;
        m_Camera.UpdateViewMatrix();
    }

    void Level_Ch16_InstancingAndCulling::UpdateInstanceData(const GameTimer& timer)
    {
        XMMATRIX view = m_Camera.GetView();
        auto detView = XMMatrixDeterminant(view);
        XMMATRIX invView = XMMatrixInverse(&detView, view);

        auto currInstanceCB = m_CurrFrameResource->InstanceBuffer.get();

        m_VisibleInstanceCount = 0;

        for (size_t i = 0; i < m_InstanceData.size(); ++i)
        {
            XMMATRIX world = XMLoadFloat4x4(&m_InstanceData[i].World);
            XMMATRIX texTransform = XMLoadFloat4x4(&m_InstanceData[i].TexTransform);

            auto detWorld = XMMatrixDeterminant(world);
            XMMATRIX invWorld = XMMatrixInverse(&detWorld, world);

            // View space to local space
            XMMATRIX viewToLocal = XMMatrixMultiply(invView, invWorld);

            // Transform frustum to local space of the object
            BoundingFrustum localSpaceFrustum;
            m_CamFrustum.Transform(localSpaceFrustum, viewToLocal);

            // Perform the box/frustum intersection test in local space
            if (!m_FrustumCullingEnabled || localSpaceFrustum.Contains(m_SkullBounds) != DirectX::DISJOINT)
            {
                InstanceData data;
                XMStoreFloat4x4(&data.World, XMMatrixTranspose(world));
                XMStoreFloat4x4(&data.TexTransform, XMMatrixTranspose(texTransform));
                data.MaterialIndex = m_InstanceData[i].MaterialIndex;

                currInstanceCB->CopyData(m_VisibleInstanceCount++, data);
            }
        }
    }

    void Level_Ch16_InstancingAndCulling::UpdateMaterialBuffer(const GameTimer& timer)
    {
        auto currMaterialBuffer = m_CurrFrameResource->MaterialCB.get();
        for (auto& e : m_Materials)
        {
            Material* mat = e.second.get();
            if (mat->NumFramesDirty > 0)
            {
                XMMATRIX matTransform = XMLoadFloat4x4(&mat->MatTransform);

                MaterialConstants matData;
                matData.DiffuseAlbedo = mat->DiffuseAlbedo;
                matData.FresnelR0 = mat->FresnelR0;
                matData.Roughness = mat->Roughness;
                XMStoreFloat4x4(&matData.MatTransform, XMMatrixTranspose(matTransform));
                matData.DiffuseMapIndex = mat->DiffuseSrvHeapIndex;

                currMaterialBuffer->CopyData(mat->MatCBIndex, matData);
                mat->NumFramesDirty--;
            }
        }
    }

    void Level_Ch16_InstancingAndCulling::UpdateMainPassCB(const GameTimer& timer)
    {
        XMMATRIX view = m_Camera.GetView();
        XMMATRIX proj = m_Camera.GetProj();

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
        m_MainPassCB.EyePosW = m_Camera.GetPosition3f();
        m_MainPassCB.RenderTargetSize = XMFLOAT2((float)m_App->GetClientWidth(), (float)m_App->GetClientHeight());
        m_MainPassCB.InvRenderTargetSize = XMFLOAT2(1.0f / m_App->GetClientWidth(), 1.0f / m_App->GetClientHeight());
        m_MainPassCB.NearZ = 1.0f;
        m_MainPassCB.FarZ = 1000.0f;
        m_MainPassCB.TotalTime = timer.TotalTime();
        m_MainPassCB.DeltaTime = timer.DeltaTime();
        m_MainPassCB.AmbientLight = { 0.25f, 0.25f, 0.35f, 1.0f };

        m_MainPassCB.Lights[0].Direction = { 0.57735f, -0.57735f, 0.57735f };
        m_MainPassCB.Lights[0].Strength = { 0.8f, 0.8f, 0.8f };
        m_MainPassCB.Lights[1].Direction = { -0.57735f, -0.57735f, 0.57735f };
        m_MainPassCB.Lights[1].Strength = { 0.4f, 0.4f, 0.4f };
        m_MainPassCB.Lights[2].Direction = { 0.0f, -0.707f, -0.707f };
        m_MainPassCB.Lights[2].Strength = { 0.2f, 0.2f, 0.2f };

        auto currPassCB = m_CurrFrameResource->PassCB.get();
        currPassCB->CopyData(0, m_MainPassCB);
    }

    void Level_Ch16_InstancingAndCulling::LoadTextures()
    {
        std::vector<std::pair<std::string, std::wstring>> texturesToLoad = {
            {"bricksTex", L"Assets/Textures/bricks.dds"},
            {"stoneTex", L"Assets/Textures/stone.dds"},
            {"tileTex", L"Assets/Textures/tile.dds"},
            {"defaultTex", L"Assets/Textures/white1x1.dds"}
        };

        for (auto& pair : texturesToLoad)
        {
            auto tex = MakeUnique<Texture>();
            tex->Name = pair.first;
            tex->Filename = pair.second;
            ThrowIfFailed(DirectX::CreateDDSTextureFromFile12(m_App->GetDevice(),
                m_App->GetCommandList(), tex->Filename.c_str(),
                tex->Resource, tex->UploadHeap));
            m_Textures[tex->Name] = std::move(tex);
        }
    }

    void Level_Ch16_InstancingAndCulling::BuildRootSignature()
    {
        CD3DX12_DESCRIPTOR_RANGE texTable;
        texTable.Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 4, 0, 0);

        CD3DX12_ROOT_PARAMETER slotRootParameter[4];
        slotRootParameter[0].InitAsShaderResourceView(0, 1);  // InstanceData
        slotRootParameter[1].InitAsConstantBufferView(0);      // PassCB
        slotRootParameter[2].InitAsShaderResourceView(1, 1);  // MaterialData
        slotRootParameter[3].InitAsDescriptorTable(1, &texTable, D3D12_SHADER_VISIBILITY_PIXEL);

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

    void Level_Ch16_InstancingAndCulling::BuildDescriptorHeaps()
    {
        D3D12_DESCRIPTOR_HEAP_DESC srvHeapDesc = {};
        srvHeapDesc.NumDescriptors = 4;
        srvHeapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
        srvHeapDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
        ThrowIfFailed(m_App->GetDevice()->CreateDescriptorHeap(&srvHeapDesc, IID_PPV_ARGS(&m_SrvDescriptorHeap)));

        UINT cbvSrvDescriptorSize = m_App->GetDevice()->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
        CD3DX12_CPU_DESCRIPTOR_HANDLE hDescriptor(m_SrvDescriptorHeap->GetCPUDescriptorHandleForHeapStart());

        D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc = {};
        srvDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        srvDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        srvDesc.Texture2D.MostDetailedMip = 0;
        srvDesc.Texture2D.MipLevels = -1;

        std::vector<std::string> texNames = {"bricksTex", "stoneTex", "tileTex", "defaultTex"};
        for (const auto& name : texNames)
        {
            auto tex = m_Textures[name]->Resource;
            srvDesc.Format = tex->GetDesc().Format;
            m_App->GetDevice()->CreateShaderResourceView(tex.Get(), &srvDesc, hDescriptor);
            hDescriptor.Offset(1, cbvSrvDescriptorSize);
        }
    }

    void Level_Ch16_InstancingAndCulling::BuildShadersAndInputLayout()
    {
        m_Shaders["standardVS"] = D3DUtil::CompileShader(L"Assets/Shaders/Ch16/Default.hlsl", nullptr, "VS", "vs_5_1");
        m_Shaders["opaquePS"] = D3DUtil::CompileShader(L"Assets/Shaders/Ch16/Default.hlsl", nullptr, "PS", "ps_5_1");

        m_InputLayout =
        {
            { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
            { "NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
            { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 24, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 }
        };
    }

    void Level_Ch16_InstancingAndCulling::BuildSkullGeometry()
    {
        std::ifstream fin("Assets/Models/skull.txt");
        if (!fin)
        {
            MessageBox(0, L"skull.txt not found.", 0, 0);
            return;
        }

        UINT vcount = 0;
        UINT tcount = 0;
        std::string ignore;

        fin >> ignore >> vcount;
        fin >> ignore >> tcount;
        fin >> ignore >> ignore >> ignore >> ignore;

        XMFLOAT3 vMinf3(+MathHelper::Infinity, +MathHelper::Infinity, +MathHelper::Infinity);
        XMFLOAT3 vMaxf3(-MathHelper::Infinity, -MathHelper::Infinity, -MathHelper::Infinity);

        XMVECTOR vMin = XMLoadFloat3(&vMinf3);
        XMVECTOR vMax = XMLoadFloat3(&vMaxf3);

        std::vector<TexVertex> vertices(vcount);
        for (UINT i = 0; i < vcount; ++i)
        {
            fin >> vertices[i].Pos.x >> vertices[i].Pos.y >> vertices[i].Pos.z;
            fin >> vertices[i].Normal.x >> vertices[i].Normal.y >> vertices[i].Normal.z;
            vertices[i].TexC = { 0.0f, 0.0f };

            XMVECTOR P = XMLoadFloat3(&vertices[i].Pos);

            vMin = XMVectorMin(vMin, P);
            vMax = XMVectorMax(vMax, P);
        }

        BoundingBox::CreateFromPoints(m_SkullBounds, vMin, vMax);

        fin >> ignore;
        fin >> ignore;
        fin >> ignore;

        std::vector<std::int32_t> indices(3 * tcount);
        for (UINT i = 0; i < tcount; ++i)
        {
            fin >> indices[i * 3 + 0] >> indices[i * 3 + 1] >> indices[i * 3 + 2];
        }

        fin.close();

        const UINT vbByteSize = (UINT)vertices.size() * sizeof(TexVertex);
        const UINT ibByteSize = (UINT)indices.size() * sizeof(std::int32_t);

        auto geo = MakeUnique<MeshGeometry>();
        geo->Name = "skullGeo";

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
        geo->IndexFormat = DXGI_FORMAT_R32_UINT;
        geo->IndexBufferByteSize = ibByteSize;

        SubmeshGeometry submesh;
        submesh.IndexCount = (UINT)indices.size();
        submesh.StartIndexLocation = 0;
        submesh.BaseVertexLocation = 0;

        geo->DrawArgs["skull"] = submesh;

        m_Geometries[geo->Name] = std::move(geo);
    }

    void Level_Ch16_InstancingAndCulling::BuildPSOs()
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
    }

    void Level_Ch16_InstancingAndCulling::BuildFrameResources()
    {
        for (int i = 0; i < NumFrameResources; ++i)
        {
            auto fr = MakeUnique<Ch16FrameResource>();
            
            ThrowIfFailed(m_App->GetDevice()->CreateCommandAllocator(
                D3D12_COMMAND_LIST_TYPE_DIRECT,
                IID_PPV_ARGS(fr->CmdListAlloc.GetAddressOf())));
            
            fr->PassCB = MakeUnique<UploadBuffer<PassConstants>>(m_App->GetDevice(), 1, true);
            fr->MaterialCB = MakeUnique<UploadBuffer<MaterialConstants>>(
                m_App->GetDevice(), static_cast<UINT>(m_Materials.size()), false);
            fr->ObjectCB = MakeUnique<UploadBuffer<ObjectConstants>>(
                m_App->GetDevice(), static_cast<UINT>(m_AllRitems.size()), true);
            
            // Create instance buffer
            fr->InstanceBuffer = MakeUnique<UploadBuffer<InstanceData>>(m_App->GetDevice(), 
                static_cast<UINT>(m_InstanceData.size()), false);
            
            m_FrameResources.push_back(std::move(fr));
        }
    }

    void Level_Ch16_InstancingAndCulling::BuildMaterials()
    {
        auto bricks0 = MakeUnique<Material>();
        bricks0->Name = "bricks0";
        bricks0->MatCBIndex = 0;
        bricks0->DiffuseSrvHeapIndex = 0;
        bricks0->DiffuseAlbedo = XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f);
        bricks0->FresnelR0 = XMFLOAT3(0.02f, 0.02f, 0.02f);
        bricks0->Roughness = 0.1f;

        auto stone0 = MakeUnique<Material>();
        stone0->Name = "stone0";
        stone0->MatCBIndex = 1;
        stone0->DiffuseSrvHeapIndex = 1;
        stone0->DiffuseAlbedo = XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f);
        stone0->FresnelR0 = XMFLOAT3(0.05f, 0.05f, 0.05f);
        stone0->Roughness = 0.3f;

        auto tile0 = MakeUnique<Material>();
        tile0->Name = "tile0";
        tile0->MatCBIndex = 2;
        tile0->DiffuseSrvHeapIndex = 2;
        tile0->DiffuseAlbedo = XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f);
        tile0->FresnelR0 = XMFLOAT3(0.02f, 0.02f, 0.02f);
        tile0->Roughness = 0.3f;

        auto skullMat = MakeUnique<Material>();
        skullMat->Name = "skullMat";
        skullMat->MatCBIndex = 3;
        skullMat->DiffuseSrvHeapIndex = 3;
        skullMat->DiffuseAlbedo = XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f);
        skullMat->FresnelR0 = XMFLOAT3(0.05f, 0.05f, 0.05f);
        skullMat->Roughness = 0.5f;

        m_Materials["bricks0"] = std::move(bricks0);
        m_Materials["stone0"] = std::move(stone0);
        m_Materials["tile0"] = std::move(tile0);
        m_Materials["skullMat"] = std::move(skullMat);
    }

    void Level_Ch16_InstancingAndCulling::BuildRenderItems()
    {
        // Create a 5x5x5 grid of skull instances
        const int n = 5;
        m_InstanceData.resize(n * n * n);

        float width = 200.0f;
        float height = 200.0f;
        float depth = 200.0f;

        float x = -0.5f * width;
        float y = -0.5f * height;
        float z = -0.5f * depth;
        float dx = width / (n - 1);
        float dy = height / (n - 1);
        float dz = depth / (n - 1);

        for (int k = 0; k < n; ++k)
        {
            for (int i = 0; i < n; ++i)
            {
                for (int j = 0; j < n; ++j)
                {
                    int index = k * n * n + i * n + j;
                    
                    float scale = MathHelper::RandF(1.0f, 2.0f);
                    XMMATRIX world = XMMatrixScaling(scale, scale, scale) * 
                                     XMMatrixTranslation(x + j * dx, y + i * dy, z + k * dz);
                    
                    XMStoreFloat4x4(&m_InstanceData[index].World, world);
                    XMStoreFloat4x4(&m_InstanceData[index].TexTransform, XMMatrixScaling(2.0f, 2.0f, 1.0f));
                    m_InstanceData[index].MaterialIndex = index % 4;
                }
            }
        }

        auto skullRitem = MakeUnique<RenderItem>();
        skullRitem->World = MathHelper::Identity4x4();
        skullRitem->TexTransform = MathHelper::Identity4x4();
        skullRitem->ObjCBIndex = 0;
        skullRitem->Mat = m_Materials["skullMat"].get();
        skullRitem->Geo = m_Geometries["skullGeo"].get();
        skullRitem->PrimitiveType = D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
        skullRitem->IndexCount = skullRitem->Geo->DrawArgs["skull"].IndexCount;
        skullRitem->StartIndexLocation = skullRitem->Geo->DrawArgs["skull"].StartIndexLocation;
        skullRitem->BaseVertexLocation = skullRitem->Geo->DrawArgs["skull"].BaseVertexLocation;
        skullRitem->InstanceCount = (UINT)m_InstanceData.size();

        m_OpaqueRitems.push_back(skullRitem.get());
        m_AllRitems.push_back(std::move(skullRitem));
    }

    std::array<const CD3DX12_STATIC_SAMPLER_DESC, 6> Level_Ch16_InstancingAndCulling::GetStaticSamplers()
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
