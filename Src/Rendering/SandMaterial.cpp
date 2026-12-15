#include "SandMaterial.h"

#ifdef SAND_SURFACE_RENDERING
#include "Renderer.h"
#include "CompiledShaderPath.h"
#include <cmath>
#include <cstring>
#include <string>
#include <string_view>

SandMaterial::~SandMaterial()
{
	Reset();
}

void SandMaterial::Reset()
{
#ifdef _DEBUG
	ClearTriplanarReference();
	diagnostics_ = {};
#endif
	shader_.Uninit();
	if (grain_) grain_->Release();
	if (detailNormal_) detailNormal_->Release();
	if (granularVolume_) granularVolume_->Release();
	if (granularSampler_) granularSampler_->Release();
	if (constants_) constants_->Release();
	grain_ = nullptr;
	detailNormal_ = nullptr;
	granularVolume_ = nullptr;
	granularSampler_ = nullptr;
	constants_ = nullptr;
	generatedTextures_ = {};
	generatedColorVariants_ = {};
	normalVariants_ = {};
	stylizedNormal_.Reset();
	rippleNormal_.Reset();
	alternateGeneratedNormal_ = false;
	normalMode_ = GeneratedNormalMode::Height;
	strongNormalMips_ = true;
	constantsValid_ = false;
	mode_ = SandMaterialMode::Legacy;
}

SandMaterialPresetState SandMaterial::GetPresetState() const
{
	SandMaterialPresetState state{ settings_, mode_, generatedPreset_, normalMode_, strongNormalMips_,
		alternateGeneratedNormal_ };
#ifdef _DEBUG
	state.triplanar = diagnostics_;
#endif
	return state;
}

bool SandMaterial::ApplyPresetState(const SandMaterialPresetState& state)
{
	if (state.material > SandMaterialMode::GeneratedPbr) return false;
	if (state.material == SandMaterialMode::GeneratedPbr && !LoadGeneratedColor(state.settings.generatedColorVariant))
		return false;
	if (state.material == SandMaterialMode::GeneratedPbr && state.settings.rippleEnabled != 0 &&
		state.settings.rippleMethod == SandRippleMethod::WarpedNormalMap && !LoadRippleNormal()) return false;
	const auto previous = GetPresetState();
	auto generatedTextures = generatedTextures_;
	auto normalVariants = normalVariants_;
	auto stylizedNormal = stylizedNormal_;

	const bool needsGenerated = state.material == SandMaterialMode::GeneratedPbr || state.generated != generatedPreset_;
	if ((needsGenerated && !SetGeneratedPreset(state.generated)) ||
		!SetGeneratedNormal(state.normal, state.strongMips, state.alternateNormal) || !SetMode(state.material))
	{
		generatedTextures_ = std::move(generatedTextures);
		normalVariants_ = std::move(normalVariants);
		stylizedNormal_ = std::move(stylizedNormal);
		generatedPreset_ = previous.generated;
		normalMode_ = previous.normal;
		strongNormalMips_ = previous.strongMips;
		alternateGeneratedNormal_ = previous.alternateNormal;
		return false;
	}

	settings_ = state.settings;
#ifdef _DEBUG
	diagnostics_ = state.triplanar;
#endif
	return true;
}

#ifdef _DEBUG
bool SandMaterial::CaptureTriplanarReference(const std::vector<VERTEX_3D>& vertices, FXMMATRIX world)
{
	if (vertices.empty() || Renderer::GetDevice() == nullptr) return false;
	struct ReferenceVertex { XMFLOAT3 position; XMFLOAT3 normal; };
	static_assert(sizeof(ReferenceVertex) == 24);
	std::vector<ReferenceVertex> reference(vertices.size());
	for (size_t i = 0; i < vertices.size(); ++i)
	{
		XMStoreFloat3(&reference[i].position, XMVector3TransformCoord(XMLoadFloat3(&vertices[i].Position), world));
		XMStoreFloat3(&reference[i].normal, XMVector3TransformNormal(XMLoadFloat3(&vertices[i].Normal), world));
	}
	auto* device = Renderer::GetDevice();
	D3D11_BUFFER_DESC desc{};
	desc.ByteWidth = static_cast<UINT>(reference.size() * sizeof(ReferenceVertex));
	desc.Usage = D3D11_USAGE_IMMUTABLE;
	desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
	desc.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
	desc.StructureByteStride = sizeof(ReferenceVertex);
	const D3D11_SUBRESOURCE_DATA data{ reference.data() };
	Microsoft::WRL::ComPtr<ID3D11Buffer> buffer;
	if (FAILED(device->CreateBuffer(&desc, &data, buffer.GetAddressOf()))) return false;
	D3D11_SHADER_RESOURCE_VIEW_DESC viewDesc{};
	viewDesc.ViewDimension = D3D11_SRV_DIMENSION_BUFFER;
	viewDesc.Buffer.NumElements = static_cast<UINT>(reference.size());
	Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> view;
	if (FAILED(device->CreateShaderResourceView(buffer.Get(), &viewDesc, view.GetAddressOf()))) return false;

	if (triplanarReference_) triplanarReference_->Release();
	triplanarReference_ = view.Detach();
	return true;
}

