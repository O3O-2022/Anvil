#include "ForgeLang.h"

#include "Interfaces/IPluginManager.h"
#include "Internationalization/Culture.h"
#include "Internationalization/Internationalization.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace
{
	/** 틀 줄 — 원문을 `%…` 자리에서 자른 조각들. 조각 사이가 아무 글이나 받는다. */
	struct FPattern
	{
		TArray<FString> Pieces;
		FString English;
	};

	struct FTable
	{
		bool bLoaded = false;
		int32 English = -1;
		TMap<FString, FString> Exact;
		TArray<FPattern> Patterns;
	};

	FTable& Table()
	{
		static FTable Instance;
		return Instance;
	}

	/** `%s` `%d` `%.1f` `%-28s` … 의 길이(아니면 0) */
	int32 SpecLength(const FString& S, int32 At)
	{
		if (S[At] != TEXT('%') || At + 1 >= S.Len())
		{
			return 0;
		}
		int32 i = At + 1;
		while (i < S.Len() && (FChar::IsDigit(S[i]) || S[i] == TEXT('-') || S[i] == TEXT('.')))
		{
			++i;
		}
		return i < S.Len() && FCString::Strchr(TEXT("sdif"), S[i]) ? i + 1 - At : 0;
	}

	TArray<FString> SplitPieces(const FString& S)
	{
		TArray<FString> Pieces;
		FString Piece;
		for (int32 i = 0; i < S.Len();)
		{
			if (const int32 Len = SpecLength(S, i))
			{
				Pieces.Add(Piece);
				Piece.Reset();
				i += Len;
				continue;
			}
			Piece.AppendChar(S[i++]);
		}
		Pieces.Add(Piece);
		return Pieces;
	}

	/** 조각을 왼쪽부터 맞추고 사이 글을 담는다. 조각 사이는 가장 짧게 — 마지막 자리만 끝까지 */
	bool Match(const FPattern& Pattern, const FString& S, TArray<FString>& Captures)
	{
		// FString의 StartsWith · EndsWith는 빈 조각에 거짓을 돌려준다 — 값으로 시작하거나 끝나는 줄이 하나도 안 맞았다
		if (!Pattern.Pieces[0].IsEmpty() && !S.StartsWith(Pattern.Pieces[0], ESearchCase::CaseSensitive))
		{
			return false;
		}
		int32 At = Pattern.Pieces[0].Len();
		for (int32 p = 1; p < Pattern.Pieces.Num(); ++p)
		{
			const FString& Piece = Pattern.Pieces[p];
			int32 Found;
			if (p == Pattern.Pieces.Num() - 1)
			{
				if ((!Piece.IsEmpty() && !S.EndsWith(Piece, ESearchCase::CaseSensitive)) || S.Len() - Piece.Len() < At)
				{
					return false;
				}
				Found = S.Len() - Piece.Len();
			}
			else
			{
				Found = Piece.IsEmpty() ? At : S.Find(Piece, ESearchCase::CaseSensitive, ESearchDir::FromStart, At);
				if (Found == INDEX_NONE)
				{
					return false;
				}
			}
			Captures.Add(S.Mid(At, Found - At));
			At = Found + Piece.Len();
		}
		return At == S.Len();
	}

	FString Unescape(const FString& S)
	{
		return S.Replace(TEXT("\\n"), TEXT("\n")).Replace(TEXT("\\t"), TEXT("\t"));
	}

	void Load()
	{
		FTable& T = Table();
		T.bLoaded = true;
		T.Exact.Reset();
		T.Patterns.Reset();
		const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("Forge"));
		if (!Plugin.IsValid())
		{
			return;
		}
		TArray<FString> Lines;
		FFileHelper::LoadFileToStringArray(Lines, *FPaths::Combine(Plugin->GetBaseDir(), TEXT("Resources/Lang/en.tsv")));
		for (const FString& Line : Lines)
		{
			FString Korean, English;
			if (Line.StartsWith(TEXT("#")) || !Line.Split(TEXT("\t"), &Korean, &English))
			{
				continue;
			}
			Korean = Unescape(Korean);
			English = Unescape(English);
			TArray<FString> Pieces = SplitPieces(Korean);
			if (Pieces.Num() == 1)
			{
				T.Exact.Add(Korean, English);
			}
			else
			{
				T.Patterns.Add({ MoveTemp(Pieces), English });
			}
		}
		// 긴 틀부터 — "%s: %s"처럼 짧은 틀이 더 맞는 긴 틀을 가로채지 않게
		T.Patterns.Sort([](const FPattern& A, const FPattern& B)
		{
			int32 LenA = 0, LenB = 0;
			for (const FString& P : A.Pieces) { LenA += P.Len(); }
			for (const FString& P : B.Pieces) { LenB += P.Len(); }
			return LenA > LenB;
		});
	}

	FString Fill(const FString& English, const TArray<FString>& Captures)
	{
		// 자리를 바꾸는 줄은 {1} {2} …
		if (English.Contains(TEXT("{1}")))
		{
			FString Out = English;
			for (int32 i = 0; i < Captures.Num(); ++i)
			{
				Out = Out.Replace(*FString::Printf(TEXT("{%d}"), i + 1), *FForgeLang::Tr(Captures[i]));
			}
			return Out;
		}
		FString Out;
		int32 Next = 0;
		for (int32 i = 0; i < English.Len();)
		{
			if (const int32 Len = SpecLength(English, i))
			{
				Out += Next < Captures.Num() ? FForgeLang::Tr(Captures[Next++]) : FString();
				i += Len;
				continue;
			}
			Out.AppendChar(English[i++]);
		}
		return Out;
	}
}

