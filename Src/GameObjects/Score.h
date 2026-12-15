#pragma once


#include "../Core/GameObject.h"

/// <summary>
/// 残存エネミー数を保持・表示し、0以下になったときのクリア遷移を管理する。
/// </summary>
/// <remarks>
/// 初期配置数を加算し、EnemyのDestroy予約の確定時に減算する。
/// </remarks>
class Score : public GameObject
{

private:
	ID3D11Buffer*				vertexBuffer_{};
	ID3D11ShaderResourceView*	texture_{};

	int count_ = 0;
	bool clear_ = false;

public:
	void Init();
	void Update();
	void Uninit();
	void Draw();
	void AddCount(int Count);
};