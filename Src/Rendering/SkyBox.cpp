#include "SkyBox.h"
#include "CompiledShaderPath.h"
#include "ModelRender.h"
#include "Shader.h"
#include "DistanceFog.h"
#include "../Core/Scene.h"
#include "../Core/Manager.h"
#include "../GameObjects/Camera.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>
#include <vector>

SkySunSettings MakeSkySunSettings(SkySunPreset preset)
{
	switch (preset)
	{
	case SkySunPreset::Subtle: return { true,.72f,{1.f,.91f,.76f},.78f,.12f };
	case SkySunPreset::Clear: return { true,1.18f,{1.f,.94f,.82f},1.f,.23f };
	case SkySunPreset::DesertSun: return { true,1.65f,{1.f,.83f,.59f},1.f,.44f,{5.8f,.28f,0.f,.18f,0.f,0.f} };
	case SkySunPreset::DesertStarburst: return { true,1.74f,{1.f,.86f,.64f},1.f,.48f,{7.2f,.35f,7.8f,.22f,.69f,0.f} };
	case SkySunPreset::DesertFlare: return { true,1.78f,{1.f,.86f,.66f},1.f,.48f,{7.6f,.36f,8.f,.20f,.66f,.48f} };
	case SkySunPreset::CinematicDesert: return { true,2.10f,{1.f,.82f,.58f},1.f,.52f,{10.5f,.49f,10.1f,.28f,.73f,.66f} };
	default: return {};
	}
}

void SkyBox::Init()
{
	scale_ = XMFLOAT3(100.0f, 100.0f, 100.0f);
	shader_ = AddComponent<Shader>();
	shader_->Load("Shader\\unlitTextureVS.cso", "Shader\\unlitTexturePS.cso");
	model_ = AddComponent<ModelRender>();
	model_->Load("Asset\\Model\\sky.obj");
	Scene* scene = Manager::GetScene();
	//　カメラのオブジェクトをあらかじめ取得する
	camera_ = scene ? scene->GetGameObject<Camera>() : nullptr;
}

void SkyBox::Update()
{
	// カメラの位置に追従
	if (camera_ == nullptr)
	{
		Scene* scene = Manager::GetScene();
		camera_ = scene ? scene->GetGameObject<Camera>() : nullptr;
		if (camera_ == nullptr) return;
	}
	position_ = camera_->GetPosition();
}

namespace
{
	struct alignas(16) SunConstants
	{
		XMFLOAT4X4 inverseProjection;
		XMFLOAT4 viewport;
		XMFLOAT4 colorBrightness;
		XMFLOAT4 disc;
		XMFLOAT4 glow;
		XMFLOAT4 star;
		XMFLOAT4 screenSun;
	};
	struct alignas(16) FlareConstants
	{
		XMFLOAT4 viewport;
		XMFLOAT4 center;
		XMFLOAT4 color;
	};
	constexpr UINT sunSlot = 10;
	constexpr UINT depthSlot = 10;

	XMVECTOR ViewSun(Camera& camera)
	{
		const auto d = Renderer::GetLightDirection();
		const auto direction = XMVectorSet(-d.x,-d.y,-d.z,0.f);
		const float lengthSquared = XMVectorGetX(XMVector3LengthSq(direction));
		if (!std::isfinite(lengthSquared) || lengthSquared < .0001f) return XMVectorZero();
		return XMVector3Normalize(XMVector3TransformNormal(direction,camera.GetViewMatrix()));
	}

	bool SunInView(FXMVECTOR viewSun, FXMMATRIX projection, float extent)
	{
		if (XMVectorGetZ(viewSun) <= 0.f) return false;
		const auto clipPlanes = XMMatrixTranspose(projection);
		// 太陽の中心が画面外でも、にじみが端にかかる場合は描画する。
		for (const auto axis : {clipPlanes.r[0],clipPlanes.r[1]})
			for (const float sign : {-1.f,1.f})
			{
				const auto normal = XMVector3Normalize(clipPlanes.r[3]+axis*sign);
				if (XMVectorGetX(XMVector3Dot(viewSun,normal)) < -extent) return false;
			}
		return true;
	}

