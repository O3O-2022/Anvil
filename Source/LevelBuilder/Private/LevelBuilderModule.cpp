// Level Builder

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "LevelBuilderAnalysis.h"
#include "LevelBuilderInstance.h"
#include "LevelBuilderSettings.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"

IMPLEMENT_MODULE(FDefaultModuleImpl, LevelBuilder);

DEFINE_LOG_CATEGORY_STATIC(LogLevelBuilderCmd, Log, All);

namespace LBCommands
{
	TArray<FString> ListSpecs()
	{
		TArray<FString> Files;
		const FString Dir = FPaths::Combine(FPaths::ProjectDir(), GetDefault<ULevelBuilderSettings>()->SpecDirectory);
		IFileManager::Get().FindFiles(Files, *FPaths::Combine(Dir, TEXT("*.lvl")), true, false);
		for (FString& File : Files)
		{
			File = FPaths::GetBaseFilename(File);
		}
		Files.Sort();
		return Files;
	}

	/** 한 줄씩 로그로 — 명령줄로 돌린 검사를 로그 파일만 보고 읽을 수 있게 `LBCHECK` 머리를 단다. */
	void Check(const FString& Name)
	{
		FLBReport Report;
		FString ReportPath, PngPath;
		FLevelBuilderAnalysis::CheckSpecFile(Name, Report, ReportPath, PngPath);
		TArray<FString> Lines;
		Report.ToText().ParseIntoArrayLines(Lines);
		for (const FString& Line : Lines)
		{
			UE_LOG(LogLevelBuilderCmd, Display, TEXT("LBCHECK %s"), *Line);
		}
		UE_LOG(LogLevelBuilderCmd, Display, TEXT("LBCHECK 보고서 %s · 그림 %s"), *ReportPath, *PngPath);
	}

	UWorld* GameOrEditorWorld()
	{
		UWorld* Fallback = nullptr;
		if (!GEngine)
		{
			return nullptr;
		}
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			if (Context.WorldType == EWorldType::Game || Context.WorldType == EWorldType::PIE)
			{
				return Context.World();
			}
			if (Context.WorldType == EWorldType::Editor)
			{
				Fallback = Context.World();
			}
		}
		return Fallback;
	}

	FAutoConsoleCommand CheckCmd(
		TEXT("LB.Check"),
		TEXT("LB.Check <이름|all> — 스펙을 검사한다(시야선 · 걸어서 거리 · 엄폐 · 트인 곳 · 공정성). 보고서와 위에서 본 그림을 Saved/LevelBuilder/에."),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			if (Args.Num() == 0)
			{
				UE_LOG(LogLevelBuilderCmd, Display, TEXT("LB.Check <이름|all>. 스펙: %s"), *FString::Join(ListSpecs(), TEXT(", ")));
				return;
			}
			const TArray<FString> Names = Args[0].Equals(TEXT("all"), ESearchCase::IgnoreCase) ? ListSpecs() : TArray<FString>{ Args[0] };
			for (const FString& Name : Names)
			{
				Check(Name);
			}
		}));

	FAutoConsoleCommand ListCmd(
		TEXT("LB.List"),
		TEXT("스펙 파일 목록."),
		FConsoleCommandDelegate::CreateLambda([]()
		{
			UE_LOG(LogLevelBuilderCmd, Display, TEXT("레벨 스펙: %s"), *FString::Join(ListSpecs(), TEXT(", ")));
		}));

	FAutoConsoleCommand BuildCmd(
		TEXT("LB.Build"),
		TEXT("LB.Build <이름> — 지금 판(서버)에 스펙을 세운다. 게임 액터(본진 · 거점)까지."),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			UWorld* World = GameOrEditorWorld();
			if (Args.Num() == 0 || !World)
			{
				UE_LOG(LogLevelBuilderCmd, Display, TEXT("LB.Build <이름>"));
				return;
			}
			FString Error;
			if (!ALevelBuilderInstance::SpawnFromSpec(World, Args[0], Error))
			{
				UE_LOG(LogLevelBuilderCmd, Warning, TEXT("LB.Build %s: %s"), *Args[0], *Error);
			}
		}));

	FAutoConsoleCommand ReloadCmd(
		TEXT("LB.Reload"),
		TEXT("레벨에 놓인 Level Builder Instance를 전부 스펙 파일에서 다시 세운다(파일을 고친 뒤)."),
		FConsoleCommandDelegate::CreateLambda([]()
		{
			int32 Count = 0;
			if (!GEngine)
			{
				return;
			}
			for (const FWorldContext& Context : GEngine->GetWorldContexts())
			{
				if (!Context.World())
				{
					continue;
				}
				for (TActorIterator<ALevelBuilderInstance> It(Context.World()); It; ++It)
				{
					It->Reload();
					++Count;
				}
			}
			UE_LOG(LogLevelBuilderCmd, Display, TEXT("LB.Reload: %d개"), Count);
		}));
}
