/**
 * @file HeightFieldShape.h
 * @brief Z-up 엔진 격자 샘플로 PhysX 하이트필드를 만들고 월드에 놓는 자세를 계산합니다.
 * @ingroup PhysicsRuntime
 * 규약
 * - PhysX 하이트필드 로컬 축은 행 = x, 높이 = y, 열 = z(Y-up)입니다(PxHeightFieldSample.h).
 * - 행 r = 엔진 격자 Y, 열 c = 엔진 격자 X로 대응시킵니다. 그래서 샘플 번호 r × 열 수 + c가 엔진 행 우선 배열 Y × W + X와 같습니다.
 * - 로컬 축을 (1, 1, 1) 축 120° 회전 q = (0.5, 0.5, 0.5, 0.5)로 돌려 x → 월드 Y, y → 월드 Z, z → 월드 X로 보냅니다.
 *   축을 맞바꾸는 거울 변환(행렬식 −1)이 아니라 회전(행렬식 +1)이라 면의 앞뒤가 뒤집히지 않습니다.
 * - 대각선은 각 칸의 (0,0) → (1,1)입니다. 샘플마다 tess 플래그를 켜서 맞춥니다(엔진 렌더·높이 질의와 같은 분할).
 */

#pragma once

#include "Core/Types.h"
#include "Core/Math/FTransform.h"
#include "PhysicsRuntime/FPhysXRelease.h"

#include <PxPhysicsAPI.h>
#include <cstdint>
#include <memory>
#include <span>

namespace PhysicsRuntime {

    class FPhysicsRuntime;

    /**
     * @brief release()로 해제되는 하이트필드 소유 포인터입니다. PxHeightField는 씬이 아니라 PxPhysics가 갖고 있어 소유자가 직접 해제해야 합니다.
     */
    using FHeightFieldPtr = std::unique_ptr<physx::PxHeightField, PhysicsRuntime::FPhysXRelease>;

    /**
     * @brief 하이트필드 형상을 월드에 놓는 데 필요한 자세와 축별 배율입니다.
     * @ingroup PhysicsRuntime
     */
    struct FHeightFieldPlacement {
        /**
         * @brief 형상의 월드 자세입니다. 회전 = 컴포넌트 회전 × Y-up → Z-up 회전, 위치 = 컴포넌트 위치입니다.
         */
        physx::PxTransform mPose{physx::PxIdentity};

        /**
         * @brief 행 한 칸의 월드 길이(m)입니다. 행 방향이 월드 Y이므로 스케일 Y입니다.
         */
        float mRowScale{1.0f};

        /**
         * @brief 열 한 칸의 월드 길이(m)입니다. 열 방향이 월드 X이므로 스케일 X입니다.
         */
        float mColumnScale{1.0f};

        /**
         * @brief 샘플 값 1당 월드 높이(m)입니다. 스케일 Z × 로컬 높이 배율입니다.
         */
        float mHeightScale{1.0f};
    };

    /**
     * @brief 행 우선 16bit 부호 있는 샘플로 하이트필드를 만듭니다.
     * @param[in] Runtime 초기화된 물리 런타임입니다.
     * @param[in] NumRows 행 수(엔진 격자 Y 방향 샘플 수)이며 2 이상이어야 합니다.
     * @param[in] NumColumns 열 수(엔진 격자 X 방향 샘플 수)이며 2 이상이어야 합니다.
     * @param[in] Samples 길이 NumRows × NumColumns인 높이 샘플입니다. Samples[r × NumColumns + c]입니다.
     * @param[in] DiagonalFromOrigin true면 칸마다 (0,0) → (1,1) 대각선(엔진 규약), false면 PhysX 기본 대각선(반대 방향)입니다. false는 검증용입니다.
     * @return 만든 하이트필드이며, 입력이 잘못됐거나 생성에 실패하면 nullptr입니다.
     */
    PhysicsRuntime::FHeightFieldPtr CookHeightField(
        PhysicsRuntime::FPhysicsRuntime& Runtime, 
        Int32 NumRows, Int32 NumColumns, 
        std::span<const std::int16_t> Samples, 
        bool DiagonalFromOrigin = true
    );

    /**
     * @brief Z-up 컴포넌트 변환으로 하이트필드의 자세와 축별 배율을 계산합니다.
     * @param[in] ComponentToWorld 격자 (0, 0) 샘플이 놓일 컴포넌트의 월드 변환입니다. 스케일 X, Y = 칸 간격, 스케일 Z = 높이 배율입니다.
     * @param[in] LocalHeightPerSample 샘플 값 1당 로컬 높이입니다. 예: 엔진 지형은 1/128입니다.
     * @return 자세와 배율입니다.
     */
    PhysicsRuntime::FHeightFieldPlacement MakeHeightFieldPlacement(const FTransform& ComponentToWorld, float LocalHeightPerSample);

    /**
     * @brief 엔진 Z-up 공간을 PhysX 하이트필드 Y-up 로컬 공간으로 보내는 회전입니다. (1, 1, 1) 축 120° 회전입니다.
     */
    physx::PxQuat GetHeightFieldBasis();

}
