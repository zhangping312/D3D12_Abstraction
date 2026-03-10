//***************************************************************************************
// Exception.hpp
// 
// Exception handling utilities for DirectX operations.
//***************************************************************************************

#pragma once

#include "Prerequisites.hpp"
#include <comdef.h>

namespace Framework
{
    //=============================================================================
    // String Conversion Utilities
    //=============================================================================
    inline std::wstring AnsiToWString(const std::string& str)
    {
        if (str.empty()) return std::wstring();
        
        int size = MultiByteToWideChar(CP_ACP, 0, str.c_str(), -1, nullptr, 0);
        std::wstring result(size - 1, 0);
        MultiByteToWideChar(CP_ACP, 0, str.c_str(), -1, result.data(), size);
        return result;
    }

    inline std::string WStringToAnsi(const std::wstring& wstr)
    {
        if (wstr.empty()) return std::string();
        
        int size = WideCharToMultiByte(CP_ACP, 0, wstr.c_str(), -1, nullptr, 0, nullptr, nullptr);
        std::string result(size - 1, 0);
        WideCharToMultiByte(CP_ACP, 0, wstr.c_str(), -1, result.data(), size, nullptr, nullptr);
        return result;
    }

    //=============================================================================
    // DxException - Exception class for DirectX errors
    //=============================================================================
    class DxException : public std::exception
    {
    public:
        DxException() = default;
        
        DxException(HRESULT hr, std::wstring_view functionName, 
                    std::wstring_view filename, int lineNumber)
            : m_ErrorCode(hr)
            , m_FunctionName(functionName)
            , m_Filename(filename)
            , m_LineNumber(lineNumber)
        {
        }

        HRESULT ErrorCode() const noexcept { return m_ErrorCode; }
        
        std::wstring ToString() const
        {
            // Get the string description of the error code
            _com_error err(m_ErrorCode);
            std::wstring msg = err.ErrorMessage();

            return m_FunctionName + L" failed in " + m_Filename + 
                   L"; line " + std::to_wstring(m_LineNumber) + 
                   L"; error: " + msg;
        }

        const char* what() const noexcept override
        {
            static std::string message;
            message = WStringToAnsi(ToString());
            return message.c_str();
        }

    private:
        HRESULT      m_ErrorCode     = S_OK;
        std::wstring m_FunctionName;
        std::wstring m_Filename;
        int          m_LineNumber    = -1;
    };

    //=============================================================================
    // Helper Macros
    //=============================================================================
    #ifndef ThrowIfFailed
    #define ThrowIfFailed(x)                                                    \
    {                                                                           \
        HRESULT hr__ = (x);                                                     \
        std::wstring wfn = Framework::AnsiToWString(__FILE__);                  \
        if(FAILED(hr__)) {                                                      \
            throw Framework::DxException(hr__, L#x, wfn, __LINE__);             \
        }                                                                       \
    }
    #endif

    #ifndef ThrowIfFailedMsg
    #define ThrowIfFailedMsg(x, msg)                                            \
    {                                                                           \
        HRESULT hr__ = (x);                                                     \
        if(FAILED(hr__)) {                                                      \
            OutputDebugStringA(msg);                                            \
            std::wstring wfn = Framework::AnsiToWString(__FILE__);              \
            throw Framework::DxException(hr__, L#x, wfn, __LINE__);             \
        }                                                                       \
    }
    #endif

} // namespace Framework
