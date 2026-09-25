// Widget Builder — 창을 다른 모듈(Forge 작업대)에 끼워 넣는 창구.

#pragma once

#include "CoreMinimal.h"

class SWidget;

/** 위젯 빌더 창 하나를 새로 만든다. Forge 작업대의 "위젯" 탭이 이것을 품는다 — 창을 두 벌 만들지 않으려고. */
WIDGETBUILDEREDITOR_API TSharedRef<SWidget> MakeWidgetBuilderPanel();
