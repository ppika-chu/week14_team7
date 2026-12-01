/**
 * @file FNavigationSystemModule.h
 * @brief 월드마다 쓸 내비 시스템 만드는 모듈
 * @ingroup NavigationSystem
 */

#pragma once

#include "Engine/AI/INavigationSystemModule.h"
#include <memory>


namespace NavigationSystem {
    /**
     * @brief 내비 시스템을 만들어 주는 모듈
     */
    class FNavigationSystemModule final : public Engine::INavigationSystemModule {
    public:
        std::unique_ptr<Engine::UNavigationSystemBase> AllocateNavigationSystem() override;
    };
}
