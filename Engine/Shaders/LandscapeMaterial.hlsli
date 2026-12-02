// Splat UV는 지형 전체에서 0~1, 레이어 UV는 월드 XY에서 반복합니다.
Texture2D LandscapeSplatMap : register(t20);
Texture2D LandscapeAlbedo[4] : register(t21);
Texture2D LandscapeNormals[4] : register(t25);
SamplerState LandscapeSplatSampler : register(s2);

cbuffer LandscapeLayerConstants : register(b6) {
    float4 LandscapeTileSizeMeters;
    float4 LandscapeActiveLayers;
    float4 LandscapeActiveNormals;
};

// Gouraud 조명은 정점 단계에서 읽으므로 명시적인 mip을 사용합니다.
#ifdef MACAW_LANDSCAPE_VERTEX
#define SampleLandscape(Texture, Sampler, UV) Texture.SampleLevel(Sampler, UV, 0)
#else
#define SampleLandscape(Texture, Sampler, UV) Texture.Sample(Sampler, UV)
#endif

float4 ReadLandscapeWeights(float2 SplatUV) {
    float4 Weights = SampleLandscape(LandscapeSplatMap, LandscapeSplatSampler, SplatUV);
    return Weights / max(dot(Weights, float4(1, 1, 1, 1)), 1e-6f);
}

float3 ReadLandscapeNormal(FPixelInput Input, float4 Weights) {
    const float3 Flat = float3(0.5f, 0.5f, 1.0f);
    float3 Sampled = Flat;
    [unroll]
    for (uint Layer = 0; Layer < 4; ++Layer) {
        float2 UV = Input.mWorldPosition.xy / LandscapeTileSizeMeters[Layer];
        float3 LayerNormal = SampleLandscape(LandscapeNormals[Layer], MaterialSampler, UV).rgb;
        Sampled += Weights[Layer] * LandscapeActiveNormals[Layer] * (LayerNormal - Flat);
    }
    // 월드 XY 투영에서 +U는 월드 Y가 일정한 표면 방향입니다.
    float3 N = SafeNormal(Input.mNormal);
    float Handedness = N.z < 0 ? -1.0f : 1.0f;
    float3 T = float3(N.z, 0, -N.x) * Handedness;
    if (dot(T, T) < 1e-8f) {
        T = float3(1, 0, 0);
    }
    return MappedNormal(N, float4(T, Handedness), Sampled);
}

#undef SampleLandscape

#ifndef MACAW_LANDSCAPE_VERTEX
float4 ReadLandscapeAlbedo(FPixelInput Input, float4 Weights) {
    Weights *= LandscapeActiveLayers;
    float Sum = dot(Weights, float4(1, 1, 1, 1));
    Weights /= max(Sum, 1e-6f);

    float2 WorldXY = Input.mWorldPosition.xy;
    float3 Albedo = 0;
    [unroll]
    for (uint Layer = 0; Layer < 4; ++Layer) {
        Albedo += Weights[Layer] * LandscapeAlbedo[Layer].Sample(MaterialSampler, WorldXY / LandscapeTileSizeMeters[Layer]).rgb;
    }
    return Sum > 0 ? float4(Albedo, 1.0f) : BaseColorTexture.Sample(MaterialSampler, Input.mUV);
}
#endif
