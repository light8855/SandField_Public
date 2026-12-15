#pragma once

#include "../Rendering/SandMaterial.h"
#if defined(_DEBUG) || defined(SAND_FORMAL_RENDERING)
#include <filesystem>
#include <string>
#include <vector>

namespace SandMaterialPresets
{
	struct Document
	{
		std::string name;
		SandMaterialPresetState state;
	};

#ifdef _DEBUG
	struct Folders
	{
		std::filesystem::path standard = L"Asset/SandMaterialPresets";
		std::filesystem::path user = L"SandMaterialPresets";
	};

	struct Entry
	{
		std::filesystem::path path;
		std::string label;
		bool standard = false;
	};

	bool List(const Folders& folders, std::vector<Entry>& entries, std::string& error);
	bool Read(const std::filesystem::path& path, Document& document, std::string& error);
	bool SaveNew(const Folders& folders, const Document& document, std::filesystem::path& saved, std::string& error);
	bool Overwrite(const Folders& folders, const Entry& entry, const SandMaterialPresetState& state, std::string& error);
#endif
	bool SameSettings(const SandMaterialPresetState& a, const SandMaterialPresetState& b);
}
#endif
