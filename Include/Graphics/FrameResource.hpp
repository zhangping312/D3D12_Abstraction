//***************************************************************************************
// FrameResource.hpp
// 
// Frame resource management for efficient CPU-GPU synchronization.
// Used by levels that need multiple frame buffers.
//***************************************************************************************

#pragma once

#include "Core/Prerequisites.hpp"
#include "D3D12Helpers.hpp"
#include "UploadBuffer.hpp"
#include "Math/MathHelper.hpp"

namespace Framework
{
    //=============================================================================
    // Common Constant Buffer Structures
    //=============================================================================
    
    struct ObjectConstants
    {
        DirectX::XMFLOAT4X4 World         = MathHelper::Identity4x4();
        DirectX::XMFLOAT4X4 TexTransform  = MathHelper::Identity4x4();
        uint32              MaterialIndex = 0;
        uint32              ObjPad0       = 0;
        uint32              ObjPad1       = 0;
        uint32              ObjPad2       = 0;
    };

    struct PassConstants
    {
        DirectX::XMFLOAT4X4 View           = MathHelper::Identity4x4();
        DirectX::XMFLOAT4X4 InvView        = MathHelper::Identity4x4();
        DirectX::XMFLOAT4X4 Proj           = MathHelper::Identity4x4();
        DirectX::XMFLOAT4X4 InvProj        = MathHelper::Identity4x4();
        DirectX::XMFLOAT4X4 ViewProj       = MathHelper::Identity4x4();
        DirectX::XMFLOAT4X4 InvViewProj    = MathHelper::Identity4x4();
        DirectX::XMFLOAT4X4 ShadowTransform = MathHelper::Identity4x4();
        
        DirectX::XMFLOAT3 EyePosW          = { 0.0f, 0.0f, 0.0f };
        float             cbPerObjectPad1  = 0.0f;
        
        DirectX::XMFLOAT2 RenderTargetSize    = { 0.0f, 0.0f };
        DirectX::XMFLOAT2 InvRenderTargetSize = { 0.0f, 0.0f };
        
        float NearZ      = 0.0f;
        float FarZ       = 0.0f;
        float TotalTime  = 0.0f;
        float DeltaTime  = 0.0f;

        DirectX::XMFLOAT4 AmbientLight = { 0.0f, 0.0f, 0.0f, 1.0f };

        // Lights array
        Light Lights[MaxLights];
    };

    //=============================================================================
    // Vertex structures for different demos
    //=============================================================================
    
    // For color demos (Ch06, Ch07)
    struct Vertex
    {
        DirectX::XMFLOAT3 Pos;
        DirectX::XMFLOAT4 Color;
    };
    
    // For lit demos (Ch08+)
    struct LitVertex
    {
        DirectX::XMFLOAT3 Pos;
        DirectX::XMFLOAT3 Normal;
    };
    
    // For textured demos (Ch09+)
    struct TexVertex
    {
        DirectX::XMFLOAT3 Pos;
        DirectX::XMFLOAT3 Normal;
        DirectX::XMFLOAT2 TexC;
    };

    // For tangent demos (Ch19+, normal mapping)
    struct TangentVertex
    {
        DirectX::XMFLOAT3 Pos;
        DirectX::XMFLOAT3 Normal;
        DirectX::XMFLOAT2 TexC;
        DirectX::XMFLOAT3 TangentU;
    };

    //=============================================================================
    // FrameResource - Per-frame resource container
    //=============================================================================
    class FrameResource
    {
    public:
        FrameResource(ID3D12Device* device, 
                      uint32 passCount, 
                      uint32 objectCount, 
                      uint32 materialCount);
        
        FrameResource(ID3D12Device* device,
                      uint32 passCount,
                      uint32 objectCount,
                      uint32 materialCount,
                      uint32 waveVertCount);
        
        FW_NONCOPYABLE(FrameResource)
        ~FrameResource() = default;

        // Command allocator for this frame
        ComPtr<ID3D12CommandAllocator> CmdListAlloc;

        // Constant buffers
        UniquePtr<UploadBuffer<PassConstants>>     PassCB     = nullptr;
        UniquePtr<UploadBuffer<MaterialConstants>> MaterialCB = nullptr;
        UniquePtr<UploadBuffer<ObjectConstants>>   ObjectCB   = nullptr;

        // Dynamic vertex buffers for waves (different vertex types)
        UniquePtr<UploadBuffer<Vertex>> WavesVB = nullptr;
        UniquePtr<UploadBuffer<LitVertex>> LitWavesVB = nullptr;
        UniquePtr<UploadBuffer<TexVertex>> TexWavesVB = nullptr;

        // Fence value to mark commands up to this fence point
        uint64 Fence = 0;
    };

    //=============================================================================
    // Number of frame resources
    //=============================================================================
    inline constexpr uint32 NumFrameResources = 3;

} // namespace Framework
