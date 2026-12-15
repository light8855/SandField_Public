#include "AssetArchive.h"

#include <cstring>
#include <fstream>
#include <limits>

namespace
{
	constexpr char kMagic[8] = { 'S', 'F', 'P', 'A', 'K', '0', '0', '1' };
	constexpr uint32_t kVersion = 1;
	constexpr uint64_t kHeaderSize = 16;
	constexpr uint64_t kEntrySize = 24;

	std::string NormalizePath(const std::string& path)
	{
		std::string result;
		result.reserve(path.size());
		for (char ch : path)
		{
			if (ch == '\\') ch = '/';
			if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch + ('a' - 'A'));
			if (ch == '/' && !result.empty() && result.back() == '/') continue;
			result.push_back(ch);
		}
		while (result.rfind("./", 0) == 0) result.erase(0, 2);
		return result;
	}

	uint32_t ReadU32(std::istream& input)
	{
		unsigned char bytes[4]{};
		input.read(reinterpret_cast<char*>(bytes), sizeof(bytes));
		return uint32_t(bytes[0]) | (uint32_t(bytes[1]) << 8) |
			(uint32_t(bytes[2]) << 16) | (uint32_t(bytes[3]) << 24);
	}

	uint64_t ReadU64(std::istream& input)
	{
		unsigned char bytes[8]{};
		input.read(reinterpret_cast<char*>(bytes), sizeof(bytes));
		uint64_t value = 0;
		for (int i = 0; i < 8; ++i) value |= uint64_t(bytes[i]) << (i * 8);
		return value;
	}
}

AssetArchive& AssetArchive::Instance()
{
	static AssetArchive archive;
	return archive;
}

bool AssetArchive::IsPackedFbxPath(const std::string& path)
{
	const std::string normalized = NormalizePath(path);
	const bool inTargetDirectory = normalized.rfind("asset/model/", 0) == 0 ||
		normalized.rfind("asset/motion/", 0) == 0;
	return inTargetDirectory && normalized.size() >= 4 &&
		normalized.compare(normalized.size() - 4, 4, ".fbx") == 0;
}

uint64_t AssetArchive::HashPath(const std::string& path)
{
	uint64_t hash = 14695981039346656037ull;
	for (unsigned char ch : NormalizePath(path))
	{
		hash ^= ch;
		hash *= 1099511628211ull;
	}
	return hash;
}

bool AssetArchive::Initialize(const std::string& archivePath)
{
	archivePath_ = archivePath;
	entries_.clear();
	std::ifstream input(archivePath, std::ios::binary | std::ios::ate);
	if (!input) return false;
	const auto fileSize = input.tellg();
	if (fileSize < static_cast<std::streamoff>(kHeaderSize)) return false;
	input.seekg(0);

	char magic[8]{};
	input.read(magic, sizeof(magic));
	const uint32_t version = ReadU32(input);
	const uint32_t count = ReadU32(input);
	if (!input || std::memcmp(magic, kMagic, sizeof(magic)) != 0 || version != kVersion ||
		count > (static_cast<uint64_t>(fileSize) - kHeaderSize) / kEntrySize)
		return false;

	const uint64_t payloadStart = kHeaderSize + uint64_t(count) * kEntrySize;
	for (uint32_t i = 0; i < count; ++i)
	{
		const uint64_t hash = ReadU64(input);
		const uint64_t offset = ReadU64(input);
		const uint64_t size = ReadU64(input);
		if (!input || offset < payloadStart || offset > static_cast<uint64_t>(fileSize) ||
			size > static_cast<uint64_t>(fileSize) - offset ||
			!entries_.emplace(hash, Entry{ offset, size }).second)
		{
			entries_.clear();
			return false;
		}
	}
	return true;
}

bool AssetArchive::Exists(const std::string& path) const
{
	return IsPackedFbxPath(path) && entries_.find(HashPath(path)) != entries_.end();
}

std::vector<uint8_t> AssetArchive::ReadFile(const std::string& path) const
{
	if (!IsPackedFbxPath(path)) return {};
	const uint64_t hash = HashPath(path);
	const auto found = entries_.find(hash);
	if (found == entries_.end() || found->second.size == 0 ||
		found->second.size > std::numeric_limits<size_t>::max() ||
		found->second.offset > static_cast<uint64_t>(std::numeric_limits<std::streamoff>::max()) ||
		found->second.size > static_cast<uint64_t>(std::numeric_limits<std::streamsize>::max())) return {};

	std::ifstream input(archivePath_, std::ios::binary);
	if (!input) return {};
	input.seekg(static_cast<std::streamoff>(found->second.offset));
	std::vector<uint8_t> data(static_cast<size_t>(found->second.size));
	input.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(data.size()));
	if (!input) return {};
	for (size_t i = 0; i < data.size(); ++i)
		data[i] ^= static_cast<uint8_t>(0xA5u ^ (hash >> ((i & 7) * 8)));
	return data;
}
