
#include "Renderer.h"
#include "CompiledShaderPath.h"
#include "ParticleEmitter.h"
#include "DistanceFog.h"
#include <DirectXCollision.h>
#include <algorithm>
#include <io.h>
#include <cmath>
#include <cstddef>
#include <fstream>
#include <iterator>
#include <vector>


D3D_FEATURE_LEVEL       Renderer::s_featureLevel = D3D_FEATURE_LEVEL_11_0;

ID3D11Device*           Renderer::s_device{};
ID3D11DeviceContext*    Renderer::s_deviceContext{};
IDXGISwapChain*         Renderer::s_swapChain{};
ID3D11RenderTargetView* Renderer::s_renderTargetView{};
SceneDepth Renderer::s_sceneDepth;
DistanceFogPass Renderer::s_distanceFog;

ID3D11Buffer*			Renderer::s_worldBuffer{};
ID3D11Buffer*			Renderer::s_viewBuffer{};
ID3D11Buffer*			Renderer::s_projectionBuffer{};
ID3D11Buffer*			Renderer::s_materialBuffer{};
ID3D11Buffer*			Renderer::s_lightBuffer{};
ID3D11Buffer*			Renderer::s_shadowBuffer{};

ID3D11DepthStencilView*		Renderer::s_shadowDepthStencilViews[SHADOW_CASCADE_COUNT]{};
ID3D11ShaderResourceView*	Renderer::s_shadowShaderResourceView{};
ID3D11SamplerState*			Renderer::s_shadowSamplerState{};
ID3D11SamplerState*			Renderer::s_samplerState{};
ID3D11RasterizerState*		Renderer::s_shadowRasterizerState{};
ID3D11VertexShader*			Renderer::s_shadowVertexShader{};
ID3D11InputLayout*			Renderer::s_shadowVertexLayout{};
XMFLOAT4					Renderer::s_lightDirection = XMFLOAT4(0.0f, -1.0f, 0.0f, 0.0f);

ID3D11DepthStencilState*	Renderer::s_depthStateEnable{};
ID3D11DepthStencilState*	Renderer::s_depthStateDisable{};

ID3D11BlendState*			Renderer::s_blendState{};
ID3D11BlendState*			Renderer::s_blendStateATC{};
ID3D11BlendState*			Renderer::s_blendStateAdd{};

ID3D11RasterizerState*		Renderer::s_rasterizerStateCullBack{};
ID3D11RasterizerState*		Renderer::s_rasterizerStateCullNone{};

namespace
{
	// ステージ（64×64）と高さ方向に広がる大型StagePropを描画範囲に収めるため、
	// ライト視点の正射影範囲を160×160に設定する。
	constexpr UINT SHADOW_MAP_SIZE = 2048;
	constexpr float SHADOW_ORTHOGRAPHIC_SIZE = 160.0f;
	constexpr float SHADOW_CAMERA_DISTANCE = 110.0f;
	constexpr float SHADOW_NEAR_PLANE = 1.0f;
	constexpr float SHADOW_FAR_PLANE = 220.0f;
	constexpr float NEAR_SHADOW_SPLIT_DEPTH = 16.0f;
	constexpr float NEAR_SHADOW_BLEND_WIDTH = 2.0f;
	constexpr float NEAR_SHADOW_GUARD_TEXELS = 3.0f;

	// シャドウマップの生成時と深度比較時にバイアスを適用し、
	// モデル表面に不要な影が発生するのを抑える。
	constexpr INT SHADOW_RASTER_DEPTH_BIAS = 250;
	constexpr float SHADOW_SLOPE_SCALED_BIAS = 1.5f;
	constexpr float SHADOW_SHADER_DEPTH_BIAS = 0.0008f;
	constexpr float SHADOW_STRENGTH = 0.65f;

	ShadowConstantBuffer shadowData{};
	static_assert(SHADOW_CASCADE_COUNT == 2);
	static_assert(sizeof(ShadowConstantBuffer) == 160);
	static_assert(offsetof(ShadowConstantBuffer, texelSize_) == 128);
	static_assert(offsetof(ShadowConstantBuffer, activeCascade_) == 144);
	static_assert(offsetof(ShadowConstantBuffer, cascadeSplitDepth_) == 152);
	static_assert(offsetof(ShadowConstantBuffer, cascadeBlendStart_) == 156);