void SandMaterial::ClearTriplanarReference()
{
	if (triplanarReference_) triplanarReference_->Release();
	triplanarReference_ = nullptr;
	diagnostics_.projection = TriplanarProjectionMode::Current;
}
#endif

bool SandMaterial::LoadProgram()
{
	if (constants_) return true;
	constexpr auto vertex = "Shader\\sandMaterialVS.cso";
	constexpr auto pixel = "Shader\\sandMaterialPS.cso";
	if (GetFileAttributesW(CompiledShaderPath(vertex).c_str()) == INVALID_FILE_ATTRIBUTES ||
		GetFileAttributesW(CompiledShaderPath(pixel).c_str()) == INVALID_FILE_ATTRIBUTES)
		return false;
	shader_.Load(vertex, pixel);
	D3D11_BUFFER_DESC desc{};
	desc.ByteWidth = sizeof(Constants);
	desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
	if (!shader_.IsReady() || FAILED(Renderer::GetDevice()->CreateBuffer(&desc, nullptr, &constants_)))
	{
		shader_.Uninit();
		return false;
	}
	return true;
}

bool SandMaterial::LoadTexture(const wchar_t* path, ID3D11ShaderResourceView*& texture)
{
	if (texture) return true;
	TexMetadata metadata{};
	ScratchImage image, mipmaps;
	if (FAILED(LoadFromWICFile(path, WIC_FLAGS_IGNORE_SRGB, &metadata, image)) ||
		FAILED(GenerateMipMaps(*image.GetImage(0, 0, 0), TEX_FILTER_BOX, 0, mipmaps)))
		return false;
	return SUCCEEDED(CreateShaderResourceView(Renderer::GetDevice(), mipmaps.GetImages(),
		mipmaps.GetImageCount(), mipmaps.GetMetadata(), &texture));
}

bool SandMaterial::LoadGranularVolume()
{
	if (granularVolume_) return true;
	TexMetadata metadata{};
	ScratchImage image;
	if (FAILED(LoadFromDDSFile(L"Asset\\Texture\\SandGranularVolume.dds", DDS_FLAGS_NONE, &metadata, image)) ||
		metadata.dimension != TEX_DIMENSION_TEXTURE3D || metadata.mipLevels < 2)
		return false;
	auto* device = Renderer::GetDevice();
	D3D11_SAMPLER_DESC sampler{};
	sampler.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
	sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
	sampler.MaxAnisotropy = 1;
	sampler.ComparisonFunc = D3D11_COMPARISON_NEVER;
	sampler.MaxLOD = D3D11_FLOAT32_MAX;
	if (FAILED(device->CreateSamplerState(&sampler, &granularSampler_))) return false;
	if (SUCCEEDED(CreateShaderResourceView(device, image.GetImages(), image.GetImageCount(),
		metadata, &granularVolume_))) return true;
	granularSampler_->Release();
	granularSampler_ = nullptr;
	return false;
}

void SandMaterial::SetBaseWindDirection(XMFLOAT2 direction)
{
	const float length = std::hypot(direction.x, direction.y);
	if (std::isfinite(length) && length > 1e-6f)
		baseWindDirection_ = { direction.x / length, direction.y / length };
}

