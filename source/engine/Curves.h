// Don - Key Drums
// Copyright (C) 2026 Don - Key Drums contributors
// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <array>
#include <cmath>
#include <map>

namespace dkd
{

// A 128-point curve mapping a normalised input (0..1) to an output value.
struct Curve
{
    std::array<float, 128> points {};

    float eval (float x) const noexcept
    {
        x = std::fmin (1.0f, std::fmax (0.0f, x)) * 127.0f;
        const int i = (int) x;
        if (i >= 127)
            return points[127];
        const float f = x - (float) i;
        return points[(size_t) i] + f * (points[(size_t) i + 1] - points[(size_t) i]);
    }

    // Build from sparse points (index -> value); missing points are interpolated linearly.
    // Unset endpoints default to the given values.
    static Curve fromSparse (const std::map<int, float>& sparse, float default0, float default127)
    {
        std::map<int, float> pts = sparse;
        if (pts.find (0) == pts.end())
            pts[0] = default0;
        if (pts.find (127) == pts.end())
            pts[127] = default127;

        Curve c;
        for (int i = 0; i < 128; ++i)
        {
            auto hi = pts.lower_bound (i); // always valid: 127 is present
            if (hi->first == i)
            {
                c.points[(size_t) i] = hi->second;
                continue;
            }
            auto lo = std::prev (hi);      // valid: 0 is present and i > 0 here
            const float t = (float) (i - lo->first) / (float) (hi->first - lo->first);
            c.points[(size_t) i] = lo->second + t * (hi->second - lo->second);
        }
        return c;
    }

    // ARIA/sfizz default curves 0..6
    static Curve builtin (int index)
    {
        Curve c;
        for (int i = 0; i < 128; ++i)
        {
            const float x = (float) i / 127.0f;
            float y = x;
            switch (index)
            {
                case 1: y = 2.0f * x - 1.0f; break;          // bipolar
                case 2: y = 1.0f - x; break;                 // inverted
                case 3: y = 1.0f - 2.0f * x; break;          // inverted bipolar
                case 4: y = x * x; break;                    // concave
                case 5: y = std::sqrt (x); break;            // convex
                case 6: y = std::sqrt (1.0f - x); break;     // convex inverted
                default: y = x; break;
            }
            c.points[(size_t) i] = y;
        }
        return c;
    }
};

} // namespace dkd