bool FForgeLang::IsEnglish()
{
	FTable& T = Table();
	if (T.English < 0)
	{
		const FString Setting = GetLanguageSetting();
		T.English = Setting == TEXT("en") ? 1
			: Setting == TEXT("ko") ? 0
			: FInternationalization::Get().GetCurrentLanguage()->GetTwoLetterISOLanguageName() == TEXT("ko") ? 0 : 1;
	}
	return T.English == 1;
}

FString FForgeLang::GetLanguageSetting()
{
	FString Setting = TEXT("auto");
	if (GConfig)
	{
		GConfig->GetString(TEXT("Anvil"), TEXT("Language"), Setting, GEditorPerProjectIni);
	}
	return Setting.ToLower();
}

void FForgeLang::SetLanguage(const FString& Code)
{
	if (GConfig)
	{
		GConfig->SetString(TEXT("Anvil"), TEXT("Language"), *Code.ToLower(), GEditorPerProjectIni);
	}
	Table().English = -1;
}

void FForgeLang::Reload()
{
	Load();
	Table().English = -1;
}

FString FForgeLang::Tr(const FString& Korean)
{
	if (Korean.IsEmpty() || !IsEnglish())
	{
		return Korean;
	}
	// 파일에서 읽은 첫 줄의 BOM
	if (Korean[0] == 0xFEFF)
	{
		return Tr(Korean.Mid(1));
	}
	FTable& T = Table();
	if (!T.bLoaded)
	{
		Load();
	}
	if (const FString* Found = T.Exact.Find(Korean))
	{
		return *Found;
	}
	// 한글이 없는 글(경로 · 숫자 · 영어 이름)은 틀을 볼 것도 없다 — 큰 목록을 찍을 때 줄마다 표 전체를 훑지 않게
	bool bHangul = false;
	for (const TCHAR C : Korean)
	{
		bHangul |= C >= 0xAC00 && C <= 0xD7A3;
	}
	if (!bHangul)
	{
		return Korean;
	}
	TArray<FString> Captures;
	for (const FPattern& Pattern : T.Patterns)
	{
		Captures.Reset();
		if (Match(Pattern, Korean, Captures))
		{
			return Fill(Pattern.English, Captures);
		}
	}
	return Korean;
}
