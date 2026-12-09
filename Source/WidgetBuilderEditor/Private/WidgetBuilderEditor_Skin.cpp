#include "WidgetBuilderEditorPrivate.h"

#define LOCTEXT_NAMESPACE "WidgetBuilder"

namespace WB
{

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
}

#undef LOCTEXT_NAMESPACE
