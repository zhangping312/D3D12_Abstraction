//***************************************************************************************
// Level_Ch07_LandAndWaves.cpp
// 
// Chapter 7: Drawing in Direct3D Part II - Land and Waves Demo
// Based on LandAndWavesApp.cpp by Frank Luna (C) 2015 All Rights Reserved.
//***************************************************************************************

#include "Levels/Level_Ch07_LandAndWaves.hpp"
#include "Core/Application.hpp"
#include "Graphics/GeometryGenerator.hpp"

#ifdef HAS_IMGUI
#include <imgui.h>
#endif

using namespace DirectX;

namespace Framework
{
    void Level_Ch07_LandAndWaves::OnLoad(Application* app)
    {
        Level::OnLoad(app);

        ThrowIfFailed(app->GetCommandList()->Reset(app->GetCommandAllocator(), nullptr));

        m_Waves = MakeUnique<Waves>(128, 128, 1.0f, 0.03f, 4.0f, 0.2f);

        BuildRootSignature();
        BuildShadersAndInputLayout();
        BuildLandGeometry();
        BuildWavesGeometryBuffers();
        BuildRenderItems();
        BuildFrameResources();
        BuildPSOs();

        ThrowIfFailed(app->GetCommandList()->Close());
        ID3D12CommandList* cmdsLists[] = { app->GetCommandList() };
        app->GetCommandQueue()->ExecuteCommandLists(_countof(cmdsLists), cmdsLists);

        app->FlushCommandQueue();
    }

    void Level_Ch07_LandAndWaves::OnUnload()
    {
        if (m_App) m_App->FlushCommandQueue();

        m_Waves.reset();
        m_FrameResources.clear();
        m_AllRitems.clear();
        m_OpaqueRitems.clear();
        m_Geometries.clear();
        m_Shaders.clear();
        m_PSOs.clear();
        m_RootSignature.Reset();

        Level::OnUnload();
    }

    void Level_Ch07_LandAndWaves::OnResize(uint32 width, uint32 height)
    {
        XMMATRIX P = XMMatrixPerspectiveFovLH(0.25f * MathHelper::Pi, m_App->GetAspectRatio(), 1.0f, 1000.0f);
        XMStoreFloat4x4(&m_Proj, P);
    }

    void Level_Ch07_LandAndWaves::Update(const GameTimer& timer)
    {
        OnKeyboardInput(timer);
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

        UpdateObjectCBs(timer);
        UpdateMainPassCB(timer);
        UpdateWaves(timer);
    }

