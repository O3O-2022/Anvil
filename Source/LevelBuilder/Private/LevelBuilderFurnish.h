// Forge · LevelBuilder — 건물 실내 가구(`furnish=`)와 건물 종류(`type=`). `LevelBuilderSpec.cpp`의 건물 펼치기가 부른다.

#pragma once

#include "CoreMinimal.h"
#include "LevelBuilderSpec.h"

namespace LBFurnish
{
	/** 방 하나(건물 기준 m) — 벽 안쪽 면. 동 · 서가 칸막이면 창이 없다. */
	struct FRoom
	{
		double X0 = 0.0, X1 = 0.0, Y0 = 0.0, Y1 = 0.0;
		bool bWestInterior = false;
		bool bEastInterior = false;
	};

	/** 건물이 가구에 넘기는 것 — 방 · 문 자리 · 층. 건물 기준 좌표(회전 전, m). */
	struct FContext
	{
		const FLBShape* Root = nullptr;
		FString Style;
		int32 Floors = 1;
		double FloorHeight = 3.5;
		bool bStairs = false;
		bool bWindows = true;
		/** 1층 바닥판 두께 — 1층 가구를 그 위에 앉힌다(예전엔 0에 놓아 다리가 5cm 묻혔다). */
		double GroundSlab = 0.05;
		/** 층마다 방 · 문 자리(문 앞 1.4m를 비운다). */
		TFunction<TArray<FRoom>(int32 Floor)> RoomsOn;
		TFunction<TArray<FVector2D>(int32 Floor)> DoorsOn;
		/** 북벽이 칸막이(계단 복도와 방 사이)인가. */
		bool bNorthInterior = false;
		/** 층 바닥판 두께(m) — 천장 등을 윗층 바닥판 밑(천장 판)에 단다. */
		double Slab = 0.25;
		/** 지붕이 있나 — 없으면 맨 위층에 등을 안 단다(허공에 뜬다). */
		bool bRoof = true;
		/** 천장 등에 빛을 다나(`lights=off`면 등 메쉬만 — 빛나는 재질은 그대로). */
		bool bLights = true;
	};

	/** 아는 `furnish=` 이름인가(모르면 경고). */
	bool IsKnownStyle(const FString& Style);
	/** 아는 이름 목록(경고 글에). */
	FString KnownStyles();

	/** 방마다 가구를 스펙 소품(`Prop`)으로 낸다. */
	void Furnish(const FContext& Context, TArray<FLBShape>& Out);

	/**
	 * **건물 종류**(`type=shop`) — 실내(`furnish=`)와 겉모습 기본값(층 · 층 높이 · 벽 · 바닥 · 지붕 재질 · 문 종류 · 창)을 한 번에. 줄에 직접 적은 값이
	 * 이긴다(스펙 줄을 읽기 전에 부른다). 모르는 이름이면 거짓.
	 */
	struct FTypeDefaults
	{
		int32 Floors = 0;
		double FloorHeight = 0.0;
		FName WallMaterial;
		FName FloorMaterial;
		FName RoofMaterial;
		/** 천장(비우면 건물 기본 — 회벽). 헛간은 나무, 창고 · 공장 · 정비소는 철판. */
		FName CeilingMaterial;
		FString DoorType;
		FString DoorMaterial;
		int32 Windows = -1;
		FString Doors;
		FString Furnish;
	};
	bool TypeDefaults(const FString& Type, FTypeDefaults& Out);
	FString KnownTypes();
}
