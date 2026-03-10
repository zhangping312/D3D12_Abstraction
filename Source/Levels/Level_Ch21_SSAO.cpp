//***************************************************************************************
// Level_Ch21_SSAO.cpp
// 
// Chapter 21: Ambient Occlusion - Screen Space Ambient Occlusion
// Based on SsaoApp.cpp by Frank Luna (C) 2015 All Rights Reserved.
// 
// Note: This is a simplified version showing the scene. Full SSAO requires
// multiple render passes (normals/depth, SSAO compute, blur, composite).
//***************************************************************************************

#include "Levels/Level_Ch21_SSAO.hpp"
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
    void Level_Ch21_SSAO::OnLoad(Application* app)
    {
        Level::OnLoad(app);

        ThrowIfFailed(app->GetCommandList()->Reset(app->GetCommandAllocator(), nullptr));

        m_Camera.SetPosition(0.0f, 2.0f, -15.0f);

        LoadTextures();
        BuildRootSignature();
        BuildDescriptorHeaps();
        BuildShadersAndInputLayout();
        BuildShapeGeometry();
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

    void Level_Ch21_SSAO::OnUnload()
    {
        if (m_App) m_App->FlushCommandQueue();

        m_FrameResources.clear();
        m_AllRitems.clear();
        m_OpaqueRitems.clear();
        m_SkyRitem = nullptr;
        m_Geometries.clear();
        m_Materials.clear();
        m_Textures.clear();
        m_Shaders.clear();
        m_PSOs.clear();
        m_SrvDescriptorHeap.Reset();
        m_RootSignature.Reset();

        Level::OnUnload();
    }

    void Level_Ch21_SSAO::OnResize(uint32 width, uint32 height)
    {
        m_Camera.SetLens(0.25f * MathHelper::Pi, m_App->GetAspectRatio(), 1.0f, 1000.0f);
    }

    void Level_Ch21_SSAO::Update(const GameTimer& timer)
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

        UpdateObjectCBs(timer);
        UpdateMaterialBuffer(timer);
        UpdateMainPassCB(timer);
    }

    void Level_Ch21_SSAO::Render(const GameTimer& timer)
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

        CD3DX12_GPU_DESCRIPTOR_HANDLE texTableHandle(m_SrvDescriptorHeap->GetGPUDescriptorHandleForHeapStart());
        cmdList->SetGraphicsRootDescriptorTable(3, texTableHandle);

        DrawRenderItems(cmdList, m_OpaqueRitems);

        // Draw sky
        cmdList->SetPipelineState(m_PSOs["sky"].Get());
        if (m_SkyRitem)
        {
            auto ri = m_SkyRitem;
            auto vbv = ri->Geo->VertexBufferView();
            auto ibv = ri->Geo->IndexBufferView();
            cmdList->IASetVertexBuffers(0, 1, &vbv);
            cmdList->IASetIndexBuffer(&ibv);
            cmdList->IASetPrimitiveTopology(ri->PrimitiveType);

            UINT objCBByteSize = D3DUtil::CalcConstantBufferByteSize(sizeof(ObjectConstants));
            auto objectCB = m_CurrFrameResource->ObjectCB->Resource();
            D3D12_GPU_VIRTUAL_ADDRESS objCBAddress = objectCB->GetGPUVirtualAddress() + ri->ObjCBIndex * objCBByteSize;
            cmdList->SetGraphicsRootConstantBufferView(0, objCBAddress);

            cmdList->DrawIndexedInstanced(ri->IndexCount, 1, ri->StartIndexLocation, ri->BaseVertexLocation, 0);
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

    void Level_Ch21_SSAO::OnGUI()
    {
#ifdef HAS_IMGUI
        ImGui::Begin("Chapter 21: SSAO");
        ImGui::Text("Screen Space Ambient Occlusion");
        ImGui::Separator();
        ImGui::Checkbox("Enable SSAO", &m_EnableSSAO);
        ImGui::SliderFloat("Occlusion Radius", &m_OcclusionRadius, 0.1f, 2.0f);
        ImGui::SliderFloat("Fade Start", &m_OcclusionFadeStart, 0.0f, 1.0f);
        ImGui::SliderFloat("Fade End", &m_OcclusionFadeEnd, 0.5f, 5.0f);
        ImGui::SliderFloat("Surface Epsilon", &m_SurfaceEpsilon, 0.001f, 0.1f);
        ImGui::Separator();
        ImGui::Text("Note: Full SSAO requires multi-pass rendering");
        ImGui::Text("Controls: WASD to move, Mouse to look");
        XMFLOAT3 pos = m_Camera.GetPosition3f();
        ImGui::Text("Camera: (%.1f, %.1f, %.1f)", pos.x, pos.y, pos.z);
        ImGui::End();
#endif
    }

    void Level_Ch21_SSAO::OnMouseDown(WPARAM btnState, int x, int y)
    {
        m_LastMousePos.x = x;
        m_LastMousePos.y = y;
    }

    void Level_Ch21_SSAO::OnMouseUp(WPARAM btnState, int x, int y) {}

    void Level_Ch21_SSAO::OnMouseMove(WPARAM btnState, int x, int y)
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

    void Level_Ch21_SSAO::OnKeyDown(WPARAM key)
    {
        const float dt = 0.25f;
        if (key == 'W') m_Camera.Walk(10.0f * dt);
        if (key == 'S') m_Camera.Walk(-10.0f * dt);
        if (key == 'A') m_Camera.Strafe(-10.0f * dt);
        if (key == 'D') m_Camera.Strafe(10.0f * dt);
        m_Camera.UpdateViewMatrix();
    }

    void Level_Ch21_SSAO::UpdateObjectCBs(const GameTimer& timer)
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
                objConstants.MaterialIndex = e->Mat->MatCBIndex;

                currObjectCB->CopyData(e->ObjCBIndex, objConstants);
                e->NumFramesDirty--;
            }
        }
    }

    void Level_Ch21_SSAO::UpdateMaterialBuffer(const GameTimer& timer)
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
                matData.NormalMapIndex = mat->NormalSrvHeapIndex;

                currMaterialBuffer->CopyData(mat->MatCBIndex, matData);
                mat->NumFramesDirty--;
            }
        }
    }

    void Level_Ch21_SSAO::UpdateMainPassCB(const GameTimer& timer)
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
        m_MainPassCB.Lights[0].Strength = { 0.8f, 0.8f, 0.7f };
        m_MainPassCB.Lights[1].Direction = { -0.57735f, -0.57735f, 0.57735f };
        m_MainPassCB.Lights[1].Strength = { 0.4f, 0.4f, 0.4f };
        m_MainPassCB.Lights[2].Direction = { 0.0f, -0.707f, -0.707f };
        m_MainPassCB.Lights[2].Strength = { 0.2f, 0.2f, 0.2f };

        auto currPassCB = m_CurrFrameResource->PassCB.get();
        currPassCB->CopyData(0, m_MainPassCB);
    }

    void Level_Ch21_SSAO::LoadTextures()
    {
        std::vector<std::pair<std::string, std::wstring>> texturesToLoad = {
            {"bricksDiffuse", L"Assets/Textures/bricks2.dds"},
            {"bricksNormal", L"Assets/Textures/bricks2_nmap.dds"},
            {"tileDiffuse", L"Assets/Textures/tile.dds"},
            {"tileNormal", L"Assets/Textures/tile_nmap.dds"},
            {"defaultDiffuse", L"Assets/Textures/white1x1.dds"},
            {"defaultNormal", L"Assets/Textures/default_nmap.dds"},
            {"skyCubeMap", L"Assets/Textures/desertcube1024.dds"}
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

    void Level_Ch21_SSAO::BuildRootSignature()
    {
        CD3DX12_DESCRIPTOR_RANGE texTable;
        texTable.Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 7, 0, 0);

        CD3DX12_ROOT_PARAMETER slotRootParameter[4];
        slotRootParameter[0].InitAsConstantBufferView(0);
        slotRootParameter[1].InitAsConstantBufferView(1);
        slotRootParameter[2].InitAsShaderResourceView(0, 1);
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

    void Level_Ch21_SSAO::BuildDescriptorHeaps()
    {
        D3D12_DESCRIPTOR_HEAP_DESC srvHeapDesc = {};
        srvHeapDesc.NumDescriptors = 7;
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

        std::vector<std::string> tex2DNames = {"bricksDiffuse", "bricksNormal", "tileDiffuse", "tileNormal", "defaultDiffuse", "defaultNormal"};
        for (const auto& name : tex2DNames)
        {
            auto tex = m_Textures[name]->Resource;
            srvDesc.Format = tex->GetDesc().Format;
            m_App->GetDevice()->CreateShaderResourceView(tex.Get(), &srvDesc, hDescriptor);
            hDescriptor.Offset(1, cbvSrvDescriptorSize);
        }

        m_SkyTexHeapIndex = 6;

        auto skyTex = m_Textures["skyCubeMap"]->Resource;
        srvDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURECUBE;
        srvDesc.TextureCube.MostDetailedMip = 0;
        srvDesc.TextureCube.MipLevels = skyTex->GetDesc().MipLevels;
        srvDesc.TextureCube.ResourceMinLODClamp = 0.0f;
        srvDesc.Format = skyTex->GetDesc().Format;
        m_App->GetDevice()->CreateShaderResourceView(skyTex.Get(), &srvDesc, hDescriptor);
    }

    void Level_Ch21_SSAO::BuildShadersAndInputLayout()
    {
        m_Shaders["standardVS"] = D3DUtil::CompileShader(L"Assets/Shaders/Ch21/Default.hlsl", nullptr, "VS", "vs_5_1");
        m_Shaders["opaquePS"] = D3DUtil::CompileShader(L"Assets/Shaders/Ch21/Default.hlsl", nullptr, "PS", "ps_5_1");
        m_Shaders["skyVS"] = D3DUtil::CompileShader(L"Assets/Shaders/Ch21/Sky.hlsl", nullptr, "VS", "vs_5_1");
        m_Shaders["skyPS"] = D3DUtil::CompileShader(L"Assets/Shaders/Ch21/Sky.hlsl", nullptr, "PS", "ps_5_1");

        m_InputLayout =
        {
            { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
            { "NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
            { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 24, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
            { "TANGENT", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 32, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 }
        };
    }

    void Level_Ch21_SSAO::BuildShapeGeometry()
    {
        GeometryGenerator geoGen;
        GeometryGenerator::MeshData box = geoGen.CreateBox(1.0f, 1.0f, 1.0f, 3);
        GeometryGenerator::MeshData grid = geoGen.CreateGrid(20.0f, 30.0f, 60, 40);
        GeometryGenerator::MeshData sphere = geoGen.CreateSphere(0.5f, 20, 20);
        GeometryGenerator::MeshData cylinder = geoGen.CreateCylinder(0.5f, 0.3f, 3.0f, 20, 20);
        GeometryGenerator::MeshData skySphere = geoGen.CreateSphere(5000.0f, 20, 20);

        // Vertex with tangent
        struct NormalMapVertex
        {
            XMFLOAT3 Pos;
            XMFLOAT3 Normal;
            XMFLOAT2 TexC;
            XMFLOAT3 TangentU;
        };

        UINT boxVertexOffset = 0;
        UINT gridVertexOffset = (UINT)box.Vertices.size();
        UINT sphereVertexOffset = gridVertexOffset + (UINT)grid.Vertices.size();
        UINT cylinderVertexOffset = sphereVertexOffset + (UINT)sphere.Vertices.size();
        UINT skyVertexOffset = cylinderVertexOffset + (UINT)cylinder.Vertices.size();

        UINT boxIndexOffset = 0;
        UINT gridIndexOffset = (UINT)box.Indices32.size();
        UINT sphereIndexOffset = gridIndexOffset + (UINT)grid.Indices32.size();
        UINT cylinderIndexOffset = sphereIndexOffset + (UINT)sphere.Indices32.size();
        UINT skyIndexOffset = cylinderIndexOffset + (UINT)cylinder.Indices32.size();

        SubmeshGeometry boxSubmesh;
        boxSubmesh.IndexCount = (UINT)box.Indices32.size();
        boxSubmesh.StartIndexLocation = boxIndexOffset;
        boxSubmesh.BaseVertexLocation = boxVertexOffset;

        SubmeshGeometry gridSubmesh;
        gridSubmesh.IndexCount = (UINT)grid.Indices32.size();
        gridSubmesh.StartIndexLocation = gridIndexOffset;
        gridSubmesh.BaseVertexLocation = gridVertexOffset;

        SubmeshGeometry sphereSubmesh;
        sphereSubmesh.IndexCount = (UINT)sphere.Indices32.size();
        sphereSubmesh.StartIndexLocation = sphereIndexOffset;
        sphereSubmesh.BaseVertexLocation = sphereVertexOffset;

        SubmeshGeometry cylinderSubmesh;
        cylinderSubmesh.IndexCount = (UINT)cylinder.Indices32.size();
        cylinderSubmesh.StartIndexLocation = cylinderIndexOffset;
        cylinderSubmesh.BaseVertexLocation = cylinderVertexOffset;

        SubmeshGeometry skySubmesh;
        skySubmesh.IndexCount = (UINT)skySphere.Indices32.size();
        skySubmesh.StartIndexLocation = skyIndexOffset;
        skySubmesh.BaseVertexLocation = skyVertexOffset;

        auto totalVertexCount = box.Vertices.size() + grid.Vertices.size() + sphere.Vertices.size() + cylinder.Vertices.size() + skySphere.Vertices.size();

        std::vector<NormalMapVertex> vertices(totalVertexCount);

        UINT k = 0;
        for (size_t i = 0; i < box.Vertices.size(); ++i, ++k)
        {
            vertices[k].Pos = box.Vertices[i].Position;
            vertices[k].Normal = box.Vertices[i].Normal;
            vertices[k].TexC = box.Vertices[i].TexC;
            vertices[k].TangentU = box.Vertices[i].TangentU;
        }

        for (size_t i = 0; i < grid.Vertices.size(); ++i, ++k)
        {
            vertices[k].Pos = grid.Vertices[i].Position;
            vertices[k].Normal = grid.Vertices[i].Normal;
            vertices[k].TexC = grid.Vertices[i].TexC;
            vertices[k].TangentU = grid.Vertices[i].TangentU;
        }

        for (size_t i = 0; i < sphere.Vertices.size(); ++i, ++k)
        {
            vertices[k].Pos = sphere.Vertices[i].Position;
            vertices[k].Normal = sphere.Vertices[i].Normal;
            vertices[k].TexC = sphere.Vertices[i].TexC;
            vertices[k].TangentU = sphere.Vertices[i].TangentU;
        }

        for (size_t i = 0; i < cylinder.Vertices.size(); ++i, ++k)
        {
            vertices[k].Pos = cylinder.Vertices[i].Position;
            vertices[k].Normal = cylinder.Vertices[i].Normal;
            vertices[k].TexC = cylinder.Vertices[i].TexC;
            vertices[k].TangentU = cylinder.Vertices[i].TangentU;
        }

        for (size_t i = 0; i < skySphere.Vertices.size(); ++i, ++k)
        {
            vertices[k].Pos = skySphere.Vertices[i].Position;
            vertices[k].Normal = skySphere.Vertices[i].Normal;
            vertices[k].TexC = skySphere.Vertices[i].TexC;
            vertices[k].TangentU = skySphere.Vertices[i].TangentU;
        }

        std::vector<std::uint16_t> indices;
        indices.insert(indices.end(), std::begin(box.GetIndices16()), std::end(box.GetIndices16()));
        indices.insert(indices.end(), std::begin(grid.GetIndices16()), std::end(grid.GetIndices16()));
        indices.insert(indices.end(), std::begin(sphere.GetIndices16()), std::end(sphere.GetIndices16()));
        indices.insert(indices.end(), std::begin(cylinder.GetIndices16()), std::end(cylinder.GetIndices16()));
        indices.insert(indices.end(), std::begin(skySphere.GetIndices16()), std::end(skySphere.GetIndices16()));

        const UINT vbByteSize = (UINT)vertices.size() * sizeof(NormalMapVertex);
        const UINT ibByteSize = (UINT)indices.size() * sizeof(std::uint16_t);

        auto geo = MakeUnique<MeshGeometry>();
        geo->Name = "shapeGeo";

        ThrowIfFailed(D3DCreateBlob(vbByteSize, &geo->VertexBufferCPU));
        CopyMemory(geo->VertexBufferCPU->GetBufferPointer(), vertices.data(), vbByteSize);

        ThrowIfFailed(D3DCreateBlob(ibByteSize, &geo->IndexBufferCPU));
        CopyMemory(geo->IndexBufferCPU->GetBufferPointer(), indices.data(), ibByteSize);

        geo->VertexBufferGPU = D3DUtil::CreateDefaultBuffer(m_App->GetDevice(),
            m_App->GetCommandList(), vertices.data(), vbByteSize, geo->VertexBufferUploader);

        geo->IndexBufferGPU = D3DUtil::CreateDefaultBuffer(m_App->GetDevice(),
            m_App->GetCommandList(), indices.data(), ibByteSize, geo->IndexBufferUploader);

        geo->VertexByteStride = sizeof(NormalMapVertex);
        geo->VertexBufferByteSize = vbByteSize;
        geo->IndexFormat = DXGI_FORMAT_R16_UINT;
        geo->IndexBufferByteSize = ibByteSize;

        geo->DrawArgs["box"] = boxSubmesh;
        geo->DrawArgs["grid"] = gridSubmesh;
        geo->DrawArgs["sphere"] = sphereSubmesh;
        geo->DrawArgs["cylinder"] = cylinderSubmesh;
        geo->DrawArgs["sky"] = skySubmesh;

        m_Geometries[geo->Name] = std::move(geo);
    }

    void Level_Ch21_SSAO::BuildSkullGeometry()
    {
        std::ifstream fin("Assets/Models/skull.txt");
        if (!fin)
        {
            return;
        }

        UINT vcount = 0;
        UINT tcount = 0;
        std::string ignore;

        fin >> ignore >> vcount;
        fin >> ignore >> tcount;
        fin >> ignore >> ignore >> ignore >> ignore;

        struct NormalMapVertex
        {
            XMFLOAT3 Pos;
            XMFLOAT3 Normal;
            XMFLOAT2 TexC;
            XMFLOAT3 TangentU;
        };

        std::vector<NormalMapVertex> vertices(vcount);
        for (UINT i = 0; i < vcount; ++i)
        {
            fin >> vertices[i].Pos.x >> vertices[i].Pos.y >> vertices[i].Pos.z;
            fin >> vertices[i].Normal.x >> vertices[i].Normal.y >> vertices[i].Normal.z;
            vertices[i].TexC = { 0.0f, 0.0f };
            vertices[i].TangentU = { 1.0f, 0.0f, 0.0f };
        }

        fin >> ignore;
        fin >> ignore;
        fin >> ignore;

        std::vector<std::int32_t> indices(3 * tcount);
        for (UINT i = 0; i < tcount; ++i)
        {
            fin >> indices[i * 3 + 0] >> indices[i * 3 + 1] >> indices[i * 3 + 2];
        }

        fin.close();

        const UINT vbByteSize = (UINT)vertices.size() * sizeof(NormalMapVertex);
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

        geo->VertexByteStride = sizeof(NormalMapVertex);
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

    void Level_Ch21_SSAO::BuildPSOs()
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

        // Sky PSO
        D3D12_GRAPHICS_PIPELINE_STATE_DESC skyPsoDesc = opaquePsoDesc;
        skyPsoDesc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
        skyPsoDesc.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;
        skyPsoDesc.VS = { m_Shaders["skyVS"]->GetBufferPointer(), m_Shaders["skyVS"]->GetBufferSize() };
        skyPsoDesc.PS = { m_Shaders["skyPS"]->GetBufferPointer(), m_Shaders["skyPS"]->GetBufferSize() };

        ThrowIfFailed(m_App->GetDevice()->CreateGraphicsPipelineState(&skyPsoDesc, IID_PPV_ARGS(&m_PSOs["sky"])));
    }

    void Level_Ch21_SSAO::BuildFrameResources()
    {
        for (int i = 0; i < NumFrameResources; ++i)
        {
            m_FrameResources.push_back(MakeUnique<FrameResource>(
                m_App->GetDevice(), 1,
                static_cast<uint32>(m_AllRitems.size()),
                static_cast<uint32>(m_Materials.size())));
        }
    }

    void Level_Ch21_SSAO::BuildMaterials()
    {
        auto bricks0 = MakeUnique<Material>();
        bricks0->Name = "bricks0";
        bricks0->MatCBIndex = 0;
        bricks0->DiffuseSrvHeapIndex = 0;
        bricks0->NormalSrvHeapIndex = 1;
        bricks0->DiffuseAlbedo = XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f);
        bricks0->FresnelR0 = XMFLOAT3(0.1f, 0.1f, 0.1f);
        bricks0->Roughness = 0.3f;

        auto tile0 = MakeUnique<Material>();
        tile0->Name = "tile0";
        tile0->MatCBIndex = 1;
        tile0->DiffuseSrvHeapIndex = 2;
        tile0->NormalSrvHeapIndex = 3;
        tile0->DiffuseAlbedo = XMFLOAT4(0.9f, 0.9f, 0.9f, 1.0f);
        tile0->FresnelR0 = XMFLOAT3(0.2f, 0.2f, 0.2f);
        tile0->Roughness = 0.1f;

        auto mirror0 = MakeUnique<Material>();
        mirror0->Name = "mirror0";
        mirror0->MatCBIndex = 2;
        mirror0->DiffuseSrvHeapIndex = 4;
        mirror0->NormalSrvHeapIndex = 5;
        mirror0->DiffuseAlbedo = XMFLOAT4(0.0f, 0.0f, 0.1f, 1.0f);
        mirror0->FresnelR0 = XMFLOAT3(0.98f, 0.97f, 0.95f);
        mirror0->Roughness = 0.1f;

        auto sky = MakeUnique<Material>();
        sky->Name = "sky";
        sky->MatCBIndex = 3;
        sky->DiffuseSrvHeapIndex = m_SkyTexHeapIndex;
        sky->NormalSrvHeapIndex = 5;
        sky->DiffuseAlbedo = XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f);
        sky->FresnelR0 = XMFLOAT3(0.1f, 0.1f, 0.1f);
        sky->Roughness = 1.0f;

        m_Materials["bricks0"] = std::move(bricks0);
        m_Materials["tile0"] = std::move(tile0);
        m_Materials["mirror0"] = std::move(mirror0);
        m_Materials["sky"] = std::move(sky);
    }

    void Level_Ch21_SSAO::BuildRenderItems()
    {
        UINT objCBIndex = 0;

        auto skyRitem = MakeUnique<RenderItem>();
        skyRitem->World = MathHelper::Identity4x4();
        skyRitem->TexTransform = MathHelper::Identity4x4();
        skyRitem->ObjCBIndex = objCBIndex++;
        skyRitem->Mat = m_Materials["sky"].get();
        skyRitem->Geo = m_Geometries["shapeGeo"].get();
        skyRitem->PrimitiveType = D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
        skyRitem->IndexCount = skyRitem->Geo->DrawArgs["sky"].IndexCount;
        skyRitem->StartIndexLocation = skyRitem->Geo->DrawArgs["sky"].StartIndexLocation;
        skyRitem->BaseVertexLocation = skyRitem->Geo->DrawArgs["sky"].BaseVertexLocation;
        m_SkyRitem = skyRitem.get();
        m_AllRitems.push_back(std::move(skyRitem));

        auto boxRitem = MakeUnique<RenderItem>();
        XMStoreFloat4x4(&boxRitem->World, XMMatrixScaling(2.0f, 1.0f, 2.0f) * XMMatrixTranslation(0.0f, 0.5f, 0.0f));
        boxRitem->TexTransform = MathHelper::Identity4x4();
        boxRitem->ObjCBIndex = objCBIndex++;
        boxRitem->Mat = m_Materials["mirror0"].get();
        boxRitem->Geo = m_Geometries["shapeGeo"].get();
        boxRitem->PrimitiveType = D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
        boxRitem->IndexCount = boxRitem->Geo->DrawArgs["box"].IndexCount;
        boxRitem->StartIndexLocation = boxRitem->Geo->DrawArgs["box"].StartIndexLocation;
        boxRitem->BaseVertexLocation = boxRitem->Geo->DrawArgs["box"].BaseVertexLocation;
        m_OpaqueRitems.push_back(boxRitem.get());
        m_AllRitems.push_back(std::move(boxRitem));

        auto gridRitem = MakeUnique<RenderItem>();
        gridRitem->World = MathHelper::Identity4x4();
        XMStoreFloat4x4(&gridRitem->TexTransform, XMMatrixScaling(8.0f, 8.0f, 1.0f));
        gridRitem->ObjCBIndex = objCBIndex++;
        gridRitem->Mat = m_Materials["tile0"].get();
        gridRitem->Geo = m_Geometries["shapeGeo"].get();
        gridRitem->PrimitiveType = D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
        gridRitem->IndexCount = gridRitem->Geo->DrawArgs["grid"].IndexCount;
        gridRitem->StartIndexLocation = gridRitem->Geo->DrawArgs["grid"].StartIndexLocation;
        gridRitem->BaseVertexLocation = gridRitem->Geo->DrawArgs["grid"].BaseVertexLocation;
        m_OpaqueRitems.push_back(gridRitem.get());
        m_AllRitems.push_back(std::move(gridRitem));

        for (int i = 0; i < 5; ++i)
        {
            auto leftCylRitem = MakeUnique<RenderItem>();
            auto rightCylRitem = MakeUnique<RenderItem>();
            auto leftSphereRitem = MakeUnique<RenderItem>();
            auto rightSphereRitem = MakeUnique<RenderItem>();

            XMMATRIX leftCylWorld = XMMatrixTranslation(-5.0f, 1.5f, -10.0f + i * 5.0f);
            XMMATRIX rightCylWorld = XMMatrixTranslation(+5.0f, 1.5f, -10.0f + i * 5.0f);
            XMMATRIX leftSphereWorld = XMMatrixTranslation(-5.0f, 3.5f, -10.0f + i * 5.0f);
            XMMATRIX rightSphereWorld = XMMatrixTranslation(+5.0f, 3.5f, -10.0f + i * 5.0f);

            XMStoreFloat4x4(&leftCylRitem->World, leftCylWorld);
            leftCylRitem->TexTransform = MathHelper::Identity4x4();
            leftCylRitem->ObjCBIndex = objCBIndex++;
            leftCylRitem->Mat = m_Materials["bricks0"].get();
            leftCylRitem->Geo = m_Geometries["shapeGeo"].get();
            leftCylRitem->PrimitiveType = D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
            leftCylRitem->IndexCount = leftCylRitem->Geo->DrawArgs["cylinder"].IndexCount;
            leftCylRitem->StartIndexLocation = leftCylRitem->Geo->DrawArgs["cylinder"].StartIndexLocation;
            leftCylRitem->BaseVertexLocation = leftCylRitem->Geo->DrawArgs["cylinder"].BaseVertexLocation;

            XMStoreFloat4x4(&rightCylRitem->World, rightCylWorld);
            rightCylRitem->TexTransform = MathHelper::Identity4x4();
            rightCylRitem->ObjCBIndex = objCBIndex++;
            rightCylRitem->Mat = m_Materials["bricks0"].get();
            rightCylRitem->Geo = m_Geometries["shapeGeo"].get();
            rightCylRitem->PrimitiveType = D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
            rightCylRitem->IndexCount = rightCylRitem->Geo->DrawArgs["cylinder"].IndexCount;
            rightCylRitem->StartIndexLocation = rightCylRitem->Geo->DrawArgs["cylinder"].StartIndexLocation;
            rightCylRitem->BaseVertexLocation = rightCylRitem->Geo->DrawArgs["cylinder"].BaseVertexLocation;

            XMStoreFloat4x4(&leftSphereRitem->World, leftSphereWorld);
            leftSphereRitem->TexTransform = MathHelper::Identity4x4();
            leftSphereRitem->ObjCBIndex = objCBIndex++;
            leftSphereRitem->Mat = m_Materials["mirror0"].get();
            leftSphereRitem->Geo = m_Geometries["shapeGeo"].get();
            leftSphereRitem->PrimitiveType = D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
            leftSphereRitem->IndexCount = leftSphereRitem->Geo->DrawArgs["sphere"].IndexCount;
            leftSphereRitem->StartIndexLocation = leftSphereRitem->Geo->DrawArgs["sphere"].StartIndexLocation;
            leftSphereRitem->BaseVertexLocation = leftSphereRitem->Geo->DrawArgs["sphere"].BaseVertexLocation;

            XMStoreFloat4x4(&rightSphereRitem->World, rightSphereWorld);
            rightSphereRitem->TexTransform = MathHelper::Identity4x4();
            rightSphereRitem->ObjCBIndex = objCBIndex++;
            rightSphereRitem->Mat = m_Materials["mirror0"].get();
            rightSphereRitem->Geo = m_Geometries["shapeGeo"].get();
            rightSphereRitem->PrimitiveType = D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
            rightSphereRitem->IndexCount = rightSphereRitem->Geo->DrawArgs["sphere"].IndexCount;
            rightSphereRitem->StartIndexLocation = rightSphereRitem->Geo->DrawArgs["sphere"].StartIndexLocation;
            rightSphereRitem->BaseVertexLocation = rightSphereRitem->Geo->DrawArgs["sphere"].BaseVertexLocation;

            m_OpaqueRitems.push_back(leftCylRitem.get());
            m_OpaqueRitems.push_back(rightCylRitem.get());
            m_OpaqueRitems.push_back(leftSphereRitem.get());
            m_OpaqueRitems.push_back(rightSphereRitem.get());

            m_AllRitems.push_back(std::move(leftCylRitem));
            m_AllRitems.push_back(std::move(rightCylRitem));
            m_AllRitems.push_back(std::move(leftSphereRitem));
            m_AllRitems.push_back(std::move(rightSphereRitem));
        }
    }

    void Level_Ch21_SSAO::DrawRenderItems(ID3D12GraphicsCommandList* cmdList, const std::vector<RenderItem*>& items)
    {
        UINT objCBByteSize = D3DUtil::CalcConstantBufferByteSize(sizeof(ObjectConstants));
        auto objectCB = m_CurrFrameResource->ObjectCB->Resource();

        for (size_t i = 0; i < items.size(); ++i)
        {
            auto ri = items[i];

            auto vbv = ri->Geo->VertexBufferView();
            auto ibv = ri->Geo->IndexBufferView();
            cmdList->IASetVertexBuffers(0, 1, &vbv);
            cmdList->IASetIndexBuffer(&ibv);
            cmdList->IASetPrimitiveTopology(ri->PrimitiveType);

            D3D12_GPU_VIRTUAL_ADDRESS objCBAddress = objectCB->GetGPUVirtualAddress() + ri->ObjCBIndex * objCBByteSize;
            cmdList->SetGraphicsRootConstantBufferView(0, objCBAddress);

            cmdList->DrawIndexedInstanced(ri->IndexCount, 1, ri->StartIndexLocation, ri->BaseVertexLocation, 0);
        }
    }

    std::array<const CD3DX12_STATIC_SAMPLER_DESC, 6> Level_Ch21_SSAO::GetStaticSamplers()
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