	void FitNearShadowCascade(FXMMATRIX cameraView, CXMMATRIX cameraProjection, CXMMATRIX lightView)
	{
		BoundingFrustum frustum;
		BoundingFrustum::CreateFromMatrix(frustum, cameraProjection);
		const float splitDepth = (std::min)(NEAR_SHADOW_SPLIT_DEPTH, frustum.Far);
		if (!(frustum.Near > 0.0f && splitDepth > frustum.Near))
		{
			return;
		}

		// 視錐台を球で包み、カメラの向きが変わっても投影幅を保つ。
		const float halfDepth = (splitDepth - frustum.Near) * 0.5f;
		const float halfWidth = splitDepth * (std::max)(std::fabs(frustum.LeftSlope), std::fabs(frustum.RightSlope));
		const float halfHeight = splitDepth * (std::max)(std::fabs(frustum.BottomSlope), std::fabs(frustum.TopSlope));
		const float radius = std::sqrt(halfDepth * halfDepth + halfWidth * halfWidth + halfHeight * halfHeight);

		// PCFと中心の丸めに必要な余白を取り、XY中心をテクセル格子に揃える。
		const float halfSize = radius / (1.0f - 2.0f * NEAR_SHADOW_GUARD_TEXELS / SHADOW_MAP_SIZE);
		if (!(halfSize > 0.0f && std::isfinite(halfSize)))
		{
			return;
		}

		const float texel = 2.0f * halfSize / SHADOW_MAP_SIZE;
		const XMMATRIX cameraToLight = XMMatrixInverse(nullptr, cameraView) * lightView;
		const XMVECTOR center = XMVector3TransformCoord(XMVectorSet(0.0f, 0.0f, frustum.Near + halfDepth, 1.0f),
			cameraToLight);
		const float centerX = std::round(XMVectorGetX(center) / texel) * texel;
		const float centerY = std::round(XMVectorGetY(center) / texel) * texel;
		if (!std::isfinite(centerX) || !std::isfinite(centerY))
		{
			return;
		}

		// 画面外から影を落とす物体のため、ライトの深度範囲は遠距離側と共通にする。
		const XMMATRIX nearProjection = XMMatrixOrthographicOffCenterLH(
			centerX - halfSize, centerX + halfSize, centerY - halfSize, centerY + halfSize,
			SHADOW_NEAR_PLANE, SHADOW_FAR_PLANE);
		XMStoreFloat4x4(&shadowData.lightViewProjection_[static_cast<UINT>(ShadowCascade::NEAR_RANGE)],
			XMMatrixTranspose(lightView * nearProjection));
		shadowData.cascadeSplitDepth_ = splitDepth;
		shadowData.cascadeBlendStart_ = (std::max)(frustum.Near, splitDepth - NEAR_SHADOW_BLEND_WIDTH);
	}
}

