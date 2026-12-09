#include "WidgetBuilderEditorPrivate.h"

#define LOCTEXT_NAMESPACE "WidgetBuilder"

namespace WB
{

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
			// 군용 전장 분위기: 낮은 채도 · 국방색 · 각진 느낌(곡률 작게).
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
	FSlateBrush RoundedBrush(const FLinearColor& Color, float Radius, const FLinearColor& Outline, float OutlineWidth)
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
		ForgeLayout::ApplyAttachDefaults(Slot, Parent->GetChildrenCount());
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
			// 채움 앵커 · 0 크기 = 내용 크기 같은 규칙은 `ForgeLayoutRules.cpp`에(떠 있는 미리보기와 같은 함수)
			ForgeLayout::ApplyCanvasPlacement(CanvasSlot, AnchorText, PosText, SizeText, AlignText);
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
}

#undef LOCTEXT_NAMESPACE
