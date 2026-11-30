/**
 * @file ULandscapeHeightfieldCollisionComponent.h
 * @brief 지형 컴포넌트 하나(64×64칸)의 PhysX 하이트필드 충돌 바디입니다.
 * @ingroup Engine
 * 규약
 * - ULandscapeComponent와 같은 시작 칸·같은 위치로 짝을 이룹니다(언리얼과 같음). 렌더는 하지 않습니다.
 * - 하이트필드는 이웃 컴포넌트와 경계 샘플을 공유하는 65 × 65 샘플입니다.
 * - 강체·형상·필터·씬 등록을 이 컴포넌트가 직접 하고, FBodyInstance에는 결과만 넘깁니다(언리얼 LandscapeCollision.cpp:363-540).
 * - 하이트필드는 형상이 참조 횟수로 붙잡습니다. 바디를 해제하면 하이트필드도 함께 해제됩니다.
 */

#pragma once

#include "Core/ReflectionMacros.h"
#include "Engine/Component/UPrimitiveComponent.h"

#include "ULandscapeHeightfieldCollisionComponent.generated.h"

namespace Engine {

    /**
     * @brief 지형 64×64칸 한 덩어리의 충돌을 맡는 컴포넌트입니다. 언리얼 ULandscapeHeightfieldCollisionComponent와 같은 역할입니다.
     * @ingroup Engine
     */
    UCLASS()
    class ULandscapeHeightfieldCollisionComponent final : public Engine::UPrimitiveComponent {
        GENERATED_BODY()

    public:
        /**
         * @brief 시작 칸 (0, 0)으로 시작합니다.
         */
        ULandscapeHeightfieldCollisionComponent();

        /**
         * @brief 컴포넌트를 정리합니다.
         */
        ~ULandscapeHeightfieldCollisionComponent() override;

    public:
        /**
         * @brief 기본 프리미티브 종류입니다. 그리지 않고 바디 셋업도 쓰지 않으므로 이 값은 쓰이지 않습니다.
         * @return Plane입니다.
         */
        Engine::EPrimitiveType GetPrimitiveType() const override;

        /**
         * @brief 충돌 전용이라 그리지 않습니다.
         * @return 항상 false입니다.
         */
        bool ShouldCreateRenderState() const override;

        /**
         * @brief 소유 액터가 지형이면 물리 상태를 만듭니다. 바디 셋업이 없으므로 부모 판정(GetBodySetup)을 쓰지 않습니다.
         * @return 소유 액터가 ALandscape이면 true입니다.
         */
        bool ShouldCreatePhysicsState() const override;

        /**
         * @brief 지형 전체에서 이 컴포넌트가 시작하는 칸 X입니다.
         */
        Int32 GetSectionBaseX() const;

        /**
         * @brief 지형 전체에서 이 컴포넌트가 시작하는 칸 Y입니다.
         */
        Int32 GetSectionBaseY() const;

        /**
         * @brief 시작 칸을 정합니다. 위치는 ALandscape가 함께 맞춥니다.
         * @param[in] X 시작 칸 X입니다. 64의 배수여야 합니다.
         * @param[in] Y 시작 칸 Y입니다. 64의 배수여야 합니다.
         */
        void SetSectionBase(Int32 X, Int32 Y);

    protected:
        /**
         * @brief 하이트필드를 만들고 정적 강체에 붙여 물리 장면에 넣습니다.
         * @details 순서(언리얼 LandscapeCollision.cpp 대응 줄):
         *          샘플·하이트필드(:370) → 자세·배율(:380-388) → 정적 강체(:390-404) → 형상(:411-415) → 달릴 수 있는 면(:418-433)
         *          → userData(:514) → 소유자(:511) → SetPhysicsActor(:512) → ApplyCollisionSettings → 씬 추가(:530) → 하이트필드 손 놓기.
         */
        void OnCreatePhysicsState() override;

    private:
        /**
         * @brief 시작 칸 X입니다(언리얼 SectionBaseX).
         */
        UPROPERTY(Serialize)
        Int32 mSectionBaseX{};

        /**
         * @brief 시작 칸 Y입니다(언리얼 SectionBaseY).
         */
        UPROPERTY(Serialize)
        Int32 mSectionBaseY{};
    };

}
