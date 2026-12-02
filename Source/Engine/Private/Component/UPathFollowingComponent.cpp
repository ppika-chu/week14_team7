/**
 * @file UPathFollowingComponent.cpp
 * @brief 내비 경로의 코너를 차례로 따라가며 이번 프레임에 원하는 이동 속도를 계산합니다.
 * @ingroup Engine
 */

#include "Engine/Component/UPathFollowingComponent.h"
#include "Engine/AActor.h"
#include "Engine/UWorld.h"
#include "Engine/AI/Navigation/UNavigationSystemBase.h"
#include "Engine/Component/UNavMovementComponent.h"
#include "Engine/Component/UCapsuleComponent.h"
#include "Core/Log/Log.h"
#include "CoreUObject/Reflection/Cast.h"

#include <cmath>
#include "Engine/Component/UCharacterMovementComponent.h"

namespace Engine {

    namespace {

        DEFINE_LOG_CATEGORY_STATIC(LogPathFollowing, Log, All);

        /** @brief Z를 버린 수평 벡터입니다. 경로 점은 바닥, 액터 위치는 캡슐 중심이라 높이는 비교하지 않습니다. */
        FVector Planar(const FVector& Vector) {
            return {Vector.x, Vector.y, 0.0f};
        }

        /** @brief 막힘 검사 구간 길이(초)입니다(언리얼 BlockDetectionInterval에 해당). */
        constexpr float BlockCheckInterval{1.0f};

        /** @brief 한 구간 동안 이보다 적게 움직이면 막힌 것으로 봅니다(m, 언리얼 BlockDetectionDistance에 해당). */
        constexpr float BlockCheckDistance{0.05f};

        /** @brief 0보다 큰 유한한 값인지 검사합니다. */
        bool IsPositiveFinite(float Value) {
            return std::isfinite(Value) && Value > 0.0f;
        }

    }

    Engine::UPathFollowingComponent::UPathFollowingComponent() = default;

    Engine::UPathFollowingComponent::~UPathFollowingComponent() = default;

    /**
     * @details 진행 중이던 이동은 RequestMove가 Aborted로 끝냅니다. 길을 못 찾으면 이전 목적지로 계속 가지 않게 AbortMove합니다.
     */
    bool Engine::UPathFollowingComponent::SimpleMoveToLocation(const FVector& Goal) {
        Engine::UWorld* World{GetWorld()};
        const Engine::AActor* Owner{GetOwner()};
        Engine::UNavigationSystemBase* Navigation{World != nullptr ? World->GetNavigationSystem() : nullptr};

        mMoveGoal = Goal;
        mMoveGoalQuery.reset();

        if (Owner == nullptr || Navigation == nullptr || !Goal.IsFinite()) {
            MACAW_LOG(LogPathFollowing, Warning, "Cannot find a path: {}", Navigation == nullptr ? "no navigation system" : "no owner or invalid goal");

            if (Navigation != nullptr) {
                Navigation->SetGuidanceGoal(std::nullopt);
            }

            AbortMove();

            return false;
        }

       
        const FVector Start{Owner->GetActorLocation()};
        const Engine::FNavAgentProperties Agent{MakeAgentProperties(*Owner)};
        mMoveGoalQuery = Navigation->FindPathSync(Agent, Engine::FPathFindingQuery{Start, Goal});

        const Index_t PointCount{mMoveGoalQuery->mPath != nullptr ? mMoveGoalQuery->mPath->mPathPoints.size() : 0};
        MACAW_LOG(LogPathFollowing, Log, "Path ({:.2f}, {:.2f}, {:.2f}) -> ({:.2f}, {:.2f}, {:.2f}): {}, {} points",
                  Start.x, Start.y, Start.z, Goal.x, Goal.y, Goal.z, mMoveGoalQuery->mResult == Engine::ENavigationQueryResult::Success ? "Success" : "Fail", PointCount);

        if (mMoveGoalQuery->mResult != Engine::ENavigationQueryResult::Success || !RequestMove(mMoveGoalQuery->mPath, Agent)) {
            AbortMove();

            return false;
        }

        Navigation->SetGuidanceGoal(Goal);

        return true;
    }

    const std::optional<FVector>& Engine::UPathFollowingComponent::GetMoveGoal() const {
        return mMoveGoal;
    }

    const std::optional<Engine::FPathFindingResult>& Engine::UPathFollowingComponent::GetMoveGoalQuery() const {
        return mMoveGoalQuery;
    }

