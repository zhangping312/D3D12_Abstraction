//***************************************************************************************
// D3D12Helpers.cpp
//***************************************************************************************

#include "Graphics/D3D12Helpers.hpp"
#include <iostream>
#include <filesystem>

namespace Framework
{
    ComPtr<ID3DBlob> D3DUtil::LoadBinary(const std::wstring& filename)
    {
        std::ifstream fin(filename, std::ios::binary);

        fin.seekg(0, std::ios_base::end);
        std::ifstream::pos_type size = static_cast<int>(fin.tellg());
        fin.seekg(0, std::ios_base::beg);

        ComPtr<ID3DBlob> blob;
        ThrowIfFailed(D3DCreateBlob(size, blob.GetAddressOf()));

        fin.read(reinterpret_cast<char*>(blob->GetBufferPointer()), size);
        fin.close();

        return blob;
    }

    ComPtr<ID3D12Resource> D3DUtil::CreateDefaultBuffer(
        ID3D12Device* device,
        ID3D12GraphicsCommandList* cmdList,
        const void* initData,
        uint64 byteSize,
        ComPtr<ID3D12Resource>& uploadBuffer)
    {
        ComPtr<ID3D12Resource> defaultBuffer;

        // Create the actual default buffer resource
        auto defaultHeapProps = CD3DX12_HEAP_PROPERTIES(D3D12_HEAP_TYPE_DEFAULT);
        auto defaultBufferDesc = CD3DX12_RESOURCE_DESC::Buffer(byteSize);

        ThrowIfFailed(device->CreateCommittedResource(
            &defaultHeapProps,
            D3D12_HEAP_FLAG_NONE,
            &defaultBufferDesc,
            D3D12_RESOURCE_STATE_COMMON,
            nullptr,
            IID_PPV_ARGS(defaultBuffer.GetAddressOf())));

        // Create upload buffer for CPU -> GPU transfer
        auto uploadHeapProps = CD3DX12_HEAP_PROPERTIES(D3D12_HEAP_TYPE_UPLOAD);

        ThrowIfFailed(device->CreateCommittedResource(
            &uploadHeapProps,
            D3D12_HEAP_FLAG_NONE,
            &defaultBufferDesc,
            D3D12_RESOURCE_STATE_GENERIC_READ,
            nullptr,
            IID_PPV_ARGS(uploadBuffer.GetAddressOf())));

        // Describe the data to copy
        D3D12_SUBRESOURCE_DATA subResourceData = {};
        subResourceData.pData      = initData;
        subResourceData.RowPitch   = byteSize;
        subResourceData.SlicePitch = subResourceData.RowPitch;

        // Transition to copy destination state
        auto barrier = CD3DX12_RESOURCE_BARRIER::Transition(
            defaultBuffer.Get(),
            D3D12_RESOURCE_STATE_COMMON,
            D3D12_RESOURCE_STATE_COPY_DEST);
        cmdList->ResourceBarrier(1, &barrier);

        // Copy data
        UpdateSubresources<1>(cmdList, defaultBuffer.Get(), uploadBuffer.Get(), 0, 0, 1, &subResourceData);

        // Transition to generic read state
        barrier = CD3DX12_RESOURCE_BARRIER::Transition(
            defaultBuffer.Get(),
            D3D12_RESOURCE_STATE_COPY_DEST,
            D3D12_RESOURCE_STATE_GENERIC_READ);
        cmdList->ResourceBarrier(1, &barrier);

        // Note: uploadBuffer must be kept alive until command list has finished executing

        return defaultBuffer;
    }

    ComPtr<ID3DBlob> D3DUtil::CompileShader(
        const std::wstring& filename,
        const D3D_SHADER_MACRO* defines,
        const std::string& entrypoint,
        const std::string& target)
    {
        UINT compileFlags = 0;
#if defined(DEBUG) || defined(_DEBUG)
        compileFlags = D3DCOMPILE_DEBUG | D3DCOMPILE_SKIP_OPTIMIZATION;
#endif

        // Check if file exists
        if (!std::filesystem::exists(filename))
        {
            std::wcerr << L"[CompileShader] File not found: " << filename << std::endl;
            std::wcerr << L"[CompileShader] Current working directory: " 
                       << std::filesystem::current_path().wstring() << std::endl;
            throw std::runtime_error("Shader file not found");
        }

        std::wcout << L"[CompileShader] Compiling: " << filename << L" (" 
                   << std::wstring(entrypoint.begin(), entrypoint.end()) << L")" << std::endl;

        HRESULT hr = S_OK;

        ComPtr<ID3DBlob> byteCode = nullptr;
        ComPtr<ID3DBlob> errors;
        hr = D3DCompileFromFile(
            filename.c_str(),
            defines,
            D3D_COMPILE_STANDARD_FILE_INCLUDE,
            entrypoint.c_str(),
            target.c_str(),
            compileFlags, 0,
            &byteCode, &errors);

        if (errors != nullptr)
        {
            std::string errorMsg = reinterpret_cast<char*>(errors->GetBufferPointer());
            std::cerr << "[CompileShader] Error: " << errorMsg << std::endl;
            OutputDebugStringA(errorMsg.c_str());
        }

        if (FAILED(hr))
        {
            std::cerr << "[CompileShader] D3DCompileFromFile failed with HRESULT: 0x" 
                      << std::hex << hr << std::dec << std::endl;
        }

        ThrowIfFailed(hr);

        return byteCode;
    }

    std::string D3DUtil::HResultToString(HRESULT hr)
    {
        char buffer[64] = {};
        sprintf_s(buffer, "HRESULT of 0x%08X", static_cast<UINT>(hr));
        return std::string(buffer);
    }

} // namespace Framework
