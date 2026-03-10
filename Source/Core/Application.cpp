//***************************************************************************************
// Application.cpp
//***************************************************************************************

#include "Core/Application.hpp"
#include "Level/Level.hpp"
#include "Level/LevelManager.hpp"
#include <iostream>

namespace Framework
{
    Application* Application::s_Instance = nullptr;

    namespace
    {
        LRESULT CALLBACK MainWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
        {
            return Application::GetInstance()->MsgProc(hwnd, msg, wParam, lParam);
        }
    }

    Application::Application(HINSTANCE hInstance, const ApplicationConfig& config)
        : m_AppInst(hInstance)
        , m_MainWndCaption(config.Title)
        , m_ClientWidth(config.Width)
        , m_ClientHeight(config.Height)
        , m_4xMsaaState(config.Enable4xMsaa)
        , m_BackBufferFormat(config.BackBufferFormat)
        , m_DepthStencilFormat(config.DepthStencilFormat)
    {
        FW_ASSERT(s_Instance == nullptr, "Only one Application instance allowed");
        s_Instance = this;
    }

    Application::~Application()
    {
        if (m_Device != nullptr)
        {
            FlushCommandQueue();
        }
        s_Instance = nullptr;
    }

    int Application::Run()
    {
        if (!Initialize())
        {
            return -1;
        }

        m_IsRunning = true;
        MSG msg = {};
        m_Timer.Reset();

        while (m_IsRunning && msg.message != WM_QUIT)
        {
            if (PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE))
            {
                TranslateMessage(&msg);
                DispatchMessage(&msg);
            }
            else
            {
                m_Timer.Tick();

                if (!m_IsPaused)
                {
                    CalculateFrameStats();
                    
                    // Process any pending level changes before update/render
                    LevelManager::Instance().ProcessPendingLevelChange();
                    
                    Update(m_Timer);
                    Render(m_Timer);
                }
                else
                {
                    Sleep(100);
                }
            }
        }

        return static_cast<int>(msg.wParam);
    }

    void Application::Pause()
    {
        if (!m_IsPaused)
        {
            m_IsPaused = true;
            m_Timer.Stop();
        }
    }

    void Application::Resume()
    {
        if (m_IsPaused)
        {
            m_IsPaused = false;
            m_Timer.Start();
        }
    }

    bool Application::Initialize()
    {
        if (!InitMainWindow())
            return false;

        if (!InitDirect3D())
            return false;

        OnResize();
        return true;
    }

    bool Application::InitMainWindow()
    {
        WNDCLASS wc = {};
        wc.style         = CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc   = MainWndProc;
        wc.cbClsExtra    = 0;
        wc.cbWndExtra    = 0;
        wc.hInstance     = m_AppInst;
        wc.hIcon         = LoadIcon(nullptr, IDI_APPLICATION);
        wc.hCursor       = LoadCursor(nullptr, IDC_ARROW);
        wc.hbrBackground = reinterpret_cast<HBRUSH>(GetStockObject(NULL_BRUSH));
        wc.lpszMenuName  = nullptr;
        wc.lpszClassName = L"D3D12FrameworkWndClass";

        if (!RegisterClass(&wc))
        {
            MessageBox(nullptr, L"RegisterClass Failed.", nullptr, 0);
            return false;
        }

        // Compute window rectangle dimensions
        RECT R = { 0, 0, static_cast<LONG>(m_ClientWidth), static_cast<LONG>(m_ClientHeight) };
        AdjustWindowRect(&R, WS_OVERLAPPEDWINDOW, false);
        int width  = R.right - R.left;
        int height = R.bottom - R.top;

        m_MainWnd = CreateWindow(
            L"D3D12FrameworkWndClass",
            m_MainWndCaption.c_str(),
            WS_OVERLAPPEDWINDOW,
            CW_USEDEFAULT, CW_USEDEFAULT,
            width, height,
            nullptr, nullptr,
            m_AppInst, nullptr);

        if (!m_MainWnd)
        {
            MessageBox(nullptr, L"CreateWindow Failed.", nullptr, 0);
            return false;
        }

        ShowWindow(m_MainWnd, SW_SHOW);
        UpdateWindow(m_MainWnd);

        return true;
    }

    bool Application::InitDirect3D()
    {
#if defined(DEBUG) || defined(_DEBUG)
        // Enable debug layer
        {
            ComPtr<ID3D12Debug> debugController;
            if (SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(&debugController))))
            {
                debugController->EnableDebugLayer();
            }
        }