bool SandMaterial::LoadRippleNormal()
{
	if (rippleNormal_) return true;
	TexMetadata metadata{};
	ScratchImage image;
	if (FAILED(LoadFromDDSFile(L"Asset\\Texture\\GeneratedSand\\ripple-normal.dds", DDS_FLAGS_NONE, &metadata, image)) ||
		metadata.dimension != TEX_DIMENSION_TEXTURE2D || metadata.arraySize != 1 ||
		metadata.format != DXGI_FORMAT_R8G8B8A8_UNORM || metadata.mipLevels < 2) return false;
	return SUCCEEDED(CreateShaderResourceView(Renderer::GetDevice(), image.GetImages(), image.GetImageCount(),
		metadata, rippleNormal_.GetAddressOf()));
}

bool SandMaterial::SetRippleMode(bool enabled, SandRippleMethod method)
{
	if (method > SandRippleMethod::WarpedNormalMap ||
		(enabled && method == SandRippleMethod::WarpedNormalMap && !LoadRippleNormal())) return false;
	settings_.rippleEnabled = enabled ? 1u : 0u;
	settings_.rippleMethod = method;
	return true;
}

bool SandMaterial::SetMode(SandMaterialMode mode)
{
	if ((mode == SandMaterialMode::Triplanar || mode == SandMaterialMode::Procedural ||
		mode == SandMaterialMode::DetailNormal || mode == SandMaterialMode::StableGranular ||
		mode == SandMaterialMode::SoftSpecular || mode == SandMaterialMode::Glitter ||
		mode == SandMaterialMode::GeneratedPbr) && !LoadProgram())
		return false;
	if (mode == SandMaterialMode::Triplanar && !LoadTexture(L"Asset\\Texture\\SandGrain.png", grain_))
		return false;
	if (mode == SandMaterialMode::DetailNormal &&
		!LoadTexture(L"Asset\\Texture\\SandDetailNormal.png", detailNormal_))
		return false;
	if (mode == SandMaterialMode::StableGranular && !LoadGranularVolume()) return false;
	if (mode == SandMaterialMode::GeneratedPbr &&
		(!SetGeneratedPreset(generatedPreset_) || !LoadGeneratedColor(settings_.generatedColorVariant) ||
			(settings_.rippleEnabled != 0 &&
			settings_.rippleMethod == SandRippleMethod::WarpedNormalMap && !LoadRippleNormal()))) return false;
	mode_ = mode;
	return true;
}

bool SandMaterial::LoadGeneratedColor(GeneratedColorVariant variant)
{
	if (variant == GeneratedColorVariant::Legacy) return true;
	constexpr std::array paths{
		L"Asset\\Texture\\GeneratedSand\\SurfaceColor\\fine.dds",
		L"Asset\\Texture\\GeneratedSand\\SurfaceColor\\correlated.dds",
		L"Asset\\Texture\\GeneratedSand\\SurfaceColor\\multi-scale.dds" };
	const auto index = static_cast<size_t>(variant) - 1;
	if (index >= paths.size()) return false;
	auto& view = generatedColorVariants_[index];
	if (view) return true;
	TexMetadata metadata{};
	ScratchImage image;
	if (FAILED(LoadFromDDSFile(paths[index], DDS_FLAGS_NONE, &metadata, image)) ||
		metadata.dimension != TEX_DIMENSION_TEXTURE2D || metadata.arraySize != 1 ||
		metadata.format != DXGI_FORMAT_R8G8B8A8_UNORM_SRGB || metadata.mipLevels < 2) return false;
	return SUCCEEDED(CreateShaderResourceView(Renderer::GetDevice(), image.GetImages(), image.GetImageCount(),
		metadata, view.GetAddressOf()));
}

bool SandMaterial::SetGeneratedColorVariant(GeneratedColorVariant variant)
{
	if (!LoadGeneratedColor(variant)) return false;
	settings_.generatedColorVariant = variant;
	return true;
}

