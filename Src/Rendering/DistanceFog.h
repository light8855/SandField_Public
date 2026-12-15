#pragma once

#include "../main.h"
#include <wrl/client.h>

inline constexpr float DistanceFogSkyDistance = 85.f;

struct DistanceFogSettings
{
	bool enabled = false;
	XMFLOAT3 color{ .73f, .65f, .52f };
	float density = .021f;
	float start = 10.f;
};

// ライト用シャドウマップとは別に、カメラの深度を一つのテクスチャで共有する。
class SceneDepth
{
public:
	bool Initialize(ID3D11Device* device, UINT width, UINT height);
	ID3D11DepthStencilView* Writable() const { return writable_.Get(); }
	ID3D11DepthStencilView* ReadOnly() const { return readOnly_.Get(); }
	ID3D11ShaderResourceView* ShaderView() const { return shaderView_.Get(); }

private:
	Microsoft::WRL::ComPtr<ID3D11DepthStencilView> writable_;
	Microsoft::WRL::ComPtr<ID3D11DepthStencilView> readOnly_;
	Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> shaderView_;
};

class DistanceFogPass
{
public:
	bool Prepare(ID3D11DeviceContext* context, FXMMATRIX view, CXMMATRIX projection,
		UINT width, UINT height, const DistanceFogSettings& settings);
	void Composite(ID3D11DeviceContext* context, ID3D11ShaderResourceView* depth) const;
	void BeginTransparency(ID3D11DeviceContext* context);
	bool BindTransparency(ID3D11DeviceContext* context) const;
	void EndTransparency(ID3D11DeviceContext* context);

private:
	bool Initialize(ID3D11Device* device);
	Microsoft::WRL::ComPtr<ID3D11VertexShader> fullScreen_;
	Microsoft::WRL::ComPtr<ID3D11PixelShader> opaque_;
	Microsoft::WRL::ComPtr<ID3D11PixelShader> transparent_;
	Microsoft::WRL::ComPtr<ID3D11BlendState> blend_;
	Microsoft::WRL::ComPtr<ID3D11RasterizerState> rasterizer_;
	Microsoft::WRL::ComPtr<ID3D11Buffer> constants_;
	Microsoft::WRL::ComPtr<ID3D11Buffer> previousTransparentConstants_;
	Microsoft::WRL::ComPtr<ID3D11PixelShader> previousTransparentShader_;
	bool attempted_ = false;
	bool transparencyActive_ = false;
};