	std::vector<char> ReadSkyShader(const char* path)
	{
		std::ifstream file(CompiledShaderPath(path),std::ios::binary);
		return {std::istreambuf_iterator<char>(file),std::istreambuf_iterator<char>()};
	}
}

bool SkyBox::PrepareSun()
{
	if (sunAttempted_) return sunShader_ && sunBuffer_;
	sunAttempted_ = true;
	auto* device = Renderer::GetDevice();
	const auto bytes = ReadSkyShader("Shader/skySunPS.cso");
	const D3D11_BUFFER_DESC desc{sizeof(SunConstants),D3D11_USAGE_DEFAULT,D3D11_BIND_CONSTANT_BUFFER};
	Microsoft::WRL::ComPtr<ID3D11PixelShader> shader;
	Microsoft::WRL::ComPtr<ID3D11Buffer> buffer;
	if (!device || bytes.empty() ||
		FAILED(device->CreatePixelShader(bytes.data(),bytes.size(),nullptr,&shader)) ||
		FAILED(device->CreateBuffer(&desc,nullptr,&buffer)))
	{
		// 太陽の資源を確保できない場合は通常の空を描く。
		OutputDebugStringA("Sun unavailable: skySunPS.cso or its constant buffer.\n");
		return false;
	}
	sunShader_ = std::move(shader);
	sunBuffer_ = std::move(buffer);
	return true;
}

void SkyBox::Draw()
{
	if (IsDestroy()) return;
	if (!sun_ || !sun_->enabled || !camera_ || !shader_ || !shader_->IsEnabled() ||
		!model_ || !model_->IsEnabled())
	{
		GameObject::Draw();
		return;
	}
	const XMMATRIX projection = camera_->GetProjMatrix();
	const float radius = XMConvertToRadians(sun_->diameter*.5f);
	const float sineOfHalo = std::sin(radius*3.3f);
	const auto& fx = sun_->effects;
	const auto viewSun = ViewSun(*camera_);
	const float glow = std::sin(XMConvertToRadians(fx.glowRadius));
	const float rays = std::tan(XMConvertToRadians(fx.rayLength));
	if (!SunInView(viewSun,projection,std::max({sineOfHalo,glow,rays})))
	{
		GameObject::Draw();
		return;
	}
	auto* context = Renderer::GetDeviceContext();
	D3D11_VIEWPORT viewport{};
	UINT count = 1;
	context->RSGetViewports(&count,&viewport);
	if (!count || viewport.Width <= 0.f || viewport.Height <= 0.f || !PrepareSun())
	{
		GameObject::Draw();
		return;
	}
	SunConstants data{};
	XMStoreFloat4x4(&data.inverseProjection,XMMatrixTranspose(XMMatrixInverse(nullptr,projection)));
	data.viewport = {viewport.TopLeftX,viewport.TopLeftY,2.f/viewport.Width,-2.f/viewport.Height};
	data.colorBrightness = {sun_->color.x,sun_->color.y,sun_->color.z,sun_->brightness};
	data.disc = {std::sin(radius),sineOfHalo,sun_->halo,0.f};
	data.glow = {glow,fx.glowStrength,0.f,0.f};
	data.star = {rays,std::tan(XMConvertToRadians(fx.rayWidth)),fx.rayStrength,0.f};
	const auto clip = XMVector4Transform(viewSun,projection);
	data.screenSun = {XMVectorGetX(clip)/XMVectorGetW(clip),XMVectorGetY(clip)/XMVectorGetW(clip),
		1.f/XMVectorGetX(projection.r[0]),1.f/XMVectorGetY(projection.r[1])};
	context->UpdateSubresource(sunBuffer_.Get(),0,nullptr,&data,0,0);

	// 既存の空のメッシュとUVを使い、ピクセルシェーダーだけを置き換える。
	Renderer::SetWorldMatrix(GetWorldMatrix());
	shader_->Draw();
	Microsoft::WRL::ComPtr<ID3D11PixelShader> previousShader;
	Microsoft::WRL::ComPtr<ID3D11Buffer> previousBuffer;
	context->PSGetShader(&previousShader,nullptr,nullptr);
	context->PSGetConstantBuffers(sunSlot,1,&previousBuffer);
	context->PSSetShader(sunShader_.Get(),nullptr,0);
	ID3D11Buffer* buffer = sunBuffer_.Get();
	context->PSSetConstantBuffers(sunSlot,1,&buffer);
	model_->Draw();
	context->PSSetShader(previousShader.Get(),nullptr,0);
	buffer = previousBuffer.Get();
	context->PSSetConstantBuffers(sunSlot,1,&buffer);
}

