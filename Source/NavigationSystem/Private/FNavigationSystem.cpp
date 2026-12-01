#include "FNavigationSystem.h"
#include <memory>
#include "Engine/AI/Navigation/NavGeometry.h"

/**
 * @file ClothingMeshUtils.cpp
 * @brief 월드마다 쓸 내비 시스템 만들기
 * @ingroup PhysicsRuntime
 */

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
	for (const auto& Path : mIssuedPaths) {
		const Engine::FNavPathSharedPtr Locked = Path.lock();
		if (Locked) {
			Locked->Invalidate();
		}
	}

	mIssuedPaths.clear();
	mWorld = nullptr;
	mRunMode = Engine::ENavigationSystemRunMode::Invalid;

	rcFreeCompactHeightfield(mCompact);
	mCompact = nullptr;
	mNavMeshBuilt = false;

	rcFreePolyMesh(mPolyMesh);
	mPolyMesh = nullptr;
	rcFreePolyMeshDetail(mPolyDetail);
	mPolyDetail = nullptr;

	dtFreeNavMesh(mNavMesh);
	mNavMesh = nullptr;
}

Engine::FPathFindingResult NavigationSystem::FNavigationSystem::FindPathSync
		(const Engine::FNavAgentProperties& Agent, const Engine::FPathFindingQuery& Query)
{
	// 아직 안구웠다면 아직 준비가 안된거임
	if (!mNavMeshBuilt && !BuildNavMesh(Agent)) {
		Engine::FPathFindingResult Failed{};
		Failed.mResult = Engine::ENavigationQueryResult::Error;

		return Failed;
	}

	// 출발점, 목표점, 내몸크기 입력해서 지나갈 점들의 목록 및 성공여부 출력
	Engine::FNavPathSharedPtr Path{ std::make_shared<Engine::FNavigationPath>() };
	Path->mPathPoints.push_back(Query.mStart);
	Path->mPathPoints.push_back(Query.mEnd);
	mIssuedPaths.push_back(Path);
	
	Engine::FPathFindingResult Result{};
	Result.mPath = Path;
	Result.mResult = Engine::ENavigationQueryResult::Success;

	return Result;
}

void NavigationSystem::FNavigationSystem::DrawDebugNavigation(Engine::UWorld& World) 
{
	if (!mNavMeshBuilt) {
		BuildNavMesh(Engine::FNavAgentProperties{});
	}

	if (!mNavMesh) return;

	const dtNavMesh* NavMesh = mNavMesh;
	if (NavMesh == nullptr) return;

	Core::TArray<FVector> Vertices{};
	Core::TArray<Int32> Indices{};

	// 타일 돌기
	for (int TileIndex = 0; TileIndex < mNavMesh->getMaxTiles(); ++TileIndex) {
		const dtMeshTile* Tile = NavMesh->getTile(TileIndex);

		if (Tile == nullptr || Tile->header == nullptr) continue;

		// 다각형 돌기
		for (int PolyIndex = 0; PolyIndex < Tile->header->polyCount; ++PolyIndex) {
			const dtPoly& Poly = Tile->polys[PolyIndex];

			if (Poly.getType() == DT_POLYTYPE_OFFMESH_CONNECTION) continue;	// 점과 점을 잇는 특수 연결은 그리지 않기

			// 꼭짓점 꺼내기 
			const Int32 Base = static_cast<Int32>(Vertices.size());
			for (int i = 0; i < Poly.vertCount; ++i) {
				const float* V = &Tile->verts[Poly.verts[i] * 3];
				FVector Vector = Engine::FromYUp({ V[0], V[1], V[2] });
				Vector.z += 0.05f;
				Vertices.push_back(Vector);
			}
			
			// 부채꼴 인덱스
			for (int i = 2; i < Poly.vertCount; ++i) {
				Indices.push_back(Base);
				Indices.push_back(Base + i - 1);
				Indices.push_back(Base + i);
			}

			// 변 그리기
			for (int j = 0; j < Poly.vertCount; j++) {
				const Int32 Next{ (j + 1) % Poly.vertCount };
				Engine::DrawDebugLine(World, Vertices[Base + j], Vertices[Base + Next], { 0.0f, 0.45f, 0.2f }, true, 1.5f);
			}
		} 
	}

	if (Vertices.empty()) return;
	Engine::DrawDebugMesh(World, Vertices, Indices, { 0.0f, 0.8f, 0.3f }, true, 0.35f);
}

bool NavigationSystem::FNavigationSystem::BuildNavMesh(const Engine::FNavAgentProperties& Agent)
{
	if (mWorld == nullptr) return false;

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

	Core::TArray<float> Verts{};
	Core::TArray<Int32> Tris{};
	rcConfig Config{};

	if (!GatherNavGeometry(*mWorld, Verts, Tris)) return false;		// 입력 모으기(월드->삼각형덩어리)
	if (!BuildRcConfig(mBuildSettings, Agent, Verts, Config)) return false;		// m - > Recast 설정
	if (!BuildCompactHeightfield(Config, Verts, Tris, *mCompact)) return false;	// 삼각형을 복셀 규격으로 굽기
	if (!BuildPolyMesh(Config, *mCompact, *mPolyMesh, *mPolyDetail)) return false;	// 복셀을 볼록다각형으로 쪼개기
	if (!BuildDetourNavMesh(Config, *mPolyMesh, *mPolyDetail, *mNavMesh)) return false;	// Recast -> Detour 형식으로 옮기기

	mNavMeshBuilt = true;
	return true;
}