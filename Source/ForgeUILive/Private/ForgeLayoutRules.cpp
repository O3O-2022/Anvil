// Forge — 명세 한 줄 규칙의 유일한 출처(굽기 · 미리보기 공용). 까닭은 헤더 머리에.

#include "ForgeLayoutRules.h"

#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/OverlaySlot.h"
#include "Components/PanelSlot.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/Widget.h"

namespace ForgeLayout
{
	bool ParseLine(const FString& Raw, FLine& Out)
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
		const FString Body = Raw.RightChop(Index).TrimEnd();
		if (Body.IsEmpty() || Body.StartsWith(TEXT("#")))
		{
			return false;
		}
		Out.Indent = Spaces / 2;

		/**
		 * **따옴표 안의 빈칸으로는 나누지 않는다.** 빈칸마다 쪼개면 `text="매치 모드"`가 두 낱말이 되어 글자로는 앞의 `매치`만 들어가고
		 * 뒤의 `모드"`는 정체불명의 플래그로 버려졌다 — 한국어 라벨은 대부분 두 낱말 이상이다.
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
			const FString& Each = Words[Word];
			if (Each.StartsWith(TEXT("@")))
			{
				Out.Options.Add(TEXT("anchor"), Each.RightChop(1));
				continue;
			}
			int32 Bracket = INDEX_NONE;
			if (Each.FindChar(TEXT('('), Bracket) && Each.EndsWith(TEXT(")")))
			{
				Out.Options.Add(Each.Left(Bracket).ToLower(), Each.Mid(Bracket + 1, Each.Len() - Bracket - 2));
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

	FMargin MarginFrom(const FString& In)
	{
		const TArray<float> N = Numbers(In);
		return N.Num() == 4 ? FMargin(N[0], N[1], N[2], N[3]) : (N.Num() == 2 ? FMargin(N[0], N[1]) : FMargin(N.Num() == 1 ? N[0] : 0.f));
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

	void ApplyCanvasPlacement(UCanvasPanelSlot* CanvasSlot, const FString& AnchorText, const FString& PosText, const FString& SizeText, const FString& AlignText)
	{
		if (!CanvasSlot)
		{
			return;
		}
		FAnchors Anchors;
		const TArray<float> AnchorNumbers = Numbers(AnchorText);
		const bool bPreset = AnchorPreset(AnchorText, Anchors);
		if (bPreset || AnchorNumbers.Num() == 2 || AnchorNumbers.Num() == 4)
		{
			if (!bPreset)
			{
				Anchors = AnchorNumbers.Num() == 2 ? FAnchors(AnchorNumbers[0], AnchorNumbers[1])
				                                   : FAnchors(AnchorNumbers[0], AnchorNumbers[1], AnchorNumbers[2], AnchorNumbers[3]);
			}
			CanvasSlot->SetAnchors(Anchors);

			/**
			 * **채우는 앵커에서도 `pos()`와 `size()`를 읽는다.** 예전에는 여백을 0으로 밀어 `@TopFill size(0,42)`가 높이 0,
			 * `@LeftFill pos(0,42) size(340,0)`이 폭 0이 됐다 — 크기 0인 판은 그려지지도 눌리지도 않는다(메인 메뉴가 왼쪽 위에 뭉침).
			 * 캔버스 채움 칸에서 여백 네 값의 뜻은 축마다 다르다: 채우는 축은 양쪽 여백(`size()`의 그 축 값 — 안 적으면 0),
			 * 한 점인 축은 왼쪽/위 = 자리 · 오른쪽/아래 = 크기. 채우는 축의 반대쪽을 늘 0으로 밀었을 때는 `@Fill pos(56,206)`이
			 * 오른쪽 · 아래 끝까지 붙어 바닥 단추를 덮었다(2026-10-07).
			 */
			const bool bFillX = !FMath::IsNearlyEqual(Anchors.Minimum.X, Anchors.Maximum.X);
			const bool bFillY = !FMath::IsNearlyEqual(Anchors.Minimum.Y, Anchors.Maximum.Y);
			if (bFillX || bFillY)
			{
				const TArray<float> FillPos = Numbers(PosText);
				const TArray<float> FillSize = Numbers(SizeText);
				FMargin Offsets;
				Offsets.Left = FillPos.Num() == 2 ? FillPos[0] : 0.f;
				Offsets.Top = FillPos.Num() == 2 ? FillPos[1] : 0.f;
				Offsets.Right = FillSize.Num() == 2 ? FillSize[0] : 0.f;
				Offsets.Bottom = FillSize.Num() == 2 ? FillSize[1] : 0.f;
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

	void ApplyAttachDefaults(UPanelSlot* Slot, int32 ChildCountAfterAdd)
	{
		if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(Slot))
		{
			CanvasSlot->SetAutoSize(true);
			CanvasSlot->SetPosition(FVector2D(40.f, 40.f + 40.f * (ChildCountAfterAdd - 1)));
		}
		else if (UVerticalBoxSlot* BoxSlot = Cast<UVerticalBoxSlot>(Slot))
		{
			BoxSlot->SetPadding(FMargin(0.f, 4.f));
		}
	}

