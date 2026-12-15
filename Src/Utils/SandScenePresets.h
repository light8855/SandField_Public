#pragma once

#include "SandMaterialPresets.h"
#if defined(_DEBUG) || defined(SAND_FORMAL_RENDERING)
#include "../Rendering/SandFootprints.h"
#include "../Rendering/SandSurfaceInterpolation.h"
#include <optional>

class SandField;

namespace SandScenePresets
{
	enum class Category { Global, Terrain, Footprints, Environment, GroundDust, Count };

	struct Terrain
	{
		SandSurface::Interpolation interpolation = SandSurface::Interpolation::Triangles;
		int subdivision = 1;
		bool operator==(const Terrain&) const = default;
	};

	struct Snapshot
	{
		SandMaterialPresetState material;
		Terrain terrain;
		SandFootprints::Settings footprints;
		XMFLOAT2 wind = StageEnvironment{}.baseWindDirection;
		DistanceFogSettings fog;
		GroundDustEnvironment dust;
		SkySunSettings sun;
	};

	struct Document
	{
		Category category = Category::Global;
		std::string name;
		Snapshot state{};
	};

#ifdef SAND_FORMAL_RENDERING
	enum class FormalScene { Background, Gameplay };
	inline constexpr char FormalWalkClip[] = "Asset/Model/Monkey/Happy Walk.fbx";
	inline constexpr float FormalWalkPlaybackRate = 1.0f;
	bool ReadFormalStartup(Snapshot& settings, std::string& error);
	bool ApplyFormalStartup(SandField& field, StageEnvironment& environment, FormalScene scene, std::string& error);
#endif

#ifdef _DEBUG
	using Applied = std::array<std::optional<Document>, static_cast<size_t>(Category::Count)>;

	SandMaterialPresets::Folders FoldersFor(Category category);
	Snapshot Capture(const SandField& field, const DistanceFogSettings* fog = nullptr,
		const GroundDustEnvironment* dust = nullptr, const SkySunSettings* sun = nullptr);
	bool Matches(const Document& expected, const Snapshot& current);
	bool Read(const std::filesystem::path& path, Category category, Document& document, std::string& error);
	bool SaveNew(const SandMaterialPresets::Folders& folders, const Document& document,
		std::filesystem::path& saved, std::string& error);
	bool Overwrite(const SandMaterialPresets::Folders& folders, const SandMaterialPresets::Entry& entry,
		const Document& document, std::string& error);
	bool Apply(SandField& field, const Document& document, std::string& error, DistanceFogSettings* fog = nullptr,
		GroundDustEnvironment* dust = nullptr, SkySunSettings* sun = nullptr);
#endif
}
#endif
