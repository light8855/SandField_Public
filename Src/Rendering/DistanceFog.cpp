#include "DistanceFog.h"
#include "CompiledShaderPath.h"
#include <cmath>
#include <fstream>
#include <iterator>
#include <vector>
#include <utility>

using Microsoft::WRL::ComPtr;

namespace
{
	constexpr UINT fogConstants = 8;
	constexpr UINT sceneDepthSlot = 10;

	struct alignas(16) FogConstants
	{
		XMFLOAT4X4 inverseProjection;
		XMFLOAT4X4 inverseView;
		XMFLOAT4 colorDensity;
		XMFLOAT4 viewParameters; // inverse width/height、開始距離、空の評価距離
	};
	static_assert(sizeof(FogConstants) == 160);

	std::vector<char> ReadShader(const char* path)
	{
		std::ifstream file(CompiledShaderPath(path), std::ios::binary);
		return { std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>() };
	}
}

bool SceneDepth::Initialize(ID3D11Device* device, UINT width, UINT height)
{
	*this = {};
	if (!device || width == 0 || height == 0) return false;
	D3D11_TEXTURE2D_DESC texture{ width, height, 1, 1, DXGI_FORMAT_R16_TYPELESS,
		{1, 0}, D3D11_USAGE_DEFAULT, D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE };
	D3D11_DEPTH_STENCIL_VIEW_DESC dsv{};
	dsv.Format = DXGI_FORMAT_D16_UNORM;
	dsv.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
	D3D11_SHADER_RESOURCE_VIEW_DESC srv{};
	srv.Format = DXGI_FORMAT_R16_UNORM;
	srv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
	srv.Texture2D.MipLevels = 1;
	ComPtr<ID3D11Texture2D> resource;
	ComPtr<ID3D11DepthStencilView> writable, readOnly;
	ComPtr<ID3D11ShaderResourceView> shaderView;
	UINT support{};
	if (SUCCEEDED(device->CheckFormatSupport(srv.Format, &support)) &&
		(support & D3D11_FORMAT_SUPPORT_SHADER_LOAD) &&
		SUCCEEDED(device->CreateTexture2D(&texture, nullptr, &resource)) &&
		SUCCEEDED(device->CreateDepthStencilView(resource.Get(), &dsv, &writable)) &&
		SUCCEEDED(device->CreateShaderResourceView(resource.Get(), &srv, &shaderView)))
	{
		dsv.Flags = D3D11_DSV_READ_ONLY_DEPTH;
		if (SUCCEEDED(device->CreateDepthStencilView(resource.Get(), &dsv, &readOnly)))
		{
			writable_ = std::move(writable);
			readOnly_ = std::move(readOnly);
			shaderView_ = std::move(shaderView);
			return true;
		}
	}

	// 読み取りに必要なビューを揃えられない場合も従来の深度描画を利用する。
	texture.Format = DXGI_FORMAT_D16_UNORM;
	texture.BindFlags = D3D11_BIND_DEPTH_STENCIL;
	dsv.Flags = 0;
	shaderView.Reset();
	readOnly.Reset();
	writable.Reset();
	resource.Reset();
	return SUCCEEDED(device->CreateTexture2D(&texture, nullptr, &resource)) &&
		SUCCEEDED(device->CreateDepthStencilView(resource.Get(), &dsv, &writable_));
}

bool DistanceFogPass::Initialize(ID3D11Device* device)
{
	if (attempted_) return constants_ != nullptr;
	attempted_ = true;
	const auto vs = ReadShader("Shader/distanceFogVS.cso");
	const auto opaque = ReadShader("Shader/distanceFogPS.cso");
	const auto transparent = ReadShader("Shader/distanceFogTransparentPS.cso");
	if (vs.empty() || opaque.empty() || transparent.empty() ||
		FAILED(device->CreateVertexShader(vs.data(), vs.size(), nullptr, &fullScreen_)) ||
		FAILED(device->CreatePixelShader(opaque.data(), opaque.size(), nullptr, &opaque_)) ||
		FAILED(device->CreatePixelShader(transparent.data(), transparent.size(), nullptr, &transparent_))) return false;

	D3D11_BLEND_DESC blend{};
	auto& target = blend.RenderTarget[0];
	target = { TRUE, D3D11_BLEND_SRC_ALPHA, D3D11_BLEND_INV_SRC_ALPHA, D3D11_BLEND_OP_ADD,
		D3D11_BLEND_ONE, D3D11_BLEND_ZERO, D3D11_BLEND_OP_ADD,
		D3D11_COLOR_WRITE_ENABLE_RED | D3D11_COLOR_WRITE_ENABLE_GREEN | D3D11_COLOR_WRITE_ENABLE_BLUE };
	D3D11_RASTERIZER_DESC rasterizer{};
	rasterizer.FillMode = D3D11_FILL_SOLID;
	rasterizer.CullMode = D3D11_CULL_NONE;
	rasterizer.DepthClipEnable = TRUE;
	const D3D11_BUFFER_DESC desc{ sizeof(FogConstants), D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER };
	return SUCCEEDED(device->CreateBlendState(&blend, &blend_)) &&
		SUCCEEDED(device->CreateRasterizerState(&rasterizer, &rasterizer_)) &&
		SUCCEEDED(device->CreateBuffer(&desc, nullptr, &constants_));
}

