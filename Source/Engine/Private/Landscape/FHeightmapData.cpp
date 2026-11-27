/**
 * @file FHeightmapData.cpp
 * @brief FHeightmapData의 격자 → 월드 변환과 테스트 하이트맵 생성을 구현합니다.
 * @ingroup Engine
 */

#include "Engine/Landscape/FHeightmapData.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace Engine {

    FVector FHeightmapData::GridToWorld(Int32 X, Int32 Y) const {
        const std::uint16_t Raw{mRaw[static_cast<Index_t>(Y) * static_cast<Index_t>(mWidth) + static_cast<Index_t>(X)]};
        const float Z{mMinHeight + static_cast<float>(Raw) / 65535.0f * mHeightRange};
        return {mOrigin.x + static_cast<float>(X) * mSpacing, mOrigin.y + static_cast<float>(Y) * mSpacing, Z};
    }

    FHeightmapData MakeTestHeightmap() {
        constexpr Int32 Size{129};         // 64 × 2 + 1 → 컴포넌트 2×2
        constexpr float Amplitude{4.0f};   // 언덕 높이(m)
        constexpr float Period{64.0f};     // 언덕 하나 + 골짜기 하나의 길이(m)

        FHeightmapData Data{};
        Data.mWidth = Size;
        Data.mHeight = Size;
        Data.mSpacing = 1.0f;
        Data.mMinHeight = -Amplitude;
        Data.mHeightRange = 2.0f * Amplitude;
        Data.mOrigin = {-0.5f * static_cast<float>(Size - 1), -0.5f * static_cast<float>(Size - 1)};
        Data.mRaw.resize(static_cast<Index_t>(Size) * static_cast<Index_t>(Size));

        constexpr float TwoPi{2.0f * std::numbers::pi_v<float>};

        for (Int32 Y{}; Y < Size; ++Y) {
            for (Int32 X{}; X < Size; ++X) {
                const float Height{Amplitude * std::sin(TwoPi * static_cast<float>(X) / Period) * std::cos(TwoPi * static_cast<float>(Y) / Period)};

                // GridToWorld의 역: Raw = (높이 − 최소) / 범위 × 65535
                const float Normalized{std::clamp((Height - Data.mMinHeight) / Data.mHeightRange, 0.0f, 1.0f)};
                Data.mRaw[static_cast<Index_t>(Y) * static_cast<Index_t>(Size) + static_cast<Index_t>(X)] = static_cast<std::uint16_t>(std::lround(Normalized * 65535.0f));
            }
        }

        return Data;
    }
}
