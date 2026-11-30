/**
 * @file FNavigationSystem.h
 * @brief 월드마다 쓸 내비 시스템 만들기 
 * @ingroup NavigationSystem
 */

#pragma once

#include "Engine/AI/Navigation/UNavigationSystemBase.h"
#include "Core/Types.h"


namespace NavigationSystem {
    class FNavigationSystem final : public Engine::UNavigationSystemBase {
    public:
        ~FNavigationSystem() override;
        void InitializeForWorld(Engine::UWorld& World, Engine::ENavigationSystemRunMode Mode) override;

        void CleanUp() override;
        Engine::FPathFindingResult FindPathSync(const Engine::FNavAgentProperties& Agent,
            const Engine::FPathFindingQuery& Query) override;

    private:
        Engine::UWorld* mWorld{};
        Engine::ENavigationSystemRunMode mRunMode{ Engine::ENavigationSystemRunMode::Invalid };
        Core::TArray <Engine::FNavPathWeakPtr> mIssuedPaths{};
    };
}
