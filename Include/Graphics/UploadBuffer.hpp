//***************************************************************************************
// UploadBuffer.hpp
// 
// Template class for managing upload buffers (constant buffers, dynamic vertex buffers).
//***************************************************************************************

#pragma once

#include "Core/Prerequisites.hpp"
#include "Core/Exception.hpp"
#include "D3D12Helpers.hpp"

namespace Framework
{
    template<typename T>
    class UploadBuffer
    {
    public:
        UploadBuffer(ID3D12Device* device, uint32 elementCount, bool isConstantBuffer)
            : m_IsConstantBuffer(isConstantBuffer)
        {
            // Ensure at least 1 element to avoid creating zero-size buffers
            if (elementCount == 0)
                elementCount = 1;

            m_ElementByteSize = sizeof(T);

            // Constant buffer elements need to be multiples of 256 bytes.
            if (isConstantBuffer)
            {
                m_ElementByteSize = D3DUtil::CalcConstantBufferByteSize(sizeof(T));
            }

            auto heapProperties = CD3DX12_HEAP_PROPERTIES(D3D12_HEAP_TYPE_UPLOAD);
            auto bufferDesc = CD3DX12_RESOURCE_DESC::Buffer(
                static_cast<uint64>(m_ElementByteSize) * elementCount);

            ThrowIfFailed(device->CreateCommittedResource(
                &heapProperties,
                D3D12_HEAP_FLAG_NONE,
                &bufferDesc,
                D3D12_RESOURCE_STATE_GENERIC_READ,
                nullptr,
                IID_PPV_ARGS(&m_UploadBuffer)));

            ThrowIfFailed(m_UploadBuffer->Map(
                0, nullptr, reinterpret_cast<void**>(&m_MappedData)));

            // We do not need to unmap until we are done with the resource.
            // However, we must not write to the resource while it is in use by
            // the GPU (synchronization required).
        }

        FW_NONCOPYABLE(UploadBuffer)

        ~UploadBuffer()
        {
            if (m_UploadBuffer != nullptr)
            {
                m_UploadBuffer->Unmap(0, nullptr);
            }
            m_MappedData = nullptr;
        }

        ID3D12Resource* Resource() const
        {
            return m_UploadBuffer.Get();
        }

        void CopyData(int elementIndex, const T& data)
        {
            memcpy(&m_MappedData[elementIndex * m_ElementByteSize], &data, sizeof(T));
        }

        uint32 ElementByteSize() const { return m_ElementByteSize; }

    private:
        ComPtr<ID3D12Resource> m_UploadBuffer;
        BYTE*                  m_MappedData      = nullptr;
        uint32                 m_ElementByteSize = 0;
        bool                   m_IsConstantBuffer = false;
    };

} // namespace Framework