    void Level_Ch07_LandAndWaves::Render(const GameTimer& timer)
    {
        auto cmdListAlloc = m_CurrFrameResource->CmdListAlloc.Get();
        auto cmdList = m_App->GetCommandList();
        auto cmdQueue = m_App->GetCommandQueue();

        ThrowIfFailed(cmdListAlloc->Reset());

        if (m_IsWireframe)
        {
            ThrowIfFailed(cmdList->Reset(cmdListAlloc, m_PSOs["opaque_wireframe"].Get()));
        }
        else
        {
            ThrowIfFailed(cmdList->Reset(cmdListAlloc, m_PSOs["opaque"].Get()));
        }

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

        cmdList->SetGraphicsRootSignature(m_RootSignature.Get());

        // Bind per-pass constant buffer
        auto passCB = m_CurrFrameResource->PassCB->Resource();
        cmdList->SetGraphicsRootConstantBufferView(1, passCB->GetGPUVirtualAddress());

        DrawRenderItems(cmdList, m_OpaqueRitems);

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

    void Level_Ch07_LandAndWaves::OnGUI()
    {
#ifdef HAS_IMGUI
        ImGui::Begin("Chapter 7: Land and Waves");
        ImGui::Text("Controls:");
        ImGui::BulletText("Left mouse: Rotate camera");
        ImGui::BulletText("Right mouse: Zoom");
        ImGui::BulletText("Hold '1': Wireframe mode");
        ImGui::Separator();
        ImGui::Checkbox("Wireframe", &m_IsWireframe);
        ImGui::End();
#endif
    }

    void Level_Ch07_LandAndWaves::OnMouseDown(WPARAM btnState, int x, int y)
    {
        m_LastMousePos.x = x;
        m_LastMousePos.y = y;
    }

    void Level_Ch07_LandAndWaves::OnMouseUp(WPARAM btnState, int x, int y)
    {
    }

    void Level_Ch07_LandAndWaves::OnMouseMove(WPARAM btnState, int x, int y)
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

    void Level_Ch07_LandAndWaves::OnKeyDown(WPARAM key)
    {
        if (key == '1')
            m_IsWireframe = !m_IsWireframe;
    }

    void Level_Ch07_LandAndWaves::OnKeyboardInput(const GameTimer& timer)
    {
        if (GetAsyncKeyState('1') & 0x8000)
            m_IsWireframe = true;
        else
            m_IsWireframe = false;
    }

    void Level_Ch07_LandAndWaves::UpdateCamera(const GameTimer& timer)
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

    void Level_Ch07_LandAndWaves::UpdateObjectCBs(const GameTimer& timer)
    {
        auto currObjectCB = m_CurrFrameResource->ObjectCB.get();
        for (auto& e : m_AllRitems)
        {
            if (e->NumFramesDirty > 0)
            {
                XMMATRIX world = XMLoadFloat4x4(&e->World);

                ObjectConstants objConstants;
                XMStoreFloat4x4(&objConstants.World, XMMatrixTranspose(world));

                currObjectCB->CopyData(e->ObjCBIndex, objConstants);
                e->NumFramesDirty--;
            }
        }
    }

    void Level_Ch07_LandAndWaves::UpdateMainPassCB(const GameTimer& timer)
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

        auto currPassCB = m_CurrFrameResource->PassCB.get();
        currPassCB->CopyData(0, m_MainPassCB);
    }

    void Level_Ch07_LandAndWaves::UpdateWaves(const GameTimer& timer)
    {
        // Every quarter second, generate a random wave.
        static float t_base = 0.0f;
        if ((timer.TotalTime() - t_base) >= 0.25f)
        {
            t_base += 0.25f;

            int i = MathHelper::Rand(4, m_Waves->RowCount() - 5);
            int j = MathHelper::Rand(4, m_Waves->ColumnCount() - 5);

            float r = MathHelper::RandF(0.2f, 0.5f);

            m_Waves->Disturb(i, j, r);
        }

        // Update the wave simulation.
        m_Waves->Update(timer.DeltaTime());

        // Update the wave vertex buffer with the new solution.
        auto currWavesVB = m_CurrFrameResource->WavesVB.get();
        for (int i = 0; i < m_Waves->VertexCount(); ++i)
        {
            Vertex v;
            v.Pos = m_Waves->Position(i);
            v.Color = XMFLOAT4(DirectX::Colors::Blue);

            currWavesVB->CopyData(i, v);
        }

        // Set the dynamic VB of the wave renderitem to the current frame VB.
        m_WavesRitem->Geo->VertexBufferGPU = currWavesVB->Resource();
    }

    void Level_Ch07_LandAndWaves::BuildRootSignature()
    {
        CD3DX12_ROOT_PARAMETER slotRootParameter[2];
        slotRootParameter[0].InitAsConstantBufferView(0);
        slotRootParameter[1].InitAsConstantBufferView(1);

        CD3DX12_ROOT_SIGNATURE_DESC rootSigDesc(2, slotRootParameter, 0, nullptr,
            D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT);

        ComPtr<ID3DBlob> serializedRootSig = nullptr;
        ComPtr<ID3DBlob> errorBlob = nullptr;
        HRESULT hr = D3D12SerializeRootSignature(&rootSigDesc, D3D_ROOT_SIGNATURE_VERSION_1,
            serializedRootSig.GetAddressOf(), errorBlob.GetAddressOf());

        if (errorBlob != nullptr)
        {
            OutputDebugStringA(reinterpret_cast<char*>(errorBlob->GetBufferPointer()));
        }
        ThrowIfFailed(hr);

        ThrowIfFailed(m_App->GetDevice()->CreateRootSignature(
            0,
            serializedRootSig->GetBufferPointer(),
            serializedRootSig->GetBufferSize(),
            IID_PPV_ARGS(&m_RootSignature)));
    }