    Engine::FNavAgentProperties Engine::UPathFollowingComponent::MakeAgentProperties(const Engine::AActor& Actor) {
        Engine::FNavAgentProperties Agent{};

        for (const auto& Component : Actor.GetComponents()) {
            if (const auto* Capsule{CoreUObject::Cast<Engine::UCapsuleComponent>(Component.get())}) {
                Agent.mAgentRadius = Capsule->GetScaledCapsuleRadius().GetBase();
                Agent.mAgentHeight = Capsule->GetScaledCapsuleHalfHeight().GetBase() * 2.0f;

                if (const auto* Movement{ CoreUObject::Cast<Engine::UCharacterMovementComponent>(Component.get()) }) {
                    Agent.mAgentStepHeight = Movement->GetMaxStepHeight();
                }
            }
        }

        return Agent;
    }

    /**
     * @details 한 프레임에 여러 코너를 지날 수 있으므로(코너가 촘촘하거나 반경이 크면) 도착한 코너는 반복해서 건너뜁니다.
     */
    void Engine::UPathFollowingComponent::Tick(float DeltaTime) {
        mMoveVelocity = {};

        const Engine::UWorld* World{GetWorld()};
        const Engine::AActor* Owner{GetOwner()};

        if (mStatus != Engine::EPathFollowingStatus::Moving || World == nullptr || Owner == nullptr || (World->GetWorldType() != Engine::EWorldType::Game && World->GetWorldType() != Engine::EWorldType::PIE)) {
            return;
        }

        // 내비메시를 다시 구우면 내준 경로가 무효가 됩니다. 다시 질의하는 것은 요청한 쪽의 몫입니다.
        if (mPath == nullptr || !mPath->IsValid()) {
            Finish(Engine::EPathFollowingResult::Invalid);

            return;
        }

        const Core::TArray<FVector>& Points{mPath->mPathPoints};
        const FVector Location{Owner->GetActorLocation()};
        FVector ToCorner{Planar(Points[mNextPathIndex] - Location)};

        // 경로 점은 바닥 높이이고 액터 위치는 캡슐 중심이라, 발 높이(중심 − 키의 절반)와 비교합니다.
        // 높이 차가 캡슐 반높이 이내여야 도착입니다(언리얼 HasReachedInternal의 AgentHalfHeight 검사).
        // 예: 키 1.8m면 반높이 0.9m. 다리 아래에서 위층 코너와 수평으로 겹쳐도 높이 차가 3m면 도착이 아닙니다.
        const float HalfHeight{mAgent.mAgentHeight * 0.5f};
        const float FootZ{Location.z - HalfHeight};
        const auto IsHeightReached{[&Points, this, FootZ, HalfHeight] {
            return std::abs(Points[mNextPathIndex].z - FootZ) <= HalfHeight;
        }};

        // 도착 반경 안의 코너는 지나갑니다. 마지막 코너에 도착하면 성공입니다.
        while (ToCorner.Length() <= mAcceptanceRadius && IsHeightReached()) {
            if (++mNextPathIndex >= Points.size()) {
                Finish(Engine::EPathFollowingResult::Success);

                return;
            }

            ToCorner = Planar(Points[mNextPathIndex] - Location);
        }

        // 막힘 검사: 1초마다 구간 시작 위치에서 수평으로 5cm도 못 갔으면 벽이나 턱에 걸린 것으로 보고 멈춥니다.
        // 예: 벽에 대고 미끄러지지도 못하면 1초 뒤 Blocked입니다. 첫 Tick은 시작 위치만 잡습니다.
        if (mBlockCheckElapsed < 0.0f) {
            mBlockCheckLocation = Location;
            mBlockCheckElapsed = 0.0f;
        } else {
            mBlockCheckElapsed += DeltaTime;

            if (mBlockCheckElapsed >= BlockCheckInterval) {
                if (Planar(Location - mBlockCheckLocation).Length() < BlockCheckDistance) {
                    // 처음 막히면 지금 위치에서 한 번 다시 찾아 봅니다. 다시 막히거나 길이 없으면 멈춥니다.
                    if (!TryRepath(Location)) {
                        Finish(Engine::EPathFollowingResult::Blocked);
                    }

                    return;
                }

                mBlockCheckLocation = Location;
                mBlockCheckElapsed = 0.0f;
            }
        }

        mMoveVelocity = ToCorner.Normalized() * mMaxSpeed;

        // 이동 컴포넌트에 직접 요청합니다(언리얼 FollowPathSegment → RequestPathMove). 스크립트 없이 엔진만으로 걷습니다.
        // 요청은 이동 컴포넌트가 다음 갱신에 한 번 쓰고 지우므로 매 Tick 다시 넣습니다. 속력은 그쪽 최고 속력으로 제한됩니다.
        if (Engine::UNavMovementComponent* Movement{FindNavMovement()}; Movement != nullptr) {
            Movement->RequestDirectMove(mMoveVelocity, false);
        }
    }