bool SandMaterial::SetGeneratedPreset(GeneratedSandPreset preset)
{
	if (preset == generatedPreset_ && generatedTextures_[0]) return true;
	constexpr std::array folders{ L"fine", L"coarse", L"mixed" };
	const auto index = static_cast<size_t>(preset);
	if (index >= folders.size()) return false;
	const std::wstring root = std::wstring(L"Asset\\Texture\\GeneratedSand\\") + folders[index] + L"\\";
	constexpr std::array files{ L"base-color.dds", L"normal.dds", L"roughness.dds" };
	constexpr std::array formats{ DXGI_FORMAT_R8G8B8A8_UNORM_SRGB, DXGI_FORMAT_R8G8B8A8_UNORM, DXGI_FORMAT_R8_UNORM };
	decltype(generatedTextures_) loaded;
	for (size_t i = 0; i < loaded.size(); ++i)
	{
		TexMetadata metadata{};
		ScratchImage image;
		if (FAILED(LoadFromDDSFile((root + files[i]).c_str(), DDS_FLAGS_NONE, &metadata, image)) ||
			metadata.dimension != TEX_DIMENSION_TEXTURE2D || metadata.arraySize != 1 ||
			metadata.format != formats[i] || metadata.mipLevels < 2 ||
			FAILED(CreateShaderResourceView(Renderer::GetDevice(), image.GetImages(), image.GetImageCount(),
				metadata, loaded[i].GetAddressOf()))) return false;
	}
	generatedTextures_ = std::move(loaded);
	generatedPreset_ = preset;
	return true;
}

bool SandMaterial::SetGeneratedNormal(GeneratedNormalMode mode, bool strong, bool alternate)
{
	if (mode > GeneratedNormalMode::MultiScale) return false;
	const bool stylized = mode >= GeneratedNormalMode::Spatial;
	alternate = stylized && alternate;

	if (mode != GeneratedNormalMode::Height)
	{
		constexpr std::array legacyPaths{ L"gaussian.dds", L"compensated-15.dds", L"compensated-20.dds" };
		constexpr std::array stylizedPaths{
			L"spatial.dds", L"spatial-wide.dds", L"sparse.dds", L"sparse-light.dds",
			L"multiscale.dds", L"multiscale-broad.dds" };
		const size_t legacyIndex = mode == GeneratedNormalMode::Gaussian ? 0 : (strong ? 2 : 1);
		auto& texture = stylized ? stylizedNormal_ : normalVariants_[legacyIndex];
		if (!texture || (stylized && (mode != normalMode_ || alternate != alternateGeneratedNormal_)))
		{
			const auto* name = stylized ? stylizedPaths[
				2 * (static_cast<size_t>(mode) - static_cast<size_t>(GeneratedNormalMode::Spatial)) + alternate] :
				legacyPaths[legacyIndex];
			const auto path = std::wstring(L"Asset\\Texture\\GeneratedSand\\NormalExperiment\\") + name;
			TexMetadata metadata{};
			ScratchImage image;
			Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> loaded;
			if (FAILED(LoadFromDDSFile(path.c_str(), DDS_FLAGS_NONE, &metadata, image)) ||
				metadata.dimension != TEX_DIMENSION_TEXTURE2D || metadata.arraySize != 1 ||
				metadata.format != DXGI_FORMAT_R8G8B8A8_UNORM || metadata.mipLevels < 2 ||
				FAILED(CreateShaderResourceView(Renderer::GetDevice(), image.GetImages(), image.GetImageCount(),
					metadata, loaded.GetAddressOf()))) return false;
			texture = loaded;
		}
	}
	if (!stylized) stylizedNormal_.Reset();
	normalMode_ = mode;
	strongNormalMips_ = strong;
	alternateGeneratedNormal_ = alternate;
	return true;
}

bool SandMaterial::UsesCustomShader() const
{
#ifdef _DEBUG
	if (mode_ == SandMaterialMode::Glitter && settings_.glitterDiagnostic != GlitterDiagnostic::Off) return true;
#endif
	if (mode_ == SandMaterialMode::Glitter)
		return (settings_.glitterEnabled != 0 && settings_.glitterStrength > 0.0f && settings_.glitterDensity > 0.0f) ||
			(settings_.glitterSoftEnabled != 0 && settings_.glitterSoftStrength > 0.0f);
	return mode_ == SandMaterialMode::Triplanar || mode_ == SandMaterialMode::Procedural ||
		mode_ == SandMaterialMode::StableGranular || mode_ == SandMaterialMode::GeneratedPbr ||
		(mode_ == SandMaterialMode::SoftSpecular && settings_.specularEnabled != 0 && settings_.specularStrength > 0.0f) ||
		(mode_ == SandMaterialMode::DetailNormal && settings_.detailNormalStrength > 0.0f);
}

