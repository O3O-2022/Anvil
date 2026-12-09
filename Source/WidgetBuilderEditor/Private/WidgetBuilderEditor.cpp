#include "WidgetBuilderEditorPrivate.h"

#define LOCTEXT_NAMESPACE "WidgetBuilder"

namespace WB
{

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
