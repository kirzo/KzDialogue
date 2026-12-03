// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"

namespace KzScriptImport
{
	/**
	 * Imports a Fountain script into Folder: one dialogue per '##' section, in a folder per '#' section, created, updated or moved into place
	 * after asking about unknown characters and confirming a preview.
	 */
	void Import(const FString& ScriptFile, const FString& Folder);

	/** Imports every Fountain script in ScriptFolder, not its subfolders, into Folder the same way, each in a folder named after its file, with one preview for all. */
	void ImportFolder(const FString& ScriptFolder, const FString& Folder);

	/**
	 * Content browser entries: Import Fountain Script, Import Fountain Folder and Reimport Fountain Folder on a folder, Import Fountain Script into a folder
	 * named after the script on empty space, Reimport Script on dialogues.
	 */
	void RegisterMenus();
}
