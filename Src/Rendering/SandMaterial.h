#pragma once

#include "SandBuild.h"

#if defined(SAND_FORMAL_RENDERING) || defined(SAND_MATERIAL_COMPARISON)
#define SAND_SURFACE_RENDERING
#include "Shader.h"
#include "../Scenes/StageEnvironment.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <wrl/client.h>
#ifdef _DEBUG
#include <vector>
struct VERTEX_3D;
#endif

enum class TriplanarProjectionMode : uint32_t
{
	Current, FixedPosition, FixedWeights, FixedBoth
};

struct TriplanarDiagnostics
{
	TriplanarProjectionMode projection = TriplanarProjectionMode::Current;
	bool grainOnly = false;
};

enum class SandMaterialMode : uint32_t
{
	Legacy, SolidColor, Triplanar, Procedural, DetailNormal, StableGranular, SoftSpecular, Glitter, GeneratedPbr
};

enum class GeneratedSandPreset { Fine, Coarse, Mixed };
enum class GeneratedColorVariant : uint32_t { Legacy, FineVariation, CorrelatedVariation, MultiScaleVariation };
enum class GeneratedGgxMode : uint32_t { LegacyLinked, Enabled, Disabled };
enum class GeneratedNormalMode : uint32_t { Height, Gaussian, Compensated, Adaptive, Spatial, Sparse, MultiScale };
enum class GeneratedLightingMode : uint32_t { Original, Separated, Suppression, Combined, MacroPreservation };
enum class SandRippleMethod : uint32_t { Procedural, WarpedNormalMap };
enum class GlitterDistribution : uint32_t { Legacy, UniformDisk, UniformCone };
enum class GlitterComposite : uint32_t { LegacyHeadroom, LinearAdditive, AdjustableHeadroom };
enum class GlitterDiagnostic : uint32_t { Off, Candidates, Alignment, FootprintFade, DepthFade, Reflection, Coverage, LightGates };
enum GeneratedSandMaps : uint32_t { GeneratedBaseColor = 1, GeneratedNormal = 2, GeneratedRoughness = 4 };

struct SandMaterialSettings
{
	XMFLOAT3 color{ 0.68f, 0.49f, 0.31f };
	float tileSize = 2.5f;
	float grainStrength = 0.38f;
	float mottleStrength = 0.15f;
	float normalStrength = 0.24f;
	float blendSharpness = 4.0f;
	float noiseFrequency = 24.0f;
	float noiseStrength = 0.8f;
	float detailTileSize = 4.0f;
	float detailNormalStrength = 0.70f;
	float detailFadeEnd = 30.0f;
	float detailMipBias = 0.25f;
	float stableRadius = 0.95f;
	float stableIrregularity = 0.45f;
	float stableGrainColor = 0.075f;
	float stableMottle = 0.025f;
	float stableNormal = 0.55f;
	float stableXZFrequency = 7.0f;
	float stableYFrequency = 1.4f;
	float stableFadeEnd = 42.0f;
	float specularStrength = 0.25f;
	float specularPower = 12.0f;
	XMFLOAT3 specularColor{ 1.0f, 0.87f, 0.68f };
	uint32_t specularEnabled = 1;
	XMFLOAT3 glitterColor{ 1.0f, 0.88f, 0.70f };
	float glitterStrength = 0.32f;
	float glitterDensity = 0.48f;
	float glitterRadius = 0.18f;
	float glitterPower = 260.0f;
	float glitterRandomness = 0.85f;
	float glitterFadeEnd = 32.0f;
	uint32_t glitterEnabled = 1;
	uint32_t glitterSoftEnabled = 0;
	float glitterSoftStrength = 0.25f;
	float glitterSoftPower = 12.0f;
	float glitterPadding[3]{};
	float generatedRepeats = 0.25f; // Tiles per world unit.
	float generatedNormalStrength = 1.0f;
	float generatedReflectionStrength = 1.0f;
	uint32_t generatedMaps = GeneratedBaseColor | GeneratedNormal | GeneratedRoughness;
	float generatedFadeStart = 3.0f;
	float generatedFadeEnd = 10.0f;
	uint32_t generatedAdaptiveEnabled = 1;
	uint32_t generatedGlitterEnabled = 0;
	GeneratedLightingMode generatedLightingMode = GeneratedLightingMode::Original;
	float generatedDiffuseNormalInfluence = 0.55f;
	float generatedSpecularNormalInfluence = 1.0f;
	float generatedDarkGrainSuppression = 0.65f;
	float generatedMacroDiffuseInfluence = 0.55f;
	float generatedMacroSpecularInfluence = 1.0f;
	float generatedMacroDarkGrainSuppression = 0.0f;
	float generatedMacroTransitionWidth = 0.15f;
	float generatedNormalMipBias = 0.0f;
	float generatedDistanceFadeStart = 6.0f;
	float generatedDistanceFadeEnd = 16.0f;
	uint32_t generatedDistanceFade = 0;