    void Level_Ch07_LandAndWaves::BuildShadersAndInputLayout()
    {
        m_Shaders["standardVS"] = D3DUtil::CompileShader(L"Assets/Shaders/Ch07/color.hlsl", nullptr, "VS", "vs_5_0");
        m_Shaders["opaquePS"] = D3DUtil::CompileShader(L"Assets/Shaders/Ch07/color.hlsl", nullptr, "PS", "ps_5_0");

        m_InputLayout =
        {
            { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
            { "COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 12, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 }
        };
    }

    void Level_Ch07_LandAndWaves::BuildLandGeometry()
    {
        GeometryGenerator geoGen;
        GeometryGenerator::MeshData grid = geoGen.CreateGrid(160.0f, 160.0f, 50, 50);

        std::vector<Vertex> vertices(grid.Vertices.size());
        for (size_t i = 0; i < grid.Vertices.size(); ++i)
        {
            auto& p = grid.Vertices[i].Position;
            vertices[i].Pos = p;
            vertices[i].Pos.y = GetHillsHeight(p.x, p.z);

            // Color the vertex based on its height.
            if (vertices[i].Pos.y < -10.0f)
            {
                // Sandy beach color.
                vertices[i].Color = XMFLOAT4(1.0f, 0.96f, 0.62f, 1.0f);
            }
            else if (vertices[i].Pos.y < 5.0f)
            {
                // Light yellow-green.
                vertices[i].Color = XMFLOAT4(0.48f, 0.77f, 0.46f, 1.0f);
            }
            else if (vertices[i].Pos.y < 12.0f)
            {
                // Dark yellow-green.
                vertices[i].Color = XMFLOAT4(0.1f, 0.48f, 0.19f, 1.0f);
            }
            else if (vertices[i].Pos.y < 20.0f)
            {
                // Dark brown.
                vertices[i].Color = XMFLOAT4(0.45f, 0.39f, 0.34f, 1.0f);
            }
            else
            {
                // White snow.
                vertices[i].Color = XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f);
            }
        }

        const UINT vbByteSize = (UINT)vertices.size() * sizeof(Vertex);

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

        geo->VertexByteStride = sizeof(Vertex);
        geo->VertexBufferByteSize = vbByteSize;
        geo->IndexFormat = DXGI_FORMAT_R16_UINT;
        geo->IndexBufferByteSize = ibByteSize;

        SubmeshGeometry submesh;
        submesh.IndexCount = (UINT)indices.size();
        submesh.StartIndexLocation = 0;
        submesh.BaseVertexLocation = 0;

        geo->DrawArgs["grid"] = submesh;

        m_Geometries["landGeo"] = std::move(geo);
    }

    void Level_Ch07_LandAndWaves::BuildWavesGeometryBuffers()
    {
        std::vector<std::uint16_t> indices(3 * m_Waves->TriangleCount()); // 3 indices per face
        assert(m_Waves->VertexCount() < 0x0000ffff);

        // Iterate over each quad.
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

                k += 6; // next quad
            }
        }

        UINT vbByteSize = m_Waves->VertexCount() * sizeof(Vertex);
        UINT ibByteSize = (UINT)indices.size() * sizeof(std::uint16_t);

        auto geo = MakeUnique<MeshGeometry>();
        geo->Name = "waterGeo";

        // Set dynamically.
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

