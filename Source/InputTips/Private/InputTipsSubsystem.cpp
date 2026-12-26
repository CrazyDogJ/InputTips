// Fill out your copyright notice in the Description page of Project Settings.

#include "InputTipsSubsystem.h"

#include "Engine/LocalPlayer.h"
#include "EnhancedActionKeyMapping.h"
#include "EnhancedInputSubsystems.h"
#include "Internationalization/Internationalization.h"
#include "PlayerMappableKeySettings.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

void UInputTipsSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Collection.InitializeDependency<UEnhancedInputLocalPlayerSubsystem>();

	EnhancedInputSubsystem = GetLocalPlayer()->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>();
	if (EnhancedInputSubsystem)
	{
		EnhancedInputSubsystem->ControlMappingsRebuiltDelegate.AddUniqueDynamic(this, &UInputTipsSubsystem::RebuildFastQueryMap);
		FInternationalization::Get().OnCultureChanged().AddUObject(this, &UInputTipsSubsystem::RebuildFastQueryMap);
		RebuildFastQueryMap();
	}
}

void UInputTipsSubsystem::Deinitialize()
{
	if (FInternationalization::IsAvailable())
	{
		FInternationalization::Get().OnCultureChanged().RemoveAll(this);
	}
	if (EnhancedInputSubsystem)
	{
		EnhancedInputSubsystem->ControlMappingsRebuiltDelegate.RemoveDynamic(this, &UInputTipsSubsystem::RebuildFastQueryMap);
	}
	FastQueryMap.Empty();
	CachedMappings.Empty();
	ReferencedTags.Reset();
	DisplayingInputTipsDataAssets.Empty();
	DisplayingInputTips.Empty();
	OnDisplayKeysAddedEvent.Clear();
	OnDisplayKeysRemovedEvent.Clear();
	OnInputTipsChangedEvent.Clear();

	EnhancedInputSubsystem = nullptr;
	Super::Deinitialize();
}

void UInputTipsSubsystem::PlayerControllerChanged(APlayerController* NewPlayerController)
{
	Super::PlayerControllerChanged(NewPlayerController);
	RebuildFastQueryMap();
}

void UInputTipsSubsystem::RebuildFastQueryMap()
{
	TRACE_CPUPROFILER_EVENT_SCOPE(InputTips_RebuildMappings);
	FastQueryMap.Reset();
	CachedMappings.Reset();
	if (EnhancedInputSubsystem)
	{
		const auto Mappings = EnhancedInputSubsystem->GetAllPlayerMappableActionKeyMappings();
		FastQueryMap.Reserve(Mappings.Num());
		CachedMappings.SetNum(Mappings.Num());
		for (int32 Index = 0; Index < Mappings.Num(); ++Index)
		{
			const auto& Mapping = Mappings[Index];
			if (const auto* Settings = Mapping.GetPlayerMappableKeySettings())
			{
				// Keep the existing last-mapping-wins policy for duplicate names.
				FastQueryMap.Add(Settings->Name, Index);
				CachedMappings[Index] = {Mapping.Key.GetDisplayName(false), Settings->DisplayName};
			}
		}
	}
	// An empty snapshot must also clear the old labels in the HUD.
	OnInputTipsChangedEvent.Broadcast();
}

const UInputTipsSubsystem::FCachedMapping* UInputTipsSubsystem::FindMapping(FName KeyName) const
{
	const int32* Index = FastQueryMap.Find(KeyName);
	return Index && CachedMappings.IsValidIndex(*Index) ? &CachedMappings[*Index] : nullptr;
}

void UInputTipsSubsystem::RebuildReferencedTags()
{
	ReferencedTags.Reset();
	for (const auto& Pair : DisplayingInputTips)
	{
		for (const auto& Tip : Pair.Value.TipsTagQuery)
		{
			for (const FGameplayTag& Tag : Tip.Query.GetGameplayTagArray())
			{
				ReferencedTags.AddTag(Tag);
			}
		}
	}
}

void UInputTipsSubsystem::RefreshInputTips()
{
	RebuildReferencedTags();
	OnInputTipsChangedEvent.Broadcast();
}

void UInputTipsSubsystem::NotifyInputTipTagChanged(FGameplayTag ChangedTag)
{
	// A child tag also affects queries against its parents.
	if (ChangedTag.MatchesAny(ReferencedTags))
	{
		OnInputTipsChangedEvent.Broadcast();
	}
}

void UInputTipsSubsystem::AddInputTipsDataAsset(UInputTipsDataAsset* InputTipsDataAsset)
{
	if (!InputTipsDataAsset)
	{
		return;
	}

	DisplayingInputTipsDataAssets.Add(InputTipsDataAsset);
	TArray<FName> NewKeyNames;
	for (const auto& InputTip : InputTipsDataAsset->DisplayInputTips)
	{
		bool bIsNew;
		AppendInputTips(InputTipsDataAsset->IdentityName, InputTip.Key, InputTip.Value, bIsNew);
		if (bIsNew)
		{
			NewKeyNames.Add(InputTip.Key);
		}
	}
	OnDisplayKeysAddedEvent.Broadcast(NewKeyNames);
	// Existing keys can acquire new rules without adding a widget.
	RefreshInputTips();
}

void UInputTipsSubsystem::RemoveInputTipsDataAsset(UInputTipsDataAsset* InputTipsDataAsset)
{
	if (!InputTipsDataAsset)
	{
		return;
	}

	DisplayingInputTipsDataAssets.Remove(InputTipsDataAsset);
	RemoveInputTipsByName(InputTipsDataAsset->IdentityName);
}

