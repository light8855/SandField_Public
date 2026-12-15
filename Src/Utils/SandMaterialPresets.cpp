#include "SandMaterialPresets.h"

#if defined(_DEBUG) || defined(SAND_FORMAL_RENDERING)
#ifdef _DEBUG
#include "FileIO.h"
#endif
#include <fstream>
#include "SandPresetJson.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string_view>

namespace SandMaterialPresets
{
	namespace
	{
		namespace fs = std::filesystem;
		using Json = nlohmann::json;
		using Settings = SandMaterialSettings;

		constexpr int version = 1;
		constexpr std::array materials{ "Legacy", "SolidColor", "Triplanar", "Procedural", "DetailNormal",
			"StableGranular", "SoftSpecular", "Glitter", "GeneratedPbr" };
		constexpr std::array presets{ "Fine", "Coarse", "Mixed" };
		constexpr std::array normals{ "Height", "Gaussian", "Compensated", "Adaptive", "Spatial", "Sparse", "MultiScale" };
		constexpr std::array lighting{ "Original", "Separated", "Suppression", "Combined", "MacroPreservation" };
		constexpr std::array colorVariants{ "Legacy", "FineVariation", "CorrelatedVariation", "MultiScaleVariation" };
		constexpr std::array ggxModes{ "LegacyLinked", "Enabled", "Disabled" };
		constexpr std::array rippleMethods{ "Procedural", "WarpedNormalMap" };
		constexpr std::array glitterDistributions{ "Legacy", "UniformDisk", "UniformCone" };
		constexpr std::array glitterComposites{ "LegacyHeadroom", "LinearAdditive", "AdjustableHeadroom" };
		constexpr std::array glitterDiagnostics{ "Off", "Candidates", "Alignment", "FootprintFade", "DepthFade",
			"Reflection", "Coverage", "LightGates" };
		constexpr std::array projections{ "Current", "FixedPosition", "FixedWeights", "FixedBoth" };

