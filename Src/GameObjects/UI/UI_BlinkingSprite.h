#pragma once
#include "../../Core/GameObject.h"
#include <string>

class UI_BlinkingSprite : public GameObject
{
public:
	void Init()override;
	void Update()override;
	void Uninit()override;
	void Draw()override;

	/// <summary>
	/// スプライト画像として読み込むテクスチャと、画面上での描画設定を初期化します。
	/// </summary>
	/// <param name="texturePath">読み込む画像のパス（例："Asset\\Texture\\GameClear.png"）</param>
	/// <param name="posY">画像のY座標（画面上部からの位置）</param>
	/// <param name="scale">画像の描画スケール（1.0fで等倍）</param>
	/// <param name="blinkSpeed">点滅に使うサイン波の角速度（ラジアン毎秒）。正の場合のみ点滅し、0以下では常時表示されます。</param>
	/// <param name="offsetX">X座標の微調整用オフセット（デフォルトは0.0fで中央）</param>
	void Setup(const std::string& texturePath, float posY, float scale, float blinkSpeed, float offsetX = 0.0f);

private:
	class SpriteRenderer* sprite_ = nullptr;
	float posY_ = 0.0f;
	float offsetX_ = 0.0f;
	float scale_ = 1.0f;
	float blinkSpeed_ = 3.0f;
	float timeCount_ = 0.0f;
};
