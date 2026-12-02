#include "FNavigationSystem.h"
#include <memory>
#include "Engine/Component/UPathFollowingComponent.h"
#include "Engine/AI/Navigation/NavGeometry.h"
#include "Core/Literals/UnitLiterals.h"
#include "CoreUObject/Reflection/Cast.h"
#include "Engine/UWorld.h"
#include "Engine/AParticleSystemActor.h"
#include "Engine/Component/UParticleSystemComponent.h"
#include "FNavMeshSerializer.h"
#include "Asset/FAssetFile.h"
#include "Core/Log/Log.h"
#include <span>

/**
 * @file ClothingMeshUtils.cpp
 * @brief 월드마다 쓸 내비 시스템 만들기
 * @ingroup PhysicsRuntime
 */

namespace {
	DEFINE_LOG_CATEGORY_STATIC(LogNavigationSystem, Log, All);

    Engine::FNavAgentProperties BakeAgent(const Engine::UWorld* World, const Engine::FNavAgentProperties& Fallback = {}) {
        const auto* Player = World ? World->GetInputTarget() : nullptr;
        if (Player) {
            for (const auto& Component : Player->GetComponents()) {
                const auto* Follow = CoreUObject::Cast<Engine::UPathFollowingComponent>(Component.get());
                if (Follow && Follow->mOwnerBakeStepHeight >= 0.0f) {
                    auto Agent = Engine::UPathFollowingComponent::MakeAgentProperties(*Player);
                    Agent.mAgentStepHeight = Follow->mOwnerBakeStepHeight;
                    return Agent;
                }
            }
        }
        return Fallback;
    }

    FVector PointAhead(FVector Start, const Core::TArray<FVector>& Points, Index_t Next, float Distance) {
        for (; Next < Points.size(); ++Next) {
            const FVector Delta = Points[Next] - Start;
            const float Length = Delta.Length();

            if (Length > 0.0001f && Distance <= Length) return Start + Delta * (Distance / Length);

            Distance -= Length;
            Start = Points[Next];
        }

        return Start;
    }

	FVector GetTileArray(const dtMeshTile* Tile, const dtPoly& Poly, const dtPolyDetail& Detail, unsigned char Index) {
		// 어느 배열에서 꺼낼지 고르기 
		const float* V{};
		if (Index < Poly.vertCount) {
			V = &Tile->verts[Poly.verts[Index] * 3];
		}
		else {
			V = &Tile->detailVerts[(Detail.vertBase + Index - Poly.vertCount) * 3];
		}

		FVector Vector = Engine::FromYUp({ V[0], V[1], V[2] });		// Y-up -> Z-up 변환
		Vector.z += 0.05f;
		return Vector;
	}
}

NavigationSystem::FNavigationSystem::~FNavigationSystem()
{
	CleanUp();
}

void NavigationSystem::FNavigationSystem::InitializeForWorld(Engine::UWorld& World, Engine::ENavigationSystemRunMode Mode)
{
	mWorld = &World;
	mRunMode = Mode;
}

void NavigationSystem::FNavigationSystem::CleanUp()
{
	InvalidatePaths();

	mWorld = nullptr;
	mRunMode = Engine::ENavigationSystemRunMode::Invalid;
	mNavMeshAssetPath.clear();

	rcFreeCompactHeightfield(mCompact);
	mCompact = nullptr;
	mNavMeshBuilt = false;

	rcFreePolyMesh(mPolyMesh);
	mPolyMesh = nullptr;
	rcFreePolyMeshDetail(mPolyDetail);
	mPolyDetail = nullptr;

	dtFreeNavMesh(mNavMesh);
	mNavMesh = nullptr;

	dtFreeNavMeshQuery(mNavQuery);
	mNavQuery = nullptr;

	mScoutPath.reset();
	mActiveScoutFlyCount = 0;

	for (Engine::AParticleSystemActor* Fly : mScoutFlies) {
		if (Fly != nullptr) {
			Fly->Destroy();
		}
	}
	mScoutFlies.clear();
}

