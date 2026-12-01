/**
 * @file LandscapeDebug.hlsl
 * @brief 지형 디버그 오버레이(와이어프레임, LOD 색)를 색 하나로 칠합니다.
 * @details 언리얼은 조명 없는 색 머티리얼(LevelColorationUnlitMaterial)에 색만 바꿔 끼워 같은 메시를 다시 그립니다(LandscapeRender.cpp:2727, 2754).
 *          우리는 지형 머티리얼 PS(머티리얼 파트 소유)를 건드리지 않도록 이 셰이더를 따로 두고, 색은 상수 버퍼로 받습니다.
 */

#include "ViewConstants.hlsli"

/**
 * @brief 지형 컴포넌트의 월드 행렬입니다. MeshVertex.hlsli의 ObjectConstants와 같은 배치입니다.
 */
cbuffer ObjectConstants : register(b0) {
    /**
     * @brief 컴포넌트 로컬 좌표를 월드 공간으로 변환하는 행 우선 행렬입니다.
     */
    row_major float4x4 World;

    /**
     * @brief 이 셰이더에서는 쓰지 않는 역월드 행렬입니다(배치를 맞추려고 둠).
     */
    row_major float4x4 WorldInverse;

    /**
     * @brief 이 셰이더에서는 쓰지 않는 UV 변환입니다(배치를 맞추려고 둠).
     */
    float4 UVTransform;
};

/**
 * @brief 이번 드로의 색입니다. 와이어프레임은 파랑, LOD 색은 LOD별 색에 알파 0.35입니다.
 */
cbuffer LandscapeDebugConstants : register(b5) {
    /**
     * @brief 칠할 색(RGBA)입니다.
     */
    float4 DebugColor;
};

/**
 * @brief 지형 정점(위치만 사용)을 클립 공간으로 옮깁니다.
 */
float4 VertexMain(float3 Position : POSITION) : SV_Position {
    const float3 WorldPosition = mul(float4(Position, 1.0f), World).xyz;

    return mul(float4(WorldPosition, 1.0f), ViewProjection);
}

/**
 * @brief 상수 색을 그대로 출력합니다.
 */
float4 PixelMain() : SV_Target {
    return DebugColor;
}
