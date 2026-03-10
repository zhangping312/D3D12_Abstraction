//***************************************************************************************
// D3D12Helpers.hpp
// 
// DirectX 12 utility functions and helper classes.
//***************************************************************************************

#pragma once

#include "Core/Prerequisites.hpp"
#include "Core/Exception.hpp"
#include "d3dx12.h"

namespace Framework
{
    //=============================================================================
    // Debug Name Helpers
    //=============================================================================
    inline void SetDebugName(IDXGIObject* obj, const char* name)
    {
        if (obj && name)
        {
            obj->SetPrivateData(WKPDID_D3DDebugObjectName, 
                static_cast<UINT>(strlen(name)), name);
        }
    }

    inline void SetDebugName(ID3D12Device* obj, const char* name)
    {
        if (obj && name)
        {
            obj->SetPrivateData(WKPDID_D3DDebugObjectName, 
                static_cast<UINT>(strlen(name)), name);
        }
    }

    inline void SetDebugName(ID3D12DeviceChild* obj, const char* name)
    {
        if (obj && name)
        {
            obj->SetPrivateData(WKPDID_D3DDebugObjectName, 
                static_cast<UINT>(strlen(name)), name);
        }
    }

    //=============================================================================
    // Utility Functions
    //=============================================================================
    class D3DUtil
    {
    public:
        // Check if a key is pressed
        static bool IsKeyDown(int vkeyCode)
        {
            return (GetAsyncKeyState(vkeyCode) & 0x8000) != 0;
        }

        // Calculate constant buffer size (must be multiple of 256)
        static constexpr uint32 CalcConstantBufferByteSize(uint32 byteSize)
        {
            // Constant buffers must be a multiple of the minimum hardware
            // allocation size (usually 256 bytes).
            return (byteSize + 255) & ~255;
        }

        // Load a binary file into a blob
        static ComPtr<ID3DBlob> LoadBinary(const std::wstring& filename);

        // Create a default buffer with initial data
        static ComPtr<ID3D12Resource> CreateDefaultBuffer(
            ID3D12Device* device,
            ID3D12GraphicsCommandList* cmdList,
            const void* initData,
            uint64 byteSize,
            ComPtr<ID3D12Resource>& uploadBuffer);

        // Compile shader from file
        static ComPtr<ID3DBlob> CompileShader(
            const std::wstring& filename,
            const D3D_SHADER_MACRO* defines,
            const std::string& entrypoint,
            const std::string& target);

        // Get HRESULT error string
        static std::string HResultToString(HRESULT hr);
    };

    //=============================================================================
    // SubmeshGeometry - Defines a subrange of geometry in a MeshGeometry
    //=============================================================================
    struct SubmeshGeometry
    {
        uint32 IndexCount         = 0;
        uint32 StartIndexLocation = 0;
        int32  BaseVertexLocation = 0;

        // Bounding box of the geometry defined by this submesh
        DirectX::BoundingBox Bounds;
    };

    //=============================================================================
    // MeshGeometry - Container for vertex/index buffers and submesh data
    //=============================================================================
    struct MeshGeometry
    {
        std::string Name;

        // System memory copies
        ComPtr<ID3DBlob> VertexBufferCPU = nullptr;
        ComPtr<ID3DBlob> IndexBufferCPU  = nullptr;

        // GPU buffers
        ComPtr<ID3D12Resource> VertexBufferGPU = nullptr;
        ComPtr<ID3D12Resource> IndexBufferGPU  = nullptr;

        // Upload buffers (can be released after upload is complete)
        ComPtr<ID3D12Resource> VertexBufferUploader = nullptr;
        ComPtr<ID3D12Resource> IndexBufferUploader  = nullptr;

        // Buffer metadata
        uint32      VertexByteStride     = 0;
        uint32      VertexBufferByteSize = 0;
        DXGI_FORMAT IndexFormat          = DXGI_FORMAT_R16_UINT;
        uint32      IndexBufferByteSize  = 0;

        // Submesh definitions
        std::unordered_map<std::string, SubmeshGeometry> DrawArgs;

