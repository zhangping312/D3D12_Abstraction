//***************************************************************************************
// Level_Ch23_SkinnedMesh.cpp
// 
// Chapter 23: Character Animation - Skeletal Animation
// Based on SkinnedMeshApp.cpp by Frank Luna (C) 2015 All Rights Reserved.
// 
// Note: This is a simplified version showing basic scene rendering.
// Full skeletal animation requires:
// - M3D file loader for skinned meshes
// - Bone hierarchy and animation clip system
// - Skinning vertex shader with bone matrices
//***************************************************************************************

#include "Levels/Level_Ch23_SkinnedMesh.hpp"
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
    void Level_Ch23_SkinnedMesh::OnLoad(Application* app)
    {
        Level::OnLoad(app);

        ThrowIfFailed(app->GetCommandList()->Reset(app->GetCommandAllocator(), nullptr));

        m_Camera.SetPosition(0.0f, 2.0f, -15.0f);

        LoadTextures();
        BuildRootSignature();
        BuildDescriptorHeaps();
        BuildShadersAndInputLayout();
        BuildShapeGeometry();
        BuildMaterials();
        BuildRenderItems();
        BuildFrameResources();
        BuildPSOs();

        ThrowIfFailed(app->GetCommandList()->Close());
        ID3D12CommandList* cmdsLists[] = { app->GetCommandList() };
        app->GetCommandQueue()->ExecuteCommandLists(_countof(cmdsLists), cmdsLists);

        app->FlushCommandQueue();
    }

    void Level_Ch23_SkinnedMesh::OnUnload()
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

    void Level_Ch23_SkinnedMesh::OnResize(uint32 width, uint32 height)
    {
        m_Camera.SetLens(0.25f * MathHelper::Pi, m_App->GetAspectRatio(), 1.0f, 1000.0f);
    }

    void Level_Ch23_SkinnedMesh::Update(const GameTimer& timer)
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

        // Update animation time
        if (m_AnimationPlaying)
        {
            m_AnimationTime += timer.DeltaTime();
        }

        UpdateObjectCBs(timer);
        UpdateMaterialBuffer(timer);
        UpdateMainPassCB(timer);
    }

    void Level_Ch23_SkinnedMesh::Render(const GameTimer& timer)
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

        FLOAT clearColor[] = { 0.1f, 0.1f, 0.15f, 1.0f };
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

    void Level_Ch23_SkinnedMesh::OnGUI()
    {
#ifdef HAS_IMGUI
        ImGui::Begin("Chapter 23: Skinned Mesh");
        ImGui::Text("Skeletal Animation Demo");
        ImGui::Separator();
        
        ImGui::Checkbox("Play Animation", &m_AnimationPlaying);
        ImGui::Text("Animation Time: %.2f", m_AnimationTime);
        
        if (ImGui::Button("Reset Animation"))
            m_AnimationTime = 0.0f;
            
        ImGui::Separator();
        ImGui::TextWrapped("Note: Full implementation requires:");
        ImGui::BulletText("M3D skinned mesh loader");
        ImGui::BulletText("Bone hierarchy system");
        ImGui::BulletText("Animation clip interpolation");
        ImGui::BulletText("Skinning vertex shader");
        
        ImGui::Separator();
        ImGui::Text("Controls: WASD to move, Mouse to look");
        XMFLOAT3 pos = m_Camera.GetPosition3f();
        ImGui::Text("Camera: (%.1f, %.1f, %.1f)", pos.x, pos.y, pos.z);
        ImGui::End();
#endif
    }

    void Level_Ch23_SkinnedMesh::OnMouseDown(WPARAM btnState, int x, int y)
    {
        m_LastMousePos.x = x;
        m_LastMousePos.y = y;
    }

    void Level_Ch23_SkinnedMesh::OnMouseUp(WPARAM btnState, int x, int y) {}

    void Level_Ch23_SkinnedMesh::OnMouseMove(WPARAM btnState, int x, int y)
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

    void Level_Ch23_SkinnedMesh::OnKeyDown(WPARAM key)
    {
        const float dt = 0.25f;
        if (key == 'W') m_Camera.Walk(10.0f * dt);
        if (key == 'S') m_Camera.Walk(-10.0f * dt);
        if (key == 'A') m_Camera.Strafe(-10.0f * dt);
        if (key == 'D') m_Camera.Strafe(10.0f * dt);
        m_Camera.UpdateViewMatrix();
    }

    void Level_Ch23_SkinnedMesh::UpdateObjectCBs(const GameTimer& timer)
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

    void Level_Ch23_SkinnedMesh::UpdateMaterialBuffer(const GameTimer& timer)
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

    void Level_Ch23_SkinnedMesh::UpdateMainPassCB(const GameTimer& timer)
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

    void Level_Ch23_SkinnedMesh::LoadTextures()
    {
        std::vector<std::pair<std::string, std::wstring>> texturesToLoad = {
            {"bricksTex", L"Assets/Textures/bricks.dds"},
            {"stoneTex", L"Assets/Textures/stone.dds"},
            {"tileTex", L"Assets/Textures/tile.dds"},
            {"defaultTex", L"Assets/Textures/white1x1.dds"},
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

    void Level_Ch23_SkinnedMesh::BuildRootSignature()
    {
        CD3DX12_DESCRIPTOR_RANGE texTable;
        texTable.Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 5, 0, 0);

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

    void Level_Ch23_SkinnedMesh::BuildDescriptorHeaps()
    {
        D3D12_DESCRIPTOR_HEAP_DESC srvHeapDesc = {};
        srvHeapDesc.NumDescriptors = 5;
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

        std::vector<std::string> tex2DNames = {"bricksTex", "stoneTex", "tileTex", "defaultTex"};
        for (const auto& name : tex2DNames)
        {
            auto tex = m_Textures[name]->Resource;
            srvDesc.Format = tex->GetDesc().Format;
            m_App->GetDevice()->CreateShaderResourceView(tex.Get(), &srvDesc, hDescriptor);
            hDescriptor.Offset(1, cbvSrvDescriptorSize);
        }

        m_SkyTexHeapIndex = 4;

        auto skyTex = m_Textures["skyCubeMap"]->Resource;
        srvDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURECUBE;
        srvDesc.TextureCube.MostDetailedMip = 0;
        srvDesc.TextureCube.MipLevels = skyTex->GetDesc().MipLevels;
        srvDesc.TextureCube.ResourceMinLODClamp = 0.0f;
        srvDesc.Format = skyTex->GetDesc().Format;
        m_App->GetDevice()->CreateShaderResourceView(skyTex.Get(), &srvDesc, hDescriptor);
    }

    void Level_Ch23_SkinnedMesh::BuildShadersAndInputLayout()
    {
        m_Shaders["standardVS"] = D3DUtil::CompileShader(L"Assets/Shaders/Ch23/Default.hlsl", nullptr, "VS", "vs_5_1");
        m_Shaders["opaquePS"] = D3DUtil::CompileShader(L"Assets/Shaders/Ch23/Default.hlsl", nullptr, "PS", "ps_5_1");
        m_Shaders["skyVS"] = D3DUtil::CompileShader(L"Assets/Shaders/Ch23/Sky.hlsl", nullptr, "VS", "vs_5_1");
        m_Shaders["skyPS"] = D3DUtil::CompileShader(L"Assets/Shaders/Ch23/Sky.hlsl", nullptr, "PS", "ps_5_1");

        m_InputLayout =
        {
            { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
            { "NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
            { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 24, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
            { "TANGENT", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 32, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 }
        };
    }

    void Level_Ch23_SkinnedMesh::BuildShapeGeometry()
    {
        GeometryGenerator geoGen;
        GeometryGenerator::MeshData box = geoGen.CreateBox(1.0f, 1.0f, 1.0f, 3);
        GeometryGenerator::MeshData grid = geoGen.CreateGrid(20.0f, 30.0f, 60, 40);
        GeometryGenerator::MeshData sphere = geoGen.CreateSphere(0.5f, 20, 20);
        GeometryGenerator::MeshData cylinder = geoGen.CreateCylinder(0.5f, 0.3f, 3.0f, 20, 20);
        GeometryGenerator::MeshData skySphere = geoGen.CreateSphere(5000.0f, 20, 20);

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

        SubmeshGeometry boxSubmesh = { (UINT)box.Indices32.size(), boxIndexOffset, (INT)boxVertexOffset };
        SubmeshGeometry gridSubmesh = { (UINT)grid.Indices32.size(), gridIndexOffset, (INT)gridVertexOffset };
        SubmeshGeometry sphereSubmesh = { (UINT)sphere.Indices32.size(), sphereIndexOffset, (INT)sphereVertexOffset };
        SubmeshGeometry cylinderSubmesh = { (UINT)cylinder.Indices32.size(), cylinderIndexOffset, (INT)cylinderVertexOffset };
        SubmeshGeometry skySubmesh = { (UINT)skySphere.Indices32.size(), skyIndexOffset, (INT)skyVertexOffset };

        auto totalVertexCount = box.Vertices.size() + grid.Vertices.size() + sphere.Vertices.size() + cylinder.Vertices.size() + skySphere.Vertices.size();
        std::vector<TangentVertex> vertices(totalVertexCount);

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

        const UINT vbByteSize = (UINT)vertices.size() * sizeof(TangentVertex);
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

        geo->VertexByteStride = sizeof(TangentVertex);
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

    void Level_Ch23_SkinnedMesh::BuildPSOs()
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

        D3D12_GRAPHICS_PIPELINE_STATE_DESC skyPsoDesc = opaquePsoDesc;
        skyPsoDesc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
        skyPsoDesc.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;
        skyPsoDesc.VS = { m_Shaders["skyVS"]->GetBufferPointer(), m_Shaders["skyVS"]->GetBufferSize() };
        skyPsoDesc.PS = { m_Shaders["skyPS"]->GetBufferPointer(), m_Shaders["skyPS"]->GetBufferSize() };

        ThrowIfFailed(m_App->GetDevice()->CreateGraphicsPipelineState(&skyPsoDesc, IID_PPV_ARGS(&m_PSOs["sky"])));
    }

    void Level_Ch23_SkinnedMesh::BuildFrameResources()
    {
        for (int i = 0; i < NumFrameResources; ++i)
        {
            m_FrameResources.push_back(MakeUnique<FrameResource>(
                m_App->GetDevice(), 1,
                static_cast<uint32>(m_AllRitems.size()),
                static_cast<uint32>(m_Materials.size())));
        }
    }

    void Level_Ch23_SkinnedMesh::BuildMaterials()
    {
        auto bricks0 = MakeUnique<Material>();
        bricks0->Name = "bricks0";
        bricks0->MatCBIndex = 0;
        bricks0->DiffuseSrvHeapIndex = 0;
        bricks0->DiffuseAlbedo = XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f);
        bricks0->FresnelR0 = XMFLOAT3(0.1f, 0.1f, 0.1f);
        bricks0->Roughness = 0.3f;

        auto tile0 = MakeUnique<Material>();
        tile0->Name = "tile0";
        tile0->MatCBIndex = 1;
        tile0->DiffuseSrvHeapIndex = 2;
        tile0->DiffuseAlbedo = XMFLOAT4(0.9f, 0.9f, 0.9f, 1.0f);
        tile0->FresnelR0 = XMFLOAT3(0.2f, 0.2f, 0.2f);
        tile0->Roughness = 0.1f;

        auto character = MakeUnique<Material>();
        character->Name = "character";
        character->MatCBIndex = 2;
        character->DiffuseSrvHeapIndex = 3;
        character->DiffuseAlbedo = XMFLOAT4(0.8f, 0.6f, 0.4f, 1.0f);
        character->FresnelR0 = XMFLOAT3(0.05f, 0.05f, 0.05f);
        character->Roughness = 0.5f;

        auto sky = MakeUnique<Material>();
        sky->Name = "sky";
        sky->MatCBIndex = 3;
        sky->DiffuseSrvHeapIndex = m_SkyTexHeapIndex;
        sky->DiffuseAlbedo = XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f);
        sky->FresnelR0 = XMFLOAT3(0.1f, 0.1f, 0.1f);
        sky->Roughness = 1.0f;

        m_Materials["bricks0"] = std::move(bricks0);
        m_Materials["tile0"] = std::move(tile0);
        m_Materials["character"] = std::move(character);
        m_Materials["sky"] = std::move(sky);
    }

    void Level_Ch23_SkinnedMesh::BuildRenderItems()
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

        // Character placeholder (sphere representing character)
        auto characterRitem = MakeUnique<RenderItem>();
        XMStoreFloat4x4(&characterRitem->World, XMMatrixScaling(2.0f, 2.0f, 2.0f) * XMMatrixTranslation(0.0f, 1.0f, 0.0f));
        characterRitem->TexTransform = MathHelper::Identity4x4();
        characterRitem->ObjCBIndex = objCBIndex++;
        characterRitem->Mat = m_Materials["character"].get();
        characterRitem->Geo = m_Geometries["shapeGeo"].get();
        characterRitem->PrimitiveType = D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
        characterRitem->IndexCount = characterRitem->Geo->DrawArgs["sphere"].IndexCount;
        characterRitem->StartIndexLocation = characterRitem->Geo->DrawArgs["sphere"].StartIndexLocation;
        characterRitem->BaseVertexLocation = characterRitem->Geo->DrawArgs["sphere"].BaseVertexLocation;
        m_OpaqueRitems.push_back(characterRitem.get());
        m_AllRitems.push_back(std::move(characterRitem));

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
    }

    void Level_Ch23_SkinnedMesh::DrawRenderItems(ID3D12GraphicsCommandList* cmdList, const std::vector<RenderItem*>& items)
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

    std::array<const CD3DX12_STATIC_SAMPLER_DESC, 6> Level_Ch23_SkinnedMesh::GetStaticSamplers()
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