		struct FloatField { const char* key; float Settings::* member; float min, max; };
		constexpr FloatField floats[]{
			{ "tileSize", &Settings::tileSize, .25f, 8.f },
			{ "grainStrength", &Settings::grainStrength, 0.f, .8f },
			{ "mottleStrength", &Settings::mottleStrength, 0.f, .4f },
			{ "normalStrength", &Settings::normalStrength, 0.f, .6f },
			{ "blendSharpness", &Settings::blendSharpness, 1.f, 12.f },
			{ "noiseFrequency", &Settings::noiseFrequency, 4.f, 80.f },
			{ "noiseStrength", &Settings::noiseStrength, 0.f, 1.f },
			{ "detailTileSize", &Settings::detailTileSize, .5f, 8.f },
			{ "detailNormalStrength", &Settings::detailNormalStrength, 0.f, 1.f },
			{ "detailFadeEnd", &Settings::detailFadeEnd, 6.f, 60.f },
			{ "detailMipBias", &Settings::detailMipBias, 0.f, 2.f },
			{ "stableRadius", &Settings::stableRadius, .45f, 1.4f },
			{ "stableIrregularity", &Settings::stableIrregularity, 0.f, 1.5f },
			{ "stableGrainColor", &Settings::stableGrainColor, 0.f, .30f },
			{ "stableMottle", &Settings::stableMottle, 0.f, .18f },
			{ "stableNormal", &Settings::stableNormal, 0.f, 1.5f },
			{ "stableXZFrequency", &Settings::stableXZFrequency, 2.f, 20.f },
			{ "stableYFrequency", &Settings::stableYFrequency, 0.f, 20.f },
			{ "stableFadeEnd", &Settings::stableFadeEnd, 8.f, 100.f },
			{ "specularStrength", &Settings::specularStrength, 0.f, 3.f },
			{ "specularPower", &Settings::specularPower, 2.f, 96.f },
			{ "glitterStrength", &Settings::glitterStrength, 0.f, 6.f },
			{ "glitterDensity", &Settings::glitterDensity, 0.f, 1.f },
			{ "glitterRadius", &Settings::glitterRadius, .07f, .28f },
			{ "glitterPower", &Settings::glitterPower, 32.f, 720.f },
			{ "glitterRandomness", &Settings::glitterRandomness, 0.f, 1.f },
			{ "glitterFadeEnd", &Settings::glitterFadeEnd, 6.f, 128.f },
			{ "glitterPositionJitter", &Settings::glitterPositionJitter, -1.f, 1.f },
			{ "glitterFacetMaxAngle", &Settings::glitterFacetMaxAngle, -1.f, 80.f },
			{ "glitterCellFrequency", &Settings::glitterCellFrequency, .5f, 16.f },
			{ "glitterFootprintStart", &Settings::glitterFootprintStart, 0.f, 1.99f },
			{ "glitterFootprintEnd", &Settings::glitterFootprintEnd, .01f, 2.f },
			{ "glitterFadeStart", &Settings::glitterFadeStart, -1.f, 127.9f },
			{ "glitterRadiusExpansion", &Settings::glitterRadiusExpansion, 0.f, 2.f },
			{ "glitterFilterMaxRadius", &Settings::glitterFilterMaxRadius, .28f, .49f },
			{ "glitterAreaCompensation", &Settings::glitterAreaCompensation, 0.f, 1.f },
			{ "glitterHeadroomMix", &Settings::glitterHeadroomMix, 0.f, 1.f },
			{ "glitterSoftStrength", &Settings::glitterSoftStrength, 0.f, 3.f },
			{ "glitterSoftPower", &Settings::glitterSoftPower, 2.f, 96.f },
			{ "generatedRepeats", &Settings::generatedRepeats, .05f, 2.f },
			{ "generatedNormalStrength", &Settings::generatedNormalStrength, 0.f, 2.5f },
			{ "generatedReflectionStrength", &Settings::generatedReflectionStrength, 0.f, 4.f },
			{ "generatedFadeStart", &Settings::generatedFadeStart, 1.f, 12.f },
			{ "generatedFadeEnd", &Settings::generatedFadeEnd, 1.1f, 24.f },
			{ "generatedDiffuseNormalInfluence", &Settings::generatedDiffuseNormalInfluence, 0.f, 1.f },
			{ "generatedSpecularNormalInfluence", &Settings::generatedSpecularNormalInfluence, 0.f, 1.f },
			{ "generatedDarkGrainSuppression", &Settings::generatedDarkGrainSuppression, 0.f, 1.f },
			{ "generatedMacroDiffuseInfluence", &Settings::generatedMacroDiffuseInfluence, 0.f, 1.f },
			{ "generatedMacroSpecularInfluence", &Settings::generatedMacroSpecularInfluence, 0.f, 1.f },
			{ "generatedMacroDarkGrainSuppression", &Settings::generatedMacroDarkGrainSuppression, 0.f, 1.f },
			{ "generatedMacroTransitionWidth", &Settings::generatedMacroTransitionWidth, .01f, 1.f },
			{ "rippleWavelength", &Settings::rippleWavelength, .25f, 4.f },
			{ "rippleStrength", &Settings::rippleStrength, 0.f, 1.f },
			{ "rippleSharpness", &Settings::rippleSharpness, 0.f, 1.f },
			{ "rippleDistortion", &Settings::rippleDistortion, 0.f, 2.f },
			{ "rippleVariation", &Settings::rippleVariation, 0.f, 1.f },
			{ "rippleCoverage", &Settings::rippleCoverage, 0.f, 1.f },
			{ "rippleNoiseScale", &Settings::rippleNoiseScale, .03f, .8f },
			{ "rippleSlopeFade", &Settings::rippleSlopeFade, 0.f, 1.f },
			{ "rippleFootprintStart", &Settings::rippleFootprintStart, .05f, .49f },
			{ "rippleFootprintEnd", &Settings::rippleFootprintEnd, .06f, .8f },
			{ "generatedColorVariation", &Settings::generatedColorVariation, 0.f, 2.f },
			{ "generatedColorRepeats", &Settings::generatedColorRepeats, .05f, 2.f },
			{ "generatedBaseRoughness", &Settings::generatedBaseRoughness, .24f, 1.f },
			{ "generatedRoughnessVariation", &Settings::generatedRoughnessVariation, 0.f, 1.f },
			{ "generatedProjectionStart", &Settings::generatedProjectionStart, 0.f, 79.f },
			{ "generatedProjectionEnd", &Settings::generatedProjectionEnd, 1.f, 80.f },
			{ "generatedProjectionSharpness", &Settings::generatedProjectionSharpness, 1.f, 8.f },
			{ "glitterShapeStrength", &Settings::glitterShapeStrength, 0.f, 1.f },
			{ "glitterCoverageFilter", &Settings::glitterCoverageFilter, 0.f, 1.f },
			{ "glitterCoverageRadiusCap", &Settings::glitterCoverageRadiusCap, .28f, .60f },
			{ "glitterCoverageFarLimit", &Settings::glitterCoverageFarLimit, .65f, 3.f },
			{ "glitterTightness", &Settings::glitterTightness, 0.f, 1.f },
			{ "glitterPeakPreservation", &Settings::glitterPeakPreservation, 0.f, 1.f },
			{ "glitterGgxSeparation", &Settings::glitterGgxSeparation, 0.f, 1.f },
			{ "generatedNormalMipBias", &Settings::generatedNormalMipBias, -1.f, 3.f },
			{ "generatedDistanceFadeStart", &Settings::generatedDistanceFadeStart, 0.f, 39.f },
			{ "generatedDistanceFadeEnd", &Settings::generatedDistanceFadeEnd, .1f, 40.f },
		};
		struct FlagField { const char* key; uint32_t Settings::* member; };
		constexpr FlagField flags[]{
			{ "specularEnabled", &Settings::specularEnabled }, { "glitterEnabled", &Settings::glitterEnabled },
			{ "glitterSoftEnabled", &Settings::glitterSoftEnabled }, { "generatedAdaptiveEnabled", &Settings::generatedAdaptiveEnabled },
			{ "generatedDistanceFade", &Settings::generatedDistanceFade },
			{ "generatedGlitterEnabled", &Settings::generatedGlitterEnabled },
			{ "generatedProjectionEnabled", &Settings::generatedProjectionEnabled },
			{ "glitterShapeEnabled", &Settings::glitterShapeEnabled },
			{ "glitterCoverageEnabled", &Settings::glitterCoverageEnabled },
			{ "rippleEnabled", &Settings::rippleEnabled },
			{ "glitterFootprintFade", &Settings::glitterFootprintFade },
			{ "glitterDistanceFade", &Settings::glitterDistanceFade },
		};
		struct ColorField { const char* key; XMFLOAT3 Settings::* member; };
		constexpr ColorField colors[]{
			{ "color", &Settings::color }, { "specularColor", &Settings::specularColor }, { "glitterColor", &Settings::glitterColor },
		};
		struct MapField { const char* key; GeneratedSandMaps bit; };
		constexpr MapField maps[]{
			{ "baseColorMap", GeneratedBaseColor }, { "normalMap", GeneratedNormal }, { "roughnessMap", GeneratedRoughness },
		};