        m_Geometries["waterGeo"] = std::move(geo);
    }

    void Level_Ch07_LandAndWaves::BuildPSOs()
    {
        D3D12_GRAPHICS_PIPELINE_STATE_DESC opaquePsoDesc = {};
        opaquePsoDesc.InputLayout = { m_InputLayout.data(), static_cast<UINT>(m_InputLayout.size()) };
        opaquePsoDesc.pRootSignature = m_RootSignature.Get();
        opaquePsoDesc.VS = {
            reinterpret_cast<BYTE*>(m_Shaders["standardVS"]->GetBufferPointer()),
            m_Shaders["standardVS"]->GetBufferSize()
        };
        opaquePsoDesc.PS = {
            reinterpret_cast<BYTE*>(m_Shaders["opaquePS"]->GetBufferPointer()),
            m_Shaders["opaquePS"]->GetBufferSize()
        };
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

        // Wireframe PSO
        D3D12_GRAPHICS_PIPELINE_STATE_DESC wireframePsoDesc = opaquePsoDesc;
        wireframePsoDesc.RasterizerState.FillMode = D3D12_FILL_MODE_WIREFRAME;
        ThrowIfFailed(m_App->GetDevice()->CreateGraphicsPipelineState(&wireframePsoDesc, IID_PPV_ARGS(&m_PSOs["opaque_wireframe"])));
    }

    void Level_Ch07_LandAndWaves::BuildFrameResources()
    {
        for (int i = 0; i < NumFrameResources; ++i)
        {
            m_FrameResources.push_back(MakeUnique<FrameResource>(
                m_App->GetDevice(), 1, static_cast<uint32>(m_AllRitems.size()), 0, m_Waves->VertexCount()));
        }
    }

    void Level_Ch07_LandAndWaves::BuildRenderItems()
    {
        auto wavesRitem = MakeUnique<RenderItem>();
        wavesRitem->World = MathHelper::Identity4x4();
        wavesRitem->ObjCBIndex = 0;
        wavesRitem->Geo = m_Geometries["waterGeo"].get();
        wavesRitem->PrimitiveType = D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
        wavesRitem->IndexCount = wavesRitem->Geo->DrawArgs["grid"].IndexCount;
        wavesRitem->StartIndexLocation = wavesRitem->Geo->DrawArgs["grid"].StartIndexLocation;
        wavesRitem->BaseVertexLocation = wavesRitem->Geo->DrawArgs["grid"].BaseVertexLocation;

        m_WavesRitem = wavesRitem.get();
        m_OpaqueRitems.push_back(wavesRitem.get());

        auto gridRitem = MakeUnique<RenderItem>();
        gridRitem->World = MathHelper::Identity4x4();
        gridRitem->ObjCBIndex = 1;
        gridRitem->Geo = m_Geometries["landGeo"].get();
        gridRitem->PrimitiveType = D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
        gridRitem->IndexCount = gridRitem->Geo->DrawArgs["grid"].IndexCount;
        gridRitem->StartIndexLocation = gridRitem->Geo->DrawArgs["grid"].StartIndexLocation;
        gridRitem->BaseVertexLocation = gridRitem->Geo->DrawArgs["grid"].BaseVertexLocation;

        m_OpaqueRitems.push_back(gridRitem.get());

        m_AllRitems.push_back(std::move(wavesRitem));
        m_AllRitems.push_back(std::move(gridRitem));
    }

    void Level_Ch07_LandAndWaves::DrawRenderItems(ID3D12GraphicsCommandList* cmdList, const std::vector<RenderItem*>& items)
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

            D3D12_GPU_VIRTUAL_ADDRESS objCBAddress = objectCB->GetGPUVirtualAddress();
            objCBAddress += ri->ObjCBIndex * objCBByteSize;

            cmdList->SetGraphicsRootConstantBufferView(0, objCBAddress);

            cmdList->DrawIndexedInstanced(ri->IndexCount, 1, ri->StartIndexLocation, ri->BaseVertexLocation, 0);
        }
    }

    float Level_Ch07_LandAndWaves::GetHillsHeight(float x, float z) const
    {
        return 0.3f * (z * sinf(0.1f * x) + x * cosf(0.1f * z));
    }

    DirectX::XMFLOAT3 Level_Ch07_LandAndWaves::GetHillsNormal(float x, float z) const
    {
        // n = (-df/dx, 1, -df/dz)
        XMFLOAT3 n(
            -0.03f * z * cosf(0.1f * x) - 0.3f * cosf(0.1f * z),
            1.0f,
            -0.3f * sinf(0.1f * x) + 0.03f * x * sinf(0.1f * z));

        XMVECTOR unitNormal = XMVector3Normalize(XMLoadFloat3(&n));
        XMStoreFloat3(&n, unitNormal);

        return n;
    }

} // namespace Framework