Engine::FPathFindingResult NavigationSystem::FNavigationSystem::FindPathSync
		(const Engine::FNavAgentProperties& Agent, const Engine::FPathFindingQuery& Query)
{
	// 아직 안구웠다면 아직 준비가 안된거임
	if (!mNavMeshBuilt && !BuildNavMesh(BakeAgent(mWorld, Agent))) {
		Engine::FPathFindingResult Failed{};
		Failed.mResult = Engine::ENavigationQueryResult::Error;

		return Failed;
	}

	// 출발점, 목표점, 내몸크기 입력해서 지나갈 점들의 목록 및 성공여부 출력
	dtQueryFilter Filter{};
	const float HalfExtents[3]{ Agent.mAgentRadius * 2.0f, Agent.mAgentHeight * 2.0f, Agent.mAgentRadius * 2.0f };

	// 좌표(Z-Up)를 Detour 좌표계(Y-Up)로 변환
	const FVector StartYUp{ Engine::ToYUp(Query.mStart) };
	const FVector EndYUp{ Engine::ToYUp(Query.mEnd) };

	// 어느 다각형 위인지 찾기 (월드 좌표를 다각형으로 변환)
	dtPolyRef StartRef{};
	dtPolyRef EndRef{};
	float StartPos[3]{};
	float EndPos[3]{};

	mNavQuery->findNearestPoly(&StartYUp.x, HalfExtents, &Filter, &StartRef, StartPos);
	mNavQuery->findNearestPoly(&EndYUp.x, HalfExtents, &Filter, &EndRef, EndPos);

	if (StartRef == 0 || EndRef == 0) {
		Engine::FPathFindingResult Failed{};
		Failed.mResult = Engine::ENavigationQueryResult::Fail;

		return Failed;
	}

	// A* 으로 다각형 통로 찾기
	dtPolyRef PathPolys[256]{};
	int PathCount{};

	mNavQuery->findPath(StartRef, EndRef, StartPos, EndPos, &Filter, PathPolys, &PathCount, 256);

	if (PathCount == 0) {
		Engine::FPathFindingResult Failed{};
		Failed.mResult = Engine::ENavigationQueryResult::Fail;

		return Failed;
	}



	// 다각형 통로를 Funnel 로 펴기 
	float StraightPath[256 * 3]{};
	int StraightCount{};

	mNavQuery->findStraightPath(StartPos, EndPos, PathPolys, PathCount,
		StraightPath, nullptr, nullptr, &StraightCount, 256);

	if (StraightCount < 2) {
		Engine::FPathFindingResult Failed{};
		Failed.mResult = Engine::ENavigationQueryResult::Fail;

		return Failed;
	}


	// 좌표 되돌리기(Detour(Y-up) -> 엔진(Z-up))
	Engine::FNavPathSharedPtr Path{ std::make_shared<Engine::FNavigationPath>() };

	for (int i = 0; i < StraightCount; ++i) {
		const float* P = &StraightPath[i * 3];

		Path->mPathPoints.push_back(Engine::FromYUp({ P[0], P[1], P[2] }));
	}

	mIssuedPaths.push_back(Path);

	Engine::FPathFindingResult Result{};
	Result.mPath = Path;
	Result.mResult = Engine::ENavigationQueryResult::Success;

	return Result;
}

