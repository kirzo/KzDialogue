// Copyright 2026 kirzo

#include "KzDialogueEditor.h"
#include "KzDialogueEditorStyle.h"
#include "KzDialogueAudition.h"
#include "KzDialogueTypes.h"
#include "KzDialogueAsset.h"
#include "KzNamedAsset.h"
#include "KzSpeakerAsset.h"
#include "KzWordAsset.h"

#include "Customizations/KzDialogueLineRowCustomizer.h"
#include "Customizations/KzDialogueAliasRowCustomizer.h"
#include "Customizations/KzDialogueLinePinFactory.h"
#include "Customizations/KzDialogueLineRefCustomization.h"
#include "Customizations/KzDialogueLineListCustomization.h"
#include "Customizations/KzDialogueAliasCustomization.h"
#include "Customizations/KzDialogueTimelineCustomizations.h"
#include "Customizations/KzDialogueLineCustomization.h"
#include "Customizations/KzTokenTextCustomization.h"
#include "Customizations/KzDialogueGraphEntryNameCustomization.h"
#include "Customizations/KzDialogueGraphTargetCustomization.h"
#include "Graph/KzDialogueGraphConditions.h"
#include "Graph/KzDialogueGraphNodes.h"
#include "KzDialogueTimeline.h"
#include "KzTokenText.h"

#include "Dashboard/SKzDialogueDashboard.h"
#include "Editors/KzArrayAssetEditor.h"
#include "Graph/KzDialogueGraph.h"
#include "Graph/KzDialogueGraphNodeBodies.h"
#include "KzGraphEditor.h"
#include "Localization/KzL10N.h"
#include "Localization/SKzDialogueCoveragePanel.h"
#include "Script/KzScriptImport.h"
#include "KzDialogueK2Nodes.h"

#include "Factories/KzDialogueAssetFactory.h"

#include "AssetToolsModule.h"
#include "EdGraphUtilities.h"
#include "Editor.h"
#include "ISequencerModule.h"
#include "MessageLogInitializationOptions.h"
#include "MessageLogModule.h"
#include "Widgets/Input/SButton.h"
#include "Sequencer/KzDialogueTrackEditor.h"
#include "Misc/PackageName.h"
#include "ScopedTransaction.h"
#include "Subsystems/AssetEditorSubsystem.h"
#include "Toolkits/AssetEditorToolkitMenuContext.h"
#include "ToolMenus.h"
#include "Widgets/Docking/SDockTab.h"
#include "WorkspaceMenuStructure.h"
#include "WorkspaceMenuStructureModule.h"

#define LOCTEXT_NAMESPACE "FKzDialogueEditorModule"

namespace
{
	/** Makes <Graph>_Lines next to the graph and sets it as the graph's Lines. */
	void CreateLinesAsset(TWeakObjectPtr<UKzDialogueGraph> WeakGraph)
	{
		UKzDialogueGraph* Graph = WeakGraph.Get();
		if (!Graph || !Graph->Lines.IsNull()) { return; }

		IAssetTools& AssetTools = FAssetToolsModule::GetModule().Get();
		const FString Path = FPackageName::GetLongPackagePath(Graph->GetPackage()->GetName());
		FString PackageName;
		FString AssetName;
		AssetTools.CreateUniqueAssetName(Path / (Graph->GetName() + TEXT("_Lines")), FString(), PackageName, AssetName);
		UKzDialogueAsset* Lines = Cast<UKzDialogueAsset>(AssetTools.CreateAsset(AssetName, Path, UKzDialogueAsset::StaticClass(), NewObject<UKzDialogueAssetFactory>()));
		if (!Lines) { return; }

		const FScopedTransaction Transaction(LOCTEXT("CreateLinesTransaction", "Create Lines Asset"));
		Graph->Modify();
		Graph->Lines = Lines;
		Graph->PostEditChange();
	}

