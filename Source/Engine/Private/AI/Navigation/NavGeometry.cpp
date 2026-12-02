/**
 * @file NavGeometry.cpp
 * @brief 지형과 정적 메시의 CPU 삼각형을 Recast 빌드 입력으로 변환합니다.
 * @ingroup Engine
 */

#include "Engine/AI/Navigation/NavGeometry.h"
#include "Engine/AI/Navigation/NavCoordinates.h"
#include "Asset/FMeshData.h"
#include "Core/FAtomicFileWriter.h"
#include "CoreUObject/Reflection/Cast.h"
#include "Engine/AActor.h"
#include "Engine/Component/UStaticMeshComponent.h"
#include "Engine/Landscape/FLandscapeRenderData.h"
#include "Engine/Landscape/LandscapeTriangles.h"
#include "Engine/Landscape/ULandscapeComponent.h"
#include "Engine/ULevel.h"
#include "Engine/UWorld.h"

#include "PhysicsRuntime/UBodySetup.h"

#include <iomanip>
#include <limits>
#include <locale>
#include <ranges>
#include <utility>

namespace Engine {
    namespace {

        const Core::TArray<Uint32>& GetLandscapeIndices() {
            static const Core::TArray<Uint32> Indices{[] {
                constexpr Int32 Quads{ULandscapeComponent::ComponentSizeQuads};
                Core::TArray<Uint32> Result;
                BuildLandscapeTriangles(0, 0, Quads, Quads, 1, Result);
                return Result;
            }()};

            return Indices;
        }

        bool AppendMesh(const auto& Positions, const Core::TArray<Uint32>& Indices, const FMatrix& WorldMatrix,
                        Core::TArray<float>& Verts, Core::TArray<Int32>& Tris) {
            if (Indices.empty()) {
                return true;
            }

            const Index_t BaseVertex{Verts.size() / 3};
            constexpr Index_t MaxCount{std::numeric_limits<Int32>::max()};
            if (Indices.size() % 3 != 0 || Positions.size() > MaxCount - BaseVertex ||
                Indices.size() / 3 > MaxCount - Tris.size() / 3) {
                return false;
            }

            // Y-up 변환은 면 방향을 뒤집습니다. 월드 행렬도 거울 변환이면 두 번 뒤집혀 원래 순서를 씁니다.
            const bool SwapWinding{WorldMatrix.Determinant() >= 0.0f};
            for (Index_t Index{}; Index < Indices.size(); Index += 3) {
                const Uint32 A{Indices[Index]};
                Uint32 B{Indices[Index + 1]};
                Uint32 C{Indices[Index + 2]};
                if (A >= Positions.size() || B >= Positions.size() || C >= Positions.size()) {
                    return false;
                }

                if (SwapWinding) {
                    std::swap(B, C);
                }

                Tris.push_back(static_cast<Int32>(BaseVertex + A));
                Tris.push_back(static_cast<Int32>(BaseVertex + B));
                Tris.push_back(static_cast<Int32>(BaseVertex + C));
            }

            for (const FVector& LocalPosition : Positions) {
                const FVector Position{ToYUp(WorldMatrix.TransformPosition(LocalPosition))};
                Verts.insert(Verts.end(), {Position.x, Position.y, Position.z});
            }

            return true;
        }

    }

