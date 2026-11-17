// Widget Builder — 에디터 콘솔(WB.*)로 위젯 블루프린트를 만들고 고친다.

#include "AssetRegistry/AssetRegistryModule.h"
#include "Widgets/Layout/SConstraintCanvas.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Framework/Application/SlateApplication.h"
#include "Containers/Ticker.h"
#include "UnrealClient.h"
#include "Fonts/FontMeasure.h"
#include "TimerManager.h"
#include "Misc/ScopeExit.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetBlueprintGeneratedClass.h"
#include "Blueprint/WidgetTree.h"
#include "Components/BackgroundBlur.h"
#include "Components/Border.h"
#include "Styling/CoreStyle.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/TextureRenderTarget2D.h"
#include "ImageUtils.h"
#include "Slate/WidgetRenderer.h"
#include "Components/EditableTextBox.h"
#include "Components/Image.h"
#include "Components/HorizontalBox.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/PanelSlot.h"
#include "Components/PanelWidget.h"
#include "Components/ProgressBar.h"
#include "Components/SlateWrapperTypes.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/ScrollBox.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "Components/Spacer.h"
#include "Components/SafeZone.h"
#include "Components/ScaleBox.h"
#include "Components/SizeBox.h"
#include "Components/VerticalBoxSlot.h"
#include "EdGraph/EdGraph.h"
#include "EdGraphSchema_K2.h"
#include "EdGraphSchema_K2_Actions.h"
#include "Editor.h"
#include "Engine/DeveloperSettings.h"
#include "Engine/Font.h"
#include "Fonts/CompositeFont.h"
#include "FileHelpers.h"
#include "HAL/IConsoleManager.h"
#include "K2Node_CallFunction.h"
#include "K2Node_ComponentBoundEvent.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Layout/Margin.h"
#include "Engine/Texture2D.h"
#include "Misc/ConfigCacheIni.h"
#include "WidgetBuilderSettings.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Modules/ModuleManager.h"
#include "ScopedTransaction.h"
#include "Styling/SlateBrush.h"
#include "Styling/SlateColor.h"
#include "Styling/SlateTypes.h"
#include "Subsystems/AssetEditorSubsystem.h"
#include "UObject/Package.h"
#include "UObject/UObjectIterator.h"
#include "WidgetBlueprint.h"
#include "Widgets/Layout/Anchors.h"
#include "SWidgetBuilderPanel.h"
#include "WidgetBuilderApi.h"
#include "Framework/Docking/TabManager.h"
#include "ToolMenus.h"
#include "Widgets/Docking/SDockTab.h"
#include "WorkspaceMenuStructure.h"
#include "WorkspaceMenuStructureModule.h"

DEFINE_LOG_CATEGORY_STATIC(LogWidgetBuilder, Log, All);

#include "Misc/ScopedSlowTask.h"

#define LOCTEXT_NAMESPACE "WidgetBuilder"

namespace WB
{
	/** `WB.Use`로 고른 대상. 없으면 마지막으로 연 위젯 블루프린트 편집기. */
	TWeakObjectPtr<UWidgetBlueprint> GCurrent;

	/** 새 위젯 블루프린트 폴더 — 프로젝트 설정 ▸ Widget Builder(예전에는 `/Game/HUD`가 박혀 있었다). */
	FString DefaultFolder()
	{
		return GetDefault<UWidgetBuilderSettings>()->DefaultFolder;
	}

	void Say(const FString& Message)
	{
		UE_LOG(LogWidgetBuilder, Display, TEXT("%s"), *Message);
		// 창이 열려 있으면 같은 말을 그 로그 칸에도 보낸다. 출력 로그를 따로 열어 두지 않아도 되게.
		WBApi::OnLog().Broadcast(Message, false);
	}

	void Warn(const FString& Message)
	{
		UE_LOG(LogWidgetBuilder, Warning, TEXT("%s"), *Message);
		WBApi::OnLog().Broadcast(Message, true);
	}

	/**
	 * 명령 인자 → 설정의 기본 접두어. **둘 다 비면 아무 클래스와도 안 맞는 글자를 돌려준다** — 빈 접두어는 `StartsWith`가 모든
	 * 위젯(엔진 · 플러그인 것까지)에 참이라, 그대로 두면 `WB.AutoAll`이 엔진 위젯마다 블루프린트를 만든다.
	 */
	FString ResolvePrefix(const FString& Arg)
	{
		const FString Prefix = UWidgetBuilderSettings::ResolvePrefix(Arg);
		if (Prefix.IsEmpty())
		{
			Warn(TEXT("접두어가 없다 — 명령에 주거나(WB.AutoAll XY) 프로젝트 설정 ▸ 플러그인 ▸ Widget Builder ▸ Default Prefix를 채운다."));
			return TEXT("<unset>");
		}
		return Prefix;
	}

	/** 콘솔이 공백으로 자른 인자를 다시 붙여 따옴표를 살린다(`"체력 100"`을 한 값으로). */
	TArray<FString> Tokenize(const TArray<FString>& Args)
	{
		const FString Line = FString::Join(Args, TEXT(" "));
		TArray<FString> Out;
		FString Token;
		bool bQuoted = false;
		for (const TCHAR Char : Line)
		{
			if (Char == TEXT('"'))
			{
				bQuoted = !bQuoted;
				continue;
			}
			if (!bQuoted && FChar::IsWhitespace(Char))
			{
				if (!Token.IsEmpty())
				{
					Out.Add(Token);
					Token.Reset();
				}
				continue;
			}
			Token.AppendChar(Char);
		}
		if (!Token.IsEmpty())
		{
			Out.Add(Token);
		}
		return Out;
	}

	FString JoinFrom(const TArray<FString>& Tokens, int32 Start)
	{
		TArray<FString> Rest;
		for (int32 Index = Start; Index < Tokens.Num(); ++Index)
		{
			Rest.Add(Tokens[Index]);
		}
		return FString::Join(Rest, TEXT(" "));
	}

	IAssetRegistry& Registry()
	{
		return FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
	}