	/** Only on dialogue graphs: every kind of graph shares the graph editor. */
	void RegisterGraphToolbar()
	{
		FToolMenuOwnerScoped OwnerScoped(TEXT("KzDialogueEditor"));

		FToolMenuSection& Section = UToolMenus::Get()->ExtendMenu(TEXT("AssetEditor.KzGraphEditor.ToolBar"))->AddSection(TEXT("KzDialogueLines"));
		Section.AddDynamicEntry(TEXT("CreateLines"), FNewToolMenuSectionDelegate::CreateLambda([](FToolMenuSection& InSection)
		{
			const UAssetEditorToolkitMenuContext* Context = InSection.FindContext<UAssetEditorToolkitMenuContext>();
			const TArray<UObject*> Edited = Context ? Context->GetEditingObjects() : TArray<UObject*>();
			const TWeakObjectPtr<UKzDialogueGraph> Graph = Edited.Num() == 1 ? Cast<UKzDialogueGraph>(Edited[0]) : nullptr;
			if (!Graph.IsValid()) { return; }

			InSection.AddEntry(FToolMenuEntry::InitToolBarButton(
				TEXT("CreateLines"),
				FUIAction(
					FExecuteAction::CreateStatic(&CreateLinesAsset, Graph),
					FCanExecuteAction::CreateLambda([Graph]() { return Graph.IsValid() && Graph->Lines.IsNull(); })),
				LOCTEXT("CreateLines", "Create Lines"),
				TAttribute<FText>::CreateLambda([Graph]()
				{
					if (Graph.IsValid() && !Graph->Lines.IsNull())
					{
						return FText::Format(LOCTEXT("CreateLinesSetTip", "The graph already has a lines asset: {0}. Clear Lines to create another."), FText::FromString(Graph->Lines.GetAssetName()));
					}
					return LOCTEXT("CreateLinesTip", "Create a dialogue asset next to the graph, named after it, and set it as the graph's Lines: the asset its nodes pick and add lines from.");
				}),
				FSlateIcon(FKzDialogueEditorStyle::Get().GetStyleSetName(), "Kz.Dialogue.CreateLines")));
		}));
	}
}

