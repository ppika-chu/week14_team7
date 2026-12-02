/**
 * @file FNavigationSystem.h
 * @brief 월드마다 쓸 내비 시스템 만들기 
 * @ingroup NavigationSystem
 */

#pragma once

#include "Engine/AI/Navigation/UNavigationSystemBase.h"
#include "Core/Types.h"
#include "recastnavigation/Recast.h"
#include "NavMeshBuild.h"
#include "Engine/DrawDebugHelpers.h"
#include "Engine/AI/Navigation/NavCoordinates.h"
#include "recastnavigation/DetourNavMeshQuery.h"

namespace Engine {
    class AParticleSystemActor;
}

namespace NavigationSystem {
    class FNavigationSystem final : public Engine::UNavigationSystemBase {
    public:
        ~FNavigationSystem() override;
        void InitializeForWorld(Engine::UWorld& World, Engine::ENavigationSystemRunMode Mode) override;

        void CleanUp() override;
        Engine::FPathFindingResult FindPathSync(const Engine::FNavAgentProperties& Agent,
            const Engine::FPathFindingQuery& Query) override;

        void DrawDebugNavigation(Engine::UWorld& World) override;
        void UpdateNavigationGuidance(Engine::UWorld& World) override;
        void SetGuidanceGoal(const std::optional<FVector>& Goal) override;

        void BuildNavigation() override;
        bool SaveNavMesh(const std::filesystem::path& Path, Core::FString& Error) override;
        bool LoadNavMesh(const std::filesystem::path& Path, Core::FString& Error) override;
        bool IsNavMeshReady() const override;
        void SetNavMeshAssetPath(const std::filesystem::path& Path) override;
    private:
        bool BuildNavMesh(const Engine::FNavAgentProperties& Agent);
        void InvalidatePaths();
        void DeactivateScoutFliesFrom(Index_t First);

    private:
        Engine::UWorld* mWorld{};
        Engine::ENavigationSystemRunMode mRunMode{ Engine::ENavigationSystemRunMode::Invalid };
        Core::TArray <Engine::FNavPathWeakPtr> mIssuedPaths{};

        rcCompactHeightfield* mCompact = nullptr;
        bool mNavMeshBuilt{};
        FNavMeshBuildSettings mBuildSettings;
        Engine::FNavAgentProperties mBakedAgent{};

        /**
         * @brief 구운 내비메시를 남겨 둘 에셋 경로입니다. 비어 있으면 저장하지 않습니다.
         */
        std::filesystem::path mNavMeshAssetPath{};

        rcPolyMesh* mPolyMesh = nullptr;
        rcPolyMeshDetail* mPolyDetail = nullptr;
        dtNavMesh* mNavMesh = nullptr;

        dtNavMeshQuery* mNavQuery = nullptr;

        Core::TArray <Engine::AParticleSystemActor*> mScoutFlies{};     // 안내벌레
        Engine::FNavPathSharedPtr mScoutPath{};

        std::optional<FVector> mScoutGoal{};
        Index_t mActiveScoutFlyCount{};

    };
}
