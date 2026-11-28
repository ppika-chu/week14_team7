/**
 * @file FNavAgentProperties.h
 * @brief 길 찾기와 이동이 함께 가정하는 에이전트(캐릭터 캡슐)의 몸 크기와 계단 높이입니다.
 * @ingroup Engine
 * 규약 (Day 3부터는 4명 합의 없이 수정하지 않습니다)
 * - 구조는 언리얼 NavigationTypes.h의 FNavAgentProperties를 따릅니다. 단위는 m입니다.
 * - 반경·높이의 원천은 캡슐 컴포넌트입니다. UNavMovementComponent::UpdateNavAgent가 OnRegister에서 한 번,
 *   캡슐의 PostEditChangeProperty에서 반경이나 높이가 바뀔 때 다시 복사합니다.
 * - 계단 높이는 음수(-1)이면 내비메시 설정 값을 그대로 쓰고, 0 이상이면 이 에이전트만의 덮어쓰기 값입니다.
 * - 최대 경사는 이 구조체에 없습니다. 내비메시 설정이 갖습니다.
 */

#pragma once

namespace Engine {

    /**
     * @brief 길 찾기와 이동이 함께 가정하는 에이전트의 몸 크기와 계단 높이입니다.
     * @ingroup Engine
     */
    struct FNavAgentProperties {
    public:
        /**
         * @brief 계단 높이를 이 에이전트가 직접 정했는지 반환합니다.
         * @return 0 이상이면 true, 음수(내비메시 설정 값 사용)이면 false입니다.
         */
        bool HasStepHeightOverride() const {
            return mAgentStepHeight >= 0.0f;
        }

    public:
        /**
         * @brief 길 찾기에 쓰는 캡슐 반경(m)입니다. 내비메시는 벽에서 이 거리만큼 깎여 만들어집니다.
         */
        float mAgentRadius{0.4f};

        /**
         * @brief 길 찾기에 쓰는 캡슐 전체 높이(m)입니다. 캡슐 절반 높이 × 2에서 복사합니다.
         */
        float mAgentHeight{1.8f};

        /**
         * @brief 점프 없이 올라설 수 있는 턱의 최대 높이(m)입니다. 음수이면 내비메시 설정 값을 씁니다.
         */
        float mAgentStepHeight{-1.0f};
    };

}