void FKzDialogueEditorModule::OnStartupModule()
{
	FKzDialogueEditorStyle::Initialize();

	TArray<FKzArrayEditorTabConfig> DialogueTabs;
	DialogueTabs.Add(FKzArrayEditorTabConfig(
		GET_MEMBER_NAME_CHECKED(UKzDialogueAsset, Lines),
		INVTEXT("Line"),
		MakeShared<FKzDialogueLineRowCustomizer>()));

	DialogueTabs.Add(FKzArrayEditorTabConfig(
		GET_MEMBER_NAME_CHECKED(UKzDialogueAsset, Aliases),
		INVTEXT("Alias"),
		MakeShared<FKzDialogueAliasRowCustomizer>()));

	TArray<FKzCustomEditorTabConfig> DialogueCustomTabs;
	{
		FKzCustomEditorTabConfig& CoverageTab = DialogueCustomTabs.AddDefaulted_GetRef();
		CoverageTab.TabId = TEXT("KzDialogue_L10NCoverage");
		CoverageTab.Label = INVTEXT("Localization");
		CoverageTab.IconStyleName = TEXT("LevelEditor.Tabs.StatsViewer");
		CoverageTab.MakeWidget = [](UObject* Asset) -> TSharedRef<SWidget>
		{
			return SNew(SKzDialogueCoveragePanel, TArray<UKzDialogueAsset*>{ Cast<UKzDialogueAsset>(Asset) })
				.ToolbarExtension()
				[
					SNew(SButton)
						.Text(NSLOCTEXT("KzDialogueEditor", "OpenDashboard", "Open Dashboard"))
						.ToolTipText(NSLOCTEXT("KzDialogueEditor", "OpenDashboardTip", "Open the project-wide Dialogue Dashboard."))
						.OnClicked_Lambda([]()
						{
							FGlobalTabmanager::Get()->TryInvokeTab(SKzDialogueDashboard::TabId);
							return FReply::Handled();
						})
				];
		};
	}

	RegisterAssetTypeAction<UKzDialogueAsset, FKzArrayAssetEditor>(
		KzAssetCategoryBit,
		INVTEXT("Dialogue"),
		FKzDialogueEditorStyle::BrandColor.ToFColor(true),
		{ INVTEXT("Dialogues") },
		DialogueTabs,
		DialogueCustomTabs);

	RegisterAssetTypeAction<UKzDialogueGraph, FKzGraphEditor>(
		KzAssetCategoryBit,
		INVTEXT("Dialogue Graph"),
		FKzDialogueEditorStyle::BrandColor.ToFColor(true),
		{ INVTEXT("Dialogues") });
	KzDialogueGraphNodeBodies::Register();

	RegisterAssetTypeAction<UKzSpeakerAsset>(
		KzAssetCategoryBit,
		INVTEXT("Dialogue Speaker"),
		FKzDialogueEditorStyle::BrandColor.ToFColor(true),
		{ INVTEXT("Dialogues") });

	RegisterAssetTypeAction<UKzWordAsset>(
		KzAssetCategoryBit,
		INVTEXT("Word"),
		FKzDialogueEditorStyle::BrandColor.ToFColor(true),
		{ INVTEXT("Dialogues") });

	RegisterPropertyLayout<FKzDialogueAlias, FKzDialogueAliasCustomization>();
	RegisterPropertyLayout<FKzDialogueLineRef, FKzDialogueLineRefCustomization>();
	RegisterPropertyLayout<FKzDialogueLineList, FKzDialogueLineListCustomization>();
	RegisterPropertyLayout<FKzDialogueNotifyTrack, FKzDialogueNotifyTrackCustomization>();
	RegisterPropertyLayout<FKzDialogueNotifyEvent, FKzDialogueNotifyEventCustomization>();
	RegisterPropertyLayout<FKzDialogueLine, FKzDialogueLineCustomization>();
	RegisterPropertyLayout<FKzTokenText, FKzTokenTextCustomization>();
	RegisterPropertyLayout<FKzDialogueGraphTarget, FKzDialogueGraphTargetCustomization>();
	RegisterPropertyLayout<FKzDialogueGraphEntryName, FKzDialogueGraphEntryNameCustomization>();

	ISequencerModule& SequencerModule = FModuleManager::LoadModuleChecked<ISequencerModule>("Sequencer");
	DialogueTrackEditorHandle = SequencerModule.RegisterTrackEditor(FOnCreateTrackEditor::CreateStatic(&FKzDialogueTrackEditor::CreateTrackEditor));

	LinePinFactory = MakeShared<FKzDialogueLinePinFactory>();
	FEdGraphUtilities::RegisterVisualPinFactory(LinePinFactory);

	UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateStatic(&KzDialogueL10N::RegisterMenus));
	UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateStatic(&KzScriptImport::RegisterMenus));
	UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateStatic(&RegisterGraphToolbar));

	// Token renames refactor the lines and archives that reference the old token.
	NamedTokenRenamedHandle = UKzNamedAsset::OnTokenRenamed.AddStatic(&KzDialogueL10N::RenameNamedTokenReferences);

	// The audition is a world-less editor preview: nothing else stops it when the game starts.
	BeginPIEHandle = FEditorDelegates::BeginPIE.AddLambda([](bool) { KzDialogueAudition::Stop(); });

	// The line nodes live in the uncooked module, which cannot reach the asset editor.
	KzDialogueK2Nodes::OpenAssetAtEntry = &FKzDialogueEditorModule::OpenAssetAtEntry;

	FMessageLogInitializationOptions LogOptions;
	LogOptions.bShowPages = true;
	LogOptions.bAllowClear = true;
	FModuleManager::LoadModuleChecked<FMessageLogModule>("MessageLog").RegisterLogListing(KzDialogueL10N::MessageLogName, LOCTEXT("L10NLogLabel", "Dialogue Localization"), LogOptions);

	FGlobalTabmanager::Get()->RegisterNomadTabSpawner(
		SKzDialogueDashboard::TabId,
		FOnSpawnTab::CreateLambda([](const FSpawnTabArgs&)
		{
			return SNew(SDockTab)
				.TabRole(ETabRole::NomadTab)
				.Label(LOCTEXT("DashboardTabLabel", "Dialogue Dashboard"))
				[
					SNew(SKzDialogueDashboard)
				];
		}))
		.SetDisplayName(LOCTEXT("DashboardTabName", "Dialogue Dashboard"))
		.SetTooltipText(LOCTEXT("DashboardTabTip", "Localization status of every dialogue asset in the project: per-culture progress, per-line states, CSV round-trip and the Gather/Compile pipeline."))
		.SetGroup(FModuleManager::LoadModuleChecked<FWorkspaceMenuStructureModule>("WorkspaceMenuStructure").GetWorkspaceMenuStructure().GetToolsCategory())
		.SetIcon(FSlateIcon(FKzDialogueEditorStyle::Get().GetStyleSetName(), "Kz.Dialogue.Icon"));
}

