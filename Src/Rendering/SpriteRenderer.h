#pragma once
#include "../Core/Component.h"
#include "Renderer.h"

// 2D画像描画用コンポーネント
class SpriteRenderer : public Component
{
private:
	ID3D11Buffer*			  vertexBuffer_{};
	ID3D11ShaderResourceView* texture_{};

	MATERIAL material_{};

	// 互換性維持のため固定座標とサイズを保持
	float fixedX_ = 0.0f;
	float fixedY_ = 0.0f;
	float fixedWidth_ = 0.0f;
	float fixedHeight_ = 0.0f;

	// 画像の実際のサイズ（ピクセル）
	float texWidth_ = 0.0f;
	float texHeight_ = 0.0f;

	// 今回の描画に使う頂点を更新する。資源や Map の失敗時は呼び出し側で描画を見送る。
	bool UpdateVertexBuffer(float x, float y, float width, float height,
	                        float u0 = 0.0f, float v0 = 0.0f, 
	                        float u1 = 1.0f, float v1 = 1.0f,
	                        XMFLOAT4 color = XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f));

public:
	float GetWidth() const { return texWidth_; }
	float GetHeight() const { return texHeight_; }

	using Component::Component;

	// 既存UIがDraw()を使えるよう、固定座標とサイズも保持する。
	void Init(int x, int y, int width, int height, const char* textureName);

	// テクスチャのみ読み込み、動的描画専用
	void InitTexture(const char* textureName);

	// テクスチャを使わない矩形描画用に初期化
	void InitSolidColor();

	void Uninit() override;
	void Draw() override;

	// 動的描画：位置とサイズを指定
	void DrawEx(float x, float y, float width, float height);

	// 動的描画：位置・サイズ・色を指定
	void DrawEx(float x, float y, float width, float height, XMFLOAT4 color);

	// 動的描画：位置・サイズ・UV座標を指定、テクスチャアトラス対応
	void DrawEx(float x, float y, float width, float height, 
	            float u0, float v0, float u1, float v1);

	void SetMaterial(MATERIAL material) { material_ = material; }
};