void SandMaterial::Bind()
{
	auto* context = Renderer::GetDeviceContext();
	shader_.Draw();
	Constants current{ settings_, mode_ };
	current.baseWindDirection = baseWindDirection_;
	constexpr std::array roughnessReference{ 0.81f, 0.75f, 0.78f };
	current.generatedRoughnessReference = roughnessReference[static_cast<size_t>(generatedPreset_)];
	auto* albedo = generatedTextures_[0].Get();
	if (mode_ == SandMaterialMode::GeneratedPbr && settings_.generatedColorVariant != GeneratedColorVariant::Legacy)
	{
		const auto index = static_cast<size_t>(settings_.generatedColorVariant) - 1;
		if (index < generatedColorVariants_.size() && generatedColorVariants_[index])
			albedo = generatedColorVariants_[index].Get();
		else
			current.settings.generatedColorVariant = GeneratedColorVariant::Legacy;
	}
	const bool warpedRipple = mode_ == SandMaterialMode::GeneratedPbr &&
		current.settings.rippleEnabled != 0 && current.settings.rippleMethod == SandRippleMethod::WarpedNormalMap;
	if (warpedRipple && !rippleNormal_) current.settings.rippleEnabled = 0;
	current.adaptiveNormal = normalMode_ == GeneratedNormalMode::Adaptive && settings_.generatedAdaptiveEnabled != 0;
#ifdef _DEBUG
	if (mode_ == SandMaterialMode::Triplanar)
	{
		if (triplanarReference_)
			current.triplanarFlags = static_cast<uint32_t>(diagnostics_.projection);
		if (diagnostics_.grainOnly)
			current.triplanarFlags |= 4;
	}
	auto* reference = (current.triplanarFlags & 3) ? triplanarReference_ : nullptr;
	context->VSSetConstantBuffers(6, 1, &constants_);
	context->VSSetShaderResources(2, 1, &reference);
#endif
	if (!constantsValid_ || std::memcmp(&current, &uploaded_, sizeof(current)) != 0)
	{
		context->UpdateSubresource(constants_, 0, nullptr, &current, 0, 0);
		uploaded_ = current;
		constantsValid_ = true;
	}
	context->PSSetConstantBuffers(6, 1, &constants_);
	auto* grain = mode_ == SandMaterialMode::Triplanar ? grain_ : nullptr;
	if (mode_ == SandMaterialMode::DetailNormal) grain = detailNormal_;
	context->PSSetShaderResources(0, 1, &grain);
	if (mode_ == SandMaterialMode::GeneratedPbr)
	{
		auto* normal = generatedTextures_[1].Get();
		if (normalMode_ >= GeneratedNormalMode::Spatial)
			normal = stylizedNormal_.Get();
		else if (normalMode_ != GeneratedNormalMode::Height)
			normal = normalVariants_[normalMode_ == GeneratedNormalMode::Gaussian ? 0 : (strongNormalMips_ ? 2 : 1)].Get();
		ID3D11ShaderResourceView* views[]{ albedo, normal, generatedTextures_[2].Get(),
			warpedRipple ? rippleNormal_.Get() : nullptr };
		context->PSSetShaderResources(3, 4, views);
	}
	if (mode_ == SandMaterialMode::StableGranular)
	{
		context->PSSetShaderResources(2, 1, &granularVolume_);
		context->PSSetSamplers(2, 1, &granularSampler_);
	}
}

void SandMaterial::Unbind()
{
	ID3D11Buffer* empty = nullptr;
	auto* context = Renderer::GetDeviceContext();
	context->PSSetConstantBuffers(6, 1, &empty);
	if (mode_ == SandMaterialMode::GeneratedPbr)
	{
		ID3D11ShaderResourceView* emptyViews[4]{};
		context->PSSetShaderResources(3, 4, emptyViews);
	}
	if (mode_ == SandMaterialMode::StableGranular)
	{
		ID3D11ShaderResourceView* noVolume = nullptr;
		ID3D11SamplerState* noSampler = nullptr;
		context->PSSetShaderResources(2, 1, &noVolume);
		context->PSSetSamplers(2, 1, &noSampler);
	}
#ifdef _DEBUG
	ID3D11ShaderResourceView* noReference = nullptr;
	context->VSSetConstantBuffers(6, 1, &empty);
	context->VSSetShaderResources(2, 1, &noReference);
#endif
}

#ifdef SAND_BENCHMARK_SUBDIVISION
namespace
{
	SandMaterialMode benchmarkMode = SandMaterialMode::Legacy;
	bool benchmarkBothReflections = false;
	GeneratedSandPreset benchmarkGeneratedPreset = GeneratedSandPreset::Fine;
	GeneratedNormalMode benchmarkNormal = GeneratedNormalMode::Height;
}

