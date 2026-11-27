/**
 * @file FHeightmapData.cpp
 * @brief FHeightmapData의 격자 → 월드 변환을 구현합니다.
 * @ingroup Engine
 */

#include "Engine/Landscape/FHeightmapData.h"

namespace Engine {

    FVector FHeightmapData::GridToWorld(Int32 X, Int32 Y) const {
        const std::uint16_t Raw{mRaw[static_cast<Index_t>(Y) * static_cast<Index_t>(mWidth) + static_cast<Index_t>(X)]};
        const float Z{mMinHeight + static_cast<float>(Raw) / 65535.0f * mHeightRange};
        return {mOrigin.x + static_cast<float>(X) * mSpacing, mOrigin.y + static_cast<float>(Y) * mSpacing, Z};
    }
}