bool SkyBox::PrepareFlareResources()
{
	if (flareAttempted_) return flareRasterizer_ != nullptr;
	flareAttempted_ = true;
	auto* device = Renderer::GetDevice();
	const auto vs = ReadSkyShader("Shader/sunFlareVS.cso");
	const auto ps = ReadSkyShader("Shader/sunFlarePS.cso");
	const D3D11_BUFFER_DESC desc{sizeof(FlareConstants),D3D11_USAGE_DEFAULT,D3D11_BIND_CONSTANT_BUFFER};
	D3D11_BLEND_DESC blend{};
	blend.RenderTarget[0] = {TRUE,D3D11_BLEND_SRC_ALPHA,D3D11_BLEND_INV_SRC_ALPHA,D3D11_BLEND_OP_ADD,
		D3D11_BLEND_ONE,D3D11_BLEND_ZERO,D3D11_BLEND_OP_ADD,
		D3D11_COLOR_WRITE_ENABLE_RED|D3D11_COLOR_WRITE_ENABLE_GREEN|D3D11_COLOR_WRITE_ENABLE_BLUE};
	D3D11_RASTERIZER_DESC rasterizer{};
	rasterizer.FillMode = D3D11_FILL_SOLID;
	rasterizer.CullMode = D3D11_CULL_NONE;
	rasterizer.DepthClipEnable = TRUE;
	if (device && !vs.empty() && !ps.empty() &&
		SUCCEEDED(device->CreateVertexShader(vs.data(),vs.size(),nullptr,&flareVertex_)) &&
		SUCCEEDED(device->CreatePixelShader(ps.data(),ps.size(),nullptr,&flarePixel_)) &&
		SUCCEEDED(device->CreateBuffer(&desc,nullptr,&flareBuffer_)) &&
		SUCCEEDED(device->CreateBlendState(&blend,&flareBlend_)) &&
		SUCCEEDED(device->CreateRasterizerState(&rasterizer,&flareRasterizer_)))
		return true;

	// 一部だけ生成できた場合も解放し、空と太陽の描画は継続する。
	flareVertex_.Reset();
	flarePixel_.Reset();
	flareBuffer_.Reset();
	flareBlend_.Reset();
	flareRasterizer_.Reset();
	OutputDebugStringA("Lens flare unavailable: sunFlareVS.cso, sunFlarePS.cso or draw resources.\n");
	return false;
}

bool SkyBox::PrepareSunFlare(const SceneDepth& depth,const DistanceFogSettings* fog)
{
	if (!sun_ || !sun_->enabled || sun_->effects.flareStrength <= 0.f || !camera_ || !depth.ShaderView()) return false;
	const auto viewSun = ViewSun(*camera_);
	const float z = XMVectorGetZ(viewSun);
	if (z <= 0.f) return false;
	const auto projection = camera_->GetProjMatrix();
	const auto clip = XMVector4Transform(viewSun,projection);
	const float x = XMVectorGetX(clip)/XMVectorGetW(clip), y = XMVectorGetY(clip)/XMVectorGetW(clip);
	if (std::abs(x) >= 1.f || std::abs(y) >= 1.f) return false;

	auto* context = Renderer::GetDeviceContext();
	D3D11_VIEWPORT viewport{};
	UINT count = 1;
	context->RSGetViewports(&count,&viewport);
	if (!count || viewport.Width <= 0.f || viewport.Height <= 0.f || !PrepareSun() || !PrepareFlareResources()) return false;
	const float radius = std::tan(XMConvertToRadians(sun_->diameter*.5f))*
		XMVectorGetY(projection.r[1])*viewport.Height*.5f/z;
	const float edge = std::min((1.f-std::abs(x))*viewport.Width,(1.f-std::abs(y))*viewport.Height)*.5f;
	const float fade = std::clamp(edge/(16.f+2.f*radius),0.f,1.f);
	const float fogTransmittance = fog ? std::exp(-fog->density*std::max(0.f,DistanceFogSkyDistance-fog->start)) : 1.f;
	FlareConstants data{{viewport.TopLeftX,viewport.TopLeftY,viewport.Width,viewport.Height},
		{viewport.TopLeftX+(x*.5f+.5f)*viewport.Width,viewport.TopLeftY+(.5f-y*.5f)*viewport.Height,radius,
			sun_->brightness*sun_->effects.flareStrength*fogTransmittance*fade*fade*(3.f-2.f*fade)},
		{sun_->color.x,sun_->color.y,sun_->color.z,0.f}};
	context->UpdateSubresource(flareBuffer_.Get(),0,nullptr,&data,0,0);
	return true;
}

