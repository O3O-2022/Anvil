// Level Builder

#include "LevelBuilderSpec.h"

namespace LBParse
{
	/** 빈칸으로 가르되 괄호 · 따옴표 안은 안 가른다 — `size(4, 8)`처럼 사이를 띄워 써도 한 토막이다. */
	TArray<FString> Tokenize(const FString& Line)
	{
		TArray<FString> Out;
		FString Current;
		int32 Depth = 0;
		bool bQuote = false;
		for (const TCHAR Ch : Line)
		{
			if (Ch == TEXT('"'))
			{
				bQuote = !bQuote;
				continue;
			}
			if (!bQuote)
			{
				if (Ch == TEXT('('))
				{
					++Depth;
				}
				else if (Ch == TEXT(')'))
				{
					Depth = FMath::Max(0, Depth - 1);
				}
				else if (FChar::IsWhitespace(Ch) && Depth == 0)
				{
					if (!Current.IsEmpty())
					{
						Out.Add(Current);
						Current.Reset();
					}
					continue;
				}
			}
			Current.AppendChar(Ch);
		}
		if (!Current.IsEmpty())
		{
			Out.Add(Current);
		}
		return Out;
	}

	bool Numbers(const FString& Args, TArray<double>& Out)
	{
		TArray<FString> Parts;
		Args.ParseIntoArray(Parts, TEXT(","));
		Out.Reset();
		for (FString Part : Parts)
		{
			Part.TrimStartAndEndInline();
			if (!Part.IsNumeric() && !(Part.StartsWith(TEXT("-")) && Part.RightChop(1).IsNumeric()))
			{
				return false;
			}
			Out.Add(FCString::Atod(*Part));
		}
		return Out.Num() > 0;
	}

	/** `key(args)` → key, args. 괄호가 없으면 거짓. */
	bool SplitCall(const FString& Token, FString& OutKey, FString& OutArgs)
	{
		int32 Open = INDEX_NONE;
		if (!Token.FindChar(TEXT('('), Open) || !Token.EndsWith(TEXT(")")))
		{
			return false;
		}
		OutKey = Token.Left(Open).ToLower();
		OutArgs = Token.Mid(Open + 1, Token.Len() - Open - 2);
		return true;
	}

	FLBShape MirrorOf(const FLBShape& Shape, const FString& Mode)
	{
		FLBShape Out = Shape;
		Out.bMirrored = true;
		if (Mode == TEXT("x"))
		{
			Out.Center.X = -Shape.Center.X;
			Out.Yaw = 180.0 - Shape.Yaw;
		}
		else if (Mode == TEXT("y"))
		{
			Out.Center.Y = -Shape.Center.Y;
			Out.Yaw = -Shape.Yaw;
		}
		else
		{
			Out.Center = -Shape.Center;
			Out.Yaw = Shape.Yaw + 180.0;
		}
		// 팀은 뒤집힌다(0 ↔ 1). 셋째 팀부터는 적어 준 대로 — 두 편 대칭을 셋 이상으로 넓히는 규칙은 없다.
		if (Shape.MirrorTeam != INDEX_NONE)
		{
			Out.Team = Shape.MirrorTeam;
		}
		else if (Shape.Team == 0 || Shape.Team == 1)
		{
			Out.Team = 1 - Shape.Team;
		}
		if (!Shape.Name.IsEmpty())
		{
			Out.Name = Shape.MirrorName.IsEmpty() ? Shape.Name + TEXT("2") : Shape.MirrorName;
		}
		return Out;
	}
}

int32 FLBLevelSpec::CountActors(FName Kind) const
{
	int32 Count = 0;
	for (const FLBShape& Shape : Shapes)
	{
		Count += Shape.Kind == ELBShapeKind::Actor && Shape.ActorKind == Kind ? 1 : 0;
	}
	return Count;
}