bool DistanceFogPass::Prepare(ID3D11DeviceContext* context, FXMMATRIX view, CXMMATRIX projection,
	UINT width, UINT height, const DistanceFogSettings& settings)
{
	if (!settings.enabled || !std::isfinite(settings.density) || settings.density <= 0.f ||
		!std::isfinite(settings.start) || !context || width == 0 || height == 0) return false;
	const auto inverseProjection = XMMatrixInverse(nullptr, projection);
	const auto inverseView = XMMatrixInverse(nullptr, view);
	if (XMMatrixIsInfinite(inverseProjection) || XMMatrixIsNaN(inverseProjection) ||
		XMMatrixIsInfinite(inverseView) || XMMatrixIsNaN(inverseView)) return false;
	if (!attempted_)
	{
		ComPtr<ID3D11Device> device;
		context->GetDevice(&device);
		if (!Initialize(device.Get()))
		{
			*this = {};
			attempted_ = true;
			OutputDebugStringA("Distance fog resources unavailable. Continuing with the original draw path.\n");
		}
	}
	if (!constants_) return false;

	FogConstants data{};
	XMStoreFloat4x4(&data.inverseProjection, XMMatrixTranspose(inverseProjection));
	XMStoreFloat4x4(&data.inverseView, XMMatrixTranspose(inverseView));
	data.colorDensity = { settings.color.x, settings.color.y, settings.color.z, settings.density };
	data.viewParameters = { 1.f / width, 1.f / height, settings.start, DistanceFogSkyDistance };
	context->UpdateSubresource(constants_.Get(), 0, nullptr, &data, 0, 0);
	return true;
}

void DistanceFogPass::Composite(ID3D11DeviceContext* context, ID3D11ShaderResourceView* depth) const
{
	ComPtr<ID3D11RenderTargetView> target;
	ComPtr<ID3D11DepthStencilView> depthTarget;
	ComPtr<ID3D11VertexShader> vertexShader;
	ComPtr<ID3D11PixelShader> pixelShader;
	ComPtr<ID3D11InputLayout> layout;
	ComPtr<ID3D11BlendState> blend;
	ComPtr<ID3D11RasterizerState> rasterizer;
	ComPtr<ID3D11Buffer> constants;
	ComPtr<ID3D11ShaderResourceView> previousDepth;
	D3D11_PRIMITIVE_TOPOLOGY topology{};
	float blendFactor[4]{};
	UINT sampleMask{};

	context->OMGetRenderTargets(1, &target, &depthTarget);
	context->OMGetBlendState(&blend, blendFactor, &sampleMask);
	context->RSGetState(&rasterizer);
	context->VSGetShader(&vertexShader, nullptr, nullptr);
	context->PSGetShader(&pixelShader, nullptr, nullptr);
	context->IAGetInputLayout(&layout);
	context->IAGetPrimitiveTopology(&topology);
	context->PSGetConstantBuffers(fogConstants, 1, &constants);
	context->PSGetShaderResources(sceneDepthSlot, 1, &previousDepth);

	// 深度を書けるDSVを外してからSRVをバインドする。色は固定機能の合成を使う。
	context->OMSetRenderTargets(1, target.GetAddressOf(), nullptr);
	context->OMSetBlendState(blend_.Get(), nullptr, UINT_MAX);
	context->RSSetState(rasterizer_.Get());
	context->PSSetShaderResources(sceneDepthSlot, 1, &depth);
	context->PSSetConstantBuffers(fogConstants, 1, constants_.GetAddressOf());
	context->IASetInputLayout(nullptr);
	context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	context->VSSetShader(fullScreen_.Get(), nullptr, 0);
	context->PSSetShader(opaque_.Get(), nullptr, 0);
	context->Draw(3, 0);

	context->PSSetShaderResources(sceneDepthSlot, 1, previousDepth.GetAddressOf());
	context->OMSetRenderTargets(1, target.GetAddressOf(), depthTarget.Get());
	context->OMSetBlendState(blend.Get(), blendFactor, sampleMask);
	context->RSSetState(rasterizer.Get());
	context->VSSetShader(vertexShader.Get(), nullptr, 0);
	context->PSSetShader(pixelShader.Get(), nullptr, 0);
	context->IASetInputLayout(layout.Get());
	context->IASetPrimitiveTopology(topology);
	context->PSSetConstantBuffers(fogConstants, 1, constants.GetAddressOf());
}

void DistanceFogPass::BeginTransparency(ID3D11DeviceContext* context)
{
	context->PSGetConstantBuffers(fogConstants, 1, &previousTransparentConstants_);
	context->PSGetShader(&previousTransparentShader_, nullptr, nullptr);
	context->PSSetConstantBuffers(fogConstants, 1, constants_.GetAddressOf());
	transparencyActive_ = true;
}

bool DistanceFogPass::BindTransparency(ID3D11DeviceContext* context) const
{
	if (!transparencyActive_) return false;
	context->PSSetShader(transparent_.Get(), nullptr, 0);
	return true;
}

void DistanceFogPass::EndTransparency(ID3D11DeviceContext* context)
{
	context->PSSetConstantBuffers(fogConstants, 1, previousTransparentConstants_.GetAddressOf());
	context->PSSetShader(previousTransparentShader_.Get(), nullptr, 0);
	previousTransparentConstants_.Reset();
	previousTransparentShader_.Reset();
	transparencyActive_ = false;
}
