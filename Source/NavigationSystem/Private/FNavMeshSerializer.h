/**
 * @file FNavMeshSerializer.h
 * @brief 구운 Detour 내비메시를 에셋 본문 바이트로 굽고 되돌리는 선언입니다.
 * @ingroup NavigationSystem
 * 규약
 * - 형식은 언리얼 ARecastNavMesh::Serialize / FPImplRecastNavMesh::Serialize 순서를 따릅니다.
 *   버전 → 본문 크기 → 빌드 설정 지문 → dtNavMeshParams → 타일 수 → 타일별 {ref, 크기, 바이트}.
 * - 저장할 때 쓴 빌드 설정과 로드할 때의 설정이 다르면 로드하지 않습니다. 언리얼과 같이
 *   "설정이 다르면 비운 채로 두고 다시 굽게 한다"를 따릅니다.
 */

#pragma once

#include "Core/Types.h"
#include "NavMeshBuild.h"
#include "Engine/AI/Navigation/FNavAgentProperties.h"
#include "recastnavigation/DetourNavMesh.h"

namespace NavigationSystem {

    /**
     * @brief 내비메시 에셋 본문의 형식 버전입니다. 형식을 바꾸면 올립니다.
     */
    inline constexpr Uint32 NavMeshAssetVersion{1};

    /**
     * @brief 구운 내비메시와 빌드 설정을 에셋 본문 바이트로 굽습니다.
     * @param[in] NavMesh 타일을 꺼낼 구워진 내비메시입니다.
     * @param[in] Settings 이 내비메시를 구울 때 쓴 내비메시 설정입니다.
     * @param[in] Agent 이 내비메시를 구울 때 쓴 에이전트 치수입니다.
     * @param[out] OutPayload 헤더를 제외한 에셋 본문 바이트를 받습니다.
     * @param[out] Error 실패 원인을 받을 오류 문자열입니다.
     * @return 요청한 처리를 완료하면 true, 실패하면 false입니다.
     */
    bool SaveNavMeshPayload(const dtNavMesh& NavMesh,
        const FNavMeshBuildSettings& Settings,
        const Engine::FNavAgentProperties& Agent,
        Core::TArray<Uint8>& OutPayload,
        Core::FString& Error);

    /**
     * @brief 에셋 본문 바이트를 읽어 내비메시 타일을 되돌립니다.
     * @param[in] Payload 헤더를 제외한 에셋 본문 바이트입니다.
     * @param[in] Settings 지금 쓰고 있는 내비메시 설정입니다. 저장 당시와 다르면 실패합니다.
     * @param[in] Agent 지금 쓰고 있는 에이전트 치수입니다. 저장 당시와 다르면 실패합니다.
     * @param[in,out] OutNavMesh 타일을 꽂을 내비메시이며 비어 있어야 합니다.
     * @param[out] Error 실패 원인을 받을 오류 문자열입니다.
     * @return 요청한 처리를 완료하면 true, 실패하면 false입니다.
     */
    bool LoadNavMeshPayload(const Core::TArray<Uint8>& Payload,
        const FNavMeshBuildSettings& Settings,
        const Engine::FNavAgentProperties& Agent,
        dtNavMesh& OutNavMesh,
        Core::FString& Error);

}
