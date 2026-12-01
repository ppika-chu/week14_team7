/**
 * @file ULandscapeHeightfieldCollisionComponent.cpp
 * @brief 지형 한 덩어리의 하이트필드 충돌 바디를 만들고 해제합니다.
 * @ingroup Engine
 */

#include "Engine/Landscape/ULandscapeHeightfieldCollisionComponent.h"
#include "Engine/Landscape/ALandscape.h"
#include "Engine/Landscape/FHeightmapData.h"
#include "Engine/Landscape/ULandscapeComponent.h"
#include "Engine/UWorld.h"
#include "Engine/EPrimitiveType.h"
#include "CoreUObject/Reflection/Cast.h"
#include "Core/Log/Log.h"
#include "PhysicsRuntime/FBodyInstance.h"
#include "PhysicsRuntime/FPhysicsRuntime.h"
#include "PhysicsRuntime/FPhysicsScene.h"
#include "PhysicsRuntime/FVehicleManager.h"
#include "PhysicsRuntime/HeightFieldShape.h"

#include <memory>

namespace Engine {

    DEFINE_LOG_CATEGORY_STATIC(LogLandscapeCollision, Log, All);

    Engine::ULandscapeHeightfieldCollisionComponent::ULandscapeHeightfieldCollisionComponent() = default;

    Engine::ULandscapeHeightfieldCollisionComponent::~ULandscapeHeightfieldCollisionComponent() = default;

    Engine::EPrimitiveType Engine::ULandscapeHeightfieldCollisionComponent::GetPrimitiveType() const {
        return Engine::EPrimitiveType::Plane;
    }

    bool Engine::ULandscapeHeightfieldCollisionComponent::ShouldCreateRenderState() const {
        return false;
    }

    bool Engine::ULandscapeHeightfieldCollisionComponent::ShouldCreatePhysicsState() const {
        return CoreUObject::Cast<Engine::ALandscape>(GetOwner()) != nullptr;
    }

    Int32 Engine::ULandscapeHeightfieldCollisionComponent::GetSectionBaseX() const {
        return mSectionBaseX;
    }

    Int32 Engine::ULandscapeHeightfieldCollisionComponent::GetSectionBaseY() const {
        return mSectionBaseY;
    }

    void Engine::ULandscapeHeightfieldCollisionComponent::SetSectionBase(Int32 X, Int32 Y) {
        mSectionBaseX = X;
        mSectionBaseY = Y;
    }

    void Engine::ULandscapeHeightfieldCollisionComponent::OnCreatePhysicsState() {
        PhysicsRuntime::FBodyInstance& Body{GetMutableBodyInstance()};
        auto* Landscape{CoreUObject::Cast<Engine::ALandscape>(GetOwner())};
        PhysicsRuntime::FPhysicsScene* Scene{GetWorld() != nullptr ? GetWorld()->GetPhysicsScene() : nullptr};
        PhysicsRuntime::FPhysicsRuntime* Runtime{Scene != nullptr ? Scene->GetRuntime() : nullptr};

        // 이미 바디가 있으면 다시 만들지 않습니다.
        if (Body.IsValidBodyInstance() || Landscape == nullptr || Scene == nullptr || Runtime == nullptr || Scene->GetScene() == nullptr) {
            return;
        }

        Landscape->EnsureHeightmapResolved();

        // 65 × 65 샘플(경계 공유)로 하이트필드를 만듭니다.
        constexpr Int32 Size{Engine::ULandscapeComponent::ComponentSizeQuads + 1};
        const Core::TArray<std::int16_t> Samples{Engine::BuildHeightFieldSamples(*Landscape->GetHeightmap(), mSectionBaseX, mSectionBaseY, Size)};
        PhysicsRuntime::FHeightFieldPtr HeightField{PhysicsRuntime::CookHeightField(*Runtime, Size, Size, Samples)};

        if (HeightField == nullptr) {
            UE_LOG(LogLandscapeCollision, Warning, "Landscape collision '{}' cannot cook a height field at section ({}, {}).", GetName(), mSectionBaseX, mSectionBaseY);

            return;
        }

        // 자세(Y-up → Z-up 회전 포함)와 축별 배율.
        const PhysicsRuntime::FHeightFieldPlacement Placement{PhysicsRuntime::MakeHeightFieldPlacement(GetTransform(), Engine::FHeightmapData::LocalZScale)};
        const physx::PxHeightFieldGeometry Geometry{HeightField.get(), physx::PxMeshGeometryFlags{}, Placement.mHeightScale, Placement.mRowScale, Placement.mColumnScale};

        if (!Geometry.isValid() || !Placement.mPose.isValid()) {
            UE_LOG(LogLandscapeCollision, Warning, "Landscape collision '{}' has an invalid scale or pose.", GetName());

            return;
        }

        // 정적 강체.
        physx::PxPhysics& Physics{*Runtime->GetPhysics()};
        std::unique_ptr<physx::PxRigidActor, PhysicsRuntime::FPhysXRelease> Actor{Physics.createRigidStatic(Placement.mPose)};

        if (Actor == nullptr) {
            return;
        }

        // 형상을 만들어 붙입니다. 이때 형상이 하이트필드 참조를 하나 잡습니다(1 → 2).
        physx::PxShape* Shape{physx::PxRigidActorExt::createExclusiveShape(*Actor, Geometry, *Runtime->GetDefaultMaterial())};

        if (Shape == nullptr) {
            UE_LOG(LogLandscapeCollision, Warning, "Landscape collision '{}' cannot create a height field shape.", GetName());

            return;
        }

        // 형상별 필터 중 지형만의 것: 차량 바퀴가 밟을 수 있는 면(쿼리 word3의 31번 비트, OR).
        PhysicsRuntime::FVehicleManager::SetDrivableSurface(*Shape, true);

        // userData, 소유자, 강체. 소유자를 먼저 기록해도 SetPhysicsActor가 지우지 않습니다.
        Actor->userData = &Body;
        Body.SetOwnerComponent(this);
        physx::PxRigidActor* RawActor{Actor.get()};
        Body.SetPhysicsActor(std::move(Actor), *Scene);

        // word0(응답 값 대입)과 쿼리·시뮬레이션 참여 플래그. mActor가 있어야 형상을 돌 수 있으므로 SetPhysicsActor 뒤입니다.
        Body.ApplyCollisionSettings();

        // 씬에 넣습니다.
        Scene->GetScene()->addActor(*RawActor);

        // 함수가 끝나며 HeightField가 release()됩니다(2 → 1). 이제 형상만 하이트필드를 붙잡고 있습니다.
    }

}