    Engine::UNavMovementComponent* Engine::UPathFollowingComponent::FindNavMovement() const {
        const Engine::AActor* Owner{GetOwner()};

        if (Owner == nullptr) {
            return nullptr;
        }

        for (const auto& Component : Owner->GetComponents()) {
            if (auto* Movement{CoreUObject::Cast<Engine::UNavMovementComponent>(Component.get())}) {
                return Movement;
            }
        }

        return nullptr;
    }

    bool Engine::UPathFollowingComponent::RequestMove(const Engine::FNavPathSharedPtr& Path, const Engine::FNavAgentProperties& Agent) {
        if (Path == nullptr || !Path->IsValid()) {
            return false;
        }

        // 진행 중이던 이동은 새 클릭에 밀려 중단된 것으로 남깁니다(언리얼도 같은 순서).
        if (mStatus == Engine::EPathFollowingStatus::Moving) {
            Finish(Engine::EPathFollowingResult::Aborted);
        }

        mPath = Path;
        mNextPathIndex = 1;
        mStatus = Engine::EPathFollowingStatus::Moving;
        mAgent = Agent;
        bRepathed = false;
        // 새 경로마다 막힘 검사를 처음부터 합니다. 시작 위치는 첫 Tick에서 잡습니다.
        mBlockCheckElapsed = -1.0f;

        return true;
    }

    /**
     * @details 목적지는 지금 경로의 끝 점입니다. 출발이 바뀌면 Detour가 다른 코너를 고를 수 있어 걸린 모서리를 돌아갈 수 있습니다.
     *          예: 기둥 모서리에 걸렸으면 지금 위치 기준으로 다시 찾은 길은 그 모서리를 피해 갑니다.
     */
    bool Engine::UPathFollowingComponent::TryRepath(const FVector& Location) {
        Engine::UWorld* World{GetWorld()};
        Engine::UNavigationSystemBase* Navigation{World != nullptr ? World->GetNavigationSystem() : nullptr};

        if (bRepathed || Navigation == nullptr || mPath == nullptr || mPath->mPathPoints.empty()) {
            return false;
        }

        const FVector Goal{mPath->mPathPoints.back()};
        const Engine::FPathFindingResult Result{Navigation->FindPathSync(mAgent, Engine::FPathFindingQuery{Location, Goal})};

        if (Result.mResult != Engine::ENavigationQueryResult::Success || Result.mPath == nullptr || !Result.mPath->IsValid() || Result.mPath->mPathPoints.size() < 2) {
            return false;
        }

        mPath = Result.mPath;
        mNextPathIndex = 1;
        bRepathed = true;
        mBlockCheckElapsed = -1.0f;

        return true;
    }

    void Engine::UPathFollowingComponent::AbortMove() {
        if (mStatus == Engine::EPathFollowingStatus::Moving) {
            Finish(Engine::EPathFollowingResult::Aborted);
        }
    }

    const FVector& Engine::UPathFollowingComponent::GetMoveVelocity() const {
        return mMoveVelocity;
    }

    Engine::EPathFollowingStatus Engine::UPathFollowingComponent::GetStatus() const {
        return mStatus;
    }

    Engine::EPathFollowingResult Engine::UPathFollowingComponent::GetLastResult() const {
        return mLastResult;
    }

    const Engine::FNavPathSharedPtr& Engine::UPathFollowingComponent::GetPath() const {
        return mPath;
    }

    Index_t Engine::UPathFollowingComponent::GetNextPathIndex() const {
        return mNextPathIndex;
    }

    float Engine::UPathFollowingComponent::GetAcceptanceRadius() const {
        return mAcceptanceRadius;
    }

    bool Engine::UPathFollowingComponent::SetAcceptanceRadius(float Radius) {
        if (!IsPositiveFinite(Radius)) {
            return false;
        }

        mAcceptanceRadius = Radius;

        return true;
    }

    float Engine::UPathFollowingComponent::GetMaxSpeed() const {
        return mMaxSpeed;
    }

    bool Engine::UPathFollowingComponent::SetMaxSpeed(float Speed) {
        if (!IsPositiveFinite(Speed)) {
            return false;
        }

        mMaxSpeed = Speed;

        return true;
    }

    void Engine::UPathFollowingComponent::Finish(Engine::EPathFollowingResult Result) {
        mStatus = Engine::EPathFollowingStatus::Idle;
        mLastResult = Result;
        mPath.reset();
        mNextPathIndex = 0;
        mMoveVelocity = {};
        mBlockCheckElapsed = -1.0f;

        if (Engine::UWorld * World{ GetWorld() }) {
            if (Engine::UNavigationSystemBase * Navigation{ World->GetNavigationSystem() }) {
                Navigation->SetGuidanceGoal(std::nullopt);
            }
        }
    }

}