    bool GatherNavGeometry(const UWorld& World, Core::TArray<float>& OutVerts, Core::TArray<Int32>& OutTris) {
        OutVerts.clear();
        OutTris.clear();

        const ULevel* Level{World.GetPersistentLevel()};
        if (Level == nullptr) {
            return true;
        }

        Core::TArray<const UStaticMeshComponent*> StaticMeshes;
        for (const auto& Actor : Level->GetActors()) {
            if (Actor->IsPendingDestroy()) {
                continue;
            }

            for (const auto& Component : Actor->GetComponents()) {
                if (const auto* Chunk{CoreUObject::Cast<ULandscapeComponent>(Component.get())}) {
                    const auto& Data{Chunk->GetRenderData()};
                    if (Data == nullptr || Data->mVertices.empty()) {
                        continue;
                    }

                    const auto Positions{Data->mVertices | std::views::transform(&FLandscapeVertex::mPosition)};
                    if (!AppendMesh(Positions, GetLandscapeIndices(), Chunk->GetWorldMatrix(), OutVerts, OutTris)) {
                        OutVerts.clear();
                        OutTris.clear();
                        return false;
                    }
                } else if (const auto* Mesh{CoreUObject::Cast<UStaticMeshComponent>(Component.get())}) {
                    // 에디터 월드에는 PhysX 바디가 없어도 시뮬레이션 설정은 저장되어 있습니다.
                    if (Mesh->CanEverAffectNavigation() && !Mesh->GetBodyInstance().ShouldSimulatePhysics()) {
                        StaticMeshes.push_back(Mesh);
                    }
                }
            }
        }

        for (const UStaticMeshComponent* Component : StaticMeshes) {
            if (Component->mUseBoxCollisionForNavigation) {
                const auto* Body = Component->GetBodySetup();
                if (!Body) continue;

                const auto& Shapes = Body->GetAggGeom();
                if (Shapes.GetElementCount() == Shapes.mBoxElems.size()) {
                    static const Core::TArray<Uint32> Faces{
                        0, 2, 1, 1, 2, 3, 4, 5, 6, 5, 7, 6,
                        0, 1, 4, 1, 5, 4, 2, 6, 3, 3, 6, 7,
                        0, 4, 2, 2, 4, 6, 1, 3, 5, 3, 7, 5
                    };
                    const FTransform WorldTransform = Component->GetTransform();
                    for (const auto& Box : Shapes.mBoxElems) {
                        const auto Scaled = Box.GetScaled(WorldTransform.mScale);
                        const auto BoxRotation = Scaled.mRotation.Quaternion();
                        std::array<FVector, 8> Corners;
                        for (int I = 0; I < 8; ++I) {
                            const FVector Local{(I & 1 ? 1 : -1) * Scaled.mHalfExtent.x,
                                                (I & 2 ? 1 : -1) * Scaled.mHalfExtent.y,
                                                (I & 4 ? 1 : -1) * Scaled.mHalfExtent.z};
                            Corners[I] = WorldTransform.mLocation + WorldTransform.mRotation.RotateVector(
                                Scaled.mCenter + BoxRotation.RotateVector(Local));
                        }
                        if (!AppendMesh(Corners, Faces, FTransform{}.ToMatrix(), OutVerts, OutTris)) return false;
                    }
                    continue;
                }
            }
            const Asset::FMeshData& Mesh{Component->GetMeshData()};
            if (!AppendMesh(Mesh.GetPositions(), Mesh.GetIndices(), Component->GetWorldMatrix(), OutVerts, OutTris)) {
                OutVerts.clear();
                OutTris.clear();
                return false;
            }
        }

        return true;
    }

    bool ExportNavGeometryObj(const UWorld& World, const std::filesystem::path& Path, Core::FString& Error) {
        Core::TArray<float> Verts;
        Core::TArray<Int32> Tris;
        if (!GatherNavGeometry(World, Verts, Tris)) {
            Error = "Cannot gather navigation geometry";
            return false;
        }

        if (Tris.empty()) {
            Error = "No navigation triangles to export";
            return false;
        }

        Core::FAtomicFileWriter Writer;
        if (!Writer.Open(Path, Error)) {
            return false;
        }

        std::ostream& Output{Writer.GetStream()};
        Output.imbue(std::locale::classic());
        Output << std::setprecision(std::numeric_limits<float>::max_digits10);

        for (Index_t Index{}; Index < Verts.size(); Index += 3) {
            Output << "v " << Verts[Index] << ' ' << Verts[Index + 1] << ' ' << Verts[Index + 2] << '\n';
        }

        // Gather에서 맞춘 면 순서는 유지하고, OBJ 규약에 맞춰 정점 번호를 1부터 셉니다.
        for (Index_t Index{}; Index < Tris.size(); Index += 3) {
            Output << "f " << Tris[Index] + 1 << ' ' << Tris[Index + 1] + 1 << ' ' << Tris[Index + 2] + 1 << '\n';
        }

        return Writer.Commit(Error);
    }

}
