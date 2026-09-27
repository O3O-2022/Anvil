// Forge — 설정(프로젝트 설정 ▸ 플러그인 ▸ Forge).

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "ForgeSettings.generated.h"

/**
 * **Forge 작업대 설정.** 플러그인은 게임 모듈을 모르므로, "무기 수치" 탭이 어떤 클래스의 어떤 구조체를 어떤 칸으로 보여 줄지를
 * 여기에 적는다 — 다른 프로젝트로 옮기면 이 몇 줄만 바꾸면 된다.
 */
UCLASS(Config = Editor, DefaultConfig, meta = (DisplayName = "Forge"))
class FORGEEDITOR_API UForgeSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	virtual FName GetCategoryName() const override { return TEXT("Plugins"); }

	/** 수치표 파일(프로젝트 폴더 기준). 게임이 읽는 것과 같은 파일. */
	UPROPERTY(Config, EditAnywhere, Category = "Balance")
	FString BalanceFile = TEXT("Config/Balance/Weapons.ini");

	/** 표에 올릴 블루프린트의 C++ 부모. 이 클래스의 자식 블루프린트가 한 줄씩. */
	UPROPERTY(Config, EditAnywhere, Category = "Balance", meta = (MetaClass = "/Script/CoreUObject.Object"))
	FSoftClassPath BalanceBaseClass;

	/** 그 클래스에서 수치가 든 구조체 속성 이름. 표의 칸 경로가 이 구조체 안에서 시작한다. */
	UPROPERTY(Config, EditAnywhere, Category = "Balance")
	FName BalanceStructProperty = TEXT("Stats");

	/** 블루프린트를 찾을 곳. */
	UPROPERTY(Config, EditAnywhere, Category = "Balance")
	FString BalanceSearchPath = TEXT("/Game");

	/** 표의 칸(구조체 멤버 경로). 비우면 표에 적힌 칸을 모아 쓴다. */
	UPROPERTY(Config, EditAnywhere, Category = "Balance")
	TArray<FString> BalanceColumns;

	/** 블루프린트 이름이 이 글자들 중 하나를 품으면 표에서 뺀다(작업 중 복사본 등). */
	UPROPERTY(Config, EditAnywhere, Category = "Balance")
	TArray<FString> BalanceExclude;

	/** 표를 저장한 뒤 플레이 중인 게임에 칠 명령(수치표를 다시 읽게). 비우면 안 친다. */
	UPROPERTY(Config, EditAnywhere, Category = "Balance")
	FString BalanceReloadCommand;

	/**
	 * **부탁 파일**(프로젝트 폴더 기준). 에디터가 뜰 때 이 파일이 있으면 적힌 명령을 차례로 치고 결과를 `Saved/Forge/`에 남긴 뒤
	 * 닫는다 — 사람 없이 에디터를 부리는 창구. 형식은 `Forge.Help Run`.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Automation")
	FString RequestFile = TEXT("Saved/ForgeRequest.txt");

	/** 작업대 "콘솔" 탭이 Display 줄까지 받아 보여 줄 로그 분류(게임 모듈의 것 — 예: `LogMyGame`). 경고 · 오류는 분류와 상관없이 다 보인다. */
	UPROPERTY(Config, EditAnywhere, Category = "Console")
	TArray<FName> ConsoleLogCategories;
};
