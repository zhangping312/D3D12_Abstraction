//***************************************************************************************
// FrameResource.cpp
//***************************************************************************************

#include "Graphics/FrameResource.hpp"

namespace Framework
{
    FrameResource::FrameResource(ID3D12Device* device,
                                  uint32 passCount,
                                  uint32 objectCount,
                                  uint32 materialCount)
    {
        ThrowIfFailed(device->CreateCommandAllocator(
            D3D12_COMMAND_LIST_TYPE_DIRECT,
            IID_PPV_ARGS(CmdListAlloc.GetAddressOf())));

        PassCB     = MakeUnique<UploadBuffer<PassConstants>>(device, passCount, true);
        MaterialCB = MakeUnique<UploadBuffer<MaterialConstants>>(device, materialCount, true);
        ObjectCB   = MakeUnique<UploadBuffer<ObjectConstants>>(device, objectCount, true);
    }

    FrameResource::FrameResource(ID3D12Device* device,
                                  uint32 passCount,
                                  uint32 objectCount,
                                  uint32 materialCount,
                                  uint32 waveVertCount)
        : FrameResource(device, passCount, objectCount, materialCount)
    {
        // Extended constructor for demos with dynamic vertex buffers (like waves)
        if (waveVertCount > 0)
        {
            WavesVB = MakeUnique<UploadBuffer<Vertex>>(device, waveVertCount, false);
            LitWavesVB = MakeUnique<UploadBuffer<LitVertex>>(device, waveVertCount, false);
            TexWavesVB = MakeUnique<UploadBuffer<TexVertex>>(device, waveVertCount, false);
        }
    }

} // namespace Framework