bool ConfigureSandMaterialBenchmark(const char* commandLine)
{
	const std::string_view argument(commandLine);
	if (argument.empty() || argument == "--sand-material=legacy") benchmarkMode = SandMaterialMode::Legacy;
	else if (argument == "--sand-material=solid") benchmarkMode = SandMaterialMode::SolidColor;
	else if (argument == "--sand-material=triplanar") benchmarkMode = SandMaterialMode::Triplanar;
	else if (argument == "--sand-material=procedural") benchmarkMode = SandMaterialMode::Procedural;
	else if (argument == "--sand-material=detail-normal") benchmarkMode = SandMaterialMode::DetailNormal;
	else if (argument == "--sand-material=stable-granular") benchmarkMode = SandMaterialMode::StableGranular;
	else if (argument == "--sand-material=soft-specular") benchmarkMode = SandMaterialMode::SoftSpecular;
	else if (argument == "--sand-material=glitter" || argument == "--sand-material=glitter-soft")
		benchmarkMode = SandMaterialMode::Glitter;
	else if (argument == "--sand-material=generated-fine" || argument == "--sand-material=generated-coarse" ||
		argument == "--sand-material=generated-mixed" || argument == "--sand-material=generated-normal-a" ||
		argument == "--sand-material=generated-normal-b" || argument == "--sand-material=generated-normal-c" ||
		argument == "--sand-material=generated-normal-d") benchmarkMode = SandMaterialMode::GeneratedPbr;
	else return false;
	benchmarkGeneratedPreset = argument == "--sand-material=generated-coarse" ? GeneratedSandPreset::Coarse :
		argument == "--sand-material=generated-mixed" ? GeneratedSandPreset::Mixed : GeneratedSandPreset::Fine;
	benchmarkBothReflections = argument == "--sand-material=glitter-soft";
	benchmarkNormal = argument == "--sand-material=generated-normal-b" ? GeneratedNormalMode::Gaussian :
		argument == "--sand-material=generated-normal-c" ? GeneratedNormalMode::Compensated :
		argument == "--sand-material=generated-normal-d" ? GeneratedNormalMode::Adaptive : GeneratedNormalMode::Height;
	return true;
}

SandMaterialMode GetSandMaterialBenchmarkMode()
{
	return benchmarkMode;
}

bool SandMaterialBenchmarkUsesBothReflections()
{
	return benchmarkBothReflections;
}

GeneratedSandPreset GetGeneratedSandBenchmarkPreset()
{
	return benchmarkGeneratedPreset;
}

GeneratedNormalMode GetGeneratedNormalBenchmarkMode() { return benchmarkNormal; }

const wchar_t* GetSandMaterialBenchmarkLabel()
{
	switch (benchmarkMode)
	{
	case SandMaterialMode::SolidColor: return L"Solid Color";
	case SandMaterialMode::Triplanar: return L"Triplanar Sand";
	case SandMaterialMode::Procedural: return L"Procedural Solid Sand";
	case SandMaterialMode::DetailNormal: return L"Detail Normal Sand";
	case SandMaterialMode::StableGranular: return L"Stable Granular Solid Sand";
	case SandMaterialMode::SoftSpecular: return L"Soft Specular Sand";
	case SandMaterialMode::Glitter: return benchmarkBothReflections ? L"Glitter Sand + Soft Specular" : L"Glitter Sand";
	case SandMaterialMode::GeneratedPbr:
		if (benchmarkNormal == GeneratedNormalMode::Gaussian) return L"Generated PBR Sand (B: Gaussian)";
		if (benchmarkNormal == GeneratedNormalMode::Compensated) return L"Generated PBR Sand (C: Compensated)";
		if (benchmarkNormal == GeneratedNormalMode::Adaptive) return L"Generated PBR Sand (D: Adaptive)";
		return benchmarkGeneratedPreset == GeneratedSandPreset::Coarse ? L"Generated PBR Sand (Coarse)" :
			benchmarkGeneratedPreset == GeneratedSandPreset::Mixed ? L"Generated PBR Sand (Mixed)" : L"Generated PBR Sand (Fine)";
	default: return L"Legacy";
	}
}
#endif
#endif