bool Renderer::Init()
{
	HRESULT hr = S_OK;

	// デバイス、スワップチェーン作成
	DXGI_SWAP_CHAIN_DESC swapChainDesc{};
	swapChainDesc.BufferCount = 1;
	swapChainDesc.BufferDesc.Width = SCREEN_WIDTH;
	swapChainDesc.BufferDesc.Height = SCREEN_HEIGHT;
	swapChainDesc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
	swapChainDesc.BufferDesc.RefreshRate.Numerator = 60;
	swapChainDesc.BufferDesc.RefreshRate.Denominator = 1;
	swapChainDesc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
	swapChainDesc.OutputWindow = GetWindow();
	swapChainDesc.SampleDesc.Count = 1;
	swapChainDesc.SampleDesc.Quality = 0;
	swapChainDesc.Windowed = TRUE;

	hr = D3D11CreateDeviceAndSwapChain( nullptr,
										D3D_DRIVER_TYPE_HARDWARE,
										nullptr,
										0,
										nullptr,
										0,
										D3D11_SDK_VERSION,
										&swapChainDesc,
										&s_swapChain,
										&s_device,
										&s_featureLevel,
										&s_deviceContext );

	if (FAILED(hr)) return false;

	// バックバッファとビューがそろってから描画先を設定する。
	Microsoft::WRL::ComPtr<ID3D11Texture2D> renderTarget;
	if (FAILED(s_swapChain->GetBuffer(0, IID_PPV_ARGS(renderTarget.GetAddressOf()))) ||
		FAILED(s_device->CreateRenderTargetView(renderTarget.Get(), nullptr, &s_renderTargetView)))
		return false;

	// シャドウとは独立した画面深度。SRVを確保できない場合は通常のDSVで描画する。
	if (!s_sceneDepth.Initialize(s_device, swapChainDesc.BufferDesc.Width, swapChainDesc.BufferDesc.Height))
		return false;
	s_deviceContext->OMSetRenderTargets(1, &s_renderTargetView, s_sceneDepth.Writable());

	// ビューポート設定
	D3D11_VIEWPORT viewport;
	viewport.Width = (FLOAT)SCREEN_WIDTH;
	viewport.Height = (FLOAT)SCREEN_HEIGHT;
	viewport.MinDepth = 0.0f;
	viewport.MaxDepth = 1.0f;
	viewport.TopLeftX = 0;
	viewport.TopLeftY = 0;
	s_deviceContext->RSSetViewports( 1, &viewport );

	// ラスタライザステート設定
	D3D11_RASTERIZER_DESC rasterizerDesc{};
	rasterizerDesc.FillMode = D3D11_FILL_SOLID; 
	rasterizerDesc.CullMode = D3D11_CULL_BACK; 
	rasterizerDesc.DepthClipEnable = TRUE; 
	rasterizerDesc.MultisampleEnable = FALSE; 
	rasterizerDesc.AntialiasedLineEnable = FALSE;
	rasterizerDesc.DepthBias = 0;
	rasterizerDesc.DepthBiasClamp = 0.0f;
	rasterizerDesc.SlopeScaledDepthBias = 0.0f;
	rasterizerDesc.ScissorEnable = FALSE;

	// 背面カリング（通常）
	s_device->CreateRasterizerState( &rasterizerDesc, &s_rasterizerStateCullBack );

	// カリングなし（両面）
	rasterizerDesc.CullMode = D3D11_CULL_NONE;
	s_device->CreateRasterizerState( &rasterizerDesc, &s_rasterizerStateCullNone );

	// 初期状態は背面カリング
	s_deviceContext->RSSetState( s_rasterizerStateCullBack );

	// Shadow Pass 専用 Rasterizer State。値はここへ集約して調整可能にする。
	rasterizerDesc.CullMode = D3D11_CULL_BACK;
	rasterizerDesc.DepthBias = SHADOW_RASTER_DEPTH_BIAS;
	rasterizerDesc.SlopeScaledDepthBias = SHADOW_SLOPE_SCALED_BIAS;
	s_device->CreateRasterizerState(&rasterizerDesc, &s_shadowRasterizerState);

	// ブレンドステート設定
	D3D11_BLEND_DESC blendDesc{};
	blendDesc.AlphaToCoverageEnable = FALSE;
	blendDesc.IndependentBlendEnable = FALSE;
	blendDesc.RenderTarget[0].BlendEnable = TRUE;
	blendDesc.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
	blendDesc.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
	blendDesc.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
	blendDesc.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
	blendDesc.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ZERO;
	blendDesc.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
	blendDesc.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;

	s_device->CreateBlendState( &blendDesc, &s_blendState );

	blendDesc.AlphaToCoverageEnable = TRUE;
	s_device->CreateBlendState( &blendDesc, &s_blendStateATC );
	
	// 加算合成用ブレンドステート作成
	blendDesc.AlphaToCoverageEnable = FALSE;
	blendDesc.RenderTarget[0].DestBlend = D3D11_BLEND_ONE;
	s_device->CreateBlendState( &blendDesc, &s_blendStateAdd );

	float blendFactor[4] = {0.0f, 0.0f, 0.0f, 0.0f};
	s_deviceContext->OMSetBlendState(s_blendState, blendFactor, 0xffffffff );

	// デプスステンシルステート設定
	D3D11_DEPTH_STENCIL_DESC depthStencilDesc{};
	depthStencilDesc.DepthEnable = TRUE;
	depthStencilDesc.DepthWriteMask	= D3D11_DEPTH_WRITE_MASK_ALL;
	depthStencilDesc.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
	depthStencilDesc.StencilEnable = FALSE;

	s_device->CreateDepthStencilState( &depthStencilDesc, &s_depthStateEnable );//深度有効ステート

	//depthStencilDesc.DepthEnable = FALSE;
	depthStencilDesc.DepthWriteMask	= D3D11_DEPTH_WRITE_MASK_ZERO;
	s_device->CreateDepthStencilState( &depthStencilDesc, &s_depthStateDisable );//深度テスト有効・深度書き込み無効のステート

	s_deviceContext->OMSetDepthStencilState( s_depthStateEnable, 0 );

	// サンプラーステート設定
	D3D11_SAMPLER_DESC samplerDesc{};
	samplerDesc.Filter = D3D11_FILTER_ANISOTROPIC;
	samplerDesc.AddressU = D3D11_TEXTURE_ADDRESS_WRAP;
	samplerDesc.AddressV = D3D11_TEXTURE_ADDRESS_WRAP;
	samplerDesc.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
	samplerDesc.MaxAnisotropy = 4;
	samplerDesc.MaxLOD = D3D11_FLOAT32_MAX;

	s_device->CreateSamplerState(&samplerDesc, &s_samplerState);

	if (s_samplerState)
	{
		s_deviceContext->PSSetSamplers(0, 1, &s_samplerState);
	}

	// Directional Light 用 Shadow Map。24bit depth は比較サンプラーと相性がよく、
	// 2048x2048 なら現在のステージ規模で品質とコストのバランスが取れる。
	ID3D11Texture2D* shadowTexture = nullptr;
	D3D11_TEXTURE2D_DESC shadowTextureDesc{};
	shadowTextureDesc.Width = SHADOW_MAP_SIZE;
	shadowTextureDesc.Height = SHADOW_MAP_SIZE;
	shadowTextureDesc.MipLevels = 1;
	shadowTextureDesc.ArraySize = SHADOW_CASCADE_COUNT;
	shadowTextureDesc.Format = DXGI_FORMAT_R24G8_TYPELESS;
	shadowTextureDesc.SampleDesc.Count = 1;
	shadowTextureDesc.Usage = D3D11_USAGE_DEFAULT;
	shadowTextureDesc.BindFlags = D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE;
	hr = s_device->CreateTexture2D(&shadowTextureDesc, nullptr, &shadowTexture);

	if (SUCCEEDED(hr))
	{
		D3D11_DEPTH_STENCIL_VIEW_DESC shadowDsvDesc{};
		shadowDsvDesc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
		shadowDsvDesc.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2DARRAY;
		shadowDsvDesc.Texture2DArray.ArraySize = 1;
		for (UINT slice = 0; slice < SHADOW_CASCADE_COUNT && SUCCEEDED(hr); ++slice)
		{
			shadowDsvDesc.Texture2DArray.FirstArraySlice = slice;
			hr = s_device->CreateDepthStencilView(shadowTexture, &shadowDsvDesc, &s_shadowDepthStencilViews[slice]);
		}

		if (SUCCEEDED(hr))
		{
			D3D11_SHADER_RESOURCE_VIEW_DESC shadowSrvDesc{};
			shadowSrvDesc.Format = DXGI_FORMAT_R24_UNORM_X8_TYPELESS;
			shadowSrvDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DARRAY;
			shadowSrvDesc.Texture2DArray.MipLevels = 1;
			shadowSrvDesc.Texture2DArray.ArraySize = SHADOW_CASCADE_COUNT;
			hr = s_device->CreateShaderResourceView(shadowTexture, &shadowSrvDesc, &s_shadowShaderResourceView);
		}
		shadowTexture->Release();
		if (FAILED(hr))
		{
			for (auto*& depthView : s_shadowDepthStencilViews)
			{
				SAFE_RELEASE(depthView);
			}
		}
	}

	D3D11_SAMPLER_DESC shadowSamplerDesc{};
	shadowSamplerDesc.Filter = D3D11_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT;
	shadowSamplerDesc.AddressU = D3D11_TEXTURE_ADDRESS_BORDER;
	shadowSamplerDesc.AddressV = D3D11_TEXTURE_ADDRESS_BORDER;
	shadowSamplerDesc.AddressW = D3D11_TEXTURE_ADDRESS_BORDER;
	shadowSamplerDesc.BorderColor[0] = 1.0f;
	shadowSamplerDesc.BorderColor[1] = 1.0f;
	shadowSamplerDesc.BorderColor[2] = 1.0f;
	shadowSamplerDesc.BorderColor[3] = 1.0f;
	shadowSamplerDesc.ComparisonFunc = D3D11_COMPARISON_LESS_EQUAL;
	shadowSamplerDesc.MaxLOD = D3D11_FLOAT32_MAX;
	hr = s_device->CreateSamplerState(&shadowSamplerDesc, &s_shadowSamplerState);

	if (_waccess(CompiledShaderPath("Shader\\shadowDepthVS.cso").c_str(), 0) == 0)
	{
		CreateVertexShader(&s_shadowVertexShader, &s_shadowVertexLayout, "Shader\\shadowDepthVS.cso");
	}

	// 定数バッファ生成
	D3D11_BUFFER_DESC bufferDesc{};
	bufferDesc.ByteWidth = sizeof(XMFLOAT4X4);
	bufferDesc.Usage = D3D11_USAGE_DEFAULT;
	bufferDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
	bufferDesc.CPUAccessFlags = 0;
	bufferDesc.MiscFlags = 0;
	bufferDesc.StructureByteStride = sizeof(float);

	s_device->CreateBuffer( &bufferDesc, nullptr, &s_worldBuffer );
	s_deviceContext->VSSetConstantBuffers( 0, 1, &s_worldBuffer);

	s_device->CreateBuffer( &bufferDesc, nullptr, &s_viewBuffer );
	s_deviceContext->VSSetConstantBuffers( 1, 1, &s_viewBuffer );
	s_deviceContext->PSSetConstantBuffers( 1, 1, &s_viewBuffer );

	s_device->CreateBuffer( &bufferDesc, nullptr, &s_projectionBuffer );
	s_deviceContext->VSSetConstantBuffers( 2, 1, &s_projectionBuffer );

	bufferDesc.ByteWidth = sizeof(MATERIAL);

	s_device->CreateBuffer( &bufferDesc, nullptr, &s_materialBuffer );
	s_deviceContext->VSSetConstantBuffers( 3, 1, &s_materialBuffer );
	s_deviceContext->PSSetConstantBuffers( 3, 1, &s_materialBuffer );

	bufferDesc.ByteWidth = sizeof(LIGHT);

	s_device->CreateBuffer( &bufferDesc, nullptr, &s_lightBuffer );
	s_deviceContext->VSSetConstantBuffers( 4, 1, &s_lightBuffer );
	s_deviceContext->PSSetConstantBuffers( 4, 1, &s_lightBuffer );

	bufferDesc.ByteWidth = sizeof(ShadowConstantBuffer);
	// 影パスの前や影を描かないシーンでは、シェーダー側の影参照を無効にする。
	ShadowConstantBuffer initialShadowData{};
	D3D11_SUBRESOURCE_DATA shadowBufferData{};
	shadowBufferData.pSysMem = &initialShadowData;
	s_device->CreateBuffer(&bufferDesc, &shadowBufferData, &s_shadowBuffer);
	s_deviceContext->VSSetConstantBuffers(5, 1, &s_shadowBuffer);
	s_deviceContext->PSSetConstantBuffers(5, 1, &s_shadowBuffer);

	// ライト初期化
	LIGHT light{};
	light.Enable = true;
	light.Direction = XMFLOAT4(0.0f, -1.0f, 0.0f, 0.0f);
	light.Ambient = XMFLOAT4(0.1f, 0.1f, 0.1f, 1.0f);
	light.Diffuse = XMFLOAT4(1.5f, 1.5f, 1.5f, 1.0f);
	SetLight(light);

	// マテリアル初期化
	MATERIAL material{};
	material.Diffuse = XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f);
	material.Ambient = XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f);
	SetMaterial(material);
	return true;
}

