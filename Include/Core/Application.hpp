//***************************************************************************************
// Application.hpp
// 
// Main application class that manages window, D3D12 device, and game loop.
//***************************************************************************************

#pragma once

#include "Prerequisites.hpp"
#include "Exception.hpp"
#include "GameTimer.hpp"
#include "Graphics/D3D12Helpers.hpp"

namespace Framework
{
    // Forward declarations
    class Level;

    //=============================================================================
    // ApplicationConfig - Configuration for application initialization
    //=============================================================================
    struct ApplicationConfig
    {
        std::wstring Title          = L"D3D12 Framework";
        uint32       Width          = 1280;
        uint32       Height         = 720;
        bool         EnableVSync    = true;
        bool         Enable4xMsaa   = false;
        bool         Windowed       = true;
        DXGI_FORMAT  BackBufferFormat   = DXGI_FORMAT_R8G8B8A8_UNORM;
        DXGI_FORMAT  DepthStencilFormat = DXGI_FORMAT_D24_UNORM_S8_UINT;
    };

    //=============================================================================
    // Application - Main application class
    //=============================================================================
    class Application
    {
    public:
        Application(HINSTANCE hInstance, const ApplicationConfig& config = {});
        virtual ~Application();

        FW_NONCOPYABLE(Application)

        // Singleton access
        static Application* GetInstance() { return s_Instance; }

        // Main application entry point
        int Run();

        // Application control
        void Quit() { m_IsRunning = false; }
        void Pause();
        void Resume();

        //-------------------------------------------------------------------------
        // Window Accessors
        //-------------------------------------------------------------------------
        HWND     GetMainWnd() const { return m_MainWnd; }
        uint32   GetClientWidth() const { return m_ClientWidth; }
        uint32   GetClientHeight() const { return m_ClientHeight; }
        float    GetAspectRatio() const { return static_cast<float>(m_ClientWidth) / m_ClientHeight; }

        //-------------------------------------------------------------------------
        // D3D12 Accessors
        //-------------------------------------------------------------------------
        ID3D12Device*              GetDevice() const { return m_Device.Get(); }
        ID3D12GraphicsCommandList* GetCommandList() const { return m_CommandList.Get(); }
        ID3D12CommandQueue*        GetCommandQueue() const { return m_CommandQueue.Get(); }
        ID3D12CommandAllocator*    GetCommandAllocator() const { return m_DirectCmdListAlloc.Get(); }
        IDXGISwapChain*            GetSwapChain() const { return m_SwapChain.Get(); }

        ID3D12Resource* CurrentBackBuffer() const;
        D3D12_CPU_DESCRIPTOR_HANDLE CurrentBackBufferView() const;
        D3D12_CPU_DESCRIPTOR_HANDLE DepthStencilView() const;

        const D3D12_VIEWPORT& GetScreenViewport() const { return m_ScreenViewport; }
        const D3D12_RECT&     GetScissorRect() const { return m_ScissorRect; }

        DXGI_FORMAT GetBackBufferFormat() const { return m_BackBufferFormat; }
        DXGI_FORMAT GetDepthStencilFormat() const { return m_DepthStencilFormat; }

        uint32 GetRtvDescriptorSize() const { return m_RtvDescriptorSize; }
        uint32 GetDsvDescriptorSize() const { return m_DsvDescriptorSize; }
        uint32 GetCbvSrvUavDescriptorSize() const { return m_CbvSrvUavDescriptorSize; }

        bool Get4xMsaaState() const { return m_4xMsaaState; }
        uint32 Get4xMsaaQuality() const { return m_4xMsaaQuality; }

        ID3D12Fence* GetFence() const { return m_Fence.Get(); }
        uint64& GetCurrentFence() { return m_CurrentFence; }

        //-------------------------------------------------------------------------
        // Timer Access
        //-------------------------------------------------------------------------
        const GameTimer& GetTimer() const { return m_Timer; }

        //-------------------------------------------------------------------------
        // GPU Synchronization
        //-------------------------------------------------------------------------
        void FlushCommandQueue();

