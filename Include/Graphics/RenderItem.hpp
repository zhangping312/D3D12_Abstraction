//***************************************************************************************
// RenderItem.hpp
// 
// Common render item structure used across multiple levels.
//***************************************************************************************

#pragma once

#include "Core/Prerequisites.hpp"
#include "D3D12Helpers.hpp"
#include "Math/MathHelper.hpp"

namespace Framework
{
    // Number of frame resources (triple buffering)
    inline constexpr int gNumFrameResources = 3;

    //=============================================================================
    // RenderItem - Lightweight structure stores parameters to draw a shape
    //=============================================================================
    struct RenderItem
    {
        RenderItem() = default;

        // World matrix of the shape
        DirectX::XMFLOAT4X4 World = MathHelper::Identity4x4();

        // Texture transform
        DirectX::XMFLOAT4X4 TexTransform = MathHelper::Identity4x4();

        // Dirty flag for constant buffer updates
        int NumFramesDirty = gNumFrameResources;

        // Index into GPU constant buffer
        uint32 ObjCBIndex = static_cast<uint32>(-1);

        // Material and geometry references
        Material* Mat = nullptr;
        MeshGeometry* Geo = nullptr;

        // Primitive topology
        D3D12_PRIMITIVE_TOPOLOGY PrimitiveType = D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST;

        // DrawIndexedInstanced parameters
        uint32 IndexCount = 0;
        uint32 StartIndexLocation = 0;
        int32 BaseVertexLocation = 0;
        
        // For instancing
        uint32 InstanceCount = 1;
        
        // Bounds for culling
        DirectX::BoundingBox Bounds;
        bool Visible = true;
    };

    //=============================================================================
    // RenderLayer - Common render layer enumeration
    //=============================================================================
    enum class RenderLayer : int
    {
        Opaque = 0,
        Transparent,
        AlphaTested,
        Sky,
        Debug,
        Count
    };

} // namespace Framework
