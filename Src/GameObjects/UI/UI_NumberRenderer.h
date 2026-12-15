#pragma once
#include "../../Core/GameObject.h"
#include <d3d11.h>
#include <DirectXMath.h>
#include <string>

using namespace DirectX;

class UI_NumberRenderer : public GameObject
{
public:
	void Init()override;
	void Uninit()override;
	void Draw()override;

	// 初期設定（使用するテクスチャパスと、画像の横・縦の分割数）
	void Setup(const std::string& texturePath, int texDivX = 13, int texDivY = 1);

	// 毎フレームの描画に必要な情報をセットする
	void SetValue(int value) { currentValue_ = value; }
	void SetPosition(float x, float y) { posX_ = x; posY_ = y; }
	void SetFormat(int digitCount, bool isTimeFormat) 
	{ 
		digitCount_ = digitCount; 
		isTimeFormat_ = isTimeFormat; 
	}
	void SetScale(float width, float height, float digitGap, float minSecGap)
	{
		digitWidth_ = width;
		digitHeight_ = height;
		digitGap_ = digitGap;
		minSecGap_ = minSecGap;
	}

private:
	int currentValue_ = 0;
	float posX_ = 0.0f;
	float posY_ = 0.0f;
	
	int digitCount_ = 3;       // 何桁表示するか
	bool isTimeFormat_ = false; // trueなら「MM SS」のように隙間を開ける

	// テクスチャ分割情報
	int texDivX_ = 13;
	int texDivY_ = 1;

	// サイズと間隔の設定
	float digitWidth_ = 40.0f;
	float digitHeight_ = 40.0f;
	float digitGap_ = 42.0f;
	float minSecGap_ = 25.0f; // 分と秒の間に開ける余白

	ID3D11Buffer* vertexBuffer_ = nullptr;
	ID3D11ShaderResourceView* texture_ = nullptr;

	void DrawDigit(int number, float x, float y);
};