void UInputTipsSubsystem::AddSingleInputTips(const FName IdentityName, const FName KeyName,
	const FTagInputTipsArray& InTipsQuery)
{
	bool bIsNew;
	AppendInputTips(IdentityName, KeyName, InTipsQuery, bIsNew);
	if (bIsNew)
	{
		OnDisplayKeysAddedEvent.Broadcast({KeyName});
	}
	if (bIsNew || (IdentityName.IsValid() && KeyName.IsValid() && !InTipsQuery.TipsTagQuery.IsEmpty()))
	{
		RefreshInputTips();
	}
}

void UInputTipsSubsystem::RemoveInputTipsByName(const FName IdentityName)
{
	TArray<FName> RemovedKeyNames;
	const bool bChanged = EraseInputTips(IdentityName, RemovedKeyNames);
	if (!RemovedKeyNames.IsEmpty())
	{
		OnDisplayKeysRemovedEvent.Broadcast(RemovedKeyNames);
	}
	if (bChanged)
	{
		RefreshInputTips();
	}
}

void UInputTipsSubsystem::SetKeyAutoClear(const FName KeyName, const bool bAutoClear)
{
	if (const auto Found = DisplayingInputTips.Find(KeyName))
	{
		Found->bAutoClear = bAutoClear;
	}
}

void UInputTipsSubsystem::AddInputTips(const FName& IdentityName, const FName& KeyName,
	const FTagInputTipsArray& InTipsQuery, bool& bIsNew)
{
	AppendInputTips(IdentityName, KeyName, InTipsQuery, bIsNew);
	RefreshInputTips();
}

void UInputTipsSubsystem::AppendInputTips(FName IdentityName, FName KeyName,
	const FTagInputTipsArray& InTipsQuery, bool& bIsNew)
{
	bIsNew = false;
	if (!IdentityName.IsValid() || !KeyName.IsValid())
	{
		return;
	}

	auto Copy = InTipsQuery.TipsTagQuery;
	for (auto& Tip : Copy)
	{
		Tip.IdentityName = IdentityName;
	}
	if (auto* FoundTips = DisplayingInputTips.Find(KeyName))
	{
		FoundTips->TipsTagQuery.Append(MoveTemp(Copy));
	}
	else
	{
		DisplayingInputTips.Add(KeyName, FTagInputTipsArray(InTipsQuery.bAutoClear, MoveTemp(Copy)));
		bIsNew = true;
	}
}

void UInputTipsSubsystem::RemoveInputTips(const FName& IdentityName, TArray<FName>& EmptyTips)
{
	if (EraseInputTips(IdentityName, EmptyTips))
	{
		RefreshInputTips();
	}
}

bool UInputTipsSubsystem::EraseInputTips(FName IdentityName, TArray<FName>& EmptyTips)
{
	EmptyTips.Reset();
	bool bChanged = false;
	for (auto& Tip : DisplayingInputTips)
	{
		const int32 Removed = Tip.Value.TipsTagQuery.RemoveAll([IdentityName](const FTagInputTips& InTips)
		{
			return InTips.IdentityName == IdentityName;
		});
		bChanged |= Removed > 0;
		if (Tip.Value.TipsTagQuery.IsEmpty() && Tip.Value.bAutoClear)
		{
			EmptyTips.Add(Tip.Key);
		}
	}
	for (const FName Name : EmptyTips)
	{
		DisplayingInputTips.Remove(Name);
	}
	return bChanged || !EmptyTips.IsEmpty();
}

bool UInputTipsSubsystem::GetMappingKeyName(FName KeyName, FText& DisplayKeyName)
{
	const FCachedMapping* Mapping = FindMapping(KeyName);
	DisplayKeyName = Mapping ? Mapping->KeyLabel : FText::GetEmpty();
	return Mapping != nullptr;
}

bool UInputTipsSubsystem::GetMappingDisplayName(FName KeyName, const UObject* TagsContainerObject,
	FText& DisplayName, bool& bShouldDisplay)
{
	FText UnusedKey;
	return ResolveInputTip(KeyName, TagsContainerObject, UnusedKey, DisplayName, bShouldDisplay);
}

bool UInputTipsSubsystem::ResolveInputTip(FName KeyName, const UObject* TagsContainerObject,
	FText& DisplayKeyName, FText& DisplayName, bool& bShouldDisplay) const
{
	TRACE_CPUPROFILER_EVENT_SCOPE(InputTips_ResolveRow);
	const FCachedMapping* Mapping = FindMapping(KeyName);
	if (!Mapping)
	{
		DisplayKeyName = FText::GetEmpty();
		DisplayName = FText::GetEmpty();
		bShouldDisplay = false;
		return false;
	}

	DisplayKeyName = Mapping->KeyLabel;
	DisplayName = Mapping->DefaultTip;
	bShouldDisplay = true;
	if (const FTagInputTipsArray* Rules = DisplayingInputTips.Find(KeyName))
	{
		Rules->GetDisplayTips(TagsContainerObject, DisplayName, bShouldDisplay);
	}
	return true;
}

bool UInputTipsSubsystem::QueryDisplayInputTips(FName KeyName, const UObject* TagsContainerObject,
	FText& DisplayInputTips, bool& bShouldDisplay)
{
	DisplayInputTips = FText::GetEmpty();
	bShouldDisplay = false;
	const FTagInputTipsArray* Rules = DisplayingInputTips.Find(KeyName);
	return Rules && Rules->GetDisplayTips(TagsContainerObject, DisplayInputTips, bShouldDisplay);
}
