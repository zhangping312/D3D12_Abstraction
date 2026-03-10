//***************************************************************************************
// Level_Ch11_Stencil.cpp
// 
// Chapter 11: Stenciling - Stencil Demo
// Based on StencilApp.cpp by Frank Luna (C) 2015 All Rights Reserved.
//***************************************************************************************

#include "Levels/Level_Ch11_Stencil.hpp"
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
    void Level_Ch11_Stencil::OnLoad(Application* app)
    {
        Level::OnLoad(app);

        ThrowIfFailed(app->GetCommandList()->Reset(app->GetCommandAllocator(), nullptr));

        m_CbvSrvDescriptorSize = app->GetDevice()->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);

        LoadTextures();
        BuildRootSignature();
        BuildDescriptorHeaps();
        BuildShadersAndInputLayout();
        BuildRoomGeometry();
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

    void Level_Ch11_Stencil::OnUnload()
    {
        if (m_App) m_App->FlushCommandQueue();

        m_FrameResources.clear();
        m_AllRitems.clear();
        m_OpaqueRitems.clear();
        m_MirrorRitems.clear();
        m_ReflectedRitems.clear();
        m_TransparentRitems.clear();
        m_ShadowRitems.clear();
        m_SkullRitem = nullptr;
        m_ReflectedSkullRitem = nullptr;
        m_ShadowedSkullRitem = nullptr;
        m_Geometries.clear();
        m_Materials.clear();
        m_Textures.clear();
        m_Shaders.clear();
        m_PSOs.clear();
        m_SrvDescriptorHeap.Reset();
        m_RootSignature.Reset();

        Level::OnUnload();
    }

    void Level_Ch11_Stencil::OnResize(uint32 width, uint32 height)
    {
        XMMATRIX P = XMMatrixPerspectiveFovLH(0.25f * MathHelper::Pi, m_App->GetAspectRatio(), 1.0f, 1000.0f);
        XMStoreFloat4x4(&m_Proj, P);
    }

    void Level_Ch11_Stencil::Update(const GameTimer& timer)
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

        UpdateObjectCBs(timer);
        UpdateMaterialCBs(timer);
        UpdateMainPassCB(timer);
        UpdateReflectedPassCB(timer);
    }

    void Level_Ch11_Stencil::Render(const GameTimer& timer)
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

        UINT passCBByteSize = D3DUtil::CalcConstantBufferByteSize(sizeof(PassConstants));

        // Draw opaque items
        auto passCB = m_CurrFrameResource->PassCB->Resource();
        cmdList->SetGraphicsRootConstantBufferView(2, passCB->GetGPUVirtualAddress());
        DrawRenderItems(cmdList, m_OpaqueRitems);

        // Mark stencil for mirrors
        cmdList->OMSetStencilRef(1);
        cmdList->SetPipelineState(m_PSOs["markStencilMirrors"].Get());
        DrawRenderItems(cmdList, m_MirrorRitems);

        // Draw reflected scene (where stencil == 1)
        cmdList->SetGraphicsRootConstantBufferView(2, passCB->GetGPUVirtualAddress() + 1 * passCBByteSize);
        cmdList->SetPipelineState(m_PSOs["drawStencilReflections"].Get());
        DrawRenderItems(cmdList, m_ReflectedRitems);

        // Draw main pass CB again
        cmdList->SetGraphicsRootConstantBufferView(2, passCB->GetGPUVirtualAddress());

        // Draw transparent mirror
        cmdList->OMSetStencilRef(0);
        cmdList->SetPipelineState(m_PSOs["transparent"].Get());
        DrawRenderItems(cmdList, m_TransparentRitems);

        // Draw shadow
        cmdList->SetPipelineState(m_PSOs["shadow"].Get());
        DrawRenderItems(cmdList, m_ShadowRitems);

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

    void Level_Ch11_Stencil::OnGUI()
    {
#ifdef HAS_IMGUI
        ImGui::Begin("Chapter 11: Stenciling");
        ImGui::Text("Use WASD or Arrow keys to move skull");
        ImGui::Text("Demonstrates:");
        ImGui::BulletText("Stencil-based mirror reflections");
        ImGui::BulletText("Planar shadows");
        ImGui::Separator();
        ImGui::SliderFloat3("Skull Position", &m_SkullTranslation.x, -10.0f, 10.0f);
        ImGui::End();
#endif
    }

    void Level_Ch11_Stencil::OnMouseDown(WPARAM btnState, int x, int y)
    {
        m_LastMousePos.x = x;
        m_LastMousePos.y = y;
    }

    void Level_Ch11_Stencil::OnMouseUp(WPARAM btnState, int x, int y) {}

    void Level_Ch11_Stencil::OnMouseMove(WPARAM btnState, int x, int y)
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
            m_Radius = MathHelper::Clamp(m_Radius, 3.0f, 50.0f);
        }

        m_LastMousePos.x = x;
        m_LastMousePos.y = y;
    }

    void Level_Ch11_Stencil::OnKeyDown(WPARAM key)
    {
        const float dt = 0.1f;
        if (key == 'A' || key == VK_LEFT)
            m_SkullTranslation.x -= dt;
        if (key == 'D' || key == VK_RIGHT)
            m_SkullTranslation.x += dt;
        if (key == 'W' || key == VK_UP)
            m_SkullTranslation.y += dt;
        if (key == 'S' || key == VK_DOWN)
            m_SkullTranslation.y -= dt;

        m_SkullTranslation.y = std::max(m_SkullTranslation.y, 0.0f);

        // Update skull world matrices
        if (m_SkullRitem)
        {
            XMMATRIX skullRotate = XMMatrixRotationY(0.5f * MathHelper::Pi);
            XMMATRIX skullScale = XMMatrixScaling(0.45f, 0.45f, 0.45f);
            XMMATRIX skullOffset = XMMatrixTranslation(m_SkullTranslation.x, m_SkullTranslation.y, m_SkullTranslation.z);
            XMMATRIX skullWorld = skullRotate * skullScale * skullOffset;
            XMStoreFloat4x4(&m_SkullRitem->World, skullWorld);

            // Reflected skull
            XMVECTOR mirrorPlane = XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f);
            XMMATRIX R = XMMatrixReflect(mirrorPlane);
            XMStoreFloat4x4(&m_ReflectedSkullRitem->World, skullWorld * R);

            // Shadow skull
            XMVECTOR shadowPlane = XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);
            XMVECTOR toMainLight = -XMLoadFloat3(&m_MainPassCB.Lights[0].Direction);
            XMMATRIX S = XMMatrixShadow(shadowPlane, toMainLight);
            XMMATRIX shadowOffsetY = XMMatrixTranslation(0.0f, 0.001f, 0.0f);
            XMStoreFloat4x4(&m_ShadowedSkullRitem->World, skullWorld * S * shadowOffsetY);

            m_SkullRitem->NumFramesDirty = NumFrameResources;
            m_ReflectedSkullRitem->NumFramesDirty = NumFrameResources;
            m_ShadowedSkullRitem->NumFramesDirty = NumFrameResources;
        }
    }

    void Level_Ch11_Stencil::UpdateCamera(const GameTimer& timer)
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

    void Level_Ch11_Stencil::UpdateObjectCBs(const GameTimer& timer)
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

    void Level_Ch11_Stencil::UpdateMaterialCBs(const GameTimer& timer)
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

    void Level_Ch11_Stencil::UpdateMainPassCB(const GameTimer& timer)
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
        m_MainPassCB.Lights[0].Strength = { 0.6f, 0.6f, 0.6f };
        m_MainPassCB.Lights[1].Direction = { -0.57735f, -0.57735f, 0.57735f };
        m_MainPassCB.Lights[1].Strength = { 0.3f, 0.3f, 0.3f };
        m_MainPassCB.Lights[2].Direction = { 0.0f, -0.707f, -0.707f };
        m_MainPassCB.Lights[2].Strength = { 0.15f, 0.15f, 0.15f };

        auto currPassCB = m_CurrFrameResource->PassCB.get();
        currPassCB->CopyData(0, m_MainPassCB);
    }

    void Level_Ch11_Stencil::UpdateReflectedPassCB(const GameTimer& timer)
    {
        m_ReflectedPassCB = m_MainPassCB;

        XMVECTOR mirrorPlane = XMVectorSet(0.0f, 0.0f, 1.0f, 0.0f);
        XMMATRIX R = XMMatrixReflect(mirrorPlane);

        // Reflect lights
        for (int i = 0; i < 3; ++i)
        {
            XMVECTOR lightDir = XMLoadFloat3(&m_MainPassCB.Lights[i].Direction);
            XMVECTOR reflectedLightDir = XMVector3TransformNormal(lightDir, R);
            XMStoreFloat3(&m_ReflectedPassCB.Lights[i].Direction, reflectedLightDir);
        }

        auto currPassCB = m_CurrFrameResource->PassCB.get();
        currPassCB->CopyData(1, m_ReflectedPassCB);
    }

    void Level_Ch11_Stencil::LoadTextures()
    {
        auto bricksTex = MakeUnique<Texture>();
        bricksTex->Name = "bricksTex";
        bricksTex->Filename = L"Assets/Textures/bricks3.dds";
        ThrowIfFailed(DirectX::CreateDDSTextureFromFile12(m_App->GetDevice(),
            m_App->GetCommandList(), bricksTex->Filename.c_str(),
            bricksTex->Resource, bricksTex->UploadHeap));

        auto checkboardTex = MakeUnique<Texture>();
        checkboardTex->Name = "checkboardTex";
        checkboardTex->Filename = L"Assets/Textures/checkboard.dds";
        ThrowIfFailed(DirectX::CreateDDSTextureFromFile12(m_App->GetDevice(),
            m_App->GetCommandList(), checkboardTex->Filename.c_str(),
            checkboardTex->Resource, checkboardTex->UploadHeap));

        auto iceTex = MakeUnique<Texture>();
        iceTex->Name = "iceTex";
        iceTex->Filename = L"Assets/Textures/ice.dds";
        ThrowIfFailed(DirectX::CreateDDSTextureFromFile12(m_App->GetDevice(),
            m_App->GetCommandList(), iceTex->Filename.c_str(),
            iceTex->Resource, iceTex->UploadHeap));

        auto white1x1Tex = MakeUnique<Texture>();
        white1x1Tex->Name = "white1x1Tex";
        white1x1Tex->Filename = L"Assets/Textures/white1x1.dds";
        ThrowIfFailed(DirectX::CreateDDSTextureFromFile12(m_App->GetDevice(),
            m_App->GetCommandList(), white1x1Tex->Filename.c_str(),
            white1x1Tex->Resource, white1x1Tex->UploadHeap));

        m_Textures[bricksTex->Name] = std::move(bricksTex);
        m_Textures[checkboardTex->Name] = std::move(checkboardTex);
        m_Textures[iceTex->Name] = std::move(iceTex);
        m_Textures[white1x1Tex->Name] = std::move(white1x1Tex);
    }

    void Level_Ch11_Stencil::BuildRootSignature()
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

    void Level_Ch11_Stencil::BuildDescriptorHeaps()
    {
        D3D12_DESCRIPTOR_HEAP_DESC srvHeapDesc = {};
        srvHeapDesc.NumDescriptors = 4;
        srvHeapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
        srvHeapDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
        ThrowIfFailed(m_App->GetDevice()->CreateDescriptorHeap(&srvHeapDesc, IID_PPV_ARGS(&m_SrvDescriptorHeap)));

        CD3DX12_CPU_DESCRIPTOR_HANDLE hDescriptor(m_SrvDescriptorHeap->GetCPUDescriptorHandleForHeapStart());

        D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc = {};
        srvDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        srvDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        srvDesc.Texture2D.MostDetailedMip = 0;
        srvDesc.Texture2D.MipLevels = -1;

        auto bricksTex = m_Textures["bricksTex"]->Resource;
        srvDesc.Format = bricksTex->GetDesc().Format;
        m_App->GetDevice()->CreateShaderResourceView(bricksTex.Get(), &srvDesc, hDescriptor);

        hDescriptor.Offset(1, m_CbvSrvDescriptorSize);
        auto checkboardTex = m_Textures["checkboardTex"]->Resource;
        srvDesc.Format = checkboardTex->GetDesc().Format;
        m_App->GetDevice()->CreateShaderResourceView(checkboardTex.Get(), &srvDesc, hDescriptor);

        hDescriptor.Offset(1, m_CbvSrvDescriptorSize);
        auto iceTex = m_Textures["iceTex"]->Resource;
        srvDesc.Format = iceTex->GetDesc().Format;
        m_App->GetDevice()->CreateShaderResourceView(iceTex.Get(), &srvDesc, hDescriptor);

        hDescriptor.Offset(1, m_CbvSrvDescriptorSize);
        auto white1x1Tex = m_Textures["white1x1Tex"]->Resource;
        srvDesc.Format = white1x1Tex->GetDesc().Format;
        m_App->GetDevice()->CreateShaderResourceView(white1x1Tex.Get(), &srvDesc, hDescriptor);
    }

    void Level_Ch11_Stencil::BuildShadersAndInputLayout()
    {
        const D3D_SHADER_MACRO alphaTestDefines[] = { "ALPHA_TEST", "1", NULL, NULL };

        m_Shaders["standardVS"] = D3DUtil::CompileShader(L"Assets/Shaders/Ch11/Default.hlsl", nullptr, "VS", "vs_5_0");
        m_Shaders["opaquePS"] = D3DUtil::CompileShader(L"Assets/Shaders/Ch11/Default.hlsl", nullptr, "PS", "ps_5_0");
        m_Shaders["alphaTestedPS"] = D3DUtil::CompileShader(L"Assets/Shaders/Ch11/Default.hlsl", alphaTestDefines, "PS", "ps_5_0");

        m_InputLayout =
        {
            { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
            { "NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
            { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 24, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 }
        };
    }

    void Level_Ch11_Stencil::BuildRoomGeometry()
    {
        // Create floor, walls, and mirror
        std::array<TexVertex, 20> vertices =
        {
            // Floor
            TexVertex{{ -3.5f, 0.0f, -10.0f }, { 0.0f, 1.0f, 0.0f }, { 0.0f, 4.0f }},
            TexVertex{{  -3.5f, 0.0f,   0.0f }, { 0.0f, 1.0f, 0.0f }, { 0.0f, 0.0f }},
            TexVertex{{   7.5f, 0.0f,   0.0f }, { 0.0f, 1.0f, 0.0f }, { 4.0f, 0.0f }},
            TexVertex{{   7.5f, 0.0f, -10.0f }, { 0.0f, 1.0f, 0.0f }, { 4.0f, 4.0f }},

            // Wall
            TexVertex{{ -3.5f, 0.0f, 0.0f }, { 0.0f, 0.0f, -1.0f }, { 0.0f, 2.0f }},
            TexVertex{{ -3.5f, 4.0f, 0.0f }, { 0.0f, 0.0f, -1.0f }, { 0.0f, 0.0f }},
            TexVertex{{ -2.5f, 4.0f, 0.0f }, { 0.0f, 0.0f, -1.0f }, { 0.5f, 0.0f }},
            TexVertex{{ -2.5f, 0.0f, 0.0f }, { 0.0f, 0.0f, -1.0f }, { 0.5f, 2.0f }},

            TexVertex{{  2.5f, 0.0f, 0.0f }, { 0.0f, 0.0f, -1.0f }, { 0.0f, 2.0f }},
            TexVertex{{  2.5f, 4.0f, 0.0f }, { 0.0f, 0.0f, -1.0f }, { 0.0f, 0.0f }},
            TexVertex{{  7.5f, 4.0f, 0.0f }, { 0.0f, 0.0f, -1.0f }, { 2.0f, 0.0f }},
            TexVertex{{  7.5f, 0.0f, 0.0f }, { 0.0f, 0.0f, -1.0f }, { 2.0f, 2.0f }},

            TexVertex{{ -3.5f, 4.0f, 0.0f }, { 0.0f, 0.0f, -1.0f }, { 0.0f, 1.0f }},
            TexVertex{{ -3.5f, 6.0f, 0.0f }, { 0.0f, 0.0f, -1.0f }, { 0.0f, 0.0f }},
            TexVertex{{  7.5f, 6.0f, 0.0f }, { 0.0f, 0.0f, -1.0f }, { 6.0f, 0.0f }},
            TexVertex{{  7.5f, 4.0f, 0.0f }, { 0.0f, 0.0f, -1.0f }, { 6.0f, 1.0f }},

            // Mirror
            TexVertex{{ -2.5f, 0.0f, 0.0f }, { 0.0f, 0.0f, -1.0f }, { 0.0f, 1.0f }},
            TexVertex{{ -2.5f, 4.0f, 0.0f }, { 0.0f, 0.0f, -1.0f }, { 0.0f, 0.0f }},
            TexVertex{{  2.5f, 4.0f, 0.0f }, { 0.0f, 0.0f, -1.0f }, { 1.0f, 0.0f }},
            TexVertex{{  2.5f, 0.0f, 0.0f }, { 0.0f, 0.0f, -1.0f }, { 1.0f, 1.0f }}
        };

        std::array<std::int16_t, 30> indices =
        {
            0, 1, 2, 0, 2, 3,           // Floor
            4, 5, 6, 4, 6, 7,           // Wall left
            8, 9, 10, 8, 10, 11,        // Wall right
            12, 13, 14, 12, 14, 15,     // Wall top
            16, 17, 18, 16, 18, 19      // Mirror
        };

        SubmeshGeometry floorSubmesh;
        floorSubmesh.IndexCount = 6;
        floorSubmesh.StartIndexLocation = 0;
        floorSubmesh.BaseVertexLocation = 0;

        SubmeshGeometry wallSubmesh;
        wallSubmesh.IndexCount = 18;
        wallSubmesh.StartIndexLocation = 6;
        wallSubmesh.BaseVertexLocation = 0;

        SubmeshGeometry mirrorSubmesh;
        mirrorSubmesh.IndexCount = 6;
        mirrorSubmesh.StartIndexLocation = 24;
        mirrorSubmesh.BaseVertexLocation = 0;

        const UINT vbByteSize = (UINT)vertices.size() * sizeof(TexVertex);
        const UINT ibByteSize = (UINT)indices.size() * sizeof(std::int16_t);

        auto geo = MakeUnique<MeshGeometry>();
        geo->Name = "roomGeo";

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

        geo->DrawArgs["floor"] = floorSubmesh;
        geo->DrawArgs["wall"] = wallSubmesh;
        geo->DrawArgs["mirror"] = mirrorSubmesh;

        m_Geometries[geo->Name] = std::move(geo);
    }

    void Level_Ch11_Stencil::BuildSkullGeometry()
    {
        std::ifstream fin("Assets/Models/skull.txt");

        if (!fin)
        {
            MessageBox(0, L"Assets/Models/skull.txt not found.", 0, 0);
            return;
        }

        UINT vcount = 0;
        UINT tcount = 0;
        std::string ignore;

        fin >> ignore >> vcount;
        fin >> ignore >> tcount;
        fin >> ignore >> ignore >> ignore >> ignore;

        std::vector<TexVertex> vertices(vcount);
        for (UINT i = 0; i < vcount; ++i)
        {
            fin >> vertices[i].Pos.x >> vertices[i].Pos.y >> vertices[i].Pos.z;
            fin >> vertices[i].Normal.x >> vertices[i].Normal.y >> vertices[i].Normal.z;
            vertices[i].TexC = { 0.0f, 0.0f };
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

    void Level_Ch11_Stencil::BuildPSOs()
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
        D3D12_RENDER_TARGET_BLEND_DESC transparencyBlendDesc = {};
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

        // Mark stencil mirrors PSO
        CD3DX12_BLEND_DESC mirrorBlendState(D3D12_DEFAULT);
        mirrorBlendState.RenderTarget[0].RenderTargetWriteMask = 0;

        D3D12_DEPTH_STENCIL_DESC mirrorDSS;
        mirrorDSS.DepthEnable = true;
        mirrorDSS.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
        mirrorDSS.DepthFunc = D3D12_COMPARISON_FUNC_LESS;
        mirrorDSS.StencilEnable = true;
        mirrorDSS.StencilReadMask = 0xff;
        mirrorDSS.StencilWriteMask = 0xff;
        mirrorDSS.FrontFace.StencilFailOp = D3D12_STENCIL_OP_KEEP;
        mirrorDSS.FrontFace.StencilDepthFailOp = D3D12_STENCIL_OP_KEEP;
        mirrorDSS.FrontFace.StencilPassOp = D3D12_STENCIL_OP_REPLACE;
        mirrorDSS.FrontFace.StencilFunc = D3D12_COMPARISON_FUNC_ALWAYS;
        mirrorDSS.BackFace = mirrorDSS.FrontFace;

        D3D12_GRAPHICS_PIPELINE_STATE_DESC markMirrorsPsoDesc = opaquePsoDesc;
        markMirrorsPsoDesc.BlendState = mirrorBlendState;
        markMirrorsPsoDesc.DepthStencilState = mirrorDSS;
        ThrowIfFailed(m_App->GetDevice()->CreateGraphicsPipelineState(&markMirrorsPsoDesc, IID_PPV_ARGS(&m_PSOs["markStencilMirrors"])));

        // Draw stencil reflections PSO
        D3D12_DEPTH_STENCIL_DESC reflectionsDSS;
        reflectionsDSS.DepthEnable = true;
        reflectionsDSS.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL;
        reflectionsDSS.DepthFunc = D3D12_COMPARISON_FUNC_LESS;
        reflectionsDSS.StencilEnable = true;
        reflectionsDSS.StencilReadMask = 0xff;
        reflectionsDSS.StencilWriteMask = 0xff;
        reflectionsDSS.FrontFace.StencilFailOp = D3D12_STENCIL_OP_KEEP;
        reflectionsDSS.FrontFace.StencilDepthFailOp = D3D12_STENCIL_OP_KEEP;
        reflectionsDSS.FrontFace.StencilPassOp = D3D12_STENCIL_OP_KEEP;
        reflectionsDSS.FrontFace.StencilFunc = D3D12_COMPARISON_FUNC_EQUAL;
        reflectionsDSS.BackFace = reflectionsDSS.FrontFace;

        D3D12_GRAPHICS_PIPELINE_STATE_DESC drawReflectionsPsoDesc = opaquePsoDesc;
        drawReflectionsPsoDesc.DepthStencilState = reflectionsDSS;
        drawReflectionsPsoDesc.RasterizerState.CullMode = D3D12_CULL_MODE_BACK;
        drawReflectionsPsoDesc.RasterizerState.FrontCounterClockwise = true;
        ThrowIfFailed(m_App->GetDevice()->CreateGraphicsPipelineState(&drawReflectionsPsoDesc, IID_PPV_ARGS(&m_PSOs["drawStencilReflections"])));

        // Shadow PSO
        D3D12_DEPTH_STENCIL_DESC shadowDSS;
        shadowDSS.DepthEnable = true;
        shadowDSS.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL;
        shadowDSS.DepthFunc = D3D12_COMPARISON_FUNC_LESS;
        shadowDSS.StencilEnable = true;
        shadowDSS.StencilReadMask = 0xff;
        shadowDSS.StencilWriteMask = 0xff;
        shadowDSS.FrontFace.StencilFailOp = D3D12_STENCIL_OP_KEEP;
        shadowDSS.FrontFace.StencilDepthFailOp = D3D12_STENCIL_OP_KEEP;
        shadowDSS.FrontFace.StencilPassOp = D3D12_STENCIL_OP_INCR;
        shadowDSS.FrontFace.StencilFunc = D3D12_COMPARISON_FUNC_EQUAL;
        shadowDSS.BackFace = shadowDSS.FrontFace;

        D3D12_GRAPHICS_PIPELINE_STATE_DESC shadowPsoDesc = transparentPsoDesc;
        shadowPsoDesc.DepthStencilState = shadowDSS;
        ThrowIfFailed(m_App->GetDevice()->CreateGraphicsPipelineState(&shadowPsoDesc, IID_PPV_ARGS(&m_PSOs["shadow"])));
    }

    void Level_Ch11_Stencil::BuildFrameResources()
    {
        for (int i = 0; i < NumFrameResources; ++i)
        {
            m_FrameResources.push_back(MakeUnique<FrameResource>(
                m_App->GetDevice(), 2,
                static_cast<uint32>(m_AllRitems.size()),
                static_cast<uint32>(m_Materials.size())));
        }
    }

    void Level_Ch11_Stencil::BuildMaterials()
    {
        auto bricks = MakeUnique<Material>();
        bricks->Name = "bricks";
        bricks->MatCBIndex = 0;
        bricks->DiffuseSrvHeapIndex = 0;
        bricks->DiffuseAlbedo = XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f);
        bricks->FresnelR0 = XMFLOAT3(0.05f, 0.05f, 0.05f);
        bricks->Roughness = 0.25f;

        auto checkertile = MakeUnique<Material>();
        checkertile->Name = "checkertile";
        checkertile->MatCBIndex = 1;
        checkertile->DiffuseSrvHeapIndex = 1;
        checkertile->DiffuseAlbedo = XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f);
        checkertile->FresnelR0 = XMFLOAT3(0.07f, 0.07f, 0.07f);
        checkertile->Roughness = 0.3f;

        auto icemirror = MakeUnique<Material>();
        icemirror->Name = "icemirror";
        icemirror->MatCBIndex = 2;
        icemirror->DiffuseSrvHeapIndex = 2;
        icemirror->DiffuseAlbedo = XMFLOAT4(1.0f, 1.0f, 1.0f, 0.3f);
        icemirror->FresnelR0 = XMFLOAT3(0.1f, 0.1f, 0.1f);
        icemirror->Roughness = 0.5f;

        auto skullMat = MakeUnique<Material>();
        skullMat->Name = "skullMat";
        skullMat->MatCBIndex = 3;
        skullMat->DiffuseSrvHeapIndex = 3;
        skullMat->DiffuseAlbedo = XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f);
        skullMat->FresnelR0 = XMFLOAT3(0.05f, 0.05f, 0.05f);
        skullMat->Roughness = 0.3f;

        auto shadowMat = MakeUnique<Material>();
        shadowMat->Name = "shadowMat";
        shadowMat->MatCBIndex = 4;
        shadowMat->DiffuseSrvHeapIndex = 3;
        shadowMat->DiffuseAlbedo = XMFLOAT4(0.0f, 0.0f, 0.0f, 0.5f);
        shadowMat->FresnelR0 = XMFLOAT3(0.001f, 0.001f, 0.001f);
        shadowMat->Roughness = 0.0f;

        m_Materials["bricks"] = std::move(bricks);
        m_Materials["checkertile"] = std::move(checkertile);
        m_Materials["icemirror"] = std::move(icemirror);
        m_Materials["skullMat"] = std::move(skullMat);
        m_Materials["shadowMat"] = std::move(shadowMat);
    }

    void Level_Ch11_Stencil::BuildRenderItems()
    {
        auto floorRitem = MakeUnique<RenderItem>();
        floorRitem->World = MathHelper::Identity4x4();
        floorRitem->TexTransform = MathHelper::Identity4x4();
        floorRitem->ObjCBIndex = 0;
        floorRitem->Mat = m_Materials["checkertile"].get();
        floorRitem->Geo = m_Geometries["roomGeo"].get();
        floorRitem->PrimitiveType = D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
        floorRitem->IndexCount = floorRitem->Geo->DrawArgs["floor"].IndexCount;
        floorRitem->StartIndexLocation = floorRitem->Geo->DrawArgs["floor"].StartIndexLocation;
        floorRitem->BaseVertexLocation = floorRitem->Geo->DrawArgs["floor"].BaseVertexLocation;
        m_OpaqueRitems.push_back(floorRitem.get());
        m_AllRitems.push_back(std::move(floorRitem));

        auto wallsRitem = MakeUnique<RenderItem>();
        wallsRitem->World = MathHelper::Identity4x4();
        wallsRitem->TexTransform = MathHelper::Identity4x4();
        wallsRitem->ObjCBIndex = 1;
        wallsRitem->Mat = m_Materials["bricks"].get();
        wallsRitem->Geo = m_Geometries["roomGeo"].get();
        wallsRitem->PrimitiveType = D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
        wallsRitem->IndexCount = wallsRitem->Geo->DrawArgs["wall"].IndexCount;
        wallsRitem->StartIndexLocation = wallsRitem->Geo->DrawArgs["wall"].StartIndexLocation;
        wallsRitem->BaseVertexLocation = wallsRitem->Geo->DrawArgs["wall"].BaseVertexLocation;
        m_OpaqueRitems.push_back(wallsRitem.get());
        m_AllRitems.push_back(std::move(wallsRitem));

        // Skip skull if geometry wasn't loaded
        if (m_Geometries.find("skullGeo") != m_Geometries.end())
        {
            auto skullRitem = MakeUnique<RenderItem>();
            skullRitem->World = MathHelper::Identity4x4();
            skullRitem->TexTransform = MathHelper::Identity4x4();
            skullRitem->ObjCBIndex = 2;
            skullRitem->Mat = m_Materials["skullMat"].get();
            skullRitem->Geo = m_Geometries["skullGeo"].get();
            skullRitem->PrimitiveType = D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
            skullRitem->IndexCount = skullRitem->Geo->DrawArgs["skull"].IndexCount;
            skullRitem->StartIndexLocation = skullRitem->Geo->DrawArgs["skull"].StartIndexLocation;
            skullRitem->BaseVertexLocation = skullRitem->Geo->DrawArgs["skull"].BaseVertexLocation;
            m_SkullRitem = skullRitem.get();
            m_OpaqueRitems.push_back(skullRitem.get());
            m_AllRitems.push_back(std::move(skullRitem));

            auto reflectedSkullRitem = MakeUnique<RenderItem>();
            *reflectedSkullRitem = *m_SkullRitem;
            reflectedSkullRitem->ObjCBIndex = 3;
            m_ReflectedSkullRitem = reflectedSkullRitem.get();
            m_ReflectedRitems.push_back(reflectedSkullRitem.get());
            m_AllRitems.push_back(std::move(reflectedSkullRitem));

            auto shadowedSkullRitem = MakeUnique<RenderItem>();
            *shadowedSkullRitem = *m_SkullRitem;
            shadowedSkullRitem->ObjCBIndex = 4;
            shadowedSkullRitem->Mat = m_Materials["shadowMat"].get();
            m_ShadowedSkullRitem = shadowedSkullRitem.get();
            m_ShadowRitems.push_back(shadowedSkullRitem.get());
            m_AllRitems.push_back(std::move(shadowedSkullRitem));
        }

        auto mirrorRitem = MakeUnique<RenderItem>();
        mirrorRitem->World = MathHelper::Identity4x4();
        mirrorRitem->TexTransform = MathHelper::Identity4x4();
        mirrorRitem->ObjCBIndex = 5;
        mirrorRitem->Mat = m_Materials["icemirror"].get();
        mirrorRitem->Geo = m_Geometries["roomGeo"].get();
        mirrorRitem->PrimitiveType = D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
        mirrorRitem->IndexCount = mirrorRitem->Geo->DrawArgs["mirror"].IndexCount;
        mirrorRitem->StartIndexLocation = mirrorRitem->Geo->DrawArgs["mirror"].StartIndexLocation;
        mirrorRitem->BaseVertexLocation = mirrorRitem->Geo->DrawArgs["mirror"].BaseVertexLocation;
        m_MirrorRitems.push_back(mirrorRitem.get());
        m_TransparentRitems.push_back(mirrorRitem.get());
        m_AllRitems.push_back(std::move(mirrorRitem));
    }

    void Level_Ch11_Stencil::DrawRenderItems(ID3D12GraphicsCommandList* cmdList, const std::vector<RenderItem*>& items)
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

    std::array<const CD3DX12_STATIC_SAMPLER_DESC, 6> Level_Ch11_Stencil::GetStaticSamplers()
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
