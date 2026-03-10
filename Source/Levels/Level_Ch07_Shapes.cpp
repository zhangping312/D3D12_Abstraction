//***************************************************************************************
// Level_Ch07_Shapes.cpp
// 
// Chapter 7: Drawing in Direct3D Part II - Shapes Demo
// Based on ShapesApp.cpp by Frank Luna (C) 2015 All Rights Reserved.
//***************************************************************************************

#include "Levels/Level_Ch07_Shapes.hpp"
#include "Core/Application.hpp"
#include "Graphics/GeometryGenerator.hpp"

#ifdef HAS_IMGUI
#include <imgui.h>
#endif

using namespace DirectX;

namespace Framework
{
    void Level_Ch07_Shapes::OnLoad(Application* app)
    {
        Level::OnLoad(app);

        ThrowIfFailed(app->GetCommandList()->Reset(app->GetCommandAllocator(), nullptr));

        BuildRootSignature();
        BuildShadersAndInputLayout();
        BuildShapeGeometry();
        BuildRenderItems();
        BuildFrameResources();
        BuildDescriptorHeaps();
        BuildConstantBufferViews();
        BuildPSOs();

        ThrowIfFailed(app->GetCommandList()->Close());
        ID3D12CommandList* cmdsLists[] = { app->GetCommandList() };
        app->GetCommandQueue()->ExecuteCommandLists(_countof(cmdsLists), cmdsLists);

        app->FlushCommandQueue();
    }

    void Level_Ch07_Shapes::OnUnload()
    {
        if (m_App) m_App->FlushCommandQueue();
        
        m_FrameResources.clear();
        m_AllRitems.clear();
        m_OpaqueRitems.clear();
        m_Geometries.clear();
        m_Shaders.clear();
        m_PSOs.clear();
        m_RootSignature.Reset();
        m_CbvHeap.Reset();

        Level::OnUnload();
    }

    void Level_Ch07_Shapes::OnResize(uint32 width, uint32 height)
    {
        XMMATRIX P = XMMatrixPerspectiveFovLH(0.25f * MathHelper::Pi, m_App->GetAspectRatio(), 1.0f, 1000.0f);
        XMStoreFloat4x4(&m_Proj, P);
    }

    void Level_Ch07_Shapes::Update(const GameTimer& timer)
    {
        OnKeyboardInput(timer);
        UpdateCamera(timer);

        // Cycle through the circular frame resource array
        m_CurrFrameResourceIndex = (m_CurrFrameResourceIndex + 1) % NumFrameResources;
        m_CurrFrameResource = m_FrameResources[m_CurrFrameResourceIndex].get();

        // Has the GPU finished processing the commands of the current frame resource?
        if (m_CurrFrameResource->Fence != 0 && m_App->GetFence()->GetCompletedValue() < m_CurrFrameResource->Fence)
        {
            HANDLE eventHandle = CreateEventEx(nullptr, nullptr, false, EVENT_ALL_ACCESS);
            ThrowIfFailed(m_App->GetFence()->SetEventOnCompletion(m_CurrFrameResource->Fence, eventHandle));
            WaitForSingleObject(eventHandle, INFINITE);
            CloseHandle(eventHandle);
        }

        UpdateObjectCBs(timer);
        UpdateMainPassCB(timer);
    }

    void Level_Ch07_Shapes::Render(const GameTimer& timer)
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

        ID3D12DescriptorHeap* descriptorHeaps[] = { m_CbvHeap.Get() };
        cmdList->SetDescriptorHeaps(_countof(descriptorHeaps), descriptorHeaps);

        cmdList->SetGraphicsRootSignature(m_RootSignature.Get());

        int passCbvIndex = m_PassCbvOffset + m_CurrFrameResourceIndex;
        auto passCbvHandle = CD3DX12_GPU_DESCRIPTOR_HANDLE(m_CbvHeap->GetGPUDescriptorHandleForHeapStart());
        passCbvHandle.Offset(passCbvIndex, m_App->GetCbvSrvUavDescriptorSize());
        cmdList->SetGraphicsRootDescriptorTable(1, passCbvHandle);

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

