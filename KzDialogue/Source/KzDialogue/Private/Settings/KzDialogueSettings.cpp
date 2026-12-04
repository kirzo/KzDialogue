// Copyright 2026 kirzo

#include "Settings/KzDialogueSettings.h"
#include "Internationalization/Culture.h"
#include "Sound/SoundClass.h"

namespace Kz::Tags::Dialogue
{
	UE_DEFINE_GAMEPLAY_TAG(MainChannel, "Dialogue.Channel.Main");
	UE_DEFINE_GAMEPLAY_TAG(BarkChannel, "Dialogue.Channel.Bark");
	UE_DEFINE_GAMEPLAY_TAG(SystemChannel, "Dialogue.Channel.System");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Speaking, "Dialogue.Speaking", "On a speaker while its line's audio plays.");
}

UKzDialogueSettings::UKzDialogueSettings()
{
	// Sensible defaults so a fresh project boots with usable channels.
	// Authors override in Project Settings.
	DefaultChannel = Kz::Tags::Dialogue::MainChannel;

	{
		FKzDialogueChannelDefinition Main;
		Main.Tag = DefaultChannel;
		Main.DisplayName = NSLOCTEXT("KzDialogue", "ChannelMain", "Main");
		Main.DefaultPriority = 100;
		Main.bAllowInterruption = true;
		Channels.Add(Main);
	}
	{
		FKzDialogueChannelDefinition Bark;
		Bark.Tag = Kz::Tags::Dialogue::BarkChannel;
		Bark.DisplayName = NSLOCTEXT("KzDialogue", "ChannelBark", "Bark");
		Bark.DefaultPriority = 10;
		Bark.bAllowInterruption = true;
		Channels.Add(Bark);
	}
	{
		FKzDialogueChannelDefinition System;
		System.Tag = Kz::Tags::Dialogue::SystemChannel;
		System.DisplayName = NSLOCTEXT("KzDialogue", "ChannelSystem", "System");
		System.DefaultPriority = 500;
		System.bAllowInterruption = false;
		Channels.Add(System);
	}
}

namespace
{
	float GReadingSpeedScale = 1.0f;
}

FSimpleMulticastDelegate& UKzDialogueSettings::OnReadingSpeedScaleChanged()
{
	static FSimpleMulticastDelegate Delegate;
	return Delegate;
}

void UKzDialogueSettings::SetReadingSpeedScale(float Scale)
{
	GReadingSpeedScale = FMath::Max(0.1f, Scale);
	OnReadingSpeedScaleChanged().Broadcast();
}

float UKzDialogueSettings::GetReadingSpeedScale()
{
	return GReadingSpeedScale;
}

float UKzDialogueSettings::GetActiveReadingSpeed() const
{
	if (ReadingSpeedPerCulture.Num() > 0)
	{
		FInternationalization& I18N = FInternationalization::Get();
		for (const FString& CultureName : I18N.GetPrioritizedCultureNames(I18N.GetCurrentCulture()->GetName()))
		{
			if (const float* Override = ReadingSpeedPerCulture.Find(CultureName))
			{
				return *Override;
			}
		}
	}
	return ReadingSpeed;
}

const FString& UKzDialogueSettings::GetActiveSpeakerNameFormat() const
{
	if (SpeakerNameFormatsPerCulture.Num() > 0)
	{
		FInternationalization& I18N = FInternationalization::Get();
		const FString CurrentCulture = I18N.GetCurrentCulture()->GetName();
		for (const FString& CultureName : I18N.GetPrioritizedCultureNames(CurrentCulture))
		{
			if (const FString* Override = SpeakerNameFormatsPerCulture.Find(CultureName))
			{
				return *Override;
			}
		}
	}

	return DefaultSpeakerNameFormat;
}

const FKzDialogueChannelDefinition* UKzDialogueSettings::FindChannel(const FGameplayTag& Tag) const
{
	for (FGameplayTag Cursor = Tag; Cursor.IsValid(); Cursor = Cursor.RequestDirectParent())
	{
		if (const FKzDialogueChannelDefinition* Found = Channels.FindByPredicate([&Cursor](const FKzDialogueChannelDefinition& Def) { return Def.Tag == Cursor; }))
		{
			return Found;
		}
	}
	return nullptr;
}

FGameplayTag UKzDialogueSettings::FindChannelForSoundClass(const USoundClass* SoundClass) const
{
	// Walk up the SoundClass hierarchy: an exact entry is a deliberate override and wins, else the
	// nearest mapped ancestor applies, so sub-classes route without hand-adding each one.
	// TSoftObjectPtr keys hash by path, so a pointer-built key matches the configured entry.
	// An entry mapped to an invalid channel counts as unmapped: the walk (and chain) move on.
	int32 Guard = 32; // authored hierarchies are shallow; bail out on a pathological cycle
	for (const USoundClass* Current = SoundClass; Current && Guard-- > 0; Current = Current->ParentClass)
	{
		const FGameplayTag* Found = SoundClassChannels.Find(TSoftObjectPtr<USoundClass>(const_cast<USoundClass*>(Current)));
		if (Found && Found->IsValid())
		{
			return *Found;
		}
	}
	return FGameplayTag();
}