        //-------------------------------------------------------------------------
        // Present & Buffer Management
        //-------------------------------------------------------------------------
        void Present();
        void SwapBuffers() { m_CurrBackBuffer = (m_CurrBackBuffer + 1) % SwapChainBufferCount; }

        //-------------------------------------------------------------------------
        // Message Processing
        //-------------------------------------------------------------------------
        virtual LRESULT MsgProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

    protected:
        //-------------------------------------------------------------------------
        // Initialization
        //-------------------------------------------------------------------------
        bool Initialize();
        bool InitMainWindow();
        bool InitDirect3D();
        
        virtual void CreateRtvAndDsvDescriptorHeaps();
        virtual void OnResize();

        //-------------------------------------------------------------------------
        // Frame Methods
        //-------------------------------------------------------------------------
        virtual void Update(const GameTimer& timer);
        virtual void Render(const GameTimer& timer);

        //-------------------------------------------------------------------------
        // Input Handling
        //-------------------------------------------------------------------------
        virtual void OnMouseDown(WPARAM btnState, int x, int y);
        virtual void OnMouseUp(WPARAM btnState, int x, int y);
        virtual void OnMouseMove(WPARAM btnState, int x, int y);

        //-------------------------------------------------------------------------
        // Utility
        //-------------------------------------------------------------------------
        void CreateCommandObjects();
        void CreateSwapChain();
        void CalculateFrameStats();

        void LogAdapters();
        void LogAdapterOutputs(IDXGIAdapter* adapter);
        void LogOutputDisplayModes(IDXGIOutput* output, DXGI_FORMAT format);

    protected:
        static Application* s_Instance;

        // Window state
        HINSTANCE    m_AppInst     = nullptr;
        HWND         m_MainWnd     = nullptr;
        std::wstring m_MainWndCaption;
        uint32       m_ClientWidth  = 1280;
        uint32       m_ClientHeight = 720;

        // Application state
        bool m_IsRunning   = false;
        bool m_IsPaused    = false;
        bool m_IsMinimized = false;
        bool m_IsMaximized = false;
        bool m_IsResizing  = false;
        bool m_Fullscreen  = false;

        // MSAA
        bool   m_4xMsaaState   = false;
        uint32 m_4xMsaaQuality = 0;

        // Timer
        GameTimer m_Timer;

        // D3D12 Core Objects
        ComPtr<IDXGIFactory4>  m_DxgiFactory;
        ComPtr<IDXGISwapChain> m_SwapChain;
        ComPtr<ID3D12Device>   m_Device;
        ComPtr<ID3D12Fence>    m_Fence;
        uint64                 m_CurrentFence = 0;

        // Command Objects
        ComPtr<ID3D12CommandQueue>        m_CommandQueue;
        ComPtr<ID3D12CommandAllocator>    m_DirectCmdListAlloc;
        ComPtr<ID3D12GraphicsCommandList> m_CommandList;

        // Swap Chain Buffers
        static constexpr int SwapChainBufferCount = 2;
        int                    m_CurrBackBuffer = 0;
        ComPtr<ID3D12Resource> m_SwapChainBuffer[SwapChainBufferCount];
        ComPtr<ID3D12Resource> m_DepthStencilBuffer;

        // Descriptor Heaps
        ComPtr<ID3D12DescriptorHeap> m_RtvHeap;
        ComPtr<ID3D12DescriptorHeap> m_DsvHeap;

        // Viewport and Scissor
        D3D12_VIEWPORT m_ScreenViewport = {};
        D3D12_RECT     m_ScissorRect    = {};

        // Descriptor Sizes
        uint32 m_RtvDescriptorSize       = 0;
        uint32 m_DsvDescriptorSize       = 0;
        uint32 m_CbvSrvUavDescriptorSize = 0;

        // Format Settings
        DXGI_FORMAT m_BackBufferFormat   = DXGI_FORMAT_R8G8B8A8_UNORM;
        DXGI_FORMAT m_DepthStencilFormat = DXGI_FORMAT_D24_UNORM_S8_UINT;
    };

} // namespace Framework