void NavigationSystem::FNavigationSystem::DrawDebugNavigation(Engine::UWorld& World) 
{
	using namespace Core::Literals;

	const dtNavMesh* NavMesh = mNavMesh;
	if (NavMesh == nullptr) return;

	Core::TArray<FVector> Vertices{};
	Core::TArray<Int32> Indices{};

	// 타일 돌기
	for (int TileIndex = 0; TileIndex < mNavMesh->getMaxTiles(); ++TileIndex) {
		const dtMeshTile* Tile = NavMesh->getTile(TileIndex);

		if (Tile == nullptr || Tile->header == nullptr || Tile->detailMeshes == nullptr) continue;

		// 다각형 돌기
		for (int PolyIndex = 0; PolyIndex < Tile->header->polyCount; ++PolyIndex) {
			const dtPoly& Poly = Tile->polys[PolyIndex];

			if (Poly.getType() == DT_POLYTYPE_OFFMESH_CONNECTION) continue;	// 점과 점을 잇는 특수 연결은 그리지 않기

			const dtPolyDetail& Detail = Tile->detailMeshes[PolyIndex];

			// 해당 다각형 삼각형 다 돌기
			for (int t = 0; t < Detail.triCount; ++t) {
				const unsigned char* Tri = &Tile->detailTris[(Detail.triBase + t) * 4];

				const Int32 Base = static_cast<Int32>(Vertices.size());
				for (int k = 0; k < 3; ++k) {
					Vertices.push_back(GetTileArray(Tile, Poly, Detail, Tri[k]));
				}
				Indices.push_back(Base);
				Indices.push_back(Base + 1);
				Indices.push_back(Base + 2);

				// 경계 변만 선으로 그리기
				for (int k = 0; k < 3; ++k) {
					if (dtGetDetailTriEdgeFlags(Tri[3], k) != DT_DETAIL_EDGE_BOUNDARY) continue;

					Engine::DrawDebugLine(World,
						Vertices[Base + k], Vertices[Base + ((k + 1) % 3)],
						{ 0.0f, 0.45f, 0.2f }, true, 1.5f);
				}
			}
		} 
	}

	if (Vertices.empty()) return;
	Engine::DrawDebugMesh(World, Vertices, Indices, { 0.0f, 0.8f, 0.3f }, true, 0.35f);

	

	if (mScoutPath!=nullptr && mScoutPath->IsValid()) {
		const Core::TArray<FVector>& Points{ mScoutPath->mPathPoints };

		for (Index_t i = 0; i + 1 < Points.size(); ++i) {
			Engine::DrawDebugLine(World, Points[i] + FVector{ 0.0f, 0.0f, 0.3f }, Points[i + 1] + FVector{ 0.0f, 0.0f, 0.3f }, { 1.0f, 0.2f, 0.1f }, true, 3.0f);
		}

		Engine::DrawDebugSphere(World, Points.front() + FVector{ 0.0f, 0.0f, 0.3f }, 0.3_m, { 1.0f, 0.8f, 0.1f }, true, 2.0f);
		Engine::DrawDebugSphere(World, Points.back() + FVector{ 0.0f, 0.0f, 0.3f }, 0.3_m, { 1.0f, 0.2f, 0.1f }, true, 2.0f);
	}
}

void NavigationSystem::FNavigationSystem::UpdateNavigationGuidance(Engine::UWorld& World) {
    if (!mScoutGoal || mRunMode == Engine::ENavigationSystemRunMode::EditorMode) return;

    const auto* Player = World.GetInputTarget();
    if (!Player) return;

    const Engine::UPathFollowingComponent* Follow = nullptr;
    for (const auto& Component : Player->GetComponents()) {
        Follow = CoreUObject::Cast<Engine::UPathFollowingComponent>(Component.get());
        if (Follow) break;
    }

    if (!Follow || !Follow->GetPath() || !Follow->GetPath()->IsValid()) return;

    mScoutPath = Follow->GetPath();
    const auto& Points = mScoutPath->mPathPoints;
    const Index_t Next = Follow->GetNextPathIndex();
    if (Next >= Points.size()) return;

    const auto Agent = Engine::UPathFollowingComponent::MakeAgentProperties(*Player);
    FVector Feet = Player->GetActorLocation();
    Feet.z -= Agent.mAgentHeight * 0.5f;

    constexpr float Spacing = 0.8f;
    constexpr Index_t MaxFlyCount = 40;
    constexpr float MaxPreviewLength = Spacing * MaxFlyCount;

    float VisibleLength = Feet.Distance(Points[Next]);
    for (Index_t I = Next + 1; I < Points.size() && VisibleLength < MaxPreviewLength; ++I) {
        VisibleLength += Points[I - 1].Distance(Points[I]);
    }

    VisibleLength = std::min(MaxPreviewLength, VisibleLength);
    const Index_t FlyCount = std::max<Index_t>(1, static_cast<Index_t>(std::ceil(VisibleLength / Spacing)));

    while (mScoutFlies.size() < FlyCount) {
        auto* Fly = CoreUObject::Cast<Engine::AParticleSystemActor>(
            World.SpawnActor(Engine::AParticleSystemActor::StaticClass()));
        if (!Fly) break;

        mScoutFlies.push_back(Fly);
        auto* Effect = Fly->GetParticleSystemComponent();
        Effect->SetTemplatePath("Week12Particles/Particles/ScoutFly.masset");
        if (!Effect->GetTemplate())
            Effect->SetTemplatePath("Week12Particles/Particles/DefaultTest_SplashLOD.masset");
    }

    const Index_t Count = std::min(FlyCount, mScoutFlies.size());
    DeactivateScoutFliesFrom(Count);

    const double Time = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    const float Phase = static_cast<float>(std::fmod(Time * 0.8, 1.0));

    for (Index_t I = 0; I < Count; ++I) {
        auto* Fly = mScoutFlies[I];
        const float Start = std::min(VisibleLength, I == 0 ? Agent.mAgentRadius * 2.0f : I * Spacing);
        const float End = std::min(VisibleLength, (I + 1) * Spacing);
        const float Ahead = Start + (End - Start) * Phase;
        FVector Point = PointAhead(Feet, Points, Next, Ahead);

        // 경로의 꺾이는 지점 사이에서도 안내벌레가 경사면을 따라가도록 내비메시 표면 높이를 구합니다.
        const FVector Sample = Engine::ToYUp(Point);
        const float Extent[]{0.12f, Agent.mAgentHeight * 0.5f, 0.12f};
        dtQueryFilter Filter{};
        dtPolyRef Poly{};
        float Surface[3]{};

        if (mNavQuery &&
            dtStatusSucceed(mNavQuery->findNearestPoly(&Sample.x, Extent, &Filter, &Poly, Surface)) &&
            Poly) {
            Point.z = Surface[1];
        }

        Point.z += Agent.mAgentHeight * (0.36f + 0.035f * std::sin((Phase + I) * 3.14159f * 2.0f + I));
        Fly->SetActorLocation(Point);

        if (I >= mActiveScoutFlyCount)
            Fly->GetParticleSystemComponent()->ActivateSystem(true);
    }

    mActiveScoutFlyCount = Count;
}