	UWidgetBlueprint* FindWidgetBlueprint(const FString& NameOrPath)
	{
		if (NameOrPath.IsEmpty())
		{
			return nullptr;
		}
		if (NameOrPath.StartsWith(TEXT("/")))
		{
			FString ObjectPath = NameOrPath;
			if (!ObjectPath.Contains(TEXT(".")))
			{
				ObjectPath += TEXT(".") + FPackageName::GetShortName(NameOrPath);
			}
			return LoadObject<UWidgetBlueprint>(nullptr, *ObjectPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
		}
		TArray<FAssetData> Assets;
		Registry().GetAssetsByClass(UWidgetBlueprint::StaticClass()->GetClassPathName(), Assets, true);
		for (const FAssetData& Asset : Assets)
		{
			if (Asset.AssetName.ToString().Equals(NameOrPath, ESearchCase::IgnoreCase))
			{
				return Cast<UWidgetBlueprint>(Asset.GetAsset());
			}
		}
		return nullptr;
	}

	UWidgetBlueprint* Current(bool bWarn = true)
	{
		if (GCurrent.IsValid())
		{
			return GCurrent.Get();
		}
		if (GEditor)
		{
			const TArray<UObject*> Edited = GEditor->GetEditorSubsystem<UAssetEditorSubsystem>()->GetAllEditedAssets();
			for (int32 Index = Edited.Num() - 1; Index >= 0; --Index)
			{
				if (UWidgetBlueprint* Blueprint = Cast<UWidgetBlueprint>(Edited[Index]))
				{
					return Blueprint;
				}
			}
		}
		if (bWarn)
		{
			Warn(TEXT("대상 위젯 블루프린트가 없다 — `WB.Use 이름`으로 고르거나 위젯 블루프린트를 열어 둘 것."));
		}
		return nullptr;
	}

	/** 네이티브 짧은 이름(`TextBlock` · `CBHealthWidget`) · `/Script/…` 경로 · 위젯 블루프린트 이름(`WBP_ListEntry`). */
	UClass* ResolveClass(const FString& In, UClass* Base)
	{
		UClass* Found = nullptr;
		if (In.StartsWith(TEXT("/")))
		{
			Found = LoadObject<UClass>(nullptr, *In, nullptr, LOAD_NoWarn | LOAD_Quiet);
		}
		else if (!In.IsEmpty())
		{
			Found = FindFirstObject<UClass>(*In, EFindFirstObjectOptions::NativeFirst);
			if (!Found && In.Len() > 1 && (In[0] == TEXT('U') || In[0] == TEXT('A')) && FChar::IsUpper(In[1]))
			{
				Found = FindFirstObject<UClass>(*In.Mid(1), EFindFirstObjectOptions::NativeFirst);
			}
		}
		if (!Found)
		{
			if (const UWidgetBlueprint* Blueprint = FindWidgetBlueprint(In))
			{
				Found = Blueprint->GeneratedClass;
			}
		}
		return (Found && (!Base || Found->IsChildOf(Base))) ? Found : nullptr;
	}

	/** 이 클래스를 부모로 한 위젯 블루프린트의 클래스(부모가 같으면 우선). */
	UClass* FindWidgetBlueprintClassFor(UClass* Base)
	{
		TArray<FAssetData> Assets;
		Registry().GetAssetsByClass(UWidgetBlueprint::StaticClass()->GetClassPathName(), Assets, true);
		UClass* ChildMatch = nullptr;
		for (const FAssetData& Asset : Assets)
		{
			FString Tag;
			if (!Asset.GetTagValue(FName(TEXT("ParentClass")), Tag))
			{
				continue;
			}
			const FString ParentPath = FPackageName::ExportTextPathToObjectPath(Tag);
			const UClass* Parent = FindObject<UClass>(nullptr, *ParentPath);
			if (!Parent || !Parent->IsChildOf(Base))
			{
				continue;
			}
			const UWidgetBlueprint* Blueprint = Cast<UWidgetBlueprint>(Asset.GetAsset());
			if (!Blueprint || !Blueprint->GeneratedClass)
			{
				continue;
			}
			if (Parent == Base)
			{
				return Blueprint->GeneratedClass;
			}
			ChildMatch = ChildMatch ? ChildMatch : Blueprint->GeneratedClass.Get();
		}
		return ChildMatch;
	}

	void Touch(UWidgetBlueprint* Blueprint, bool bStructural)
	{
		// 구조가 바뀌면 스켈레톤을 다시 짜야 변수 · 디자이너 미리보기가 따라온다.
		if (bStructural)
		{
			FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
		}
		else
		{
			FBlueprintEditorUtils::MarkBlueprintAsModified(Blueprint);
		}
	}

	/** 부모 클래스(C++)가 이름으로 받는 위젯 변수(BindWidget · BindWidgetOptional), 부모 쪽부터. */
	TArray<FObjectProperty*> BindProperties(UClass* Parent)
	{
		TArray<UClass*> Chain;
		for (UClass* Class = Parent; Class && Class != UUserWidget::StaticClass(); Class = Class->GetSuperClass())
		{
			Chain.Insert(Class, 0);
		}
		TArray<FObjectProperty*> Out;
		for (UClass* Class : Chain)
		{
			for (TFieldIterator<FObjectProperty> It(Class, EFieldIteratorFlags::ExcludeSuper); It; ++It)
			{
				if (It->PropertyClass && It->PropertyClass->IsChildOf(UWidget::StaticClass())
					&& (It->HasMetaData(TEXT("BindWidget")) || It->HasMetaData(TEXT("BindWidgetOptional"))))
				{
					Out.Add(*It);
				}
			}
		}
		return Out;
	}

	FString Pretty(const FString& Name)
	{
		FString Out = Name;
		for (const TCHAR* Suffix : { TEXT("Text"), TEXT("Button"), TEXT("Label") })
		{
			if (Out.Len() > FCString::Strlen(Suffix) && Out.EndsWith(Suffix))
			{
				Out.LeftChopInline(FCString::Strlen(Suffix));
			}
		}
		return Out;
	}

	/** 부모 C++이 단 배치 힌트(meta). 없으면 빈 문자열. */
	FString Meta(const FProperty* Property, const TCHAR* Key)
	{
		return Property && Property->HasMetaData(Key) ? Property->GetMetaData(Key) : FString();
	}

	FString Meta(const UClass* Class, const TCHAR* Key)
	{
		return (Class && Class->HasMetaData(Key)) ? Class->GetMetaData(Key) : FString();
	}

	/** 선언 종류가 추상(UWidget · UPanelWidget)이면 힌트 · 이름을 보고 알맞은 위젯을 고른다. */
	UClass* PickConcreteClass(UClass* Declared, const FString& Name, const FString& ClassHint = FString())
	{
		if (!ClassHint.IsEmpty())
		{
			// `WBClass` 힌트가 우선(선언 종류에 맞을 때만).
			if (UClass* Hinted = ResolveClass(ClassHint, Declared); Hinted && !Hinted->HasAnyClassFlags(CLASS_Abstract))
			{
				return Hinted;
			}
		}
		if (Declared->IsChildOf(UUserWidget::StaticClass()))
		{
			if (UClass* FromBlueprint = FindWidgetBlueprintClassFor(Declared))
			{
				return FromBlueprint;
			}
			return Declared->HasAnyClassFlags(CLASS_Abstract) ? nullptr : Declared;
		}
		if (!Declared->HasAnyClassFlags(CLASS_Abstract) && Declared != UWidget::StaticClass())
		{
			return Declared;
		}
		if (Declared->IsChildOf(UPanelWidget::StaticClass()))
		{
			return UVerticalBox::StaticClass();
		}
		const FString Lower = Name.ToLower();
		if (Lower.Contains(TEXT("group")) || Lower.Contains(TEXT("container")))
		{
			return UVerticalBox::StaticClass();
		}
		if (Lower.EndsWith(TEXT("text")))
		{
			return UTextBlock::StaticClass();
		}
		if (Lower.Contains(TEXT("area")))
		{
			return UBorder::StaticClass();
		}
		return UImage::StaticClass();
	}

	/**
	 * **UI 글꼴.** 엔진 기본 글꼴(Roboto)에는 한글이 없어서 게임 화면에서 네모로 나온다. 그래서 Roboto(기본) + DroidSansFallback(한글 · CJK)을
	 * 합친 글꼴 애셋을 한 번 만들어 두고, 자동으로 만드는 모든 글자가 이것을 쓴다.
	 */
	// ======================================================================== 테마(색 · 글꼴 · 모양)

	/**
	 * **UI 테마.** 위젯마다 색을 손으로 지정하면 나중에 분위기를 바꿀 때 전부 다시 만져야 한다. 그래서 색 · 글자 크기 · 곡률을 여기 한 곳에 모으고,
	 * 자동 배치는 "무슨 역할인지"(`WBStyle`)만 보고 이 표에서 값을 꺼내 쓴다.
	 */
	struct FWBTheme
	{
		FString Name = TEXT("Tactical");
		FLinearColor Primary   = FLinearColor(0.16f, 0.62f, 0.95f);   // 주 색(강조 · 확인 버튼)
		FLinearColor Secondary = FLinearColor(0.35f, 0.40f, 0.48f);   // 보조(보통 버튼)
		FLinearColor Background= FLinearColor(0.02f, 0.03f, 0.05f, 0.92f); // 창 바탕
		FLinearColor Surface   = FLinearColor(1.f, 1.f, 1.f, 0.06f);  // 카드 · 줄 바탕
		FLinearColor Danger    = FLinearColor(0.85f, 0.18f, 0.18f);
		FLinearColor Warning   = FLinearColor(0.95f, 0.70f, 0.18f);
		FLinearColor Text      = FLinearColor(0.94f, 0.95f, 0.97f);
		FLinearColor TextDim   = FLinearColor(0.64f, 0.68f, 0.74f);
		FLinearColor Line      = FLinearColor(1.f, 1.f, 1.f, 0.14f);  // 구분선 · 테두리
		float Radius = 8.f;      // 모서리 곡률
		float Blur = 12.f;       // 창 뒤 흐림
		int32 HeaderSize = 24;   // 제목
		int32 BodySize = 18;     // 본문
		int32 NumberSize = 30;   // 숫자(탄약 · 티켓처럼 멀리서 읽는 것)
		bool bTextOutline = true;
	};

	FWBTheme GTheme;

	/** 내장 테마. 애셋 없이 바로 쓸 수 있게 코드에 넣어 둔다(`WB.ApplyTheme` 참고). */
	bool BuiltInTheme(const FString& Name, FWBTheme& Out)
	{
		const FString Key = Name.ToLower();
		// 예전 이름 `Tarkov` · `raid`도 받는다 — 공개하며 다른 게임 이름을 테마 이름에서 뺐다(쓰던 프로젝트 설정 · 명령은 그대로 돈다)
		if (Key == TEXT("tactical") || Key == TEXT("tarkov") || Key == TEXT("raid") || Key.IsEmpty())
		{
			// **전술풍.** 거의 검은 판 · 1픽셀 가는 테두리 · 각진 모서리 · 낮은 채도의 카키 강조.
			// 정보가 빽빽해도 읽히는 이유는 **색을 아끼기** 때문이다 — 강조색은 정말 중요한 것에만 쓴다.
			Out = FWBTheme();
			Out.Name = TEXT("Tactical");
			Out.Primary   = FLinearColor(0.75f, 0.64f, 0.42f);
			Out.Secondary = FLinearColor(0.24f, 0.24f, 0.22f);
			Out.Background= FLinearColor(0.055f, 0.055f, 0.05f, 0.94f);
			Out.Surface   = FLinearColor(0.10f, 0.10f, 0.09f, 0.90f);
			Out.Danger    = FLinearColor(0.62f, 0.23f, 0.20f);
			Out.Warning   = FLinearColor(0.78f, 0.64f, 0.12f);
			Out.Text      = FLinearColor(0.78f, 0.78f, 0.74f);
			Out.TextDim   = FLinearColor(0.49f, 0.49f, 0.46f);
			Out.Line      = FLinearColor(0.32f, 0.32f, 0.29f, 0.85f);
			// **각진 모서리.** 둥글면 군용 장비가 아니라 앱처럼 보인다.
			Out.Radius    = 0.f;
			Out.Blur      = 8.f;
			Out.HeaderSize = 20;
			Out.BodySize = 15;
			Out.NumberSize = 28;
			return true;
		}
		if (Key == TEXT("scifidark") || Key == TEXT("dark"))
		{
			Out = FWBTheme();
			Out.Name = TEXT("SciFiDark");
			Out.Primary   = FLinearColor(0.16f, 0.62f, 0.95f);
			Out.Secondary = FLinearColor(0.35f, 0.40f, 0.48f);
			Out.Background= FLinearColor(0.02f, 0.03f, 0.05f, 0.92f);
			Out.Surface   = FLinearColor(1.f, 1.f, 1.f, 0.06f);
			Out.Danger    = FLinearColor(0.85f, 0.18f, 0.18f);
			Out.Warning   = FLinearColor(0.95f, 0.70f, 0.18f);
			Out.Text      = FLinearColor(0.94f, 0.95f, 0.97f);
			Out.TextDim   = FLinearColor(0.64f, 0.68f, 0.74f);
			Out.Line      = FLinearColor(1.f, 1.f, 1.f, 0.14f);
			Out.Radius    = 8.f;
			return true;
		}
		if (Key == TEXT("modernlight") || Key == TEXT("light"))
		{
			Out = FWBTheme();
			Out.Name = TEXT("ModernLight");
			Out.Primary = FLinearColor(0.10f, 0.45f, 0.90f);
			Out.Secondary = FLinearColor(0.72f, 0.75f, 0.80f);
			Out.Background = FLinearColor(0.95f, 0.96f, 0.97f, 0.96f);
			Out.Surface = FLinearColor(0.f, 0.f, 0.f, 0.05f);
			Out.Text = FLinearColor(0.08f, 0.09f, 0.11f);
			Out.TextDim = FLinearColor(0.35f, 0.38f, 0.42f);
			Out.Line = FLinearColor(0.f, 0.f, 0.f, 0.12f);
			Out.bTextOutline = false;   // 밝은 바탕에서는 검은 테두리가 지저분하다.
			return true;
		}
		if (Key == TEXT("field") || Key == TEXT("military"))
		{
			// 전장 바디캠 분위기: 낮은 채도 · 국방색 · 각진 느낌(곡률 작게).
			Out = FWBTheme();
			Out.Name = TEXT("Field");
			Out.Primary = FLinearColor(0.55f, 0.62f, 0.32f);
			Out.Secondary = FLinearColor(0.30f, 0.32f, 0.28f);
			Out.Background = FLinearColor(0.04f, 0.045f, 0.035f, 0.90f);
			Out.Warning = FLinearColor(0.88f, 0.66f, 0.20f);
			Out.Text = FLinearColor(0.90f, 0.91f, 0.86f);
			Out.TextDim = FLinearColor(0.62f, 0.64f, 0.58f);
			Out.Radius = 3.f;
			Out.Blur = 6.f;
			return true;
		}
		return false;
	}

	const TCHAR* ThemeSection = TEXT("WidgetBuilder");

	/** 고른 테마를 기억한다(에디터를 껐다 켜도 남게). */
	void SaveThemeChoice()
	{
		GConfig->SetString(ThemeSection, TEXT("Theme"), *GTheme.Name, GEditorPerProjectIni);
		GConfig->Flush(false, GEditorPerProjectIni);
	}

	void LoadThemeChoice()
	{
		FString Saved;
		if (GConfig->GetString(ThemeSection, TEXT("Theme"), Saved, GEditorPerProjectIni))
		{
			BuiltInTheme(Saved, GTheme);
		}
	}

	// ------------------------------------------------------------------ 브러시

	/**
	 * **둥근 판.** 단색 사각형은 2010년대 UI처럼 보인다. 슬레이트가 그려 주는 둥근 상자를 쓰면 이미지 애셋 없이도 요즘 모양이 난다.
	 * `Radius < 0`이면 테마 기본값.
	 */
	FSlateBrush RoundedBrush(const FLinearColor& Color, float Radius = -1.f, const FLinearColor& Outline = FLinearColor(0.f, 0.f, 0.f, 0.f), float OutlineWidth = 0.f)
	{
		const float Use = Radius < 0.f ? GTheme.Radius : Radius;
		FSlateBrush Brush;
		Brush.DrawAs = ESlateBrushDrawType::RoundedBox;
		Brush.TintColor = FSlateColor(Color);
		Brush.OutlineSettings = FSlateBrushOutlineSettings(FVector4(Use, Use, Use, Use), FSlateColor(Outline), OutlineWidth);
		return Brush;
	}

	UFont* EnsureUiFont(const FString& Folder)
	{
		static TWeakObjectPtr<UFont> Cached;
		if (Cached.IsValid())
		{
			return Cached.Get();
		}
		const FString PackageName = (Folder.IsEmpty() ? DefaultFolder() : Folder) / TEXT("Fonts/F_UI");
		if (UFont* Existing = LoadObject<UFont>(nullptr, *(PackageName + TEXT(".F_UI")), nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			Cached = Existing;
			return Existing;
		}

		auto LoadFace = [](const TCHAR* Path) -> UObject*
		{
			return LoadObject<UObject>(nullptr, Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
		};
		UObject* Regular = LoadFace(TEXT("/Engine/EngineFonts/Faces/RobotoRegular.RobotoRegular"));
		UObject* Bold = LoadFace(TEXT("/Engine/EngineFonts/Faces/RobotoBold.RobotoBold"));
		UObject* Fallback = LoadFace(TEXT("/Engine/EngineFonts/Faces/DroidSansFallback.DroidSansFallback"));
		if (!Regular)
		{
			Warn(TEXT("엔진 글꼴 페이스를 찾지 못했다 — 글자는 기본 글꼴로 만든다(한글이 네모로 나올 수 있다)."));
			return nullptr;
		}

		UPackage* Package = CreatePackage(*PackageName);
		UFont* Font = NewObject<UFont>(Package, TEXT("F_UI"), RF_Public | RF_Standalone | RF_Transactional);
		Font->FontCacheType = EFontCacheType::Runtime;
		Font->LegacyFontSize = 18;
		Font->LegacyFontName = TEXT("Regular");

		auto AddEntry = [](FTypeface& Typeface, FName Name, UObject* Face)
		{
			if (!Face)
			{
				return;
			}
			FTypefaceEntry Entry(Name);
			Entry.Font = FFontData(Face);
			Typeface.Fonts.Add(MoveTemp(Entry));
		};
		AddEntry(Font->CompositeFont.DefaultTypeface, TEXT("Regular"), Regular);
		AddEntry(Font->CompositeFont.DefaultTypeface, TEXT("Bold"), Bold ? Bold : Regular);
		// 기본 글꼴에 없는 글자(한글 · 한자 · 가나)는 여기서 그린다.
		AddEntry(Font->CompositeFont.FallbackTypeface.Typeface, TEXT("Fallback"), Fallback);

		FAssetRegistryModule::AssetCreated(Font);
		Package->MarkPackageDirty();
		UEditorLoadingAndSavingUtils::SavePackages({ Package }, false);
		Say(FString::Printf(TEXT("UI 글꼴을 만들었다: %s (Roboto + DroidSansFallback — 한글 포함)"), *PackageName));
		Cached = Font;
		return Font;
	}

	/** 자동으로 만드는 글자가 쓸 글꼴. 만들어 둔 UI 글꼴이 없으면 엔진 기본. */
	FSlateFontInfo UiFontInfo(int32 Size, bool bBold)
	{
		UFont* Font = EnsureUiFont(DefaultFolder());
		FSlateFontInfo Info = Font ? FSlateFontInfo(Font, static_cast<float>(Size), bBold ? TEXT("Bold") : TEXT("Regular"))
		                           : FCoreStyle::GetDefaultFontStyle(bBold ? "Bold" : "Regular", Size);
		if (GTheme.bTextOutline)
		{
			// 게임 화면은 뒤가 무엇이 될지 모른다. 1픽셀 검은 테두리면 하늘 · 눈밭 위에서도 글자가 읽힌다.
			Info.OutlineSettings.OutlineSize = 1;
			Info.OutlineSettings.OutlineColor = FLinearColor(0.f, 0.f, 0.f, 0.85f);
		}
		return Info;
	}

	/** 이미 있는 글자 위젯도 UI 글꼴로 바꾼다(크기는 그대로). 한글이 네모로 나오던 것이 고쳐진다. */
	int32 ApplyUiFont(UWidgetBlueprint* Blueprint)
	{
		UFont* Font = EnsureUiFont(DefaultFolder());
		if (!Font || !Blueprint->WidgetTree)
		{
			return 0;
		}
		int32 Changed = 0;
		TArray<UWidget*> All;
		Blueprint->WidgetTree->GetAllWidgets(All);
		for (UWidget* Widget : All)
		{
			UTextBlock* Text = Cast<UTextBlock>(Widget);
			if (!Text)
			{
				continue;
			}
			FSlateFontInfo Info = Text->GetFont();
			if (Info.FontObject == Font)
			{
				continue;
			}
			const bool bBold = Info.TypefaceFontName == TEXT("Bold");
			Text->Modify();
			Text->SetFont(FSlateFontInfo(Font, Info.Size > 0.f ? Info.Size : 18.f, bBold ? TEXT("Bold") : TEXT("Regular")));
			++Changed;
		}
		return Changed;
	}

	/** 자리 표시용 모양. 디자이너가 알아보고 고칠 수 있을 만큼만. */
	// ------------------------------------------------------------------ 역할별 모양(`WBStyle`)

	/** 글자 역할 → 크기 · 색. 이름을 못 알아보면 본문으로 본다. */
	void StyleText(UTextBlock* Text, const FString& Role)
	{
		if (!Text)
		{
			return;
		}
		const FString Key = Role.ToLower();
		int32 Size = GTheme.BodySize;
		bool bBold = false;
		FLinearColor Color = GTheme.Text;
		if (Key == TEXT("title") || Key == TEXT("titletext") || Key == TEXT("header") || Key == TEXT("headertext"))
		{
			Size = GTheme.HeaderSize;
			bBold = true;
		}
		else if (Key == TEXT("number") || Key == TEXT("numbertext") || Key == TEXT("big"))
		{
			Size = GTheme.NumberSize;
			bBold = true;
		}
		else if (Key == TEXT("dim") || Key == TEXT("dimtext") || Key == TEXT("caption"))
		{
			Color = GTheme.TextDim;
			Size = FMath::Max(12, GTheme.BodySize - 2);
		}
		else if (Key == TEXT("danger") || Key == TEXT("dangertext"))
		{
			Color = GTheme.Danger;
			bBold = true;
		}
		else if (Key == TEXT("warning") || Key == TEXT("warningtext"))
		{
			Color = GTheme.Warning;
			bBold = true;
		}
		Text->SetFont(UiFontInfo(Size, bBold));
		Text->SetColorAndOpacity(FSlateColor(Color));
		// 밝은 하늘 · 눈밭 위에서도 글자가 살아남게. 테두리만으로 부족한 경우를 대비해 옅은 그림자도 같이 깐다.
		Text->SetShadowOffset(FVector2D(1.f, 1.f));
		Text->SetShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, GTheme.bTextOutline ? 0.45f : 0.25f));
	}

	/** 버튼 상태별 색. 기본 UMG 버튼은 눌러도 티가 안 나서 죽은 화면처럼 보인다. */
	void StyleButton(UButton* Button, const FString& Kind)
	{
		if (!Button)
		{
			return;
		}
		const FString Key = Kind.ToLower();
		FLinearColor Base = GTheme.Secondary;
		if (Key.StartsWith(TEXT("primary")))
		{
			Base = GTheme.Primary;
		}
		else if (Key.StartsWith(TEXT("danger")))
		{
			Base = GTheme.Danger;
		}
		else if (Key.StartsWith(TEXT("warning")))
		{
			Base = GTheme.Warning;
		}
		// 보통 버튼은 평소엔 조용히 있다가 올리면 살아난다 — 화면이 버튼 색으로 시끄러워지지 않게.
		const bool bQuiet = !Key.StartsWith(TEXT("primary")) && !Key.StartsWith(TEXT("danger")) && !Key.StartsWith(TEXT("warning"));

		FButtonStyle Style = Button->GetStyle();
		Style.Normal   = RoundedBrush(FLinearColor(Base.R, Base.G, Base.B, bQuiet ? 0.28f : 0.85f), -1.f, GTheme.Line, 1.f);
		Style.Hovered  = RoundedBrush(FLinearColor(Base.R * 1.25f, Base.G * 1.25f, Base.B * 1.25f, 0.95f), -1.f, FLinearColor(1.f, 1.f, 1.f, 0.35f), 1.f);
		Style.Pressed  = RoundedBrush(FLinearColor(Base.R * 0.6f, Base.G * 0.6f, Base.B * 0.6f, 1.f), -1.f, FLinearColor(1.f, 1.f, 1.f, 0.2f), 1.f);
		Style.Disabled = RoundedBrush(FLinearColor(0.35f, 0.35f, 0.35f, 0.35f));
		Style.NormalPadding = FMargin(16.f, 9.f);
		Style.PressedPadding = FMargin(16.f, 10.f, 16.f, 8.f);
		Button->SetStyle(Style);
	}

	/** 막대 역할별 색(체력 · 탄약 · 점령). 트랙은 어둡게 깔고 채움만 색을 준다. */
	void StyleBar(UProgressBar* Bar, const FString& Kind)
	{
		if (!Bar)
		{
			return;
		}
		const FString Key = Kind.ToLower();
		FLinearColor Fill = GTheme.Primary;
		if (Key.Contains(TEXT("health")) || Key.Contains(TEXT("hp")))
		{
			Fill = FLinearColor(0.85f, 0.22f, 0.20f);
		}
		else if (Key.Contains(TEXT("stamina")) || Key.Contains(TEXT("energy")))
		{
			Fill = FLinearColor(0.35f, 0.80f, 0.45f);
		}
		else if (Key.Contains(TEXT("ammo")))
		{
			Fill = GTheme.Warning;
		}
		FProgressBarStyle Style = Bar->GetWidgetStyle();
		const float Radius = FMath::Min(GTheme.Radius, 6.f);
		Style.BackgroundImage = RoundedBrush(FLinearColor(0.f, 0.f, 0.f, 0.55f), Radius, GTheme.Line, 1.f);
		Style.FillImage = RoundedBrush(Fill, Radius);
		Bar->SetWidgetStyle(Style);
		// 채움 색은 브러시가 낸다. 흰색을 곱해 그대로 통과시키고, 팀 색은 게임이 실행 중에 덮어쓴다.
		Bar->SetFillColorAndOpacity(FLinearColor::White);
	}

	/** 판 · 카드 · 구분선. */
	void StyleBorder(UBorder* Border, const FString& Kind)
	{
		if (!Border)
		{
			return;
		}
		const FString Key = Kind.ToLower();
		if (Key.Contains(TEXT("panel")) || Key.Contains(TEXT("window")))
		{
			Border->SetBrush(RoundedBrush(GTheme.Background, GTheme.Radius * 1.5f, GTheme.Line, 1.f));
			Border->SetPadding(FMargin(24.f, 20.f));
		}
		else if (Key.Contains(TEXT("separator")) || Key.Contains(TEXT("line")))
		{
			Border->SetBrush(RoundedBrush(GTheme.Line, 1.f));
			Border->SetPadding(FMargin(0.f));
		}
		else
		{
			Border->SetBrush(RoundedBrush(GTheme.Surface, -1.f, GTheme.Line, 1.f));
			Border->SetPadding(FMargin(12.f, 8.f));
		}
	}

	/** 아이콘 폴더에서 이름이 비슷한 그림을 찾는다(`HealthIcon` → `T_Icon_Health`). */
	UTexture2D* FindIcon(const FString& WidgetName)
	{
		FString Key = WidgetName;
		Key.RemoveFromEnd(TEXT("Icon"));
		Key.RemoveFromEnd(TEXT("Image"));
		Key.RemoveFromEnd(TEXT("Button"));
		if (Key.Len() < 3)
		{
			return nullptr;
		}
		for (const FString& Folder : GetDefault<UWidgetBuilderSettings>()->IconFolders)
		{
			TArray<FAssetData> Assets;
			Registry().GetAssetsByPath(FName(*Folder), Assets, true);
			for (const FAssetData& Asset : Assets)
			{
				// `T_Icon_Health` · `Icon_Health` · `Health` 다 받아 준다.
				if (Asset.AssetName.ToString().Contains(Key, ESearchCase::IgnoreCase))
				{
					if (UTexture2D* Texture = Cast<UTexture2D>(Asset.GetAsset()))
					{
						return Texture;
					}
				}
			}
		}
		return nullptr;
	}

	/** 이름 붙은 스타일 하나를 위젯에 입힌다(`WBStyle` · `WB.Style`). */
	bool ApplyStyle(UWidget* Widget, const FString& StyleName)
	{
		if (!Widget || StyleName.IsEmpty())
		{
			return false;
		}
		if (UTextBlock* Text = Cast<UTextBlock>(Widget))
		{
			StyleText(Text, StyleName);
			return true;
		}
		if (UButton* Button = Cast<UButton>(Widget))
		{
			StyleButton(Button, StyleName);
			return true;
		}
		if (UProgressBar* Bar = Cast<UProgressBar>(Widget))
		{
			StyleBar(Bar, StyleName);
			return true;
		}
		if (UBorder* Border = Cast<UBorder>(Widget))
		{
			StyleBorder(Border, StyleName);
			return true;
		}
		if (UImage* Image = Cast<UImage>(Widget))
		{
			const FString Key = StyleName.ToLower();
			if (Key.Contains(TEXT("separator")) || Key.Contains(TEXT("line")))
			{
				Image->SetBrush(RoundedBrush(GTheme.Line, 1.f));
				// **세로 1픽셀을 못 박는다.** 가로 0은 "부모가 정하라"는 뜻인데, 세로까지 비워 두면 세로 상자가
				// 기본 크기(32)를 줘서 구분선이 통째로 회색 막대가 된다 — 창이 띠 두 개로 보이던 이유.
				Image->SetDesiredSizeOverride(FVector2D(1.f, 1.f));
			}
			else
			{
				Image->SetColorAndOpacity(Key.Contains(TEXT("danger")) ? GTheme.Danger : GTheme.Text);
			}
			return true;
		}
		return false;
	}

	/** C++ 힌트(`WBStyle` · `WBFont` · `WBFillType` · `WBRounded`)를 갓 만든 위젯에 반영한다. */
	void ApplyStyleHints(UWidget* Widget, const FProperty* Prop)
	{
		if (!Widget || !Prop)
		{
			return;
		}
		const FString Style = Meta(Prop, TEXT("WBStyle"));
		if (!Style.IsEmpty())
		{
			ApplyStyle(Widget, Style);
		}
		const FString FillType = Meta(Prop, TEXT("WBFillType"));
		if (!FillType.IsEmpty())
		{
			StyleBar(Cast<UProgressBar>(Widget), FillType);
		}
		const FString Rounded = Meta(Prop, TEXT("WBRounded"));
		if (!Rounded.IsEmpty())
		{
			const float Radius = FCString::Atof(*Rounded);
			if (UBorder* Border = Cast<UBorder>(Widget))
			{
				Border->SetBrush(RoundedBrush(Border->GetBrushColor(), Radius, GTheme.Line, 1.f));
			}
			else if (UButton* Button = Cast<UButton>(Widget))
			{
				FButtonStyle ButtonStyle = Button->GetStyle();
				auto Round = [Radius](FSlateBrush& Brush)
				{
					Brush.DrawAs = ESlateBrushDrawType::RoundedBox;
					Brush.OutlineSettings.CornerRadii = FVector4(Radius, Radius, Radius, Radius);
				};
				Round(ButtonStyle.Normal);
				Round(ButtonStyle.Hovered);
				Round(ButtonStyle.Pressed);
				Round(ButtonStyle.Disabled);
				Button->SetStyle(ButtonStyle);
			}
		}
		// 글꼴은 크기(숫자)나 팔레트 이름(Header · Body · Number)으로 준다.
		const FString FontHint = Meta(Prop, TEXT("WBFont"));
		if (UTextBlock* Text = Cast<UTextBlock>(Widget); Text && !FontHint.IsEmpty())
		{
			if (FontHint.IsNumeric())
			{
				Text->SetFont(UiFontInfo(FMath::Max(8, FCString::Atoi(*FontHint)), true));
			}
			else
			{
				StyleText(Text, FontHint);
			}
		}
	}

	/** 이미 만들어 둔 위젯 전체에 지금 테마를 다시 입힌다(`WB.ApplyTheme`). */
	int32 Restyle(UWidgetBlueprint* Blueprint)
	{
		if (!Blueprint->WidgetTree)
		{
			return 0;
		}
		UClass* Parent = Blueprint->ParentClass;
		TMap<FName, const FProperty*> ByName;
		for (FObjectProperty* Prop : BindProperties(Parent))
		{
			ByName.Add(Prop->GetFName(), Prop);
		}

		TArray<UWidget*> All;
		Blueprint->WidgetTree->GetAllWidgets(All);
		int32 Changed = 0;
		for (UWidget* Widget : All)
		{
			const FString Name = Widget->GetName();
			Widget->Modify();
			if (UTextBlock* Text = Cast<UTextBlock>(Widget))
			{
				// 자동으로 만든 제목 · 라벨은 이름만 봐도 역할을 안다.
				const FString Role = Name.StartsWith(TEXT("AutoTitle")) ? TEXT("Title") : (Name.StartsWith(TEXT("AutoLabel")) ? TEXT("Dim") : TEXT("Body"));
				StyleText(Text, Role);
				++Changed;
			}
			else if (UButton* Button = Cast<UButton>(Widget))
			{
				const bool bPrimary = Name.Contains(TEXT("Confirm")) || Name.Contains(TEXT("Deploy")) || Name.Contains(TEXT("Play")) || Name.Contains(TEXT("Apply"));
				const bool bDanger = Name.Contains(TEXT("Quit")) || Name.Contains(TEXT("Delete")) || Name.Contains(TEXT("Remove"));
				StyleButton(Button, bPrimary ? TEXT("Primary") : (bDanger ? TEXT("Danger") : TEXT("Secondary")));
				++Changed;
			}
			else if (UProgressBar* Bar = Cast<UProgressBar>(Widget))
			{
				StyleBar(Bar, Name);
				++Changed;
			}
			else if (UBorder* Border = Cast<UBorder>(Widget))
			{
				if (Name == TEXT("AutoBack"))
				{
					StyleBorder(Border, Meta(Parent, TEXT("WBLayout")) == TEXT("Panel") ? TEXT("Panel") : TEXT("Card"));
					++Changed;
				}
				else if (Name.EndsWith(TEXT("Back")) || Name.Contains(TEXT("Separator")))
				{
					StyleBorder(Border, Name);
					++Changed;
				}
			}
			// C++ 힌트가 있으면 그것이 이긴다.
			if (const FProperty* const* Prop = ByName.Find(Widget->GetFName()))
			{
				ApplyStyleHints(Widget, *Prop);
			}
		}
		return Changed;
	}

	void Decorate(UWidgetTree* Tree, UWidget* Widget, const FString& Name)
	{
		const FString Lower = Name.ToLower();
		if (UTextBlock* Text = Cast<UTextBlock>(Widget))
		{
			Text->SetText(FText::FromString(Pretty(Name)));
			// 이름에서 역할을 읽는다: 제목은 크게, 숫자는 아주 크게, 설명은 흐리게.
			const bool bTitle = Lower.Contains(TEXT("title")) || Lower.Contains(TEXT("header"));
			const bool bNumber = Lower.Contains(TEXT("ammo")) || Lower.Contains(TEXT("ticket")) || Lower.Contains(TEXT("count")) || Lower.Contains(TEXT("score"));
			const bool bDim = Lower.Contains(TEXT("detail")) || Lower.Contains(TEXT("hint")) || Lower.Contains(TEXT("caption")) || Lower.Contains(TEXT("label"));
			StyleText(Text, bTitle ? TEXT("Title") : (bNumber ? TEXT("Number") : (bDim ? TEXT("Dim") : TEXT("Body"))));
		}
		else if (UButton* Button = Cast<UButton>(Widget))
		{
			const bool bPrimary = Lower.Contains(TEXT("confirm")) || Lower.Contains(TEXT("deploy")) || Lower.Contains(TEXT("play")) || Lower.Contains(TEXT("apply"));
			const bool bDanger = Lower.Contains(TEXT("quit")) || Lower.Contains(TEXT("delete")) || Lower.Contains(TEXT("remove"));
			StyleButton(Button, bPrimary ? TEXT("Primary") : (bDanger ? TEXT("Danger") : TEXT("Secondary")));

			// **이름표는 나중에 뺄 수 있게 이름을 규칙대로 붙인다.** 이 버튼 안에 다른 위젯이 들어오면
			// (목록 줄처럼) 이름표는 정체불명의 단어가 되어 줄마다 하나씩 더 붙는다.
			const FName LabelName = MakeUniqueObjectName(Tree, UTextBlock::StaticClass(), FName(*(Name + TEXT("_Label"))));
			UTextBlock* Label = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), LabelName);
			Label->SetFlags(RF_Transactional);
			Label->bIsVariable = false;
			Label->SetText(FText::FromString(Pretty(Name)));
			Label->SetFont(UiFontInfo(16, true));
			Label->SetColorAndOpacity(FSlateColor(GTheme.Text));
			Button->AddChild(Label);
		}
		else if (UImage* Image = Cast<UImage>(Widget))
		{
			Image->SetDesiredSizeOverride(FVector2D(24.f, 24.f));
			// 아이콘 폴더에 같은 이름의 그림이 있으면 바로 끼운다(`HealthIcon` → `T_Icon_Health`).
			if (UTexture2D* Icon = FindIcon(Name))
			{
				Image->SetBrushFromTexture(Icon, true);
				Image->SetColorAndOpacity(FLinearColor::White);
			}
			else if (GetDefault<UWidgetBuilderSettings>()->ColorBlockNames.ContainsByPredicate(
				[&Name](const FString& Part) { return Name.Contains(Part, ESearchCase::IgnoreCase); }))
			{
				// 색 칸 — 흰 판으로 보이게. 색은 코드가 `Set Color And Opacity`로 칠한다(흰 판 × 색 = 그 색).
				Image->SetBrush(RoundedBrush(FLinearColor::White, 2.f));
				Image->SetDesiredSizeOverride(FVector2D(24.f, 24.f));
			}
			else
			{
				// **그림이 없으면 아예 안 보이게 접는다.**
				//
				// 색을 칠해 두면 그 자리마다 정체불명의 네모 · 막대가 생긴다 — 아이콘이 아직 없을 뿐인데 버그처럼 보이고,
				// 줄마다 붙으면 화면이 그것으로 뒤덮인다. 텍스처를 넣는 순간(디자이너든 C++이든) 다시 보인다.
				Image->SetBrush(RoundedBrush(FLinearColor(GTheme.TextDim.R, GTheme.TextDim.G, GTheme.TextDim.B, 0.35f), 4.f));
				Image->SetDesiredSizeOverride(FVector2D(24.f, 24.f));
				Image->SetVisibility(ESlateVisibility::Collapsed);
			}
		}
		else if (UProgressBar* Bar = Cast<UProgressBar>(Widget))
		{
			StyleBar(Bar, Name);
			// **비워 둔다.** 65%로 채워 두면 C++이 값을 안 넣는 막대가 게임에서도 65%로 서 있다 —
			// 채워진 막대는 무언가를 뜻하는 것처럼 보여서, 아무 뜻도 없는 것보다 나쁘다.
			Bar->SetPercent(0.f);
		}
		else if (UBorder* Border = Cast<UBorder>(Widget))
		{
			// 투명해도 클릭은 받게(뷰포트 영역 같은 자리).
			Border->SetBrush(RoundedBrush(GTheme.Surface, -1.f, GTheme.Line, 1.f));
			Border->SetVisibility(ESlateVisibility::Visible);
			Border->SetPadding(FMargin(12.f, 8.f));
		}
		else if (UEditableTextBox* Input = Cast<UEditableTextBox>(Widget))
		{
			/**
			 * **입력칸에 변수 이름을 써 두지 않는다.**
			 *
			 * 글자칸은 비워 두면 디자이너가 어디 있는지 못 찾으니 이름을 적어 둔다. 입력칸은 다르다 —
			 * 칸 자체가 이미 보이고, 적어 둔 이름은 **사용자가 무언가를 치기 전까지 그대로 보인다.**
			 * 분대 편성 화면 제목 밑에 `NameBox`라고 떠 있던 것이 그것이다.
			 *
			 * 안내가 필요한 칸은 그 화면이 `Set Hint Text`로 제 말을 넣으면 된다.
			 */
			Input->SetHintText(FText::GetEmpty());
		}
	}

	/** 트리 안에 위젯을 만든다(아직 어디에도 붙이지 않는다). */
	UWidget* ConstructNamed(UWidgetBlueprint* Blueprint, UClass* Class, const FString& Name)
	{
		UWidgetTree* Tree = Blueprint->WidgetTree;
		const FName WidgetName(*Name);
		if (Tree->FindWidget(WidgetName))
		{
			Warn(FString::Printf(TEXT("'%s'가 이미 있다."), *Name));
			return nullptr;
		}
		// 트리 밖에 남은 같은 이름의 찌꺼기(지운 위젯)는 치운다. 같은 이름으로 만들면 엔진이 멈춘다.
		if (UObject* Leftover = StaticFindObjectFast(UObject::StaticClass(), Tree, WidgetName))
		{
			Leftover->Rename(*MakeUniqueObjectName(GetTransientPackage(), Leftover->GetClass(), WidgetName).ToString(), GetTransientPackage(),
			                 REN_DontCreateRedirectors | REN_DoNotDirty);
		}
		UWidget* Widget = Class->IsChildOf(UUserWidget::StaticClass())
			? Tree->ConstructWidget<UUserWidget>(Class, WidgetName)
			: Tree->ConstructWidget<UWidget>(Class, WidgetName);
		if (Widget)
		{
			Widget->SetFlags(RF_Transactional);
			Widget->bIsVariable = true;
			Decorate(Tree, Widget, Name);
		}
		return Widget;
	}

	UPanelWidget* DefaultHost(UWidgetBlueprint* Blueprint)
	{
		if (UPanelWidget* Auto = Cast<UPanelWidget>(Blueprint->WidgetTree->FindWidget(TEXT("AutoLayout"))))
		{
			return Auto;
		}
		return Cast<UPanelWidget>(Blueprint->WidgetTree->RootWidget);
	}

	bool Attach(UPanelWidget* Parent, UWidget* Widget, int32 Index)
	{
		if (!Parent || !Widget)
		{
			return false;
		}
		if (!Parent->CanAddMoreChildren())
		{
			Warn(FString::Printf(TEXT("'%s'는 아이를 하나만 담는다(이미 차 있음)."), *Parent->GetName()));
			return false;
		}
		UPanelSlot* Slot = (Index >= 0 && Index < Parent->GetChildrenCount()) ? Parent->InsertChildAt(Index, Widget) : Parent->AddChild(Widget);
		if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(Slot))
		{
			CanvasSlot->SetAutoSize(true);
			CanvasSlot->SetPosition(FVector2D(40.f, 40.f + 40.f * (Parent->GetChildrenCount() - 1)));
		}
		else if (UVerticalBoxSlot* BoxSlot = Cast<UVerticalBoxSlot>(Slot))
		{
			BoxSlot->SetPadding(FMargin(0.f, 4.f));
		}
		return Slot != nullptr;
	}

	// 값 읽기 도우미(아래 "값 넣기"에 있다).
	TArray<float> Numbers(const FString& In);
	bool AnchorPreset(const FString& In, FAnchors& Out);

	/** 캔버스 · 오버레이 칸에 배치 힌트를 넣는다(앵커 · 위치 · 크기 · 정렬). */
	void ApplyPlacement(UWidget* Widget, const FString& AnchorText, const FString& PosText, const FString& SizeText, const FString& AlignText)
	{
		if (!Widget || !Widget->Slot)
		{
			return;
		}
		if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(Widget->Slot))
		{
			FAnchors Anchors;
			const TArray<float> AnchorNumbers = Numbers(AnchorText);
			if (AnchorPreset(AnchorText, Anchors) || AnchorNumbers.Num() == 2 || AnchorNumbers.Num() == 4)
			{
				if (!AnchorPreset(AnchorText, Anchors))
				{
					Anchors = AnchorNumbers.Num() == 2 ? FAnchors(AnchorNumbers[0], AnchorNumbers[1])
					                                   : FAnchors(AnchorNumbers[0], AnchorNumbers[1], AnchorNumbers[2], AnchorNumbers[3]);
				}
				CanvasSlot->SetAnchors(Anchors);

				/**
				 * **채우는 앵커에서도 `pos()`와 `size()`를 읽는다.**
				 *
				 * 예전에는 여백을 0으로 밀고 그 자리에서 끝냈다. 그래서 `@TopFill size(0,42)`가 **높이 0**이 되고
				 * `@LeftFill pos(0,42) size(340,0)`이 **폭 0**이 됐다 — 크기가 0인 판은 그려지지도, 눌리지도 않는다.
				 * 메인 메뉴가 배경 없이 왼쪽 위에 뭉쳐 있고 단추가 안 눌리던 것이 이것이다.
				 *
				 * 캔버스 채움 칸에서 여백 네 값의 뜻은 **축마다 다르다.**
				 *   채우는 축 : 왼쪽/위 · 오른쪽/아래 = 양쪽에서 들어온 여백
				 *   한 점인 축 : 왼쪽/위 = 자리, 오른쪽/아래 = **크기**
				 * `@TopFill`처럼 섞인 앵커는 축마다 따로 읽어야 한다.
				 */
				const bool bFillX = !FMath::IsNearlyEqual(Anchors.Minimum.X, Anchors.Maximum.X);
				const bool bFillY = !FMath::IsNearlyEqual(Anchors.Minimum.Y, Anchors.Maximum.Y);
				if (bFillX || bFillY)
				{
					const TArray<float> FillPos = Numbers(PosText);
					const TArray<float> FillSize = Numbers(SizeText);
					const FVector2D Spot(FillPos.Num() == 2 ? FillPos[0] : 0.f, FillPos.Num() == 2 ? FillPos[1] : 0.f);
					const FVector2D Extent(FillSize.Num() == 2 ? FillSize[0] : 0.f, FillSize.Num() == 2 ? FillSize[1] : 0.f);

					FMargin Offsets;
					Offsets.Left = Spot.X;
					Offsets.Top = Spot.Y;
					// 채우는 축의 반대쪽은 **여백**(`size()`의 그 축 값 — 안 적으면 0), 한 점인 축은 크기다. 예전에는 채우는 축의 반대쪽을 늘 0으로
					// 밀어 `@Fill pos(56,206)`이 오른쪽 · 아래 끝까지 붙어 바닥 단추를 덮었다(맵 선택 세 기둥, 2026-10-07)
					Offsets.Right = Extent.X;
					Offsets.Bottom = Extent.Y;

					CanvasSlot->SetAutoSize(false);
					CanvasSlot->SetOffsets(Offsets);
					// 정렬은 채움 칸에서 뜻이 없다(양 끝이 이미 정해져 있다).
					CanvasSlot->SetAlignment(FVector2D::ZeroVector);
					return;
				}
			}
			const TArray<float> Align = Numbers(AlignText);
			if (Align.Num() == 2)
			{
				CanvasSlot->SetAlignment(FVector2D(Align[0], Align[1]));
			}
			const TArray<float> Pos = Numbers(PosText);
			if (Pos.Num() == 2)
			{
				CanvasSlot->SetPosition(FVector2D(Pos[0], Pos[1]));
			}
			const TArray<float> Size = Numbers(SizeText);
			if (Size.Num() == 2)
			{
				// 한 축이라도 0이면 '내용에 맞춰라'는 뜻이다. 한글은 영어보다 넓어서 고정 크기로 묶으면 글자가 잘린다.
				if (Size[0] <= 0.f || Size[1] <= 0.f)
				{
					CanvasSlot->SetAutoSize(true);
				}
				else
				{
					CanvasSlot->SetAutoSize(false);
					CanvasSlot->SetSize(FVector2D(Size[0], Size[1]));
				}
			}
		}
		else if (UOverlaySlot* OverlaySlot = Cast<UOverlaySlot>(Widget->Slot))
		{
			// 오버레이 안은 가운데가 기본이다(조준선처럼 겹쳐 놓는 자리).
			OverlaySlot->SetHorizontalAlignment(HAlign_Center);
			OverlaySlot->SetVerticalAlignment(VAlign_Center);
		}
	}

	FString ShortName(const UClass* Class)
	{
		FString Name = Class->GetName();
		Name.RemoveFromEnd(TEXT("Widget"));
		if (Name.Len() > 2 && Name.Left(2) == Name.Left(2).ToUpper() && !FChar::IsDigit(Name[1]))
		{
			// `CBHealth` → `Health`(접두어 두 글자).
			Name.RightChopInline(2);
		}
		return Name;
	}

	/** `WBFill` 힌트: 다른 부모로 만든 위젯 블루프린트를 이 패널 안에 넣는다(이미 있으면 건너뛴다). */
	int32 FillPanel(UWidgetBlueprint* Blueprint, UPanelWidget* Panel, const FString& ClassList)
	{
		if (!Panel || ClassList.IsEmpty())
		{
			return 0;
		}
		TArray<FString> Names;
		ClassList.ParseIntoArray(Names, TEXT(","), true);
		int32 Added = 0;
		/**
		 * **적어 둔 순서대로 담는다.**
		 *
		 * 그냥 뒤에 붙이면 순서가 **어느 조각이 먼저 만들어졌는지**에 달린다 — 나중에 조각을 하나
		 * 더하거나 자리를 옮기면 위아래가 뒤집힌다. 오른쪽 아래에서 인벤토리가 무기 칸 위로 올라가
		 * 있던 것이 그것이다. 자리를 C++이 적은 순서로 못 박으면 과거가 어떻든 같은 결과가 나온다.
		 */
		int32 Slot = 0;
		for (FString Each : Names)
		{
			Each.TrimStartAndEndInline();
			UClass* Parent = ResolveClass(Each, UUserWidget::StaticClass());
			UClass* Concrete = Parent ? FindWidgetBlueprintClassFor(Parent) : nullptr;
			if (!Concrete)
			{
				// **조용히 건너뛰지 않는다.** 여기서 빠지면 그 조각은 화면에 아예 안 나타나는데,
				// 화면만 봐서는 무엇이 빠졌는지 알 수가 없다 — 인벤토리와 조준선이 그렇게 사라졌다.
				Warn(FString::Printf(TEXT("`%s`: `%s`의 위젯 블루프린트가 없어 %s 안에 못 넣었다 — `WB.AutoAll`로 먼저 만들어라"),
				                     *Blueprint->GetName(), *Each, *Panel->GetName()));
				continue;
			}
			const FString ChildName = TEXT("Auto_") + ShortName(Parent);
			if (UWidget* Existing = Blueprint->WidgetTree->FindWidget(FName(*ChildName)))
			{
				/**
				 * **이미 있으면 자리를 옮긴다.**
				 *
				 * 그냥 건너뛰면, C++에서 "무기 칸은 이제 오른쪽 아래 상자에 담긴다"고 바꿔도 예전에
				 * 다른 데 박아 둔 것이 그 자리에 그대로 남는다 — `WB.AutoAll`을 몇 번 돌려도 화면이
				 * 안 바뀐다. 어디에 담기는지는 C++이 정하는 것이니 도구가 그대로 따라야 한다.
				 */
				if (Existing->GetParent() != Panel || Panel->GetChildIndex(Existing) != Slot)
				{
					Existing->RemoveFromParent();
					if (Attach(Panel, Existing, Slot))
					{
						ApplyPlacement(Existing, Meta(Parent, TEXT("WBAnchor")), Meta(Parent, TEXT("WBPos")),
						               Meta(Parent, TEXT("WBSize")), Meta(Parent, TEXT("WBAlign")));
						Say(FString::Printf(TEXT("  %s: %s를 %s 안으로 옮겼다"), *Blueprint->GetName(), *ChildName, *Panel->GetName()));
						++Added;
					}
				}
				++Slot;
				continue;
			}
			UWidget* Child = ConstructNamed(Blueprint, Concrete, ChildName);
			if (Child && Attach(Panel, Child, Slot))
			{
				Child->bIsVariable = false;
				ApplyPlacement(Child, Meta(Parent, TEXT("WBAnchor")), Meta(Parent, TEXT("WBPos")), Meta(Parent, TEXT("WBSize")), Meta(Parent, TEXT("WBAlign")));
				++Added;
			}
			++Slot;
		}
		return Added;
	}

	/** 위젯과 그 아래를 트리에서 떼어 이름을 비운다. */
	void Discard(UWidgetTree* Tree, UWidget* Widget)
	{
		TArray<UWidget*> All;
		All.Add(Widget);
		UWidgetTree::GetChildWidgets(Widget, All);
		Tree->RemoveWidget(Widget);
		for (UWidget* Each : All)
		{
			Each->Modify();
			Each->Rename(*MakeUniqueObjectName(GetTransientPackage(), Each->GetClass(), Each->GetFName()).ToString(), GetTransientPackage(),
			             REN_DontCreateRedirectors);
		}
	}

	// ------------------------------------------------------------------ 값 넣기

	bool FindEnumValue(const UEnum* Enum, const FString& In, int64& Out)
	{
		int64 Value = Enum->GetValueByNameString(In);
		if (Value != INDEX_NONE)
		{
			Out = Value;
			return true;
		}
		const int32 Count = Enum->NumEnums() - (Enum->ContainsExistingMax() ? 1 : 0);
		for (int32 Index = 0; Index < Count; ++Index)
		{
			// `HAlign_Center`는 `Center`로도, 표시 이름으로도 받는다.
			const FString Short = Enum->GetNameStringByIndex(Index);
			int32 Underscore = INDEX_NONE;
			const FString After = Short.FindChar(TEXT('_'), Underscore) ? Short.Mid(Underscore + 1) : Short;
			if (Short.Equals(In, ESearchCase::IgnoreCase) || After.Equals(In, ESearchCase::IgnoreCase)
				|| Enum->GetDisplayNameTextByIndex(Index).ToString().Equals(In, ESearchCase::IgnoreCase))
			{
				Out = Enum->GetValueByIndex(Index);
				return true;
			}
		}
		return false;
	}

	TArray<float> Numbers(const FString& In)
	{
		TArray<FString> Parts;
		In.ParseIntoArray(Parts, TEXT(","), true);
		TArray<float> Out;
		for (const FString& Part : Parts)
		{
			float Value = 0.f;
			if (!LexTryParseString(Value, *Part.TrimStartAndEnd()))
			{
				return TArray<float>();
			}
			Out.Add(Value);
		}
		return Out;
	}

	bool HexColor(const FString& In, FLinearColor& Out)
	{
		if (!In.StartsWith(TEXT("#")) || (In.Len() != 7 && In.Len() != 9))
		{
			return false;
		}
		Out = FLinearColor::FromSRGBColor(FColor::FromHex(In.Mid(1)));
		return true;
	}

	bool AnchorPreset(const FString& In, FAnchors& Out)
	{
		static const TMap<FString, FAnchors> Presets = {
			{ TEXT("TopLeft"), FAnchors(0.f, 0.f) }, { TEXT("TopCenter"), FAnchors(0.5f, 0.f) }, { TEXT("TopRight"), FAnchors(1.f, 0.f) },
			{ TEXT("CenterLeft"), FAnchors(0.f, 0.5f) }, { TEXT("Center"), FAnchors(0.5f, 0.5f) }, { TEXT("CenterRight"), FAnchors(1.f, 0.5f) },
			{ TEXT("BottomLeft"), FAnchors(0.f, 1.f) }, { TEXT("BottomCenter"), FAnchors(0.5f, 1.f) }, { TEXT("BottomRight"), FAnchors(1.f, 1.f) },
			{ TEXT("TopFill"), FAnchors(0.f, 0.f, 1.f, 0.f) }, { TEXT("BottomFill"), FAnchors(0.f, 1.f, 1.f, 1.f) },
			{ TEXT("LeftFill"), FAnchors(0.f, 0.f, 0.f, 1.f) }, { TEXT("RightFill"), FAnchors(1.f, 0.f, 1.f, 1.f) }, { TEXT("Fill"), FAnchors(0.f, 0.f, 1.f, 1.f) },
		};
		if (const FAnchors* Found = Presets.Find(In))
		{
			Out = *Found;
			return true;
		}
		return false;
	}

	UObject* FindAsset(const FString& In, UClass* Class)
	{
		if (In.StartsWith(TEXT("/")))
		{
			FString ObjectPath = In.Contains(TEXT(".")) ? In : In + TEXT(".") + FPackageName::GetShortName(In);
			return LoadObject<UObject>(nullptr, *ObjectPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
		}
		TArray<FAssetData> Assets;
		Registry().GetAssetsByClass(Class->GetClassPathName(), Assets, true);
		for (const FAssetData& Asset : Assets)
		{
			if (Asset.AssetName.ToString().Equals(In, ESearchCase::IgnoreCase))
			{
				return Asset.GetAsset();
			}
		}
		return nullptr;
	}

	bool SetValue(FProperty* Property, void* Ptr, const FString& Value, FString& OutError)
	{
		const bool bNone = Value.IsEmpty() || Value.Equals(TEXT("None"), ESearchCase::IgnoreCase);
		if (const FTextProperty* TextProp = CastField<FTextProperty>(Property)) { TextProp->SetPropertyValue(Ptr, FText::FromString(Value)); return true; }
		if (const FStrProperty* StrProp = CastField<FStrProperty>(Property)) { StrProp->SetPropertyValue(Ptr, Value); return true; }
		if (const FNameProperty* NameProp = CastField<FNameProperty>(Property)) { NameProp->SetPropertyValue(Ptr, FName(*Value)); return true; }
		if (const FBoolProperty* BoolProp = CastField<FBoolProperty>(Property)) { BoolProp->SetPropertyValue(Ptr, Value.ToBool()); return true; }

		const UEnum* Enum = nullptr;
		FNumericProperty* Underlying = nullptr;
		if (FEnumProperty* EnumProp = CastField<FEnumProperty>(Property))
		{
			Enum = EnumProp->GetEnum();
			Underlying = EnumProp->GetUnderlyingProperty();
		}
		else if (FByteProperty* ByteProp = CastField<FByteProperty>(Property); ByteProp && ByteProp->Enum)
		{
			Enum = ByteProp->Enum;
			Underlying = ByteProp;
		}
		if (Enum && Underlying)
		{
			int64 EnumValue = 0;
			if (!FindEnumValue(Enum, Value, EnumValue))
			{
				OutError = FString::Printf(TEXT("'%s'는 %s 값이 아니다"), *Value, *Enum->GetName());
				return false;
			}
			Underlying->SetIntPropertyValue(Ptr, EnumValue);
			return true;
		}
		if (const FNumericProperty* NumberProp = CastField<FNumericProperty>(Property))
		{
			double Number = 0.0;
			if (!LexTryParseString(Number, *Value))
			{
				OutError = TEXT("숫자가 아니다");
				return false;
			}
			NumberProp->IsFloatingPoint() ? NumberProp->SetFloatingPointPropertyValue(Ptr, Number)
			                              : NumberProp->SetIntPropertyValue(Ptr, static_cast<int64>(FMath::RoundToDouble(Number)));
			return true;
		}
		if (const FStructProperty* StructProp = CastField<FStructProperty>(Property))
		{
			const UScriptStruct* Struct = StructProp->Struct;
			const TArray<float> N = Numbers(Value);
			FLinearColor Hex;
			const bool bHex = HexColor(Value, Hex);
			if (Struct == TBaseStructure<FSoftClassPath>::Get())
			{
				UClass* Class = bNone ? nullptr : ResolveClass(Value, nullptr);
				if (!bNone && !Class) { OutError = TEXT("클래스를 못 찾았다"); return false; }
				*static_cast<FSoftClassPath*>(Ptr) = FSoftClassPath(Class);
				return true;
			}
			if (Struct == TBaseStructure<FLinearColor>::Get())
			{
				if (bHex) { *static_cast<FLinearColor*>(Ptr) = Hex; return true; }
				if (N.Num() >= 3) { *static_cast<FLinearColor*>(Ptr) = FLinearColor(N[0], N[1], N[2], N.Num() > 3 ? N[3] : 1.f); return true; }
			}
			if (Struct == FSlateColor::StaticStruct())
			{
				if (bHex) { *static_cast<FSlateColor*>(Ptr) = FSlateColor(Hex); return true; }
				if (N.Num() >= 3) { *static_cast<FSlateColor*>(Ptr) = FSlateColor(FLinearColor(N[0], N[1], N[2], N.Num() > 3 ? N[3] : 1.f)); return true; }
			}
			if (Struct == TBaseStructure<FVector2D>::Get() && N.Num() == 2) { *static_cast<FVector2D*>(Ptr) = FVector2D(N[0], N[1]); return true; }
			if (Struct == FMargin::StaticStruct())
			{
				if (N.Num() == 1) { *static_cast<FMargin*>(Ptr) = FMargin(N[0]); return true; }
				if (N.Num() == 2) { *static_cast<FMargin*>(Ptr) = FMargin(N[0], N[1]); return true; }
				if (N.Num() == 4) { *static_cast<FMargin*>(Ptr) = FMargin(N[0], N[1], N[2], N[3]); return true; }
			}
			if (Struct == FAnchors::StaticStruct())
			{
				FAnchors Preset;
				if (AnchorPreset(Value, Preset)) { *static_cast<FAnchors*>(Ptr) = Preset; return true; }
				if (N.Num() == 2) { *static_cast<FAnchors*>(Ptr) = FAnchors(N[0], N[1]); return true; }
				if (N.Num() == 4) { *static_cast<FAnchors*>(Ptr) = FAnchors(N[0], N[1], N[2], N[3]); return true; }
			}
			if (Struct == FSlateChildSize::StaticStruct())
			{
				FSlateChildSize& Size = *static_cast<FSlateChildSize*>(Ptr);
				if (Value.Equals(TEXT("auto"), ESearchCase::IgnoreCase)) { Size.SizeRule = ESlateSizeRule::Automatic; return true; }
				if (Value.Equals(TEXT("fill"), ESearchCase::IgnoreCase)) { Size.SizeRule = ESlateSizeRule::Fill; Size.Value = 1.f; return true; }
				if (N.Num() == 1) { Size.SizeRule = ESlateSizeRule::Fill; Size.Value = N[0]; return true; }
			}
		}
		if (const FClassProperty* ClassProp = CastField<FClassProperty>(Property))
		{
			UClass* Class = bNone ? nullptr : ResolveClass(Value, ClassProp->MetaClass);
			if (!bNone && !Class) { OutError = FString::Printf(TEXT("'%s'는 %s 클래스가 아니다(위젯 블루프린트 이름도 된다)"), *Value, *ClassProp->MetaClass->GetName()); return false; }
			ClassProp->SetObjectPropertyValue(Ptr, Class);
			return true;
		}
		if (const FSoftClassProperty* SoftClassProp = CastField<FSoftClassProperty>(Property))
		{
			UClass* Class = bNone ? nullptr : ResolveClass(Value, SoftClassProp->MetaClass);
			if (!bNone && !Class) { OutError = TEXT("클래스를 못 찾았다"); return false; }
			SoftClassProp->SetObjectPropertyValue(Ptr, Class);
			return true;
		}
		if (const FObjectPropertyBase* ObjectProp = CastField<FObjectPropertyBase>(Property))
		{
			UObject* Asset = bNone ? nullptr : FindAsset(Value, ObjectProp->PropertyClass);
			if (!bNone && (!Asset || !Asset->IsA(ObjectProp->PropertyClass))) { OutError = FString::Printf(TEXT("%s 에셋 '%s'를 못 찾았다"), *ObjectProp->PropertyClass->GetName(), *Value); return false; }
			ObjectProp->SetObjectPropertyValue(Ptr, Asset);
			return true;
		}
		// 그 밖은 언리얼 텍스트 형식 `(X=1,Y=2)`.
		if (Property->ImportText_Direct(*Value, Ptr, nullptr, PPF_None, GLog) == nullptr)
		{
			OutError = FString::Printf(TEXT("%s로 읽을 수 없다(언리얼 형식 예: (X=1,Y=2))"), *Property->GetCPPType());
			return false;
		}
		return true;
	}

	/** `Font.Size` 같은 점 경로. 맨 윗단 값을 넣으면 `bOverride_이름`도 켠다. */
	bool SetByPath(UStruct* Struct, void* Container, const FString& Path, const FString& Value, FString& OutError)
	{
		TArray<FString> Parts;
		Path.ParseIntoArray(Parts, TEXT("."), true);
		UStruct* Owner = Struct;
		void* Target = Container;
		for (int32 Index = 0; Index < Parts.Num(); ++Index)
		{
			FProperty* Prop = FindFProperty<FProperty>(Owner, FName(*Parts[Index]));
			if (!Prop)
			{
				Prop = FindFProperty<FProperty>(Owner, FName(*(TEXT("b") + Parts[Index])));
			}
			if (!Prop)
			{
				TArray<FString> Names;
				for (TFieldIterator<FProperty> It(Owner); It; ++It)
				{
					if (Index > 0 || It->HasAnyPropertyFlags(CPF_Edit))
					{
						Names.Add(It->GetName());
					}
				}
				OutError = FString::Printf(TEXT("%s에 '%s'가 없다. 있는 것: %s"), *Owner->GetName(), *Parts[Index], *FString::Join(Names, TEXT(", ")));
				return false;
			}
			if (Index == Parts.Num() - 1)
			{
				if (!SetValue(Prop, Prop->ContainerPtrToValuePtr<void>(Target), Value, OutError))
				{
					return false;
				}
				if (Index == 0)
				{
					if (const FBoolProperty* Override = CastField<FBoolProperty>(FindFProperty<FProperty>(Owner, FName(*(TEXT("bOverride_") + Prop->GetName())))))
					{
						Override->SetPropertyValue_InContainer(Target, true);
					}
				}
				return true;
			}
			const FStructProperty* StructProp = CastField<FStructProperty>(Prop);
			if (!StructProp)
			{
				OutError = FString::Printf(TEXT("'%s'는 구조체가 아니라 안으로 들어갈 수 없다"), *Parts[Index]);
				return false;
			}
			Target = StructProp->ContainerPtrToValuePtr<void>(Target);
			Owner = StructProp->Struct;
		}
		return false;
	}

	// ------------------------------------------------------------------ 명령 본체

	UWidgetBlueprint* Create(const FString& NameOrPath, UClass* Parent, const FString& Folder)
	{
		FString PackageName = NameOrPath.StartsWith(TEXT("/")) ? NameOrPath : (Folder.IsEmpty() ? DefaultFolder() : Folder) / NameOrPath;
		PackageName.RemoveFromEnd(TEXT("/"));
		const FString AssetName = FPackageName::GetShortName(PackageName);
		if (UWidgetBlueprint* Existing = FindWidgetBlueprint(PackageName))
		{
			return Existing;
		}
		FText Reason;
		if (!FPackageName::IsValidLongPackageName(PackageName, false, &Reason))
		{
			Warn(FString::Printf(TEXT("경로가 잘못됐다: %s (%s)"), *PackageName, *Reason.ToString()));
			return nullptr;
		}
		UPackage* Package = CreatePackage(*PackageName);
		UWidgetBlueprint* Blueprint = Cast<UWidgetBlueprint>(FKismetEditorUtilities::CreateBlueprint(Parent, Package, FName(*AssetName), BPTYPE_Normal,
			UWidgetBlueprint::StaticClass(), UWidgetBlueprintGeneratedClass::StaticClass(), TEXT("WidgetBuilder")));
		if (!Blueprint)
		{
			Warn(FString::Printf(TEXT("만들지 못했다: %s"), *PackageName));
			return nullptr;
		}
		FAssetRegistryModule::AssetCreated(Blueprint);
		Package->MarkPackageDirty();
		Say(FString::Printf(TEXT("만듦: %s (부모 %s)"), *PackageName, *Parent->GetName()));
		return Blueprint;
	}

	/** 자동 배치가 쓰는 틀. 항목은 `Body`, 버튼은 `Buttons`, 화면 나눔(`Screen`)은 `Regions`. */
	struct FAutoFrame
	{
		UPanelWidget* Body = nullptr;
		UPanelWidget* Buttons = nullptr;
		TMap<FString, UPanelWidget*> Regions;
	};

	/** 틀에 쓰는 이름 없는 위젯(변수 아님, 이름은 겹치지 않게). */
	template <typename WidgetType>
	WidgetType* NewFramePart(UWidgetTree* Tree, const TCHAR* Name)
	{
		const FName WidgetName(Name);
		FName UseName = WidgetName;

		// **이름을 그대로 써야 한다.**
		//
		// 고유한 이름(`AutoLayout_0`)을 붙이면 다음에 `FindFrame`이 `AutoLayout`을 못 찾고, 그때마다 "틀이 없구나" 하고
		// **틀을 통째로 새로 만들어 같은 자리에 붙인다.** 화면에서 UI가 겹쳐 보이던 것이 전부 이것이었다.
		if (Tree->FindWidget(WidgetName))
		{
			// 트리에 살아 있는 같은 이름이 있다. 여기까지 왔다는 것은 틀을 새로 짜는 중이라는 뜻이지만,
			// 살아 있는 위젯을 건드리면 트리가 깨지므로 이번만 다른 이름을 쓴다.
			UseName = MakeUniqueObjectName(Tree, WidgetType::StaticClass(), WidgetName);
		}
		else if (UObject* Leftover = StaticFindObjectFast(UObject::StaticClass(), Tree, WidgetName))
		{
			// 트리에서 떨어져 나간 찌꺼기(지운 위젯). 같은 이름으로 만들면 엔진이 멈추므로 옮겨 둔다.
			Leftover->Rename(*MakeUniqueObjectName(GetTransientPackage(), Leftover->GetClass(), WidgetName).ToString(),
			                 GetTransientPackage(), REN_DontCreateRedirectors | REN_DoNotDirty);
		}

		WidgetType* Widget = Tree->ConstructWidget<WidgetType>(WidgetType::StaticClass(), UseName);
		Widget->SetFlags(RF_Transactional);
		Widget->bIsVariable = false;
		return Widget;
	}

	/** 세로 상자에 넣고 여백 · 채움을 준다. */
	void AddToBox(UPanelWidget* Box, UWidget* Child, bool bFill, const FMargin& Padding = FMargin(0.f, 4.f))
	{
		if (!Box || !Child)
		{
			return;
		}
		UPanelSlot* Slot = Box->AddChild(Child);
		// **크기를 스스로 정하는 위젯은 늘리지 않는다.** 아이콘은 24×24로 그리라고 해 놓고 칸을 꽉 채우면
		// 그 그림이 가로로 쭉 늘어난다 — 화면에 뜬금없는 색 막대가 생기던 이유다.
		const bool bFixedSize = Child->IsA<UImage>();
		if (UVerticalBoxSlot* BoxSlot = Cast<UVerticalBoxSlot>(Slot))
		{
			BoxSlot->SetPadding(Padding);
			if (bFixedSize)
			{
				BoxSlot->SetHorizontalAlignment(HAlign_Left);
			}
			if (bFill && !bFixedSize)
			{
				BoxSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			}
		}
		else if (UHorizontalBoxSlot* RowSlot = Cast<UHorizontalBoxSlot>(Slot))
		{
			RowSlot->SetPadding(FMargin(4.f, 0.f));
			RowSlot->SetVerticalAlignment(VAlign_Center);
			if (bFill && !bFixedSize)
			{
				RowSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			}
		}
	}

	/**
	 * **이 위젯의 루트는 무엇이어야 하나.**
	 *
	 * 캔버스는 자기 크기를 스스로 모른다(desired size 0). 그래서 **다른 위젯 안에 들어가는** 위젯(목록 줄 · HUD 조각)의
	 * 루트를 캔버스로 두면 높이가 0이 되어 **한 자리에 겹쳐 쌓인다** — 줄마다 글자가 포개져 보이던 것이 이것이다.
	 *
	 * 캔버스가 필요한 경우는 둘뿐이다: 화면 전체를 차지하는 창이거나, 안의 위젯을 앵커로 직접 앉히는 경우.
	 */
	UClass* PickRootClass(UClass* Parent)
	{
		if (UClass* Explicit = ResolveClass(Meta(Parent, TEXT("WBRoot")), UPanelWidget::StaticClass()))
		{
			return Explicit;
		}
		const FString Layout = Meta(Parent, TEXT("WBLayout"));
		if (Layout == TEXT("Screen") || Layout == TEXT("Panel"))
		{
			return UCanvasPanel::StaticClass();
		}
		// 안의 위젯을 앵커로 직접 앉히는 위젯(조준선 · 표식)은 캔버스라야 그 자리가 의미를 갖는다.
		for (const FObjectProperty* Prop : BindProperties(Parent))
		{
			if (!Meta(Prop, TEXT("WBAnchor")).IsEmpty() || !Meta(Prop, TEXT("WBPos")).IsEmpty())
			{
				return UCanvasPanel::StaticClass();
			}
		}
		// 나머지는 내용에 맞춰 커지는 상자. 부모가 어디에 놓든 제 높이를 갖는다.
		return Layout == TEXT("Row") ? UHorizontalBox::StaticClass() : UVerticalBox::StaticClass();
	}

	/** 창 틀을 짠다. `WBLayout`: `Panel`(제목 + 스크롤 + 버튼 줄) · `Screen`(위 · 왼 · 가운데 · 오른 · 아래) · 없으면 세로 쌓기. */
	/** 뒤 흐림 세기. 클래스가 `WBBlur`로 정하면 그 값, 없으면 테마 기본(0이면 흐리지 않는다). */
	float BlurStrength(const UClass* Parent)
	{
		const FString Hint = Meta(Parent, TEXT("WBBlur"));
		return Hint.IsEmpty() ? GTheme.Blur : FCString::Atof(*Hint);
	}

	FAutoFrame BuildFrame(UWidgetBlueprint* Blueprint, UPanelWidget* RootPanel, UClass* Parent)
	{
		UWidgetTree* Tree = Blueprint->WidgetTree;
		FAutoFrame Frame;
		const FString Layout = Meta(Parent, TEXT("WBLayout"));
		const FString SizeText = Meta(Parent, TEXT("WBSize"));
		const FString Title = Meta(Parent, TEXT("WBTitle"));

		if (Layout == TEXT("Screen"))
		{
			// 화면을 다 쓰는 편집기 · 창: 위 도구줄 / 가운데(왼 · 빈 화면 · 오른) / 아래 상태줄.
			// 화면 가장자리에 UI가 바짝 붙으면 TV · 노트북에서 잘린다. 안전 영역을 한 겹 깔고 그 안에 짠다.
			USafeZone* Safe = NewFramePart<USafeZone>(Tree, TEXT("AutoSafe"));
			Attach(RootPanel, Safe, INDEX_NONE);
			ApplyPlacement(Safe, TEXT("Fill"), FString(), FString(), FString());
			UVerticalBox* Screen = NewFramePart<UVerticalBox>(Tree, TEXT("AutoScreen"));
			Safe->AddChild(Screen);

			UHorizontalBox* Top = NewFramePart<UHorizontalBox>(Tree, TEXT("AutoTop"));
			AddToBox(Screen, Top, false, FMargin(8.f));
			UHorizontalBox* Middle = NewFramePart<UHorizontalBox>(Tree, TEXT("AutoMiddle"));
			AddToBox(Screen, Middle, true, FMargin(8.f, 0.f));
			UHorizontalBox* Bottom = NewFramePart<UHorizontalBox>(Tree, TEXT("AutoBottom"));
			AddToBox(Screen, Bottom, false, FMargin(8.f));

			auto Side = [&](const FString& Name, float Width) -> UPanelWidget*
			{
				USizeBox* Box = NewFramePart<USizeBox>(Tree, *Name);
				Box->SetWidthOverride(Width);
				UBorder* Back = NewFramePart<UBorder>(Tree, *(Name + TEXT("Back")));
				StyleBorder(Back, TEXT("Card"));
				Back->SetPadding(FMargin(14.f, 12.f));
				Box->AddChild(Back);
				UVerticalBox* Column = NewFramePart<UVerticalBox>(Tree, *(Name + TEXT("Column")));
				Back->AddChild(Column);
				AddToBox(Middle, Box, false);
				return Column;
			};
			Frame.Regions.Add(TEXT("Top"), Top);
			Frame.Regions.Add(TEXT("Left"), Side(TEXT("AutoLeft"), 380.f));
			UVerticalBox* Center = NewFramePart<UVerticalBox>(Tree, TEXT("AutoCenter"));
			AddToBox(Middle, Center, true);
			Frame.Regions.Add(TEXT("Center"), Center);
			Frame.Regions.Add(TEXT("Right"), Side(TEXT("AutoRight"), 440.f));
			Frame.Regions.Add(TEXT("Bottom"), Bottom);
			Frame.Body = Center;
			Frame.Buttons = Bottom;
			return Frame;
		}

		if (Layout == TEXT("Panel"))
		{
			// 창: 크기 상자 → 배경 테두리 → [제목 · 스크롤 내용 · 버튼 줄].
			USizeBox* Size = NewFramePart<USizeBox>(Tree, TEXT("AutoSize"));
			const TArray<float> Numbers2 = Numbers(SizeText);
			if (Numbers2.Num() == 2)
			{
				Size->SetWidthOverride(Numbers2[0]);
				Size->SetHeightOverride(Numbers2[1]);
			}
			else
			{
				Size->SetWidthOverride(760.f);
			}
			Attach(RootPanel, Size, INDEX_NONE);
			ApplyPlacement(Size, Meta(Parent, TEXT("WBAnchor")), Meta(Parent, TEXT("WBPos")), FString(), Meta(Parent, TEXT("WBAlign")));

			// 창 뒤는 흐리게. 반투명 검은 판만 깔면 뒤의 전장이 그대로 비쳐 글자가 안 읽힌다.
			UBackgroundBlur* Blur = NewFramePart<UBackgroundBlur>(Tree, TEXT("AutoBlur"));
			Blur->SetBlurStrength(BlurStrength(Parent));
			Blur->SetApplyAlphaToBlur(true);
			Blur->SetLowQualityFallbackBrush(RoundedBrush(GTheme.Background, GTheme.Radius * 1.5f));
			Size->AddChild(Blur);

			UBorder* Back = NewFramePart<UBorder>(Tree, TEXT("AutoBack"));
			StyleBorder(Back, TEXT("Panel"));
			Blur->AddChild(Back);
			UVerticalBox* Column = NewFramePart<UVerticalBox>(Tree, TEXT("AutoColumn"));
			Back->AddChild(Column);
			if (!Title.IsEmpty())
			{
				UTextBlock* TitleText = NewFramePart<UTextBlock>(Tree, TEXT("AutoTitle"));
				TitleText->SetText(FText::FromString(Title));
				StyleText(TitleText, TEXT("Title"));
				AddToBox(Column, TitleText, false, FMargin(0.f, 0.f, 0.f, 10.f));
				// 제목과 본문 사이 가는 선 하나로 '창'처럼 보인다.
				UImage* Rule = NewFramePart<UImage>(Tree, TEXT("AutoTitleLine"));
				ApplyStyle(Rule, TEXT("Separator"));
				AddToBox(Column, Rule, false, FMargin(0.f, 0.f, 0.f, 14.f));
			}
			UScrollBox* Scroll = NewFramePart<UScrollBox>(Tree, TEXT("AutoScroll"));
			AddToBox(Column, Scroll, true);
			UVerticalBox* Body = NewFramePart<UVerticalBox>(Tree, TEXT("AutoBody"));
			Scroll->AddChild(Body);
			UImage* FootRule = NewFramePart<UImage>(Tree, TEXT("AutoFootLine"));
			ApplyStyle(FootRule, TEXT("Separator"));
			AddToBox(Column, FootRule, false, FMargin(0.f, 14.f, 0.f, 0.f));
			UHorizontalBox* Buttons = NewFramePart<UHorizontalBox>(Tree, TEXT("AutoButtons"));
			AddToBox(Column, Buttons, false, FMargin(0.f, 14.f, 0.f, 0.f));
			Frame.Body = Body;
			Frame.Buttons = Buttons;
			return Frame;
		}

		const bool bBack = Meta(Parent, TEXT("WBBack")) == TEXT("1");
		UPanelWidget* Holder = RootPanel;
		if (bBack)
		{
			// HUD 조각이 밝은 배경 위에서도 읽히게 흐린 카드를 깐다.
			UBorder* Back = NewFramePart<UBorder>(Tree, TEXT("AutoBack"));
			StyleBorder(Back, TEXT("Card"));
			UWidget* Outer = Back;
			if (const float Strength = BlurStrength(Parent); Strength > 0.f)
			{
				UBackgroundBlur* Blur = NewFramePart<UBackgroundBlur>(Tree, TEXT("AutoBlur"));
				Blur->SetBlurStrength(Strength);
				Blur->SetApplyAlphaToBlur(true);
				Blur->SetLowQualityFallbackBrush(RoundedBrush(FLinearColor(0.f, 0.f, 0.f, 0.5f), GTheme.Radius));
				Blur->AddChild(Back);
				Outer = Blur;
			}
			// 최소 너비만 준다(`WBSize`의 0은 자동). 고정하면 한글이 잘리고, 아예 없으면 조각마다 폭이 들쭉날쭉하다.
			const TArray<float> Wanted = Numbers(Meta(Parent, TEXT("WBSize")));
			if (Wanted.Num() == 2 && (Wanted[0] > 0.f || Wanted[1] > 0.f))
			{
				USizeBox* MinBox = NewFramePart<USizeBox>(Tree, TEXT("AutoMinSize"));
				if (Wanted[0] > 0.f)
				{
					MinBox->SetMinDesiredWidth(Wanted[0]);
				}
				if (Wanted[1] > 0.f)
				{
					MinBox->SetMinDesiredHeight(Wanted[1]);
				}
				MinBox->AddChild(Outer);
				Outer = MinBox;
			}
			Attach(RootPanel, Outer, INDEX_NONE);
			ApplyPlacement(Outer, Meta(Parent, TEXT("WBAnchor")), Meta(Parent, TEXT("WBPos")), FString(), Meta(Parent, TEXT("WBAlign")));
			Holder = Back;
		}

		if (Layout == TEXT("Row"))
		{
			// 목록 줄처럼 가로로 늘어놓는 것.
			UHorizontalBox* Row = NewFramePart<UHorizontalBox>(Tree, TEXT("AutoLayout"));
			Holder->AddChild(Row);
			if (!bBack)
			{
				ApplyPlacement(Row, Meta(Parent, TEXT("WBAnchor")), Meta(Parent, TEXT("WBPos")), SizeText, Meta(Parent, TEXT("WBAlign")));
			}
			Frame.Body = Row;
			Frame.Buttons = Row;
			return Frame;
		}

		// 기본: HUD 조각처럼 작은 세로 쌓기.
		UVerticalBox* Box = NewFramePart<UVerticalBox>(Tree, TEXT("AutoLayout"));
		Holder->AddChild(Box);
		if (!bBack)
		{
			ApplyPlacement(Box, Meta(Parent, TEXT("WBAnchor")), Meta(Parent, TEXT("WBPos")), Meta(Parent, TEXT("WBSize")), Meta(Parent, TEXT("WBAlign")));
		}
		Frame.Body = Box;
		Frame.Buttons = Box;
		return Frame;
	}

	/** 항목 하나를 틀에 넣는다: 버튼은 버튼 줄, 목록은 스크롤 + 채움, 라벨이 있으면 `[이름][값]` 한 줄. */
	void PlaceField(UWidgetBlueprint* Blueprint, FAutoFrame& Frame, FObjectProperty* Prop, UWidget* Widget)
	{
		UWidgetTree* Tree = Blueprint->WidgetTree;
		const FString SlotName = Meta(Prop, TEXT("WBSlot"));
		UPanelWidget* Into = Frame.Body;
		if (!SlotName.IsEmpty())
		{
			if (UPanelWidget** Region = Frame.Regions.Find(SlotName))
			{
				Into = *Region;
			}
		}
		else if (Widget->IsA<UButton>() && Frame.Buttons && Meta(Prop, TEXT("WBRow")) != TEXT("Body"))
		{
			Into = Frame.Buttons;
		}
		if (!Into)
		{
			return;
		}
		// 같은 `WBRow` 이름끼리 한 가로 줄에 모은다(티켓 줄 · 탄약 줄 …).
		const FString RowName = Meta(Prop, TEXT("WBRow"));
		if (!RowName.IsEmpty() && RowName != TEXT("Body"))
		{
			const FString RowWidgetName = TEXT("AutoRow_") + RowName;
			UPanelWidget* Row = Cast<UPanelWidget>(Tree->FindWidget(FName(*RowWidgetName)));
			if (!Row)
			{
				UHorizontalBox* NewRow = NewFramePart<UHorizontalBox>(Tree, *RowWidgetName);
				AddToBox(Into, NewRow, false);
				Row = NewRow;
			}
			Into = Row;
		}

		// 목록 · 줄이 들어갈 자리는 스크롤 안에 넣고 남는 공간을 채운다.
		const FString Name = Prop->GetName();
		const bool bList = Widget->IsA<UPanelWidget>()
			&& (Name.Contains(TEXT("Container")) || Name.Contains(TEXT("List")) || Name.Contains(TEXT("Rows")) || Meta(Prop, TEXT("WBScroll")) == TEXT("1"));
		if (bList && !Widget->IsA<UScrollBox>())
		{
			UScrollBox* Scroll = NewFramePart<UScrollBox>(Tree, TEXT("AutoListScroll"));
			AddToBox(Into, Scroll, true);
			Scroll->AddChild(Widget);
			return;
		}

		const FString Label = Meta(Prop, TEXT("WBLabel"));
		if (!Label.IsEmpty())
		{
			UHorizontalBox* Row = NewFramePart<UHorizontalBox>(Tree, TEXT("AutoRow"));
			AddToBox(Into, Row, false);
			USizeBox* LabelBox = NewFramePart<USizeBox>(Tree, TEXT("AutoLabelBox"));
			LabelBox->SetWidthOverride(220.f);
			UTextBlock* LabelText = NewFramePart<UTextBlock>(Tree, TEXT("AutoLabel"));
			LabelText->SetText(FText::FromString(Label));
			LabelText->SetFont(UiFontInfo(18, false));
			LabelBox->AddChild(LabelText);
			AddToBox(Row, LabelBox, false);
			AddToBox(Row, Widget, true);
			return;
		}
		AddToBox(Into, Widget, Widget->IsA<UPanelWidget>() || Widget->IsA<UScrollBox>());
	}

	/**
	 * **버튼 안에 여러 위젯을 담을 자리를 만든다.**
	 *
	 * 버튼은 아이를 하나만 담는다. 그래서 줄 전체를 버튼으로 쓰려면 안에 가로 상자를 하나 깔아야 한다.
	 * 이때 `Decorate`가 붙여 둔 이름표(`…_Label`)는 뺀다 — 안에 진짜 내용이 들어오는데 이름표까지 있으면
	 * 줄마다 정체불명의 단어가 하나씩 더 붙는다.
	 */
	UPanelWidget* MakeButtonContent(UWidgetTree* Tree, UButton* Button)
	{
		if (!Button)
		{
			return nullptr;
		}
		const FName BoxName(*(Button->GetName() + TEXT("_Box")));
		if (UPanelWidget* Existing = Cast<UPanelWidget>(Tree->FindWidget(BoxName)))
		{
			return Existing;
		}
		// 자동 이름표를 치운다.
		while (Button->GetChildrenCount() > 0)
		{
			UWidget* Child = Button->GetChildAt(0);
			if (Child && Child->GetName().Contains(TEXT("_Label")))
			{
				Discard(Tree, Child);
				continue;
			}
			// 이름표가 아닌 것이 이미 들어 있으면 그것이 내용이다.
			if (UPanelWidget* Panel = Cast<UPanelWidget>(Child))
			{
				return Panel;
			}
			break;
		}
		UHorizontalBox* Box = NewFramePart<UHorizontalBox>(Tree, *BoxName.ToString());
		Button->AddChild(Box);
		return Box;
	}

	/** 그 안에 있는 첫 글자 위젯(버튼 안의 이름표를 찾을 때). */
	UTextBlock* FindLabelIn(UWidget* Widget)
	{
		if (UTextBlock* Text = Cast<UTextBlock>(Widget))
		{
			return Text;
		}
		if (UPanelWidget* Panel = Cast<UPanelWidget>(Widget))
		{
			const int32 Count = Panel->GetChildrenCount();
			for (int32 Index = 0; Index < Count; ++Index)
			{
				if (UTextBlock* Found = FindLabelIn(Panel->GetChildAt(Index)))
				{
					return Found;
				}
			}
		}
		return nullptr;
	}

	/**
	 * **버튼에 글자를 넣는다.**
	 *
	 * 버튼은 글자를 스스로 갖지 않고 안에 `UTextBlock`을 하나 담는다. 그래서 명세의 `text=`를 버튼에
	 * 안 이어 주면 버튼 글자는 영영 바인드 이름에서 뽑은 영어(`SaveButton` → `Save`)로 남는다 —
	 * 화면은 전부 한국어인데 **누르는 것만 영어**이던 이유가 이것이었다.
	 */
	/**
	 * **번역할 수 있는 글자** — 이름표(네임스페이스 `UI.<위젯 블루프린트>` · 키 = 위젯 이름)를 붙인다. `FText::FromString`은 "문자열로
	 * 만든 글자"라 번역 모으기(GatherText)가 건너뛰어, 배치 파일에 적은 글자가 어떤 언어에서도 한국어로 남았다.
	 * **키는 글자 자체** — 위젯 이름(`L_Header_13`)으로 두었더니 배치를 다시 짜거나 한 줄을 더할 때마다 자동 이름의 번호가 밀려 키가 바뀌고, 구워 둔
	 * 번역이 안 맞아 한국어로 나왔다(대기열 364 — 영어판 출격 화면의 `판 길이`). 같은 창 안의 같은 글자는 한 번역을 나눠 쓴다.
	 */
	FText LocalizableText(const UWidget* Widget, const FString& Literal)
	{
		const UWidgetBlueprint* Owner = Widget ? Widget->GetTypedOuter<UWidgetBlueprint>() : nullptr;
		const FString Namespace = FString::Printf(TEXT("UI.%s"), Owner ? *Owner->GetName() : TEXT("Widget"));
		return FText::ChangeKey(FTextKey(Namespace), FTextKey(Literal), FText::FromString(Literal));
	}

	void SetButtonLabel(UButton* Button, const FString& Label)
	{
		if (!Button)
		{
			return;
		}
		UTextBlock* Text = FindLabelIn(Button);
		if (!Text)
		{
			UWidgetTree* Tree = Button->GetTypedOuter<UWidgetTree>();
			if (!Tree)
			{
				return;
			}
			Text = NewFramePart<UTextBlock>(Tree, *(Button->GetName() + TEXT("_Label")));
			Text->SetFont(UiFontInfo(16, true));
			Text->SetColorAndOpacity(FSlateColor(GTheme.Text));
			Button->AddChild(Text);
		}
		Text->SetText(LocalizableText(Text, Label));
	}

	/** 힌트대로 위젯을 붙인다: `WBParent` 안 · `WBAnchor` 자리 · 틀(버튼 줄 · 스크롤 · 라벨 줄). */
	bool PlaceBound(UWidgetBlueprint* Blueprint, FAutoFrame& Frame, UPanelWidget* RootPanel, FObjectProperty* Prop, UWidget* Widget,
	                const TArray<TPair<FObjectProperty*, UWidget*>>& Pending)
	{
		UWidgetTree* Tree = Blueprint->WidgetTree;
		if (!Widget || Widget->GetParent())
		{
			return false;
		}
		const FString ParentName = Meta(Prop, TEXT("WBParent"));
		const FString Anchor = Meta(Prop, TEXT("WBAnchor"));
		if (!ParentName.IsEmpty())
		{
			UPanelWidget* Named = Cast<UPanelWidget>(Tree->FindWidget(FName(*ParentName)));
			if (!Named)
			{
				// 부모도 이번에 만든 것일 수 있다(아직 트리 밖).
				for (const TPair<FObjectProperty*, UWidget*>& Other : Pending)
				{
					if (Other.Value && Other.Value->GetFName() == FName(*ParentName))
					{
						Named = Cast<UPanelWidget>(Other.Value);
						break;
					}
				}
			}
			// **버튼을 부모로 지정할 수 있어야 한다.** 목록 줄은 "줄 전체가 버튼"이라야 누르기 쉽다.
			// 버튼은 아이를 하나만 담으므로 안에 가로 상자를 하나 깔고, 자동으로 붙인 이름표는 뺀다.
			if (UButton* ParentButton = Cast<UButton>(Named))
			{
				Named = MakeButtonContent(Tree, ParentButton);
			}
			if (Named && Attach(Named, Widget, INDEX_NONE))
			{
				ApplyPlacement(Widget, Anchor, Meta(Prop, TEXT("WBPos")), Meta(Prop, TEXT("WBSize")), Meta(Prop, TEXT("WBAlign")));
				return true;
			}
		}
		else if (!Anchor.IsEmpty())
		{
			if (Attach(RootPanel, Widget, INDEX_NONE))
			{
				ApplyPlacement(Widget, Anchor, Meta(Prop, TEXT("WBPos")), Meta(Prop, TEXT("WBSize")), Meta(Prop, TEXT("WBAlign")));
				return true;
			}
		}
		else
		{
			PlaceField(Blueprint, Frame, Prop, Widget);
			if (Widget->GetParent())
			{
				// 크기 힌트가 있으면 상자로 감싸 강제한다.
				const TArray<float> Size = Numbers(Meta(Prop, TEXT("WBSize")));
				if (Size.Num() == 2 && !Widget->Slot->IsA<UCanvasPanelSlot>())
				{
					if (USizeBox* Box = NewFramePart<USizeBox>(Tree, TEXT("AutoFieldBox")))
					{
						int32 Index = INDEX_NONE;
						if (UPanelWidget* Holder = UWidgetTree::FindWidgetParent(Widget, Index))
						{
							Widget->RemoveFromParent();
							Box->SetWidthOverride(Size[0]);
							Box->SetHeightOverride(Size[1]);
							Box->AddChild(Widget);
							Holder->InsertChildAt(FMath::Max(0, Index), Box);
						}
					}
				}
				return true;
			}
		}
		return false;
	}

	/** 루트를 갈아 끼우면서 잠시 떼어 둔 위젯. 아래에서 이름 붙은 것만 골라 다시 담는다. */
	TArray<UWidget*> OrphanedByRootSwap;

	/** 앞서 짜 둔 틀을 이름으로 다시 찾는다(다시 돌려도 같은 자리에 넣게). */
	FAutoFrame FindFrame(UWidgetTree* Tree)
	{
		FAutoFrame Frame;
		auto Find = [Tree](const TCHAR* Name) { return Cast<UPanelWidget>(Tree->FindWidget(FName(Name))); };
		if (UPanelWidget* Body = Find(TEXT("AutoBody")))
		{
			Frame.Body = Body;
			Frame.Buttons = Find(TEXT("AutoButtons"));
		}
		else if (UPanelWidget* Center = Find(TEXT("AutoCenter")))
		{
			Frame.Body = Center;
			Frame.Buttons = Find(TEXT("AutoBottom"));
			Frame.Regions.Add(TEXT("Top"), Find(TEXT("AutoTop")));
			Frame.Regions.Add(TEXT("Left"), Find(TEXT("AutoLeftColumn")));
			Frame.Regions.Add(TEXT("Center"), Center);
			Frame.Regions.Add(TEXT("Right"), Find(TEXT("AutoRightColumn")));
			Frame.Regions.Add(TEXT("Bottom"), Find(TEXT("AutoBottom")));
		}
		else if (UPanelWidget* Stack = Find(TEXT("AutoLayout")))
		{
			Frame.Body = Stack;
			Frame.Buttons = Stack;
		}
		return Frame;
	}

	/**
	 * **겹쳐 쌓인 틀을 치운다.**
	 *
	 * 예전 빌더는 틀 조각 이름을 `MakeUniqueObjectName`으로 지어서, 돌 때마다 `AutoLayout_0` · `_1` · `_2`가 생기고
	 * 전부 같은 자리에 붙었다. 이름이 `_숫자`로 끝나는 틀 조각을 루트에서 찾아 버린다 — 첫 번째(번호 없는 것 또는
	 * 가장 낮은 번호)만 남긴다. 안에 이름 붙은 위젯이 들어 있으면 버리지 않는다(그 위젯을 같이 잃는다).
	 * @return 버린 개수
	 */
	int32 RemoveDuplicateFrames(UWidgetTree* Tree, UPanelWidget* RootPanel)
	{
		if (!Tree || !RootPanel)
		{
			return 0;
		}
		// 루트 바로 아래의 틀 조각만 본다. 틀은 늘 루트에 붙는다.
		TArray<UWidget*> Children;
		for (int32 Index = 0; Index < RootPanel->GetChildrenCount(); ++Index)
		{
			Children.Add(RootPanel->GetChildAt(Index));
		}

		TSet<FString> SeenBase;
		int32 Removed = 0;
		for (UWidget* Child : Children)
		{
			if (!Child || !Child->GetName().StartsWith(TEXT("Auto")))
			{
				continue;
			}
			// `AutoLayout_2` → `AutoLayout`. 번호가 없으면 이름 그대로.
			FString Base = Child->GetName();
			int32 Underscore = INDEX_NONE;
			if (Base.FindLastChar(TEXT('_'), Underscore) && Underscore > 0)
			{
				const FString Tail = Base.RightChop(Underscore + 1);
				if (Tail.Len() > 0 && Tail.IsNumeric())
				{
					Base.LeftInline(Underscore);
				}
			}
			if (!SeenBase.Contains(Base))
			{
				SeenBase.Add(Base);
				continue;
			}
			// 두 번째부터는 겹친 것이다. 다만 안에 이름 붙은 위젯이 있으면 두고 본다.
			bool bHasNamed = false;
			TArray<UWidget*> Inside;
			Tree->GetChildWidgets(Child, Inside);
			for (const UWidget* Each : Inside)
			{
				if (Each && Each->bIsVariable)
				{
					bHasNamed = true;
					break;
				}
			}
			if (bHasNamed)
			{
				continue;
			}
			Discard(Tree, Child);
			++Removed;
		}
		return Removed;
	}

	/**
	 * 빠진 위젯을 채운다.
	 *
	 * @param bSpecLaidOut  배치를 명세(`Config/UI/*.layout`)대로 짠 뒤인가. 참이면 **자동 틀을 안 만든다** —
	 *                      명세가 트리를 새로 짜서 자동 틀이 없는 상태인데, 그걸 보고 틀을 또 만들면
	 *                      명세가 놓은 판 위에 `AutoSize` · `AutoLayout`이 겹쳐 앉는다.
	 */
	int32 Scaffold(UWidgetBlueprint* Blueprint, bool bQuiet = false, bool bSpecLaidOut = false)
	{
		UClass* Parent = Blueprint->ParentClass;
		UWidgetTree* Tree = Blueprint->WidgetTree;
		const FScopedTransaction Transaction(LOCTEXT("Scaffold", "Widget Builder: Scaffold"));
		Blueprint->Modify();
		Tree->Modify();

		// 루트 종류는 배치가 정한다(`PickRootClass`). 캔버스는 자기 크기를 모르므로 아무 데나 쓰면 안 된다.
		if (!Tree->RootWidget)
		{
			UWidget* Root = Tree->ConstructWidget<UWidget>(PickRootClass(Parent), TEXT("Root"));
			Root->SetFlags(RF_Transactional);
			Root->bIsVariable = false;
			Tree->RootWidget = Root;
		}
		UPanelWidget* RootPanel = Cast<UPanelWidget>(Tree->RootWidget);
		if (!RootPanel)
		{
			Warn(TEXT("루트가 패널이 아니라 자동 배치를 붙일 수 없다."));
			return 0;
		}
		// **겹쳐 쌓인 틀을 먼저 치운다.** 예전 빌더는 돌 때마다 틀을 새로 만들어 붙였다(`AutoLayout_0` · `_1` · `_2`).
		// 이름이 번호로 끝나는 틀 조각이 루트에 여러 개 있으면, 첫 번째만 남기고 버린다.
		const int32 Removed = RemoveDuplicateFrames(Tree, RootPanel);

		FAutoFrame Frame = FindFrame(Tree);
		if (!Frame.Body && !bSpecLaidOut)
		{
			Frame = BuildFrame(Blueprint, RootPanel, Parent);
		}
		else if (Frame.Body && bSpecLaidOut && Frame.Body->GetChildrenCount() == 0)
		{
			// **명세로 짠 창에 빈 자동 틀이 얹혀 있으면 걷어 낸다.** `WB.AutoUpdateAll`이 명세 여부를 안 넘겨서 명세 창(관리자 · 모드)
			// 위에 흐린 판 · 제목 · 빈 스크롤이 한 겹 더 떠 창이 두 겹으로 보였다. 틀의 맨 위 조각(루트의 자식)을 통째로 버린다.
			UWidget* Top = Frame.Body;
			while (Top && Top->GetParent() && Top->GetParent() != RootPanel)
			{
				Top = Top->GetParent();
			}
			if (Top && Top->GetParent() == RootPanel && Top->GetName().StartsWith(TEXT("Auto")))
			{
				Say(FString::Printf(TEXT("%s: 명세 창에 얹힌 빈 자동 틀(%s)을 걷어 낸다"), *Blueprint->GetName(), *Top->GetName()));
				Discard(Tree, Top);
			}
			Frame = FAutoFrame();
		}

		const TArray<FObjectProperty*> Binds = BindProperties(Parent);
		int32 Added = 0;
		TArray<FString> Skipped;

		// 1. 만들기(붙이기는 다음 단계 — `WBParent`가 가리키는 위젯이 아직 없을 수 있다).
		//    **만든 위젯을 손에 들고 간다.** 아직 트리에 안 붙은 위젯은 `FindWidget`으로 찾을 수 없다(루트에서 훑기 때문).
		TArray<TPair<FObjectProperty*, UWidget*>> Created;
		for (FObjectProperty* Prop : Binds)
		{
			if (UWidget* Existing = Tree->FindWidget(Prop->GetFName()))
			{
				Existing->bIsVariable = true;
				continue;
			}
			if (bSpecLaidOut)
			{
				// **명세에 안 적힌 것은 안 쓰겠다는 뜻이다.** 자동으로 끼우면 명세가 정한 자리가 흐트러진다.
				continue;
			}
			UClass* Concrete = PickConcreteClass(Prop->PropertyClass, Prop->GetName(), Meta(Prop, TEXT("WBClass")));
			if (!Concrete)
			{
				Skipped.Add(FString::Printf(TEXT("%s(%s 부모의 위젯 블루프린트가 먼저 있어야 한다)"), *Prop->GetName(), *Prop->PropertyClass->GetName()));
				continue;
			}
			if (UWidget* Made = ConstructNamed(Blueprint, Concrete, Prop->GetName()))
			{
				// `WBStyle` · `WBFont` · `WBFillType` · `WBRounded` — C++이 정한 역할이 이름 추측보다 우선한다.
				ApplyStyleHints(Made, Prop);
				Created.Emplace(Prop, Made);
			}
		}

		// 2. 붙이기.
		for (const TPair<FObjectProperty*, UWidget*>& Pair : Created)
		{
			if (PlaceBound(Blueprint, Frame, RootPanel, Pair.Key, Pair.Value, Created))
			{
				++Added;
			}
			else if (Pair.Value && !Pair.Value->GetParent())
			{
				Discard(Tree, Pair.Value);
			}
		}

		// 3. `WBFill`: 다른 부모로 만든 위젯 블루프린트를 묶음 안에 넣는다(HUD 조각처럼).
		int32 Filled = FillPanel(Blueprint, RootPanel, Meta(Parent, TEXT("WBFill")));
		for (FObjectProperty* Prop : Binds)
		{
			const FString Fill = Meta(Prop, TEXT("WBFill"));
			if (!Fill.IsEmpty())
			{
				Filled += FillPanel(Blueprint, Cast<UPanelWidget>(Tree->FindWidget(Prop->GetFName())), Fill);
			}
		}

		const int32 FontFixed = ApplyUiFont(Blueprint);
		if (Added > 0 || Filled > 0 || FontFixed > 0)
		{
			Touch(Blueprint, true);
		}
		if (Removed > 0)
		{
			Say(FString::Printf(TEXT("%s: 겹쳐 쌓여 있던 틀 %d개를 치웠다."), *Blueprint->GetName(), Removed));
			Touch(Blueprint, true);
		}
		if (!bQuiet || Skipped.Num() > 0)
		{
			Say(FString::Printf(TEXT("%s: 위젯 %d개 추가%s%s"), *Blueprint->GetName(), Added,
			                    Filled > 0 ? *FString::Printf(TEXT(" · 조각 %d개"), Filled) : TEXT(""),
			                    Skipped.Num() > 0 ? *(TEXT(" · 건너뜀: ") + FString::Join(Skipped, TEXT(", "))) : TEXT("")));
		}
		return Added + Filled;
	}

	void PrintTree(const UWidget* Widget, int32 Depth, const TSet<FName>& BindNames)
	{
		if (!Widget)
		{
			return;
		}
		Say(FString::Printf(TEXT("%s%s (%s)%s%s"), *FString::ChrN(Depth * 2, TEXT(' ')), *Widget->GetName(), *Widget->GetClass()->GetName(),
		                    BindNames.Contains(Widget->GetFName()) ? TEXT("  ★연결") : TEXT(""), Widget->bIsVariable ? TEXT("") : TEXT("  (변수 아님)")));
		if (const UPanelWidget* Panel = Cast<UPanelWidget>(Widget))
		{
			for (int32 Index = 0; Index < Panel->GetChildrenCount(); ++Index)
			{
				PrintTree(Panel->GetChildAt(Index), Depth + 1, BindNames);
			}
		}
	}

	void Info(UWidgetBlueprint* Blueprint)
	{
		UClass* Parent = Blueprint->ParentClass;
		Say(FString::Printf(TEXT("==== %s  (부모 %s)  %s"), *Blueprint->GetName(), *GetNameSafe(Parent), *Blueprint->GetPathName()));

		TSet<FName> BindNames;
		const TArray<FObjectProperty*> Binds = BindProperties(Parent);
		for (const FObjectProperty* Prop : Binds)
		{
			BindNames.Add(Prop->GetFName());
		}
		Say(TEXT("-- 트리"));
		PrintTree(Blueprint->WidgetTree->RootWidget, 1, BindNames);

		Say(TEXT("-- 부모가 받는 위젯 이름"));
		for (const FObjectProperty* Prop : Binds)
		{
			const UWidget* Widget = Blueprint->WidgetTree->FindWidget(Prop->GetFName());
			const bool bTypeOk = Widget && Widget->IsA(Prop->PropertyClass);
			Say(FString::Printf(TEXT("  %s %-26s %-18s%s"), Widget ? (bTypeOk ? TEXT("✔") : TEXT("✖종류")) : TEXT("·"), *Prop->GetName(),
			                    *Prop->PropertyClass->GetName(), Prop->HasMetaData(TEXT("BindWidget")) ? TEXT("  필수") : TEXT("")));
		}

		const UObject* Defaults = Blueprint->GeneratedClass ? Blueprint->GeneratedClass->GetDefaultObject() : nullptr;
		Say(TEXT("-- 줄 · 조각 클래스 (WB.Default 이름 값)"));
		for (TFieldIterator<FClassProperty> It(Parent); It; ++It)
		{
			if (!It->HasAnyPropertyFlags(CPF_Edit))
			{
				continue;
			}
			const UObject* Value = Defaults ? It->GetObjectPropertyValue_InContainer(Defaults) : nullptr;
			Say(FString::Printf(TEXT("  %-26s = %-24s (부모 %s)"), *It->GetName(), *GetNameSafe(Value), *It->MetaClass->GetName()));
		}

		Say(TEXT("-- BP 이벤트 (구현하면 C++이 부른다)"));
		for (TFieldIterator<UFunction> It(Parent); It; ++It)
		{
			if (It->HasAnyFunctionFlags(FUNC_BlueprintEvent) && !It->HasAnyFunctionFlags(FUNC_Native) && It->GetOuterUClass()->IsChildOf(UUserWidget::StaticClass())
				&& It->GetOuterUClass() != UUserWidget::StaticClass())
			{
				Say(FString::Printf(TEXT("  %s"), *It->GetName()));
			}
		}
		Say(TEXT("-- 부를 수 있는 함수 (WB.Bind 위젯 이벤트 함수)"));
		for (TFieldIterator<UFunction> It(Parent); It; ++It)
		{
			if (It->HasAnyFunctionFlags(FUNC_BlueprintCallable) && !It->HasAnyFunctionFlags(FUNC_BlueprintPure) && It->GetOuterUClass()->IsChildOf(UUserWidget::StaticClass())
				&& It->GetOuterUClass() != UUserWidget::StaticClass())
			{
				Say(FString::Printf(TEXT("  %s"), *It->GetName()));
			}
		}
	}

	bool BindEvent(UWidgetBlueprint* Blueprint, const FString& WidgetName, const FString& EventName, const FString& FunctionName)
	{
		UWidget* Widget = Blueprint->WidgetTree->FindWidget(FName(*WidgetName));
		if (!Widget)
		{
			Warn(FString::Printf(TEXT("위젯 '%s'가 없다."), *WidgetName));
			return false;
		}
		FMulticastDelegateProperty* Delegate = FindFProperty<FMulticastDelegateProperty>(Widget->GetClass(), FName(*EventName));
		if (!Delegate)
		{
			TArray<FString> Names;
			for (TFieldIterator<FMulticastDelegateProperty> It(Widget->GetClass()); It; ++It)
			{
				if (It->HasAnyPropertyFlags(CPF_BlueprintAssignable))
				{
					Names.Add(It->GetName());
				}
			}
			Warn(FString::Printf(TEXT("%s에 이벤트 '%s'가 없다. 있는 것: %s"), *Widget->GetClass()->GetName(), *EventName, *FString::Join(Names, TEXT(", "))));
			return false;
		}
		// 이벤트 노드는 위젯 변수를 가리킨다. 변수가 아니면 켜고 스켈레톤을 다시 짠다.
		if (!Widget->bIsVariable)
		{
			Widget->bIsVariable = true;
			FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
		}
		FObjectProperty* WidgetProp = Blueprint->SkeletonGeneratedClass ? FindFProperty<FObjectProperty>(Blueprint->SkeletonGeneratedClass, Widget->GetFName()) : nullptr;
		if (!WidgetProp)
		{
			FKismetEditorUtilities::CompileBlueprint(Blueprint);
			WidgetProp = Blueprint->SkeletonGeneratedClass ? FindFProperty<FObjectProperty>(Blueprint->SkeletonGeneratedClass, Widget->GetFName()) : nullptr;
		}
		UFunction* Function = Blueprint->SkeletonGeneratedClass ? Blueprint->SkeletonGeneratedClass->FindFunctionByName(FName(*FunctionName)) : nullptr;
		if (!WidgetProp || !Function)
		{
			Warn(FString::Printf(TEXT("%s — `WB.Info`로 부를 수 있는 함수를 볼 것."), !WidgetProp ? TEXT("위젯 변수를 못 찾았다") : *FString::Printf(TEXT("함수 '%s'가 없다"), *FunctionName)));
			return false;
		}

		const FScopedTransaction Transaction(LOCTEXT("Bind", "Widget Builder: Bind Event"));
		Blueprint->Modify();
		UEdGraph* Graph = FBlueprintEditorUtils::FindEventGraph(Blueprint);
		if (!Graph)
		{
			Warn(TEXT("이벤트 그래프가 없다."));
			return false;
		}
		Graph->Modify();

		UK2Node_ComponentBoundEvent* EventNode = const_cast<UK2Node_ComponentBoundEvent*>(
			FKismetEditorUtilities::FindBoundEventForComponent(Blueprint, Delegate->GetFName(), WidgetProp->GetFName()));
		if (!EventNode)
		{
			EventNode = FEdGraphSchemaAction_K2NewNode::SpawnNode<UK2Node_ComponentBoundEvent>(Graph, Graph->GetGoodPlaceForNewNode(), EK2NewNodeFlags::None,
				[WidgetProp, Delegate](UK2Node_ComponentBoundEvent* NewNode)
				{
					NewNode->InitializeComponentBoundEventParams(WidgetProp, Delegate);
				});
		}
		if (!EventNode)
		{
			Warn(TEXT("이벤트 노드를 만들지 못했다."));
			return false;
		}

		// 이미 이어진 노드가 있으면 그 줄 끝에 붙인다.
		const UEdGraphSchema_K2* Schema = GetDefault<UEdGraphSchema_K2>();
		UEdGraphNode* LastNode = EventNode;
		UEdGraphPin* Out = EventNode->FindPin(UEdGraphSchema_K2::PN_Then);
		for (int32 Guard = 0; Out && Out->LinkedTo.Num() > 0 && Guard < 64; ++Guard)
		{
			LastNode = Out->LinkedTo[0]->GetOwningNode();
			Out = LastNode->FindPin(UEdGraphSchema_K2::PN_Then);
		}
		UK2Node_CallFunction* Call = FEdGraphSchemaAction_K2NewNode::SpawnNode<UK2Node_CallFunction>(Graph,
			FVector2D(LastNode->NodePosX + 380.f, LastNode->NodePosY), EK2NewNodeFlags::None,
			[Function](UK2Node_CallFunction* NewNode)
			{
				NewNode->SetFromFunction(Function);
			});
		if (!Call)
		{
			Warn(TEXT("함수 노드를 만들지 못했다."));
			return false;
		}
		if (Out && Call->GetExecPin())
		{
			Schema->TryCreateConnection(Out, Call->GetExecPin());
		}
		// 이벤트가 넘기는 값(글자 · 값)을 이름이 같은 인자에 잇는다.
		for (UEdGraphPin* Pin : EventNode->Pins)
		{
			if (Pin->Direction == EGPD_Output && Pin->PinType.PinCategory != UEdGraphSchema_K2::PC_Exec && Pin->PinType.PinCategory != UEdGraphSchema_K2::PC_Delegate)
			{
				if (UEdGraphPin* In = Call->FindPin(Pin->PinName, EGPD_Input))
				{
					Schema->TryCreateConnection(Pin, In);
				}
			}
		}
		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
		Say(FString::Printf(TEXT("연결: %s.%s → %s"), *WidgetName, *EventName, *FunctionName));
		return true;
	}

	/** 접두어로 시작하는 C++ 부모로 만든 위젯 블루프린트를 모은다. */
	/**
	 * **에셋을 열지 않고** 우리 위젯 블루프린트를 추린다.
	 *
	 * 예전에는 부모가 무엇인지 보겠다고 프로젝트의 위젯 블루프린트를 **전부 불러왔다.** 마흔 개가 넘으면
	 * 창을 여는 데 스무 초가 걸린다 — 창이 뜨기도 전에 에디터가 멈춰 있던 것이 이것이다.
	 *
	 * 부모 클래스 이름은 에셋 레지스트리의 `ParentClass` 태그에 **이미 적혀 있다.** 그리고 그 부모가
	 * 네이티브면(`/Script/…`) 클래스는 모듈 안에 있어서 찾는 데도 로딩이 없다.
	 */
	void CollectGeneratedAssets(const FString& Prefix, TArray<TPair<UClass*, FAssetData>>& Out)
	{
		TArray<FAssetData> Assets;
		Registry().GetAssetsByClass(UWidgetBlueprint::StaticClass()->GetClassPathName(), Assets, true);
		for (const FAssetData& Asset : Assets)
		{
			FString Tag;
			if (!Asset.GetTagValue(FName(TEXT("ParentClass")), Tag))
			{
				continue;
			}
			UClass* Parent = FindObject<UClass>(nullptr, *FPackageName::ExportTextPathToObjectPath(Tag));
			// 네이티브 C++ 부모(접두어)만. 위젯 블루프린트를 부모로 한 것은 그 부모가 이미 처리된다.
			if (!Parent || !Parent->HasAnyClassFlags(CLASS_Native) || !Parent->GetName().StartsWith(Prefix))
			{
				continue;
			}
			if (BindProperties(Parent).Num() == 0)
			{
				continue;
			}
			Out.Add(TPair<UClass*, FAssetData>(Parent, Asset));
		}
		// 이름순으로 연다. 진행 창에 뜨는 순서가 목록 순서와 같아야 어디까지 왔는지 읽힌다.
		Out.Sort([](const TPair<UClass*, FAssetData>& A, const TPair<UClass*, FAssetData>& B)
		{
			return A.Value.AssetName.LexicalLess(B.Value.AssetName);
		});
	}

	void CollectGenerated(const FString& Prefix, TMap<UClass*, UWidgetBlueprint*>& Out)
	{
		TArray<TPair<UClass*, FAssetData>> Candidates;
		CollectGeneratedAssets(Prefix, Candidates);

		// **하나씩 열면서 어디까지 왔는지 보여 준다.** 여기서 여는 것은 이제 우리 것뿐이라 전보다 훨씬 적지만,
		// 그래도 몇 초는 걸린다 — 멈춘 것처럼 보이는 것과 몇 개 남았는지 보이는 것은 아주 다르다.
		FScopedSlowTask Task(static_cast<float>(Candidates.Num()), LOCTEXT("LoadingWidgets", "위젯 블루프린트를 읽는 중"));
		// 금방 끝나면 창을 띄우지 않는다. 깜빡이는 창이 더 거슬린다.
		Task.MakeDialogDelayed(0.5f);
		for (const TPair<UClass*, FAssetData>& Candidate : Candidates)
		{
			Task.EnterProgressFrame(1.f, FText::FromName(Candidate.Value.AssetName));
			if (UWidgetBlueprint* Blueprint = Cast<UWidgetBlueprint>(Candidate.Value.GetAsset()))
			{
				Out.Add(Candidate.Key, Blueprint);
			}
		}
	}

	/**
	 * **위젯 하나를 검사한다.** 화면에서 눈으로 찾던 종류의 문제를 미리 찾아 준다.
	 *
	 * 자동 배치는 규칙대로 짜지만, 사람이 디자이너에서 손대는 순간 규칙 밖으로 나갈 수 있다. 그때 생기는 문제는
	 * 대개 **화면에 띄워 봐야** 보인다 — 겹쳐 쌓이거나, 크기가 0이거나, 이름이 틀려 기능이 안 이어지거나.
	 * 이 검사는 그것을 목록으로 만들어 준다.
	 */
	/** 레이아웃 명세 파일 경로(없으면 빈 문자열). 아래에서 정의한다 — 검사가 먼저 나온다. */
	FString FindLayoutFile(const UClass* Parent);

	int32 CheckOne(UWidgetBlueprint* Blueprint, TArray<FString>& OutProblems)
	{
		UClass* Parent = Blueprint->ParentClass;
		UWidgetTree* Tree = Blueprint->WidgetTree;
		if (!Parent || !Tree)
		{
			return 0;
		}
		const FString Name = Blueprint->GetName();
		const int32 Before = OutProblems.Num();

		// ---- 1. 루트가 제 크기를 아는가
		UWidget* Root = Tree->RootWidget;
		if (!Root)
		{
			OutProblems.Add(FString::Printf(TEXT("%s: 루트가 없다 — `WB.Relayout`"), *Name));
			return OutProblems.Num() - Before;
		}
		// **명세가 있으면 루트는 명세가 정한다.** 첫 줄에 `Border`를 쓴 것은 그러려고 쓴 것이다.
		const bool bHasSpec = !FindLayoutFile(Parent).IsEmpty();
		if (UClass* Wanted = bHasSpec ? nullptr : PickRootClass(Parent); Wanted && Root->GetClass() != Wanted)
		{
			// 캔버스 루트인데 캔버스가 필요 없는 위젯이면, 부모 안에서 높이 0이 되어 겹쳐 쌓인다.
			const bool bCanvasButShouldNotBe = Root->IsA<UCanvasPanel>() && Wanted != UCanvasPanel::StaticClass();
			OutProblems.Add(FString::Printf(TEXT("%s: 루트가 %s인데 %s여야 한다%s"), *Name, *Root->GetClass()->GetName(),
			                                *Wanted->GetName(),
			                                bCanvasButShouldNotBe ? TEXT(" — **이 위젯이 다른 위젯 안에서 겹쳐 쌓인다.** `WB.Relayout`") : TEXT("")));
		}

		// ---- 2. 부모 C++이 받는 이름이 다 있는가 · 종류가 맞는가
		TSet<FName> BindNames;
		for (const FObjectProperty* Prop : BindProperties(Parent))
		{
			BindNames.Add(Prop->GetFName());
		}
		for (FObjectProperty* Prop : BindProperties(Parent))
		{
			UWidget* Found = Tree->FindWidget(Prop->GetFName());
			if (!Found)
			{
				// 명세에 안 적은 것은 **안 쓰기로 한 것**이다. 선택 바인드라 없어도 도는데,
				// 매번 경고하면 정말 빠진 것이 그 사이에 묻힌다.
				if (!bHasSpec)
				{
					OutProblems.Add(FString::Printf(TEXT("%s: `%s`가 없다 — 그 기능은 화면에 안 나온다. `WB.Scaffold`"), *Name, *Prop->GetName()));
				}
				continue;
			}
			if (!Found->IsA(Prop->PropertyClass))
			{
				OutProblems.Add(FString::Printf(TEXT("%s: `%s`가 %s인데 %s여야 한다 — 컴파일이 막힌다"), *Name, *Prop->GetName(),
				                                *Found->GetClass()->GetName(), *Prop->PropertyClass->GetName()));
			}
			if (!Found->bIsVariable)
			{
				OutProblems.Add(FString::Printf(TEXT("%s: `%s`의 `Is Variable`이 꺼져 있다 — C++이 못 찾는다"), *Name, *Prop->GetName()));
			}
		}

		// ---- 3. 화면에 안 보이거나 겹치는 위젯
		TArray<UWidget*> All;
		Tree->GetAllWidgets(All);
		// 자리 = 앵커 + 위치. 앵커가 다르면 위치 숫자가 같아도 화면에서는 다른 자리다
		// (가운데 앵커의 `0,0`은 화면 한가운데, 왼쪽 위 앵커의 `0,0`은 모서리다).
		struct FCanvasSpot
		{
			FVector2D Anchor = FVector2D::ZeroVector;
			FVector2D Position = FVector2D::ZeroVector;
			FString Name;
		};
		TArray<FCanvasSpot> CanvasSpots;
		for (UWidget* Widget : All)
		{
			if (!Widget)
			{
				continue;
			}
			// **부모가 받는 이름은 C++이 켠다.** 접혀 있는 것이 정상이다(아이콘 · 표시등은 필요할 때만 켜진다).
			// 문제는 **아무도 안 켜 줄** 위젯이 접혀 있는 경우다.
			if (Widget->GetVisibility() == ESlateVisibility::Collapsed && !BindNames.Contains(Widget->GetFName()))
			{
				OutProblems.Add(FString::Printf(TEXT("%s: `%s`가 접혀 있는데 C++이 받는 이름이 아니다 — 아무도 켜 주지 않는다"),
				                                *Name, *Widget->GetName()));
			}
			// 같은 캔버스 자리에 두 개가 겹쳐 있는가. **화면을 채우는 것(Fill)끼리는 원래 겹친다** —
			// 조준선 · 표식처럼 화면 전체에 깔리는 묶음이 그렇다. 앵커가 한 점인 것만 본다.
			if (const UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(Widget->Slot);
				CanvasSlot && CanvasSlot->GetAnchors().Minimum == CanvasSlot->GetAnchors().Maximum)
			{
				const FVector2D Spot = CanvasSlot->GetPosition();
				const FVector2D Anchor = CanvasSlot->GetAnchors().Minimum;
				for (const FCanvasSpot& Other : CanvasSpots)
				{
					if (FVector2D::Distance(Other.Anchor, Anchor) < 0.01f && FVector2D::Distance(Other.Position, Spot) < 2.f)
					{
						OutProblems.Add(FString::Printf(TEXT("%s: `%s`와 `%s`가 같은 자리(%.0f, %.0f)에 겹쳐 있다"),
						                                *Name, *Widget->GetName(), *Other.Name, Spot.X, Spot.Y));
						break;
					}
				}
				CanvasSpots.Add(FCanvasSpot{ Anchor, Spot, Widget->GetName() });
			}
		}

		// ---- 3-1. 자리 · 가독성
		//
		// 여기서 보는 것은 전부 **띄워 봐야 보이던** 종류다. 캔버스 숫자만으로 미리 알 수 있는 것이라
		// 사람이 매번 눈으로 찾을 이유가 없다.
		const FVector2D Screen(1920.f, 1080.f);
		for (UWidget* Widget : All)
		{
			if (!Widget)
			{
				continue;
			}

			// 글자가 너무 작으면 화면에서 못 읽는다. 9 밑은 1080p에서 거의 안 보인다.
			if (const UTextBlock* Text = Cast<UTextBlock>(Widget))
			{
				if (Text->GetFont().Size > 0 && Text->GetFont().Size < 9)
				{
					OutProblems.Add(FString::Printf(TEXT("%s: `%s`의 글자가 %d이라 화면에서 안 읽힌다"),
					                                *Name, *Widget->GetName(), Text->GetFont().Size));
				}
			}

			const UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(Widget->Slot);
			if (!CanvasSlot)
			{
				continue;
			}
			const FAnchors Anchors = CanvasSlot->GetAnchors();
			const FVector2D Alignment = CanvasSlot->GetAlignment();
			const FVector2D Spot = CanvasSlot->GetPosition();
			const FVector2D Size = CanvasSlot->GetSize();

			// **앵커와 정렬이 어긋나면 제 크기의 절반만큼 밀린다.**
			//
			// 가운데에 앵커를 두고 정렬을 `0,0`으로 두면, 위젯의 **왼쪽 위 모서리**가 화면 한가운데에 놓인다 —
			// 그래서 오른쪽 아래로 밀려 보인다. 가운데에 두고 싶으면 정렬도 `0.5,0.5`여야 한다.
			if (Anchors.Minimum == Anchors.Maximum && !CanvasSlot->GetAutoSize())
			{
				const FVector2D Anchor = Anchors.Minimum;
				if (!FMath::IsNearlyEqual(Anchor.X, Alignment.X, 0.01f) || !FMath::IsNearlyEqual(Anchor.Y, Alignment.Y, 0.01f))
				{
					OutProblems.Add(FString::Printf(
						TEXT("%s: `%s`의 앵커(%.2f, %.2f)와 정렬(%.2f, %.2f)이 어긋난다 — 제 크기의 절반만큼 밀려 보인다. 가운데에 두려면 둘 다 0.5"),
						*Name, *Widget->GetName(), Anchor.X, Anchor.Y, Alignment.X, Alignment.Y));
				}
			}

			// 크기가 0인 위젯은 자리를 차지하지 않는다 — 넣어 놓고 안 보인다고 찾게 된다.
			if (!CanvasSlot->GetAutoSize() && (Size.X <= 0.f || Size.Y <= 0.f) && Anchors.Minimum == Anchors.Maximum)
			{
				OutProblems.Add(FString::Printf(TEXT("%s: `%s`의 크기가 (%.0f, %.0f)이라 안 보인다"),
				                                *Name, *Widget->GetName(), Size.X, Size.Y));
			}

			// 화면 밖. 앵커가 한 점일 때만 셀 수 있다(Fill은 화면을 따라간다).
			if (Anchors.Minimum == Anchors.Maximum)
			{
				const FVector2D TopLeft = Anchors.Minimum * Screen + Spot - Alignment * Size;
				const FVector2D BottomRight = TopLeft + Size;
				if (BottomRight.X < 0.f || BottomRight.Y < 0.f || TopLeft.X > Screen.X || TopLeft.Y > Screen.Y)
				{
					OutProblems.Add(FString::Printf(TEXT("%s: `%s`가 1920×1080 밖에 있다(%.0f, %.0f)"),
					                                *Name, *Widget->GetName(), TopLeft.X, TopLeft.Y));
				}
			}
		}

		// ---- 3-2. `WBFill`이 시킨 조각이 실제로 들어 있는가
		//
		// HUD는 조각을 여럿 안고 있는데, 그중 하나가 빠져도 **화면에는 그냥 안 보일 뿐**이다.
		// 무엇이 빠졌는지 화면만 봐서는 알 수가 없으므로 여기서 세어 준다.
		for (TFieldIterator<FObjectProperty> It(Parent); It; ++It)
		{
			const FString FillList = Meta(*It, TEXT("WBFill"));
			if (FillList.IsEmpty())
			{
				continue;
			}
			TArray<FString> Wanted;
			FillList.ParseIntoArray(Wanted, TEXT(","), true);
			for (FString Each : Wanted)
			{
				Each.TrimStartAndEndInline();
				const UClass* Child = ResolveClass(Each, UUserWidget::StaticClass());
				const FString ChildName = TEXT("Auto_") + (Child ? ShortName(Child) : Each);
				if (!Tree->FindWidget(FName(*ChildName)))
				{
					OutProblems.Add(FString::Printf(TEXT("%s: `%s`가 `%s` 안에 없다 — 그 조각은 화면에 안 나온다. `WB.AutoAll` 뒤 `WB.RelayoutAll`"),
					                                *Name, *Each, *It->GetName()));
				}
			}
		}

		// ---- 4. 줄 클래스가 비어 있는가(목록이 영영 비어 보인다)
		if (UObject* Defaults = Blueprint->GeneratedClass ? Blueprint->GeneratedClass->GetDefaultObject() : nullptr)
		{
			for (TFieldIterator<FClassProperty> It(Blueprint->GeneratedClass); It; ++It)
			{
				if (!It->HasAnyPropertyFlags(CPF_Edit) || !It->MetaClass || !It->MetaClass->IsChildOf(UUserWidget::StaticClass()))
				{
					continue;
				}
				const UClass* Value = Cast<UClass>(It->GetObjectPropertyValue_InContainer(Defaults));
				if (!Value || Value->HasAnyClassFlags(CLASS_Abstract))
				{
					OutProblems.Add(FString::Printf(TEXT("%s: `%s`가 비어 있다 — 그 목록은 언제나 비어 보인다. `WB.AutoAll`이 채운다"),
					                                *Name, *It->GetName()));
				}
			}
		}

		return OutProblems.Num() - Before;
	}

	/**
	 * **줄 클래스가 왜 안 채워졌나.** 네 단계를 하나씩 찍는다.
	 *
	 * `WB.AutoAll`을 돌려도 `줄 클래스가 비어 있다`가 그대로일 때, 어디서 끊겼는지 알 방법이 없었다 —
	 * 블루프린트가 없는 건지, 부모가 어긋난 건지, 후보를 못 찾은 건지, 넣고도 저장이 안 된 건지.
	 */
	void WhyEmpty(const FString& Prefix)
	{
		TMap<UClass*, UWidgetBlueprint*> Found;
		CollectGenerated(ResolvePrefix(Prefix), Found);
		Say(FString::Printf(TEXT("위젯 %d개를 본다."), Found.Num()));

		int32 Holes = 0;
		for (const TPair<UClass*, UWidgetBlueprint*>& Pair : Found)
		{
			UObject* Defaults = Pair.Value->GeneratedClass ? Pair.Value->GeneratedClass->GetDefaultObject() : nullptr;
			if (!Defaults)
			{
				Warn(FString::Printf(TEXT("%s: 컴파일된 클래스가 없다 — 블루프린트를 열어 컴파일해라"), *Pair.Value->GetName()));
				++Holes;
				continue;
			}
			for (TFieldIterator<FClassProperty> It(Pair.Value->GeneratedClass); It; ++It)
			{
				if (!It->HasAnyPropertyFlags(CPF_Edit) || !It->MetaClass
					|| !It->MetaClass->IsChildOf(UUserWidget::StaticClass()))
				{
					continue;
				}
				const UClass* Value = Cast<UClass>(It->GetObjectPropertyValue_InContainer(Defaults));
				if (Value && !Value->HasAnyClassFlags(CLASS_Abstract))
				{
					continue;
				}
				++Holes;
				Say(FString::Printf(TEXT("── %s.%s (원하는 부모: %s)"), *Pair.Value->GetName(), *It->GetName(),
				                    *It->MetaClass->GetName()));

				// 1. 그 부모로 만든 위젯 블루프린트가 세상에 있나
				UClass* Concrete = FindWidgetBlueprintClassFor(It->MetaClass);
				if (!Concrete)
				{
					Warn(TEXT("   1) 그 부모로 만든 위젯 블루프린트를 못 찾았다 — `WB.AutoAll`이 만들어야 한다"));
					// 이름만이라도 있는지 본다. 있는데 못 찾는 것과 아예 없는 것은 고칠 곳이 다르다.
					TArray<FAssetData> Assets;
					Registry().GetAssetsByClass(UWidgetBlueprint::StaticClass()->GetClassPathName(), Assets, true);
					for (const FAssetData& Asset : Assets)
					{
						FString Tag;
						if (Asset.GetTagValue(FName(TEXT("ParentClass")), Tag)
							&& Tag.Contains(It->MetaClass->GetName()))
						{
							Warn(FString::Printf(TEXT("   ※ 그런데 `%s`의 부모 태그가 그 클래스다 — 에셋은 있는데 못 읽었다(컴파일 안 됨?)"),
							                     *Asset.AssetName.ToString()));
						}
					}
					continue;
				}
				Say(FString::Printf(TEXT("   1) 후보 찾음: %s"), *Concrete->GetName()));

				// 2. 넣을 수 있는 종류인가
				if (Concrete->HasAnyClassFlags(CLASS_Abstract))
				{
					Warn(TEXT("   2) 후보가 추상 클래스다 — 넣어도 만들 수 없다"));
					continue;
				}
				if (!Concrete->IsChildOf(It->MetaClass))
				{
					Warn(FString::Printf(TEXT("   2) 후보의 부모가 다르다(%s) — 그 자리에 못 넣는다"), *Concrete->GetName()));
					continue;
				}

				// 3. 지금 넣어 본다.
				Defaults->Modify();
				It->SetObjectPropertyValue_InContainer(Defaults, Concrete);
				Touch(Pair.Value, false);
				Say(TEXT("   3) 넣었다. 저장까지 끝나면 다음 판부터 보인다"));
			}
		}
		if (Holes == 0)
		{
			Say(TEXT("빈 줄 클래스가 없다. 화면에 그래도 경고가 뜨면 그 위젯이 HUD 안에 없는 것이다 — `WB.CheckAll`."));
		}
	}

	/** 접두어로 만든 위젯 전부를 검사한다. */
	void CheckAll(const FString& Prefix)
	{
		TMap<UClass*, UWidgetBlueprint*> Found;
		CollectGenerated(ResolvePrefix(Prefix), Found);
		if (Found.Num() == 0)
		{
			Warn(TEXT("검사할 위젯 블루프린트가 없다 — 먼저 `WB.AutoAll`."));
			return;
		}
		TArray<FString> Problems;
		for (const TPair<UClass*, UWidgetBlueprint*>& Pair : Found)
		{
			CheckOne(Pair.Value, Problems);
		}
		if (Problems.Num() == 0)
		{
			Say(FString::Printf(TEXT("검사: 위젯 %d개 — 문제 없음."), Found.Num()));
			return;
		}
		Say(FString::Printf(TEXT("검사: 위젯 %d개에서 문제 %d개"), Found.Num(), Problems.Num()));
		for (const FString& Problem : Problems)
		{
			Warn(TEXT("  ") + Problem);
		}
	}

	void LinkAndSave(const TMap<UClass*, UWidgetBlueprint*>& Made, const TCHAR* Title);

	// ======================================================================== 레이아웃 명세

	/**
	 * **화면을 규칙으로 추측하지 않고 그대로 적는다.**
	 *
	 * 자동 배치(`WBRow` · `WBSlot` 같은 힌트)는 "무엇이 있는지"만 알고 짜므로, 나온 결과는 디자인이 아니라 규칙의 결과다.
	 * 그래서 화면마다 **레이아웃 파일**을 둔다 — `Config/UI/<부모 클래스 이름>.layout`. 파일이 있으면 그대로 조립하고,
	 * 없으면 예전처럼 힌트로 짠다.
	 *
	 * ```
	 * Canvas
	 *   Border @TopCenter pos(0,12) align(0.5,0) size(880,0) style=Card pad(14,8)
	 *     HBox gap(10)
	 *       OurTicketText  style=Number width(64)
	 *       OurTicketBar   fill height(10)
	 *       TimeText       style=Header width(96)
	 * ```
	 *
	 * - 들여쓰기가 곧 트리다(공백 2칸 또는 탭)
	 * - 줄의 첫 낱말이 **부모 C++이 받는 이름**이면 그 위젯을, 아니면 종류 이름으로 새 위젯을 만든다
	 * - `#`로 시작하는 줄과 빈 줄은 건너뛴다
	 */
	struct FWBLayoutLine
	{
		int32 Indent = 0;
		FString Token;                 // 이름 또는 종류
		TMap<FString, FString> Options;  // pos · size · style · …
		TSet<FString> Flags;             // fill · scroll · hidden …
	};

	/** 한 줄을 뜯는다. `이름 @Anchor pos(0,12) style=Card fill` */
	bool ParseLayoutLine(const FString& Raw, FWBLayoutLine& Out)
	{
		// 들여쓰기 = 트리 깊이. 탭 하나 = 공백 둘로 친다.
		int32 Spaces = 0;
		int32 Index = 0;
		for (; Index < Raw.Len(); ++Index)
		{
			if (Raw[Index] == TEXT(' '))
			{
				++Spaces;
			}
			else if (Raw[Index] == TEXT('\t'))
			{
				Spaces += 2;
			}
			else
			{
				break;
			}
		}
		FString Body = Raw.RightChop(Index).TrimEnd();
		if (Body.IsEmpty() || Body.StartsWith(TEXT("#")))
		{
			return false;
		}
		Out.Indent = Spaces / 2;

		/**
		 * **따옴표 안의 빈칸으로는 나누지 않는다.**
		 *
		 * 빈칸마다 쪼개면 `text="매치 모드"`가 두 낱말이 되어, 글자로는 앞의 `매치`만 들어가고 뒤의
		 * `모드"`는 정체불명의 플래그가 되어 버려진다. 한국어 라벨은 대부분 두 낱말 이상이다 —
		 * 명세에 적어 둔 글자가 화면에서 첫 낱말만 나오던 것이 이것이다.
		 */
		TArray<FString> Words;
		{
			FString Current;
			bool bInQuotes = false;
			for (int32 Pos = 0; Pos <= Body.Len(); ++Pos)
			{
				// 끝에서 한 칸 더 도는 것은 마지막 낱말을 흘려 보내기 위해서다.
				const TCHAR Letter = Pos < Body.Len() ? Body[Pos] : TEXT(' ');
				if (Letter == TEXT('"'))
				{
					bInQuotes = !bInQuotes;
					Current.AppendChar(Letter);
				}
				else if (Letter == TEXT(' ') && !bInQuotes)
				{
					if (!Current.IsEmpty())
					{
						Words.Add(Current);
						Current.Empty();
					}
				}
				else
				{
					Current.AppendChar(Letter);
				}
			}
		}
		if (Words.Num() == 0)
		{
			return false;
		}
		Out.Token = Words[0];
		Out.Token.RemoveFromEnd(TEXT(":"));

		for (int32 Word = 1; Word < Words.Num(); ++Word)
		{
			FString Each = Words[Word];
			if (Each.StartsWith(TEXT("@")))
			{
				Out.Options.Add(TEXT("anchor"), Each.RightChop(1));
				continue;
			}
			int32 Bracket = INDEX_NONE;
			if (Each.FindChar(TEXT('('), Bracket) && Each.EndsWith(TEXT(")")))
			{
				const FString Key = Each.Left(Bracket).ToLower();
				const FString Value = Each.Mid(Bracket + 1, Each.Len() - Bracket - 2);
				Out.Options.Add(Key, Value);
				continue;
			}
			int32 Equals = INDEX_NONE;
			if (Each.FindChar(TEXT('='), Equals))
			{
				Out.Options.Add(Each.Left(Equals).ToLower(), Each.RightChop(Equals + 1).TrimQuotes());
				continue;
			}
			Out.Flags.Add(Each.ToLower());
		}
		return true;
	}

	/**
	 * **이름에 역할을 적어 둔다.** `L_Title_0` · `L_Header_1` · `L_Text_2`
	 *
	 * 게임이 도는 동안 얼굴을 입히는 쪽(`CBUITheme`)은 **위젯 이름으로** 글자의 역할을 짐작한다.
	 * 그런데 명세에 적은 `style=Title`은 **만들 때 한 번** 반영될 뿐이고, 실행 중에 이름을 보고
	 * 다시 칠하는 순간 덮어써진다 — 이름이 `L_Text_0`이면 제목이라고 적어 두었어도 본문이 된다.
	 * 설정 화면의 `설정`이 본문 크기로 나오던 것이 이것이다.
	 *
	 * 이름에 역할을 실어 두면 두 곳이 같은 말을 한다. 명세가 유일한 출처로 남는다.
	 */
	FString LiteralName(const FWBLayoutLine& Line)
	{
		const FString* Style = Line.Options.Find(TEXT("style"));
		if (Style && !Style->IsEmpty())
		{
			return TEXT("L_") + *Style;
		}
		return TEXT("L_") + Line.Token;
	}

	/** 종류 이름 → 위젯 클래스. 짧은 이름(`HBox` · `VBox`)도 받는다. */
	UClass* LayoutClassFor(const FString& Token)
	{
		const FString Key = Token.ToLower();
		if (Key == TEXT("hbox") || Key == TEXT("row"))
		{
			return UHorizontalBox::StaticClass();
		}
		if (Key == TEXT("vbox") || Key == TEXT("column") || Key == TEXT("stack"))
		{
			return UVerticalBox::StaticClass();
		}
		if (Key == TEXT("canvas"))
		{
			return UCanvasPanel::StaticClass();
		}
		if (Key == TEXT("text") || Key == TEXT("label"))
		{
			return UTextBlock::StaticClass();
		}
		if (Key == TEXT("bar"))
		{
			return UProgressBar::StaticClass();
		}
		if (Key == TEXT("spacer") || Key == TEXT("gapfill"))
		{
			return USpacer::StaticClass();
		}
		return ResolveClass(Token, UWidget::StaticClass());
	}

	/** 레이아웃 파일 경로(없으면 빈 문자열). */
	FString FindLayoutFile(const UClass* Parent)
	{
		if (!Parent)
		{
			return FString();
		}
		const FString Path = FPaths::ProjectConfigDir() / TEXT("UI") / (Parent->GetName() + TEXT(".layout"));
		return FPaths::FileExists(Path) ? Path : FString();
	}

	/**
	 * 한 위젯에 명세대로 칸 값을 넣는다.
	 *
	 * @param bOuter  부모 칸에 직접 앉은 위젯인가. `size()`를 준 줄은 크기 상자로 한 겹 감싸므로,
	 *                안쪽 위젯은 크기 상자의 칸에 앉아 있다 — 거기에 앵커 경고를 띄우면 헛말이 된다.
	 */
	void ApplyLayoutOptions(UWidget* Widget, const FWBLayoutLine& Line, bool bOuter = true)
	{
		if (!Widget)
		{
			return;
		}
		// 캔버스 칸: 앵커 · 위치 · 크기 · 정렬
		if (Cast<UCanvasPanelSlot>(Widget->Slot))
		{
			ApplyPlacement(Widget, Line.Options.FindRef(TEXT("anchor")), Line.Options.FindRef(TEXT("pos")),
			               Line.Options.FindRef(TEXT("size")), Line.Options.FindRef(TEXT("align")));
		}
		else if (bOuter && (Line.Options.Contains(TEXT("anchor")) || Line.Options.Contains(TEXT("pos"))
			|| Line.Options.Contains(TEXT("align"))))
		{
			// **조용히 무시하지 않는다.**
			//
			// `@Center align(0.5,0.5)`는 부모가 캔버스일 때만 뜻이 있다. 상자(VBox · HBox · Overlay) 안에서는
			// 아무 일도 안 일어나는데, 말해 주지 않으면 화면에 띄워 보기 전까지 알 수가 없다 —
			// 조준선이 가운데가 아니었던 것이 바로 이것이었다.
			Warn(FString::Printf(TEXT("`%s`: 부모가 캔버스가 아니라 `@앵커` · `pos` · `align`이 무시된다 — 부모를 `Canvas`로 바꾸거나 이 지정을 빼라"),
			                     *Widget->GetName()));
		}

		// 상자 칸: 여백 · 채움 · 정렬
		const FString* Pad = Line.Options.Find(TEXT("pad"));
		/**
		 * `fill` = 남는 자리를 나눠 갖는다(무게 1), `fill(1.5)` = 무게를 정해서. 비율을 못 적던 때는 세 기둥 창(맵 선택)을 1920 기준 좌표로 박아
		 * 16:10(UI 폭 1728)에서 오른쪽 기둥이 가운데 기둥을 덮었다(2026-10-07 해상도 비교).
		 */
		const FString* FillWeight = Line.Options.Find(TEXT("fill"));
		const bool bFill = Line.Flags.Contains(TEXT("fill")) || FillWeight != nullptr;
		const float FillValue = FillWeight ? FMath::Max(0.05f, FCString::Atof(**FillWeight)) : 1.f;
		if (UVerticalBoxSlot* VSlot = Cast<UVerticalBoxSlot>(Widget->Slot))
		{
			if (Pad)
			{
				const TArray<float> Numbers2 = Numbers(*Pad);
				VSlot->SetPadding(Numbers2.Num() == 4 ? FMargin(Numbers2[0], Numbers2[1], Numbers2[2], Numbers2[3])
				                                      : (Numbers2.Num() == 2 ? FMargin(Numbers2[0], Numbers2[1])
				                                                             : FMargin(Numbers2.Num() == 1 ? Numbers2[0] : 0.f)));
			}
			if (bFill)
			{
				FSlateChildSize Size(ESlateSizeRule::Fill);
				Size.Value = FillValue;
				VSlot->SetSize(Size);
			}
			if (Line.Flags.Contains(TEXT("center")))
			{
				VSlot->SetHorizontalAlignment(HAlign_Center);
			}
			if (Line.Flags.Contains(TEXT("right")))
			{
				VSlot->SetHorizontalAlignment(HAlign_Right);
			}
			if (Line.Flags.Contains(TEXT("stretch")))
			{
				VSlot->SetHorizontalAlignment(HAlign_Fill);
			}
		}
		else if (UHorizontalBoxSlot* HSlot = Cast<UHorizontalBoxSlot>(Widget->Slot))
		{
			if (Pad)
			{
				const TArray<float> Numbers2 = Numbers(*Pad);
				HSlot->SetPadding(Numbers2.Num() == 4 ? FMargin(Numbers2[0], Numbers2[1], Numbers2[2], Numbers2[3])
				                                      : (Numbers2.Num() == 2 ? FMargin(Numbers2[0], Numbers2[1])
				                                                             : FMargin(Numbers2.Num() == 1 ? Numbers2[0] : 0.f)));
			}
			else
			{
				HSlot->SetPadding(FMargin(4.f, 0.f));
			}
			/**
			 * 가로 상자 안은 세로 가운데가 기본이다(글자 · 단추가 한 줄에 맞게). **목록 기둥**은 위에 붙여야 한다 — 점수판의
			 * 두 기둥이 줄 수가 다르면 짧은 쪽이 가운데로 내려와 머리글 높이가 서로 어긋났다. `top` · `bottom` · `vfill`.
			 */
			HSlot->SetVerticalAlignment(Line.Flags.Contains(TEXT("top")) ? VAlign_Top
				: Line.Flags.Contains(TEXT("bottom")) ? VAlign_Bottom
				: Line.Flags.Contains(TEXT("vfill")) ? VAlign_Fill : VAlign_Center);
			if (bFill)
			{
				FSlateChildSize Size(ESlateSizeRule::Fill);
				Size.Value = FillValue;
				HSlot->SetSize(Size);
			}
		}

		/**
		 * **겹쳐 놓은 칸은 채우는 것이 기본이다.**
		 *
		 * 오버레이 칸의 기본은 왼쪽 위 붙이기라, 그 안에 넣은 막대가 **제 내용만 한 크기**로 왼쪽 위
		 * 구석에 그려진다 — 체력 막대가 끝에 초록 조각 하나로만 보이던 것이 이것이다. 겹쳐 놓는
		 * 이유는 뒤에 깔려고 그러는 것이니 채우는 쪽이 맞다. 가운데에 두려면 `center`라고 적는다.
		 */
		if (UOverlaySlot* AsOverlay = Cast<UOverlaySlot>(Widget->Slot))
		{
			const bool bCenter = Line.Flags.Contains(TEXT("center"));
			AsOverlay->SetHorizontalAlignment(bCenter ? HAlign_Center : HAlign_Fill);
			AsOverlay->SetVerticalAlignment(bCenter ? VAlign_Center : VAlign_Fill);
			if (const FString* PadValue = Line.Options.Find(TEXT("pad")))
			{
				const TArray<float> Numbers2 = Numbers(*PadValue);
				AsOverlay->SetPadding(Numbers2.Num() == 4 ? FMargin(Numbers2[0], Numbers2[1], Numbers2[2], Numbers2[3])
				                                          : (Numbers2.Num() == 2 ? FMargin(Numbers2[0], Numbers2[1])
				                                                                 : FMargin(Numbers2.Num() == 1 ? Numbers2[0] : 0.f)));
			}
		}

		/**
		 * **`margin()`은 칸 여백만 준다.**
		 *
		 * 테두리에서 `pad()`는 안쪽 여백과 칸 여백을 같이 준다 — 그래서 "안은 넉넉하고 칸끼리는 딱
		 * 붙은" 모양을 적을 방법이 없었다. `margin()`을 쓰면 그 줄의 칸 여백만 따로 정한다.
		 */
		if (const FString* MarginValue = Line.Options.Find(TEXT("margin")))
		{
			const TArray<float> Numbers2 = Numbers(*MarginValue);
			const FMargin Margin = Numbers2.Num() == 4 ? FMargin(Numbers2[0], Numbers2[1], Numbers2[2], Numbers2[3])
			                                           : (Numbers2.Num() == 2 ? FMargin(Numbers2[0], Numbers2[1])
			                                                                  : FMargin(Numbers2.Num() == 1 ? Numbers2[0] : 0.f));
			if (UVerticalBoxSlot* AsVertical = Cast<UVerticalBoxSlot>(Widget->Slot))
			{
				AsVertical->SetPadding(Margin);
			}
			else if (UHorizontalBoxSlot* AsHorizontal = Cast<UHorizontalBoxSlot>(Widget->Slot))
			{
				AsHorizontal->SetPadding(Margin);
			}
		}

		// 글자 · 모양
		if (const FString* Style = Line.Options.Find(TEXT("style")))
		{
			ApplyStyle(Widget, *Style);
		}
		if (const FString* Literal = Line.Options.Find(TEXT("text")))
		{
			if (UTextBlock* Text = Cast<UTextBlock>(Widget))
			{
				Text->SetText(LocalizableText(Text, *Literal));
			}
			else if (UButton* Button = Cast<UButton>(Widget))
			{
				SetButtonLabel(Button, *Literal);
			}
		}
		if (Line.Flags.Contains(TEXT("hidden")))
		{
			Widget->SetVisibility(ESlateVisibility::Collapsed);
		}
		else if (Widget->GetVisibility() == ESlateVisibility::Collapsed)
		{
			// **`hidden`을 지우면 다시 보인다** — 예전엔 접기만 해서, 명세에서 `hidden`을 뗀 단추가 에셋에 접힌 채 남았다(메인 메뉴 `병사 · 무기` 탭, 2026-10-28)
			Widget->SetVisibility(ESlateVisibility::Visible);
		}
		// 글자는 기본으로 줄을 안 바꾼다 — 설명 한 문단을 넣으면 한 줄로 뻗어 판 밖으로 나간다.
		//
		// **배치에 적힌 대로 켜고 끈다.** 예전에는 켜기만 해서, 규격에서 `wrap`을 지워도 에셋에 남아
		// 있었다 — 병사 설정의 한 줄 요약이 규격을 고친 뒤에도 `특전 1` / `개`로 계속 끊겼다.
		// 줄바꿈을 켜는 길은 여기 하나뿐이라(C++은 안 켠다) 배치가 정답이다.
		if (UTextBlock* Wrapped = Cast<UTextBlock>(Widget))
		{
			Wrapped->SetAutoWrapText(Line.Flags.Contains(TEXT("wrap")));
		}
		if (const FString* PadValue = Line.Options.Find(TEXT("pad")))
		{
			// 테두리는 자기 안쪽 여백을 스스로 가진다.
			if (UBorder* Border = Cast<UBorder>(Widget))
			{
				const TArray<float> Numbers2 = Numbers(*PadValue);
				Border->SetPadding(Numbers2.Num() == 4 ? FMargin(Numbers2[0], Numbers2[1], Numbers2[2], Numbers2[3])
				                                       : (Numbers2.Num() == 2 ? FMargin(Numbers2[0], Numbers2[1])
				                                                              : FMargin(Numbers2.Num() == 1 ? Numbers2[0] : 0.f)));
			}
		}
	}

	/**
	 * `width(n)` · `height(n)`는 크기 상자로 감싼다(칸이 크기를 안 정해 주는 자리에서도 먹게).
	 * `minwidth(n)` · `minheight(n)`는 **최소만** 준다 — 글자 크기 · 긴 번역으로 내용이 커지면 칸도 커진다. 설정 창 줄이 44 고정이라
	 * 고르는 칸(콤보 — 본문 줄 높이 + 안쪽 여백 52)이 눌려 값 글자가 판 밖으로 삐져나왔다.
	 */
	UWidget* WrapLayoutSize(UWidgetTree* Tree, UWidget* Widget, const FWBLayoutLine& Line)
	{
		const FString* Width = Line.Options.Find(TEXT("width"));
		const FString* Height = Line.Options.Find(TEXT("height"));
		const FString* MinWidth = Line.Options.Find(TEXT("minwidth"));
		const FString* MinHeight = Line.Options.Find(TEXT("minheight"));
		if (!Width && !Height && !MinWidth && !MinHeight)
		{
			return Widget;
		}
		USizeBox* Box = NewFramePart<USizeBox>(Tree, *(Widget->GetName() + TEXT("_Size")));
		if (Width)
		{
			Box->SetWidthOverride(FCString::Atof(**Width));
		}
		if (Height)
		{
			Box->SetHeightOverride(FCString::Atof(**Height));
		}
		if (MinWidth)
		{
			Box->SetMinDesiredWidth(FCString::Atof(**MinWidth));
		}
		if (MinHeight)
		{
			Box->SetMinDesiredHeight(FCString::Atof(**MinHeight));
		}
		Box->AddChild(Widget);
		return Box;
	}

	/**
	 * **명세대로 트리를 짠다.** 이미 있는 이름(부모 C++이 받는 위젯)은 새로 만들지 않고 자리만 옮긴다 —
	 * 디자이너가 그 위젯에 손댄 값이 살아남는다.
	 * @return 놓은 위젯 수. 파일이 없거나 비면 -1
	 */
	int32 ApplyLayoutFile(UWidgetBlueprint* Blueprint, const FString& FilePath, TArray<FString>& OutProblems)
	{
		FString Text;
		if (!FFileHelper::LoadFileToString(Text, *FilePath))
		{
			return -1;
		}
		UWidgetTree* Tree = Blueprint->WidgetTree;
		UClass* Parent = Blueprint->ParentClass;
		if (!Tree || !Parent)
		{
			return -1;
		}

		TArray<FString> Lines;
		Text.ParseIntoArrayLines(Lines, false);

		/**
		 * **트리에 속한 것 전부에서 찾는다.**
		 *
		 * `FindWidget`은 루트에서 훑는다. 그런데 묶음을 먼저 떼어 내면 그 안에 있던 위젯은 루트에서
		 * 안 보인다 — 못 찾으니 없는 줄 알고 새로 만들고, 옛것은 묶음 안에 그대로 남는다.
		 * **돌릴 때마다 한 벌씩 쌓인다**(조준선 팔이 세 벌이었다).
		 */
		/**
		 * **두 군데서 훑는다.**
		 *
		 * 루트에서 닿는 것(`GetAllWidgets`)과 트리에 딸린 것(`ForEachObjectWithOuter`)은 서로 빠지는
		 * 것이 있다 — 떼어만 놓은 것은 앞쪽에서 안 보이고, 다른 데 소속된 것은 뒤쪽에서 안 보인다.
		 * 하나만 쓰면 못 찾은 쪽이 남아서 **돌릴 때마다 한 벌씩 쌓인다**(조준선 팔이 세 벌이었다).
		 */
		/**
		 * **부모-자식 링크를 직접 탄다.**
		 *
		 * `GetAllWidgets`도 `ForEachObjectWithOuter`도 트리에 소속된 것만 안다. 그런데 예전 빌더가
		 * 만든 조각 중에는 **트리가 아닌 데 소속된 것**이 섞여 있어서 둘 다 놓친다 — 놓치면 떼어
		 * 내지도 못하고, 부모 안에 남아 있으니 버려지지도 않는다. 이름이 같은 위젯이 한 상자에 셋씩
		 * 들어 있던 것이 그것이다(무기 칸에 `거치 · 전방위`가 세 번 떴다).
		 *
		 * 실제로 화면에 나오는 것은 부모가 쥐고 있는 것뿐이므로, 그 링크를 타면 하나도 안 빠진다.
		 */
		TFunction<void(UWidget*, TArray<UWidget*>&)> Gather = [&Gather](UWidget* Widget, TArray<UWidget*>& Out)
		{
			if (!Widget || Out.Contains(Widget))
			{
				return;
			}
			Out.Add(Widget);
			if (UPanelWidget* Panel = Cast<UPanelWidget>(Widget))
			{
				const int32 Count = Panel->GetChildrenCount();
				for (int32 Index = 0; Index < Count; ++Index)
				{
					Gather(Panel->GetChildAt(Index), Out);
				}
			}
		};

		TArray<UWidget*> Everything;
		Gather(Tree->RootWidget, Everything);
		ForEachObjectWithOuter(Tree, [&Everything](UObject* Object)
		{
			if (UWidget* Widget = Cast<UWidget>(Object))
			{
				Everything.AddUnique(Widget);
			}
		}, true);

		TMap<FName, UWidget*> InTree;
		for (UWidget* Widget : Everything)
		{
			// 같은 이름이 여럿이면 **처음 것만** 쓴다. 나머지는 아래에서 어디에도 안 붙어 버려진다.
			InTree.FindOrAdd(Widget->GetFName(), Widget);
		}

		/**
		 * **전부 떼어 놓고 시작한다.**
		 *
		 * 묶음만 떼면 그 안의 옛 위젯이 묶음에 딸린 채로 다시 들어온다. 명세는 같은 이름을 하나만
		 * 아니까 나머지는 손도 못 대고, 돌릴 때마다 한 벌씩 쌓인다 — 조준선 팔이 세 벌이었다.
		 */
		for (UWidget* Widget : Everything)
		{
			Widget->Modify();
			Widget->RemoveFromParent();
		}

		// 이름 붙은 위젯을 미리 떼어 둔다(자리를 옮기는 것이지 다시 만드는 것이 아니다).
		TMap<FName, UWidget*> Named;
		TMap<FName, FObjectProperty*> Props;
		for (FObjectProperty* Prop : BindProperties(Parent))
		{
			Props.Add(Prop->GetFName(), Prop);
			if (UWidget** Widget = InTree.Find(Prop->GetFName()))
			{
				(*Widget)->Modify();
				(*Widget)->RemoveFromParent();
				Named.Add(Prop->GetFName(), *Widget);
			}
		}
		// 위에서 전부 떼어 놓았으므로 옛 루트를 따로 비울 것이 없다.

		TArray<UPanelWidget*> Stack;
		int32 Placed = 0;
		for (const FString& Raw : Lines)
		{
			FWBLayoutLine Line;
			if (!ParseLayoutLine(Raw, Line))
			{
				continue;
			}

			// 이름이 부모가 받는 것이면 그 위젯, 아니면 종류로 새로 만든다.
			UWidget* Widget = nullptr;
			const FName AsName(*Line.Token);
			if (UWidget** Existing = Named.Find(AsName))
			{
				Widget = *Existing;

				/**
				 * **종류가 바뀌었으면 갈아 끼운다.**
				 *
				 * C++에서 `NoWeaponGroup`을 글자로, `EmptyIndicator`를 글자로 바꿔도 이미 만들어 둔
				 * 위젯 블루프린트에는 예전 종류가 남는다. 그 예전 종류는 대개 빈 `Image`라서 화면에는
				 * **정체불명의 검은 막대와 흰 네모**로 그려진다 — 화면만 봐서는 무엇이 잘못됐는지 모른다.
				 */
				if (FObjectProperty* const* Prop = Props.Find(AsName))
				{
					UClass* Wanted = PickConcreteClass((*Prop)->PropertyClass, Line.Token, Meta(*Prop, TEXT("WBClass")));
					if (Wanted && !Widget->IsA(Wanted))
					{
						Say(FString::Printf(TEXT("%s: '%s' 종류가 %s → %s로 바뀌어 다시 만든다"), *Blueprint->GetName(),
						                    *Line.Token, *Widget->GetClass()->GetName(), *Wanted->GetName()));
						Discard(Tree, Widget);
						Widget = Tree->ConstructWidget<UWidget>(Wanted, AsName);
						if (Widget)
						{
							Widget->SetFlags(RF_Transactional);
							Widget->bIsVariable = true;
							Decorate(Tree, Widget, Line.Token);
							ApplyStyleHints(Widget, *Prop);
						}
						Named.Add(AsName, Widget);
					}
				}
			}
			else if (FObjectProperty* const* NewBind = Props.Find(AsName))
			{
				/**
				 * **C++이 받기로 한 이름인데 에셋에 아직 없다.**
				 *
				 * 이름만으로는 종류를 알 수 없다 — `CompassStrip`이라는 클래스는 세상에 없다. 그래서
				 * 여기서 안 만들어 주면 **명세에 적어 둔 것이 영영 안 생긴다.** 나침반의 눈금과 방위
				 * 글자가 통째로 빠져 있던 것이 이것이고, 화면만 봐서는 그냥 "디자인이 이상하다"로 보인다.
				 *
				 * 종류는 속성이 알고 있다(`WBClass` 힌트가 있으면 그것이 먼저다).
				 */
				if (UClass* Wanted = PickConcreteClass((*NewBind)->PropertyClass, Line.Token, Meta(*NewBind, TEXT("WBClass"))))
				{
					Widget = Tree->ConstructWidget<UWidget>(Wanted, AsName);
					if (Widget)
					{
						Widget->SetFlags(RF_Transactional);
						Widget->bIsVariable = true;
						Decorate(Tree, Widget, Line.Token);
						ApplyStyleHints(Widget, *NewBind);
						Say(FString::Printf(TEXT("%s: '%s'가 없어 %s로 새로 만든다"), *Blueprint->GetName(),
						                    *Line.Token, *Wanted->GetName()));
					}
				}
			}
			else if (UClass* Class = LayoutClassFor(Line.Token))
			{
				Widget = Class->IsChildOf(UUserWidget::StaticClass())
					? Tree->ConstructWidget<UUserWidget>(Class, MakeUniqueObjectName(Tree, Class, FName(*LiteralName(Line))))
					: Tree->ConstructWidget<UWidget>(Class, MakeUniqueObjectName(Tree, Class, FName(*LiteralName(Line))));
				if (Widget)
				{
					Widget->SetFlags(RF_Transactional);
					Widget->bIsVariable = false;
				}
			}
			if (!Widget)
			{
				OutProblems.Add(FString::Printf(TEXT("%s: `%s`를 만들 수 없다(이름도 종류도 아니다)"), *Blueprint->GetName(), *Line.Token));
				continue;
			}

			// 깊이에 맞게 부모를 고른다.
			Stack.SetNum(FMath::Min(Stack.Num(), Line.Indent), EAllowShrinking::No);
			if (Stack.Num() == 0)
			{
				// 첫 줄이 루트다.
				UPanelWidget* AsPanel = Cast<UPanelWidget>(Widget);
				if (!AsPanel)
				{
					OutProblems.Add(FString::Printf(TEXT("%s: 첫 줄(`%s`)은 담을 수 있는 것이어야 한다"), *Blueprint->GetName(), *Line.Token));
					continue;
				}
				Tree->RootWidget = AsPanel;
				Stack.Add(AsPanel);
				++Placed;
				continue;
			}

			UPanelWidget* Into = Stack.Last();
			/**
			 * **배치가 버튼 안에 무엇을 넣으면 자동 이름표를 뺀다.**
			 *
			 * 버튼은 아이를 하나만 담는데 `Decorate`가 이미 이름표(`…_Label`)를 넣어 두었다. 그대로 두면
			 * 배치에 적은 아이가 "이미 차 있음"으로 **조용히 빠지고** 이름표만 남는다 — 부위 고르기의
			 * 그림 단추가 그림 대신 `BROWSE`라는 글자로 떴다.
			 */
			if (Into->IsA<UButton>())
			{
				for (int32 Child = Into->GetChildrenCount() - 1; Child >= 0; --Child)
				{
					UWidget* Existing = Into->GetChildAt(Child);
					if (Existing && Existing != Widget && Existing->GetName().Contains(TEXT("_Label")))
					{
						Discard(Tree, Existing);
					}
				}
			}
			UWidget* ToAttach = WrapLayoutSize(Tree, Widget, Line);
			// 스크롤이 필요하면 한 겹 더.
			if (Line.Flags.Contains(TEXT("scroll")) || Line.Flags.Contains(TEXT("hscroll")))
			{
				UScrollBox* Scroll = NewFramePart<UScrollBox>(Tree, *(Widget->GetName() + TEXT("_Scroll")));
				Scroll->SetOrientation(Line.Flags.Contains(TEXT("hscroll")) ? Orient_Horizontal : Orient_Vertical);
				Scroll->AddChild(ToAttach);
				ToAttach = Scroll;
			}
			if (!Attach(Into, ToAttach, INDEX_NONE))
			{
				OutProblems.Add(FString::Printf(TEXT("%s: `%s`를 `%s` 안에 넣지 못했다"), *Blueprint->GetName(), *Line.Token, *Into->GetName()));
				continue;
			}
			// 크기 상자로 감쌌으면 칸 값은 상자에, 모양은 안쪽 위젯에.
			ApplyLayoutOptions(ToAttach, Line);
			if (ToAttach != Widget)
			{
				ApplyLayoutOptions(Widget, Line, false);
			}
			++Placed;

			if (UPanelWidget* AsPanel = Cast<UPanelWidget>(Widget))
			{
				Stack.Add(AsPanel);
			}
		}

		// 명세에 안 적힌 이름 붙은 위젯은 잃지 않게 루트에 다시 담는다.
		for (const TPair<FName, UWidget*>& Pair : Named)
		{
			if (Pair.Value && !Pair.Value->GetParent() && Tree->RootWidget != Pair.Value)
			{
				if (UPanelWidget* Root = Cast<UPanelWidget>(Tree->RootWidget))
				{
					Attach(Root, Pair.Value, INDEX_NONE);
					OutProblems.Add(FString::Printf(TEXT("%s: `%s`가 명세에 없다 — 루트에 그냥 담았다"), *Blueprint->GetName(), *Pair.Key.ToString()));
				}
			}
		}

		/**
		 * **어디에도 안 붙은 것은 버린다.**
		 *
		 * 명세대로 다 짜고 나면, 예전 틀 조각이나 떼어만 놓고 안 쓴 것이 트리에 남아 있을 수 있다.
		 * 그냥 두면 다음 판에서 같은 이름으로 또 걸려 이름이 겹치고, 화면에는 정체불명의 판으로 뜬다.
		 */
		{
			// 닿는 것도 같은 방법으로 센다 — 트리 소속이 아닌 조각까지 세야 남은 것을 가릴 수 있다.
			TArray<UWidget*> Reachable;
			Gather(Tree->RootWidget, Reachable);
			const TSet<UWidget*> Kept(Reachable);
			TArray<UWidget*> Orphans;
			ForEachObjectWithOuter(Tree, [&Kept, &Orphans, Tree](UObject* Object)
			{
				UWidget* Widget = Cast<UWidget>(Object);
				if (Widget && Widget != Tree->RootWidget && !Kept.Contains(Widget))
				{
					Orphans.AddUnique(Widget);
				}
			}, true);
			for (UWidget* Orphan : Orphans)
			{
				Discard(Tree, Orphan);
			}
			if (Orphans.Num() > 0)
			{
				Say(FString::Printf(TEXT("%s: 안 쓰는 위젯 %d개 치웠다"), *Blueprint->GetName(), Orphans.Num()));
			}
		}

		ApplyUiFont(Blueprint);
		Touch(Blueprint, true);
		return Placed;
	}

	/** 레이아웃 파일이 있는 위젯을 전부 다시 짠다. */
	void LayoutAll(const FString& Prefix)
	{
		TMap<UClass*, UWidgetBlueprint*> Made;
		CollectGenerated(ResolvePrefix(Prefix), Made);
		if (Made.Num() == 0)
		{
			Warn(TEXT("만들어 둔 위젯 블루프린트가 없다 — 먼저 `WB.AutoAll`."));
			return;
		}
		TArray<FString> Problems;
		int32 Done = 0;
		for (const TPair<UClass*, UWidgetBlueprint*>& Pair : Made)
		{
			const FString File = FindLayoutFile(Pair.Key);
			if (File.IsEmpty())
			{
				continue;
			}
			if (ApplyLayoutFile(Pair.Value, File, Problems) >= 0)
			{
				++Done;
				Say(FString::Printf(TEXT("%s ← %s"), *Pair.Value->GetName(), *FPaths::GetCleanFilename(File)));
			}
		}
		if (Done == 0)
		{
			Warn(FString::Printf(TEXT("레이아웃 파일이 없다. %s 에 `<부모 클래스>.layout`을 두면 그대로 짠다."),
			                     *(FPaths::ProjectConfigDir() / TEXT("UI"))));
		}
		for (const FString& Problem : Problems)
		{
			Warn(TEXT("  ") + Problem);
		}
		LinkAndSave(Made, TEXT("레이아웃"));
	}

	/** 만든 · 고친 위젯 블루프린트를 컴파일하고, 줄 클래스 · 프로젝트 설정을 잇고, 저장한다. */
	void LinkAndSave(const TMap<UClass*, UWidgetBlueprint*>& Made, const TCHAR* Title)
	{
		for (const TPair<UClass*, UWidgetBlueprint*>& Pair : Made)
		{
			FKismetEditorUtilities::CompileBlueprint(Pair.Value);
		}

		auto Candidate = [&Made](UClass* Base) -> UClass*
		{
			UClass* Child = nullptr;
			for (const TPair<UClass*, UWidgetBlueprint*>& Pair : Made)
			{
				if (!Pair.Value->GeneratedClass || !Pair.Key->IsChildOf(Base))
				{
					continue;
				}
				if (Pair.Key == Base)
				{
					return Pair.Value->GeneratedClass;
				}
				Child = Child ? Child : Pair.Value->GeneratedClass.Get();
			}
			return Child;
		};

		// 줄 · 조각 클래스(Class Defaults의 TSubclassOf)가 비었거나 C++ 추상 부모면 만든 WBP로.
		int32 Linked = 0;
		for (const TPair<UClass*, UWidgetBlueprint*>& Pair : Made)
		{
			UObject* Defaults = Pair.Value->GeneratedClass ? Pair.Value->GeneratedClass->GetDefaultObject() : nullptr;
			if (!Defaults)
			{
				continue;
			}
			bool bChanged = false;
			for (TFieldIterator<FClassProperty> It(Pair.Value->GeneratedClass); It; ++It)
			{
				if (!It->HasAnyPropertyFlags(CPF_Edit))
				{
					continue;
				}
				const UClass* Value = Cast<UClass>(It->GetObjectPropertyValue_InContainer(Defaults));
				if (Value && !Value->HasAnyClassFlags(CLASS_Abstract) && IsValid(Value))
				{
					continue;
				}
				if (UClass* Pick = Candidate(It->MetaClass))
				{
					Defaults->Modify();
					It->SetObjectPropertyValue_InContainer(Defaults, Pick);
					bChanged = true;
					++Linked;
					Say(FString::Printf(TEXT("  %s.%s = %s"), *Pair.Value->GetName(), *It->GetName(), *Pick->GetName()));
				}
			}
			if (bChanged)
			{
				Touch(Pair.Value, false);
			}
		}

		/**
		 * **화면 안에 박아 넣은 조각도 고친다.**
		 *
		 * `WBFill`로 넣은 조각(인벤토리 · 교전 띠 …)은 넣던 **그 순간의 클래스 기본값을 복사해서** 트리에
		 * 저장된다. 그래서 위에서 기본값을 이어 줘도 이미 박혀 있는 조각은 빈 값을 그대로 물고 있다 —
		 * `WB.AutoAll`을 몇 번 돌려도 화면에 `줄 클래스가 비어 있다`가 사라지지 않던 이유가 이것이다.
		 */
		int32 Embedded = 0;
		for (const TPair<UClass*, UWidgetBlueprint*>& Pair : Made)
		{
			UWidgetTree* Tree = Pair.Value->WidgetTree;
			if (!Tree)
			{
				continue;
			}
			TArray<UWidget*> All;
			Tree->GetAllWidgets(All);
			bool bChanged = false;
			for (UWidget* Widget : All)
			{
				UUserWidget* Child = Cast<UUserWidget>(Widget);
				UObject* ChildDefaults = Child ? Child->GetClass()->GetDefaultObject() : nullptr;
				if (!ChildDefaults)
				{
					continue;
				}
				for (TFieldIterator<FClassProperty> It(Child->GetClass()); It; ++It)
				{
					if (!It->HasAnyPropertyFlags(CPF_Edit))
					{
						continue;
					}
					const UClass* Value = Cast<UClass>(It->GetObjectPropertyValue_InContainer(Child));
					if (Value && !Value->HasAnyClassFlags(CLASS_Abstract) && IsValid(Value))
					{
						continue;
					}
					UClass* FromDefault = Cast<UClass>(It->GetObjectPropertyValue_InContainer(ChildDefaults));
					if (!FromDefault || FromDefault->HasAnyClassFlags(CLASS_Abstract))
					{
						continue;
					}
					Child->Modify();
					It->SetObjectPropertyValue_InContainer(Child, FromDefault);
					bChanged = true;
					++Embedded;
					Say(FString::Printf(TEXT("  %s 안의 %s.%s = %s"), *Pair.Value->GetName(), *Child->GetName(),
					                    *It->GetName(), *FromDefault->GetName()));
				}
			}
			if (bChanged)
			{
				Touch(Pair.Value, false);
			}
		}
		Linked += Embedded;

		// 프로젝트 설정(Developer Settings)의 위젯 칸 중 비어 있고, MetaClass가 만든 WBP의 부모와 정확히 같은 것.
		int32 SettingsLinked = 0;
		for (TObjectIterator<UClass> It; It; ++It)
		{
			if (!It->IsChildOf(UDeveloperSettings::StaticClass()) || It->HasAnyClassFlags(CLASS_Abstract))
			{
				continue;
			}
			UObject* Settings = It->GetDefaultObject();
			bool bChanged = false;
			for (TFieldIterator<FStructProperty> PropIt(*It); PropIt; ++PropIt)
			{
				if (PropIt->Struct != TBaseStructure<FSoftClassPath>::Get() || !PropIt->HasMetaData(TEXT("MetaClass")))
				{
					continue;
				}
				FSoftClassPath* Path = PropIt->ContainerPtrToValuePtr<FSoftClassPath>(Settings);
				// 비었거나, 가리키던 에셋이 사라졌으면(폴더를 옮기거나 지운 뒤) 다시 잇는다. 살아 있는 값은 그대로 둔다.
				if (!Path->IsNull() && Path->TryLoadClass<UUserWidget>() != nullptr)
				{
					continue;
				}
				const UClass* Meta = FindObject<UClass>(nullptr, *PropIt->GetMetaData(TEXT("MetaClass")));
				UWidgetBlueprint* const* Exact = Meta ? Made.Find(const_cast<UClass*>(Meta)) : nullptr;
				if (Exact && (*Exact)->GeneratedClass)
				{
					*Path = FSoftClassPath((*Exact)->GeneratedClass);
					bChanged = true;
					++SettingsLinked;
					Say(FString::Printf(TEXT("  설정 %s.%s = %s"), *It->GetName(), *PropIt->GetName(), *(*Exact)->GetName()));
				}
			}
			if (bChanged)
			{
				Settings->TryUpdateDefaultConfigFile();
			}
		}

		TArray<UPackage*> Packages;
		for (const TPair<UClass*, UWidgetBlueprint*>& Pair : Made)
		{
			Packages.Add(Pair.Value->GetOutermost());
		}
		UEditorLoadingAndSavingUtils::SavePackages(Packages, true);
		Say(FString::Printf(TEXT("==== %s 끝: 위젯 블루프린트 %d개 · 줄/조각 연결 %d · 프로젝트 설정 %d. 모양은 자리 표시용이다 — 디자이너에서 다듬을 것."),
		                    Title, Made.Num(), Linked, SettingsLinked));
	}

	/** 접두어로 시작하는 C++ 위젯 부모 전부를 위젯 블루프린트로 만들고, 줄 클래스 · 프로젝트 설정까지 잇는다. */
	void AutoAll(const FString& Prefix, const FString& Folder)
	{
		TArray<UClass*> Parents;
		for (TObjectIterator<UClass> It; It; ++It)
		{
			UClass* Class = *It;
			if (Class->HasAnyClassFlags(CLASS_Native) && Class->IsChildOf(UUserWidget::StaticClass()) && Class->GetName().StartsWith(Prefix)
				&& !Class->HasAnyClassFlags(CLASS_Deprecated | CLASS_NewerVersionExists) && BindProperties(Class).Num() > 0)
			{
				Parents.Add(Class);
			}
		}
		Parents.Sort([](const UClass& A, const UClass& B) { return A.GetName() < B.GetName(); });

		TMap<UClass*, UWidgetBlueprint*> Made;
		for (UClass* Parent : Parents)
		{
			// 이미 그 부모로 만든 위젯 블루프린트가 있으면 그것을 쓴다(폴더가 달라도).
			if (UClass* Existing = FindWidgetBlueprintClassFor(Parent); Existing && Existing->ClassGeneratedBy)
			{
				if (UWidgetBlueprint* Blueprint = Cast<UWidgetBlueprint>(Existing->ClassGeneratedBy))
				{
					if (Blueprint->ParentClass == Parent)
					{
						Made.Add(Parent, Blueprint);
						continue;
					}
				}
			}
			FString Name = Parent->GetName();
			Name.RemoveFromStart(Prefix);
			Name.RemoveFromEnd(TEXT("Widget"));
			if (UWidgetBlueprint* Blueprint = Create(TEXT("WBP_") + Name, Parent, Folder))
			{
				Made.Add(Parent, Blueprint);
			}
		}
		/**
		 * **명세가 있으면 명세대로 짠다.**
		 *
		 * 예전에는 이 명령이 힌트로만 짰다. 그래서 `Config/UI/*.layout`을 아무리 고쳐 놓아도
		 * `WB.AutoAll`만 돌린 사람 눈에는 **화면이 하나도 안 바뀌었다** — 배치를 바꾸려면 다른 명령을
		 * 하나 더 알아야 한다는 것을, 화면 어디에도 안 적혀 있는 채로.
		 */
		TArray<FString> Problems;
		TSet<UWidgetBlueprint*> FromSpecSet;
		for (const TPair<UClass*, UWidgetBlueprint*>& Pair : Made)
		{
			const FString File = FindLayoutFile(Pair.Key);
			if (!File.IsEmpty() && ApplyLayoutFile(Pair.Value, File, Problems) >= 0)
			{
				FromSpecSet.Add(Pair.Value);
			}
		}
		// 두 번 짠다. 첫 번째에서 못 넣은 조각(다른 WBP를 담는 자리)이 두 번째에 들어간다.
		for (int32 Pass = 0; Pass < 2; ++Pass)
		{
			for (const TPair<UClass*, UWidgetBlueprint*>& Pair : Made)
			{
				Scaffold(Pair.Value, Pass == 0, FromSpecSet.Contains(Pair.Value));
			}
		}
		for (const FString& Problem : Problems)
		{
			Warn(TEXT("  ") + Problem);
		}
		Say(FString::Printf(TEXT("명세 %d개 · 힌트 %d개"), FromSpecSet.Num(), Made.Num() - FromSpecSet.Num()));
		LinkAndSave(Made, TEXT("자동 제작"));
	}

	/**
	 * **C++을 고친 뒤 한 번.** 이미 있는 위젯 블루프린트를 훑어 부모가 새로 받게 된 위젯을 넣고, 종류가 바뀐 위젯을 바꿔 끼우고,
	 * 줄 클래스 · 프로젝트 설정을 다시 잇고 저장한다. 디자이너에서 손댄 배치 · 모양은 건드리지 않는다.
	 */
	void AutoUpdateAll(const FString& Prefix)
	{
		TMap<UClass*, UWidgetBlueprint*> Found;
		CollectGenerated(Prefix, Found);
		TMap<UClass*, UWidgetBlueprint*> Made;
		int32 Retyped = 0;
		TArray<FString> Unused;

		for (const TPair<UClass*, UWidgetBlueprint*>& Pair : Found)
		{
			UClass* Parent = Pair.Key;
			UWidgetBlueprint* Blueprint = Pair.Value;
			const TArray<FObjectProperty*> Binds = BindProperties(Parent);

			// 이름은 같은데 종류가 달라진 위젯은 바꿔 끼운다(안 그러면 컴파일이 막힌다).
			for (FObjectProperty* Prop : Binds)
			{
				UWidget* Widget = Blueprint->WidgetTree->FindWidget(Prop->GetFName());
				if (Widget && !Widget->IsA(Prop->PropertyClass))
				{
					const FScopedTransaction Transaction(LOCTEXT("Retype", "Widget Builder: Retype"));
					Blueprint->Modify();
					Blueprint->WidgetTree->Modify();
					Say(FString::Printf(TEXT("%s: '%s' 종류가 %s → %s로 바뀌어 다시 만든다"), *Blueprint->GetName(), *Prop->GetName(),
					                    *Widget->GetClass()->GetName(), *Prop->PropertyClass->GetName()));
					Discard(Blueprint->WidgetTree, Widget);
					++Retyped;
				}
			}

			// 부모가 더 이상 받지 않는(C++에서 지운) 이름은 알려만 준다 — 디자이너가 쓰고 있을 수 있다.
			TSet<FName> BindNames;
			for (const FObjectProperty* Prop : Binds)
			{
				BindNames.Add(Prop->GetFName());
			}
			TArray<UWidget*> All;
			Blueprint->WidgetTree->GetAllWidgets(All);
			for (const UWidget* Widget : All)
			{
				if (Widget->bIsVariable && Widget->GetName().StartsWith(TEXT("Auto_")) == false && !BindNames.Contains(Widget->GetFName())
					&& FindFProperty<FProperty>(Parent, Widget->GetFName()) != nullptr)
				{
					Unused.Add(FString::Printf(TEXT("%s.%s"), *Blueprint->GetName(), *Widget->GetName()));
				}
			}
			Made.Add(Parent, Blueprint);
		}

		if (Made.Num() == 0)
		{
			Warn(FString::Printf(TEXT("'%s'로 시작하는 C++ 부모의 위젯 블루프린트가 없다 — 먼저 `WB.AutoAll`."), *Prefix));
			return;
		}
		for (int32 Pass = 0; Pass < 2; ++Pass)
		{
			for (const TPair<UClass*, UWidgetBlueprint*>& Pair : Made)
			{
				// 명세가 있는 창은 명세가 배치의 주인이다 — 자동 틀을 짓지 않는다(`Scaffold`의 bSpecLaidOut).
				Scaffold(Pair.Value, Pass == 0, !FindLayoutFile(Pair.Key).IsEmpty());
			}
		}
		if (Retyped > 0)
		{
			Say(FString::Printf(TEXT("종류가 바뀐 위젯 %d개를 다시 만들었다."), Retyped));
		}
		for (const FString& Each : Unused)
		{
			Say(FString::Printf(TEXT("  더 이상 쓰이지 않는 이름: %s (지우려면 WB.Use + WB.Remove)"), *Each));
		}
		LinkAndSave(Made, TEXT("자동 업데이트"));
	}

	/**
	 * **배치 규칙이 바뀌었을 때 다시 짠다.** 위젯을 지우지 않는다 — 이름 붙은 위젯과 디자이너가 넣은 위젯은 떼어 두었다가,
	 * 틀(`Auto…`)만 버리고 새 틀에 다시 넣는다. 그래서 명령 한 번이면 새 규칙이 기존 에셋에도 들어간다.
	 */
	int32 Relayout(UWidgetBlueprint* Blueprint, bool bQuiet = false)
	{
		UClass* Parent = Blueprint->ParentClass;
		UWidgetTree* Tree = Blueprint->WidgetTree;
		UPanelWidget* RootPanel = Cast<UPanelWidget>(Tree->RootWidget);
		if (!Parent || !RootPanel)
		{
			return 0;
		}

		// **루트 종류가 틀렸으면 루트부터 바꾼다.** 예전에 만든 위젯은 전부 캔버스 루트라, 목록 줄이 겹쳐 쌓인다.
		// 배치를 다시 짜면서 이것을 안 고치면 겹침은 영영 남는다.
		if (UClass* WantedRoot = PickRootClass(Parent); WantedRoot && RootPanel->GetClass() != WantedRoot)
		{
			Blueprint->Modify();
			Tree->Modify();
			// 아래 단계가 자식을 전부 떼어 내므로, 여기서는 빈 루트를 갈아 끼우기만 하면 된다.
			while (RootPanel->GetChildrenCount() > 0)
			{
				if (UWidget* Child = RootPanel->GetChildAt(0))
				{
					Child->RemoveFromParent();
					OrphanedByRootSwap.Add(Child);
				}
			}
			Discard(Tree, RootPanel);
			UWidget* NewRoot = Tree->ConstructWidget<UWidget>(WantedRoot, TEXT("Root"));
			NewRoot->SetFlags(RF_Transactional);
			NewRoot->bIsVariable = false;
			Tree->RootWidget = NewRoot;
			RootPanel = Cast<UPanelWidget>(NewRoot);
			if (!RootPanel)
			{
				return 0;
			}
		}
		const FScopedTransaction Transaction(LOCTEXT("Relayout", "Widget Builder: Relayout"));
		Blueprint->Modify();
		Tree->Modify();

		// 1. 이름 붙은 위젯(부모 C++이 받는 것)을 떼어 둔다.
		const TArray<FObjectProperty*> Binds = BindProperties(Parent);
		TArray<TPair<FObjectProperty*, UWidget*>> Saved;
		for (FObjectProperty* Prop : Binds)
		{
			UWidget* Widget = Tree->FindWidget(Prop->GetFName());
			if (!Widget)
			{
				// 루트를 갈아 끼우면서 트리 밖으로 나간 것도 찾는다.
				for (UWidget* Orphan : OrphanedByRootSwap)
				{
					if (Orphan && Orphan->GetFName() == Prop->GetFName())
					{
						Widget = Orphan;
						break;
					}
				}
			}
			if (Widget)
			{
				Widget->Modify();
				Widget->RemoveFromParent();
				Saved.Emplace(Prop, Widget);
			}
		}
		OrphanedByRootSwap.Reset();

		// 2. 디자이너가 손수 넣은 위젯(이름이 `Auto…`가 아닌 것)도 떼어 둔다. 그 아래는 통째로 따라온다.
		TArray<UWidget*> Extras;
		TFunction<void(UPanelWidget*)> Collect = [&Collect, &Extras](UPanelWidget* Panel)
		{
			TArray<UWidget*> Children;
			for (int32 Index = 0; Index < Panel->GetChildrenCount(); ++Index)
			{
				Children.Add(Panel->GetChildAt(Index));
			}
			for (UWidget* Child : Children)
			{
				if (!Child)
				{
					continue;
				}
				if (!Child->GetName().StartsWith(TEXT("Auto")))
				{
					Child->Modify();
					Child->RemoveFromParent();
					Extras.Add(Child);
					continue;
				}
				if (UPanelWidget* ChildPanel = Cast<UPanelWidget>(Child))
				{
					Collect(ChildPanel);
				}
			}
		};
		Collect(RootPanel);

		// 3. 남은 틀은 버린다.
		while (RootPanel->GetChildrenCount() > 0)
		{
			Discard(Tree, RootPanel->GetChildAt(0));
		}

		// 4. 새 틀에 다시 넣는다.
		FAutoFrame Frame = BuildFrame(Blueprint, RootPanel, Parent);
		int32 Placed = 0;
		for (const TPair<FObjectProperty*, UWidget*>& Pair : Saved)
		{
			if (PlaceBound(Blueprint, Frame, RootPanel, Pair.Key, Pair.Value, Saved))
			{
				++Placed;
			}
		}
		for (UWidget* Extra : Extras)
		{
			AddToBox(Frame.Body, Extra, false);
		}
		ApplyUiFont(Blueprint);
		Restyle(Blueprint);
		Touch(Blueprint, true);
		if (!bQuiet)
		{
			Say(FString::Printf(TEXT("%s: 배치를 다시 짰다 — 위젯 %d개%s"), *Blueprint->GetName(), Placed,
			                    Extras.Num() > 0 ? *FString::Printf(TEXT(" · 디자이너 위젯 %d개는 본문에 그대로"), Extras.Num()) : TEXT("")));
		}
		return Placed;
	}

	/** 접두어로 시작하는 C++ 부모의 위젯 블루프린트 전부를 다시 짠다(빠진 위젯도 채운다). */
	/**
	 * **위젯 하나를 그려 PNG로 떨군다.**
	 *
	 * 게임을 켜지 않는다 — 에디터 월드에 위젯을 하나 만들어 Slate로 뽑고, 그것을 렌더 타깃에 두 번
	 * 그린다(한 번은 배치를 잡고, 한 번은 그 배치로 그린다). 한 번만 그리면 첫 프레임의 빈 배치가
	 * 그대로 찍힌다.
	 *
	 * @return 떨군 파일 경로. 실패하면 빈 문자열.
	 */
	/**
	 * **찍을 때 까는 바탕색.** 우리 판이 거의 검정이라 검은 바탕에 깔면
	 * "검은 판이 있다"와 "아무것도 없다"가 똑같이 보인다. 조금 밝은 회색이라야 구분이 된다.
	 */
	const FLinearColor GShotBackground(0.055f, 0.058f, 0.061f, 1.f);

	FString ShotOne(UWidgetBlueprint* Blueprint, FVector2D Size)
	{
		UClass* Generated = Blueprint ? Blueprint->GeneratedClass : nullptr;
		UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
		if (!Generated || !World)
		{
			return FString();
		}
		Size.X = FMath::Clamp(Size.X, 64.f, 3840.f);
		Size.Y = FMath::Clamp(Size.Y, 64.f, 2160.f);

		// 어느 위젯에서 멈췄는지 알 수 있게 **그리기 전에** 남긴다 — 하나가 죽으면 그 다음은 안 나온다.
		UE_LOG(LogTemp, Display, TEXT("WB.Shot: %s"), *Blueprint->GetName());

		UUserWidget* Widget = CreateWidget<UUserWidget>(World, Generated);
		if (!Widget)
		{
			return FString();
		}
		/**
		 * **찍기 전에 가짜 내용을 채워 달라고 부탁한다.**
		 *
		 * 화면의 글자는 거의 전부 게임이 돌면서 채운다. 그래서 게임 없이 찍으면 선과 띠만 남은
		 * 빈 화면이 나오고, **글자가 넘치는지 · 겹치는지 · 잘리는지**를 볼 수가 없다 —
		 * 위젯에서 제일 자주 깨지는 것이 정작 그것이다.
		 *
		 * 게임 모듈을 모르는 채로 물어본다(`FillPreviewData`라는 이름의 함수가 있으면 부른다).
		 * 없으면 그냥 지나간다 — 이 플러그인은 폴더째 다른 프로젝트로 옮겨 갈 수 있어야 한다.
		 */
		if (UFunction* Fill = Widget->FindFunction(TEXT("FillPreviewData")))
		{
			if (Fill->NumParms == 0)
			{
				Widget->ProcessEvent(Fill, nullptr);
			}
		}

		/**
		 * **그릴 글자를 미리 한 번 재 둔다.**
		 *
		 * 글리프는 처음 쓰일 때 아틀라스에 들어가는데, **그리는 도중에 들어간 글리프는 그 그림에
		 * 못 쓴다** — 텍스처가 아직 GPU에 없기 때문이다. 그래서 판과 선은 나오는데 글자만 통째로
		 * 빠졌다(위젯 값은 멀쩡했다: 크기 88, 흰색, 글도 들어 있음).
		 *
		 * 재기(`Measure`)만 해도 글리프가 아틀라스에 들어간다. 그릴 글자를 먼저 전부 재 두면
		 * 그릴 때는 이미 있는 것을 가져다 쓰기만 하면 된다.
		 */
		if (FSlateApplication::IsInitialized() && Widget->WidgetTree)
		{
			const TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
			Widget->WidgetTree->ForEachWidget([&Measure](UWidget* Each)
			{
				if (const UTextBlock* Text = Cast<UTextBlock>(Each))
				{
					const FString Body = Text->GetText().ToString();
					if (!Body.IsEmpty())
					{
						Measure->Measure(Body, Text->GetFont());
					}
				}
			});
		}

		TSharedRef<SWidget> Slate = Widget->TakeWidget();

		/**
		 * **화면 한 장을 통째로 찍는다. 위젯만 오려 내지 않는다.**
		 *
		 * 예전에는 위젯을 그림 크기에 꽉 채워 그렸다. 그러면 오른쪽 아래에 붙는 탄약 칸이 화면을
		 * 가득 채운 그림으로 나오고, **화면에서 얼마나 큰지 · 어디 있는지 · 다른 것과 겹치는지**를
		 * 알 수가 없다 — 진단하려고 찍는 그림인데 정작 진단에 필요한 것이 안 보인다.
		 *
		 * 1920×1080 판을 깔고 그 위에 **원래 붙을 자리**(`WBAnchor` · `WBPos` · `WBSize` · `WBAlign`)에
		 * 얹는다. 그래야 그림 한 장이 곧 실제 화면이 된다.
		 */
		/**
		 * **레이아웃 파일이 있으면 그 파일이 곧 화면이다.**
		 *
		 * 자리는 두 군데에 적힌다 — 클래스의 `WBAnchor`/`WBSize` 힌트와 `Config/UI/*.layout` 규격.
		 * 규격이 있으면 **트리를 짤 때 힌트는 무시된다**(`bHasSpec`). 그런데 이 그림만은 힌트를
		 * 읽고 있어서, 전체 화면으로 다시 짠 화면이 `980x560` 짜리 가운데 상자로 찍혔다 —
		 * 에디터에서 여는 위젯과 **완전히 다른 그림**이 나왔고, 그림을 보고 고치면 엉뚱한 데를 고쳤다.
		 *
		 * 규격이 있으면 화면을 꽉 채운다. 규격의 `@TopCenter pos(0,40)` 같은 말은 **1920x1080 화면**을
		 * 기준으로 쓴 것이라, 그보다 작은 판에 얹으면 그 말들이 전부 어긋난다.
		 */
		const bool bHasSpec = !FindLayoutFile(Blueprint->ParentClass).IsEmpty();

		/**
		 * **목록 한 줄은 화면을 채우면 안 된다.**
		 *
		 * 줄 위젯(`CBPartStepperWidget` 같은)은 원래 목록 안에 들어가는 조각이라, 화면 크기로 늘려
		 * 찍으면 실제로 보일 모습과 전혀 다르다. `WBShot="320,240"`으로 **찍을 때의 크기**를 적어 둔다.
		 */
		const TArray<float> ShotNumbers = Numbers(Meta(Blueprint->ParentClass, TEXT("WBShot")));
		const bool bShotSize = ShotNumbers.Num() == 2 && ShotNumbers[0] > 0.f && ShotNumbers[1] > 0.f;

		FString AnchorText = Meta(Blueprint->ParentClass, TEXT("WBAnchor"));
		FString PosText = Meta(Blueprint->ParentClass, TEXT("WBPos"));
		FString SizeText = Meta(Blueprint->ParentClass, TEXT("WBSize"));
		FString AlignText = Meta(Blueprint->ParentClass, TEXT("WBAlign"));
		if (bShotSize)
		{
			AnchorText = TEXT("Center");
			PosText = TEXT("0,0");
			SizeText = FString::Printf(TEXT("%g,%g"), ShotNumbers[0], ShotNumbers[1]);
			AlignText = TEXT("0.5,0.5");
		}
		else if (bHasSpec || AnchorText.IsEmpty())
		{
			// 규격이 있거나 자리를 안 적었으면 **화면 전체**다 — `AddToViewport`이 하는 것과 같다.
			AnchorText = TEXT("Fill");
			PosText.Reset();
			SizeText.Reset();
			AlignText.Reset();
		}

		FAnchors Anchors(0.5f, 0.5f, 0.5f, 0.5f);
		const TArray<float> AnchorNumbers = Numbers(AnchorText);
		if (!AnchorPreset(AnchorText, Anchors) && AnchorNumbers.Num() == 2)
		{
			Anchors = FAnchors(AnchorNumbers[0], AnchorNumbers[1]);
		}
		else if (AnchorNumbers.Num() == 4)
		{
			Anchors = FAnchors(AnchorNumbers[0], AnchorNumbers[1], AnchorNumbers[2], AnchorNumbers[3]);
		}

		const TArray<float> PosNumbers = Numbers(PosText);
		const TArray<float> SizeNumbers = Numbers(SizeText);
		const TArray<float> AlignNumbers = Numbers(AlignText);

		const FVector2D Spot(PosNumbers.Num() == 2 ? PosNumbers[0] : 0.f,
		                     PosNumbers.Num() == 2 ? PosNumbers[1] : 0.f);
		// 크기를 안 적었으면 0으로 두고 자기 크기대로 그리게 한다(`AutoSize`).
		const FVector2D Extent(SizeNumbers.Num() == 2 ? SizeNumbers[0] : 0.f,
		                       SizeNumbers.Num() == 2 ? SizeNumbers[1] : 0.f);
		// 정렬을 안 적었으면 앵커를 따라간다 — 오른쪽에 붙는 것은 오른쪽 끝을 기준으로.
		const FVector2D Alignment = AlignNumbers.Num() == 2
			? FVector2D(AlignNumbers[0], AlignNumbers[1])
			: FVector2D(Anchors.Minimum.X, Anchors.Minimum.Y);

		const bool bFill = !FMath::IsNearlyEqual(Anchors.Minimum.X, Anchors.Maximum.X)
			|| !FMath::IsNearlyEqual(Anchors.Minimum.Y, Anchors.Maximum.Y);
		const bool bAutoSize = !bFill && Extent.IsNearlyZero();

		TSharedRef<SConstraintCanvas> Screen = SNew(SConstraintCanvas);
		Screen->AddSlot()
			.Anchors(Anchors)
			.Offset(bFill ? FMargin(Spot.X, Spot.Y, Spot.X, Spot.Y)
			              : FMargin(Spot.X, Spot.Y, Extent.X, Extent.Y))
			.Alignment(Alignment)
			.AutoSize(bAutoSize)
			[
				Slate
			];
		Slate = Screen;
		/**
		 * **등장 연출을 건너뛴다.**
		 *
		 * 위젯은 투명도 0에서 시작해 뜨는 동안 올라온다. 여기서는 시간이 안 흐르므로 그대로 두면
		 * **0인 채로 찍힌다** — 그려 놓고 아무것도 없는 그림만 나온다.
		 */
		Widget->SetRenderOpacity(1.f);

		FWidgetRenderer Renderer(true);
		Renderer.SetIsPrepassNeeded(true);
		UTextureRenderTarget2D* Target = FWidgetRenderer::CreateTargetFor(Size, TF_Bilinear, true);
		if (!Target)
		{
			return FString();
		}

		/**
		 * **찍기 전에 그림판을 직접 지운다.**
		 *
		 * `WB.ShotAll`로 여러 장을 이어 찍으면 **앞서 찍은 화면이 밑에 남은 채** 다음 화면이 그 위에
		 * 겹쳐 나왔다 — 출격 화면 한가운데에 메인 메뉴가, 병사 설정에 커스텀 허브가 겹친 사진이 그것이다.
		 * 위젯이 잘못 만들어진 것이 아니라 **사진이 잘못 찍힌 것**이라, 그 사진을 보고 고치면
		 * 멀쩡한 화면을 고치게 된다.
		 *
		 * `FWidgetRenderer`는 원래 판을 지우고 그린다(`bClearTarget` 기본 참). 다만 그 지우기는
		 * **렌더 스레드로 넘겨져** 실행되고, 그림판은 한 장마다 새로 만들어 아무도 안 잡고 있다 —
		 * 그 사이에 GC가 걷어 가면 RHI가 같은 텍스처를 다음 장에 다시 내준다. 여기서 게임 스레드로
		 * 한 번 더 확실히 지우고, 찍는 동안 그림판을 뿌리에 걸어 GC가 못 가져가게 한다.
		 *
		 * 화면 대부분이 투명한 전체 화면 위젯이라 남은 것이 그대로 드러난다 — 작은 판만 찍던
		 * 예전에는 안 보이던 문제다.
		 */
		/**
		 * **회색을 먼저 깔고 그 위에 그린다.**
		 *
		 * 투명하게 지워 두고 나중에 "알파가 0인 픽셀은 회색으로" 바꾸면 **글자가 통째로 사라진다.**
		 * 슬레이트는 글자를 알파로 그리는데, 최종색 렌더 타깃에서 그 알파가 0으로 돌아오는 픽셀이
		 * 있어서 그 자리를 회색으로 덮어 버리기 때문이다 — 판과 선(불투명 브러시)만 남고 글자만
		 * 없는 그림이 나오던 것이 이것이다.
		 *
		 * 처음부터 불투명한 회색으로 지워 두면 그 위에 뭐가 그려지든 그대로 남는다. 알파를 보고
		 * 판단할 일 자체가 없어진다.
		 */
		Target->AddToRoot();
		Target->ClearColor = GShotBackground;
		UKismetRenderingLibrary::ClearRenderTarget2D(World, Target, GShotBackground);

		/**
		 * **글자는 세 번 그려야 나온다.**
		 *
		 * 슬레이트는 글자를 아틀라스(글리프를 모아 둔 큰 텍스처)에서 퍼다 그린다. 처음 보는 글자는
		 * **그리는 순간에 아틀라스에 들어가고, 그 텍스처가 GPU로 올라가는 것은 그 다음**이다.
		 * 그래서 한 번만 그리면 판과 선은 나오는데 **글자만 통째로 빈다** — 줄은 네 개 생기고
		 * 고른 표시도 맞는데 글자만 없던 사진이 그것이다.
		 *
		 * 한 번 그려 글자를 아틀라스에 올리고, 아틀라스를 GPU로 넘기고, 다시 그린다.
		 * 자리를 재는 것(프리패스)도 같이 해결되므로 세 번째에는 제대로 앉은 글자가 나온다.
		 */
		Renderer.DrawWidget(Target, Slate, 1.f, Size, 0.f);
		FlushRenderingCommands();
		if (FSlateApplication::IsInitialized())
		{
			/**
			 * **슬레이트를 한 바퀴 돌린다.**
			 *
			 * 글리프는 그릴 때 아틀라스(글리프를 모아 둔 텍스처)에 들어가지만, **그 텍스처가 실제로
			 * GPU에 올라가는 것은 슬레이트가 한 바퀴 돌 때**다. 렌더 명령만 비워서는 안 올라간다 —
			 * 그래서 판과 선은 나오는데 글자만 통째로 빠졌다. 위젯 값은 멀쩡했다(크기 88, 흰색, 글도 들어 있음).
			 *
			 * 무겁지만 이건 에디터 도구다. 한 번 찍는 데 한 바퀴면 충분히 싸다.
			 */
			FSlateApplication::Get().Tick();
			FSlateApplication::Get().GetRenderer()->FlushCommands();
		}
		Renderer.DrawWidget(Target, Slate, 1.f, Size, 0.f);
		FlushRenderingCommands();
		if (FSlateApplication::IsInitialized())
		{
			FSlateApplication::Get().GetRenderer()->FlushCommands();
		}
		Renderer.DrawWidget(Target, Slate, 1.f, Size, 0.f);
		FlushRenderingCommands();
		ON_SCOPE_EXIT
		{
			Target->RemoveFromRoot();
		};

		FTextureRenderTargetResource* Resource = Target->GameThread_GetRenderTargetResource();
		TArray<FColor> Pixels;
		if (!Resource || !Resource->ReadPixels(Pixels))
		{
			return FString();
		}
		/**
		 * **알파만 채운다. 색은 안 건드린다.**
		 *
		 * 바탕은 이미 회색으로 깔아 두었다 — 여기서 알파를 보고 색을 갈아 치우면 글자를 지운다.
		 * PNG가 투명해지지 않게 알파만 불투명으로 세운다.
		 */
		for (FColor& Pixel : Pixels)
		{
			Pixel.A = 255;
		}

		TArray64<uint8> Png;
		FImageUtils::PNGCompressImageArray(static_cast<int32>(Size.X), static_cast<int32>(Size.Y), Pixels, Png);
		const FString Path = FPaths::ProjectSavedDir() / TEXT("WidgetShots") / (Blueprint->GetName() + TEXT(".png"));
		if (!FFileHelper::SaveArrayToFile(Png, *Path))
		{
			return FString();
		}
		return Path;
	}

	// ================================================================ 이미지 한 벌 입히기

	/**
	 * **어느 그림이 어디에 붙는지.** 파일 이름으로 정한다.
	 *
	 * 에셋 팩마다 이름이 제각각이라(`btn_normal` · `Button_Up` · `panel_9slice`) 한 낱말만 보면
	 * 거의 안 맞는다. 자리마다 흔한 이름을 여럿 적어 두고 **먼저 맞는 것**을 쓴다.
	 *
	 * 순서가 중요하다 — `bar_bg`는 `bar`보다 먼저 봐야 한다. 안 그러면 막대 바탕이 채움으로 들어간다.
	 */
	struct FWBSkinRole
	{
		const TCHAR* Property;
		const TCHAR* Words;
		bool bHorizontal;
	};

	const FWBSkinRole* SkinRoles(int32& OutCount)
	{
		static const FWBSkinRole Roles[] = {
			{ TEXT("SurfaceHot"),     TEXT("hover,hovered,hot,over,highlight,selected,focus"), false },
			{ TEXT("SurfacePressed"), TEXT("pressed,press,down,active,click"),                 false },
			{ TEXT("BarTrack"),       TEXT("bar_bg,barbg,barback,bar_back,track,progress_bg,slider_bg,gauge_bg,empty"), true },
			{ TEXT("BarFill"),        TEXT("bar_fill,barfill,fill,progress,gauge,bar"),        true },
			{ TEXT("CheckOn"),        TEXT("check_on,checked,check_true,tick,toggle_on"),      false },
			{ TEXT("CheckOff"),       TEXT("check_off,uncheck,checkbox,check,toggle_off"),     false },
			{ TEXT("Field"),          TEXT("field,input,textbox,entry,edit"),                  false },
			{ TEXT("Separator"),      TEXT("separator,divider,rule,hairline,line"),            true },
			{ TEXT("Panel"),          TEXT("panel,window,dialog,frame,background,backdrop,bg"), false },
			{ TEXT("Surface"),        TEXT("surface,button,btn,card,slot,row,item,box,tile"),  false },
		};
		OutCount = UE_ARRAY_COUNT(Roles);
		return Roles;
	}

	/** 파일 이름에 그 낱말들 중 하나가 들어 있나. 제일 **긴** 낱말이 맞으면 더 확실한 짝이다. */
	int32 SkinNameScore(const FString& AssetName, const TCHAR* Words)
	{
		TArray<FString> Each;
		FString(Words).ParseIntoArray(Each, TEXT(","));
		int32 Best = 0;
		for (const FString& Word : Each)
		{
			if (AssetName.Contains(Word, ESearchCase::IgnoreCase))
			{
				Best = FMath::Max(Best, Word.Len());
			}
		}
		return Best;
	}

	/**
	 * **폴더에 있는 그림을 한 벌로 묶는다.** `WB.Skin [폴더] [애셋]`
	 *
	 * 자리마다 그림을 손으로 끌어다 놓는 일은 열 번이면 끝나지만, 에셋 팩을 바꿔 볼 때마다 열 번이다.
	 * 이름만 보고 붙여 두면 팩을 통째로 갈아 끼우는 일이 명령 한 줄이 된다.
	 *
	 * 9-슬라이스 여백(`Margin`)은 **짐작이다.** 모서리 장식이 큰 그림은 애셋에서 직접 고쳐야 한다 —
	 * 그림만 보고 어디까지가 모서리인지 아는 방법은 없다.
	 */
	void Skin(const TArray<FString>& Args)
	{
		const UWidgetBuilderSettings* Settings = GetDefault<UWidgetBuilderSettings>();
		const FString Folder = Args.Num() > 0 ? Args[0] : Settings->SkinFolder;
		const FString AssetPath = Args.Num() > 1 ? Args[1] : Settings->SkinAsset;
		if (Settings->SkinClass.IsEmpty())
		{
			Warn(TEXT("이미지 한 벌 클래스가 없다 — 프로젝트 설정 ▸ 플러그인 ▸ Widget Builder ▸ Skin Class를 채운다."));
			return;
		}

		UClass* SkinClass = ResolveClass(Settings->SkinClass, UObject::StaticClass());
		if (!SkinClass)
		{
			Warn(FString::Printf(TEXT("%s 클래스를 못 찾았다 — 게임 모듈이 빌드돼 있어야 한다."), *Settings->SkinClass));
			return;
		}

		// ---- 폴더의 텍스처를 모은다
		TArray<FAssetData> Assets;
		FARFilter Filter;
		Filter.PackagePaths.Add(FName(*Folder));
		Filter.bRecursivePaths = true;
		Filter.ClassPaths.Add(UTexture2D::StaticClass()->GetClassPathName());
		Registry().GetAssets(Filter, Assets);
		if (Assets.Num() == 0)
		{
			Warn(FString::Printf(TEXT("'%s'에 텍스처가 없다. 이미지를 그 폴더에 임포트하고 다시 실행할 것."), *Folder));
			return;
		}

		// ---- 애셋을 열거나 만든다
		FString ObjectPath = AssetPath;
		if (!ObjectPath.Contains(TEXT(".")))
		{
			ObjectPath += TEXT(".") + FPackageName::GetShortName(AssetPath);
		}
		UObject* SkinAsset = StaticLoadObject(SkinClass, nullptr, *ObjectPath);
		UPackage* Package = nullptr;
		if (SkinAsset)
		{
			Package = SkinAsset->GetOutermost();
		}
		else
		{
			Package = CreatePackage(*AssetPath);
			SkinAsset = NewObject<UObject>(Package, SkinClass, *FPackageName::GetShortName(AssetPath),
			                               RF_Public | RF_Standalone | RF_Transactional);
			if (!SkinAsset)
			{
				Warn(FString::Printf(TEXT("'%s'를 만들지 못했다."), *AssetPath));
				return;
			}
			FAssetRegistryModule::AssetCreated(SkinAsset);
		}
		SkinAsset->Modify();

		// ---- 자리마다 제일 잘 맞는 그림
		int32 RoleCount = 0;
		const FWBSkinRole* Roles = SkinRoles(RoleCount);
		TSet<FName> Used;
		int32 Filled = 0;
		for (int32 Index = 0; Index < RoleCount; ++Index)
		{
			const FWBSkinRole& Role = Roles[Index];
			FAssetData Best;
			int32 BestScore = 0;
			for (const FAssetData& Asset : Assets)
			{
				// 한 그림이 여러 자리를 맡지 않게 한다 — 앞자리가 더 좁은 이름이라 먼저 가져간다.
				if (Used.Contains(Asset.AssetName))
				{
					continue;
				}
				const int32 Score = SkinNameScore(Asset.AssetName.ToString(), Role.Words);
				if (Score > BestScore)
				{
					BestScore = Score;
					Best = Asset;
				}
			}
			if (BestScore == 0)
			{
				continue;
			}

			FStructProperty* Property = FindFProperty<FStructProperty>(SkinClass, FName(Role.Property));
			if (!Property || Property->Struct != TBaseStructure<FSlateBrush>::Get())
			{
				continue;
			}
			UTexture2D* Texture = Cast<UTexture2D>(Best.GetAsset());
			if (!Texture)
			{
				continue;
			}
			FSlateBrush* Brush = Property->ContainerPtrToValuePtr<FSlateBrush>(SkinAsset);
			Brush->SetResourceObject(Texture);
			Brush->ImageSize = FVector2D(Texture->GetSizeX(), Texture->GetSizeY());
			Brush->DrawAs = ESlateBrushDrawType::Box;
			/**
			 * **여백은 짐작이다.**
			 *
			 * 가로로만 늘어나는 것(막대 · 구분선)은 위아래를 늘리면 안 된다 — 늘리면 체력이 줄 때
			 * 그림이 세로로도 찌그러진다. 나머지는 네 모서리를 1/4쯤 잡는다. 모서리 장식이 큰
			 * 그림은 애셋에서 직접 고쳐야 맞는다.
			 */
			Brush->Margin = Role.bHorizontal ? FMargin(0.25f, 0.f, 0.25f, 0.f) : FMargin(0.25f);
			Used.Add(Best.AssetName);
			++Filled;
			Say(FString::Printf(TEXT("  %-16s <- %s"), Role.Property, *Best.AssetName.ToString()));
		}

		if (Filled == 0)
		{
			Warn(FString::Printf(TEXT("'%s'의 그림 %d장 중 이름으로 맞는 것이 없다. 파일 이름에 panel · button · bar_fill 같은 낱말을 넣을 것."),
			                     *Folder, Assets.Num()));
			return;
		}

		Package->MarkPackageDirty();
		UEditorLoadingAndSavingUtils::SavePackages({ Package }, false);

		/**
		 * **만들어 놓고 안 걸면 아무 일도 안 일어난다.**
		 *
		 * 프로젝트 설정의 `Skin`이 비어 있으면 이 애셋은 그냥 파일이다. 여기서 걸어 두면
		 * 명령 한 줄로 화면이 바뀐다 — 그게 이 명령을 만든 이유다.
		 */
		if (UClass* SettingsClass = Settings->SkinSettingsClass.IsEmpty() ? nullptr : ResolveClass(Settings->SkinSettingsClass, UObject::StaticClass()))
		{
			if (UObject* SettingsObject = SettingsClass->GetDefaultObject())
			{
				if (FStructProperty* Slot = FindFProperty<FStructProperty>(SettingsClass, Settings->SkinSettingsProperty);
					Slot && Slot->Struct == TBaseStructure<FSoftObjectPath>::Get())
				{
					*Slot->ContainerPtrToValuePtr<FSoftObjectPath>(SettingsObject) = FSoftObjectPath(ObjectPath);
					SettingsObject->SaveConfig();
					Say(FString::Printf(TEXT("%s.%s에 걸었다."), *SettingsClass->GetName(), *Settings->SkinSettingsProperty.ToString()));
				}
			}
		}
		Say(FString::Printf(TEXT("이미지 한 벌 %d자리를 채웠다: %s — 창을 다시 열면 보인다."), Filled, *AssetPath));
	}

	/**
	 * **글자가 왜 안 찍히는지 재 본다.** `WB.TextWhy <위젯>`
	 *
	 * 사진에 글자가 안 나올 때 이유가 여럿이다 — 글이 비었거나, 글꼴이 없거나, 크기가 0이거나,
	 * 색이 투명하거나, 위젯이 접혀 있거나. **화면만 봐서는 전부 똑같이 "글자가 없다"로 보인다.**
	 * 추측으로 고치면 맞을 때까지 다른 것을 망가뜨리므로, 값을 직접 찍는다.
	 */
	void TextWhy(const TArray<FString>& Args)
	{
		UWidgetBlueprint* Blueprint = Args.Num() > 0 ? FindWidgetBlueprint(Args[0]) : nullptr;
		if (!Blueprint)
		{
			Warn(TEXT("WB.TextWhy <위젯 이름>"));
			return;
		}
		UClass* Generated = Blueprint->GeneratedClass;
		UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
		if (!Generated || !World)
		{
			return;
		}
		UUserWidget* Widget = CreateWidget<UUserWidget>(World, Generated);
		if (!Widget)
		{
			return;
		}
		if (UFunction* Fill = Widget->FindFunction(TEXT("FillPreviewData")))
		{
			if (Fill->NumParms == 0)
			{
				Widget->ProcessEvent(Fill, nullptr);
			}
		}

		Say(FString::Printf(TEXT("== %s 의 글자 =="), *Blueprint->GetName()));
		int32 Seen = 0;
		// **만들어진 위젯의 트리를 읽는다.** 블루프린트의 설계 트리를 읽으면 실행 중에 테마가
		// 넣어 주는 값(크기 · 색)이 안 보여서, 멀쩡한 것도 0으로 나온다.
		UWidgetTree* Tree = Widget->WidgetTree ? Widget->WidgetTree : Blueprint->WidgetTree;
		Tree->ForEachWidget([&Seen](UWidget* Each)
		{
			UTextBlock* Text = Cast<UTextBlock>(Each);
			if (!Text)
			{
				return;
			}
			++Seen;
			const FSlateFontInfo& Font = Text->GetFont();
			const FString Body = Text->GetText().ToString();
			const FLinearColor Colour = Text->GetColorAndOpacity().GetSpecifiedColor();
			Say(FString::Printf(
				TEXT("  %-24s 글='%s'(%d자) 글꼴=%s 페이스='%s' 크기=%.1f 색=(%.2f,%.2f,%.2f,%.2f) 보임=%d 불투명도=%.2f"),
				*Text->GetName(),
				*Body.Left(18), Body.Len(),
				*GetNameSafe(Font.FontObject),
				*Font.TypefaceFontName.ToString(),
				static_cast<double>(Font.Size),   // UE5에서 크기는 float다 — %d로 찍으면 0처럼 보인다
				Colour.R, Colour.G, Colour.B, Colour.A,
				static_cast<int32>(Text->GetVisibility()),
				Text->GetRenderOpacity()));
		});
		Say(FString::Printf(TEXT("  글자 칸 %d개."), Seen));

		/**
		 * **글꼴이 실제로 글자를 그릴 수 있는지도 본다.**
		 *
		 * 위의 값이 전부 멀쩡한데 안 그려지면 남은 것은 글꼴 캐시다. 한 글자의 크기를 재 보면
		 * 캐시가 살아 있는지 바로 안다 — 0이 나오면 글리프를 못 만들고 있다는 뜻이다.
		 */
		if (FSlateApplication::IsInitialized())
		{
			const TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
			const FSlateFontInfo Probe = UiFontInfo(20, false);
			const FVector2D Latin = Measure->Measure(FString(TEXT("Ag")), Probe);
			const FVector2D Hangul = Measure->Measure(FString(TEXT("출격")), Probe);
			Say(FString::Printf(TEXT("  글꼴 재기: 'Ag' %.0fx%.0f · '출격' %.0fx%.0f  (0이면 글리프를 못 만든다)"),
			                    Latin.X, Latin.Y, Hangul.X, Hangul.Y));
			Say(FString::Printf(TEXT("  재기용 글꼴=%s 페이스='%s'"),
			                    *GetNameSafe(Probe.FontObject), *Probe.TypefaceFontName.ToString()));
		}
	}

	/**
	 * **게임을 띄워 놓고 진짜 화면을 찍는다.** `WB.ShotPie [이름표]`
	 *
	 * 오프스크린으로 위젯만 그리는 길(`WB.ShotAll`)은 판 · 선 · 띠는 찍는데 **글리프를 못 찍는다.**
	 * 위젯 값은 전부 정상이고(크기 · 색 · 글 내용) 글꼴도 정상인데 글자만 빠진다 — 여섯 가지를
	 * 시도했고 전부 무효였다(불투명 배경 · 아틀라스 플러시 · 3회 그리기 · 슬레이트 틱 ·
	 * 테마 선적용 · 글리프 예열).
	 *
	 * 그래서 렌더러를 흉내 내는 대신 **게임이 쓰는 그 경로**를 쓴다. PIE를 띄우고, 창을 하나씩
	 * 화면에 올리고, 뷰포트를 통째로 찍는다. 느리지만 **화면에 보이는 것이 곧 사진**이라
	 * 글자가 넘치는지 · 겹치는지 · 잘리는지까지 전부 나온다.
	 *
	 * 프레임을 넘겨 가며 해야 한다 — 창을 올린 그 프레임에는 아직 안 그려져 있고, 스크린샷도
	 * 프레임 끝에 찍힌다. 그래서 틱을 타고 한 장씩 진행한다.
	 */
	struct FWBPieShot
	{
		TArray<TWeakObjectPtr<UWidgetBlueprint>> Todo;
		TWeakObjectPtr<UUserWidget> Live;
		FString Prefix;
		int32 Index = INDEX_NONE;
		int32 Wait = 0;
		int32 Phase = 0;   // 0 대기 → 1 올림 → 2 찍는 중
		/**
		 * **다 찍고 에디터를 닫을지.** `WB.ShotPie <이름표> quit`
		 *
		 * 자동으로 찍을 때는 부르는 쪽(시작 스크립트)이 명령을 걸자마자 다음 줄로 넘어간다.
		 * 거기서 `quit`을 걸면 **아직 한 장도 안 찍혔는데** 문을 닫는 꼴이다. 그래서 닫는 일은
		 * 다 찍은 쪽이 한다 — 언제 끝나는지는 여기만 안다.
		 */
		bool bQuitWhenDone = false;
		FTSTicker::FDelegateHandle Ticker;
	};
	TSharedPtr<FWBPieShot> GPieShot;

	void EndPieShot()
	{
		if (!GPieShot.IsValid())
		{
			return;
		}
		if (UUserWidget* Live = GPieShot->Live.Get())
		{
			Live->RemoveFromParent();
		}
		FTSTicker::GetCoreTicker().RemoveTicker(GPieShot->Ticker);
		const bool bQuit = GPieShot->bQuitWhenDone;
		GPieShot.Reset();
		if (GEditor && GEditor->PlayWorld)
		{
			GEditor->RequestEndPlayMap();
		}
		Say(TEXT("WB.ShotPie 끝. Saved/WidgetShots 를 볼 것."));
		if (bQuit)
		{
			/**
			 * **PIE가 다 끝난 뒤에 나간다.**
			 *
			 * 바로 위 `Request End Play Map`은 **부탁**이다 — 실제로 PIE가 걷히는 것은 다음 틱이다.
			 * 그런데 같은 프레임에 `Request Exit`까지 걸면, 판이 아직 허물어지는 중에 에디터가
			 * 종료를 시작한다. 렌더러가 쓰던 것이 발밑에서 빠져 이렇게 죽는다:
			 *
			 *     Assertion failed: NextDynamicResolutionState.IsValid()
			 *     [Callstack] UnrealEditor-Renderer.dll
			 *
			 * 56장을 **다 찍어 놓고** 마지막에 죽으므로 결과물은 멀쩡한데, 나갈 때마다 크래시
			 * 창이 뜨고 종료 코드가 실패로 남는다 — 자동으로 돌리는 쪽에서는 찍기가 실패한 것과
			 * 구별이 안 된다.
			 *
			 * 판이 없어진 것을 보고 나간다. 혹시 영영 안 없어지더라도 몇 초 뒤에는 그냥 나간다 —
			 * 안 나가는 것이 죽는 것보다 나은 것은 아니다.
			 */
			TSharedRef<int32> Waited = MakeShared<int32>(0);
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda(
				[Waited](float) -> bool
				{
					const bool bStillPlaying = GEditor && GEditor->PlayWorld;
					if (bStillPlaying && ++(*Waited) < 300)
					{
						return true;
					}
					FPlatformMisc::RequestExit(false);
					return false;
				}), 0.f);
		}
	}

	/**
	 * **조각은 조각 크기로 찍는다.**
	 *
	 * `AddToViewport`은 무엇이든 **화면 전체**로 늘린다. 그래서 오른쪽 아래 구석에 붙는 탄약 칸이
	 * 화면 폭을 가로지르는 띠로 찍혔고, 그 그림으로는 **얼마나 큰지 · 어디 있는지 · 무엇과 겹치는지**를
	 * 하나도 알 수 없다 — 진단하려고 찍는 그림인데 진단에 필요한 것이 다 빠진다.
	 *
	 * 클래스에 적힌 자리(`WBAnchor` · `WBPos` · `WBSize` · `WBAlign`)와 찍기 크기(`WBShot`)를 그대로
	 * 뷰포트 칸에 옮긴다. `WB.ShotAll`이 하던 것과 같은 판단이다.
	 *
	 * 규격 파일이 있는 화면(창)은 건드리지 않는다 — 그 규격은 1920x1080 화면을 기준으로 쓴 것이라,
	 * 작은 상자에 얹으면 `@TopCenter pos(0,70)` 같은 말이 전부 어긋난다.
	 */
	void PlaceForShot(UUserWidget* Widget, UWidgetBlueprint* Blueprint)
	{
		UClass* Parent = Blueprint ? Blueprint->ParentClass : nullptr;
		if (!Widget || !Parent)
		{
			return;
		}

		const TArray<float> ShotNumbers = Numbers(Meta(Parent, TEXT("WBShot")));
		const bool bShotSize = ShotNumbers.Num() == 2 && ShotNumbers[0] > 0.f && ShotNumbers[1] > 0.f;
		if (bShotSize)
		{
			Widget->SetAnchorsInViewport(FAnchors(0.5f, 0.5f, 0.5f, 0.5f));
			Widget->SetAlignmentInViewport(FVector2D(0.5f, 0.5f));
			Widget->SetPositionInViewport(FVector2D(0.f, 0.f), false);
			Widget->SetDesiredSizeInViewport(FVector2D(ShotNumbers[0], ShotNumbers[1]));
			return;
		}

		// 규격이 있는 화면은 화면 전체다 — `AddToViewport`이 이미 그렇게 해 두었다.
		if (!FindLayoutFile(Parent).IsEmpty())
		{
			return;
		}

		/**
		 * **자리를 안 적고 크기만 적은 조각이 있다.** (`WBSize="400,0"`, 앵커 없음)
		 *
		 * 그런 것은 부모 묶음(`BottomRightStack` 같은)이 자리를 정해 주므로 제 앵커를 안 든다.
		 * 그런데 혼자 찍을 때는 그 부모가 없으니, 앵커가 없다고 그냥 두면 **화면 폭을 가로지르는
		 * 띠**로 찍힌다 — 실제로는 오른쪽 아래에 붙는 326px짜리 칸인데.
		 *
		 * 자리가 없으면 가운데에 두고, 적어 둔 **크기**만은 지킨다.
		 */
		const TArray<float> LooseSize = Numbers(Meta(Parent, TEXT("WBSize")));
		const FString AnchorText = Meta(Parent, TEXT("WBAnchor"));
		if (AnchorText.IsEmpty() || AnchorText.Equals(TEXT("Fill"), ESearchCase::IgnoreCase))
		{
			if (LooseSize.Num() == 2 && (LooseSize[0] > 0.f || LooseSize[1] > 0.f))
			{
				Widget->SetAnchorsInViewport(FAnchors(0.5f, 0.5f, 0.5f, 0.5f));
				Widget->SetAlignmentInViewport(FVector2D(0.5f, 0.5f));
				Widget->SetPositionInViewport(FVector2D(0.f, 0.f), false);
				Widget->SetDesiredSizeInViewport(FVector2D(
					LooseSize[0] > 0.f ? LooseSize[0] : 900.f,
					LooseSize[1] > 0.f ? LooseSize[1] : 700.f));
			}
			return;
		}

		FAnchors Anchors(0.5f, 0.5f, 0.5f, 0.5f);
		const TArray<float> AnchorNumbers = Numbers(AnchorText);
		if (!AnchorPreset(AnchorText, Anchors) && AnchorNumbers.Num() == 2)
		{
			Anchors = FAnchors(AnchorNumbers[0], AnchorNumbers[1]);
		}
		Widget->SetAnchorsInViewport(Anchors);

		const TArray<float> AlignNumbers = Numbers(Meta(Parent, TEXT("WBAlign")));
		if (AlignNumbers.Num() == 2)
		{
			Widget->SetAlignmentInViewport(FVector2D(AlignNumbers[0], AlignNumbers[1]));
		}
		const TArray<float> PosNumbers = Numbers(Meta(Parent, TEXT("WBPos")));
		if (PosNumbers.Num() == 2)
		{
			Widget->SetPositionInViewport(FVector2D(PosNumbers[0], PosNumbers[1]), false);
		}
		/**
		 * **0은 "내용에 맞춰라"다.** `WBSize="340,0"`처럼 한 축만 적는 것이 흔한데, 그 0을 그대로
		 * 칸 크기로 넘기면 그 축이 0이 되어 **아무것도 안 보인다.** 0이면 충분히 큰 값을 준다.
		 */
		const TArray<float> SizeNumbers = Numbers(Meta(Parent, TEXT("WBSize")));
		if (SizeNumbers.Num() == 2)
		{
			Widget->SetDesiredSizeInViewport(FVector2D(
				SizeNumbers[0] > 0.f ? SizeNumbers[0] : 900.f,
				SizeNumbers[1] > 0.f ? SizeNumbers[1] : 700.f));
		}
	}

	bool TickPieShot(float)
	{
		if (!GPieShot.IsValid())
		{
			return false;
		}
		UWorld* Pie = GEditor ? GEditor->PlayWorld : nullptr;
		if (!Pie)
		{
			// 아직 PIE가 안 떴다. 너무 오래 기다리면 포기한다.
			if (++GPieShot->Wait > 600)
			{
				Warn(TEXT("PIE가 안 떴다. 그냥 끝낸다."));
				EndPieShot();
				return false;
			}
			return true;
		}
		APlayerController* PC = Pie->GetFirstPlayerController();
		if (!PC)
		{
			return true;
		}

		if (GPieShot->Wait > 0)
		{
			--GPieShot->Wait;
			return true;
		}

		if (GPieShot->Phase == 2)
		{
			// 다 찍었다. 치우고 다음으로.
			if (UUserWidget* Live = GPieShot->Live.Get())
			{
				Live->RemoveFromParent();
			}
			GPieShot->Live.Reset();
			GPieShot->Phase = 0;
		}

		if (GPieShot->Phase == 0)
		{
			++GPieShot->Index;
			if (!GPieShot->Todo.IsValidIndex(GPieShot->Index))
			{
				EndPieShot();
				return false;
			}
			UWidgetBlueprint* Blueprint = GPieShot->Todo[GPieShot->Index].Get();
			UClass* Generated = Blueprint ? Blueprint->GeneratedClass : nullptr;
			if (!Generated || Generated->HasAnyClassFlags(CLASS_Abstract))
			{
				return true;   // 다음 것으로
			}
			/**
			 * **화면을 먼저 비운다.**
			 *
			 * 내가 올린 창만 치우는 것으로는 부족하다 — 게임이 스스로 띄우는 창(HUD · 레벨 편집기)이
			 * 남아서 다음 사진에 같이 찍힌다. 실제로 출격 화면 사진에 레벨 편집기가 통째로 겹쳐 있었다.
			 * 찍으려는 것은 **그 창 하나**이므로 뷰포트를 통째로 비우고 시작한다.
			 */
			if (UGameViewportClient* Viewport = Pie->GetGameViewport())
			{
				Viewport->RemoveAllViewportWidgets();
			}

			UUserWidget* Widget = CreateWidget<UUserWidget>(PC, Generated);
			if (!Widget)
			{
				return true;
			}
			// 가짜 내용을 채워 달라고 부탁한다 — 게임이 안 도는 화면은 글자가 비어 있다.
			if (UFunction* Fill = Widget->FindFunction(TEXT("FillPreviewData")))
			{
				if (Fill->NumParms == 0)
				{
					Widget->ProcessEvent(Fill, nullptr);
				}
			}
			Widget->SetRenderOpacity(1.f);
			Widget->AddToViewport(9000);
			PlaceForShot(Widget, Blueprint);
			GPieShot->Live = Widget;
			GPieShot->Phase = 1;
			// 올린 그 프레임에는 아직 안 그려져 있다. 몇 프레임 두고 본다.
			GPieShot->Wait = 4;
			UE_LOG(LogWidgetBuilder, Display, TEXT("WB.ShotPie: %s"), *Blueprint->GetName());
			return true;
		}

		if (GPieShot->Phase == 1)
		{
			UWidgetBlueprint* Blueprint = GPieShot->Todo[GPieShot->Index].Get();
			const FString Path = FPaths::ProjectSavedDir() / TEXT("WidgetShots")
				/ (GetNameSafe(Blueprint) + TEXT(".png"));
			// `bShowUI = true`라야 UMG가 사진에 들어간다 — 우리가 찍으려는 것이 그것이다.
			FScreenshotRequest::RequestScreenshot(Path, true, false);
			GPieShot->Phase = 2;
			GPieShot->Wait = 4;
			return true;
		}
		return true;
	}

	void ShotPie(const TArray<FString>& Args)
	{
		if (!GEditor)
		{
			return;
		}
		if (GPieShot.IsValid())
		{
			Warn(TEXT("이미 찍는 중이다."));
			return;
		}

		/**
		 * **깃발을 자리 인자와 섞지 않는다.**
		 *
		 * `quit`을 그냥 끼워 넣었더니 그것이 **둘째 자리(맵 이름)를 차지해** 빈 맵으로 안 옮겨 갔다 —
		 * 사진마다 벤치와 병사가 글자 뒤에 깔렸다. 깃발은 먼저 걷어 내고 자리를 센다.
		 */
		TArray<FString> Words;
		bool bQuit = false;
		for (const FString& Arg : Args)
		{
			if (Arg.Equals(TEXT("quit"), ESearchCase::IgnoreCase))
			{
				bQuit = true;
				continue;
			}
			Words.Add(Arg);
		}

		const FString Prefix = ResolvePrefix(Words.Num() > 0 ? Words[0] : FString());
		TMap<UClass*, UWidgetBlueprint*> Found;
		CollectGenerated(Prefix, Found);
		if (Found.Num() == 0)
		{
			Warn(TEXT("찍을 위젯이 없다."));
			return;
		}

		GPieShot = MakeShared<FWBPieShot>();
		GPieShot->Prefix = Prefix;
		GPieShot->bQuitWhenDone = bQuit;
		for (const TPair<UClass*, UWidgetBlueprint*>& Pair : Found)
		{
			GPieShot->Todo.Add(Pair.Value);
		}
		GPieShot->Todo.Sort([](const TWeakObjectPtr<UWidgetBlueprint>& A, const TWeakObjectPtr<UWidgetBlueprint>& B)
		{
			return GetNameSafe(A.Get()) < GetNameSafe(B.Get());
		});

		/**
		 * **빈 맵에서 찍는다.**
		 *
		 * 전장 위에서 찍으면 나무 · 벤치 · 병사가 글자 뒤에 깔린다. 그러면 글자가 잘린 것인지
		 * 뒤가 복잡한 것인지 구분이 안 되고, **UI를 보려고 찍은 그림에서 UI를 골라내야 한다.**
		 * 까만 맵이면 화면에 있는 것이 UI뿐이라 그 판단이 아예 필요 없다.
		 *
		 * 둘째 인자로 다른 맵을 줄 수 있다 — 실제 전장 위에서 어떻게 보이는지 볼 때 쓴다.
		 */
		const FString Map = Words.Num() > 1 ? Words[1] : GetDefault<UWidgetBuilderSettings>()->PreviewMap;
		if (!Map.Equals(TEXT("-"), ESearchCase::IgnoreCase) && FPackageName::DoesPackageExist(Map))
		{
			const FString Current = GEditor->GetEditorWorldContext().World()
				? GEditor->GetEditorWorldContext().World()->GetOutermost()->GetName()
				: FString();
			if (Current != Map)
			{
				Say(FString::Printf(TEXT("%s 로 옮겨서 찍는다."), *Map));
				UEditorLoadingAndSavingUtils::LoadMap(Map);
			}
		}

		Say(FString::Printf(TEXT("PIE를 띄워 %d장을 찍는다."), GPieShot->Todo.Num()));
		if (!GEditor->PlayWorld)
		{
			FRequestPlaySessionParams Params;
			Params.WorldType = EPlaySessionWorldType::PlayInEditor;
			/**
			 * **짜 둔 크기 그대로 찍는다.**
			 *
			 * 배치는 1920x1080 기준으로 적는다. 그런데 PIE 창은 기본이 1024x720이라, 슬레이트가
			 * 화면 배율로 전체를 줄여 놓은 그림이 나온다 — **넘치는지 겹치는지가 그 배율에 가려진다.**
			 * 짜 둔 크기에서 안 넘치는 것을 확인해야 의미가 있다.
			 */
			if (ULevelEditorPlaySettings* Play = GetMutableDefault<ULevelEditorPlaySettings>())
			{
				Play->NewWindowWidth = 1920;
				Play->NewWindowHeight = 1080;
				Play->CenterNewWindow = true;

				/**
				 * **혼자 하는 PIE 하나로 찍는다.**
				 *
				 * 사람이 멀티를 시험하려고 `플레이어 수 2`로 두면 PIE 창이 둘 뜬다. 위젯은 한 창에 올리고 사진은 다른
				 * 창을 찍어서 **62장이 전부 검은 화면**이었다(2026-09-24). 사람의 설정(CDO · 저장값)은 건드리지 않고
				 * 이번 요청에만 사본을 넘긴다.
				 */
				ULevelEditorPlaySettings* ShotSettings = DuplicateObject<ULevelEditorPlaySettings>(Play, GetTransientPackage());
				ShotSettings->SetPlayNumberOfClients(1);
				ShotSettings->SetPlayNetMode(EPlayNetMode::PIE_Standalone);
				ShotSettings->SetRunUnderOneProcess(true);
				Params.EditorPlaySettings = ShotSettings;
			}
			GEditor->RequestPlaySession(Params);
		}
		GPieShot->Wait = 0;
		GPieShot->Ticker = FTSTicker::GetCoreTicker().AddTicker(
			FTickerDelegate::CreateStatic(&TickPieShot), 0.f);
	}

	/** 대상 하나(또는 이름으로 고른 하나)를 찍는다. */
	void Shot(const TArray<FString>& Args)
	{
		UWidgetBlueprint* Blueprint = nullptr;
		int32 SizeAt = 0;
		if (Args.Num() > 0 && !Args[0].IsNumeric())
		{
			TMap<UClass*, UWidgetBlueprint*> Found;
			CollectGenerated(ResolvePrefix(FString()), Found);
			for (const TPair<UClass*, UWidgetBlueprint*>& Pair : Found)
			{
				if (Pair.Value->GetName().Contains(Args[0]) || Pair.Key->GetName().Contains(Args[0]))
				{
					Blueprint = Pair.Value;
					break;
				}
			}
			SizeAt = 1;
			if (!Blueprint)
			{
				Warn(FString::Printf(TEXT("'%s'로 찾은 위젯이 없다."), *Args[0]));
				return;
			}
		}
		else
		{
			Blueprint = GCurrent.Get();
			if (!Blueprint)
			{
				Warn(TEXT("대상이 없다 — `WB.Use 이름` 또는 `WB.Shot 이름`."));
				return;
			}
		}
		// **기준 해상도는 1920×1080이다.** UI 배치 힌트가 전부 그 기준이므로, 다른 크기로 찍으면
		// 그림에서 본 자리와 게임에서 뜨는 자리가 다르다.
		const FVector2D Size(Args.IsValidIndex(SizeAt) ? FCString::Atof(*Args[SizeAt]) : 1920.f,
		                     Args.IsValidIndex(SizeAt + 1) ? FCString::Atof(*Args[SizeAt + 1]) : 1080.f);
		const FString Path = ShotOne(Blueprint, Size);
		Path.IsEmpty() ? Warn(FString::Printf(TEXT("%s: 못 찍었다."), *Blueprint->GetName()))
		               : Say(FString::Printf(TEXT("%s → %s"), *Blueprint->GetName(), *Path));
	}

	/** 접두어로 만든 위젯 전부를 찍는다. */
	void ShotAll(const FString& Prefix, FVector2D Size)
	{
		TMap<UClass*, UWidgetBlueprint*> Found;
		CollectGenerated(Prefix, Found);
		if (Found.Num() == 0)
		{
			Warn(FString::Printf(TEXT("'%s'로 시작하는 위젯 블루프린트가 없다."), *Prefix));
			return;
		}
		int32 Done = 0;
		for (const TPair<UClass*, UWidgetBlueprint*>& Pair : Found)
		{
			if (!ShotOne(Pair.Value, Size).IsEmpty())
			{
				++Done;
			}
		}
		Say(FString::Printf(TEXT("==== 그림 %d/%d장 → %s"), Done, Found.Num(),
		                    *(FPaths::ProjectSavedDir() / TEXT("WidgetShots"))));
	}

	/** 위젯 하나를 글로. 트리 · 칸 값 · 빠진 바인드 · 클래스 칸. */
	void DumpOne(UWidgetBlueprint* Blueprint, UClass* Parent, FString& Out)
	{
		Out += FString::Printf(TEXT("\n==== %s  (부모 %s)\n"), *Blueprint->GetName(),
		                       Parent ? *Parent->GetName() : TEXT("?"));

		// 트리. 칸(슬롯) 값까지 적는다 — 안 보이는 원인의 대부분이 칸에 있다.
		TFunction<void(UWidget*, int32)> Walk = [&](UWidget* Widget, int32 Depth)
		{
			if (!Widget)
			{
				return;
			}
			FString Slot;
			if (const UCanvasPanelSlot* AsCanvas = Cast<UCanvasPanelSlot>(Widget->Slot))
			{
				const FAnchors A = AsCanvas->GetAnchors();
				const FMargin O = AsCanvas->GetOffsets();
				Slot = FString::Printf(TEXT("  캔버스 앵커(%.2f,%.2f~%.2f,%.2f) 여백(%.0f,%.0f,%.0f,%.0f) 정렬(%.2f,%.2f)%s"),
				                       A.Minimum.X, A.Minimum.Y, A.Maximum.X, A.Maximum.Y, O.Left, O.Top, O.Right, O.Bottom,
				                       AsCanvas->GetAlignment().X, AsCanvas->GetAlignment().Y,
				                       AsCanvas->GetAutoSize() ? TEXT(" 자동크기") : TEXT(""));
			}
			else if (const UVerticalBoxSlot* AsVertical = Cast<UVerticalBoxSlot>(Widget->Slot))
			{
				const FMargin Pad = AsVertical->GetPadding();
				Slot = FString::Printf(TEXT("  세로칸 여백(%.0f,%.0f,%.0f,%.0f) %s"), Pad.Left, Pad.Top, Pad.Right, Pad.Bottom,
				                       AsVertical->GetSize().SizeRule == ESlateSizeRule::Fill ? TEXT("채움") : TEXT("자동"));
			}
			else if (const UHorizontalBoxSlot* AsHorizontal = Cast<UHorizontalBoxSlot>(Widget->Slot))
			{
				const FMargin Pad = AsHorizontal->GetPadding();
				Slot = FString::Printf(TEXT("  가로칸 여백(%.0f,%.0f,%.0f,%.0f) %s"), Pad.Left, Pad.Top, Pad.Right, Pad.Bottom,
				                       AsHorizontal->GetSize().SizeRule == ESlateSizeRule::Fill ? TEXT("채움") : TEXT("자동"));
			}
			FString Extra;
			if (const USizeBox* AsSize = Cast<USizeBox>(Widget))
			{
				// 안 정한 쪽은 0으로 나온다 — 어느 축을 못 박았는지는 그것으로 구별된다.
				Extra = FString::Printf(TEXT("  크기지정(w%.0f h%.0f)"), AsSize->GetWidthOverride(), AsSize->GetHeightOverride());
			}
			else if (const UTextBlock* AsText = Cast<UTextBlock>(Widget))
			{
				Extra = FString::Printf(TEXT("  글자 \"%s\""), *AsText->GetText().ToString().Left(28));
			}
			else if (const UImage* AsImage = Cast<UImage>(Widget))
			{
				Extra = AsImage->GetBrush().GetResourceObject() ? TEXT("  그림 있음") : TEXT("  **그림 비었음**");
			}
			Out += FString::Printf(TEXT("%s%s [%s]%s%s%s\n"), *FString::ChrN(Depth * 2, TEXT(' ')), *Widget->GetName(),
			                       *Widget->GetClass()->GetName(), Widget->bIsVariable ? TEXT(" ★") : TEXT(""),
			                       *Slot, *Extra);
			if (const UPanelWidget* Panel = Cast<UPanelWidget>(Widget))
			{
				for (int32 Index = 0; Index < Panel->GetChildrenCount(); ++Index)
				{
					Walk(const_cast<UPanelWidget*>(Panel)->GetChildAt(Index), Depth + 1);
				}
			}
		};
		Walk(Blueprint->WidgetTree ? Blueprint->WidgetTree->RootWidget : nullptr, 1);

		// C++이 받기로 한 이름 중 빠진 것.
		TArray<FString> Missing;
		TArray<FString> Wrong;
		for (const FObjectProperty* Prop : BindProperties(Parent))
		{
			UWidget* Widget = Blueprint->WidgetTree ? Blueprint->WidgetTree->FindWidget(Prop->GetFName()) : nullptr;
			if (!Widget)
			{
				Missing.Add(Prop->GetName());
			}
			else if (!Widget->IsA(Prop->PropertyClass))
			{
				Wrong.Add(FString::Printf(TEXT("%s(%s≠%s)"), *Prop->GetName(), *Widget->GetClass()->GetName(), *Prop->PropertyClass->GetName()));
			}
		}
		if (Missing.Num() > 0)
		{
			Out += FString::Printf(TEXT("  빠진 바인드: %s\n"), *FString::Join(Missing, TEXT(", ")));
		}
		if (Wrong.Num() > 0)
		{
			Out += FString::Printf(TEXT("  종류 틀림: %s\n"), *FString::Join(Wrong, TEXT(", ")));
		}

		// 줄 · 조각 클래스 칸. 여기가 비면 목록이 통째로 빈다.
		if (UObject* Defaults = Blueprint->GeneratedClass ? Blueprint->GeneratedClass->GetDefaultObject() : nullptr)
		{
			for (TFieldIterator<FClassProperty> It(Blueprint->GeneratedClass); It; ++It)
			{
				if (!It->HasAnyPropertyFlags(CPF_Edit))
				{
					continue;
				}
				const UClass* Value = Cast<UClass>(It->GetObjectPropertyValue_InContainer(Defaults));
				Out += FString::Printf(TEXT("  %s = %s\n"), *It->GetName(), Value ? *Value->GetName() : TEXT("**비었음**"));
			}
		}
	}

	/** 만들어 둔 위젯 전부를 글로 떨군다. */
	void Dump(const FString& Prefix)
	{
		TMap<UClass*, UWidgetBlueprint*> Found;
		CollectGenerated(Prefix, Found);
		if (Found.Num() == 0)
		{
			Warn(FString::Printf(TEXT("'%s'로 시작하는 위젯 블루프린트가 없다."), *Prefix));
			return;
		}
		FString Out = FString::Printf(TEXT("# 위젯 블루프린트 %d개 — ★ = C++이 받는 이름\n"), Found.Num());
		for (const TPair<UClass*, UWidgetBlueprint*>& Pair : Found)
		{
			DumpOne(Pair.Value, Pair.Key, Out);
		}
		const FString Path = FPaths::ProjectSavedDir() / TEXT("WidgetDump.txt");
		FFileHelper::SaveStringToFile(Out, *Path, FFileHelper::EEncodingOptions::ForceUTF8);
		Say(FString::Printf(TEXT("==== %d개 → %s"), Found.Num(), *Path));
	}

	void RelayoutAll(const FString& Prefix)
	{
		TMap<UClass*, UWidgetBlueprint*> Made;
		CollectGenerated(Prefix, Made);
		if (Made.Num() == 0)
		{
			Warn(FString::Printf(TEXT("'%s'로 시작하는 C++ 부모의 위젯 블루프린트가 없다 — 먼저 `WB.AutoAll`."), *Prefix));
			return;
		}
		// **명세가 있으면 명세가 이긴다.**
		//
		// 예전에는 힌트로 짜는 이 명령과 명세대로 짜는 `WB.LayoutAll`이 따로 있었다. 둘이 따로 있으면
		// 반드시 틀린 쪽을 부른다 — 명세를 고쳐 놓고 이쪽을 돌리면 아무것도 안 바뀌고, 순서를 거꾸로
		// 하면 애써 쓴 명세가 힌트 배치로 덮인다. 이제 부르는 쪽은 하나만 알면 된다.
		TArray<FString> Problems;
		TSet<UWidgetBlueprint*> FromSpecSet;
		for (const TPair<UClass*, UWidgetBlueprint*>& Pair : Made)
		{
			const FString File = FindLayoutFile(Pair.Key);
			if (!File.IsEmpty() && ApplyLayoutFile(Pair.Value, File, Problems) >= 0)
			{
				FromSpecSet.Add(Pair.Value);
				Say(FString::Printf(TEXT("%s ← %s"), *Pair.Value->GetName(), *FPaths::GetCleanFilename(File)));
				continue;
			}
			Relayout(Pair.Value, true);
		}
		// 새로 생긴 위젯 · 조각은 여기서 채워진다(두 번 — 조각이 다른 WBP를 담을 수 있다).
		for (int32 Pass = 0; Pass < 2; ++Pass)
		{
			for (const TPair<UClass*, UWidgetBlueprint*>& Pair : Made)
			{
				Scaffold(Pair.Value, true, FromSpecSet.Contains(Pair.Value));
			}
		}
		const int32 FromSpec = FromSpecSet.Num();
		for (const FString& Problem : Problems)
		{
			Warn(TEXT("  ") + Problem);
		}
		Say(FString::Printf(TEXT("명세 %d개 · 힌트 %d개"), FromSpec, Made.Num() - FromSpec));
		LinkAndSave(Made, TEXT("배치 다시 짜기"));
	}

	/** 테마를 바꾸고 이미 만들어 둔 위젯 전부에 다시 입힌다. */
	void ApplyTheme(const FString& ThemeName, const FString& Prefix)
	{
		if (!ThemeName.IsEmpty())
		{
			FWBTheme Wanted;
			if (!BuiltInTheme(ThemeName, Wanted))
			{
				Warn(FString::Printf(TEXT("'%s' 테마가 없다 — Tactical · Field · SciFiDark · ModernLight 중에서."), *ThemeName));
				return;
			}
			GTheme = Wanted;
			SaveThemeChoice();
		}
		TMap<UClass*, UWidgetBlueprint*> Made;
		CollectGenerated(Prefix, Made);
		if (Made.Num() == 0)
		{
			Say(FString::Printf(TEXT("테마: %s (아직 만든 위젯이 없다 — `WB.AutoAll` 뒤에 다시)"), *GTheme.Name));
			return;
		}
		int32 Total = 0;
		for (const TPair<UClass*, UWidgetBlueprint*>& Pair : Made)
		{
			Total += Restyle(Pair.Value);
		}
		Say(FString::Printf(TEXT("테마 '%s' — 위젯 블루프린트 %d개 · 조각 %d개에 다시 입혔다."), *GTheme.Name, Made.Num(), Total));
		LinkAndSave(Made, TEXT("테마 적용"));
	}

	UPanelWidget* ParentPanelFor(UWidgetBlueprint* Blueprint, const FString& ParentName)
	{
		if (ParentName.IsEmpty())
		{
			return DefaultHost(Blueprint);
		}
		UPanelWidget* Panel = Cast<UPanelWidget>(Blueprint->WidgetTree->FindWidget(FName(*ParentName)));
		if (!Panel)
		{
			Warn(FString::Printf(TEXT("'%s'는 없거나 패널이 아니다."), *ParentName));
		}
		return Panel;
	}

	// ------------------------------------------------------------------ 콘솔

	/** 아래 모듈 쪽에서 정의한다. 창을 띄우는 일은 슬레이트 쪽 코드라 여기서는 이름만 안다. */
	void OpenBuilderWindow();

	void Help()
	{
		Say(TEXT("==== Widget Builder (대상 = WB.Use로 고른 것, 없으면 마지막으로 연 위젯 블루프린트)"));
		Say(TEXT("  WB.Window                           **창으로 열기**(Tools → 위젯 빌더). 창과 명령은 같은 코드를 쓴다"));
		Say(TEXT("  WB.Create 이름 부모클래스 [폴더]     위젯 블루프린트를 만들고 부모가 받는 위젯을 전부 넣고 연다 (기본 폴더 = 설정의 Default Folder)"));
		Say(TEXT("  WB.Use 이름                         대상 고르기"));
		Say(TEXT("  WB.Info                             트리 · 부모가 받는 이름(✔/·) · 줄 클래스 · 이벤트 · 함수"));
		Say(TEXT("  WB.Scaffold                         부모가 받는데 아직 없는 위젯을 추가"));
		Say(TEXT("  WB.Add 종류 이름 [부모패널] [순번]    위젯 추가 (종류: TextBlock · Button · Image · ProgressBar · VerticalBox · 위젯 블루프린트 이름 …)"));
		Say(TEXT("  WB.Remove 이름 · WB.Move 이름 새부모 [순번] · WB.Rename 옛이름 새이름 · WB.Wrap 이름 종류 새이름"));
		Say(TEXT("  WB.Set 위젯 속성 값                  예) WB.Set HealthText Text \"체력\" · WB.Set HealthText Font.Size 28 · WB.Set HealthBar FillColorAndOpacity #FF4040"));
		Say(TEXT("  WB.Slot 위젯 속성 값                 캔버스: Anchors TopLeft|Center|… · Position x,y · Size w,h · Alignment x,y · AutoSize true · 박스: Padding 4 · HAlign Center · VAlign Fill · Size fill|auto|2"));
		Say(TEXT("  WB.Why [접두어]                       줄 클래스가 왜 비었는지 단계별로 찍고, 채울 수 있으면 채운다"));
		Say(TEXT("  WB.Default 속성 값                   클래스 기본값 예) WB.Default EntryClass WBP_ListEntry"));
		Say(TEXT("  WB.Bind 위젯 이벤트 함수              이벤트 그래프에 노드로 잇는다 예) WB.Bind RetryButton OnClicked RestartLevel"));
		Say(TEXT("  WB.Compile · WB.Save                "));
		Say(TEXT("  WB.AutoAll [접두어] [폴더]         접두어로 시작하는 C++ 위젯 부모 전부 → 위젯 블루프린트 생성 · 자동 배치 · 줄 클래스 · 프로젝트 설정 연결 · 저장 (기본 폴더 = 설정의 Default Folder)"));
		Say(TEXT("  WB.LayoutAll [접두어]             **명세대로 짠다.** Config/UI/<부모 클래스>.layout 파일이 있는 화면을 그 파일 그대로 조립한다(추측 없음)"));
		Say(TEXT("  WB.Layout                           대상 하나만 명세대로"));
		Say(TEXT("  WB.CheckAll [접두어]              **화면에 띄우기 전에 검사.** 겹쳐 쌓이는 루트 · 빠진 이름 · 종류 틀림 · Is Variable 꺼짐 · 빈 줄 클래스 · 크기 0 · 같은 자리 겹침을 목록으로"));
		Say(TEXT("  WB.Check                            대상 하나만 검사"));
		Say(TEXT("  WB.RelayoutAll [접두어]           **배치 규칙이 바뀐 뒤 한 번.** 이미 있는 위젯 블루프린트의 틀만 새로 짠다(위젯 · 디자이너가 넣은 것은 그대로 옮겨 담는다) + 빠진 위젯 채우기 · 연결 · 저장"));
		Say(TEXT("  WB.Relayout                         대상 하나만 다시 짜기"));
		Say(TEXT("  WB.ApplyTheme [테마] [접두어]      테마를 바꾸고 이미 만든 위젯 전부에 다시 입힌다 (Tactical · Field · SciFiDark · ModernLight)"));
		Say(TEXT("  WB.Style 위젯 스타일                 위젯 하나의 모양만 예) WB.Style TitleText Title · WB.Style DeployButton Primary · WB.Style HealthBar Health"));
		Say(TEXT("  WB.AutoUpdateAll [접두어]          **C++을 고친 뒤 한 번.** 이미 있는 위젯 블루프린트에 새로 생긴 위젯을 넣고, 종류가 바뀐 것을 바꿔 끼우고, 연결 · 설정을 다시 맞추고 저장(디자인은 그대로)"));
	}

	void Run(const FString& Command, const TArray<FString>& RawArgs)
	{
		const TArray<FString> Args = Tokenize(RawArgs);
		auto Need = [&Args, &Command](int32 Count, const TCHAR* Usage)
		{
			if (Args.Num() < Count)
			{
				Warn(FString::Printf(TEXT("사용법: WB.%s %s"), *Command, Usage));
				return false;
			}
			return true;
		};

		if (Command == TEXT("Help"))
		{
			Help();
			return;
		}
		if (Command == TEXT("Window"))
		{
			OpenBuilderWindow();
			return;
		}
		if (Command == TEXT("AutoAll"))
		{
			AutoAll(ResolvePrefix(Args.Num() > 0 ? Args[0] : FString()), Args.Num() > 1 ? Args[1] : DefaultFolder());
			return;
		}
		if (Command == TEXT("AutoUpdateAll"))
		{
			AutoUpdateAll(ResolvePrefix(Args.Num() > 0 ? Args[0] : FString()));
			return;
		}
		if (Command == TEXT("RelayoutAll"))
		{
			RelayoutAll(ResolvePrefix(Args.Num() > 0 ? Args[0] : FString()));
			return;
		}
		if (Command == TEXT("CheckAll"))
		{
			CheckAll(ResolvePrefix(Args.Num() > 0 ? Args[0] : FString()));
			return;
		}
		if (Command == TEXT("Why"))
		{
			WhyEmpty(ResolvePrefix(Args.Num() > 0 ? Args[0] : FString()));
			return;
		}
		if (Command == TEXT("Dump"))
		{
			Dump(ResolvePrefix(Args.Num() > 0 ? Args[0] : FString()));
			return;
		}
		if (Command == TEXT("Report"))
		{
			// **한 번에 다 돈다.** 만들고 · 검사하고 · 글로 떨구고 · 그림으로 떨군다.
			const FString Prefix = ResolvePrefix(Args.Num() > 0 ? Args[0] : FString());
			AutoAll(Prefix, DefaultFolder());
			CheckAll(Prefix);
			Dump(Prefix);
			ShotAll(Prefix, FVector2D(1920.f, 1080.f));
			return;
		}
		if (Command == TEXT("Shot"))
		{
			Shot(Args);
			return;
		}
		/**
		 * **에디터가 다 뜬 뒤에 찍는다.** `WB.ShotLater <초> [이름] [가로] [세로]`
		 *
		 * 명령줄(`-ExecCmds`)로 `WB.ShotAll`을 바로 걸면 **에디터가 채 뜨기 전에** 찍힌다.
		 * 그러면 판과 선은 그려지는데 **글자가 하나도 안 나온다** — 글꼴과 애셋이 아직 안 올라와
		 * 있기 때문이다. 회색 백지가 나오던 것이 그것이고, 그 그림을 보고 고치면 멀쩡한 화면을 고친다.
		 *
		 * 몇 초 기다렸다 찍으면 그 문제가 통째로 사라진다. 사람이 손으로 찍어 보내 줄 필요도 없어진다 —
		 * 위젯을 고치는 쪽이 자기가 고친 것을 **직접 볼 수 있어야** 추측이 줄어든다.
		 */
		if (Command == TEXT("ShotLater"))
		{
			const float Delay = Args.Num() > 0 ? FMath::Clamp(FCString::Atof(*Args[0]), 0.f, 120.f) : 6.f;
			const FString Prefix = ResolvePrefix(Args.Num() > 1 ? Args[1] : FString());
			const FVector2D Size(Args.Num() > 2 ? FCString::Atof(*Args[2]) : 1920.f,
			                     Args.Num() > 3 ? FCString::Atof(*Args[3]) : 1080.f);
			Say(FString::Printf(TEXT("%.0f초 뒤에 전체 샷을 찍는다."), Delay));
			if (GEditor)
			{
				FTimerHandle Handle;
				GEditor->GetTimerManager()->SetTimer(Handle, [Prefix, Size]()
				{
					ShotAll(Prefix, Size);
					Say(TEXT("전체 샷 끝."));
				}, FMath::Max(0.1f, Delay), false);
			}
			return;
		}
		if (Command == TEXT("TextWhy"))
		{
			TextWhy(Args);
			return;
		}
		if (Command == TEXT("ShotPie"))
		{
			ShotPie(Args);
			return;
		}
		if (Command == TEXT("ShotAll"))
		{
			ShotAll(ResolvePrefix(Args.Num() > 0 ? Args[0] : FString()),
			        FVector2D(Args.Num() > 1 ? FCString::Atof(*Args[1]) : 1920.f,
			                  Args.Num() > 2 ? FCString::Atof(*Args[2]) : 1080.f));
			return;
		}
		if (Command == TEXT("Skin"))
		{
			Skin(Args);
			return;
		}
		if (Command == TEXT("LayoutAll"))
		{
			LayoutAll(ResolvePrefix(Args.Num() > 0 ? Args[0] : FString()));
			return;
		}
		if (Command == TEXT("ApplyTheme"))
		{
			ApplyTheme(Args.Num() > 0 ? Args[0] : FString(), ResolvePrefix(Args.Num() > 1 ? Args[1] : FString()));
			return;
		}
		if (Command == TEXT("Create"))
		{
			if (!Need(2, TEXT("이름 부모클래스 [폴더]")))
			{
				return;
			}
			UClass* Parent = ResolveClass(Args[1], UUserWidget::StaticClass());
			if (!Parent)
			{
				Warn(FString::Printf(TEXT("부모 클래스 '%s'를 못 찾았다(UserWidget 자식이어야 한다)."), *Args[1]));
				return;
			}
			if (UWidgetBlueprint* Blueprint = Create(Args[0], Parent, Args.Num() > 2 ? Args[2] : DefaultFolder()))
			{
				GCurrent = Blueprint;
				Scaffold(Blueprint);
				// 헤드리스(`-run=pythonscript -nullrhi`)에서는 편집기 창을 열지 않는다 — 창을 열다 Slate 공유 포인터 assert로 죽어서
				// 새 WBP를 만들 때마다 창 있는 에디터(1 ~ 7분)를 띄워야 했다(2026-11-17 `cb.py uiport`). 다음 명령은 GCurrent로 이어진다
				if (GEditor && !IsRunningCommandlet() && FApp::CanEverRender())
				{
					GEditor->GetEditorSubsystem<UAssetEditorSubsystem>()->OpenEditorForAsset(Blueprint);
				}
			}
			return;
		}
		if (Command == TEXT("Use"))
		{
			if (!Need(1, TEXT("이름")))
			{
				return;
			}
			if (UWidgetBlueprint* Blueprint = FindWidgetBlueprint(Args[0]))
			{
				GCurrent = Blueprint;
				Say(FString::Printf(TEXT("대상: %s"), *Blueprint->GetPathName()));
			}
			else
			{
				Warn(FString::Printf(TEXT("위젯 블루프린트 '%s'가 없다."), *Args[0]));
			}
			return;
		}

		UWidgetBlueprint* Blueprint = Current();
		if (!Blueprint)
		{
			return;
		}
		UWidgetTree* Tree = Blueprint->WidgetTree;

		if (Command == TEXT("Info"))
		{
			Info(Blueprint);
		}
		else if (Command == TEXT("Scaffold"))
		{
			Scaffold(Blueprint);
		}
		else if (Command == TEXT("Relayout"))
		{
			// 여기서도 명세가 먼저다. `WB.Layout`은 명세만 쓰고 싶을 때 쓴다.
			const FString File = FindLayoutFile(Blueprint->ParentClass);
			if (!File.IsEmpty())
			{
				TArray<FString> Problems;
				const int32 Placed = ApplyLayoutFile(Blueprint, File, Problems);
				Say(FString::Printf(TEXT("%s: 명세대로 %d개 (%s)"), *Blueprint->GetName(), Placed, *FPaths::GetCleanFilename(File)));
				for (const FString& Problem : Problems)
				{
					Warn(TEXT("  ") + Problem);
				}
			}
			else
			{
				Relayout(Blueprint);
			}
			Scaffold(Blueprint, true, !File.IsEmpty());
		}
		else if (Command == TEXT("Layout"))
		{
			const FString File = FindLayoutFile(Blueprint->ParentClass);
			if (File.IsEmpty())
			{
				Warn(FString::Printf(TEXT("%s: 레이아웃 파일이 없다 — %s"), *Blueprint->GetName(),
				                     *(FPaths::ProjectConfigDir() / TEXT("UI") / (GetNameSafe(Blueprint->ParentClass) + TEXT(".layout")))));
			}
			else
			{
				TArray<FString> Problems;
				const int32 Placed = ApplyLayoutFile(Blueprint, File, Problems);
				Say(FString::Printf(TEXT("%s: 명세대로 %d개를 놓았다 (%s)"), *Blueprint->GetName(), Placed, *FPaths::GetCleanFilename(File)));
				for (const FString& Problem : Problems)
				{
					Warn(TEXT("  ") + Problem);
				}
			}
		}
		else if (Command == TEXT("Check"))
		{
			TArray<FString> Problems;
			CheckOne(Blueprint, Problems);
			if (Problems.Num() == 0)
			{
				Say(FString::Printf(TEXT("%s: 문제 없음."), *Blueprint->GetName()));
			}
			for (const FString& Problem : Problems)
			{
				Warn(TEXT("  ") + Problem);
			}
		}
		else if (Command == TEXT("Style"))
		{
			if (!Need(2, TEXT("위젯이름 스타일  (스타일: Title · Header · Body · Dim · Number · Danger · Primary · Secondary · Card · Panel · Separator · Health · Ammo · Energy)")))
			{
				return;
			}
			UWidget* Widget = Tree->FindWidget(FName(*Args[0]));
			if (!Widget)
			{
				Warn(FString::Printf(TEXT("'%s'가 없다."), *Args[0]));
				return;
			}
			Widget->Modify();
			if (ApplyStyle(Widget, Args[1]))
			{
				Touch(Blueprint, false);
				Say(FString::Printf(TEXT("%s ← %s"), *Args[0], *Args[1]));
			}
			else
			{
				Warn(FString::Printf(TEXT("'%s'(%s)에는 입힐 스타일이 없다."), *Args[0], *Widget->GetClass()->GetName()));
			}
		}
		else if (Command == TEXT("Add"))
		{
			if (!Need(2, TEXT("종류 이름 [부모패널] [순번]")))
			{
				return;
			}
			UClass* Class = ResolveClass(Args[0], UWidget::StaticClass());
			if (!Class || Class->HasAnyClassFlags(CLASS_Abstract))
			{
				Warn(FString::Printf(TEXT("위젯 종류 '%s'를 못 찾았다(추상 클래스는 안 된다)."), *Args[0]));
				return;
			}
			UPanelWidget* Parent = ParentPanelFor(Blueprint, Args.Num() > 2 ? Args[2] : FString());
			const FScopedTransaction Transaction(LOCTEXT("Add", "Widget Builder: Add"));
			Blueprint->Modify();
			Tree->Modify();
			if (!Parent && Tree->RootWidget)
			{
				return;
			}
			UWidget* Widget = ConstructNamed(Blueprint, Class, Args[1]);
			if (!Widget)
			{
				return;
			}
			if (!Parent)
			{
				Tree->RootWidget = Widget;
			}
			else if (!Attach(Parent, Widget, Args.Num() > 3 ? FCString::Atoi(*Args[3]) : INDEX_NONE))
			{
				Discard(Tree, Widget);
				return;
			}
			Touch(Blueprint, true);
			Say(FString::Printf(TEXT("추가: %s (%s) → %s"), *Args[1], *Class->GetName(), Parent ? *Parent->GetName() : TEXT("루트")));
		}
		else if (Command == TEXT("Remove"))
		{
			if (!Need(1, TEXT("이름")))
			{
				return;
			}
			if (UWidget* Widget = Tree->FindWidget(FName(*Args[0])))
			{
				const FScopedTransaction Transaction(LOCTEXT("Remove", "Widget Builder: Remove"));
				Blueprint->Modify();
				Tree->Modify();
				Discard(Tree, Widget);
				Touch(Blueprint, true);
				Say(FString::Printf(TEXT("지움: %s"), *Args[0]));
			}
			else
			{
				Warn(FString::Printf(TEXT("'%s'가 없다."), *Args[0]));
			}
		}
		else if (Command == TEXT("Move"))
		{
			if (!Need(2, TEXT("이름 새부모 [순번]")))
			{
				return;
			}
			UWidget* Widget = Tree->FindWidget(FName(*Args[0]));
			UPanelWidget* Parent = ParentPanelFor(Blueprint, Args[1]);
			if (!Widget || !Parent)
			{
				return;
			}
			for (UWidget* Up = Parent; Up; Up = Up->GetParent())
			{
				if (Up == Widget)
				{
					Warn(TEXT("자기 안으로는 옮길 수 없다."));
					return;
				}
			}
			const FScopedTransaction Transaction(LOCTEXT("Move", "Widget Builder: Move"));
			Blueprint->Modify();
			Tree->Modify();
			Widget->Modify();
			if (Tree->RootWidget == Widget)
			{
				Warn(TEXT("루트는 옮길 수 없다."));
				return;
			}
			Widget->RemoveFromParent();
			Attach(Parent, Widget, Args.Num() > 2 ? FCString::Atoi(*Args[2]) : INDEX_NONE);
			Touch(Blueprint, true);
			Say(FString::Printf(TEXT("옮김: %s → %s"), *Args[0], *Args[1]));
		}
		else if (Command == TEXT("Wrap"))
		{
			if (!Need(3, TEXT("이름 종류 새이름   (예: WB.Wrap HealthBar SizeBox HealthBarBox)")))
			{
				return;
			}
			UWidget* Widget = Tree->FindWidget(FName(*Args[0]));
			UClass* Class = ResolveClass(Args[1], UPanelWidget::StaticClass());
			if (!Widget || !Class || Class->HasAnyClassFlags(CLASS_Abstract))
			{
				Warn(TEXT("위젯이 없거나 감쌀 종류가 패널이 아니다."));
				return;
			}
			const FScopedTransaction Transaction(LOCTEXT("Wrap", "Widget Builder: Wrap"));
			Blueprint->Modify();
			Tree->Modify();
			UPanelWidget* Wrapper = Cast<UPanelWidget>(ConstructNamed(Blueprint, Class, Args[2]));
			if (!Wrapper)
			{
				return;
			}
			Wrapper->bIsVariable = false;
			int32 Index = INDEX_NONE;
			UPanelWidget* OldParent = UWidgetTree::FindWidgetParent(Widget, Index);
			// 먼저 떼고 그 자리에 감쌀 패널을 넣는다(자리를 바꿔치기한 뒤 붙이면 AddChild가 옛 부모에서 떼면서 새 패널까지 뗀다).
			Widget->Modify();
			if (Tree->RootWidget == Widget)
			{
				Tree->RootWidget = Wrapper;
			}
			else if (OldParent)
			{
				Widget->RemoveFromParent();
				Attach(OldParent, Wrapper, Index);
			}
			Wrapper->AddChild(Widget);
			Touch(Blueprint, true);
			Say(FString::Printf(TEXT("감쌈: %s ⊂ %s(%s)"), *Args[0], *Args[2], *Class->GetName()));
		}
		else if (Command == TEXT("Rename"))
		{
			if (!Need(2, TEXT("옛이름 새이름")))
			{
				return;
			}
			UWidget* Widget = Tree->FindWidget(FName(*Args[0]));
			if (!Widget || Tree->FindWidget(FName(*Args[1])))
			{
				Warn(TEXT("옛 이름이 없거나 새 이름이 이미 있다."));
				return;
			}
			const FScopedTransaction Transaction(LOCTEXT("Rename", "Widget Builder: Rename"));
			Blueprint->Modify();
			Widget->Modify();
			Widget->Rename(*Args[1]);
			FBlueprintEditorUtils::ReplaceVariableReferences(Blueprint, FName(*Args[0]), FName(*Args[1]));
			Touch(Blueprint, true);
			Say(FString::Printf(TEXT("이름: %s → %s"), *Args[0], *Args[1]));
		}
		else if (Command == TEXT("Set") || Command == TEXT("Slot"))
		{
			if (!Need(3, TEXT("위젯 속성 값")))
			{
				return;
			}
			UWidget* Widget = Tree->FindWidget(FName(*Args[0]));
			if (!Widget)
			{
				Warn(FString::Printf(TEXT("'%s'가 없다."), *Args[0]));
				return;
			}
			const FString Value = JoinFrom(Args, 2);
			FString PropertyPath = Args[1];
			UObject* Target = Widget;
			if (Command == TEXT("Slot"))
			{
				Target = Widget->Slot;
				if (!Target)
				{
					Warn(TEXT("부모 패널이 없어 슬롯이 없다."));
					return;
				}
				const FString Lower = PropertyPath.ToLower();
				if (Target->IsA<UCanvasPanelSlot>())
				{
					UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(Target);
					const TArray<float> N = Numbers(Value);
					const FScopedTransaction Transaction(LOCTEXT("Slot", "Widget Builder: Slot"));
					Blueprint->Modify();
					CanvasSlot->Modify();
					bool bHandled = true;
					FAnchors Preset;
					if (Lower == TEXT("anchors") && (AnchorPreset(Value, Preset) || N.Num() == 2 || N.Num() == 4))
					{
						CanvasSlot->SetAnchors(AnchorPreset(Value, Preset) ? Preset : (N.Num() == 2 ? FAnchors(N[0], N[1]) : FAnchors(N[0], N[1], N[2], N[3])));
					}
					else if (Lower == TEXT("position") && N.Num() == 2) { CanvasSlot->SetPosition(FVector2D(N[0], N[1])); }
					else if (Lower == TEXT("size") && N.Num() == 2) { CanvasSlot->SetSize(FVector2D(N[0], N[1])); }
					else if (Lower == TEXT("alignment") && N.Num() == 2) { CanvasSlot->SetAlignment(FVector2D(N[0], N[1])); }
					else if (Lower == TEXT("offsets") && N.Num() == 4) { CanvasSlot->SetOffsets(FMargin(N[0], N[1], N[2], N[3])); }
					else if (Lower == TEXT("autosize")) { CanvasSlot->SetAutoSize(Value.ToBool()); }
					else if (Lower == TEXT("zorder") && N.Num() == 1) { CanvasSlot->SetZOrder(FMath::RoundToInt(N[0])); }
					else { bHandled = false; }
					if (bHandled)
					{
						Touch(Blueprint, false);
						Say(FString::Printf(TEXT("슬롯: %s.%s = %s"), *Args[0], *PropertyPath, *Value));
						return;
					}
				}
				else if (Lower == TEXT("halign")) { PropertyPath = TEXT("HorizontalAlignment"); }
				else if (Lower == TEXT("valign")) { PropertyPath = TEXT("VerticalAlignment"); }
			}
			const FScopedTransaction Transaction(LOCTEXT("Set", "Widget Builder: Set"));
			Blueprint->Modify();
			Target->Modify();
			FString Error;
			if (!SetByPath(Target->GetClass(), Target, PropertyPath, Value, Error))
			{
				Warn(Error);
				return;
			}
			Touch(Blueprint, false);
			Say(FString::Printf(TEXT("%s: %s.%s = %s"), *Command, *Args[0], *PropertyPath, *Value));
		}
		else if (Command == TEXT("Default"))
		{
			if (!Need(2, TEXT("속성 값")))
			{
				return;
			}
			if (!Blueprint->GeneratedClass)
			{
				FKismetEditorUtilities::CompileBlueprint(Blueprint);
			}
			UObject* Defaults = Blueprint->GeneratedClass ? Blueprint->GeneratedClass->GetDefaultObject() : nullptr;
			if (!Defaults)
			{
				Warn(TEXT("클래스 기본값이 없다(컴파일 실패?)."));
				return;
			}
			const FString Value = JoinFrom(Args, 1);
			const FScopedTransaction Transaction(LOCTEXT("Default", "Widget Builder: Class Default"));
			Defaults->Modify();
			FString Error;
			if (!SetByPath(Blueprint->GeneratedClass, Defaults, Args[0], Value, Error))
			{
				Warn(Error);
				return;
			}
			Touch(Blueprint, false);
			Say(FString::Printf(TEXT("기본값: %s = %s"), *Args[0], *Value));
		}
		else if (Command == TEXT("Bind"))
		{
			if (Need(3, TEXT("위젯 이벤트 함수")))
			{
				BindEvent(Blueprint, Args[0], Args[1], Args[2]);
			}
		}
		else if (Command == TEXT("Compile"))
		{
			FKismetEditorUtilities::CompileBlueprint(Blueprint);
			Say(FString::Printf(TEXT("컴파일: %s — %s"), *Blueprint->GetName(), Blueprint->Status == BS_Error ? TEXT("오류 (컴파일러 결과 창을 볼 것)") : TEXT("성공")));
		}
		else if (Command == TEXT("Save"))
		{
			UEditorLoadingAndSavingUtils::SavePackages({ Blueprint->GetOutermost() }, false);
			Say(FString::Printf(TEXT("저장: %s"), *Blueprint->GetPathName()));
		}
	}

	/** 콘솔 명령 등록(모듈이 사는 동안). */
	TArray<IConsoleObject*> Commands;

	void Register()
	{
		static const TCHAR* Names[] = { TEXT("Help"), TEXT("Create"), TEXT("Use"), TEXT("Info"), TEXT("Scaffold"), TEXT("Add"), TEXT("Remove"), TEXT("Move"),
		                                TEXT("Wrap"), TEXT("Rename"), TEXT("Set"), TEXT("Slot"), TEXT("Default"), TEXT("Bind"), TEXT("Compile"), TEXT("Save"),
		                                TEXT("AutoAll"), TEXT("AutoUpdateAll"), TEXT("Relayout"), TEXT("RelayoutAll"),
		                                TEXT("ApplyTheme"), TEXT("Style"), TEXT("Window"), TEXT("Check"), TEXT("CheckAll"),
		                                TEXT("Layout"), TEXT("LayoutAll"), TEXT("Why"), TEXT("Shot"), TEXT("ShotAll"), TEXT("ShotPie"), TEXT("ShotLater"), TEXT("TextWhy"), TEXT("Skin"),
		                                TEXT("Dump"), TEXT("Report") };
		LoadThemeChoice();
		for (const TCHAR* Name : Names)
		{
			const FString Command(Name);
			Commands.Add(IConsoleManager::Get().RegisterConsoleCommand(*(TEXT("WB.") + Command), TEXT("Widget Builder — WB.Help"),
				FConsoleCommandWithArgsDelegate::CreateLambda([Command](const TArray<FString>& Args) { Run(Command, Args); }), ECVF_Default));
		}
	}

	void Unregister()
	{
		for (IConsoleObject* Command : Commands)
		{
			IConsoleManager::Get().UnregisterConsoleObject(Command);
		}
		Commands.Reset();
	}
}

