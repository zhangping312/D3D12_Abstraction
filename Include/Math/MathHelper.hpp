//***************************************************************************************
// MathHelper.hpp
// 
// Mathematical utility functions and helpers.
//***************************************************************************************

#pragma once

#include "Core/Prerequisites.hpp"

namespace Framework
{
    class MathHelper
    {
    public:
        // Mathematical constants
        static constexpr float Pi       = 3.1415926535f;
        static constexpr float TwoPi    = 2.0f * Pi;
        static constexpr float HalfPi   = 0.5f * Pi;
        static constexpr float Infinity = FLT_MAX;

        // Random number generation
        static float RandF()
        {
            return static_cast<float>(rand()) / static_cast<float>(RAND_MAX);
        }

        static float RandF(float a, float b)
        {
            return a + RandF() * (b - a);
        }

        static int Rand(int a, int b)
        {
            return a + rand() % ((b - a) + 1);
        }

        // Clamping
        template<typename T>
        static T Clamp(const T& x, const T& low, const T& high)
        {
            return x < low ? low : (x > high ? high : x);
        }

        // Linear interpolation
        template<typename T>
        static T Lerp(const T& a, const T& b, float t)
        {
            return a + (b - a) * t;
        }

        // 4x4 Identity matrix
        static DirectX::XMFLOAT4X4 Identity4x4()
        {
            static DirectX::XMFLOAT4X4 identity(
                1.0f, 0.0f, 0.0f, 0.0f,
                0.0f, 1.0f, 0.0f, 0.0f,
                0.0f, 0.0f, 1.0f, 0.0f,
                0.0f, 0.0f, 0.0f, 1.0f);
            return identity;
        }

        // Angle conversion
        static float DegreesToRadians(float degrees)
        {
            return degrees * (Pi / 180.0f);
        }

        static float RadiansToDegrees(float radians)
        {
            return radians * (180.0f / Pi);
        }

        // Spherical to Cartesian conversion
        static DirectX::XMVECTOR SphericalToCartesian(float radius, float theta, float phi)
        {
            return DirectX::XMVectorSet(
                radius * sinf(phi) * cosf(theta),
                radius * cosf(phi),
                radius * sinf(phi) * sinf(theta),
                1.0f);
        }

        // Inverse square root
        static float InvSqrt(float x)
        {
            return 1.0f / sqrtf(x);
        }

        // Matrix transformations
        static DirectX::XMMATRIX InverseTranspose(DirectX::CXMMATRIX M)
        {
            // Inverse-transpose is just applied to normals.
            // Set the translation row to zero to avoid inverse-transpose affecting it.
            DirectX::XMMATRIX A = M;
            A.r[3] = DirectX::XMVectorSet(0.0f, 0.0f, 0.0f, 1.0f);

            DirectX::XMVECTOR det = DirectX::XMMatrixDeterminant(A);
            return DirectX::XMMatrixTranspose(DirectX::XMMatrixInverse(&det, A));
        }

        // Reflection matrix for a plane
        static DirectX::XMFLOAT4X4 Reflect(const DirectX::XMFLOAT4& plane)
        {
            DirectX::XMVECTOR p = DirectX::XMLoadFloat4(&plane);
            DirectX::XMMATRIX R = DirectX::XMMatrixReflect(p);
            DirectX::XMFLOAT4X4 result;
            DirectX::XMStoreFloat4x4(&result, R);
            return result;
        }

        // Shadow matrix for a plane and light direction
        static DirectX::XMFLOAT4X4 Shadow(
            const DirectX::XMFLOAT4& plane, 
            const DirectX::XMFLOAT3& lightDir)
        {
            DirectX::XMVECTOR p = DirectX::XMLoadFloat4(&plane);
            DirectX::XMVECTOR l = DirectX::XMVectorSet(
                lightDir.x, lightDir.y, lightDir.z, 0.0f);
            DirectX::XMMATRIX S = DirectX::XMMatrixShadow(p, l);
            DirectX::XMFLOAT4X4 result;
            DirectX::XMStoreFloat4x4(&result, S);
            return result;
        }
    };

} // namespace Framework
