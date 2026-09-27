// Widget Builder — 설정(프로젝트 설정 ▸ 플러그인 ▸ Widget Builder).

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "WidgetBuilderSettings.generated.h"

/**
 * **위젯 빌더의 프로젝트별 값.** 처음에는 한 게임 안에서 자라서 접두어(`CB`) · 폴더(`/Game/HUD`) · 스킨 클래스(`CBUISkin`)가
 * 코드에 박혀 있었다 — 다른 프로젝트에 꽂으면 `WB.AutoAll`이 아무 위젯도 못 찾고 조용히 끝났다. 전부 여기로 뺐다.
 * 명령에 인자를 주면 인자가 이긴다(`WB.AutoAll XY /Game/UI`).
 */
UCLASS(Config = Editor, DefaultConfig, meta = (DisplayName = "Widget Builder"))
class WIDGETBUILDEREDITOR_API UWidgetBuilderSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	virtual FName GetCategoryName() const override { return TEXT("Plugins"); }

	/**
	 * C++ 위젯 부모 클래스의 **접두어**(`XYHealthWidget` → `XY`). 이 글자로 시작하는 `UUserWidget` 자식만 다룬다.
	 * 비워 두면 엔진 · 플러그인 위젯까지 다 걸려서, 비었을 때는 명령이 멈추고 이 칸을 채우라고 말한다.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Classes")
	FString DefaultPrefix;

	/** 새 위젯 블루프린트를 만들 폴더. */
	UPROPERTY(Config, EditAnywhere, Category = "Assets", meta = (ContentDir))
	FString DefaultFolder = TEXT("/Game/UI/Widgets");

	/**
	 * **색만 칠해 쓰는 Image의 이름 조각.** 새로 만드는 Image는 아이콘이 없으면 접는데(빈 칸마다 회색 네모가 뜨지 않게), 이 낱말이 이름에 있으면
	 * 흰 판으로 **보이게** 둔다 — 코드가 색을 칠해 쓰는 칸(부위 실루엣 · 팀 색 판 · 점 · 눈금)이다. 게임의 런타임 테마가 같은 목록으로 살리는데
	 * 빌더가 모르고 접어서, 하드코어 부위 실루엣 일곱 칸이 게임에서 안 보였다.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TArray<FString> ColorBlockNames = { TEXT("Color"), TEXT("Fill"), TEXT("Bar"), TEXT("Tick"), TEXT("Marker"), TEXT("Flag"), TEXT("Dot"),
		TEXT("Block"), TEXT("Indicator"), TEXT("Strip") };

	/** 이름으로 아이콘 그림을 찾을 폴더들(`HealthIcon` → `T_Icon_Health` · `Icon_Health` · `Health`). */
	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TArray<FString> IconFolders = { TEXT("/Game/UI/Icons") };

	/**
	 * `WB.ShotPie`가 화면을 찍을 맵. 까만 빈 맵이면 사진에 UI만 남는다(뒤가 복잡하면 글자가 잘린 것인지 구분이 안 된다).
	 * 비우면 지금 열린 맵 위에서 찍는다.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Screenshots")
	FString PreviewMap;

	/** `WB.Skin`이 채울 **이미지 한 벌** 클래스(네이티브 짧은 이름 또는 `/Script/…` 경로). 비우면 `WB.Skin`을 안 쓴다. */
	UPROPERTY(Config, EditAnywhere, Category = "Skin")
	FString SkinClass;

	/** `WB.Skin`의 기본 그림 폴더. */
	UPROPERTY(Config, EditAnywhere, Category = "Skin")
	FString SkinFolder = TEXT("/Game/UI/Skin");

	/** `WB.Skin`이 만들 애셋 경로. */
	UPROPERTY(Config, EditAnywhere, Category = "Skin")
	FString SkinAsset = TEXT("/Game/UI/UISkin_Default");

	/** 만든 한 벌을 걸어 둘 설정 클래스와 그 `FSoftObjectPath` 속성(예: `MyUISettings` · `Skin`). 비우면 안 건다. */
	UPROPERTY(Config, EditAnywhere, Category = "Skin")
	FString SkinSettingsClass;

	UPROPERTY(Config, EditAnywhere, Category = "Skin")
	FName SkinSettingsProperty = TEXT("Skin");

	/** 인자가 비었으면 설정값. 둘 다 비면 경고하고 빈 글자(부르는 쪽이 멈춘다). */
	static FString ResolvePrefix(const FString& Arg);
	static FString ResolveFolder(const FString& Arg);
};
