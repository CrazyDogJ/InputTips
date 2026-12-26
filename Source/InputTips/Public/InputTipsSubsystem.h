// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "InputTipsDataAsset.h"
#include "Subsystems/LocalPlayerSubsystem.h"
#include "InputTipsSubsystem.generated.h"

class UInputTipsDataAsset;
class UEnhancedInputLocalPlayerSubsystem;
class UInputMappingContext;
struct FEnhancedActionKeyMapping;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnDisplayKeyChangedDelegate, const TArray<FName>&, ChangedArray);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnInputTipsChanged);

UCLASS()
class INPUTTIPS_API UInputTipsSubsystem : public ULocalPlayerSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void PlayerControllerChanged(APlayerController* NewPlayerController) override;

	UFUNCTION()
	void RebuildFastQueryMap();
	
	TMap<FName, int32> FastQueryMap;
	
	UPROPERTY()
	UEnhancedInputLocalPlayerSubsystem* EnhancedInputSubsystem;
	
	UPROPERTY(BlueprintReadOnly)
	TArray<UInputTipsDataAsset*> DisplayingInputTipsDataAssets;
	
	UPROPERTY(BlueprintReadOnly)
	TMap<FName, FTagInputTipsArray> DisplayingInputTips;
	
	UPROPERTY(BlueprintAssignable)
	FOnDisplayKeyChangedDelegate OnDisplayKeysAddedEvent;

	UPROPERTY(BlueprintAssignable)
	FOnDisplayKeyChangedDelegate OnDisplayKeysRemovedEvent;

	/** Refresh existing rows after structural notifications, remapping or a relevant tag change. */
	UPROPERTY(BlueprintAssignable, Category = "Input Tips")
	FOnInputTipsChanged OnInputTipsChangedEvent;

	/** Call when the tag source changes or after modifying an external source of tip data. */
	UFUNCTION(BlueprintCallable, Category = "Input Tips")
	void RefreshInputTips();

	/** The project owns the tag source. This plugin has no dependency on GAS. */
	void NotifyInputTipTagChanged(FGameplayTag ChangedTag);

	UFUNCTION(BlueprintCallable, Category = "Input Tips")
	void AddInputTipsDataAsset(UInputTipsDataAsset* InputTipsDataAsset);

	UFUNCTION(BlueprintCallable, Category = "Input Tips")
	void RemoveInputTipsDataAsset(UInputTipsDataAsset* InputTipsDataAsset);

	UFUNCTION(BlueprintCallable, Category = "Input Tips")
	void AddSingleInputTips(FName IdentityName, FName KeyName, const FTagInputTipsArray& InTipsQuery);
	
	UFUNCTION(BlueprintCallable, Category = "Input Tips")
	void RemoveInputTipsByName(FName IdentityName);
	
	UFUNCTION(BlueprintCallable, Category = "Input Tips")
	void SetKeyAutoClear(FName KeyName, bool bAutoClear);
	
	void AddInputTips(const FName& IdentityName, const FName& KeyName, const FTagInputTipsArray& InTipsQuery, bool& bIsNew);
	void RemoveInputTips(const FName& IdentityName, TArray<FName>& EmptyTips);
	
	UFUNCTION(BlueprintPure, Category = "Input Tips")
	bool GetMappingDisplayName(FName KeyName, const UObject* TagsContainerObject, FText& DisplayName, bool& bShouldDisplay);

	// Get mappable input datas by fast mapping query in enhanced input subsystem.
	UFUNCTION(BlueprintPure, Category = "Input Tips")
	bool GetMappingKeyName(FName KeyName, FText& DisplayKeyName);

	/** Resolve both texts once per row. False means that the mapping is currently unavailable. */
	UFUNCTION(BlueprintCallable, BlueprintPure = false, Category = "Input Tips")
	bool ResolveInputTip(FName KeyName, const UObject* TagsContainerObject, FText& DisplayKeyName,
		FText& DisplayName, bool& bShouldDisplay) const;

	// Base query function for input tips runtime query.
	bool QueryDisplayInputTips(FName KeyName, const UObject* TagsContainerObject, FText& DisplayInputTips, bool& bShouldDisplay);

private:
	struct FCachedMapping
	{
		FText KeyLabel;
		FText DefaultTip;
	};

	// Same indices as the Enhanced Input snapshot used to build FastQueryMap.
	TArray<FCachedMapping> CachedMappings;
	FGameplayTagContainer ReferencedTags;
	const FCachedMapping* FindMapping(FName KeyName) const;
	void RebuildReferencedTags();
	void AppendInputTips(FName IdentityName, FName KeyName, const FTagInputTipsArray& InTipsQuery, bool& bIsNew);
	bool EraseInputTips(FName IdentityName, TArray<FName>& EmptyTips);
};