void NavigationSystem::FNavigationSystem::DeactivateScoutFliesFrom(Index_t First)
{
    while (mActiveScoutFlyCount > First) {
        mScoutFlies[--mActiveScoutFlyCount]->GetParticleSystemComponent()->DeactivateSystem();
    }
}

void NavigationSystem::FNavigationSystem::SetGuidanceGoal(const std::optional<FVector>& Goal)
{
    if (!Goal && mScoutGoal) {
        // 남은 경로가 짧아져 이미 방출을 멈춘 에미터에도 파티클이 남아 있을 수 있습니다.
        for (auto* Fly : mScoutFlies) {
            Fly->GetParticleSystemComponent()->ResetParticles();
        }
        mActiveScoutFlyCount = 0;
    }

	mScoutGoal = Goal;
	mScoutPath.reset();
}

void NavigationSystem::FNavigationSystem::BuildNavigation()
{
	mNavMeshBuilt = false;
	BuildNavMesh(BakeAgent(mWorld));
}

bool NavigationSystem::FNavigationSystem::BuildNavMesh(const Engine::FNavAgentProperties& Agent)
{
	if (mWorld == nullptr) return false;

	InvalidatePaths();

	rcFreeCompactHeightfield(mCompact);
	mCompact = rcAllocCompactHeightfield();
	if (mCompact == nullptr) return false;

	rcFreePolyMesh(mPolyMesh);
	mPolyMesh = rcAllocPolyMesh();
	if (mPolyMesh == nullptr) return false;

	rcFreePolyMeshDetail(mPolyDetail);
	mPolyDetail = rcAllocPolyMeshDetail();
	if (mPolyDetail == nullptr) return false;

	dtFreeNavMesh(mNavMesh);
	mNavMesh = dtAllocNavMesh();
	if (mNavMesh == nullptr) return false;

	dtFreeNavMeshQuery(mNavQuery);
	mNavQuery = dtAllocNavMeshQuery();
	if (mNavQuery == nullptr) return false;
	
	Core::TArray<float> Verts{};
	Core::TArray<Int32> Tris{};
	rcConfig Config{};

	if (!GatherNavGeometry(*mWorld, Verts, Tris)) return false;		// 입력 모으기(월드->삼각형덩어리)
	if (!BuildRcConfig(mBuildSettings, Agent, Verts, Config)) return false;		// m - > Recast 설정
	if (!BuildCompactHeightfield(Config, Verts, Tris, *mCompact)) return false;	// 삼각형을 복셀 규격으로 굽기
	if (!BuildPolyMesh(Config, *mCompact, *mPolyMesh, *mPolyDetail)) return false;	// 복셀을 볼록다각형으로 쪼개기
	if (!BuildDetourNavMesh(Config, *mPolyMesh, *mPolyDetail, *mNavMesh)) return false;	// Recast -> Detour 형식으로 옮기기
	if (dtStatusFailed(mNavQuery->init(mNavMesh, 2048))) return false;

	mBakedAgent = Agent;
	mNavMeshBuilt = true;

	// 언리얼이 내비메시를 레벨과 함께 저장하듯, 에디터에서 구운 결과는 바로 에셋에 남깁니다.
	// 그래야 다음에 장면을 열 때도, PIE가 월드를 복제할 때도 다시 굽지 않습니다.
	if (mRunMode == Engine::ENavigationSystemRunMode::EditorMode && !mNavMeshAssetPath.empty()) {
		Core::FString SaveError{};

		if (SaveNavMesh(mNavMeshAssetPath, SaveError)) {
			MACAW_LOG(LogNavigationSystem, Log, "Saved the baked nav mesh to {}", mNavMeshAssetPath.filename().string());
		}
		else {
			MACAW_LOG(LogNavigationSystem, Warning, "Failed to save the baked nav mesh: {}", SaveError);
		}
	}

	return true;
}

