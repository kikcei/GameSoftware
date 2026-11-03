#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>

namespace Models
{
    using Vec3 = std::array<float, 3>;
    using Vec4 = std::array<float, 4>;

    inline Vec4 NormalizeRotation(Vec4 value)
    {
        float length = 0;
        for (const float x : value)
        {
            length += x * x;
        }
        if (!std::isfinite(length) || length < 1e-12f)
        {
            throw std::runtime_error("Invalid quaternion");
        }
        const float scale = 1.f / std::sqrt(length);
        for (float& x : value)
        {
            x *= scale;
        }
        return value;
    }

    inline Vec4 Slerp(Vec4 a, Vec4 b, float t)
    {
        float dot = 0;
        for (int i = 0; i < 4; ++i)
        {
            dot += a[i] * b[i];
        }
        if (dot < 0)
        {
            for (float& x : b)
            {
                x = -x;
            }
            dot = -dot;
        }
        float left = 1 - t, right = t;
        if (dot < .9995f)
        {
            const float angle = std::acos((std::min)(1.f, dot));
            const float sine = std::sin(angle);
            left = std::sin((1 - t) * angle) / sine;
            right = std::sin(t * angle) / sine;
        }
        Vec4 result;
        for (int i = 0; i < 4; ++i)
        {
            result[i] = left * a[i] + right * b[i];
        }
        return NormalizeRotation(result);
    }

    struct Matrix
    {
        // glTF and OpenGL both use column-major matrices and column vectors.
        std::array<float, 16> v = {{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}};

        static Matrix TRS(const Vec3& position, const Vec4& rotation, const Vec3& scale)
        {
            const float x = rotation[0], y = rotation[1], z = rotation[2], w = rotation[3];
            Matrix result;
            result.v = {{(1 - 2 * y * y - 2 * z * z) * scale[0], (2 * x * y + 2 * z * w) * scale[0],
                         (2 * x * z - 2 * y * w) * scale[0], 0, (2 * x * y - 2 * z * w) * scale[1],
                         (1 - 2 * x * x - 2 * z * z) * scale[1], (2 * y * z + 2 * x * w) * scale[1],
                         0, (2 * x * z + 2 * y * w) * scale[2], (2 * y * z - 2 * x * w) * scale[2],
                         (1 - 2 * x * x - 2 * y * y) * scale[2], 0, position[0], position[1],
                         position[2], 1}};
            return result;
        }

        Matrix operator*(const Matrix& other) const
        {
            Matrix result;
            result.v.fill(0);
            for (int col = 0; col < 4; ++col)
            {
                for (int row = 0; row < 4; ++row)
                {
                    for (int k = 0; k < 4; ++k)
                    {
                        result.v[col * 4 + row] += v[k * 4 + row] * other.v[col * 4 + k];
                    }
                }
            }
            return result;
        }

        Vec3 Point(const Vec3& point) const
        {
            Vec3 result;
            for (int row = 0; row < 3; ++row)
            {
                result[row] =
                    v[row] * point[0] + v[4 + row] * point[1] + v[8 + row] * point[2] + v[12 + row];
            }
            return result;
        }
    };

    inline bool Near(const Matrix& a, const Matrix& b, float epsilon = .002f)
    {
        for (std::size_t i = 0; i < a.v.size(); ++i)
        {
            if (std::abs(a.v[i] - b.v[i]) > epsilon)
            {
                return false;
            }
        }
        return true;
    }

    struct Transform
    {
        Vec3 position = {{0, 0, 0}}, scale = {{1, 1, 1}};
        Vec4 rotation = {{0, 0, 0, 1}};
        Matrix matrix;
        bool hasMatrix = false;

        Matrix Local() const
        {
            return hasMatrix ? matrix : Matrix::TRS(position, rotation, scale);
        }
    };
} // namespace Models