bool FLevelBuilderParser::Parse(const FString& Text, FLBLevelSpec& Out, TArray<FString>& OutErrors)
{
	Out = FLBLevelSpec();
	TArray<FString> Lines;
	Text.ParseIntoArray(Lines, TEXT("\n"), false);
	bool bHeader = false;
	TArray<FLBShape> Authored;

	for (int32 Index = 0; Index < Lines.Num(); ++Index)
	{
		const int32 LineNo = Index + 1;
		FString Line = Lines[Index];
		int32 Hash = INDEX_NONE;
		if (Line.FindChar(TEXT('#'), Hash))
		{
			Line.LeftInline(Hash);
		}
		Line.TrimStartAndEndInline();
		if (Line.IsEmpty())
		{
			continue;
		}
		TArray<FString> Tokens = LBParse::Tokenize(Line);
		const FString Kind = Tokens[0].ToLower();
		auto Error = [&OutErrors, LineNo](const FString& Message)
		{
			OutErrors.Add(FString::Printf(TEXT("%d째 줄: %s"), LineNo, *Message));
		};

		if (Kind == TEXT("level"))
		{
			bHeader = true;
			for (int32 T = 1; T < Tokens.Num(); ++T)
			{
				FString Key, Args;
				TArray<double> Nums;
				if (LBParse::SplitCall(Tokens[T], Key, Args))
				{
					if (!LBParse::Numbers(Args, Nums))
					{
						Error(FString::Printf(TEXT("`%s`의 숫자를 못 읽었다"), *Tokens[T]));
						continue;
					}
					if (Key == TEXT("size") && Nums.Num() >= 2)
					{
						Out.Size = FVector2D(FMath::Max(1.0, Nums[0]), FMath::Max(1.0, Nums[1]));
					}
					else if (Key == TEXT("walls"))
					{
						Out.WallHeight = FMath::Max(0.0, Nums[0]);
						Out.WallThickness = Nums.Num() >= 2 ? FMath::Max(0.05, Nums[1]) : Out.WallThickness;
					}
					else
					{
						Error(FString::Printf(TEXT("`Level`이 모르는 `%s`"), *Key));
					}
				}
				else if (Tokens[T].StartsWith(TEXT("mirror=")))
				{
					Out.Mirror = Tokens[T].RightChop(7).ToLower();
					if (Out.Mirror == TEXT("none"))
					{
						Out.Mirror.Reset();
					}
					else if (Out.Mirror != TEXT("x") && Out.Mirror != TEXT("y") && Out.Mirror != TEXT("point"))
					{
						Error(FString::Printf(TEXT("mirror는 x · y · point · none 중 하나다(`%s`)"), *Out.Mirror));
						Out.Mirror.Reset();
					}
				}
				else if (Tokens[T].ToLower() == TEXT("nofloor"))
				{
					Out.bFloor = false;
				}
				else if (Out.Name.IsEmpty())
				{
					Out.Name = Tokens[T];
				}
			}
			continue;
		}

		FLBShape Shape;
		Shape.Line = LineNo;
		bool bHasSize = false;
		if (Kind == TEXT("wall"))
		{
			Shape.Kind = ELBShapeKind::Wall;
			Shape.Size = FVector(10.0, 0.4, 3.0);
		}
		else if (Kind == TEXT("block"))
		{
			Shape.Kind = ELBShapeKind::Block;
			Shape.Size = FVector(2.0, 2.0, 2.0);
		}
		else if (Kind == TEXT("cover"))
		{
			Shape.Kind = ELBShapeKind::CoverLow;
			Shape.Size = FVector(1.0, 1.0, 1.1);
		}
		else if (Kind == TEXT("platform"))
		{
			Shape.Kind = ELBShapeKind::Platform;
			Shape.Size = FVector(4.0, 4.0, 0.3);
		}
		else if (Kind == TEXT("base") || Kind == TEXT("objective") || Kind == TEXT("actor"))
		{
			Shape.Kind = ELBShapeKind::Actor;
			Shape.ActorKind = Kind == TEXT("base") ? FName(TEXT("Base")) : (Kind == TEXT("objective") ? FName(TEXT("Objective")) : NAME_None);
			Shape.Radius = Kind == TEXT("base") ? 4.0 : (Kind == TEXT("objective") ? 8.0 : 0.0);
			Shape.Size = FVector::ZeroVector;
		}
		else
		{
			Error(FString::Printf(TEXT("모르는 종류 `%s` (Level · Wall · Block · Cover · Platform · Base · Objective · Actor)"), *Tokens[0]));
			continue;
		}

		for (int32 T = 1; T < Tokens.Num(); ++T)
		{
			const FString& Token = Tokens[T];
			FString Key, Args;
			TArray<double> Nums;
			if (LBParse::SplitCall(Token, Key, Args))
			{
				if (!LBParse::Numbers(Args, Nums))
				{
					Error(FString::Printf(TEXT("`%s`의 숫자를 못 읽었다"), *Token));
					continue;
				}
				if (Key == TEXT("at") && Nums.Num() >= 2)
				{
					Shape.Center = FVector2D(Nums[0], Nums[1]);
				}
				else if (Key == TEXT("size") && Nums.Num() >= 2)
				{
					Shape.Size.X = FMath::Max(0.05, Nums[0]);
					Shape.Size.Y = FMath::Max(0.05, Nums[1]);
					if (Nums.Num() >= 3)
					{
						Shape.Size.Z = FMath::Max(0.05, Nums[2]);
					}
					bHasSize = true;
				}
				else if (Key == TEXT("z"))
				{
					Shape.Z = Nums[0];
				}
				else if (Key == TEXT("h") || Key == TEXT("height"))
				{
					Shape.Size.Z = FMath::Max(0.05, Nums[0]);
				}
				else if (Key == TEXT("rot") || Key == TEXT("yaw"))
				{
					Shape.Yaw = Nums[0];
					Shape.bHasYaw = true;
				}
				else if (Key == TEXT("radius"))
				{
					Shape.Radius = FMath::Max(0.1, Nums[0]);
				}
				else
				{
					Error(FString::Printf(TEXT("모르는 `%s(…)`"), *Key));
				}
				continue;
			}
			int32 Equals = INDEX_NONE;
			if (Token.FindChar(TEXT('='), Equals))
			{
				const FString Name = Token.Left(Equals);
				const FString Value = Token.RightChop(Equals + 1);
				const FString Lower = Name.ToLower();
				if (Lower == TEXT("team"))
				{
					Shape.Team = FCString::Atoi(*Value);
				}
				else if (Lower == TEXT("name"))
				{
					Shape.Name = Value;
				}
				else if (Lower == TEXT("mirrorname"))
				{
					Shape.MirrorName = Value;
				}
				else if (Lower == TEXT("mirrorteam"))
				{
					Shape.MirrorTeam = FCString::Atoi(*Value);
				}
				else
				{
					// 모르는 이름=값은 게임 액터의 속성이다(`bBlockWhenEnemyNear=false`).
					Shape.Props.Add(Name, Value);
				}
				continue;
			}
			const FString Word = Token.ToLower();
			if (Word == TEXT("nomirror"))
			{
				Shape.bNoMirror = true;
			}
			else if (Shape.Kind == ELBShapeKind::CoverLow && Word == TEXT("low"))
			{
				Shape.Kind = ELBShapeKind::CoverLow;
				Shape.Size.Z = 1.1;
			}
			else if ((Shape.Kind == ELBShapeKind::CoverLow || Shape.Kind == ELBShapeKind::CoverHigh) && Word == TEXT("high"))
			{
				Shape.Kind = ELBShapeKind::CoverHigh;
				Shape.Size.Z = 3.0;
			}
			else if (Shape.Kind == ELBShapeKind::Actor && Shape.ActorKind.IsNone())
			{
				// `Actor Crate …` — 첫 낱말이 설정의 종류 이름이다.
				Shape.ActorKind = FName(*Token);
			}
			else if (Shape.Name.IsEmpty())
			{
				// `Objective A …` — 첫 낱말이 이름이다.
				Shape.Name = Token;
			}
			else
			{
				Error(FString::Printf(TEXT("무엇인지 모르는 `%s`"), *Token));
			}
		}
		if (Shape.Kind == ELBShapeKind::Actor && Shape.ActorKind.IsNone())
		{
			Error(TEXT("`Actor` 뒤에 종류 이름이 없다(설정의 Kinds에 적은 이름)"));
			continue;
		}
		if ((Shape.Kind == ELBShapeKind::Wall || Shape.Kind == ELBShapeKind::Block || Shape.Kind == ELBShapeKind::Platform) && !bHasSize)
		{
			Error(TEXT("크기(`size(가로,세로[,높이])`)가 없다 — 기본 크기로 세운다"));
		}
		// 본진은 방향을 안 적으면 맵 가운데를 본다 — 나오자마자 벽을 보고 서면 방향을 다시 잡아야 한다.
		if (Shape.Kind == ELBShapeKind::Actor && Shape.ActorKind == TEXT("Base") && !Shape.bHasYaw && !Shape.Center.IsNearlyZero())
		{
			Shape.Yaw = FMath::RadiansToDegrees(FMath::Atan2(-Shape.Center.Y, -Shape.Center.X));
		}
		Authored.Add(Shape);
	}

	if (!bHeader)
	{
		OutErrors.Add(TEXT("`Level 이름 size(가로,세로)` 줄이 없다 — 60×40m로 친다"));
	}

	// 대칭을 펼친다. 축 위(자기 자신과 겹치는 자리)에 놓인 것은 하나만.
	for (const FLBShape& Shape : Authored)
	{
		Out.Shapes.Add(Shape);
		if (Out.Mirror.IsEmpty() || Shape.bNoMirror)
		{
			continue;
		}
		const FLBShape Mirrored = LBParse::MirrorOf(Shape, Out.Mirror);
		if (!Mirrored.Center.Equals(Shape.Center, 0.01))
		{
			Out.Shapes.Add(Mirrored);
		}
	}

	// 울타리 넷.
	if (Out.WallHeight > 0.0)
	{
		const double HalfX = Out.Size.X * 0.5;
		const double HalfY = Out.Size.Y * 0.5;
		const double T = Out.WallThickness;
		const FVector2D Centers[4] = { FVector2D(HalfX, 0.0), FVector2D(-HalfX, 0.0), FVector2D(0.0, HalfY), FVector2D(0.0, -HalfY) };
		const FVector Sizes[4] = { FVector(T, Out.Size.Y + T, Out.WallHeight), FVector(T, Out.Size.Y + T, Out.WallHeight),
			FVector(Out.Size.X + T, T, Out.WallHeight), FVector(Out.Size.X + T, T, Out.WallHeight) };
		for (int32 Side = 0; Side < 4; ++Side)
		{
			FLBShape Wall;
			Wall.Kind = ELBShapeKind::Wall;
			Wall.Center = Centers[Side];
			Wall.Size = Sizes[Side];
			Out.Shapes.Add(Wall);
		}
	}
	return OutErrors.Num() == 0;
}
