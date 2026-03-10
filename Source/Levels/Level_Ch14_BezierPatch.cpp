//***************************************************************************************
// Level_Ch14_BezierPatch.cpp
// 
// Chapter 14: Bezier Patch Tessellation
// Based on BezierPatchApp.cpp by Frank Luna (C) 2015 All Rights Reserved.
//***************************************************************************************

#include "Levels/Level_Ch14_BezierPatch.hpp"
#include "Core/Application.hpp"

#ifdef HAS_IMGUI
#include <imgui.h>
#endif

using namespace DirectX;

namespace Framework
{
    // Simple vertex for bezier control points
    struct BezierVertex
    {
        DirectX::XMFLOAT3 Pos;
    };

    void Level_Ch14_BezierPatch::OnLoad(Application* app)
    {
        Level::OnLoad(app);

        ThrowIfFailed(app->GetCommandList()->Reset(app->GetCommandAllocator(), nullptr));

        BuildRootSignature();
        BuildShadersAndInputLayout();
        BuildBezierPatchGeometry();
        BuildRenderItems();
        BuildFrameResources();
        BuildPSOs();

        ThrowIfFailed(app->GetCommandList()->Close());
        ID3D12CommandList* cmdsLists[] = { app->GetCommandList() };
        app->GetCommandQueue()->ExecuteCommandLists(_countof(cmdsLists), cmdsLists);

        app->FlushCommandQueue();
    }

    void Level_Ch14_BezierPatch::OnUnload()
    {
        if (m_App) m_App->FlushCommandQueue();

        m_FrameResources.clear();
        m_AllRitems.clear();
        m_OpaqueRitems.clear();
        m_Geometries.clear();
        m_Shaders.clear();
        m_PSOs.clear();
        m_RootSignature.Reset();

        Level::OnUnload();
    }

    void Level_Ch14_BezierPatch::OnResize(uint32 width, uint32 height)
    {
        XMMATRIX P = XMMatrixPerspectiveFovLH(0.25f * MathHelper::Pi, m_App->GetAspectRatio(), 1.0f, 1000.0f);
        XMStoreFloat4x4(&m_Proj, P);
    }

    void Level_Ch14_BezierPatch::Update(const GameTimer& timer)
    {
        // Convert spherical to Cartesian coordinates
        m_EyePos.x = m_Radius * sinf(m_Phi) * cosf(m_Theta);
        m_EyePos.z = m_Radius * sinf(m_Phi) * sinf(m_Theta);
        m_EyePos.y = m_Radius * cosf(m_Phi);

        // Build the view matrix
        XMVECTOR pos = XMVectorSet(m_EyePos.x, m_EyePos.y, m_EyePos.z, 1.0f);
        XMVECTOR target = XMVectorZero();
        XMVECTOR up = XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);