#endif

        ThrowIfFailed(CreateDXGIFactory1(IID_PPV_ARGS(&m_DxgiFactory)));

        // Try to create hardware device
        HRESULT hardwareResult = D3D12CreateDevice(
            nullptr,
            D3D_FEATURE_LEVEL_11_0,
            IID_PPV_ARGS(&m_Device));

        // Fallback to WARP device
        if (FAILED(hardwareResult))
        {
            ComPtr<IDXGIAdapter> warpAdapter;
            ThrowIfFailed(m_DxgiFactory->EnumWarpAdapter(IID_PPV_ARGS(&warpAdapter)));

            ThrowIfFailed(D3D12CreateDevice(
                warpAdapter.Get(),
                D3D_FEATURE_LEVEL_11_0,
                IID_PPV_ARGS(&m_Device)));
        }

        ThrowIfFailed(m_Device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&m_Fence)));

        m_RtvDescriptorSize = m_Device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
        m_DsvDescriptorSize = m_Device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_DSV);
        m_CbvSrvUavDescriptorSize = m_Device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);

        // Check 4X MSAA quality support
        D3D12_FEATURE_DATA_MULTISAMPLE_QUALITY_LEVELS msQualityLevels;
        msQualityLevels.Format           = m_BackBufferFormat;
        msQualityLevels.SampleCount      = 4;
        msQualityLevels.Flags            = D3D12_MULTISAMPLE_QUALITY_LEVELS_FLAG_NONE;
        msQualityLevels.NumQualityLevels = 0;
        ThrowIfFailed(m_Device->CheckFeatureSupport(
            D3D12_FEATURE_MULTISAMPLE_QUALITY_LEVELS,
            &msQualityLevels,
            sizeof(msQualityLevels)));

        m_4xMsaaQuality = msQualityLevels.NumQualityLevels;
        FW_ASSERT(m_4xMsaaQuality > 0, "Unexpected MSAA quality level.");

#ifdef _DEBUG
        LogAdapters();
