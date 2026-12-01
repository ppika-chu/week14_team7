/**
 * @file HeightFieldShape.cpp
 * @brief PhysX 하이트필드 생성과 Y-up → Z-up 배치를 구현합니다.
 * @ingroup PhysicsRuntime
 */

#include "PhysicsRuntime/HeightFieldShape.h"
#include "PhysicsRuntime/FPhysicsRuntime.h"
#include "PhysicsRuntime/PhysicsConversion.h"

#include <cstddef>

namespace PhysicsRuntime {

    PhysicsRuntime::FHeightFieldPtr CookHeightField(
        PhysicsRuntime::FPhysicsRuntime& Runtime,
        Int32 NumRows, Int32 NumColumns,
        std::span<const std::int16_t> Samples,
        bool DiagonalFromOrigin
    ) {
        physx::PxCooking* Cooking{Runtime.GetCooking()};
        physx::PxPhysics* Physics{Runtime.GetPhysics()};

        if (Cooking == nullptr || Physics == nullptr || NumRows < 2 || NumColumns < 2 || Samples.size() != static_cast<std::size_t>(NumRows) * static_cast<std::size_t>(NumColumns)) {
            return {};
        }

        Core::TArray<physx::PxHeightFieldSample> PxSamples(Samples.size());

        for (std::size_t I{}; I < Samples.size(); ++I) {
            physx::PxHeightFieldSample& Sample{PxSamples[I]};
            Sample.height = Samples[I];
            Sample.materialIndex0 = physx::PxBitAndByte{0, false};
            Sample.materialIndex1 = physx::PxBitAndByte{0, false};

            // 플래그를 켜면 이 샘플이 왼쪽 위인 칸의 대각선이 이 샘플 → 맞은편(r + 1, c + 1)으로 갑니다(PxHeightFieldSample::materialIndex0 설명).
            if (DiagonalFromOrigin) {
                Sample.setTessFlag();
            }
        }

        physx::PxHeightFieldDesc Desc{};
        Desc.format = physx::PxHeightFieldFormat::eS16_TM;
        Desc.nbRows = static_cast<physx::PxU32>(NumRows);
        Desc.nbColumns = static_cast<physx::PxU32>(NumColumns);
        Desc.samples.data = PxSamples.data();
        Desc.samples.stride = sizeof(physx::PxHeightFieldSample);

        return PhysicsRuntime::FHeightFieldPtr{Cooking->createHeightField(Desc, Physics->getPhysicsInsertionCallback())};
    }

    physx::PxQuat GetHeightFieldBasis() {
        // (1, 1, 1)/√3 축 120°: w = cos 60° = 0.5, 벡터부 = (1, 1, 1)/√3 × sin 60° = (0.5, 0.5, 0.5).
        // 로컬 x(행) → 월드 Y, y(높이) → 월드 Z, z(열) → 월드 X.
        return physx::PxQuat{0.5f, 0.5f, 0.5f, 0.5f};
    }

    PhysicsRuntime::FHeightFieldPlacement MakeHeightFieldPlacement(const FTransform& ComponentToWorld, float LocalHeightPerSample) {
        const physx::PxTransform Component{PhysicsRuntime::ToPxTransform(ComponentToWorld)};

        PhysicsRuntime::FHeightFieldPlacement Placement{};
        Placement.mPose = physx::PxTransform{Component.p, (Component.q * GetHeightFieldBasis()).getNormalized()};
        Placement.mRowScale = ComponentToWorld.mScale.y;
        Placement.mColumnScale = ComponentToWorld.mScale.x;
        Placement.mHeightScale = ComponentToWorld.mScale.z * LocalHeightPerSample;

        return Placement;
    }

}