void Renderer::Uninit()
{
	if (s_deviceContext)
	{
		s_deviceContext->ClearState();
	}

	ParticleEmitter::ReleaseDrawResources();

	auto release = [](auto*& resource)
	{
		if (resource)
		{
			resource->Release();
			resource = nullptr;
		}
	};

	release(s_worldBuffer);
	release(s_viewBuffer);
	release(s_projectionBuffer);
	release(s_lightBuffer);
	release(s_materialBuffer);
	release(s_shadowBuffer);
	release(s_shadowVertexLayout);
	release(s_shadowVertexShader);
	release(s_samplerState);
	release(s_shadowSamplerState);
	release(s_shadowShaderResourceView);
	for (auto*& depthView : s_shadowDepthStencilViews)
	{
		release(depthView);
	}

	release(s_depthStateEnable);
	release(s_depthStateDisable);
	release(s_rasterizerStateCullBack);
	release(s_rasterizerStateCullNone);
	release(s_shadowRasterizerState);
	release(s_blendStateAdd);
	release(s_blendStateATC);
	release(s_blendState);

	s_distanceFog = {};
	s_sceneDepth = {};
	release(s_renderTargetView);
	release(s_swapChain);
	release(s_deviceContext);
	release(s_device);
}

void Renderer::Begin()
{
	// シャドウを描かないシーンへ前フレームの影を持ち越さない。
	shadowData = {};
	if (s_shadowBuffer)
	{
		s_deviceContext->UpdateSubresource(s_shadowBuffer, 0, nullptr, &shadowData, 0, 0);
	}
	float clearColor[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
	s_deviceContext->ClearRenderTargetView( s_renderTargetView, clearColor );
	if (auto* depth = s_sceneDepth.Writable())
		s_deviceContext->ClearDepthStencilView(depth, D3D11_CLEAR_DEPTH, 1.0f, 0);
}

void Renderer::End()
{
	s_swapChain->Present( 1, 0 );
}

bool Renderer::PrepareDistanceFog(FXMMATRIX view, CXMMATRIX projection, const DistanceFogSettings& settings)
{
	return s_sceneDepth.ShaderView() &&
		s_distanceFog.Prepare(s_deviceContext, view, projection, SCREEN_WIDTH, SCREEN_HEIGHT, settings);
}

void Renderer::CompositeDistanceFog()
{
	s_distanceFog.Composite(s_deviceContext, s_sceneDepth.ShaderView());
	s_distanceFog.BeginTransparency(s_deviceContext);
}

bool Renderer::BindFoggedTransparency()
{
	return s_distanceFog.BindTransparency(s_deviceContext);
}

void Renderer::EndFoggedTransparency()
{
	s_distanceFog.EndTransparency(s_deviceContext);
}

void Renderer::SetDepthEnable( bool Enable )
{
	if( Enable )
		s_deviceContext->OMSetDepthStencilState( s_depthStateEnable, 0 );
	else
		s_deviceContext->OMSetDepthStencilState( s_depthStateDisable, 0 );
}

void Renderer::SetATCEnable( bool Enable )
{
	float blendFactor[4] = { 0.0f, 0.0f, 0.0f, 0.0f };

	if (Enable)
		s_deviceContext->OMSetBlendState(s_blendStateATC, blendFactor, 0xffffffff);
	else
		s_deviceContext->OMSetBlendState(s_blendState, blendFactor, 0xffffffff);
}

void Renderer::SetBlendStateAdd()
{
	float blendFactor[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
	s_deviceContext->OMSetBlendState(s_blendStateAdd, blendFactor, 0xffffffff);
}

void Renderer::SetCullMode(D3D11_CULL_MODE CullMode)
{
	if (!s_deviceContext) return;

	if (CullMode == D3D11_CULL_BACK && s_rasterizerStateCullBack)
	{
		s_deviceContext->RSSetState(s_rasterizerStateCullBack);
	}
	else if (CullMode == D3D11_CULL_NONE && s_rasterizerStateCullNone)
	{
		s_deviceContext->RSSetState(s_rasterizerStateCullNone);
	}
}

void Renderer::SetWorldViewProjection2D()
{
	// 2Dなので単位行列（デフォルト設定）が入る
	SetWorldMatrix(XMMatrixIdentity());
	SetViewMatrix(XMMatrixIdentity());

	XMMATRIX projection;
	// 平行投影の設定（左、右、下、上、Near、Far）
	projection = XMMatrixOrthographicOffCenterLH(0.0f, SCREEN_WIDTH, SCREEN_HEIGHT, 0.0f, 0.0f, 1.0f);
	SetProjectionMatrix(projection);
}

void Renderer::SetWorldMatrix(XMMATRIX WorldMatrix)
{
	XMFLOAT4X4 worldf;
	XMStoreFloat4x4(&worldf, XMMatrixTranspose(WorldMatrix));
	s_deviceContext->UpdateSubresource(s_worldBuffer, 0, nullptr, &worldf, 0, 0);
}

void Renderer::SetViewMatrix(XMMATRIX ViewMatrix)
{
	XMFLOAT4X4 viewf;
	XMStoreFloat4x4(&viewf, XMMatrixTranspose(ViewMatrix));
	s_deviceContext->UpdateSubresource(s_viewBuffer, 0, nullptr, &viewf, 0, 0);
}

void Renderer::SetProjectionMatrix(XMMATRIX ProjectionMatrix)
{
	XMFLOAT4X4 projectionf;
	XMStoreFloat4x4(&projectionf, XMMatrixTranspose(ProjectionMatrix));
	s_deviceContext->UpdateSubresource(s_projectionBuffer, 0, nullptr, &projectionf, 0, 0);
}

void Renderer::SetMaterial( MATERIAL Material )
{
	s_deviceContext->UpdateSubresource( s_materialBuffer, 0, nullptr, &Material, 0, 0 );
}

void Renderer::SetLight( LIGHT Light )
{
	s_lightDirection = Light.Direction;
	s_deviceContext->UpdateSubresource(s_lightBuffer, 0, nullptr, &Light, 0, 0);
}

bool Renderer::BeginShadowPass(const XMFLOAT3& sceneCenter,
	FXMMATRIX cameraView, CXMMATRIX cameraProjection)
{
	// Shadow 関連リソースのどれかが生成できなかった場合は、通常描画を壊さず無効化する。
	if (s_shadowDepthStencilViews[0] == nullptr || s_shadowDepthStencilViews[1] == nullptr ||
		s_shadowShaderResourceView == nullptr ||
		s_shadowSamplerState == nullptr || s_shadowRasterizerState == nullptr ||
		s_shadowVertexShader == nullptr || s_shadowVertexLayout == nullptr ||
		s_shadowBuffer == nullptr)
	{
		return false;
	}

	// 同じ Texture を SRV と DSV に同時バインドできないため、先に SRV を外す。
	ID3D11ShaderResourceView* nullResource = nullptr;
	s_deviceContext->PSSetShaderResources(1, 1, &nullResource);

	D3D11_VIEWPORT viewport{};
	viewport.Width = static_cast<float>(SHADOW_MAP_SIZE);
	viewport.Height = static_cast<float>(SHADOW_MAP_SIZE);
	viewport.MinDepth = 0.0f;
	viewport.MaxDepth = 1.0f;
	s_deviceContext->RSSetViewports(1, &viewport);
	s_deviceContext->RSSetState(s_shadowRasterizerState);
	s_deviceContext->OMSetDepthStencilState(s_depthStateEnable, 0);

	XMVECTOR direction = XMVectorSet(s_lightDirection.x, s_lightDirection.y, s_lightDirection.z, 0.0f);
	if (XMVectorGetX(XMVector3LengthSq(direction)) < 0.0001f)
	{
		direction = XMVectorSet(0.0f, -1.0f, 0.0f, 0.0f);
	}
	direction = XMVector3Normalize(direction);
	const XMVECTOR center = XMLoadFloat3(&sceneCenter);
	const XMVECTOR eye = center - direction * SHADOW_CAMERA_DISTANCE;
	XMVECTOR up = XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);
	if (std::fabs(XMVectorGetX(XMVector3Dot(direction, up))) > 0.98f)
	{
		up = XMVectorSet(1.0f, 0.0f, 0.0f, 0.0f);
	}

	const XMMATRIX lightView = XMMatrixLookAtLH(eye, center, up);
	const XMMATRIX lightProjection = XMMatrixOrthographicLH(
		SHADOW_ORTHOGRAPHIC_SIZE, SHADOW_ORTHOGRAPHIC_SIZE,
		SHADOW_NEAR_PLANE, SHADOW_FAR_PLANE);
	const XMMATRIX lightViewProjection = XMMatrixTranspose(lightView * lightProjection);
	for (auto& matrix : shadowData.lightViewProjection_)
	{
		XMStoreFloat4x4(&matrix, lightViewProjection);
	}
	shadowData.cascadeSplitDepth_ = 0.0f;
	shadowData.cascadeBlendStart_ = 0.0f;
	FitNearShadowCascade(cameraView, cameraProjection, lightView);
	shadowData.texelSize_ = XMFLOAT2(1.0f / SHADOW_MAP_SIZE, 1.0f / SHADOW_MAP_SIZE);
	shadowData.depthBias_ = SHADOW_SHADER_DEPTH_BIAS;
	shadowData.shadowStrength_ = SHADOW_STRENGTH;
	shadowData.enabled_ = 1;

	// 深度描画はシャドウ用の行列だけを使うため、通常描画のカメラ行列は更新しない。
	s_deviceContext->IASetInputLayout(s_shadowVertexLayout);
	s_deviceContext->VSSetShader(s_shadowVertexShader, nullptr, 0);
	s_deviceContext->PSSetShader(nullptr, nullptr, 0);
	return true;
}

void Renderer::SetShadowCascade(ShadowCascade cascade)
{
	const UINT slice = static_cast<UINT>(cascade);
	auto* depthView = s_shadowDepthStencilViews[slice];
	s_deviceContext->OMSetRenderTargets(0, nullptr, depthView);
	s_deviceContext->ClearDepthStencilView(depthView, D3D11_CLEAR_DEPTH, 1.0f, 0);

	shadowData.activeCascade_ = slice;
	s_deviceContext->UpdateSubresource(s_shadowBuffer, 0, nullptr, &shadowData, 0, 0);
}

void Renderer::EndShadowPass()
{
	s_deviceContext->OMSetRenderTargets(1, &s_renderTargetView, s_sceneDepth.Writable());

	D3D11_VIEWPORT viewport{};
	viewport.Width = static_cast<float>(SCREEN_WIDTH);
	viewport.Height = static_cast<float>(SCREEN_HEIGHT);
	viewport.MinDepth = 0.0f;
	viewport.MaxDepth = 1.0f;
	s_deviceContext->RSSetViewports(1, &viewport);
	s_deviceContext->RSSetState(s_rasterizerStateCullBack);

	// Shadow Pass で触れた固定機能 state を通常3D描画の基準状態へ戻す。
	// 特に透明Effectは通常Sampler・Alpha Blend・Depth Stateを前提にしている。
	float blendFactor[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
	s_deviceContext->OMSetBlendState(s_blendState, blendFactor, 0xffffffff);
	s_deviceContext->OMSetDepthStencilState(s_depthStateEnable, 0);

	s_deviceContext->VSSetConstantBuffers(5, 1, &s_shadowBuffer);
	s_deviceContext->PSSetConstantBuffers(5, 1, &s_shadowBuffer);
	s_deviceContext->PSSetSamplers(0, 1, &s_samplerState);
	s_deviceContext->PSSetShaderResources(1, 1, &s_shadowShaderResourceView);
	s_deviceContext->PSSetSamplers(1, 1, &s_shadowSamplerState);
}

namespace
{
	std::vector<char> ReadCompiledShader(const char* fileName)
	{
		const auto path = CompiledShaderPath(fileName);
		std::ifstream file(path, std::ios::binary);
		if (!file)
		{
			OutputDebugStringW((L"Could not open CSO: " + path.wstring() + L"\n").c_str());
			return {};
		}
		return { std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>() };
	}

	void ReportShaderFailure(const char* fileName)
	{
		OutputDebugStringW((L"Could not create shader or input layout: " +
			CompiledShaderPath(fileName).wstring() + L"\n").c_str());
	}
}

void Renderer::CreateVertexShader(ID3D11VertexShader** vertexShader, ID3D11InputLayout** vertexLayout, const char* fileName)
{
	const auto bytes = ReadCompiledShader(fileName);
	Microsoft::WRL::ComPtr<ID3D11VertexShader> shader;
	Microsoft::WRL::ComPtr<ID3D11InputLayout> inputLayout;
	D3D11_INPUT_ELEMENT_DESC layout[] =
	{
		{ "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
		{ "NORMAL",   0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 4 * 3, D3D11_INPUT_PER_VERTEX_DATA, 0 },
		{ "COLOR",    0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 4 * 6, D3D11_INPUT_PER_VERTEX_DATA, 0 },
		{ "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 4 * 10, D3D11_INPUT_PER_VERTEX_DATA, 0 }
	};
	if (bytes.empty() || FAILED(s_device->CreateVertexShader(bytes.data(), bytes.size(), nullptr, shader.GetAddressOf())) ||
		FAILED(s_device->CreateInputLayout(layout, ARRAYSIZE(layout), bytes.data(), bytes.size(), inputLayout.GetAddressOf())))
	{
		ReportShaderFailure(fileName);
		return;
	}
	*vertexShader = shader.Detach();
	*vertexLayout = inputLayout.Detach();
}

void Renderer::CreatePixelShader(ID3D11PixelShader** pixelShader, const char* fileName)
{
	const auto bytes = ReadCompiledShader(fileName);
	if (bytes.empty() || FAILED(s_device->CreatePixelShader(bytes.data(), bytes.size(), nullptr, pixelShader)))
		ReportShaderFailure(fileName);
}

bool Renderer::ValidateStartupShaders(std::wstring& error)
{
	// タイトルと本編の必須シェーダーを実デバイスで生成し、黒画面のまま進行させない。
	for (const auto* path : { "Shader/unlitTextureVS.cso", "Shader/vertexLightingVS.cso"
#ifdef _WIN64
		, "Shader/sandMaterialVS.cso"
#endif
		})
	{
		Microsoft::WRL::ComPtr<ID3D11VertexShader> shader;
		Microsoft::WRL::ComPtr<ID3D11InputLayout> layout;
		CreateVertexShader(shader.GetAddressOf(), layout.GetAddressOf(), path);
		if (!shader || !layout)
		{
			error = L"頂点シェーダーを初期化できません。\n" + CompiledShaderPath(path).wstring();
			return false;
		}
	}
	for (const auto* path : { "Shader/unlitTexturePS.cso", "Shader/vertexLightingPS.cso"
#ifdef _WIN64
		, "Shader/sandMaterialPS.cso"
#endif
		})
	{
		Microsoft::WRL::ComPtr<ID3D11PixelShader> shader;
		CreatePixelShader(shader.GetAddressOf(), path);
		if (!shader)
		{
			error = L"ピクセルシェーダーを初期化できません。\n" + CompiledShaderPath(path).wstring();
			return false;
		}
	}
#ifdef _WIN64
	constexpr auto deformation = "Shader/sandDeformationCS.cso";
	const auto bytes = ReadCompiledShader(deformation);
	Microsoft::WRL::ComPtr<ID3D11ComputeShader> shader;
	if (bytes.empty() || FAILED(s_device->CreateComputeShader(bytes.data(), bytes.size(), nullptr, shader.GetAddressOf())))
	{
		error = L"足跡のコンピュートシェーダーを初期化できません。\n" + CompiledShaderPath(deformation).wstring();
		return false;
	}
#endif
	return true;
}
