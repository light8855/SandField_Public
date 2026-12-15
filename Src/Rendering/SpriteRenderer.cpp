#include "../main.h"
#include "../Core/Manager.h"
#include "Renderer.h"
#include "SpriteRenderer.h"

void SpriteRenderer::Init(int x, int y, int width, int height, const char* textureName)
{
	// 固定座標を保存
	fixedX_ = (float)x;
	fixedY_ = (float)y;
	fixedWidth_ = (float)width;
	fixedHeight_ = (float)height;

	InitTexture(textureName);
}

// テクスチャのみ読み込み、動的描画専用
void SpriteRenderer::InitTexture(const char* textureName)
{
	// DYNAMICバッファを作成
	D3D11_BUFFER_DESC bd{};
	bd.Usage = D3D11_USAGE_DYNAMIC;
	bd.ByteWidth = sizeof(VERTEX_3D) * 4;
	bd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
	bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;

	Renderer::GetDevice()->CreateBuffer(&bd, nullptr, &vertexBuffer_);

	material_.Diffuse = XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f);
	material_.TextureEnable = true;

	TexMetadata metadata{};
	ScratchImage image;
	wchar_t wc[256]{};
	mbstowcs(wc, textureName, _countof(wc) - 1);
	if (FAILED(LoadFromWICFile(wc, WIC_FLAGS_NONE, &metadata, image)) ||
		FAILED(CreateShaderResourceView(Renderer::GetDevice(), image.GetImages(),
			image.GetImageCount(), metadata, &texture_)))
	{
		OutputDebugStringA("Sprite texture unavailable: ");
		OutputDebugStringA(textureName);
		OutputDebugStringA("\n");
		return;
	}
	texWidth_ = static_cast<float>(metadata.width);
	texHeight_ = static_cast<float>(metadata.height);
}

void SpriteRenderer::InitSolidColor()
{
	D3D11_BUFFER_DESC bd{};
	bd.Usage = D3D11_USAGE_DYNAMIC;
	bd.ByteWidth = sizeof(VERTEX_3D) * 4;
	bd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
	bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
	Renderer::GetDevice()->CreateBuffer(&bd, nullptr, &vertexBuffer_);

	material_.Diffuse = XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f);
	material_.TextureEnable = false;
}

void SpriteRenderer::Uninit()
{
	if (vertexBuffer_ != nullptr)
	{
		vertexBuffer_->Release();
		vertexBuffer_ = nullptr;
	}
	if (texture_ != nullptr)
	{
		texture_->Release();
		texture_ = nullptr;
	}
}

void SpriteRenderer::Draw()
{
	// 固定座標で描画、互換性維持
	if (!UpdateVertexBuffer(fixedX_, fixedY_, fixedWidth_, fixedHeight_)) return;

	// マトリクス設定
	Renderer::SetWorldViewProjection2D();

	// 頂点バッファ設定
	UINT stride = sizeof(VERTEX_3D);
	UINT offset = 0;
	Renderer::GetDeviceContext()->IASetVertexBuffers(0, 1, &vertexBuffer_, &stride, &offset);

	// テクスチャ設定
	Renderer::GetDeviceContext()->PSSetShaderResources(0, 1, &texture_);

	// プリミティブトポロジ設定
	Renderer::GetDeviceContext()->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);

	// マテリアル設定
	Renderer::SetMaterial(material_);

	// ポリゴン描画
	Renderer::GetDeviceContext()->Draw(4, 0);
}

void SpriteRenderer::DrawEx(float x, float y, float width, float height)
{
	if (!UpdateVertexBuffer(x, y, width, height)) return;

	// マトリクス設定
	Renderer::SetWorldViewProjection2D();

	// 頂点バッファ設定
	UINT stride = sizeof(VERTEX_3D);
	UINT offset = 0;
	Renderer::GetDeviceContext()->IASetVertexBuffers(0, 1, &vertexBuffer_, &stride, &offset);

	// テクスチャ設定
	Renderer::GetDeviceContext()->PSSetShaderResources(0, 1, &texture_);

	// プリミティブトポロジ設定
	Renderer::GetDeviceContext()->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);

	// マテリアル設定
	Renderer::SetMaterial(material_);

	// ポリゴン描画
	Renderer::GetDeviceContext()->Draw(4, 0);
}

