// Forge — 모듈: 창 등록 · 메뉴 · 부탁 파일.

#include "ForgeOps.h"
#include "ForgeLang.h"
#include "ForgeSettings.h"
#include "SForgeWorkbench.h"

#include "Containers/Ticker.h"
#include "Framework/Application/SlateApplication.h"
#include "ImageUtils.h"
#include "Framework/Docking/TabManager.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "ToolMenus.h"
#include "Widgets/Docking/SDockTab.h"
#include "WorkspaceMenuStructure.h"
#include "WorkspaceMenuStructureModule.h"

#define LOCTEXT_NAMESPACE "Forge"

namespace
{
	// 탭 이름은 예전 그대로 — 바꾸면 저장된 에디터 배치에서 창이 빠진다. 보이는 이름만 Anvil
	const FName ForgeTabName(TEXT("Forge"));

	/** 부탁 파일을 도는 동안 로그를 모아 `Saved/Forge/request.log`로. 에디터를 띄운 쪽은 이 파일 하나만 보면 된다. */
	class FRequestLog : public FOutputDevice
	{
	public:
		TArray<FString> Lines;
		FCriticalSection Lock;

		virtual void Serialize(const TCHAR* V, ELogVerbosity::Type Verbosity, const FName& Category) override
		{
			// 엔진이 쏟아내는 Log 수준은 빼고, 말(Display)과 경고 · 오류만.
			if (Verbosity > ELogVerbosity::Display)
			{
				return;
			}
			FScopeLock Guard(&Lock);
			Lines.Add(FString::Printf(TEXT("%s: %s"), *Category.ToString(), V));
		}
	};

	TUniquePtr<FRequestLog> RequestLog;