	float glitterPositionJitter = -1.0f;
	float glitterFacetMaxAngle = -1.0f;
	float glitterCellFrequency = 5.5f;
	float glitterFootprintStart = 0.14f;
	float glitterFootprintEnd = 0.42f;
	float glitterFadeStart = -1.0f;
	float glitterRadiusExpansion = 0.35f;
	float glitterFilterMaxRadius = 0.30f;
	float glitterAreaCompensation = 1.0f;
	float glitterHeadroomMix = 0.5f;
	GlitterDistribution glitterDistribution = GlitterDistribution::Legacy;
	GlitterComposite glitterComposite = GlitterComposite::LegacyHeadroom;
	uint32_t glitterFootprintFade = 1;
	uint32_t glitterDistanceFade = 1;
	GlitterDiagnostic glitterDiagnostic = GlitterDiagnostic::Off;
	uint32_t glitterExperimentPadding = 0;
	uint32_t rippleEnabled = 0;
	SandRippleMethod rippleMethod = SandRippleMethod::Procedural;
	float rippleWavelength = 1.35f;
	float rippleStrength = 0.23f;
	float rippleSharpness = 0.48f;
	float rippleDistortion = 0.90f;
	float rippleVariation = 0.65f;
	float rippleCoverage = 0.73f;
	float rippleNoiseScale = 0.28f;
	float rippleSlopeFade = 1.0f;
	float rippleFootprintStart = 0.22f;
	float rippleFootprintEnd = 0.53f;
	GeneratedColorVariant generatedColorVariant = GeneratedColorVariant::Legacy;
	float generatedColorVariation = 1.0f;
	float generatedColorRepeats = 0.35f;
	GeneratedGgxMode generatedGgxMode = GeneratedGgxMode::LegacyLinked;
	float generatedBaseRoughness = 0.81f;
	float generatedRoughnessVariation = 1.0f;
	float generatedSurfacePadding[2]{};
	uint32_t generatedProjectionEnabled = 0;
	float generatedProjectionStart = 28.0f;
	float generatedProjectionEnd = 60.0f;
	float generatedProjectionSharpness = 3.0f;
	uint32_t glitterShapeEnabled = 0;
	float glitterShapeStrength = 1.0f;
	uint32_t glitterCoverageEnabled = 0;
	float glitterCoverageFilter = 0.67f;
	float glitterCoverageRadiusCap = 0.46f;
	float glitterCoverageFarLimit = 2.20f;
	float projectionPadding[2]{};
	float glitterTightness = 0.0f;
	float glitterPeakPreservation = 0.0f;
	float glitterGgxSeparation = 0.0f;
	float glitterHighlightPadding = 0.0f;
};

struct SandMaterialPresetState
{
	SandMaterialSettings settings{};
	SandMaterialMode material = SandMaterialMode::Legacy;
	GeneratedSandPreset generated = GeneratedSandPreset::Fine;
	GeneratedNormalMode normal = GeneratedNormalMode::Height;
	bool strongMips = true;
	bool alternateNormal = false;
	TriplanarDiagnostics triplanar{};
};

class SandMaterial
{
public:
	SandMaterial() = default;
	~SandMaterial();
	SandMaterial(const SandMaterial&) = delete;
	SandMaterial& operator=(const SandMaterial&) = delete;

