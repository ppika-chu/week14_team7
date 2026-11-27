/**
 * @file FHeightmapData.h
 * @brief 지형의 단일 높이 원천인 16bit 하이트맵 격자 데이터입니다.
 * @ingroup Engine
 *
 * 규약 (Day 3부터는 4명 합의 없이 수정하지 않습니다)
 * - 저장 순서: 행 우선. mRaw[mWidth * Y + X]. PNG 첫 줄이 격자 Y = 0이며 뒤집지 않습니다. SplatMap도 같은 규약을 따릅니다.
 * - 크기: 가로·세로 칸 수는 64n + 1 (예: 513, 1025)입니다.
 * - 로컬 단위: X·Y는 칸 번호, Z는 칸 값 / 65535 (0~1)입니다.
 * - 월드 변환: 이 구조체는 월드 위치를 모릅니다. ALandscape의 액터 트랜스폼이 담당합니다.
 *   스케일 X·Y = 칸 간격(m), 스케일 Z = 높이 범위(m), 위치 = 격자 (0, 0)의 월드 XY와 최저 높이(m)입니다.
 *   월드 → 칸 변환은 FTransform::InverseTransformPosition을 사용합니다.
 */

#pragma once

#include "Core/Types.h"

#include <cassert>
#include <cstddef>
#include <cstdint>

namespace Engine {

    /**
     * @brief 하이트맵 한 장의 칸 수와 16bit 높이 비율 값을 담습니다.
     */
    struct FHeightmapData {
    public:
        /**
         * @brief 격자 칸의 16bit 원본 값을 반환합니다.
         * @param[in] X 격자 열 번호이며 0 이상 mWidth 미만이어야 합니다.
         * @param[in] Y 격자 줄 번호이며 0 이상 mHeight 미만이어야 합니다.
         * @return 0~65535 사이의 원본 높이 비율 값입니다.
         */
        std::uint16_t GetRaw(Int32 X, Int32 Y) const {
            assert(X >= 0 && X < mWidth && Y >= 0 && Y < mHeight && "FHeightmapData::GetRaw: grid coordinate out of range");

            return mRaw[static_cast<std::size_t>(mWidth) * static_cast<std::size_t>(Y) + static_cast<std::size_t>(X)];
        }

        /**
         * @brief 격자 칸의 로컬 높이를 0~1 범위로 반환합니다.
         * @param[in] X 격자 열 번호이며 0 이상 mWidth 미만이어야 합니다.
         * @param[in] Y 격자 줄 번호이며 0 이상 mHeight 미만이어야 합니다.
         * @return 원본 값 / 65535인 로컬 높이입니다.
         */
        float GetLocalHeight(Int32 X, Int32 Y) const {
            assert(X >= 0 && X < mWidth && Y >= 0 && Y < mHeight && "FHeightmapData::GetLocalHeight: grid coordinate out of range");

            return static_cast<float>(GetRaw(X, Y)) / 65535.0f;
        }

    public:
        /**
         * @brief 가로(X 방향) 칸 수입니다.
         */
        Int32 mWidth{};

        /**
         * @brief 세로(Y 방향) 칸 수입니다.
         */
        Int32 mHeight{};

        /**
         * @brief 행 우선으로 저장한 16bit 높이 비율 값이며 길이는 mWidth × mHeight입니다.
         */
        Core::TArray<std::uint16_t> mRaw{};
    };

}