#endif

        CreateCommandObjects();
        CreateSwapChain();
        CreateRtvAndDsvDescriptorHeaps();

        return true;
    }

    void Application::CreateCommandObjects()
    {
        D3D12_COMMAND_QUEUE_DESC queueDesc = {};
        queueDesc.Type  = D3D12_COMMAND_LIST_TYPE_DIRECT;
        queueDesc.Flags = D3D12_COMMAND_QUEUE_FLAG_NONE;
        ThrowIfFailed(m_Device->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&m_CommandQueue)));

        ThrowIfFailed(m_Device->CreateCommandAllocator(
            D3D12_COMMAND_LIST_TYPE_DIRECT,
            IID_PPV_ARGS(m_DirectCmdListAlloc.GetAddressOf())));

        ThrowIfFailed(m_Device->CreateCommandList(
            0,
            D3D12_COMMAND_LIST_TYPE_DIRECT,
            m_DirectCmdListAlloc.Get(),
            nullptr,
            IID_PPV_ARGS(m_CommandList.GetAddressOf())));

        // Start off in a closed state
        m_CommandList->Close();
    }

    void Application::CreateSwapChain()
    {
        m_SwapChain.Reset();

        DXGI_SWAP_CHAIN_DESC sd = {};
        sd.BufferDesc.Width                   = m_ClientWidth;
        sd.BufferDesc.Height                  = m_ClientHeight;
        sd.BufferDesc.RefreshRate.Numerator   = 60;
        sd.BufferDesc.RefreshRate.Denominator = 1;
        sd.BufferDesc.Format                  = m_BackBufferFormat;
        sd.BufferDesc.ScanlineOrdering        = DXGI_MODE_SCANLINE_ORDER_UNSPECIFIED;
        sd.BufferDesc.Scaling                 = DXGI_MODE_SCALING_UNSPECIFIED;
        sd.SampleDesc.Count                   = m_4xMsaaState ? 4 : 1;
        sd.SampleDesc.Quality                 = m_4xMsaaState ? (m_4xMsaaQuality - 1) : 0;
        sd.BufferUsage                        = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        sd.BufferCount                        = SwapChainBufferCount;
        sd.OutputWindow                       = m_MainWnd;
        sd.Windowed                           = true;
        sd.SwapEffect                         = DXGI_SWAP_EFFECT_FLIP_DISCARD;
        sd.Flags                              = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;

        ThrowIfFailed(m_DxgiFactory->CreateSwapChain(
            m_CommandQueue.Get(),
            &sd,
            m_SwapChain.GetAddressOf()));
    }

    void Application::CreateRtvAndDsvDescriptorHeaps()
    {
        D3D12_DESCRIPTOR_HEAP_DESC rtvHeapDesc = {};
        rtvHeapDesc.NumDescriptors = SwapChainBufferCount;
        rtvHeapDesc.Type           = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
        rtvHeapDesc.Flags          = D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
        rtvHeapDesc.NodeMask       = 0;
        ThrowIfFailed(m_Device->CreateDescriptorHeap(&rtvHeapDesc, IID_PPV_ARGS(m_RtvHeap.GetAddressOf())));

        D3D12_DESCRIPTOR_HEAP_DESC dsvHeapDesc = {};
        dsvHeapDesc.NumDescriptors = 1;
        dsvHeapDesc.Type           = D3D12_DESCRIPTOR_HEAP_TYPE_DSV;
        dsvHeapDesc.Flags          = D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
        dsvHeapDesc.NodeMask       = 0;
        ThrowIfFailed(m_Device->CreateDescriptorHeap(&dsvHeapDesc, IID_PPV_ARGS(m_DsvHeap.GetAddressOf())));
    }

    void Application::OnResize()
    {
        FW_ASSERT(m_Device, "Device is null");
        FW_ASSERT(m_SwapChain, "SwapChain is null");
        FW_ASSERT(m_DirectCmdListAlloc, "CommandAllocator is null");

        FlushCommandQueue();

        ThrowIfFailed(m_CommandList->Reset(m_DirectCmdListAlloc.Get(), nullptr));

        // Release previous resources
        for (int i = 0; i < SwapChainBufferCount; ++i)
            m_SwapChainBuffer[i].Reset();
        m_DepthStencilBuffer.Reset();

        // Resize swap chain
        ThrowIfFailed(m_SwapChain->ResizeBuffers(
            SwapChainBufferCount,
            m_ClientWidth, m_ClientHeight,
            m_BackBufferFormat,
            DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH));

        m_CurrBackBuffer = 0;

        // Create RTVs
        CD3DX12_CPU_DESCRIPTOR_HANDLE rtvHeapHandle(m_RtvHeap->GetCPUDescriptorHandleForHeapStart());
        for (UINT i = 0; i < SwapChainBufferCount; ++i)
        {
            ThrowIfFailed(m_SwapChain->GetBuffer(i, IID_PPV_ARGS(&m_SwapChainBuffer[i])));
            m_Device->CreateRenderTargetView(m_SwapChainBuffer[i].Get(), nullptr, rtvHeapHandle);
            rtvHeapHandle.Offset(1, m_RtvDescriptorSize);
        }

        // Create depth/stencil buffer and view
        D3D12_RESOURCE_DESC depthStencilDesc = {};
        depthStencilDesc.Dimension        = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        depthStencilDesc.Alignment        = 0;
        depthStencilDesc.Width            = m_ClientWidth;
        depthStencilDesc.Height           = m_ClientHeight;
        depthStencilDesc.DepthOrArraySize = 1;
        depthStencilDesc.MipLevels        = 1;
        depthStencilDesc.Format           = DXGI_FORMAT_R24G8_TYPELESS;
        depthStencilDesc.SampleDesc.Count = m_4xMsaaState ? 4 : 1;
        depthStencilDesc.SampleDesc.Quality = m_4xMsaaState ? (m_4xMsaaQuality - 1) : 0;
        depthStencilDesc.Layout           = D3D12_TEXTURE_LAYOUT_UNKNOWN;
        depthStencilDesc.Flags            = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;

        D3D12_CLEAR_VALUE optClear = {};
        optClear.Format               = m_DepthStencilFormat;
        optClear.DepthStencil.Depth   = 1.0f;
        optClear.DepthStencil.Stencil = 0;

        auto heapProps = CD3DX12_HEAP_PROPERTIES(D3D12_HEAP_TYPE_DEFAULT);
        ThrowIfFailed(m_Device->CreateCommittedResource(
            &heapProps,
            D3D12_HEAP_FLAG_NONE,
            &depthStencilDesc,
            D3D12_RESOURCE_STATE_COMMON,
            &optClear,
            IID_PPV_ARGS(m_DepthStencilBuffer.GetAddressOf())));

        // Create DSV
        D3D12_DEPTH_STENCIL_VIEW_DESC dsvDesc = {};
        dsvDesc.Flags              = D3D12_DSV_FLAG_NONE;
        dsvDesc.ViewDimension      = D3D12_DSV_DIMENSION_TEXTURE2D;
        dsvDesc.Format             = m_DepthStencilFormat;
        dsvDesc.Texture2D.MipSlice = 0;
        m_Device->CreateDepthStencilView(m_DepthStencilBuffer.Get(), &dsvDesc, DepthStencilView());

        // Transition depth buffer to depth write state
        auto barrier = CD3DX12_RESOURCE_BARRIER::Transition(
            m_DepthStencilBuffer.Get(),
            D3D12_RESOURCE_STATE_COMMON,
            D3D12_RESOURCE_STATE_DEPTH_WRITE);
        m_CommandList->ResourceBarrier(1, &barrier);

        // Execute resize commands
        ThrowIfFailed(m_CommandList->Close());
        ID3D12CommandList* cmdsLists[] = { m_CommandList.Get() };
        m_CommandQueue->ExecuteCommandLists(_countof(cmdsLists), cmdsLists);

        FlushCommandQueue();

        // Update viewport and scissor
        m_ScreenViewport.TopLeftX = 0;
        m_ScreenViewport.TopLeftY = 0;
        m_ScreenViewport.Width    = static_cast<float>(m_ClientWidth);
        m_ScreenViewport.Height   = static_cast<float>(m_ClientHeight);
        m_ScreenViewport.MinDepth = 0.0f;
        m_ScreenViewport.MaxDepth = 1.0f;

        m_ScissorRect = { 0, 0, static_cast<LONG>(m_ClientWidth), static_cast<LONG>(m_ClientHeight) };

        // Notify active level
        Level* activeLevel = LevelManager::Instance().GetActiveLevel();
        if (activeLevel)
        {
            activeLevel->OnResize(m_ClientWidth, m_ClientHeight);
        }
    }

    void Application::Update(const GameTimer& timer)
    {
        Level* activeLevel = LevelManager::Instance().GetActiveLevel();
        if (activeLevel)
        {
            try
            {
                activeLevel->Update(timer);
            }
            catch (DxException& e)
            {
                std::wcerr << L"[Update] DxException: " << e.ToString() << std::endl;
                throw;
            }
            catch (std::exception& e)
            {
                std::cerr << "[Update] Exception: " << e.what() << std::endl;
                throw;
            }
        }
    }

    void Application::Render(const GameTimer& timer)
    {
        Level* activeLevel = LevelManager::Instance().GetActiveLevel();
        if (activeLevel)
        {
            try
            {
                activeLevel->Render(timer);
            }
            catch (DxException& e)
            {
                std::wcerr << L"[Render] DxException: " << e.ToString() << std::endl;
                throw;
            }
            catch (std::exception& e)
            {
                std::cerr << "[Render] Exception: " << e.what() << std::endl;
                throw;
            }
        }
    }

    void Application::FlushCommandQueue()
    {
        m_CurrentFence++;

        ThrowIfFailed(m_CommandQueue->Signal(m_Fence.Get(), m_CurrentFence));

        if (m_Fence->GetCompletedValue() < m_CurrentFence)
        {
            HANDLE eventHandle = CreateEventEx(nullptr, nullptr, false, EVENT_ALL_ACCESS);

            ThrowIfFailed(m_Fence->SetEventOnCompletion(m_CurrentFence, eventHandle));

            WaitForSingleObject(eventHandle, INFINITE);
            CloseHandle(eventHandle);
        }
    }

    void Application::Present()
    {
        // Present the frame
        ThrowIfFailed(m_SwapChain->Present(0, 0));
        
        // Swap to next back buffer
        m_CurrBackBuffer = (m_CurrBackBuffer + 1) % SwapChainBufferCount;
    }

    ID3D12Resource* Application::CurrentBackBuffer() const
    {
        return m_SwapChainBuffer[m_CurrBackBuffer].Get();
    }

    D3D12_CPU_DESCRIPTOR_HANDLE Application::CurrentBackBufferView() const
    {
        return CD3DX12_CPU_DESCRIPTOR_HANDLE(
            m_RtvHeap->GetCPUDescriptorHandleForHeapStart(),
            m_CurrBackBuffer,
            m_RtvDescriptorSize);
    }

    D3D12_CPU_DESCRIPTOR_HANDLE Application::DepthStencilView() const
    {
        return m_DsvHeap->GetCPUDescriptorHandleForHeapStart();
    }

    void Application::CalculateFrameStats()
    {
        static int frameCnt = 0;
        static float timeElapsed = 0.0f;

        frameCnt++;

        if ((m_Timer.TotalTime() - timeElapsed) >= 1.0f)
        {
            float fps  = static_cast<float>(frameCnt);
            float mspf = 1000.0f / fps;

            std::wstring fpsStr  = std::to_wstring(fps);
            std::wstring mspfStr = std::to_wstring(mspf);

            std::wstring windowText = m_MainWndCaption +
                L"    fps: " + fpsStr +
                L"   mspf: " + mspfStr;

            SetWindowText(m_MainWnd, windowText.c_str());

            frameCnt = 0;
            timeElapsed += 1.0f;
        }
    }

    LRESULT Application::MsgProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
    {
        Level* activeLevel = LevelManager::Instance().GetActiveLevel();

        switch (msg)
        {
        case WM_ACTIVATE:
            if (LOWORD(wParam) == WA_INACTIVE)
            {
                Pause();
            }
            else
            {
                Resume();
            }
            return 0;

        case WM_SIZE:
            m_ClientWidth  = LOWORD(lParam);
            m_ClientHeight = HIWORD(lParam);
            if (m_Device)
            {
                if (wParam == SIZE_MINIMIZED)
                {
                    Pause();
                    m_IsMinimized = true;
                    m_IsMaximized = false;
                }
                else if (wParam == SIZE_MAXIMIZED)
                {
                    Resume();
                    m_IsMinimized = false;
                    m_IsMaximized = true;
                    OnResize();
                }
                else if (wParam == SIZE_RESTORED)
                {
                    if (m_IsMinimized)
                    {
                        Resume();
                        m_IsMinimized = false;
                        OnResize();
                    }
                    else if (m_IsMaximized)
                    {
                        Resume();
                        m_IsMaximized = false;
                        OnResize();
                    }
                    else if (m_IsResizing)
                    {
                        // Don't resize while dragging
                    }
                    else
                    {
                        OnResize();
                    }
                }
            }
            return 0;

        case WM_ENTERSIZEMOVE:
            Pause();
            m_IsResizing = true;
            return 0;

        case WM_EXITSIZEMOVE:
            Resume();
            m_IsResizing = false;
            OnResize();
            return 0;

        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;

        case WM_MENUCHAR:
            return MAKELRESULT(0, MNC_CLOSE);

        case WM_GETMINMAXINFO:
            reinterpret_cast<MINMAXINFO*>(lParam)->ptMinTrackSize.x = 200;
            reinterpret_cast<MINMAXINFO*>(lParam)->ptMinTrackSize.y = 200;
            return 0;

        case WM_LBUTTONDOWN:
        case WM_MBUTTONDOWN:
        case WM_RBUTTONDOWN:
            OnMouseDown(wParam, GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
            if (activeLevel)
                activeLevel->OnMouseDown(wParam, GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
            return 0;

        case WM_LBUTTONUP:
        case WM_MBUTTONUP:
        case WM_RBUTTONUP:
            OnMouseUp(wParam, GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
            if (activeLevel)
                activeLevel->OnMouseUp(wParam, GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
            return 0;

        case WM_MOUSEMOVE:
            OnMouseMove(wParam, GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
            if (activeLevel)
                activeLevel->OnMouseMove(wParam, GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
            return 0;

        case WM_KEYUP:
            if (wParam == VK_ESCAPE)
            {
                PostQuitMessage(0);
            }
            else if (wParam == VK_LEFT)
            {
                // Request switch to previous level (will be processed in main loop)
                LevelManager::Instance().RequestPrevLevel();
            }
            else if (wParam == VK_RIGHT)
            {
                // Request switch to next level (will be processed in main loop)
                LevelManager::Instance().RequestNextLevel();
            }
            if (activeLevel)
                activeLevel->OnKeyUp(wParam);
            return 0;

        case WM_KEYDOWN:
            if (activeLevel)
                activeLevel->OnKeyDown(wParam);
            return 0;
        }

        return DefWindowProc(hwnd, msg, wParam, lParam);
    }

    void Application::OnMouseDown(WPARAM btnState, int x, int y)
    {
        SetCapture(m_MainWnd);
    }

    void Application::OnMouseUp(WPARAM btnState, int x, int y)
    {
        ReleaseCapture();
    }

    void Application::OnMouseMove(WPARAM btnState, int x, int y)
    {
        // Base implementation does nothing
    }

    void Application::LogAdapters()
    {
        UINT i = 0;
        IDXGIAdapter* adapter = nullptr;
        std::vector<IDXGIAdapter*> adapterList;
        while (m_DxgiFactory->EnumAdapters(i, &adapter) != DXGI_ERROR_NOT_FOUND)
        {
            DXGI_ADAPTER_DESC desc;
            adapter->GetDesc(&desc);

            std::wstring text = L"***Adapter: ";
            text += desc.Description;
            text += L"\n";

            OutputDebugString(text.c_str());

            adapterList.push_back(adapter);
            ++i;
        }

        for (size_t i = 0; i < adapterList.size(); ++i)
        {
            LogAdapterOutputs(adapterList[i]);
            adapterList[i]->Release();
        }
    }

    void Application::LogAdapterOutputs(IDXGIAdapter* adapter)
    {
        UINT i = 0;
        IDXGIOutput* output = nullptr;
        while (adapter->EnumOutputs(i, &output) != DXGI_ERROR_NOT_FOUND)
        {
            DXGI_OUTPUT_DESC desc;
            output->GetDesc(&desc);

            std::wstring text = L"***Output: ";
            text += desc.DeviceName;
            text += L"\n";
            OutputDebugString(text.c_str());

            LogOutputDisplayModes(output, m_BackBufferFormat);

            output->Release();
            ++i;
        }
    }

    void Application::LogOutputDisplayModes(IDXGIOutput* output, DXGI_FORMAT format)
    {
        UINT count = 0;
        UINT flags = 0;

        output->GetDisplayModeList(format, flags, &count, nullptr);

        std::vector<DXGI_MODE_DESC> modeList(count);
        output->GetDisplayModeList(format, flags, &count, &modeList[0]);

        for (auto& x : modeList)
        {
            UINT n = x.RefreshRate.Numerator;
            UINT d = x.RefreshRate.Denominator;
            std::wstring text =
                L"Width = " + std::to_wstring(x.Width) + L" " +
                L"Height = " + std::to_wstring(x.Height) + L" " +
                L"Refresh = " + std::to_wstring(n) + L"/" + std::to_wstring(d) +
                L"\n";

            OutputDebugString(text.c_str());
        }
    }

} // namespace Framework