	/**
	 * **부탁 파일**(`Saved/ForgeRequest.txt`). 에디터를 띄운 쪽(사람이든 스크립트든)이 할 일을 적어 두면, 에디터가 뜬 뒤 차례로 하고
	 * 결과를 남기고 닫는다. 에디터 안의 모든 일(`Forge.*` · `WB.*` · `LB.*` · `py`)을 사람 없이 부리는 창구다.
	 *
	 * 읽자마자 지운다 — 도중에 에디터가 죽어도 다음에 켤 때 같은 부탁을 또 하지 않게. `stay` 줄이 있으면 끝나도 안 닫는다.
	 */
	void StartRequestRunner()
	{
		const FString Path = FPaths::Combine(FPaths::ProjectDir(), GetDefault<UForgeSettings>()->RequestFile);
		if (IsRunningCommandlet() || !FPaths::FileExists(Path))
		{
			return;
		}
		TArray<FString> Lines;
		FFileHelper::LoadFileToStringArray(Lines, *Path);
		IFileManager::Get().Delete(*Path);
		const bool bStay = Lines.ContainsByPredicate([](const FString& Line) { return Line.TrimStartAndEnd().Equals(TEXT("stay"), ESearchCase::IgnoreCase); });

		RequestLog = MakeUnique<FRequestLog>();
		GLog->AddOutputDevice(RequestLog.Get());
		ForgeOps::Say(FString::Printf(TEXT("부탁 파일: %d줄%s"), Lines.Num(), bStay ? TEXT(" (끝나도 안 닫음)") : TEXT("")));

		// 에디터가 막 떴을 때는 에셋 레지스트리가 아직 훑는 중이다 — 한 틱 넘겨서 시작한다. 더 기다릴 일은 파일에 `wait`로.
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Lines, bStay](float)
		{
			ForgeOps::RunScript(Lines, [bStay]()
			{
				ForgeOps::Say(TEXT("부탁 파일 끝."));
				GLog->Flush();
				if (RequestLog)
				{
					GLog->RemoveOutputDevice(RequestLog.Get());
					const FString Out = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Forge"), TEXT("request.log"));
					FFileHelper::SaveStringArrayToFile(RequestLog->Lines, *Out, FFileHelper::EEncodingOptions::ForceUTF8);
					RequestLog.Reset();
				}
				if (!bStay)
				{
					// 한 틱 뒤에 닫는다 — 마지막 명령이 건 저장 · 컴파일이 이번 틱 안에 끝나도록.
					FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([](float)
					{
						FPlatformMisc::RequestExit(false);
						return false;
					}), 1.f);
				}
			});
			return false;
		}), 2.f);
	}

	/**
	 * `Forge.Shot <탭 번호> [이름]` — 작업대를 열고 그 탭으로 바꾼 뒤 창을 `Saved/Forge/<이름>.png`로 찍는다.
	 * 창을 사람 없이 확인하려고 — 부탁 파일에 넣으면 에디터를 띄워 탭마다 찍고 닫는다. 탭: 0 위젯 · 1 레벨 · 2 무기 수치 · 3 블루프린트 · 4 에셋 · 5 콘솔.
	 */
	FAutoConsoleCommand ShotCommand(TEXT("Forge.Shot"), TEXT("Forge.Shot <탭 번호> [이름] — 작업대를 찍어 Saved/Forge/ 에"),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			const int32 TabIndex = Args.Num() > 0 ? FCString::Atoi(*Args[0]) : 0;
			const FString Name = Args.Num() > 1 ? Args[1] : FString::Printf(TEXT("forge_tab%d"), TabIndex);
			FGlobalTabmanager::Get()->TryInvokeTab(FName(TEXT("Forge")));
			if (TSharedPtr<SForgeWorkbench> Bench = SForgeWorkbench::Last.Pin())
			{
				Bench->SetTab(TabIndex);
			}
			// 탭을 바꾼 뒤 몇 프레임은 목록 · 디테일 패널이 채워지는 중이다 — 1초 뒤에 찍는다.
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Name](float)
			{
				TSharedPtr<SForgeWorkbench> Bench = SForgeWorkbench::Last.Pin();
				TArray<FColor> Colors;
				FIntVector Size(0, 0, 0);
				if (!Bench.IsValid() || !FSlateApplication::Get().TakeScreenshot(Bench.ToSharedRef(), Colors, Size) || Size.X <= 0)
				{
					ForgeOps::Warn(TEXT("Forge.Shot: 작업대를 못 찍었다"));
					return false;
				}
				for (FColor& C : Colors)
				{
					C.A = 255;
				}
				TArray64<uint8> Png;
				FImageUtils::PNGCompressImageArray(Size.X, Size.Y, Colors, Png);
				const FString Path = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Forge"), Name + TEXT(".png")));
				FFileHelper::SaveArrayToFile(Png, *Path);
				// 로그에만 — 다음 사진에 이 줄이 찍히지 않게
				UE_LOG(LogTemp, Display, TEXT("Forge.Shot: %s (%dx%d)"), *Path, Size.X, Size.Y);
				return false;
			}), 1.f);
		}));

	FAutoConsoleCommand ShowCommand(TEXT("Forge.Show"), TEXT("Forge.Show <level|bp|assets> <name|folder> — open the workbench on that spec, Blueprint or folder"),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			FGlobalTabmanager::Get()->TryInvokeTab(FName(TEXT("Forge")));
			if (Args.Num() < 2 || !SForgeWorkbench::Show(Args[0], Args[1]))
			{
				ForgeOps::Warn(TEXT("Forge.Show <level|bp|assets> <이름|폴더> — 못 찾음"));
				return;
			}
			ForgeOps::Say(FString::Printf(TEXT("%s: %s"), *Args[0], *Args[1]));
		}));

	FAutoConsoleCommand ConsoleClearCommand(TEXT("Forge.ConsoleClear"), TEXT("Forge.ConsoleClear — clear the workbench console tab"),
		FConsoleCommandDelegate::CreateLambda([]()
		{
			if (TSharedPtr<SForgeConsoleTab> Console = SForgeConsoleTab::Last.Pin())
			{
				Console->Clear();
			}
		}));

	FAutoConsoleCommand ConsoleTabCommand(TEXT("Forge.ConsoleTab"), TEXT("Forge.ConsoleTab — press Tab in the console tab input (autocomplete)"),
		FConsoleCommandDelegate::CreateLambda([]()
		{
			if (TSharedPtr<SForgeConsoleTab> Console = SForgeConsoleTab::Last.Pin())
			{
				Console->PressTab();
			}
		}));

	FAutoConsoleCommand ConsoleInputCommand(TEXT("Forge.ConsoleInput"), TEXT("Forge.ConsoleInput <글> — 콘솔 탭 입력 칸에 글을 넣고 자동 완성 후보를 띄운다(사진용)"),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			if (TSharedPtr<SForgeConsoleTab> Console = SForgeConsoleTab::Last.Pin())
			{
				Console->PreviewInput(FString::Join(Args, TEXT(" ")));
			}
		}));

	/**
	 * `Forge.ShotWindow [이름] [초]` — **맨 위 창**(방금 연 에셋 편집기 · 블루프린트 그래프)을 `Saved/Forge/<이름>.png`로 찍는다. 작업대(`Forge.Shot`)
	 * 밖의 편집기를 사람 없이 보려고 — 애님 BP 그래프를 지어 놓고 제대로 이어졌나 사진으로 본다(`Forge.BP.Open <bp> <노드>` 뒤에).
	 * 창을 새로 띄운 에디터는 앞에 나와 있지 않아 "활성 창"이 비기도 해서, 보이는 창 가운데 **나중에 열린 것**을 찍는다.
	 */
	FAutoConsoleCommand ShotWindowCommand(TEXT("Forge.ShotWindow"), TEXT("Forge.ShotWindow [이름] [기다릴 초] — 맨 위 창을 찍어 Saved/Forge/ 에"),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
		{
			const FString Name = Args.Num() > 0 ? Args[0] : FString(TEXT("forge_window"));
			const float Delay = Args.Num() > 1 ? FMath::Clamp(FCString::Atof(*Args[1]), 0.1f, 30.f) : 1.f;
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Name](float)
			{
				TSharedPtr<SWindow> Window = FSlateApplication::Get().GetActiveTopLevelWindow();
				if (!Window.IsValid())
				{
					for (const TSharedRef<SWindow>& W : FSlateApplication::Get().GetTopLevelWindows())
					{
						if (W->IsVisible() && !W->IsWindowMinimized())
						{
							Window = W;
						}
					}
				}
				TArray<FColor> Colors;
				FIntVector Size(0, 0, 0);
				if (!Window.IsValid() || !FSlateApplication::Get().TakeScreenshot(Window.ToSharedRef(), Colors, Size) || Size.X <= 0)
				{
					ForgeOps::Warn(TEXT("Forge.ShotWindow: 창을 못 찍었다"));
					return false;
				}
				for (FColor& C : Colors)
				{
					C.A = 255;
				}
				TArray64<uint8> Png;
				FImageUtils::PNGCompressImageArray(Size.X, Size.Y, Colors, Png);
				const FString Path = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Forge"), Name + TEXT(".png")));
				FFileHelper::SaveArrayToFile(Png, *Path);
				ForgeOps::Say(FString::Printf(TEXT("Forge.ShotWindow: %s (%dx%d, %s)"), *Path, Size.X, Size.Y, *Window->GetTitle().ToString()));
				return false;
			}), Delay);
		}));

	TSharedRef<SDockTab> SpawnForgeTab(const FSpawnTabArgs& Args)
	{
		return SNew(SDockTab).TabRole(ETabRole::NomadTab) [ SNew(SForgeWorkbench) ];
	}

	void RegisterMenu()
	{
		FToolMenuOwnerScoped Owner(TEXT("Forge"));
		if (UToolMenu* Menu = UToolMenus::Get()->ExtendMenu(TEXT("LevelEditor.MainMenu.Tools")))
		{
			Menu->FindOrAddSection(TEXT("Programming")).AddMenuEntry(TEXT("Forge"),
				LOCTEXT("MenuEntry", "Anvil"),
				FForgeLang::Text(TEXT("위젯 · 레벨 · 무기 수치 · 블루프린트 · 에셋 · 콘솔을 한 창에서. 콘솔 명령 Forge.* 와 같은 코드를 쓴다(예전 이름 Forge — 명령 이름은 그대로).")),
				FSlateIcon(),
				FUIAction(FExecuteAction::CreateLambda([]() { FGlobalTabmanager::Get()->TryInvokeTab(ForgeTabName); })));
		}
	}
}

class FForgeEditorModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		ForgeOps::Register();
		FGlobalTabmanager::Get()->RegisterNomadTabSpawner(ForgeTabName, FOnSpawnTab::CreateStatic(&SpawnForgeTab))
			.SetDisplayName(LOCTEXT("TabTitle", "Anvil"))
			.SetTooltipText(FForgeLang::Text(TEXT("위젯 · 레벨 · 무기 수치 · 블루프린트 · 에셋 · 콘솔")))
			.SetGroup(WorkspaceMenu::GetMenuStructure().GetToolsCategory());
		UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateStatic(&RegisterMenu));
		StartRequestRunner();
	}

	virtual void ShutdownModule() override
	{
		UToolMenus::UnRegisterStartupCallback(this);
		UToolMenus::UnregisterOwner(TEXT("Forge"));
		if (FSlateApplication::IsInitialized())
		{
			FGlobalTabmanager::Get()->UnregisterNomadTabSpawner(ForgeTabName);
		}
		ForgeOps::Unregister();
		if (RequestLog)
		{
			GLog->RemoveOutputDevice(RequestLog.Get());
			RequestLog.Reset();
		}
	}
};

IMPLEMENT_MODULE(FForgeEditorModule, ForgeEditor)

#undef LOCTEXT_NAMESPACE