void SpriteRenderer::DrawEx(float x, float y, float width, float height, XMFLOAT4 color)
{
	if (!UpdateVertexBuffer(x, y, width, height, 0.0f, 0.0f, 1.0f, 1.0f, color)) return;

	// マトリクス設定
	Renderer::SetWorldViewProjection2D();

	// 頂点バッファ設定
	UINT stride = sizeof(VERTEX_3D);
	UINT offset = 0;
	Renderer::GetDeviceContext()->IASetVertexBuffers(0, 1, &vertexBuffer_, &stride, &offset);

	// テクスチャ設定
	Renderer::GetDeviceContext()->PSSetShaderResources(0, 1, &texture_);

	// プリミティブトポロジ設定
	Renderer::GetDeviceContext()->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);

	// マテリアル設定
	Renderer::SetMaterial(material_);

	// ポリゴン描画
	Renderer::GetDeviceContext()->Draw(4, 0);
}

void SpriteRenderer::DrawEx(float x, float y, float width, float height, 
							 float u0, float v0, float u1, float v1)
{
	if (!UpdateVertexBuffer(x, y, width, height, u0, v0, u1, v1)) return;

	// マトリクス設定
	Renderer::SetWorldViewProjection2D();

	// 頂点バッファ設定
	UINT stride = sizeof(VERTEX_3D);
	UINT offset = 0;
	Renderer::GetDeviceContext()->IASetVertexBuffers(0, 1, &vertexBuffer_, &stride, &offset);

	// テクスチャ設定
	Renderer::GetDeviceContext()->PSSetShaderResources(0, 1, &texture_);

	// プリミティブトポロジ設定
	Renderer::GetDeviceContext()->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);

	// マテリアル設定
	Renderer::SetMaterial(material_);

	// ポリゴン描画
	Renderer::GetDeviceContext()->Draw(4, 0);
}

bool SpriteRenderer::UpdateVertexBuffer(float x, float y, float width, float height,
										 float u0, float v0, float u1, float v1,
										 XMFLOAT4 color)
{
	// DYNAMICバッファをMapして書き込み
	if (!vertexBuffer_ || (material_.TextureEnable && !texture_)) return false;
	auto* context = Renderer::GetDeviceContext();
	D3D11_MAPPED_SUBRESOURCE msr{};
	if (!context || FAILED(context->Map(vertexBuffer_, 0, D3D11_MAP_WRITE_DISCARD, 0, &msr)))
		return false;

	VERTEX_3D* vertex = static_cast<VERTEX_3D*>(msr.pData);

	// 左上
	vertex[0].Position = XMFLOAT3(x, y, 0.0f);
	vertex[0].Normal = XMFLOAT3(0.0f, 0.0f, 0.0f);
	vertex[0].Diffuse = color;
	vertex[0].TexCoord = XMFLOAT2(u0, v0);

	// 右上
	vertex[1].Position = XMFLOAT3(x + width, y, 0.0f);
	vertex[1].Normal = XMFLOAT3(0.0f, 0.0f, 0.0f);
	vertex[1].Diffuse = color;
	vertex[1].TexCoord = XMFLOAT2(u1, v0);

	// 左下
	vertex[2].Position = XMFLOAT3(x, y + height, 0.0f);
	vertex[2].Normal = XMFLOAT3(0.0f, 0.0f, 0.0f);
	vertex[2].Diffuse = color;
	vertex[2].TexCoord = XMFLOAT2(u0, v1);

	// 右下
	vertex[3].Position = XMFLOAT3(x + width, y + height, 0.0f);
	vertex[3].Normal = XMFLOAT3(0.0f, 0.0f, 0.0f);
	vertex[3].Diffuse = color;
	vertex[3].TexCoord = XMFLOAT2(u1, v1);

	context->Unmap(vertexBuffer_, 0);
	return true;
}
