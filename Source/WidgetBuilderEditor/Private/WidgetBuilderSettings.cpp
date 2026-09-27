// Widget Builder — 설정.

#include "WidgetBuilderSettings.h"

FString UWidgetBuilderSettings::ResolvePrefix(const FString& Arg)
{
	return Arg.IsEmpty() ? GetDefault<UWidgetBuilderSettings>()->DefaultPrefix : Arg;
}

FString UWidgetBuilderSettings::ResolveFolder(const FString& Arg)
{
	return Arg.IsEmpty() ? GetDefault<UWidgetBuilderSettings>()->DefaultFolder : Arg;
}