void FKzDialogueEditorModule::OnShutdownModule()
{
	KzDialogueGraphNodeBodies::Unregister();
	UKzNamedAsset::OnTokenRenamed.Remove(NamedTokenRenamedHandle);
	FEditorDelegates::BeginPIE.Remove(BeginPIEHandle);
	KzDialogueK2Nodes::OpenAssetAtEntry = nullptr;

	if (FModuleManager::Get().IsModuleLoaded("MessageLog"))
	{
		FModuleManager::GetModuleChecked<FMessageLogModule>("MessageLog").UnregisterLogListing(KzDialogueL10N::MessageLogName);
	}

	FGlobalTabmanager::Get()->UnregisterNomadTabSpawner(SKzDialogueDashboard::TabId);

	FKzDialogueEditorStyle::Shutdown();

	if (UToolMenus* ToolMenus = UToolMenus::TryGet())
	{
		ToolMenus->UnregisterOwner(TEXT("KzDialogueEditor"));
	}

	if (FModuleManager::Get().IsModuleLoaded("Sequencer"))
	{
		ISequencerModule& SequencerModule = FModuleManager::LoadModuleChecked<ISequencerModule>("Sequencer");
		SequencerModule.UnRegisterTrackEditor(DialogueTrackEditorHandle);
	}

	if (LinePinFactory.IsValid())
	{
		FEdGraphUtilities::UnregisterVisualPinFactory(LinePinFactory);
		LinePinFactory.Reset();
	}
}

void FKzDialogueEditorModule::OpenAssetAtEntry(UKzDialogueAsset* Asset, const FGuid& EntryId)
{
	if (!Asset || !GEditor) { return; }

	UAssetEditorSubsystem* Subsystem = GEditor->GetEditorSubsystem<UAssetEditorSubsystem>();
	Subsystem->OpenEditorForAsset(Asset);

	// The entry selects in its own tab (Lines, or Aliases), as the validation panel's clicks do.
	IAssetEditorInstance* Instance = Subsystem->FindEditorForAsset(Asset, /*bFocusIfOpen=*/false);
	if (EntryId.IsValid() && Instance && Instance->GetEditorName() == TEXT("KzArrayAssetEditor"))
	{
		static_cast<FKzArrayAssetEditor*>(Instance)->SelectElementById(EntryId);
	}
}

#undef LOCTEXT_NAMESPACE

IMPLEMENT_MODULE(FKzDialogueEditorModule, KzDialogueEditor);