#pragma once

#include "SandMaterialPresets.h"
#if defined(_DEBUG) || defined(SAND_FORMAL_RENDERING)
#include "json.hpp"

namespace SandMaterialPresets
{
	// 既存の素材プリセットと統合プリセットで、JSONとファイルの入出力を共有する。
	nlohmann::json ReadObject(const std::filesystem::path& path);
	nlohmann::json EncodeMaterial(const Document& document);
	Document DecodeMaterial(const nlohmann::json& root);
#ifdef _DEBUG
	bool SaveObject(const Folders& folders, const nlohmann::json& root,
		std::filesystem::path& saved, std::string& error);
	bool OverwriteObject(const Folders& folders, const Entry& entry, const nlohmann::json& root,
		std::string& error);
#endif
}
#endif
