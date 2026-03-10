//***************************************************************************************
// Level_Ch04_InitDirect3D.cpp
//***************************************************************************************

#include "Levels/Level_Ch04_InitDirect3D.hpp"
#include "Core/Application.hpp"

#ifdef HAS_IMGUI
#include <imgui.h>
#endif

namespace Framework
{
    void Level_Ch04_InitDirect3D::OnLoad(Application* app)
    {
        Level::OnLoad(app);
        
        // Chapter 4 is just about initialization - the Application class
        // already handles all the D3D12 setup. This level simply clears
        // the screen to demonstrate the initialization worked.
    }

    void Level_Ch04_InitDirect3D::OnUnload()
    {
        if (m_App)
        {
            m_App->FlushCommandQueue();
        }
        Level::OnUnload();
    }

    void Level_Ch04_InitDirect3D::OnResize(uint32 width, uint32 height)
    {
        // Nothing special needed for this simple demo
    }

    void Level_Ch04_InitDirect3D::Update(const GameTimer& timer)
    {
        // No update logic needed for this demo
    }

    void Level_Ch04_InitDirect3D::Render(const GameTimer& timer)
    {
        auto cmdListAlloc = m_App->GetCommandAllocator();
        auto cmdList = m_App->GetCommandList();
        auto cmdQueue = m_App->GetCommandQueue();

        // Reuse the memory associated with command recording
        ThrowIfFailed(cmdListAlloc->Reset());

        // A command list can be reset after it has been added to the command queue
        ThrowIfFailed(cmdList->Reset(cmdListAlloc, nullptr));

        // Set the viewport and scissor rect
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
        float clearColor[4] = { m_ClearColor.x, m_ClearColor.y, m_ClearColor.z, m_ClearColor.w };
        cmdList->ClearRenderTargetView(m_App->CurrentBackBufferView(), clearColor, 0, nullptr);
        cmdList->ClearDepthStencilView(m_App->DepthStencilView(), 
            D3D12_CLEAR_FLAG_DEPTH | D3D12_CLEAR_FLAG_STENCIL, 1.0f, 0, 0, nullptr);

        // Specify the buffers we are going to render to
        auto currentBackBufferView = m_App->CurrentBackBufferView();
        auto depthStencilView = m_App->DepthStencilView();
        cmdList->OMSetRenderTargets(1, &currentBackBufferView, true, &depthStencilView);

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

        // Present and swap buffers
        m_App->Present();

        // Flush before modifying resources
        m_App->FlushCommandQueue();
    }

    void Level_Ch04_InitDirect3D::OnGUI()
    {
#ifdef HAS_IMGUI
        ImGui::Begin("Chapter 4: Init Direct3D");
        ImGui::Text("This demo shows basic D3D12 initialization.");
        ImGui::Text("The screen is cleared to the color below.");
        ImGui::Separator();
        ImGui::ColorEdit4("Clear Color", &m_ClearColor.x);
        ImGui::End();
#endif
    }

} // namespace Framework