		std::wstring WideName(std::string_view name)
		{
			if (name.empty() || name.size() > 80 || name.front() == ' ' || name.back() == ' ' || name.back() == '.' ||
				name.find_first_of("\\/:*?\"<>|#") != std::string_view::npos ||
				std::any_of(name.begin(), name.end(), [](unsigned char c) { return c < 32; }))
				throw std::runtime_error("Use a name of 1-80 UTF-8 bytes without filename punctuation, # or surrounding spaces.");
			const auto bytes = static_cast<int>(name.size());
			const int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, name.data(), bytes, nullptr, 0);
			if (!count) throw std::runtime_error("Invalid UTF-8 preset name.");
			std::wstring result(count, L'\0');
			MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, name.data(), bytes, result.data(), count);
			return result;
		}

		Json ReadJson(const fs::path& path)
		{
			std::ifstream input(path, std::ios::binary);
			if (!input) throw std::runtime_error("Preset file could not be opened.");
			return Json::parse(input);
		}

		bool ReadFlag(const Json& object, const char* key, bool fallback)
		{
			const auto it = object.find(key);
			if (it == object.end()) return fallback;
			if (!it->is_boolean()) throw std::runtime_error(std::string("Expected true or false for ") + key);
			return it->get<bool>();
		}

		float ReadFloat(const Json& value, const char* key, float min, float max)
		{
			if (!value.is_number()) throw std::runtime_error(std::string("Expected a number for ") + key);
			const auto number = value.get<float>();
			if (!std::isfinite(number) || number < min || number > max)
				throw std::runtime_error(std::string("Value out of range for ") + key);
			return number;
		}

		template<class Enum, size_t N>
		Enum ReadEnum(const Json& object, const char* key, Enum fallback, const std::array<const char*, N>& names)
		{
			const auto it = object.find(key);
			if (it == object.end()) return fallback;
			if (it->is_string())
			{
				const auto& name = it->get_ref<const std::string&>();
				const auto found = std::find(names.begin(), names.end(), name);
				if (found != names.end()) return static_cast<Enum>(found - names.begin());
			}
			throw std::runtime_error(std::string("Unknown selection for ") + key);
		}

		void ReadFadeEnd(const Json& object, const char* key, float start, float& end)
		{
			const float minimum = start + .1f;
			if (end < minimum)
			{
				if (object.contains(key)) throw std::runtime_error(std::string("End must exceed start for ") + key);
				end = minimum;
			}
		}

		Document Decode(const Json& root)
		{
			if (!root.is_object() || !root.contains("version") || !root["version"].is_number_integer() ||
				root["version"] != version) throw std::runtime_error("Unsupported preset version.");
			Document result;
			result.name = root.at("name").get<std::string>();
			WideName(result.name);
			auto& s = result.state;
			s.material = ReadEnum(root, "material", s.material, materials);
			s.generated = ReadEnum(root, "generatedPreset", s.generated, presets);
			s.normal = ReadEnum(root, "normalExperiment", s.normal, normals);
			s.strongMips = ReadFlag(root, "strongMips", s.strongMips);
			s.alternateNormal = ReadFlag(root, "alternateNormal", s.alternateNormal);
			if (s.alternateNormal && s.normal < GeneratedNormalMode::Spatial)
				throw std::runtime_error("The alternate variant is available for E-G.");

			if (const auto t = root.find("triplanar"); t != root.end())
			{
				if (!t->is_object()) throw std::runtime_error("Expected a triplanar object.");
				s.triplanar.projection = ReadEnum(*t, "projection", s.triplanar.projection, projections);
				s.triplanar.grainOnly = ReadFlag(*t, "grainOnly", s.triplanar.grainOnly);
			}
			const auto settings = root.find("settings");
			if (settings == root.end()) return result;
			if (!settings->is_object()) throw std::runtime_error("Expected a settings object.");
			auto& values = s.settings;
			values.glitterDistribution = ReadEnum(*settings, "glitterDistribution", values.glitterDistribution, glitterDistributions);
			values.glitterComposite = ReadEnum(*settings, "glitterComposite", values.glitterComposite, glitterComposites);
			values.glitterDiagnostic = ReadEnum(*settings, "glitterDiagnostic", values.glitterDiagnostic, glitterDiagnostics);
			values.generatedColorVariant = ReadEnum(*settings, "generatedColorVariant", values.generatedColorVariant, colorVariants);
			values.generatedGgxMode = ReadEnum(*settings, "generatedGgxMode", values.generatedGgxMode, ggxModes);
			values.rippleMethod = ReadEnum(*settings, "rippleMethod", values.rippleMethod, rippleMethods);
			values.generatedLightingMode = ReadEnum(*settings, "generatedLightingMode", values.generatedLightingMode, lighting);
			for (const auto& field : floats)
				if (const auto it = settings->find(field.key); it != settings->end())
					values.*field.member = ReadFloat(*it, field.key, field.min, field.max);
			for (const auto& field : flags)
				values.*field.member = ReadFlag(*settings, field.key, (values.*field.member) != 0);
			for (const auto& field : maps)
			{
				if (ReadFlag(*settings, field.key, (values.generatedMaps & field.bit) != 0)) values.generatedMaps |= field.bit;
				else values.generatedMaps &= ~field.bit;
			}
			for (const auto& field : colors)
			{
				const auto it = settings->find(field.key);
				if (it == settings->end()) continue;
				if (!it->is_array() || it->size() != 3)
					throw std::runtime_error(std::string("Expected three channels for ") + field.key);
				values.*field.member = { ReadFloat((*it)[0], field.key, 0, 1), ReadFloat((*it)[1], field.key, 0, 1),
					ReadFloat((*it)[2], field.key, 0, 1) };
			}
			for (const float inherited : { values.glitterPositionJitter, values.glitterFacetMaxAngle, values.glitterFadeStart })
				if (inherited < 0.f && inherited != -1.f)
					throw std::runtime_error("Glitter inherited values must be -1 or non-negative.");
			const float projectionEnd = values.generatedProjectionStart + 1.f;
			if (values.generatedProjectionEnd < projectionEnd)
			{
				if (settings->contains("generatedProjectionEnd")) throw std::runtime_error("Projection end must exceed start.");
				values.generatedProjectionEnd = projectionEnd;
			}
			const float rippleEnd = values.rippleFootprintStart + .01f;
			if (values.rippleFootprintEnd < rippleEnd)
			{
				if (settings->contains("rippleFootprintEnd")) throw std::runtime_error("Ripple footprint end must exceed start.");
				values.rippleFootprintEnd = rippleEnd;
			}
			const float footprintEnd = values.glitterFootprintStart + .01f;
			if (values.glitterFootprintEnd < footprintEnd)
			{
				if (settings->contains("glitterFootprintEnd")) throw std::runtime_error("Glitter footprint end must exceed start.");
				values.glitterFootprintEnd = footprintEnd;
			}
			if (values.glitterFadeStart >= 0.f)
				ReadFadeEnd(*settings, "glitterFadeEnd", values.glitterFadeStart, values.glitterFadeEnd);
			ReadFadeEnd(*settings, "generatedFadeEnd", values.generatedFadeStart, values.generatedFadeEnd);
			ReadFadeEnd(*settings, "generatedDistanceFadeEnd", values.generatedDistanceFadeStart, values.generatedDistanceFadeEnd);
			return result;
		}

		Json Encode(const Document& doc)
		{
			const auto& s = doc.state;
			const auto& values = s.settings;
			Json settings = Json::object();
			settings["glitterDistribution"] = glitterDistributions.at(static_cast<size_t>(values.glitterDistribution));
			settings["glitterComposite"] = glitterComposites.at(static_cast<size_t>(values.glitterComposite));
			settings["glitterDiagnostic"] = glitterDiagnostics.at(static_cast<size_t>(values.glitterDiagnostic));
			settings["generatedColorVariant"] = colorVariants.at(static_cast<size_t>(values.generatedColorVariant));
			settings["generatedGgxMode"] = ggxModes.at(static_cast<size_t>(values.generatedGgxMode));
			settings["rippleMethod"] = rippleMethods.at(static_cast<size_t>(values.rippleMethod));
			settings["generatedLightingMode"] = lighting.at(static_cast<size_t>(values.generatedLightingMode));
			for (const auto& field : floats) settings[field.key] = values.*field.member;
			for (const auto& field : flags) settings[field.key] = (values.*field.member) != 0;
			for (const auto& field : maps) settings[field.key] = (values.generatedMaps & field.bit) != 0;
			for (const auto& field : colors)
			{
				const auto& value = values.*field.member;
				settings[field.key] = { value.x, value.y, value.z };
			}
			return {
				{ "version", version }, { "name", doc.name }, { "settings", settings },
				{ "material", materials.at(static_cast<size_t>(s.material)) },
				{ "generatedPreset", presets.at(static_cast<size_t>(s.generated)) },
				{ "normalExperiment", normals.at(static_cast<size_t>(s.normal)) },
				{ "strongMips", s.strongMips }, { "alternateNormal", s.alternateNormal },
				{ "triplanar", { { "projection", projections.at(static_cast<size_t>(s.triplanar.projection)) },
					{ "grainOnly", s.triplanar.grainOnly } } },
			};
		}

