#include "UI_NumberRenderer.h"
#include "../../Rendering/Shader.h"
#include "../../Rendering/Renderer.h"
#include <algorithm>
#include "../../main.h"

namespace
{
	constexpr float VERTEX_Z = 0.0f;
	constexpr float UV_OFFSET = 0.003f;
}

void UI_NumberRenderer::Init()
{
	D3D11_BUFFER_DESC bd{};
	bd.Usage = D3D11_USAGE_DYNAMIC;
	bd.ByteWidth = sizeof(VERTEX_3D) * 4;
	bd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
	bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;

	VERTEX_3D vertex[4] = {};
	D3D11_SUBRESOURCE_DATA sd{};
	sd.pSysMem = vertex;
	Renderer::GetDevice()->CreateBuffer(&bd, &sd, &vertexBuffer_);
}

void UI_NumberRenderer::Setup(const std::string& texturePath, int texDivX, int texDivY)
{
	if (texture_) { texture_->Release(); texture_ = nullptr; }

	texDivX_ = texDivX;
	texDivY_ = texDivY;

	// テクスチャ読み込み
	std::wstring wPath(texturePath.begin(), texturePath.end());
	TexMetadata metadata;
	ScratchImage image;
	LoadFromWICFile(wPath.c_str(), WIC_FLAGS_NONE, &metadata, image);
	CreateShaderResourceView(Renderer::GetDevice(), image.GetImages(), image.GetImageCount(), metadata, &texture_);
}

void UI_NumberRenderer::Uninit()
{
	if (vertexBuffer_) { vertexBuffer_->Release(); vertexBuffer_ = nullptr; }
	if (texture_) { texture_->Release(); texture_ = nullptr; }
	GameObject::Uninit();
}

void UI_NumberRenderer::Draw()
{
	if (!texture_ || !vertexBuffer_) return;

	Shader* shader = GetComponent<Shader>();
	if (shader) shader->Draw();

	Renderer::SetWorldViewProjection2D();
	Renderer::GetDeviceContext()->PSSetShaderResources(0, 1, &texture_);

	MATERIAL material{};
	material.Diffuse = XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f);
	material.Ambient = XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f);
	material.TextureEnable = true;
	Renderer::SetMaterial(material);

	int val = std::max(0, currentValue_);
	float x = posX_;

	if (isTimeFormat_)
	{
		// 「MM:SS」形式の描画
		int minutes = val / 60;
		int seconds = val % 60;
		
		if (minutes >= 10) { DrawDigit(minutes / 10, x, posY_); x += digitGap_; }
		else { x += digitGap_ / 2.0f; }
		
		DrawDigit(minutes % 10, x, posY_); x += minSecGap_; // コロン用の隙間だけ開ける
		DrawDigit(seconds / 10, x, posY_); x += digitGap_;
		DrawDigit(seconds % 10, x, posY_);
	}
	else
	{
		// 通常の数字描画 (指定桁数)
		int tempVal = val;
		for (int i = 0; i < digitCount_; i++)
		{
			int number = tempVal % 10;
			tempVal /= 10;
			float drawX = posX_ - i * digitGap_;
			DrawDigit(number, drawX, posY_);
		}
	}
}

void UI_NumberRenderer::DrawDigit(int number, float x, float y)
{
	float uStep = 1.0f / texDivX_;
	float vStep = 1.0f / texDivY_;

	float tx = (number % texDivX_) * uStep;
	float ty = 0.0f;

	float u0 = tx + UV_OFFSET;
	float u1 = tx + uStep - UV_OFFSET;
	float v0 = ty + UV_OFFSET;
	float v1 = ty + vStep - UV_OFFSET;

	D3D11_MAPPED_SUBRESOURCE msr;
	Renderer::GetDeviceContext()->Map(vertexBuffer_, 0, D3D11_MAP_WRITE_DISCARD, 0, &msr);
	VERTEX_3D* vertex = reinterpret_cast<VERTEX_3D*>(msr.pData);

	vertex[0] = { XMFLOAT3(x, y, VERTEX_Z), XMFLOAT3(0,1,0), XMFLOAT4(1,1,1,1), XMFLOAT2(u0, v0) };
	vertex[1] = { XMFLOAT3(x + digitWidth_, y, VERTEX_Z), XMFLOAT3(0,1,0), XMFLOAT4(1,1,1,1), XMFLOAT2(u1, v0) };
	vertex[2] = { XMFLOAT3(x, y + digitHeight_, VERTEX_Z), XMFLOAT3(0,1,0), XMFLOAT4(1,1,1,1), XMFLOAT2(u0, v1) };
	vertex[3] = { XMFLOAT3(x + digitWidth_, y + digitHeight_, VERTEX_Z), XMFLOAT3(0,1,0), XMFLOAT4(1,1,1,1), XMFLOAT2(u1, v1) };

	Renderer::GetDeviceContext()->Unmap(vertexBuffer_, 0);

	UINT stride = sizeof(VERTEX_3D);
	UINT offset = 0;
	Renderer::GetDeviceContext()->IASetVertexBuffers(0, 1, &vertexBuffer_, &stride, &offset);
	Renderer::GetDeviceContext()->Draw(4, 0);
}
