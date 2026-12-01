/**
 * @file PhysicsConversion.cpp
 * @brief 엔진 수학 타입과 PhysX 수학 타입 사이의 변환을 제공합니다.
 * @ingroup PhysicsRuntime
 */

#include "Core/Types.h"
#include "Core/Literals/UnitLiterals.h"
#include "PhysicsRuntime/PhysicsConversion.h"

#include <limits>

using namespace Core::Literals;

namespace PhysicsRuntime {

    /**
     * @brief 엔진 벡터를 PhysX 벡터로 변환합니다.
     */
    physx::PxVec3 ToPxVec3(const FVector& Vector) {
        return physx::PxVec3{Vector.x, Vector.y, Vector.z};
    }

    /**
     * @brief PhysX 벡터를 엔진 벡터로 변환합니다.
     */
    FVector ToFVector(const physx::PxVec3& Vector) {
        return FVector{Vector.x, Vector.y, Vector.z};
    }

    /**
     * @brief 엔진 쿼터니언을 PhysX 쿼터니언으로 변환합니다.
     */
    physx::PxQuat ToPxQuat(const FQuat& Quat) {
        return physx::PxQuat{Quat.x, Quat.y, Quat.z, Quat.w};
    }

    /**
     * @brief PhysX 쿼터니언을 엔진 쿼터니언으로 변환합니다.
     */
    FQuat ToFQuat(const physx::PxQuat& Quat) {
        return FQuat{Quat.x, Quat.y, Quat.z, Quat.w};
    }

    /**
     * @brief 엔진 변환의 위치와 회전을 PhysX 변환으로 변환합니다.
     */
    physx::PxTransform ToPxTransform(const FTransform& Transform) {
        return physx::PxTransform{PhysicsRuntime::ToPxVec3(Transform.mLocation), PhysicsRuntime::ToPxQuat(Transform.mRotation.Normalized())};
    }

    /**
     * @brief PhysX 변환과 별도로 보관한 스케일로 엔진 변환을 만듭니다.
     */
    FTransform ToFTransform(const physx::PxTransform& Transform, const FVector& Scale) {
        return FTransform{PhysicsRuntime::ToFVector(Transform.p), PhysicsRuntime::ToFQuat(Transform.q), Scale};
    }

    /**
     * @brief 엔진의 로컬 Z축 캡슐을 PhysX의 로컬 X축 캡슐로 맞추는 회전을 반환합니다.
     */
    physx::PxQuat GetSphylBasis() {
        return physx::PxQuat{-(90_deg).GetBase(), physx::PxVec3{0.0f, 1.0f, 0.0f}};
    }

    /**
     * @brief 캡슐·구 sweep 결과에서 접촉 법선 대신 실제로 맞은 면의 법선을 구합니다.
     */
    FVector FindGeomOpposingNormal(physx::PxGeometryType::Enum SweptType, const physx::PxSweepHit& Hit, const physx::PxVec3& TraceDirection) {
        const physx::PxVec3 ContactNormal{Hit.normal};

        if ((SweptType != physx::PxGeometryType::eCAPSULE && SweptType != physx::PxGeometryType::eSPHERE) || Hit.shape == nullptr || Hit.actor == nullptr) {
            return ToFVector(ContactNormal);
        }

        const physx::PxTransform ShapePose{physx::PxShapeExt::getGlobalPose(*Hit.shape, *Hit.actor)};
        const physx::PxGeometryHolder Geometry{Hit.shape->getGeometry()};

        switch (Geometry.getType()) {
        case physx::PxGeometryType::eBOX: {
            // 모서리에 닿으면 접촉 법선에 두 면 이상의 성분이 섞입니다. 그중 이동 방향과 가장 반대인 면을 고릅니다.
            // 예: 아래로 쓸다 윗면 모서리에 닿으면 접촉 법선 (0.92, 0, 0.38)에서 +X(내적 0)보다 +Z(내적 −1)를 고릅니다.
            constexpr float KindaSmallNumber{1.0e-4f};
            const physx::PxVec3 LocalNormal{ShapePose.q.rotateInv(ContactNormal)};
            const physx::PxVec3 LocalDirection{ShapePose.q.rotateInv(TraceDirection)};
            physx::PxVec3 BestNormal{LocalNormal};
            float BestOpposingDot{std::numeric_limits<float>::max()};

            for (physx::PxU32 Axis{}; Axis < 3; ++Axis) {
                if (LocalNormal[Axis] > KindaSmallNumber && LocalDirection[Axis] < BestOpposingDot) {
                    BestOpposingDot = LocalDirection[Axis];
                    BestNormal = physx::PxVec3{0.0f};
                    BestNormal[Axis] = 1.0f;
                } else if (LocalNormal[Axis] < -KindaSmallNumber && -LocalDirection[Axis] < BestOpposingDot) {
                    BestOpposingDot = -LocalDirection[Axis];
                    BestNormal = physx::PxVec3{0.0f};
                    BestNormal[Axis] = -1.0f;
                }
            }

            return ToFVector(ShapePose.q.rotate(BestNormal));
        }

        case physx::PxGeometryType::eHEIGHTFIELD:
        case physx::PxGeometryType::eTRIANGLEMESH: {
            if (Hit.faceIndex == 0xFFFFFFFFu) {
                break;
            }

            // 배율까지 반영한 월드 삼각형을 받아 법선을 구합니다. 감김 방향과 무관하도록 접촉 법선 쪽으로 맞춥니다.
            physx::PxTriangle Triangle{};

            if (Geometry.getType() == physx::PxGeometryType::eHEIGHTFIELD) {
                physx::PxMeshQuery::getTriangle(Geometry.heightField(), ShapePose, Hit.faceIndex, Triangle);
            } else {
                physx::PxMeshQuery::getTriangle(Geometry.triangleMesh(), ShapePose, Hit.faceIndex, Triangle);
            }

            physx::PxVec3 FaceNormal{};
            Triangle.normal(FaceNormal);

            if (!FaceNormal.isFinite() || FaceNormal.magnitudeSquared() < 0.5f) {
                break;
            }

            return ToFVector(FaceNormal.dot(ContactNormal) < 0.0f ? -FaceNormal : FaceNormal);
        }

        default:
            break;
        }

        return ToFVector(ContactNormal);
    }

}
