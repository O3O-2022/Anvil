#include "WidgetBuilderEditorPrivate.h"

#define LOCTEXT_NAMESPACE "WidgetBuilder"

namespace WB
{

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
}

#undef LOCTEXT_NAMESPACE