#ifdef _DEBUG
		void ProtectStandardFolder(const Folders& folders)
		{
			if (fs::exists(folders.user) && fs::exists(folders.standard) &&
				fs::equivalent(folders.user, folders.standard))
				throw std::runtime_error("The user and standard preset folders refer to the same directory.");
		}

		bool SameName(std::wstring_view a, std::wstring_view b)
		{
			return CompareStringOrdinal(a.data(), static_cast<int>(a.size()),
				b.data(), static_cast<int>(b.size()), TRUE) == CSTR_EQUAL;
		}

		void AppendEntries(const fs::path& folder, bool standard, std::vector<Entry>& entries)
		{
			if (!fs::exists(folder)) return;
			for (const auto& file : fs::directory_iterator(folder))
			{
				if (!fs::is_regular_file(file.symlink_status()) || !SameName(file.path().extension().native(), L".json")) continue;
				const auto utf8 = file.path().stem().u8string();
				std::string label(utf8.begin(), utf8.end());
				try
				{
					const auto name = ReadJson(file.path()).at("name").get<std::string>();
					WideName(name);
					label = name;
				}
				catch (const std::exception&)
				{
					// 壊れたJSONもファイル名で表示し、選択して読み込みエラーを確認できるようにする。
				}
				entries.push_back({ file.path(), std::move(label), standard });
			}
		}
