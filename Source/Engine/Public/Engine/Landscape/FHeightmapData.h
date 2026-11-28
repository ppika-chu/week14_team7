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
 * - 삼각형 분할: 칸 (X, Y)는 (X, Y)-(X + 1, Y + 1) 대각선으로 나눕니다. 렌더·충돌·내비 메시와 높이 질의가 모두 이 방향을 따릅니다.
 */

#pragma once

#include "Core/Types.h"
#include "Core/Math/FVector.h"

#include <algorithm>
#include <cassert>
#include <cmath>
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

        /**
         * @brief 격자 칸의 로컬 공간 노멀을 중앙차분으로 구합니다.
         * @details 이웃 번호를 격자 안으로 클램프하고, 기울기는 클램프한 두 번호 사이의 실제 거리로 나눕니다.
         *          그래서 바깥 끝에서는 한쪽 차분이 되고 기울기가 반으로 줄지 않습니다.
         *          컴포넌트 경계 정점도 하이트맵 전체를 보므로 양쪽 컴포넌트가 같은 노멀을 얻습니다.
         *          Z 스케일을 넣지 않은 로컬 칸 공간 노멀이며, 월드 변환은 셰이더의 역전치 행렬이 맡습니다.
         * @param[in] X 격자 열 번호이며 0 이상 mWidth 미만이어야 합니다.
         * @param[in] Y 격자 줄 번호이며 0 이상 mHeight 미만이어야 합니다.
         * @return 정규화한 로컬 공간 노멀입니다.
         */
        FVector GetLocalNormal(Int32 X, Int32 Y) const {
            assert(X >= 0 && X < mWidth && Y >= 0 && Y < mHeight && "FHeightmapData::GetLocalNormal: grid coordinate out of range");

            const Int32 L{std::max(X - 1, 0)};
            const Int32 R{std::min(X + 1, mWidth - 1)};
            const Int32 D{std::max(Y - 1, 0)};
            const Int32 U{std::min(Y + 1, mHeight - 1)};
            const float Dx{(GetLocalHeight(R, Y) - GetLocalHeight(L, Y)) / static_cast<float>(R - L)};
            const float Dy{(GetLocalHeight(X, U) - GetLocalHeight(X, D)) / static_cast<float>(U - D)};
            const float Length{std::sqrt(Dx * Dx + Dy * Dy + 1.0f)};

            return FVector{-Dx / Length, -Dy / Length, 1.0f / Length};
        }

        /**
         * @brief 칸 사이 위치의 로컬 높이를 삼각형 보간으로 구합니다.
         * @details 한 칸을 (0,0)-(1,1) 대각선으로 나눈 두 삼각형 중 위치가 속한 쪽의 세 꼭짓점을 무게중심 좌표로 섞습니다.
         *          렌더·충돌·내비 메시가 같은 대각선을 써야 보이는 면과 질의 높이가 일치합니다(UE HeightField.cpp:921과 같은 분할).
         *          격자 밖은 실행 중 정상적으로 생기는 상황이므로 assert하지 않고 false를 반환합니다.
         * @param[in] GridX 격자 X 좌표이며 0 이상 mWidth − 1 이하일 때만 성공합니다.
         * @param[in] GridY 격자 Y 좌표이며 0 이상 mHeight − 1 이하일 때만 성공합니다.
         * @param[out] OutLocalHeight 성공했을 때만 채워지는 0~1 로컬 높이입니다.
         * @return 격자 안이면 true, 밖이거나 NaN이면 false입니다.
         */
        bool TryGetInterpolatedLocalHeight(float GridX, float GridY, float& OutLocalHeight) const {
            // NaN도 거르도록 "안에 있다"를 부정합니다.
            if (mWidth < 2 || mHeight < 2 || !(GridX >= 0.0f && GridX <= static_cast<float>(mWidth - 1) && GridY >= 0.0f && GridY <= static_cast<float>(mHeight - 1))) {
                return false;
            }

            // 마지막 줄 위의 점은 바로 앞 칸의 끝(t = 1)으로 처리해 없는 칸을 읽지 않습니다.
            const Int32 X0{std::min(static_cast<Int32>(std::floor(GridX)), mWidth - 2)};
            const Int32 Y0{std::min(static_cast<Int32>(std::floor(GridY)), mHeight - 2)};
            const float Tx{GridX - static_cast<float>(X0)};
            const float Ty{GridY - static_cast<float>(Y0)};
            const float Q11{GetLocalHeight(X0, Y0)};
            const float Q22{GetLocalHeight(X0 + 1, Y0 + 1)};

            if (Tx < Ty) {
                OutLocalHeight = (1.0f - Ty) * Q11 + (Ty - Tx) * GetLocalHeight(X0, Y0 + 1) + Tx * Q22;
            } else {
                OutLocalHeight = (1.0f - Tx) * Q11 + (Tx - Ty) * GetLocalHeight(X0 + 1, Y0) + Ty * Q22;
            }

            return true;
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