	void ApplySlotRules(UWidget* Widget, const FLine& Line, bool bOuter, TArray<FString>& Problems)
	{
		if (!Widget)
		{
			return;
		}
		if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(Widget->Slot))
		{
			ApplyCanvasPlacement(CanvasSlot, Line.Options.FindRef(TEXT("anchor")), Line.Options.FindRef(TEXT("pos")),
			                     Line.Options.FindRef(TEXT("size")), Line.Options.FindRef(TEXT("align")));
		}
		else if (bOuter && (Line.Options.Contains(TEXT("anchor")) || Line.Options.Contains(TEXT("pos")) || Line.Options.Contains(TEXT("align"))))
		{
			// **조용히 무시하지 않는다.** 상자(VBox · HBox · Overlay) 안에서는 아무 일도 안 일어나는데, 말해 주지 않으면 화면에 띄워 보기
			// 전까지 알 수가 없다 — 조준선이 가운데가 아니었던 것이 이것이었다.
			Problems.Add(FString::Printf(TEXT("`%s`: 부모가 캔버스가 아니라 `@앵커` · `pos` · `align`이 무시된다 — 부모를 `Canvas`로 바꾸거나 이 지정을 빼라"),
			                             *Widget->GetName()));
		}

		const FString* Pad = Line.Options.Find(TEXT("pad"));
		/**
		 * `fill` = 남는 자리를 나눠 갖는다(무게 1), `fill(1.5)` = 무게를 정해서. 비율을 못 적던 때는 세 기둥 창을 1920 기준 좌표로 박아
		 * 16:10(UI 폭 1728)에서 오른쪽 기둥이 가운데 기둥을 덮었다(2026-10-07).
		 */
		const FString* FillWeight = Line.Options.Find(TEXT("fill"));
		const bool bFill = Line.Flags.Contains(TEXT("fill")) || FillWeight != nullptr;
		const float FillValue = FillWeight ? FMath::Max(0.05f, FCString::Atof(**FillWeight)) : 1.f;
		if (UVerticalBoxSlot* VSlot = Cast<UVerticalBoxSlot>(Widget->Slot))
		{
			if (Pad)
			{
				VSlot->SetPadding(MarginFrom(*Pad));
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
			HSlot->SetPadding(Pad ? MarginFrom(*Pad) : FMargin(4.f, 0.f));
			/**
			 * 가로 상자 안은 세로 가운데가 기본이다(글자 · 단추가 한 줄에 맞게). **목록 기둥**은 위에 붙여야 한다 — 두 기둥의 줄 수가
			 * 다르면 짧은 쪽이 가운데로 내려와 머리글 높이가 서로 어긋났다. `top` · `bottom` · `vfill`.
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
		 * **겹쳐 놓은 칸은 채우는 것이 기본이다.** 오버레이 칸의 기본은 왼쪽 위 붙이기라 그 안에 넣은 막대가 제 내용만 한 크기로
		 * 구석에 그려졌다(체력 막대가 초록 조각 하나). 겹쳐 놓는 까닭은 뒤에 깔려는 것이니 채우는 쪽이 맞다. 가운데는 `center`.
		 */
		if (UOverlaySlot* AsOverlay = Cast<UOverlaySlot>(Widget->Slot))
		{
			const bool bCenter = Line.Flags.Contains(TEXT("center"));
			AsOverlay->SetHorizontalAlignment(bCenter ? HAlign_Center : HAlign_Fill);
			AsOverlay->SetVerticalAlignment(bCenter ? VAlign_Center : VAlign_Fill);
			if (Pad)
			{
				AsOverlay->SetPadding(MarginFrom(*Pad));
			}
		}

		// `margin()`은 칸 여백만 — 테두리의 `pad()`는 안쪽 여백과 칸 여백을 같이 줘서 "안은 넉넉하고 칸끼리는 붙은" 모양을 못 적었다.
		if (const FString* MarginValue = Line.Options.Find(TEXT("margin")))
		{
			if (UVerticalBoxSlot* AsVertical = Cast<UVerticalBoxSlot>(Widget->Slot))
			{
				AsVertical->SetPadding(MarginFrom(*MarginValue));
			}
			else if (UHorizontalBoxSlot* AsHorizontal = Cast<UHorizontalBoxSlot>(Widget->Slot))
			{
				AsHorizontal->SetPadding(MarginFrom(*MarginValue));
			}
		}
	}

	FString LiteralBaseName(const FLine& Line)
	{
		const FString* Style = Line.Options.Find(TEXT("style"));
		return TEXT("L_") + (Style && !Style->IsEmpty() ? *Style : Line.Token);
	}
}
