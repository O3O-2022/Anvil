// Level Builder

#pragma once

#include "CoreMinimal.h"
#include "LevelBuilderSpec.h"

/** 그림 위에 더 얹을 점 · 선(미터, 월드). 게임이 봇 시험 판의 킬 자리 같은 것을 얹는다 — 플러그인은 뜻을 모른다. */
struct LEVELBUILDER_API FLBMarker
{
	FVector2D Pos = FVector2D::ZeroVector;
	FColor Color = FColor::White;
	/** 점 반지름(미터). */
	double Radius = 0.6;
	/** 있으면 `From`에서 `Pos`까지 가는 선도 긋는다(쏜 자리 → 죽은 자리). */
	bool bLine = false;
	FVector2D From = FVector2D::ZeroVector;
	FColor LineColor = FColor::White;
};

/**
 * **검사 결과.** 스펙만 보고 잰다 — 월드도 엔진 트레이스도 필요 없어서 에디터 · 게임 · 명령줄 어디서나 1초 안에 돈다.
 *
 * 맵을 위에서 본 격자로 깔고(칸마다 "걸을 수 있나 · 선 눈 · 앉은 눈을 막나"), 그 위에서 잰다:
 *
 * | 무엇 | 어떻게 | 왜 |
 * | --- | --- | --- |
 * | 걸어서 거리 | 팀 본진에서 다익스트라(8방향, 사람 반지름만큼 좁은 틈은 막힘) | 거점까지 한쪽만 가까우면 판이 기운다 |
 * | 공정성 | 팀마다 거점 거리를 가까운 순으로 늘어놓고 같은 순번끼리 비교 | 대칭 맵의 A(우리 쪽) · A2(저쪽)는 따로 보면 당연히 기운다 |
 * | 시야선 | 걸을 수 있는 칸마다 16방향으로 선 눈높이 직선 | 가장 긴 줄 = 저격 한 줄로 끝나는 맵인가 |
 * | 트인 곳 | 16방향 중 `LongSight` 넘는 방향 수 | 숨을 데 없이 사방에서 보이는 곳 |
 * | 엄폐 | `CoverReach` 안에 앉은 눈을 가리는 것이 있나 | 교전 중에 기댈 곳이 있나 |
 * | 본진 시선 | 본진끼리 서로 보이나 | 나오자마자 맞는 맵(스폰 킬) |
 */
struct LEVELBUILDER_API FLBReport
{
	FString LevelName;
	int32 W = 0;
	int32 H = 0;
	/** 한 칸(미터)과 (0,0) 칸의 구석(미터, 월드). */
	double Cell = 0.5;
	FVector2D Origin = FVector2D::ZeroVector;

	/** 칸마다: 땅 위 물건 윗면 높이 · 걸을 수 있나 · 16방향 중 먼 시야 수 · 엄폐 곁인가. */
	TArray<float> Height;
	TArray<uint8> Walkable;
	TArray<uint8> Exposure;
	TArray<uint8> Covered;
	TArray<uint8> StandBlock;
	/** 칸마다 가장 긴 직선 시야(미터). */
	TArray<float> MaxSight;

	/** 팀 번호와 팀마다 본진에서 걸은 거리(미터, 못 가면 -1). */
	TArray<int32> Teams;
	TArray<TArray<float>> TeamDistance;

	TArray<FVector2D> BasePos;
	TArray<int32> BaseTeam;
	TArray<FString> ObjectiveNames;
	TArray<FVector2D> ObjectivePos;
	TArray<double> ObjectiveRadius;
	/** [거점][팀 순번] 걸은 거리(미터, 못 가면 -1). */
	TArray<TArray<double>> ObjectiveDistance;
	TArray<double> ObjectiveExposure;

	double WalkablePercent = 0.0;
	double CoveredPercent = 0.0;
	double ExposedPercent = 0.0;
	double LongestSight = 0.0;
	FVector2D LongestFrom = FVector2D::ZeroVector;
	FVector2D LongestTo = FVector2D::ZeroVector;
	/** 경고 문턱보다 긴 시야선이 한 방향이라도 있는 칸의 비율 — 저격 띠의 넓이. 그림에 자홍 빗금. */
	double LongLanePercent = 0.0;
	double LongLaneThreshold = 0.0;
	double TeamImbalancePercent = 0.0;
	bool bBasesSeeEachOther = false;

	TArray<FString> Warnings;
	TArray<FString> Errors;

	/** 사람이 읽는 보고서. 첫 줄이 판정(`통과` · `경고 N` · `오류 N`). */
	FString ToText() const;
	/** 위에서 본 그림 — 오른쪽이 +X, 아래가 +Y. 칸 색 = 트인 정도(초록 → 빨강), 팀 색 길 = 본진에서 거점까지. */
	bool SavePng(const FString& Path, const TArray<FLBMarker>& Markers = TArray<FLBMarker>()) const;

	int32 Index(int32 X, int32 Y) const { return Y * W + X; }
	bool InBounds(int32 X, int32 Y) const { return X >= 0 && Y >= 0 && X < W && Y < H; }
	FIntPoint ToCell(const FVector2D& World) const;
	FVector2D ToWorld(int32 X, int32 Y) const;
};

struct LEVELBUILDER_API FLevelBuilderAnalysis
{
	static FLBReport Run(const FLBLevelSpec& Spec, const TArray<FString>& ParseErrors);

	/** 파일 이름으로 읽어 검사하고 보고서 · 그림을 설정의 폴더에 남긴다. 결과 경로를 돌려준다. */
	static bool CheckSpecFile(const FString& SpecName, FLBReport& OutReport, FString& OutReportPath, FString& OutPngPath);
};