    void Level_Ch07_Shapes::OnGUI()
    {
#ifdef HAS_IMGUI
        ImGui::Begin("Chapter 7: Shapes");
        ImGui::Text("Controls:");
        ImGui::BulletText("Left mouse: Rotate camera");
        ImGui::BulletText("Right mouse: Zoom");
        ImGui::BulletText("Hold '1': Wireframe mode");
        ImGui::Separator();
        ImGui::Checkbox("Wireframe", &m_IsWireframe);
        ImGui::SliderFloat("Theta", &m_Theta, 0.0f, XM_2PI);
        ImGui::SliderFloat("Phi", &m_Phi, 0.1f, XM_PI - 0.1f);
        ImGui::SliderFloat("Radius", &m_Radius, 5.0f, 50.0f);
        ImGui::End();
#endif
    }

    void Level_Ch07_Shapes::OnMouseDown(WPARAM btnState, int x, int y)
    {
        m_LastMousePos.x = x;
        m_LastMousePos.y = y;
    }

    void Level_Ch07_Shapes::OnMouseUp(WPARAM btnState, int x, int y)
    {
    }

    void Level_Ch07_Shapes::OnMouseMove(WPARAM btnState, int x, int y)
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
            float dx = 0.05f * static_cast<float>(x - m_LastMousePos.x);
            float dy = 0.05f * static_cast<float>(y - m_LastMousePos.y);