namespace
{
	const FName WidgetBuilderTabName(TEXT("WidgetBuilder"));

	TSharedRef<SDockTab> SpawnWidgetBuilderTab(const FSpawnTabArgs& Args)
	{
		return SNew(SDockTab).TabRole(ETabRole::NomadTab)
		[
			SNew(SWidgetBuilderPanel)
		];
	}

	void OpenWidgetBuilderTab()
	{
		FGlobalTabmanager::Get()->TryInvokeTab(WidgetBuilderTabName);
	}

	void RegisterWidgetBuilderMenu()
	{
		FToolMenuOwnerScoped Owner(TEXT("WidgetBuilder"));
		UToolMenu* Menu = UToolMenus::Get()->ExtendMenu(TEXT("LevelEditor.MainMenu.Tools"));
		if (!Menu)
		{
			return;
		}
		FToolMenuSection& Section = Menu->FindOrAddSection(TEXT("Programming"));
		Section.AddMenuEntry(TEXT("WidgetBuilder"),
			NSLOCTEXT("WidgetBuilder", "MenuEntry", "위젯 빌더"),
			NSLOCTEXT("WidgetBuilder", "MenuEntryTip", "C++ 부모로 위젯 블루프린트를 만들고 배치 · 테마를 입힌다."),
			FSlateIcon(),
			FUIAction(FExecuteAction::CreateStatic(&OpenWidgetBuilderTab)));
	}
}

class FWidgetBuilderEditorModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		WB::Register();

		FGlobalTabmanager::Get()
			->RegisterNomadTabSpawner(WidgetBuilderTabName, FOnSpawnTab::CreateStatic(&SpawnWidgetBuilderTab))
			.SetDisplayName(NSLOCTEXT("WidgetBuilder", "TabTitle", "위젯 빌더"))
			.SetTooltipText(NSLOCTEXT("WidgetBuilder", "TabTooltip", "C++ 부모로 위젯 블루프린트를 만들고 배치 · 테마를 입힌다. 콘솔 명령(WB.*)과 같은 코드를 쓴다."))
			.SetGroup(WorkspaceMenu::GetMenuStructure().GetToolsCategory());

		UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateStatic(&RegisterWidgetBuilderMenu));
	}

	virtual void ShutdownModule() override
	{
		UToolMenus::UnRegisterStartupCallback(nullptr);
		UToolMenus::UnregisterOwner(this);
		FGlobalTabmanager::Get()->UnregisterNomadTabSpawner(WidgetBuilderTabName);
		WB::Unregister();
	}
};

namespace WB
{
	void OpenBuilderWindow()
	{
		OpenWidgetBuilderTab();
	}
}

namespace WBApi
{
	void Run(const FString& Command, const TArray<FString>& Args)
	{
		WB::Run(Command, Args);
	}

