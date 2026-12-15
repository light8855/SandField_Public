#pragma once
#include "../Core/Component.h"
#include "Renderer.h"
#include <string>

/// <summary>
/// 同梱のTrueTypeフォントでUTF-8文字列を2D描画する。
/// </summary>
/// <remarks>
/// 文字列・文字サイズ・フォントの変更後、計測または描画時にテクスチャを再生成する。
/// </remarks>
class TextRenderer : public Component
{
private:
	struct FontData;
	FontData* fontData_ = nullptr;
	ID3D11Buffer* vertexBuffer_ = nullptr;
	ID3D11ShaderResourceView* texture_ = nullptr;
	MATERIAL material_{};

	std::string text_;
	float fontSize_ = 30.0f;
	DirectX::XMFLOAT4 color_ = { 1.0f, 1.0f, 1.0f, 1.0f };
	float renderedWidth_ = 0.0f;
	float renderedHeight_ = 0.0f;
	bool textureDirty_ = true;

	bool RebuildTexture();
	void UpdateVertexBuffer(float x, float y);

public:
	using Component::Component;

	/// <summary>
	/// 描画に使うフォントをファイルから読み込む。
	/// </summary>
	/// <remarks>
	/// Renderer初期化後、文字の計測・描画前に呼ぶ。読み込み開始時に旧フォントを破棄し、失敗しても復元しない。
	/// </remarks>
	/// <param name="fontPath">nullptrではないフォントファイルのパス。</param>
	/// <returns>フォントと必要な頂点バッファを準備できればtrue。ファイル・フォント・バッファ作成のエラーはfalse。</returns>
	bool LoadFont(const char* fontPath);
	void SetText(const std::string& text);
	void SetFontSize(float fontSize);
	void SetColor(const DirectX::XMFLOAT4& color) { color_ = color; }

	float GetTextWidth();
	float GetTextHeight();
	bool IsFontLoaded() const { return fontData_ != nullptr; }

	void DrawAt(float x, float y);
	void Uninit() override;
};
