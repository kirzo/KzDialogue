// Copyright 2026 kirzo

#include "KzDialogueEditorStyle.h"
#include "Misc/Paths.h"

FLinearColor FKzDialogueEditorStyle::BrandColor = FColor::FromHex(TEXT("#4A6EB6"));

FKzDialogueEditorStyle::FKzDialogueEditorStyle()
	: TKzEditorStyle_Base(FName("KzDialogueEditorStyle"))
{
	SetupPluginResources(TEXT("KzDialogue"));

	const FVector2D IconSize(16.f, 16.f);
	const FVector2D ThumbnailSize(64.f, 64.f);
	auto Icon = [this](const TCHAR* File) { return RootToContentDir(FString(TEXT("Icons/")) + File, TEXT(".svg")); };

	// White line icon for lists, tabs and menus, colour figure for the Content Browser; SVG, which the base's PNG helpers do not load
	for (const TCHAR* const Asset : { TEXT("DialogueAsset"), TEXT("DialogueGraph"), TEXT("SpeakerAsset"), TEXT("WordAsset"), TEXT("NamedAsset"), TEXT("DialogueBlueprintCondition"), TEXT("DialogueBlueprintAction") })
	{
		Set(*FString::Printf(TEXT("ClassIcon.Kz%s"), Asset), new FSlateVectorImageBrush(Icon(Asset), IconSize));
		Set(*FString::Printf(TEXT("ClassThumbnail.Kz%s"), Asset), new FSlateVectorImageBrush(Icon(*(FString(Asset) + TEXT("Color"))), ThumbnailSize));
	}

	// Components, the subtitle widget, providers, graph plays and the timeline notifies only show the small icon
	const TCHAR* const ClassIcons[][2] = {
		{ TEXT("KzDialogueProvider"), TEXT("DialogueAsset") },
		{ TEXT("KzDialogueSpeakerComponent"), TEXT("SpeakerAsset") },
		{ TEXT("KzBarkComponent"), TEXT("BarkComponent") },
		{ TEXT("KzSubtitleWidget"), TEXT("SubtitleWidget") },
		{ TEXT("KzDialogueGraphInstance"), TEXT("DialogueGraph") },
		{ TEXT("KzChoiceWidget"), TEXT("ChoiceWidget") },
		{ TEXT("KzChoiceOption"), TEXT("ChoiceOption") },
		{ TEXT("KzDialogueNotify"), TEXT("DialogueNotify") },
		{ TEXT("KzDialogueNotifyState"), TEXT("DialogueNotifyState") },
		{ TEXT("KzDialogueNotify_CameraShake"), TEXT("CameraShake") },
		{ TEXT("KzDialogueNotifyState_SetTag"), TEXT("SetTag") },
	};
	for (const auto& Pair : ClassIcons)
	{
		Set(*FString::Printf(TEXT("ClassIcon.%s"), Pair[0]), new FSlateVectorImageBrush(Icon(Pair[1]), IconSize));
	}

	// Notifies that play an engine asset wear that asset's icon
	const FString EngineAssetIcons = FPaths::EngineContentDir() / TEXT("Editor/Slate/Starship/AssetIcons");
	const TCHAR* const EngineIcons[][2] = {
		{ TEXT("KzDialogueNotify_PlaySound"), TEXT("SoundCue_16") },
		{ TEXT("KzDialogueNotify_PlayMontage"), TEXT("AnimMontage_16") },
		{ TEXT("KzDialogueNotifyState_PlayMontage"), TEXT("AnimMontage_16") },
		{ TEXT("KzDialogueNotify_PlaySlotAnimation"), TEXT("AnimSequence_16") },
		{ TEXT("KzDialogueNotifyState_PlaySlotAnimation"), TEXT("AnimSequence_16") },
		{ TEXT("KzDialogueNotify_ForceFeedback"), TEXT("ForceFeedbackEffect_16") },
	};
	for (const auto& Pair : EngineIcons)
	{
		Set(*FString::Printf(TEXT("ClassIcon.%s"), Pair[0]), new FSlateVectorImageBrush(EngineAssetIcons / Pair[1] + TEXT(".svg"), IconSize));
	}

	// KzDialogueScriptable's tasks, from its own Resources: what they play, with Play Level Sequence's play badge, or a stop badge
	if (const TSharedPtr<IPlugin> Scriptable = IPluginManager::Get().FindEnabledPlugin(TEXT("KzDialogueScriptable")))
	{
		for (const TCHAR* const Task : { TEXT("ScriptableTask_PlayDialogueLine"), TEXT("ScriptableTask_PlayDialogueAsset"), TEXT("ScriptableTask_PlayDialogueGraph"), TEXT("ScriptableTask_StopDialogue") })
		{
			Set(*FString::Printf(TEXT("ClassIcon.%s"), Task), new FSlateVectorImageBrush(Scriptable->GetBaseDir() / TEXT("Resources/Icons") / Task + TEXT(".svg"), IconSize));
		}
	}

	Set("Kz.Dialogue.Node.Sequence",new FSlateVectorImageBrush(EngineAssetIcons / TEXT("LevelSequenceActor_16.svg"), IconSize));

	// Dialogue graph nodes, next to their titles; Random takes the Chance dice, and Sub Graph and Dialogue Asset the icon of the asset they play
	for (const TCHAR* const Node : { TEXT("Entry"), TEXT("Line"), TEXT("Choice"), TEXT("Branch"), TEXT("Event"), TEXT("Action"), TEXT("Wait"), TEXT("Exit") })
	{
		Set(*FString::Printf(TEXT("Kz.Dialogue.Node.%s"), Node), new FSlateVectorImageBrush(Icon(*(FString(TEXT("Node")) + Node)), IconSize));
	}
	Set("Kz.Dialogue.Node.Random", new FSlateVectorImageBrush(Icon(TEXT("ConditionChance")), IconSize));
	Set("Kz.Dialogue.Node.SubGraph", new FSlateVectorImageBrush(Icon(TEXT("DialogueGraph")), IconSize));
	Set("Kz.Dialogue.Node.Asset", new FSlateVectorImageBrush(Icon(TEXT("DialogueAsset")), IconSize));

	Set("Kz.Dialogue.Icon", new FSlateVectorImageBrush(Icon(TEXT("DialogueAsset")), IconSize));
	Set("Kz.Dialogue.CreateLines", new FSlateVectorImageBrush(Icon(TEXT("CreateLines")), FVector2D(20.f, 20.f)));
	Set("Kz.Dialogue.SpeakerIcon", new FSlateVectorImageBrush(Icon(TEXT("SpeakerAsset")), IconSize));
	Set("Kz.Dialogue.Condition.Chance", new FSlateVectorImageBrush(Icon(TEXT("ConditionChance")), IconSize));
}