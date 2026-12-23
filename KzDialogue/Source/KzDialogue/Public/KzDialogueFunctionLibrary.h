// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "GameplayTagContainer.h"
#include "KzDialogueTypes.h"
#include "KzDialogueSubsystem.h"
#include "KzTokenText.h"
#include "KzDialogueFunctionLibrary.generated.h"

class UKzDialogueAsset;
class UKzDialoguePlayer;
class UKzDialogueAssetSession;

UCLASS()
class KZDIALOGUE_API UKzDialogueFunctionLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Returns true if the speaker is meaningfully set (references a speaker asset). */
	UFUNCTION(BlueprintPure, Category = "Dialogue|Speaker", meta = (DisplayName = "Is Valid", CompactNodeTitle = "IsValid"))
	static bool IsDialogueSpeakerValid(const FKzDialogueSpeaker& Speaker);

	/**
	 * Retrieves the dialogue player for a specific channel.
	 * @param bCreateIfNotFound If true, creates a new player if one is not currently active for the channel.
	 */
	UFUNCTION(BlueprintCallable, Category = "Dialogue", meta = (WorldContext = "WorldContextObject", Categories = "Dialogue.Channel", AdvancedDisplay = "Owner"))
	static UKzDialoguePlayer* GetDialoguePlayer(const UObject* WorldContextObject, FGameplayTag InChannel, bool bCreateIfNotFound = true, AActor* Owner = nullptr);

	/**
	 * One-shot helper: play a whole asset on a channel. Returns a session that completes once for the whole
	 * asset (each line resolves its own channel; runs chain across channel changes). AdvanceMode defaults to
	 * the asset's (Automatic / Manual RPG-style).
	 * @param Priority -1 inherits the asset's priority, then the channel default.
	 */
	UFUNCTION(BlueprintCallable, Category = "Dialogue", meta = (WorldContext = "WorldContextObject", Categories = "Dialogue.Channel", AdvancedDisplay = "Channel,Priority,AdvanceMode,Owner"))
	static UKzDialogueAssetSession* PlayDialogueAsset(const UObject* WorldContextObject, UKzDialogueAsset* Asset, FGameplayTag Channel, int32 Priority = -1, EKzDialogueAdvanceMode AdvanceMode = EKzDialogueAdvanceMode::Inherit, AActor* Owner = nullptr);

	/**
	 * Resolve a single line by GUID inside a dialogue asset and play it. Blueprints use the Play Dialogue Line node, which expands to this with a line picker.
	 * @param Priority -1 inherits the asset's priority, then the channel default.
	 */
	UFUNCTION(BlueprintCallable, Category = "Dialogue", meta = (WorldContext = "WorldContextObject", Categories = "Dialogue.Channel", BlueprintInternalUseOnly = "true"))
	static UKzDialoguePlayer* PlayDialogueLineFromAsset(const UObject* WorldContextObject, UKzDialogueAsset* Asset, FGuid LineId, FGameplayTag Channel, int32 Priority = -1, AActor* Owner = nullptr);

	/**
	 * Play a dialogue line referenced by a FKzDialogueLineRef. The runtime resolves
	 * the reference (loading the asset if needed) and dispatches to the dialogue
	 * subsystem on the given channel.
	 * @param Priority -1 inherits the asset's priority, then the channel default.
	 */
	UFUNCTION(BlueprintCallable, Category = "Dialogue", meta = (WorldContext = "WorldContextObject", Categories = "Dialogue.Channel", DisplayName = "Play Dialogue Line Ref", AdvancedDisplay = "Channel,Owner"))
	static UKzDialoguePlayer* PlayDialogueLine(const UObject* WorldContextObject, const FKzDialogueLineRef& Ref, FGameplayTag Channel, int32 Priority = -1, AActor* Owner = nullptr);

	/**
	 * One-shot helper: play a single line on a channel, exactly as given. The line's notify Timeline
	 * is only present if Line was resolved from an asset (through the Play Dialogue Line node, a
	 * FKzDialogueLineRef, or TryResolveDialogueLineRef before this call); a line built by hand carries
	 * no timeline, since timelines live on the asset keyed by LineId.
	 * @param Priority -1 uses the channel default.
	 */
	UFUNCTION(BlueprintCallable, Category = "Dialogue", meta = (WorldContext = "WorldContextObject", Categories = "Dialogue.Channel", AdvancedDisplay = "Channel,Owner"))
	static UKzDialoguePlayer* PlayDialogueLineDirect(const UObject* WorldContextObject, const FKzDialogueLine& Line, FGameplayTag Channel, int32 Priority = -1, AActor* Owner = nullptr);

	/**
	 * Resolve a FKzDialogueLineRef to its concrete line without playing it. Useful
	 * for previewing or driving custom UI without invoking the dialogue subsystem. An alias picks a random line,
	 * ignoring its SelectionMode and cooldown: those live in the subsystem, which this bypasses.
	 */
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "Dialogue")
	static bool TryResolveDialogueLineRef(const FKzDialogueLineRef& Ref, FKzDialogueLine& OutLine);

	/**
	 * Play a list of dialogue lines (or aliases) as ONE sequential dialogue. Each entry plays on its
	 * own resolved channel (an explicit Channel forces the whole list onto it), chaining consecutive
	 * same-channel entries as runs, like PlayDialogueAsset. Aliases are resolved at launch; entries
	 * that fail to resolve are skipped. Returns a session whose OnDialogueFinished fires once when
	 * the whole list ends.
	 * @param Priority -1 inherits the asset's priority, then the channel default.
	 */
	UFUNCTION(BlueprintCallable, Category = "Dialogue", meta = (WorldContext = "WorldContextObject", Categories = "Dialogue.Channel", AdvancedDisplay = "Channel,Owner"))
	static UKzDialogueAssetSession* PlayDialogueLineList(const UObject* WorldContextObject, const FKzDialogueLineList& List, FGameplayTag Channel, int32 Priority = -1, AActor* Owner = nullptr);

	/**
	 * Play an array of line refs (possibly spanning multiple assets) as ONE sequential
	 * dialogue on the given channel. Aliases are resolved at launch; entries that fail to
	 * resolve are skipped. Line events fire per entry and OnDialogueFinished once at the end.
	 * @param Priority -1 inherits the first entry's asset priority, then the channel default.
	 */
	UFUNCTION(BlueprintCallable, Category = "Dialogue", meta = (WorldContext = "WorldContextObject", Categories = "Dialogue.Channel", AdvancedDisplay = "Channel,Owner"))
	static UKzDialoguePlayer* PlayDialogueLineRefs(const UObject* WorldContextObject, const TArray<FKzDialogueLineRef>& Refs, FGameplayTag Channel, int32 Priority = -1, AActor* Owner = nullptr);

	/**
	 * Resolve a FKzDialogueLineList into its concrete lines without playing them. The
	 * output preserves order; entries that fail to resolve are skipped silently.
	 */
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "Dialogue")
	static bool TryResolveDialogueLineList(const FKzDialogueLineList& List, TArray<FKzDialogueLine>& OutLines);

	/**
	 * Convert a FKzDialogueLineList into a list of FKzDialogueLineRef. Each output ref
	 * points at the same asset and one of the list's GUIDs. Useful as an adapter when
	 * downstream code consumes refs (one-by-one playback, custom UI, gameplay logic
	 * that picks one entry at random, etc.).
	 */
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "Dialogue")
	static void GetDialogueLineRefsFromList(const FKzDialogueLineList& List, TArray<FKzDialogueLineRef>& OutRefs);

	/**
	 * Effective tags of a resolved line: its own Tags, which already include the asset-wide tags merged in
	 * at resolve time. A view only ever gets the resolved line, so this (and the LineHas* helpers below)
	 * are all it needs: no asset reference required.
	 */
	UFUNCTION(BlueprintPure, Category = "Dialogue|Line")
	static FGameplayTagContainer GetLineTags(const FKzDialogueLine& Line);

	/** The asset the line comes from, for a view that needs the lines around it, such as one that shows a whole text at once. None for a line built by hand. */
	UFUNCTION(BlueprintPure, Category = "Dialogue|Line")
	static const UKzDialogueAsset* GetLineAsset(const FKzDialogueLine& Line);

	/** Seconds the line takes at the player's reading speed, its silences and the gap before it included, for a view that needs to know ahead how long a whole text lasts. Loads its audio. */
	UFUNCTION(BlueprintPure, Category = "Dialogue|Line")
	static float GetLineDuration(const FKzDialogueLine& Line);

	/** True if the line has Tag. bExact uses HasTagExact (no parent matching). */
	UFUNCTION(BlueprintPure, Category = "Dialogue|Line")
	static bool LineHasTag(const FKzDialogueLine& Line, FGameplayTag Tag, bool bExact = false);

	/** True if the line has ANY of Tags. bExact uses HasAnyExact. */
	UFUNCTION(BlueprintPure, Category = "Dialogue|Line", meta = (AutoCreateRefTerm = "Tags"))
	static bool LineHasAnyTags(const FKzDialogueLine& Line, const FGameplayTagContainer& Tags, bool bExact = false);

	/** True if the line has ALL of Tags. bExact uses HasAllExact. */
	UFUNCTION(BlueprintPure, Category = "Dialogue|Line", meta = (AutoCreateRefTerm = "Tags"))
	static bool LineHasAllTags(const FKzDialogueLine& Line, const FGameplayTagContainer& Tags, bool bExact = false);

	/** Set a text argument for the line's "{Name}" placeholder. Call on your line copy before playing it; views format at display time. */
	UFUNCTION(BlueprintCallable, Category = "Dialogue|Line")
	static void SetLineTextArgument(UPARAM(ref) FKzDialogueLine& Line, FName Name, FText Value);

	/** Set a numeric argument for the line's "{Name}" placeholder. Numbers drive the pattern's |plural(...) forms per culture. */
	UFUNCTION(BlueprintCallable, Category = "Dialogue|Line")
	static void SetLineNumberArgument(UPARAM(ref) FKzDialogueLine& Line, FName Name, double Value);

	/** Line text with its format arguments applied (Text as-is when it has none). What the subtitle views render, untranslated lines marked outside shipping (FKzDialogueLine::GetDisplayText). */
	UFUNCTION(BlueprintPure, Category = "Dialogue|Line")
	static FText GetLineFormattedText(const FKzDialogueLine& Line);

	/**
	 * Returns true when a dialogue player exists for the given channel and is currently
	 * playing a line. Useful to gate input, branch logic ("don't trigger this barks if
	 * something is talking on Main"), or trigger animations.
	 */
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "Dialogue", meta = (WorldContext = "WorldContextObject", Categories = "Dialogue.Channel"))
	static bool IsDialogueChannelPlaying(const UObject* WorldContextObject, FGameplayTag Channel);

	/** Outcome of the last play request: why a play node returned nothing, or that it waits in the channel's queue. */
	UFUNCTION(BlueprintPure, Category = "Dialogue", meta = (WorldContext = "WorldContextObject"))
	static EKzDialoguePlayResult GetLastDialoguePlayResult(const UObject* WorldContextObject);

	/** The player's reading speed option: 0.5 reads at half speed, so lines without audio stay twice as long. Process-wide and not saved; apply it from the game's options at startup. */
	UFUNCTION(BlueprintCallable, Category = "Dialogue")
	static void SetDialogueReadingSpeedScale(float Scale);

	UFUNCTION(BlueprintPure, Category = "Dialogue")
	static float GetDialogueReadingSpeedScale();

	/** True when the line, or any line of the alias, has been presented this game (UKzDialogueMemorySubsystem). */
	UFUNCTION(BlueprintPure, Category = "Dialogue|Memory", meta = (WorldContext = "WorldContextObject"))
	static bool HasSeenDialogueLine(const UObject* WorldContextObject, const FKzDialogueLineRef& Ref);

	/** Times the line was presented this game; for an alias, the sum over its lines. */
	UFUNCTION(BlueprintPure, Category = "Dialogue|Memory", meta = (WorldContext = "WorldContextObject"))
	static int32 GetDialogueLineSeenCount(const UObject* WorldContextObject, const FKzDialogueLineRef& Ref);

	UFUNCTION(BlueprintCallable, Category = "Dialogue|Memory", meta = (WorldContext = "WorldContextObject", DeprecatedFunction, DeprecationMessage = "Facts moved to the Kz Fact Subsystem: use its Add Fact."))
	static void AddDialogueFact(const UObject* WorldContextObject, FGameplayTag Fact, int32 Count = 1);

	UFUNCTION(BlueprintCallable, Category = "Dialogue|Memory", meta = (WorldContext = "WorldContextObject", DeprecatedFunction, DeprecationMessage = "Facts moved to the Kz Fact Subsystem: use its Remove Fact."))
	static void RemoveDialogueFact(const UObject* WorldContextObject, FGameplayTag Fact);

	UFUNCTION(BlueprintPure, Category = "Dialogue|Memory", meta = (WorldContext = "WorldContextObject", DeprecatedFunction, DeprecationMessage = "Facts moved to the Kz Fact Subsystem: use its Get Fact Count."))
	static int32 GetDialogueFactCount(const UObject* WorldContextObject, FGameplayTag Fact);

	/** Stop the dialogue on a channel. */
	UFUNCTION(BlueprintCallable, Category = "Dialogue", meta = (WorldContext = "WorldContextObject", Categories = "Dialogue.Channel", AdvancedDisplay = "Owner"))
	static void StopDialogueChannel(const UObject* WorldContextObject, FGameplayTag Channel, AActor* Owner = nullptr);

	/** Stop all dialogues. */
	UFUNCTION(BlueprintCallable, Category = "Dialogue", meta = (WorldContext = "WorldContextObject"))
	static void StopAllDialogues(const UObject* WorldContextObject);

	/** Interrupts the dialogue on a channel. */
	UFUNCTION(BlueprintCallable, Category = "Dialogue", meta = (WorldContext = "WorldContextObject", Categories = "Dialogue.Channel", AdvancedDisplay = "Owner"))
	static void InterruptDialogueChannel(const UObject* WorldContextObject, FGameplayTag Channel, AActor* Owner = nullptr);

	/** Interrupt all dialogues. */
	UFUNCTION(BlueprintCallable, Category = "Dialogue", meta = (WorldContext = "WorldContextObject"))
	static void InterruptAllDialogues(const UObject* WorldContextObject);

	/**
	 * Resolve a named-asset text token ("Kirzo" or "Kirzo:given"): the thing's localized
	 * name, optionally narrowed by the ":part" modifier (speaker name parts, word gender
	 * forms). Tokens come from UKzNamedAsset::Token, discovered through the asset registry;
	 * the asset loads on first resolve. Runtime token overrides win over the authored
	 * fields. False when no named asset claims the token.
	 */
	static bool TryResolveNamedText(const UObject* WorldContextObject, const FString& TokenAndModifier, FText& OutText);

	/** Blueprint access to named-asset tokens for text outside dialogue lines (objectives, UI). Empty when no named asset claims the token. */
	UFUNCTION(BlueprintPure, Category = "Dialogue|Named Tokens", meta = (WorldContext = "WorldContextObject", KzTokenPin = "TokenAndModifier"))
	static FText ResolveNamedText(const UObject* WorldContextObject, const FString& TokenAndModifier);

	/**
	 * Resolve every named-asset token inside a full text ("Open the door, {Kirzo}."): each
	 * "{Token}" / "{Token:part}" argument some named asset claims becomes its resolved name,
	 * runtime overrides included; ":gender" feeds |gender(...) in translations. Unclaimed
	 * arguments stay literal for the caller's own formatting. Localizable texts translate
	 * first (tokens survive in translations) and resolve at display time.
	 */
	UFUNCTION(BlueprintPure, Category = "Dialogue|Named Tokens", meta = (WorldContext = "WorldContextObject"))
	static FText ResolveTextTokens(const UObject* WorldContextObject, FText Text);

	/**
	 * Like TryResolveNamedText, but producing a format ARGUMENT: a speaker's ":gender" part
	 * resolves to an ETextGender value, so translations can decline the text around the token
	 * with the standard |gender(masculine, feminine, neuter) modifier. Everything else
	 * resolves as text. Used by the line players.
	 */
	static bool TryResolveNamedArgument(const UObject* WorldContextObject, const FString& TokenAndModifier, FFormatArgumentValue& OutValue);

	/** The displayable form of a token text: translated for the active culture, named-asset tokens resolved (runtime overrides included). */
	UFUNCTION(BlueprintPure, Category = "Dialogue|Named Tokens", meta = (WorldContext = "WorldContextObject"))
	static FText ResolveTokenText(const UObject* WorldContextObject, const FKzTokenText& TokenText);

	/** Raw text with tokens unresolved. Autocast: plugging a token text into an FText pin converts through this; call ResolveTokenText for the displayable form. */
	UFUNCTION(BlueprintPure, Category = "Dialogue|Named Tokens", meta = (BlueprintAutocast, CompactNodeTitle = "->", DisplayName = "To Text (Token Text)"))
	static FText Conv_KzTokenTextToText(const FKzTokenText& TokenText);
};