#pragma once
#include "SandBuild.h"
#include <Windows.h>
#include <filesystem>

namespace StartupPaths
{
	inline const std::filesystem::path& ExecutableDirectory()
	{
		static const auto directory = [] {
			std::wstring path(32768, L'\0');
			const DWORD size = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
			if (size == 0 || size == path.size()) return std::filesystem::path{};
			path.resize(size);
			return std::filesystem::path(path).parent_path();
		}();
		return directory;
	}

	inline bool HasFile(const std::filesystem::path& path)
	{
		std::error_code error;
		const auto size = std::filesystem::file_size(path, error);
		return !error && size > 0;
	}

	inline bool IsProjectDirectory(const std::filesystem::path& dir)
	{
		return !dir.empty() && HasFile(dir / "DX11_Game.vcxproj");
	}

	inline std::filesystem::path ShaderOutputDirectory(const std::filesystem::path& executableDir)
	{
#ifdef SAND_FORMAL_RENDERING
		// 開発用ルートへexeだけをコピーした場合も、同じビルド構成のCSO一式を使う。
		// 配布先ではexeの隣を使用し、個別ファイルのフォールバックで構成を混在させない。
		if (IsProjectDirectory(executableDir))
#ifdef _DEBUG
			return executableDir / "x64/Debug";
#else
			return executableDir / "x64/Release";
#endif
#endif
		return executableDir;
	}

	inline std::filesystem::path AssetDirectory(const std::filesystem::path& executableDir,
		const std::filesystem::path& workingDir)
	{
		// 配布先はexeとアセットが同じ階層。開発用は x64/<構成> または x64/SandBenchmark/<倍率>。
		auto x64 = executableDir.parent_path();
		if (x64.filename() == L"SandBenchmark") x64 = x64.parent_path();
		if (x64.filename() == L"x64" && IsProjectDirectory(x64.parent_path()))
			return x64.parent_path();

		const auto hasStage = [](const std::filesystem::path& dir) {
			return !dir.empty() && HasFile(dir / "main.json");
		};
		if (IsProjectDirectory(executableDir) || hasStage(executableDir)) return executableDir;
		if (hasStage(workingDir)) return workingDir;
		return executableDir;
	}

	inline std::filesystem::path MissingStartupFile(const std::filesystem::path& assets,
		const std::filesystem::path& shaderOutput)
	{
		for (const auto* file : { "main.json", "GameAssets.pak", "Asset/Model/sky.obj",
			"Asset/Texture/TitleLogo.png", "Asset/Texture/PressSpace.png", "Asset/Font/MPLUS1-Regular.ttf" })
		{
			const auto path = assets / file;
			if (!HasFile(path)) return path;
		}
#ifdef SAND_FORMAL_RENDERING
		const auto formal = assets / "Asset/Config/FormalStartup.json";
		if (!HasFile(formal)) return formal;
#endif
		for (const auto* file : { "unlitTextureVS.cso", "unlitTexturePS.cso",
			"vertexLightingVS.cso", "vertexLightingPS.cso",
			"sandMaterialVS.cso", "sandMaterialPS.cso", "sandDeformationCS.cso" })
		{
			const auto path = shaderOutput / "Shader" / file;
			if (!HasFile(path)) return path;
		}
		return {};
	}
}

inline std::filesystem::path CompiledShaderPath(const char* relativePath)
{
#ifdef _WIN64
	const auto& executableDir = StartupPaths::ExecutableDirectory();
	if (executableDir.empty()) return {};
	static const auto outputDir = StartupPaths::ShaderOutputDirectory(executableDir);
	return outputDir / relativePath;
#else
	return relativePath;
#endif
}