void NavigationSystem::FNavigationSystem::InvalidatePaths()
{
	for (const auto& Path : mIssuedPaths) {
		const Engine::FNavPathSharedPtr Locked = Path.lock();
		if (Locked) {
			Locked->Invalidate();
		}
	}

	mIssuedPaths.clear();
}



bool NavigationSystem::FNavigationSystem::IsNavMeshReady() const
{
	return mNavMeshBuilt && mNavMesh != nullptr;
}

bool NavigationSystem::FNavigationSystem::SaveNavMesh(const std::filesystem::path& Path, Core::FString& Error)
{
	Error.clear();

	if (!IsNavMeshReady()) {
		Error = "Nav mesh has not been built yet";

		return false;
	}

	Core::TArray<Uint8> Payload{};

	if (!NavigationSystem::SaveNavMeshPayload(*mNavMesh, mBuildSettings, mBakedAgent, Payload, Error)) {
		return false;
	}

	return Asset::FAssetFile::Save(Path, Asset::EAssetType::NavMesh,
		std::span<const Uint8>{Payload.data(), Payload.size()}, Error);
}

bool NavigationSystem::FNavigationSystem::LoadNavMesh(const std::filesystem::path& Path, Core::FString& Error)
{
	Error.clear();

	std::error_code Code{};

	if (!std::filesystem::exists(Path, Code) || Code) {
		Error = "Nav mesh asset does not exist";

		return false;
	}

	Core::TArray<Uint8> Payload{};

	if (!Asset::FAssetFile::Load(Path, Asset::EAssetType::NavMesh, Payload, Error)) {
		return false;
	}

	// 성공할 때까지는 쓰고 있던 내비메시를 건드리지 않습니다. 실패하면 호출한 쪽이 다시 구우면 됩니다.
	dtNavMesh* Loaded{dtAllocNavMesh()};

	if (Loaded == nullptr) {
		Error = "Failed to allocate a nav mesh";

		return false;
	}

	const auto Agent = BakeAgent(mWorld);
	if (!NavigationSystem::LoadNavMeshPayload(Payload, mBuildSettings, Agent, *Loaded, Error)) {
		dtFreeNavMesh(Loaded);

		return false;
	}

	dtNavMeshQuery* Query{dtAllocNavMeshQuery()};

	if (Query == nullptr) {
		dtFreeNavMesh(Loaded);
		Error = "Failed to allocate a nav mesh query";

		return false;
	}

	if (dtStatusFailed(Query->init(Loaded, 2048))) {
		dtFreeNavMeshQuery(Query);
		dtFreeNavMesh(Loaded);
		Error = "Failed to initialize the nav mesh query";

		return false;
	}

	InvalidatePaths();

	dtFreeNavMeshQuery(mNavQuery);
	dtFreeNavMesh(mNavMesh);

	mNavMesh = Loaded;
	mNavQuery = Query;
	mBakedAgent = Agent;
	mNavMeshBuilt = true;

	return true;
}

void NavigationSystem::FNavigationSystem::SetNavMeshAssetPath(const std::filesystem::path& Path)
{
	mNavMeshAssetPath = Path;
}
