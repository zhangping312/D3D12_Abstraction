//***************************************************************************************
// Level_Ch06_Box.cpp
//***************************************************************************************

#include "Levels/Level_Ch06_Box.hpp"
#include "Core/Application.hpp"

#ifdef HAS_IMGUI
#include <imgui.h>
#endif

using namespace DirectX;

namespace Framework
{
    void Level_Ch06_Box::OnLoad(Application* app)
    {
        Level::OnLoad(app);

        // Reset the command list to prep for initialization commands
        ThrowIfFailed(app->GetCommandList()->Reset(app->GetCommandAllocator(), nullptr));

        BuildDescriptorHeaps();
        BuildConstantBuffers();
        BuildRootSignature();
        BuildShadersAndInputLayout();
        BuildBoxGeometry();
        BuildPSO();

        // Execute the initialization commands
        ThrowIfFailed(app->GetCommandList()->Close());
        ID3D12CommandList* cmdsLists[] = { app->GetCommandList() };
        app->GetCommandQueue()->ExecuteCommandLists(_countof(cmdsLists), cmdsLists);

        // Wait until initialization is complete
        app->FlushCommandQueue();
    }

    void Level_Ch06_Box::OnUnload()
    {
        if (m_App)
        {
            m_App->FlushCommandQueue();
        }

        m_PSO.Reset();
        m_BoxGeo.reset();
        m_ObjectCB.reset();
        m_CbvHeap.Reset();
        m_RootSignature.Reset();
        m_VsByteCode.Reset();
        m_PsByteCode.Reset();

        Level::OnUnload();
    }

    void Level_Ch06_Box::OnResize(uint32 width, uint32 height)
    {
        // Update the aspect ratio and recompute the projection matrix
        XMMATRIX P = XMMatrixPerspectiveFovLH(0.25f * MathHelper::Pi, m_App->GetAspectRatio(), 1.0f, 1000.0f);
        XMStoreFloat4x4(&m_Proj, P);
    }

    void Level_Ch06_Box::Update(const GameTimer& timer)
    {
        // Convert Spherical to Cartesian coordinates
        float x = m_Radius * sinf(m_Phi) * cosf(m_Theta);
        float z = m_Radius * sinf(m_Phi) * sinf(m_Theta);
        float y = m_Radius * cosf(m_Phi);

        // Build the view matrix
        XMVECTOR pos    = XMVectorSet(x, y, z, 1.0f);
        XMVECTOR target = XMVectorZero();
        XMVECTOR up     = XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);

        XMMATRIX view = XMMatrixLookAtLH(pos, target, up);
        XMStoreFloat4x4(&m_View, view);

        XMMATRIX world = XMLoadFloat4x4(&m_World);
        XMMATRIX proj  = XMLoadFloat4x4(&m_Proj);
        XMMATRIX worldViewProj = world * view * proj;