#endif
	}

#ifdef _DEBUG
	bool List(const Folders& folders, std::vector<Entry>& entries, std::string& error)
	{
		try
		{
			std::vector<Entry> loaded;
			AppendEntries(folders.standard, true, loaded);
			AppendEntries(folders.user, false, loaded);
			std::sort(loaded.begin(), loaded.end(), [](const Entry& a, const Entry& b)
			{
				if (a.standard != b.standard) return a.standard;
				if (a.label != b.label) return a.label < b.label;
				return a.path < b.path;
			});
			entries = std::move(loaded);
			error.clear();
			return true;
		}
		catch (const std::exception& e) { error = e.what(); return false; }
	}

	bool Read(const std::filesystem::path& path, Document& document, std::string& error)
	{
		try
		{
			document = Decode(ReadJson(path));
			error.clear();
			return true;
		}
		catch (const std::exception& e) { error = e.what(); return false; }
	}

#endif

	nlohmann::json ReadObject(const std::filesystem::path& path)
	{
		auto object = ReadJson(path);
		WideName(object.at("name").get<std::string>());
		return object;
	}

	nlohmann::json EncodeMaterial(const Document& document) { return Encode(document); }
	Document DecodeMaterial(const nlohmann::json& root) { return Decode(root); }

#ifdef _DEBUG
	bool SaveObject(const Folders& folders, const nlohmann::json& object, std::filesystem::path& saved, std::string& error)
	{
		try
		{
			ProtectStandardFolder(folders);
			const auto name = WideName(object.at("name").get<std::string>());
			std::vector<Entry> entries;
			if (!List(folders, entries, error)) return false;
			for (const auto& entry : entries)
			{
				const int bytes = static_cast<int>(entry.label.size());
				const int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, entry.label.data(), bytes, nullptr, 0);
				if (count == 0) continue;
				std::wstring label(count, L'\0');
				MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, entry.label.data(), bytes, label.data(), count);
				if (SameName(name, label)) throw std::runtime_error("A preset already has that name.");
			}
			const auto contents = object.dump(2) + "\n";
			std::filesystem::create_directories(folders.user);
			const auto path = folders.user / (L"preset-" + name + L".json");
			if (!FileIO::WriteFileAtomically(path, contents, false))
				throw std::runtime_error("Could not save the new preset. Check for an existing file or write permissions.");
			saved = path;
			error.clear();
			return true;
		}
		catch (const std::exception& e) { error = e.what(); return false; }
	}

	bool OverwriteObject(const Folders& folders, const Entry& entry, const nlohmann::json& object, std::string& error)
	{
		try
		{
			ProtectStandardFolder(folders);
			if (entry.standard || entry.path.parent_path() != folders.user ||
				!std::filesystem::is_regular_file(std::filesystem::symlink_status(entry.path)) ||
				!SameName(entry.path.extension().native(), L".json"))
				throw std::runtime_error("Only an existing user preset can be overwritten.");
			const auto name = ReadObject(entry.path).at("name").get<std::string>();
			if (name != entry.label || object.at("name").get<std::string>() != name)
				throw std::runtime_error("The preset was renamed. Refresh the list before overwriting.");
			if (!FileIO::WriteFileAtomically(entry.path, object.dump(2) + "\n", true))
				throw std::runtime_error("Could not overwrite the selected user preset.");
			error.clear();
			return true;
		}
		catch (const std::exception& e) { error = e.what(); return false; }
	}

	bool SaveNew(const Folders& folders, const Document& document, std::filesystem::path& saved, std::string& error)
	{
		try
		{
			const auto object = Encode(document);
			Decode(object);
			return SaveObject(folders, object, saved, error);
		}
		catch (const std::exception& e) { error = e.what(); return false; }
	}

	bool Overwrite(const Folders& folders, const Entry& entry, const SandMaterialPresetState& state, std::string& error)
	{
		try
		{
			Document old;
			if (!Read(entry.path, old, error)) return false;
			const auto object = Encode({ old.name, state });
			Decode(object);
			return OverwriteObject(folders, entry, object, error);
		}
		catch (const std::exception& e) { error = e.what(); return false; }
	}

