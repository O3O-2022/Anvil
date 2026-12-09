// Forge · LevelBuilder — 건물 겉모습(대기열 91, 사용자 2026-12-04 "모든 건물이 그냥 네모네모한 거 같은데 아파트 같이 엄청 큰 건물이나
// 또는 주택같이 현실의 건물을 참고하고"). 경사 지붕 · 처마 · 굴뚝 · 담 · 발코니 · 가게 앞 · 캐노피 · 위층 껍데기 · 필로티.
// `LevelBuilderSpec.cpp`의 건물 펼치기(`LBBuilding::Expand`)가 끝에서 부른다.

#pragma once

#include "CoreMinimal.h"
#include "LevelBuilderSpec.h"

namespace LBExterior
{
	/**
	 * **겉모습 약속** — `type=`이 채우고 줄의 낱말(`roofshape=` · `shell()` · `yard()` · `pilotis()`)이 덮는다. 비어 있으면 아무것도 안 한다
	 * (옛 열두 종류는 예전 그대로).
	 */
	struct FStyle
	{
		/** 지붕 모양 — 빈칸(평지붕 그대로) · `gable`(박공) · `hip`(모임) · `arch`(아치, 퀀셋) · `parapet`(평지붕 + 난간). */
		FString Roof;
		/** 경사(도) · 처마 내밈(m). */
		double RoofPitch = 30.0;
		double Eave = 0.5;
		/** 경사 지붕 덮개 재질(비우면 건물 지붕 재질). */
		FName RoofMaterial;
		bool bChimney = false;
		/** 담(m — 벽에서 담까지, 앞마당은 두 배). 0이면 담 없음. */
		double Yard = 0.0;
		double YardHeight = 1.6;
		FName YardMaterial;
		/** 남쪽 층마다 발코니 줄(아파트) · 북쪽 계단실 탑 · 옥상 물탱크. */
		bool bBalconies = false;
		bool bStairCores = false;
		bool bWaterTank = false;
		/** 1층 남쪽 큰 유리창(펼치기가 구멍을 크게 낸다) + 차양 + 간판 띠. */
		bool bStorefront = false;
		/** 주유소 캐노피 · 주유기 섬 · 가격 기둥(건물 남쪽 앞). */
		bool bCanopy = false;
		/** 앞 현관 처마(기둥 둘 + 기운 지붕). */
		bool bPorch = false;
		/** 옥상 기둥 철근(중동 · 짓다 만 집). 옥상 물통은 소품으로. */
		bool bRebar = false;
		/** 옥상에 오른다(맨 위층에서 계단 한 줄 더 — 펼치기가 지붕 구멍 · 0.5m 난간을 낸다). 중동 평지붕 집은 옥상이 싸움터다. */
		bool bRoofAccess = false;
		/** 들어갈 수 없는 위층 껍데기(층 수) — 큰 건물은 아래 몇 층만 실내, 위는 덩어리 하나 + 장식이라 저사양. */
		int32 ShellFloors = 0;
		/** 필로티(m) — 1층이 기둥 · 주차장, 실내는 그 위부터. 계단실만 막혀 있다. 높이는 층 높이로 맞춘다(계단 한 줄 길이가 같아야). */
		double Pilotis = 0.0;

		bool IsEmpty() const
		{
			return Roof.IsEmpty() && !bChimney && Yard <= 0.0 && !bBalconies && !bStairCores && !bWaterTank && !bStorefront && !bCanopy && !bPorch
				&& !bRebar && ShellFloors <= 0 && Pilotis <= 0.0;
		}
	};

	/** 새 건물 종류(`aptblock` · `villa` · `detached` · `bungalow` · `storefront` · `gasstation` · `quonset` · `adobe`)의 겉모습. 모르면 거짓. */
	bool StyleForType(const FString& Type, FStyle& Out);

	/** 펼치기가 넘기는 틀 — 건물 기준 m(회전 전), 남 = −Y. 계단 · 복도 값은 펼치기와 같은 셈(필로티 계단이 그 줄에 붙는다). */
	struct FFrame
	{
		const FLBShape* Root = nullptr;
		double W = 0.0;
		double D = 0.0;
		double H = 3.5;
		int32 Floors = 1;
		double Wall = 0.3;
		double Slab = 0.25;
		double InnerW = 0.0;
		double InnerD = 0.0;
		bool bStairs = false;
		double X0 = 0.0;
		double X1 = 0.0;
		double LaneA = 0.0;
		double LaneB = 0.0;
		double LaneWidth = 1.2;
		double HallSouth = 0.0;
		double StepRun = 0.3;
		bool bRoof = true;
		bool bRoofAccess = false;
		FName WallMaterial;
		FName RoofMaterial;
		FName LedgeMaterial;
		FName StairMaterial;
		/** 1층 남쪽 문(있으면 건물 기준 X). 담 대문 · 차양이 맞춘다. */
		bool bSouthDoor = false;
		double SouthDoorAt = 0.0;
		/** 이 건물이 `Out`에 낸 첫 조각 — 필로티가 1층 바닥판 · 발자국 칸을 고친다. */
		int32 FirstPiece = 0;
	};

	void Decorate(const FFrame& Frame, const FStyle& Style, TArray<FLBShape>& Out, TArray<FString>& Warnings);
}
