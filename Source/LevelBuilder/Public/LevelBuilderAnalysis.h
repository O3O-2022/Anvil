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
	/** 칸 가운데의 지형 높이(미터) — 지형이 없으면 빈 배열. 시선이 언덕 너머로 못 간다. */
	TArray<float> Terrain;
	/**
	 * 숲 칸의 **미터당 가림**(나무 줄기 · 덤불이 시선 한 줄을 가릴 확률) — 쌓여 1이 되면 시선이 끝난다. 숲 구역은 나무를 흩기만 하고 스스로는
	 * 아무것도 안 막아서, 예전 검사는 8km 맵의 숲 여섯 덩어리를 빈 들판으로 보고 "시야선 10km"라고 했다.
	 */
	TArray<float> ForestSigma;
	/** 숲 칸에서 `CoverReach` 안에 나무 · 덤불이 있을 확률(0~1). 엄폐 비율에 그만큼 더한다. */
	TArray<float> ForestCover;
	double EyeHeight = 1.6;
	/** 스펙에 `NavZone`이 있어 비율 · 가장 긴 시야선을 그 안에서만 쟀나. */
	bool bZoned = false;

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
	/** `Overlay`(정점 높이 cm — 게임 안 편집기의 붓 · 길 맞춤)가 지형 격자와 같으면 언덕 높이에 더한다 — 붓으로 올린 언덕이 가리는 시야를 잰다. */
	static FLBReport Run(const FLBLevelSpec& Spec, const TArray<FString>& ParseErrors, const struct FLBTerrainOverlay* Overlay = nullptr);

	/** 파일 이름으로 읽어 검사하고 보고서 · 그림을 설정의 폴더에 남긴다. 결과 경로를 돌려준다. */
	static bool CheckSpecFile(const FString& SpecName, FLBReport& OutReport, FString& OutReportPath, FString& OutPngPath);
};
