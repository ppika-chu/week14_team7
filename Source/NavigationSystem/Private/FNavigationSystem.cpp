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

	FVector PointOnPath(const Core::TArray <FVector>& Points, float Ratio) {
		if (Points.empty()) return {};
		
		float TotalLength = 0.0f;
		for (int i = 0; i < Points.size()-1; ++i) {
			TotalLength += Points[i].Distance(Points[i + 1]);
		}
	
		float d = TotalLength * Ratio;	// d: 목표 거리 

		for (int i = 0; i < Points.size() - 1; ++i) {
			float IntervalDist = Points[i].Distance(Points[i + 1]);
			if (d < IntervalDist) {
				// 해당 구간에 속한다면 보간해 출력 
				if (IntervalDist < 0.0001f) continue;

				float t = d / IntervalDist;
				return Points[i] + (Points[i + 1] - Points[i]) * t;
			}
			else d -= IntervalDist;
		}
		return Points.back();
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
	mScoutActive = false;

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
	if (!mNavMesh) return;

	if (!mScoutGoal.has_value()) return;

	const FVector B{*mScoutGoal};

	const Engine::AActor* Player{ World.GetInputTarget() };
	if (Player == nullptr) return;
	const FVector A{ Player->GetActorLocation() };

	const FVector Flat{ A.x - B.x, A.y - B.y, 0.0f };
	if (Flat.Length() < 0.5f) {
		mScoutPath.reset();

		if(mScoutActive)
		{
			for (Engine::AParticleSystemActor* Fly : mScoutFlies) {
				if (Fly != nullptr && Fly->GetParticleSystemComponent() != nullptr) {
					Fly->GetParticleSystemComponent()->DeactivateSystem();
				}
			}

			mScoutActive = false;
		}

		return;
	}

	const bool StartMoved = (mScoutPath != nullptr && !mScoutPath->mPathPoints.empty() && mScoutPath->mPathPoints.front().Distance(A) > 0.5f);
	const bool IsNeedPath = (mScoutPath == nullptr || !mScoutPath->IsValid() || StartMoved);
	if (IsNeedPath) {
		const Engine::FPathFindingResult Result = FindPathSync(Engine::FNavAgentProperties{}, { A, B });

		if (Result.IsSuccessful()) {
			mScoutPath = Result.mPath;
		}
	}

	if (mScoutPath != nullptr && mScoutPath->IsValid()) {
		const Core::TArray<FVector>& Points{ mScoutPath->mPathPoints };


		// 안내벌레 
		constexpr Index_t ScoutFlyCount = 15;
		if (mRunMode != Engine::ENavigationSystemRunMode::EditorMode && mScoutFlies.empty()) {
			for (Index_t i = 0; i < ScoutFlyCount; ++i) {
				mScoutFlies.push_back(CoreUObject::Cast<Engine::AParticleSystemActor>(World.SpawnActor(Engine::AParticleSystemActor::StaticClass())));
				if (mScoutFlies[i] != nullptr) {
					Engine::UParticleSystemComponent* Particles = mScoutFlies[i]->GetParticleSystemComponent();

					if (Particles != nullptr) {
						Particles->SetTemplatePath("Week12Particles/Particles/DefaultTest_SplashLOD.masset");
						Particles->ActivateSystem(true);
					}
				}
			}
			mScoutActive = true;
		}

		// 경로 안내 
		if (mRunMode != Engine::ENavigationSystemRunMode::EditorMode && !mScoutFlies.empty()) {
			if (!mScoutActive) {
				for (Engine::AParticleSystemActor* Fly : mScoutFlies) {
					if (Fly != nullptr && Fly->GetParticleSystemComponent() != nullptr) {
						Fly->GetParticleSystemComponent()->ActivateSystem(true);
					}
				}

				mScoutActive = true;
			}
			
			const auto Now = std::chrono::steady_clock::now().time_since_epoch();
			const float Seconds = std::chrono::duration<float>(Now).count();
			const float Progress = std::fmod(Seconds * 0.15f, 1.0f);
			for (Index_t i = 0; i < mScoutFlies.size(); ++i) {
				if (mScoutFlies[i] == nullptr) continue;

				if (Engine::UParticleSystemComponent * Particles{ mScoutFlies[i]->GetParticleSystemComponent() }) {
					if (!mScoutActive) {
						Particles->ActivateSystem(true);
					}
				}

				const float Offset{ static_cast<float>(i) / static_cast<float>(mScoutFlies.size()) };
				const float Ratio{ std::fmod(Progress + Offset, 1.0f) };

				if (mScoutFlies[i] == nullptr) continue;
				mScoutFlies[i]->SetActorLocation(PointOnPath(Points, Ratio) + FVector{ 0.0f, 0.0f, 1.0f });
			}
		}
	}
}

void NavigationSystem::FNavigationSystem::SetGuidanceGoal(const std::optional<FVector>& Goal)
{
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