#endif

	bool SameSettings(const SandMaterialPresetState& a, const SandMaterialPresetState& b)
	{
		const auto& x = a.settings;
		const auto& y = b.settings;
		if (a.material != b.material || a.generated != b.generated || a.normal != b.normal ||
			a.strongMips != b.strongMips || a.alternateNormal != b.alternateNormal ||
			a.triplanar.projection != b.triplanar.projection || a.triplanar.grainOnly != b.triplanar.grainOnly ||
			x.generatedLightingMode != y.generatedLightingMode || x.generatedMaps != y.generatedMaps ||
			x.glitterDistribution != y.glitterDistribution || x.glitterComposite != y.glitterComposite ||
			x.glitterDiagnostic != y.glitterDiagnostic || x.rippleMethod != y.rippleMethod ||
			x.generatedColorVariant != y.generatedColorVariant || x.generatedGgxMode != y.generatedGgxMode) return false;
		for (const auto& f : floats) if (x.*f.member != y.*f.member) return false;
		for (const auto& f : flags) if (x.*f.member != y.*f.member) return false;
		for (const auto& f : colors)
		{
			const auto& l = x.*f.member;
			const auto& r = y.*f.member;
			if (l.x != r.x || l.y != r.y || l.z != r.z) return false;
		}
		return true;
	}
}
#endif
