#pragma once
#include "../Core/GameObject.h"

/// <summary>
/// ステージ開始時のエネミー生成を管理する
/// </summary>
class EnemyManager : public GameObject
{
public:
	void Init() override;
	
	int GetInitialEnemyCount() const;
};