	TArray<FString> ListGenerated(const FString& Prefix)
	{
		// **이름만 필요하다 — 하나도 열지 않는다.**
		//
		// 창을 열 때 이 목록을 채우는데, 예전에는 여기서 위젯 블루프린트를 전부 불러왔다.
		// 목록에 이름을 적는 데 에셋 본체가 필요할 이유가 없다. 고른 것만 그때 연다.
		TArray<TPair<UClass*, FAssetData>> Found;
		WB::CollectGeneratedAssets(WB::ResolvePrefix(Prefix), Found);
		TArray<FString> Paths;
		Paths.Reserve(Found.Num());
		for (const TPair<UClass*, FAssetData>& Pair : Found)
		{
			Paths.Add(Pair.Value.AssetName.ToString());
		}
		// 이름순이라야 목록에서 같은 것을 다시 찾을 수 있다.
		Paths.Sort();
		return Paths;
	}

	FString CurrentTargetName()
	{
		const UWidgetBlueprint* Blueprint = WB::GCurrent.Get();
		return Blueprint ? Blueprint->GetName() : FString();
	}

	UWidgetBlueprint* CurrentTarget()
	{
		return WB::GCurrent.Get();
	}

	FString CurrentThemeName()
	{
		return WB::GTheme.Name;
	}