void SkyBox::DrawSunFlare(const SceneDepth& depth)
{
	auto* context = Renderer::GetDeviceContext();
	using Microsoft::WRL::ComPtr;
	ComPtr<ID3D11RenderTargetView> target;
	ComPtr<ID3D11DepthStencilView> dsv;
	ComPtr<ID3D11BlendState> blend;
	ComPtr<ID3D11RasterizerState> rasterizer;
	ComPtr<ID3D11VertexShader> vertex;
	ComPtr<ID3D11PixelShader> pixel;
	ComPtr<ID3D11InputLayout> layout;
	ComPtr<ID3D11Buffer> vsConstants,psConstants;
	ComPtr<ID3D11ShaderResourceView> oldDepth;
	D3D11_PRIMITIVE_TOPOLOGY topology{};
	float factor[4]{};
	UINT mask{};
	context->OMGetRenderTargets(1,&target,&dsv);
	context->OMGetBlendState(&blend,factor,&mask);
	context->RSGetState(&rasterizer);
	context->VSGetShader(&vertex,nullptr,nullptr);
	context->PSGetShader(&pixel,nullptr,nullptr);
	context->IAGetPrimitiveTopology(&topology);
	context->IAGetInputLayout(&layout);
	context->VSGetConstantBuffers(sunSlot,1,&vsConstants);
	context->PSGetConstantBuffers(sunSlot,1,&psConstants);
	context->VSGetShaderResources(depthSlot,1,&oldDepth);

	// 深度の書き込みビューを外してから、頂点シェーダーで太陽周辺の被覆を測る。
	context->OMSetRenderTargets(1,target.GetAddressOf(),nullptr);
	context->OMSetBlendState(flareBlend_.Get(),nullptr,UINT_MAX);
	context->RSSetState(flareRasterizer_.Get());
	context->IASetInputLayout(nullptr);
	context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	context->VSSetShader(flareVertex_.Get(),nullptr,0);
	context->PSSetShader(flarePixel_.Get(),nullptr,0);
	context->VSSetConstantBuffers(sunSlot,1,flareBuffer_.GetAddressOf());
	context->PSSetConstantBuffers(sunSlot,1,flareBuffer_.GetAddressOf());
	auto* srv = depth.ShaderView();
	context->VSSetShaderResources(depthSlot,1,&srv);
	context->Draw(3,0);
	ID3D11ShaderResourceView* none = nullptr;
	context->VSSetShaderResources(depthSlot,1,&none);
	context->OMSetRenderTargets(1,target.GetAddressOf(),dsv.Get());
	context->VSSetShaderResources(depthSlot,1,oldDepth.GetAddressOf());
	context->OMSetBlendState(blend.Get(),factor,mask);
	context->RSSetState(rasterizer.Get());
	context->VSSetShader(vertex.Get(),nullptr,0);
	context->PSSetShader(pixel.Get(),nullptr,0);
	context->IASetInputLayout(layout.Get());
	context->IASetPrimitiveTopology(topology);
	context->VSSetConstantBuffers(sunSlot,1,vsConstants.GetAddressOf());
	context->PSSetConstantBuffers(sunSlot,1,psConstants.GetAddressOf());
}