        D3D12_VERTEX_BUFFER_VIEW VertexBufferView() const
        {
            D3D12_VERTEX_BUFFER_VIEW vbv;
            vbv.BufferLocation = VertexBufferGPU->GetGPUVirtualAddress();
            vbv.StrideInBytes  = VertexByteStride;
            vbv.SizeInBytes    = VertexBufferByteSize;
            return vbv;
        }

        D3D12_INDEX_BUFFER_VIEW IndexBufferView() const
        {
            D3D12_INDEX_BUFFER_VIEW ibv;
            ibv.BufferLocation = IndexBufferGPU->GetGPUVirtualAddress();
            ibv.Format         = IndexFormat;
            ibv.SizeInBytes    = IndexBufferByteSize;
            return ibv;
        }

        // Release upload buffers after GPU upload is complete
        void DisposeUploaders()
        {
            VertexBufferUploader = nullptr;
            IndexBufferUploader  = nullptr;
        }
    };

    //=============================================================================
    // Light Structure
    //=============================================================================
    struct Light
    {
        DirectX::XMFLOAT3 Strength     = { 0.5f, 0.5f, 0.5f };
        float             FalloffStart = 1.0f;                          // point/spot light only
        DirectX::XMFLOAT3 Direction    = { 0.0f, -1.0f, 0.0f };         // directional/spot light only
        float             FalloffEnd   = 10.0f;                         // point/spot light only
        DirectX::XMFLOAT3 Position     = { 0.0f, 0.0f, 0.0f };          // point/spot light only
        float             SpotPower    = 64.0f;                         // spot light only
    };

    inline constexpr uint32 MaxLights = 16;

    //=============================================================================
    // Material Constants (for shader constant buffer)
    //=============================================================================
    struct MaterialConstants
    {
        DirectX::XMFLOAT4   DiffuseAlbedo = { 1.0f, 1.0f, 1.0f, 1.0f };
        DirectX::XMFLOAT3   FresnelR0     = { 0.01f, 0.01f, 0.01f };
        float               Roughness     = 0.25f;
        DirectX::XMFLOAT4X4 MatTransform  = {
            1.0f, 0.0f, 0.0f, 0.0f,
            0.0f, 1.0f, 0.0f, 0.0f,
            0.0f, 0.0f, 1.0f, 0.0f,
            0.0f, 0.0f, 0.0f, 1.0f
        };
        
        // Used for texture indexing in dynamic indexing demos (Ch15+)
        UINT DiffuseMapIndex = 0;
        UINT NormalMapIndex  = 0;
        UINT Pad1 = 0;
        UINT Pad2 = 0;
    };

    //=============================================================================
    // Material - Runtime material representation
    //=============================================================================
    struct Material
    {
        std::string Name;

        // Index into constant buffer
        int32 MatCBIndex = -1;

        // SRV heap indices
        int32 DiffuseSrvHeapIndex = -1;
        int32 NormalSrvHeapIndex  = -1;

        // Dirty flag for frame resource updates
        int32 NumFramesDirty = 3;

        // Material properties
        DirectX::XMFLOAT4   DiffuseAlbedo = { 1.0f, 1.0f, 1.0f, 1.0f };
        DirectX::XMFLOAT3   FresnelR0     = { 0.01f, 0.01f, 0.01f };
        float               Roughness     = 0.25f;
        DirectX::XMFLOAT4X4 MatTransform  = {
            1.0f, 0.0f, 0.0f, 0.0f,
            0.0f, 1.0f, 0.0f, 0.0f,
            0.0f, 0.0f, 1.0f, 0.0f,
            0.0f, 0.0f, 0.0f, 1.0f
        };
    };

    //=============================================================================
    // Texture
    //=============================================================================
    struct Texture
    {
        std::string  Name;
        std::wstring Filename;

        ComPtr<ID3D12Resource> Resource   = nullptr;
        ComPtr<ID3D12Resource> UploadHeap = nullptr;
    };

} // namespace Framework