	void NotifyChanged(bool bStructural)
	{
		if (UWidgetBlueprint* Blueprint = WB::GCurrent.Get())
		{
			WB::Touch(Blueprint, bStructural);
		}
	}

	TArray<UClass*> GetAddableWidgetClasses()
	{
		TArray<UClass*> Classes;
		for (TObjectIterator<UClass> It; It; ++It)
		{
			UClass* Class = *It;
			if (!Class->IsChildOf(UWidget::StaticClass()))
			{
				continue;
			}
			// 추상 · 폐기 · 에디터 전용 껍데기는 넣을 수 없다. 목록에 띄워 봐야 고르면 실패한다.
			if (Class->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated | CLASS_NewerVersionExists | CLASS_HideDropDown))
			{
				continue;
			}
			// 위젯 블루프린트가 만들어 낸 임시 클래스(`SKEL_` · `REINST_`)는 제외.
			if (Class->GetName().StartsWith(TEXT("SKEL_")) || Class->GetName().StartsWith(TEXT("REINST_"))
				|| Class->GetName().StartsWith(TEXT("TRASHCLASS_")))
			{
				continue;
			}
			Classes.Add(Class);
		}
		Classes.Sort([](const UClass& A, const UClass& B) { return A.GetName() < B.GetName(); });
		return Classes;
	}

	UObject* GetSlotObject(UWidget* Widget)
	{
		return Widget ? Widget->Slot : nullptr;
	}

	FWBLogEvent& OnLog()
	{
		static FWBLogEvent Event;
		return Event;
	}
}

IMPLEMENT_MODULE(FWidgetBuilderEditorModule, WidgetBuilderEditor);

#undef LOCTEXT_NAMESPACE