        XMMATRIX view = XMMatrixLookAtLH(pos, target, up);
        XMStoreFloat4x4(&m_View, view);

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
    }

    void Level_Ch14_BezierPatch::Render(const GameTimer& timer)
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

        cmdList->SetGraphicsRootSignature(m_RootSignature.Get());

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

    void Level_Ch14_BezierPatch::OnGUI()
    {
#ifdef HAS_IMGUI
        ImGui::Begin("Chapter 14: Bezier Patch");
        ImGui::Text("Cubic Bezier surface tessellation");
        ImGui::Separator();
        ImGui::Text("16 control points define the surface");
        ImGui::Text("Camera Distance: %.2f", m_Radius);
        ImGui::End();
#endif
    }

    void Level_Ch14_BezierPatch::OnMouseDown(WPARAM btnState, int x, int y)
    {
        m_LastMousePos.x = x;
        m_LastMousePos.y = y;
    }

    void Level_Ch14_BezierPatch::OnMouseUp(WPARAM btnState, int x, int y) {}

    void Level_Ch14_BezierPatch::OnMouseMove(WPARAM btnState, int x, int y)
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
            float dx = 0.1f * static_cast<float>(x - m_LastMousePos.x);
            float dy = 0.1f * static_cast<float>(y - m_LastMousePos.y);

            m_Radius += dx - dy;
            m_Radius = MathHelper::Clamp(m_Radius, 5.0f, 150.0f);
        }

        m_LastMousePos.x = x;
        m_LastMousePos.y = y;
    }

    void Level_Ch14_BezierPatch::UpdateObjectCBs(const GameTimer& timer)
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

    void Level_Ch14_BezierPatch::UpdateMainPassCB(const GameTimer& timer)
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

    void Level_Ch14_BezierPatch::BuildRootSignature()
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
            OutputDebugStringA(reinterpret_cast<char*>(errorBlob->GetBufferPointer()));
        ThrowIfFailed(hr);

        ThrowIfFailed(m_App->GetDevice()->CreateRootSignature(
            0, serializedRootSig->GetBufferPointer(), serializedRootSig->GetBufferSize(),
            IID_PPV_ARGS(&m_RootSignature)));
    }

    void Level_Ch14_BezierPatch::BuildShadersAndInputLayout()
    {
        m_Shaders["bezierVS"] = D3DUtil::CompileShader(L"Assets/Shaders/Ch14/BezierTessellation.hlsl", nullptr, "VS", "vs_5_0");
        m_Shaders["bezierHS"] = D3DUtil::CompileShader(L"Assets/Shaders/Ch14/BezierTessellation.hlsl", nullptr, "HS", "hs_5_0");
        m_Shaders["bezierDS"] = D3DUtil::CompileShader(L"Assets/Shaders/Ch14/BezierTessellation.hlsl", nullptr, "DS", "ds_5_0");
        m_Shaders["bezierPS"] = D3DUtil::CompileShader(L"Assets/Shaders/Ch14/BezierTessellation.hlsl", nullptr, "PS", "ps_5_0");

        m_InputLayout =
        {
            { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 }
        };
    }

    void Level_Ch14_BezierPatch::BuildBezierPatchGeometry()
    {
        // 16 control points for a cubic Bezier patch
        std::array<BezierVertex, 16> vertices =
        {
            // Row 0
            BezierVertex{ XMFLOAT3(-10.0f, -10.0f, +15.0f) },
            BezierVertex{ XMFLOAT3(-5.0f,  0.0f, +15.0f) },
            BezierVertex{ XMFLOAT3(+5.0f,  0.0f, +15.0f) },
            BezierVertex{ XMFLOAT3(+10.0f, 0.0f, +15.0f) },
            
            // Row 1
            BezierVertex{ XMFLOAT3(-15.0f, 0.0f, +5.0f) },
            BezierVertex{ XMFLOAT3(-5.0f,  0.0f, +5.0f) },
            BezierVertex{ XMFLOAT3(+5.0f,  20.0f, +5.0f) },
            BezierVertex{ XMFLOAT3(+15.0f, 0.0f, +5.0f) },
            
            // Row 2
            BezierVertex{ XMFLOAT3(-15.0f, 0.0f, -5.0f) },
            BezierVertex{ XMFLOAT3(-5.0f,  0.0f, -5.0f) },
            BezierVertex{ XMFLOAT3(+5.0f,  0.0f, -5.0f) },
            BezierVertex{ XMFLOAT3(+15.0f, 0.0f, -5.0f) },
            
            // Row 3
            BezierVertex{ XMFLOAT3(-10.0f, 10.0f, -15.0f) },
            BezierVertex{ XMFLOAT3(-5.0f,  0.0f, -15.0f) },
            BezierVertex{ XMFLOAT3(+5.0f,  0.0f, -15.0f) },
            BezierVertex{ XMFLOAT3(+25.0f, 10.0f, -15.0f) }
        };

        std::array<std::int16_t, 16> indices =
        {
            0, 1, 2, 3,
            4, 5, 6, 7,
            8, 9, 10, 11,
            12, 13, 14, 15
        };

        const UINT vbByteSize = (UINT)vertices.size() * sizeof(BezierVertex);
        const UINT ibByteSize = (UINT)indices.size() * sizeof(std::int16_t);

        auto geo = MakeUnique<MeshGeometry>();
        geo->Name = "bezierGeo";

        ThrowIfFailed(D3DCreateBlob(vbByteSize, &geo->VertexBufferCPU));
        CopyMemory(geo->VertexBufferCPU->GetBufferPointer(), vertices.data(), vbByteSize);

        ThrowIfFailed(D3DCreateBlob(ibByteSize, &geo->IndexBufferCPU));
        CopyMemory(geo->IndexBufferCPU->GetBufferPointer(), indices.data(), ibByteSize);

        geo->VertexBufferGPU = D3DUtil::CreateDefaultBuffer(m_App->GetDevice(),
            m_App->GetCommandList(), vertices.data(), vbByteSize, geo->VertexBufferUploader);

        geo->IndexBufferGPU = D3DUtil::CreateDefaultBuffer(m_App->GetDevice(),
            m_App->GetCommandList(), indices.data(), ibByteSize, geo->IndexBufferUploader);

        geo->VertexByteStride = sizeof(BezierVertex);
        geo->VertexBufferByteSize = vbByteSize;
        geo->IndexFormat = DXGI_FORMAT_R16_UINT;
        geo->IndexBufferByteSize = ibByteSize;

        SubmeshGeometry submesh;
        submesh.IndexCount = (UINT)indices.size();
        submesh.StartIndexLocation = 0;
        submesh.BaseVertexLocation = 0;

        geo->DrawArgs["bezierPatch"] = submesh;

        m_Geometries[geo->Name] = std::move(geo);
    }

    void Level_Ch14_BezierPatch::BuildPSOs()
    {
        D3D12_GRAPHICS_PIPELINE_STATE_DESC opaquePsoDesc = {};
        opaquePsoDesc.InputLayout = { m_InputLayout.data(), static_cast<UINT>(m_InputLayout.size()) };
        opaquePsoDesc.pRootSignature = m_RootSignature.Get();
        opaquePsoDesc.VS = { m_Shaders["bezierVS"]->GetBufferPointer(), m_Shaders["bezierVS"]->GetBufferSize() };
        opaquePsoDesc.HS = { m_Shaders["bezierHS"]->GetBufferPointer(), m_Shaders["bezierHS"]->GetBufferSize() };
        opaquePsoDesc.DS = { m_Shaders["bezierDS"]->GetBufferPointer(), m_Shaders["bezierDS"]->GetBufferSize() };
        opaquePsoDesc.PS = { m_Shaders["bezierPS"]->GetBufferPointer(), m_Shaders["bezierPS"]->GetBufferSize() };
        opaquePsoDesc.RasterizerState = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);
        opaquePsoDesc.RasterizerState.FillMode = D3D12_FILL_MODE_WIREFRAME;
        opaquePsoDesc.BlendState = CD3DX12_BLEND_DESC(D3D12_DEFAULT);
        opaquePsoDesc.DepthStencilState = CD3DX12_DEPTH_STENCIL_DESC(D3D12_DEFAULT);
        opaquePsoDesc.SampleMask = UINT_MAX;
        opaquePsoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_PATCH;
        opaquePsoDesc.NumRenderTargets = 1;
        opaquePsoDesc.RTVFormats[0] = m_App->GetBackBufferFormat();
        opaquePsoDesc.SampleDesc.Count = m_App->Get4xMsaaState() ? 4 : 1;
        opaquePsoDesc.SampleDesc.Quality = m_App->Get4xMsaaState() ? (m_App->Get4xMsaaQuality() - 1) : 0;
        opaquePsoDesc.DSVFormat = m_App->GetDepthStencilFormat();

        ThrowIfFailed(m_App->GetDevice()->CreateGraphicsPipelineState(&opaquePsoDesc, IID_PPV_ARGS(&m_PSOs["opaque"])));
    }

    void Level_Ch14_BezierPatch::BuildFrameResources()
    {
        for (int i = 0; i < NumFrameResources; ++i)
        {
            m_FrameResources.push_back(MakeUnique<FrameResource>(
                m_App->GetDevice(), 1,
                static_cast<uint32>(m_AllRitems.size()), 0));
        }
    }

    void Level_Ch14_BezierPatch::BuildRenderItems()
    {
        auto bezierRitem = MakeUnique<RenderItem>();
        bezierRitem->World = MathHelper::Identity4x4();
        bezierRitem->TexTransform = MathHelper::Identity4x4();
        bezierRitem->ObjCBIndex = 0;
        bezierRitem->Geo = m_Geometries["bezierGeo"].get();
        bezierRitem->PrimitiveType = D3D_PRIMITIVE_TOPOLOGY_16_CONTROL_POINT_PATCHLIST;
        bezierRitem->IndexCount = bezierRitem->Geo->DrawArgs["bezierPatch"].IndexCount;
        bezierRitem->StartIndexLocation = bezierRitem->Geo->DrawArgs["bezierPatch"].StartIndexLocation;
        bezierRitem->BaseVertexLocation = bezierRitem->Geo->DrawArgs["bezierPatch"].BaseVertexLocation;

        m_OpaqueRitems.push_back(bezierRitem.get());
        m_AllRitems.push_back(std::move(bezierRitem));
    }

    void Level_Ch14_BezierPatch::DrawRenderItems(ID3D12GraphicsCommandList* cmdList, const std::vector<RenderItem*>& items)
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

} // namespace Framework
