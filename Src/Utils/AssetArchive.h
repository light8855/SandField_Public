#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

/// <summary>
/// FBXファイルを独自形式でまとめたアーカイブを読み込む。
/// </summary>
/// <remarks>
/// 格納データには簡易的な難読化を施しているが、暗号化ではない。
/// </remarks>
class AssetArchive
{
public:
	static AssetArchive& Instance();
	bool Initialize(const std::string& archivePath);
	bool Exists(const std::string& path) const;
	std::vector<uint8_t> ReadFile(const std::string& path) const;
	static bool IsPackedFbxPath(const std::string& path);

private:
	struct Entry { uint64_t offset; uint64_t size; };
	static uint64_t HashPath(const std::string& path);
	std::string archivePath_;
	std::unordered_map<uint64_t, Entry> entries_;
};