            m_Radius += dx - dy;
            m_Radius = MathHelper::Clamp(m_Radius, 5.0f, 150.0f);
        }

        m_LastMousePos.x = x;
        m_LastMousePos.y = y;
    }

    void Level_Ch07_Shapes::OnKeyDown(WPARAM key)
    {
        if (key == '1')
            m_IsWireframe = !m_IsWireframe;
    }

    void Level_Ch07_Shapes::OnKeyboardInput(const GameTimer& timer)
    {
        if (GetAsyncKeyState('1') & 0x8000)
            m_IsWireframe = true;
        else
            m_IsWireframe = false;
    }

    void Level_Ch07_Shapes::UpdateCamera(const GameTimer& timer)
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

    void Level_Ch07_Shapes::UpdateObjectCBs(const GameTimer& timer)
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

    void Level_Ch07_Shapes::UpdateMainPassCB(const GameTimer& timer)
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

    void Level_Ch07_Shapes::BuildDescriptorHeaps()
    {
        UINT objCount = (UINT)m_OpaqueRitems.size();
        UINT numDescriptors = (objCount + 1) * NumFrameResources;
        m_PassCbvOffset = objCount * NumFrameResources;

        D3D12_DESCRIPTOR_HEAP_DESC cbvHeapDesc;
        cbvHeapDesc.NumDescriptors = numDescriptors;
        cbvHeapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
        cbvHeapDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
        cbvHeapDesc.NodeMask = 0;
        ThrowIfFailed(m_App->GetDevice()->CreateDescriptorHeap(&cbvHeapDesc, IID_PPV_ARGS(&m_CbvHeap)));
    }

    void Level_Ch07_Shapes::BuildConstantBufferViews()
    {
        UINT objCBByteSize = D3DUtil::CalcConstantBufferByteSize(sizeof(ObjectConstants));
        UINT objCount = (UINT)m_OpaqueRitems.size();

        for (int frameIndex = 0; frameIndex < NumFrameResources; ++frameIndex)
        {
            auto objectCB = m_FrameResources[frameIndex]->ObjectCB->Resource();
            for (UINT i = 0; i < objCount; ++i)
            {
                D3D12_GPU_VIRTUAL_ADDRESS cbAddress = objectCB->GetGPUVirtualAddress();
                cbAddress += i * objCBByteSize;

                int heapIndex = frameIndex * objCount + i;
                auto handle = CD3DX12_CPU_DESCRIPTOR_HANDLE(m_CbvHeap->GetCPUDescriptorHandleForHeapStart());
                handle.Offset(heapIndex, m_App->GetCbvSrvUavDescriptorSize());

                D3D12_CONSTANT_BUFFER_VIEW_DESC cbvDesc;
                cbvDesc.BufferLocation = cbAddress;
                cbvDesc.SizeInBytes = objCBByteSize;

                m_App->GetDevice()->CreateConstantBufferView(&cbvDesc, handle);
            }
        }

        UINT passCBByteSize = D3DUtil::CalcConstantBufferByteSize(sizeof(PassConstants));

        for (int frameIndex = 0; frameIndex < NumFrameResources; ++frameIndex)
        {
            auto passCB = m_FrameResources[frameIndex]->PassCB->Resource();
            D3D12_GPU_VIRTUAL_ADDRESS cbAddress = passCB->GetGPUVirtualAddress();

            int heapIndex = m_PassCbvOffset + frameIndex;
            auto handle = CD3DX12_CPU_DESCRIPTOR_HANDLE(m_CbvHeap->GetCPUDescriptorHandleForHeapStart());
            handle.Offset(heapIndex, m_App->GetCbvSrvUavDescriptorSize());

            D3D12_CONSTANT_BUFFER_VIEW_DESC cbvDesc;
            cbvDesc.BufferLocation = cbAddress;
            cbvDesc.SizeInBytes = passCBByteSize;

            m_App->GetDevice()->CreateConstantBufferView(&cbvDesc, handle);
        }
    }

    void Level_Ch07_Shapes::BuildRootSignature()
    {
        CD3DX12_DESCRIPTOR_RANGE cbvTable0;
        cbvTable0.Init(D3D12_DESCRIPTOR_RANGE_TYPE_CBV, 1, 0);

        CD3DX12_DESCRIPTOR_RANGE cbvTable1;
        cbvTable1.Init(D3D12_DESCRIPTOR_RANGE_TYPE_CBV, 1, 1);

        CD3DX12_ROOT_PARAMETER slotRootParameter[2];
        slotRootParameter[0].InitAsDescriptorTable(1, &cbvTable0);
        slotRootParameter[1].InitAsDescriptorTable(1, &cbvTable1);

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

    void Level_Ch07_Shapes::BuildShadersAndInputLayout()
    {
        m_Shaders["standardVS"] = D3DUtil::CompileShader(L"Assets/Shaders/Ch07/color.hlsl", nullptr, "VS", "vs_5_0");
        m_Shaders["opaquePS"] = D3DUtil::CompileShader(L"Assets/Shaders/Ch07/color.hlsl", nullptr, "PS", "ps_5_0");

        m_InputLayout =
        {
            { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
            { "COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 12, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 }
        };
    }

    void Level_Ch07_Shapes::BuildShapeGeometry()
    {
        GeometryGenerator geoGen;
        GeometryGenerator::MeshData box = geoGen.CreateBox(1.5f, 0.5f, 1.5f, 3);
        GeometryGenerator::MeshData grid = geoGen.CreateGrid(20.0f, 30.0f, 60, 40);
        GeometryGenerator::MeshData sphere = geoGen.CreateSphere(0.5f, 20, 20);
        GeometryGenerator::MeshData cylinder = geoGen.CreateCylinder(0.5f, 0.3f, 3.0f, 20, 20);

        UINT boxVertexOffset = 0;
        UINT gridVertexOffset = (UINT)box.Vertices.size();
        UINT sphereVertexOffset = gridVertexOffset + (UINT)grid.Vertices.size();
        UINT cylinderVertexOffset = sphereVertexOffset + (UINT)sphere.Vertices.size();

        UINT boxIndexOffset = 0;
        UINT gridIndexOffset = (UINT)box.Indices32.size();
        UINT sphereIndexOffset = gridIndexOffset + (UINT)grid.Indices32.size();
        UINT cylinderIndexOffset = sphereIndexOffset + (UINT)sphere.Indices32.size();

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

        auto totalVertexCount =
            box.Vertices.size() +
            grid.Vertices.size() +
            sphere.Vertices.size() +
            cylinder.Vertices.size();

        std::vector<Vertex> vertices(totalVertexCount);

        UINT k = 0;
        for (size_t i = 0; i < box.Vertices.size(); ++i, ++k)
        {
            vertices[k].Pos = box.Vertices[i].Position;
            vertices[k].Color = XMFLOAT4(DirectX::Colors::DarkGreen);
        }

        for (size_t i = 0; i < grid.Vertices.size(); ++i, ++k)
        {
            vertices[k].Pos = grid.Vertices[i].Position;
            vertices[k].Color = XMFLOAT4(DirectX::Colors::ForestGreen);
        }

        for (size_t i = 0; i < sphere.Vertices.size(); ++i, ++k)
        {
            vertices[k].Pos = sphere.Vertices[i].Position;
            vertices[k].Color = XMFLOAT4(DirectX::Colors::Crimson);
        }

        for (size_t i = 0; i < cylinder.Vertices.size(); ++i, ++k)
        {
            vertices[k].Pos = cylinder.Vertices[i].Position;
            vertices[k].Color = XMFLOAT4(DirectX::Colors::SteelBlue);
        }

        std::vector<std::uint16_t> indices;
        indices.insert(indices.end(), std::begin(box.GetIndices16()), std::end(box.GetIndices16()));
        indices.insert(indices.end(), std::begin(grid.GetIndices16()), std::end(grid.GetIndices16()));
        indices.insert(indices.end(), std::begin(sphere.GetIndices16()), std::end(sphere.GetIndices16()));
        indices.insert(indices.end(), std::begin(cylinder.GetIndices16()), std::end(cylinder.GetIndices16()));

        const UINT vbByteSize = (UINT)vertices.size() * sizeof(Vertex);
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

        geo->VertexByteStride = sizeof(Vertex);
        geo->VertexBufferByteSize = vbByteSize;
        geo->IndexFormat = DXGI_FORMAT_R16_UINT;
        geo->IndexBufferByteSize = ibByteSize;

        geo->DrawArgs["box"] = boxSubmesh;
        geo->DrawArgs["grid"] = gridSubmesh;
        geo->DrawArgs["sphere"] = sphereSubmesh;
        geo->DrawArgs["cylinder"] = cylinderSubmesh;

        m_Geometries[geo->Name] = std::move(geo);
    }

    void Level_Ch07_Shapes::BuildPSOs()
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

    void Level_Ch07_Shapes::BuildFrameResources()
    {
        for (int i = 0; i < NumFrameResources; ++i)
        {
            m_FrameResources.push_back(MakeUnique<FrameResource>(
                m_App->GetDevice(), 1, static_cast<uint32>(m_AllRitems.size()), 0));
        }
    }

    void Level_Ch07_Shapes::BuildRenderItems()
    {
        auto boxRitem = MakeUnique<RenderItem>();
        XMStoreFloat4x4(&boxRitem->World, XMMatrixScaling(2.0f, 2.0f, 2.0f) * XMMatrixTranslation(0.0f, 0.5f, 0.0f));
        boxRitem->ObjCBIndex = 0;
        boxRitem->Geo = m_Geometries["shapeGeo"].get();
        boxRitem->PrimitiveType = D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
        boxRitem->IndexCount = boxRitem->Geo->DrawArgs["box"].IndexCount;
        boxRitem->StartIndexLocation = boxRitem->Geo->DrawArgs["box"].StartIndexLocation;
        boxRitem->BaseVertexLocation = boxRitem->Geo->DrawArgs["box"].BaseVertexLocation;
        m_AllRitems.push_back(std::move(boxRitem));

        auto gridRitem = MakeUnique<RenderItem>();
        gridRitem->World = MathHelper::Identity4x4();
        gridRitem->ObjCBIndex = 1;
        gridRitem->Geo = m_Geometries["shapeGeo"].get();
        gridRitem->PrimitiveType = D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
        gridRitem->IndexCount = gridRitem->Geo->DrawArgs["grid"].IndexCount;
        gridRitem->StartIndexLocation = gridRitem->Geo->DrawArgs["grid"].StartIndexLocation;
        gridRitem->BaseVertexLocation = gridRitem->Geo->DrawArgs["grid"].BaseVertexLocation;
        m_AllRitems.push_back(std::move(gridRitem));

        UINT objCBIndex = 2;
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

            XMStoreFloat4x4(&leftCylRitem->World, rightCylWorld);
            leftCylRitem->ObjCBIndex = objCBIndex++;
            leftCylRitem->Geo = m_Geometries["shapeGeo"].get();
            leftCylRitem->PrimitiveType = D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
            leftCylRitem->IndexCount = leftCylRitem->Geo->DrawArgs["cylinder"].IndexCount;
            leftCylRitem->StartIndexLocation = leftCylRitem->Geo->DrawArgs["cylinder"].StartIndexLocation;
            leftCylRitem->BaseVertexLocation = leftCylRitem->Geo->DrawArgs["cylinder"].BaseVertexLocation;

            XMStoreFloat4x4(&rightCylRitem->World, leftCylWorld);
            rightCylRitem->ObjCBIndex = objCBIndex++;
            rightCylRitem->Geo = m_Geometries["shapeGeo"].get();
            rightCylRitem->PrimitiveType = D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
            rightCylRitem->IndexCount = rightCylRitem->Geo->DrawArgs["cylinder"].IndexCount;
            rightCylRitem->StartIndexLocation = rightCylRitem->Geo->DrawArgs["cylinder"].StartIndexLocation;
            rightCylRitem->BaseVertexLocation = rightCylRitem->Geo->DrawArgs["cylinder"].BaseVertexLocation;

            XMStoreFloat4x4(&leftSphereRitem->World, leftSphereWorld);
            leftSphereRitem->ObjCBIndex = objCBIndex++;
            leftSphereRitem->Geo = m_Geometries["shapeGeo"].get();
            leftSphereRitem->PrimitiveType = D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
            leftSphereRitem->IndexCount = leftSphereRitem->Geo->DrawArgs["sphere"].IndexCount;
            leftSphereRitem->StartIndexLocation = leftSphereRitem->Geo->DrawArgs["sphere"].StartIndexLocation;
            leftSphereRitem->BaseVertexLocation = leftSphereRitem->Geo->DrawArgs["sphere"].BaseVertexLocation;

            XMStoreFloat4x4(&rightSphereRitem->World, rightSphereWorld);
            rightSphereRitem->ObjCBIndex = objCBIndex++;
            rightSphereRitem->Geo = m_Geometries["shapeGeo"].get();
            rightSphereRitem->PrimitiveType = D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
            rightSphereRitem->IndexCount = rightSphereRitem->Geo->DrawArgs["sphere"].IndexCount;
            rightSphereRitem->StartIndexLocation = rightSphereRitem->Geo->DrawArgs["sphere"].StartIndexLocation;
            rightSphereRitem->BaseVertexLocation = rightSphereRitem->Geo->DrawArgs["sphere"].BaseVertexLocation;

            m_AllRitems.push_back(std::move(leftCylRitem));
            m_AllRitems.push_back(std::move(rightCylRitem));
            m_AllRitems.push_back(std::move(leftSphereRitem));
            m_AllRitems.push_back(std::move(rightSphereRitem));
        }

        for (auto& e : m_AllRitems)
            m_OpaqueRitems.push_back(e.get());
    }

    void Level_Ch07_Shapes::DrawRenderItems(ID3D12GraphicsCommandList* cmdList, const std::vector<RenderItem*>& items)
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

            UINT cbvIndex = m_CurrFrameResourceIndex * (UINT)m_OpaqueRitems.size() + ri->ObjCBIndex;
            auto cbvHandle = CD3DX12_GPU_DESCRIPTOR_HANDLE(m_CbvHeap->GetGPUDescriptorHandleForHeapStart());
            cbvHandle.Offset(cbvIndex, m_App->GetCbvSrvUavDescriptorSize());

            cmdList->SetGraphicsRootDescriptorTable(0, cbvHandle);

            cmdList->DrawIndexedInstanced(ri->IndexCount, 1, ri->StartIndexLocation, ri->BaseVertexLocation, 0);
        }
    }

} // namespace Framework
