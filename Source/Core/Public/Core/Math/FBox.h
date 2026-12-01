/**
 * @file FBox.h
 * @brief 최솟값과 최댓값으로 정의하는 축 정렬 경계 상자입니다.
 * @ingroup Core
 */

#pragma once

#include "Core/ReflectionMacros.h"
#include "Core/Math/FVector.h"
#include "FBox.generated.h"

struct FRay;
struct FMatrix;

/**
 * @brief 최솟값과 최댓값으로 정의하는 축 정렬 경계 상자입니다.
 * @ingroup Core
 */
USTRUCT()
struct alignas(16) FBox {
    GENERATED_BODY()

public:
    /**
     * @brief FBox의 초기 상태와 전달받은 의존성을 구성합니다.
     */
    FBox() = default;

    /**
     * @brief FBox의 초기 상태와 전달받은 의존성을 구성합니다.
     * @param[in] Minimum 성분별 하한입니다.
     * @param[in] Maximum 성분별 상한입니다.
     */
    FBox(const FVector& Minimum, const FVector& Maximum);

    /**
     * @brief 객체의 수명을 끝내고 소유한 리소스를 정리합니다.
     */
    ~FBox() = default;

    /**
     * @brief 상대 값의 상태로 객체를 복사하거나 이동 생성합니다.
     * @param[in] Other 복사할 원본 값입니다.
     */
    FBox(const FBox& Other) = default;

    /**
     * @brief 상대 값의 상태를 대입합니다.
     * @param[in] Other 복사할 원본 값입니다.
     * @return 갱신된 자기 자신(*this)의 참조입니다.
     */
    FBox& operator=(const FBox& Other) = default;

    /**
     * @brief 상대 값의 상태로 객체를 복사하거나 이동 생성합니다.
     * @param[in] Other 이동할 원본 값입니다.
     */
    FBox(FBox&& Other) noexcept = default;

    /**
     * @brief 상대 값의 상태를 대입합니다.
     * @param[in] Other 이동할 원본 값입니다.
     * @return 갱신된 자기 자신(*this)의 참조입니다.
     */
    FBox& operator=(FBox&& Other) noexcept = default;

public:
    /**
     * @brief 광선이 최대 거리 이내에서 축 정렬 경계 상자와 교차하는지 검사합니다.
     * @param[in] Ray 교차를 검사하거나 역투영 결과를 기록할 광선입니다.
     * @param[in] MaximumDistance 허용할 최대 광선 거리입니다.
     * @return 조건을 만족하거나 작업이 성공하면 true, 그렇지 않으면 false입니다.
     */
    bool Intersects(const FRay& Ray, float MaximumDistance) const;

    /**
     * @brief 광선이 최대 거리 이내에서 상자와 교차하면 상자에 들어가고 나가는 광선 위치도 구합니다.
     * @details 위치는 Ray.mOrigin + Ray.mDirection * t의 t입니다. 방향이 정규화되지 않았으면 t도 그 길이 단위입니다.
     *          시작점이 상자 안이면 Entry는 0입니다.
     * @param[in] Ray 교차를 검사할 광선입니다.
     * @param[in] MaximumDistance 허용할 최대 t입니다.
     * @param[out] Entry 상자에 들어가는 t입니다. 교차하지 않으면 바꾸지 않습니다.
     * @param[out] Exit 상자에서 나가는 t이며 MaximumDistance를 넘지 않습니다. 교차하지 않으면 바꾸지 않습니다.
     * @return 교차하면 true입니다.
     */
    bool Intersects(const FRay& Ray, float MaximumDistance, float& Entry, float& Exit) const;

    /**
     * @brief 경계 상자의 모서리를 변환한 뒤 새 축 정렬 경계 상자를 계산합니다.
     * @param[in] Matrix 적용할 변환 행렬입니다.
     * @return 연산을 적용한 새 값입니다.
     */
    FBox Transformed(const FMatrix& Matrix) const;

public:
    /**
     * @brief 축별 최솟값입니다.
     */
    UPROPERTY(Edit, Serialize)
    FVector mMinimum{};

    /**
     * @brief 축별 최댓값입니다.
     */
    UPROPERTY(Edit, Serialize)
    FVector mMaximum{};
};