	SandMaterialSettings& Settings() { return settings_; }
	SandMaterialMode Mode() const { return mode_; }
	bool SetMode(SandMaterialMode mode);
	GeneratedSandPreset GeneratedPreset() const { return generatedPreset_; }
	bool SetGeneratedPreset(GeneratedSandPreset preset);
	bool SetGeneratedColorVariant(GeneratedColorVariant variant);
	GeneratedNormalMode NormalMode() const { return normalMode_; }
	bool StrongNormalMips() const { return strongNormalMips_; }
	bool AlternateGeneratedNormal() const { return alternateGeneratedNormal_; }
	bool SetGeneratedNormal(GeneratedNormalMode mode, bool strong, bool alternate = false);
	bool UsesCustomShader() const;
	bool SetRippleMode(bool enabled, SandRippleMethod method);
	void SetBaseWindDirection(XMFLOAT2 direction);
	XMFLOAT2 BaseWindDirection() const { return baseWindDirection_; }
	void Bind();
	void Unbind();
	void Reset();
	void RestorePresetWind(XMFLOAT2 direction) { baseWindDirection_ = direction; }
	SandMaterialPresetState GetPresetState() const;
	bool ApplyPresetState(const SandMaterialPresetState& state);
#ifdef _DEBUG
	bool CaptureTriplanarReference(const std::vector<VERTEX_3D>& vertices, FXMMATRIX world);
	void ClearTriplanarReference();
	bool HasTriplanarReference() const { return triplanarReference_ != nullptr; }
	TriplanarDiagnostics& Diagnostics() { return diagnostics_; }
#endif

private:
	// Matches SandMaterialBuffer (b6).
	struct alignas(16) Constants
	{
		SandMaterialSettings settings;
		SandMaterialMode mode;
#ifdef _DEBUG
		uint32_t triplanarFlags = 0;
#else
		float padding = 0.0f;
#endif
		uint32_t adaptiveNormal = 0;
		float reserved = 0.0f;
		XMFLOAT2 baseWindDirection{};
		float generatedRoughnessReference = 0.81f;
		float surfacePadding = 0.0f;
	};
	static_assert(sizeof(SandMaterialSettings) == 464 && sizeof(Constants) == 496);
	static_assert(alignof(Constants) == 16 && offsetof(Constants, mode) == 464 && offsetof(Constants, baseWindDirection) == 480);
	static_assert(offsetof(Constants, generatedRoughnessReference) == 488);
	static_assert(offsetof(SandMaterialSettings, generatedProjectionEnabled) == 400 &&
		offsetof(SandMaterialSettings, glitterShapeEnabled) == 416 &&
		offsetof(SandMaterialSettings, glitterCoverageRadiusCap) == 432 &&
		offsetof(SandMaterialSettings, glitterTightness) == 448);
	static_assert(offsetof(SandMaterialSettings, generatedColorVariant) == 368 &&
		offsetof(SandMaterialSettings, generatedBaseRoughness) == 384);
	static_assert(offsetof(SandMaterialSettings, rippleEnabled) == 320 && offsetof(SandMaterialSettings, rippleFootprintEnd) == 364);
	static_assert(offsetof(SandMaterialSettings, generatedGlitterEnabled) == 204);
	static_assert(offsetof(SandMaterialSettings, generatedMacroDiffuseInfluence) == 224 &&
		offsetof(SandMaterialSettings, generatedMacroTransitionWidth) == 236);
	static_assert(offsetof(SandMaterialSettings, generatedNormalMipBias) == 240 &&
		offsetof(SandMaterialSettings, generatedDistanceFade) == 252);
	static_assert(offsetof(SandMaterialSettings, glitterPositionJitter) == 256 &&
		offsetof(SandMaterialSettings, glitterDistribution) == 296 &&
		offsetof(SandMaterialSettings, glitterDiagnostic) == 312);

	bool LoadProgram();
	bool LoadTexture(const wchar_t* path, ID3D11ShaderResourceView*& texture);
	bool LoadGranularVolume();
	bool LoadRippleNormal();
	bool LoadGeneratedColor(GeneratedColorVariant variant);
	Shader shader_{ nullptr };
	ID3D11Buffer* constants_ = nullptr;
	ID3D11ShaderResourceView* grain_ = nullptr;
	ID3D11ShaderResourceView* detailNormal_ = nullptr;
	ID3D11ShaderResourceView* granularVolume_ = nullptr;
	ID3D11SamplerState* granularSampler_ = nullptr;
	std::array<Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>, 3> generatedTextures_{};
	std::array<Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>, 3> generatedColorVariants_{};
	GeneratedSandPreset generatedPreset_ = GeneratedSandPreset::Fine;
	std::array<Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>, 3> normalVariants_{};
	GeneratedNormalMode normalMode_ = GeneratedNormalMode::Height;
	bool strongNormalMips_ = true;
	bool alternateGeneratedNormal_ = false;
	Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> stylizedNormal_;
	Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> rippleNormal_;
	XMFLOAT2 baseWindDirection_ = StageEnvironment{}.baseWindDirection;
	SandMaterialSettings settings_{};
	SandMaterialMode mode_ = SandMaterialMode::Legacy;
	Constants uploaded_{};
	bool constantsValid_ = false;
#ifdef _DEBUG
	ID3D11ShaderResourceView* triplanarReference_ = nullptr;
	TriplanarDiagnostics diagnostics_{};
#endif
};

#ifdef SAND_BENCHMARK_SUBDIVISION
bool ConfigureSandMaterialBenchmark(const char* commandLine);
SandMaterialMode GetSandMaterialBenchmarkMode();
bool SandMaterialBenchmarkUsesBothReflections();
GeneratedSandPreset GetGeneratedSandBenchmarkPreset();
GeneratedNormalMode GetGeneratedNormalBenchmarkMode();
const wchar_t* GetSandMaterialBenchmarkLabel();
#endif
#endif
