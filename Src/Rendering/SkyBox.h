#pragma once
#include "../Core/GameObject.h"
#include <wrl/client.h>

class Camera;
class ModelRender;
class Shader;
class SceneDepth;
struct DistanceFogSettings;

enum class SkySunPreset { Off, Subtle, Clear, DesertSun, DesertStarburst, DesertFlare, CinematicDesert };

struct SkySunEffects
{
	float glowRadius{}, glowStrength{};
	float rayLength{}, rayWidth = .18f, rayStrength{};
	float flareStrength{};
	bool operator==(const SkySunEffects&) const = default;
};

struct SkySunSettings
{
	bool enabled = false;
	float diameter = .90f;
	XMFLOAT3 color{1.f,.92f,.76f};
	float brightness = .89f;
	float halo = .18f;
	SkySunEffects effects;
	bool operator==(const SkySunSettings& other) const
	{
		return enabled == other.enabled && diameter == other.diameter && color.x == other.color.x &&
			color.y == other.color.y && color.z == other.color.z && brightness == other.brightness && halo == other.halo &&
			effects == other.effects;
	}
};

SkySunSettings MakeSkySunSettings(SkySunPreset preset);

class SkyBox : public GameObject
{
private:
	Camera* camera_ = nullptr;
	Shader* shader_ = nullptr;
	ModelRender* model_ = nullptr;
	const SkySunSettings* sun_ = nullptr;
	Microsoft::WRL::ComPtr<ID3D11PixelShader> sunShader_;
	Microsoft::WRL::ComPtr<ID3D11Buffer> sunBuffer_;
	bool sunAttempted_ = false;
	Microsoft::WRL::ComPtr<ID3D11VertexShader> flareVertex_;
	Microsoft::WRL::ComPtr<ID3D11PixelShader> flarePixel_;
	Microsoft::WRL::ComPtr<ID3D11Buffer> flareBuffer_;
	Microsoft::WRL::ComPtr<ID3D11BlendState> flareBlend_;
	Microsoft::WRL::ComPtr<ID3D11RasterizerState> flareRasterizer_;
	bool flareAttempted_ = false;

	bool PrepareSun();
	bool PrepareFlareResources();
public:
	void SetSunSettings(const SkySunSettings& settings) { sun_ = &settings; }
	void Init() override;
	void Update() override;
	void Draw() override;
	bool PrepareSunFlare(const SceneDepth& depth, const DistanceFogSettings* fog);
	void DrawSunFlare(const SceneDepth& depth);
};