        // Update the constant buffer with the latest worldViewProj matrix
        ObjectConstants objConstants;
        XMStoreFloat4x4(&objConstants.WorldViewProj, XMMatrixTranspose(worldViewProj));
        m_ObjectCB->CopyData(0, objConstants);
    }

    void Level_Ch06_Box::Render(const GameTimer& timer)
    {
        auto cmdListAlloc = m_App->GetCommandAllocator();
        auto cmdList = m_App->GetCommandList();
        auto cmdQueue = m_App->GetCommandQueue();

        // Reuse the memory associated with command recording
        ThrowIfFailed(cmdListAlloc->Reset());

        // A command list can be reset after it has been added to the command queue
        ThrowIfFailed(cmdList->Reset(cmdListAlloc, m_PSO.Get()));

        auto viewport = m_App->GetScreenViewport();
        auto scissorRect = m_App->GetScissorRect();
        cmdList->RSSetViewports(1, &viewport);
        cmdList->RSSetScissorRects(1, &scissorRect);

        // Indicate a state transition on the resource usage
        auto barrier = CD3DX12_RESOURCE_BARRIER::Transition(
            m_App->CurrentBackBuffer(),
            D3D12_RESOURCE_STATE_PRESENT,
            D3D12_RESOURCE_STATE_RENDER_TARGET);
        cmdList->ResourceBarrier(1, &barrier);

        // Clear the back buffer and depth buffer
        cmdList->ClearRenderTargetView(m_App->CurrentBackBufferView(), Colors::LightSteelBlue, 0, nullptr);
        cmdList->ClearDepthStencilView(m_App->DepthStencilView(), 
            D3D12_CLEAR_FLAG_DEPTH | D3D12_CLEAR_FLAG_STENCIL, 1.0f, 0, 0, nullptr);

        // Specify the buffers we are going to render to
        auto currentBackBufferView = m_App->CurrentBackBufferView();
        auto depthStencilView = m_App->DepthStencilView();
        cmdList->OMSetRenderTargets(1, &currentBackBufferView, true, &depthStencilView);

        ID3D12DescriptorHeap* descriptorHeaps[] = { m_CbvHeap.Get() };
        cmdList->SetDescriptorHeaps(_countof(descriptorHeaps), descriptorHeaps);

        cmdList->SetGraphicsRootSignature(m_RootSignature.Get());

        auto vbv = m_BoxGeo->VertexBufferView();
        auto ibv = m_BoxGeo->IndexBufferView();
        cmdList->IASetVertexBuffers(0, 1, &vbv);
        cmdList->IASetIndexBuffer(&ibv);
        cmdList->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

        cmdList->SetGraphicsRootDescriptorTable(0, m_CbvHeap->GetGPUDescriptorHandleForHeapStart());

        cmdList->DrawIndexedInstanced(
            m_BoxGeo->DrawArgs["box"].IndexCount,
            1, 0, 0, 0);

        // Indicate a state transition on the resource usage
        barrier = CD3DX12_RESOURCE_BARRIER::Transition(
            m_App->CurrentBackBuffer(),
            D3D12_RESOURCE_STATE_RENDER_TARGET,
            D3D12_RESOURCE_STATE_PRESENT);
        cmdList->ResourceBarrier(1, &barrier);

        // Done recording commands
        ThrowIfFailed(cmdList->Close());

        // Add the command list to the queue for execution
        ID3D12CommandList* cmdsLists[] = { cmdList };
        cmdQueue->ExecuteCommandLists(_countof(cmdsLists), cmdsLists);

        // Swap the back and front buffers
        m_App->Present();

        // Flush before modifying resources
        m_App->FlushCommandQueue();
    }

    void Level_Ch06_Box::OnGUI()
    {
#ifdef HAS_IMGUI
        ImGui::Begin("Chapter 6: Box Demo");
        ImGui::Text("Controls:");
        ImGui::BulletText("Left mouse: Rotate camera");
        ImGui::BulletText("Right mouse: Zoom in/out");
        ImGui::Separator();
        ImGui::SliderFloat("Theta", &m_Theta, 0.0f, XM_2PI);
        ImGui::SliderFloat("Phi", &m_Phi, 0.1f, MathHelper::Pi - 0.1f);
        ImGui::SliderFloat("Radius", &m_Radius, 3.0f, 15.0f);
        ImGui::End();
#endif
    }

    void Level_Ch06_Box::OnMouseDown(WPARAM btnState, int x, int y)
    {
        m_LastMousePos.x = x;
        m_LastMousePos.y = y;
    }

    void Level_Ch06_Box::OnMouseUp(WPARAM btnState, int x, int y)
    {
        // Nothing needed
    }

    void Level_Ch06_Box::OnMouseMove(WPARAM btnState, int x, int y)
    {
        if ((btnState & MK_LBUTTON) != 0)
        {
            // Make each pixel correspond to a quarter of a degree
            float dx = XMConvertToRadians(0.25f * static_cast<float>(x - m_LastMousePos.x));
            float dy = XMConvertToRadians(0.25f * static_cast<float>(y - m_LastMousePos.y));

            // Update angles based on input to orbit camera around box
            m_Theta += dx;
            m_Phi += dy;

            // Restrict the angle mPhi
            m_Phi = MathHelper::Clamp(m_Phi, 0.1f, MathHelper::Pi - 0.1f);
        }
        else if ((btnState & MK_RBUTTON) != 0)
        {
            // Make each pixel correspond to 0.005 unit in the scene
            float dx = 0.005f * static_cast<float>(x - m_LastMousePos.x);
            float dy = 0.005f * static_cast<float>(y - m_LastMousePos.y);

            // Update the camera radius based on input
            m_Radius += dx - dy;

            // Restrict the radius
            m_Radius = MathHelper::Clamp(m_Radius, 3.0f, 15.0f);
        }

        m_LastMousePos.x = x;
        m_LastMousePos.y = y;
    }

    void Level_Ch06_Box::BuildDescriptorHeaps()
    {
        D3D12_DESCRIPTOR_HEAP_DESC cbvHeapDesc = {};
        cbvHeapDesc.NumDescriptors = 1;
        cbvHeapDesc.Type           = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
        cbvHeapDesc.Flags          = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
        cbvHeapDesc.NodeMask       = 0;
        ThrowIfFailed(m_App->GetDevice()->CreateDescriptorHeap(&cbvHeapDesc, IID_PPV_ARGS(&m_CbvHeap)));
    }

    void Level_Ch06_Box::BuildConstantBuffers()
    {
        m_ObjectCB = MakeUnique<UploadBuffer<ObjectConstants>>(m_App->GetDevice(), 1, true);

        UINT objCBByteSize = D3DUtil::CalcConstantBufferByteSize(sizeof(ObjectConstants));

        D3D12_GPU_VIRTUAL_ADDRESS cbAddress = m_ObjectCB->Resource()->GetGPUVirtualAddress();

        D3D12_CONSTANT_BUFFER_VIEW_DESC cbvDesc = {};
        cbvDesc.BufferLocation = cbAddress;
        cbvDesc.SizeInBytes    = objCBByteSize;

        m_App->GetDevice()->CreateConstantBufferView(&cbvDesc, m_CbvHeap->GetCPUDescriptorHandleForHeapStart());
    }

    void Level_Ch06_Box::BuildRootSignature()
    {
        CD3DX12_ROOT_PARAMETER slotRootParameter[1];

        // Create a single descriptor table of CBVs
        CD3DX12_DESCRIPTOR_RANGE cbvTable;
        cbvTable.Init(D3D12_DESCRIPTOR_RANGE_TYPE_CBV, 1, 0);
        slotRootParameter[0].InitAsDescriptorTable(1, &cbvTable);

        // A root signature is an array of root parameters
        CD3DX12_ROOT_SIGNATURE_DESC rootSigDesc(1, slotRootParameter, 0, nullptr,
            D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT);

        // Create a root signature with a single slot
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

    void Level_Ch06_Box::BuildShadersAndInputLayout()
    {
        m_VsByteCode = D3DUtil::CompileShader(L"Assets/Shaders/color.hlsl", nullptr, "VS", "vs_5_0");
        m_PsByteCode = D3DUtil::CompileShader(L"Assets/Shaders/color.hlsl", nullptr, "PS", "ps_5_0");

        m_InputLayout =
        {
            { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
            { "COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 12, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 }
        };
    }

    void Level_Ch06_Box::BuildBoxGeometry()
    {
        std::array<Vertex, 8> vertices =
        {
            Vertex({ XMFLOAT3(-1.0f, -1.0f, -1.0f), XMFLOAT4(Colors::White) }),
            Vertex({ XMFLOAT3(-1.0f, +1.0f, -1.0f), XMFLOAT4(Colors::Black) }),
            Vertex({ XMFLOAT3(+1.0f, +1.0f, -1.0f), XMFLOAT4(Colors::Red) }),
            Vertex({ XMFLOAT3(+1.0f, -1.0f, -1.0f), XMFLOAT4(Colors::Green) }),
            Vertex({ XMFLOAT3(-1.0f, -1.0f, +1.0f), XMFLOAT4(Colors::Blue) }),
            Vertex({ XMFLOAT3(-1.0f, +1.0f, +1.0f), XMFLOAT4(Colors::Yellow) }),
            Vertex({ XMFLOAT3(+1.0f, +1.0f, +1.0f), XMFLOAT4(Colors::Cyan) }),
            Vertex({ XMFLOAT3(+1.0f, -1.0f, +1.0f), XMFLOAT4(Colors::Magenta) })
        };

        std::array<std::uint16_t, 36> indices =
        {
            // front face
            0, 1, 2,
            0, 2, 3,
            // back face
            4, 6, 5,
            4, 7, 6,
            // left face
            4, 5, 1,
            4, 1, 0,
            // right face
            3, 2, 6,
            3, 6, 7,
            // top face
            1, 5, 6,
            1, 6, 2,
            // bottom face
            4, 0, 3,
            4, 3, 7
        };

        const UINT vbByteSize = static_cast<UINT>(vertices.size()) * sizeof(Vertex);
        const UINT ibByteSize = static_cast<UINT>(indices.size()) * sizeof(std::uint16_t);

        m_BoxGeo = MakeUnique<MeshGeometry>();
        m_BoxGeo->Name = "boxGeo";

        ThrowIfFailed(D3DCreateBlob(vbByteSize, &m_BoxGeo->VertexBufferCPU));
        CopyMemory(m_BoxGeo->VertexBufferCPU->GetBufferPointer(), vertices.data(), vbByteSize);

        ThrowIfFailed(D3DCreateBlob(ibByteSize, &m_BoxGeo->IndexBufferCPU));
        CopyMemory(m_BoxGeo->IndexBufferCPU->GetBufferPointer(), indices.data(), ibByteSize);

        m_BoxGeo->VertexBufferGPU = D3DUtil::CreateDefaultBuffer(m_App->GetDevice(),
            m_App->GetCommandList(), vertices.data(), vbByteSize, m_BoxGeo->VertexBufferUploader);

        m_BoxGeo->IndexBufferGPU = D3DUtil::CreateDefaultBuffer(m_App->GetDevice(),
            m_App->GetCommandList(), indices.data(), ibByteSize, m_BoxGeo->IndexBufferUploader);

        m_BoxGeo->VertexByteStride     = sizeof(Vertex);
        m_BoxGeo->VertexBufferByteSize = vbByteSize;
        m_BoxGeo->IndexFormat          = DXGI_FORMAT_R16_UINT;
        m_BoxGeo->IndexBufferByteSize  = ibByteSize;

        SubmeshGeometry submesh;
        submesh.IndexCount         = static_cast<UINT>(indices.size());
        submesh.StartIndexLocation = 0;
        submesh.BaseVertexLocation = 0;

        m_BoxGeo->DrawArgs["box"] = submesh;
    }

    void Level_Ch06_Box::BuildPSO()
    {
        D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc = {};
        psoDesc.InputLayout    = { m_InputLayout.data(), static_cast<UINT>(m_InputLayout.size()) };
        psoDesc.pRootSignature = m_RootSignature.Get();
        psoDesc.VS = { reinterpret_cast<BYTE*>(m_VsByteCode->GetBufferPointer()), m_VsByteCode->GetBufferSize() };
        psoDesc.PS = { reinterpret_cast<BYTE*>(m_PsByteCode->GetBufferPointer()), m_PsByteCode->GetBufferSize() };
        psoDesc.RasterizerState   = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);
        psoDesc.BlendState        = CD3DX12_BLEND_DESC(D3D12_DEFAULT);
        psoDesc.DepthStencilState = CD3DX12_DEPTH_STENCIL_DESC(D3D12_DEFAULT);
        psoDesc.SampleMask        = UINT_MAX;
        psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        psoDesc.NumRenderTargets = 1;
        psoDesc.RTVFormats[0]    = m_App->GetBackBufferFormat();
        psoDesc.SampleDesc.Count = m_App->Get4xMsaaState() ? 4 : 1;
        psoDesc.SampleDesc.Quality = m_App->Get4xMsaaState() ? (m_App->Get4xMsaaQuality() - 1) : 0;
        psoDesc.DSVFormat = m_App->GetDepthStencilFormat();

        ThrowIfFailed(m_App->GetDevice()->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&m_PSO)));
    }

} // namespace Framework
