/**
 * @file LandscapeMesh.vs.hlsl
 * @brief 지형 정점(위치·노멀·UV)을 일반 메시 정점으로 바꿔 공통 정점 처리(BuildPixelInput)에 넘깁니다.
 * @details 언리얼 FLandscapeVertexFactory처럼 정점 입력만 지형용이고, 그 뒤 픽셀 셰이더·GBuffer·조명은 일반 머티리얼과 같습니다.
 *          월드 행렬은 ObjectConstants(b0)의 World, 노멀은 transpose(WorldInverse)로 옮깁니다(역전치 — 스케일이 축마다 달라도 노멀이 맞음).
 */

#include "MeshVertex.hlsli"

/**
 * @brief Engine::FLandscapeVertex와 같은 배치입니다. 한 버퍼(슬롯 0)에 섞여 있습니다.
 */
struct FLandscapeVertexInput {
    /**
     * @brief 컴포넌트 로컬 위치입니다. X, Y는 0 ~ 64, Z는 로컬 높이입니다.
     */
    float3 mPosition : POSITION;

    /**
     * @brief 로컬 정점 노멀입니다.
     */
    float3 mNormal : NORMAL;

    /**
     * @brief 지형 전체에 0 ~ 1로 펼친 UV입니다.
     */
    float2 mUV : TEXCOORD0;
};

FPixelInput VertexMain(FLandscapeVertexInput Input) {
    FMeshVertexInput Mesh = {(FMeshVertexInput)0};
    Mesh.mPosition = Input.mPosition;
    Mesh.mNormal = Input.mNormal;

    // 공통 메시 출력의 로컬 접선입니다. 지형 레이어의 TBN은 월드 타일링 UV에 맞춰 계산합니다.
    Mesh.mTangent = float4(1.0f, 0.0f, 0.0f, 1.0f);
    Mesh.mUV = Input.mUV;
    Mesh.mColor = float4(1.0f, 1.0f, 1.0f, 1.0f);

    return BuildPixelInput(Mesh);
}
