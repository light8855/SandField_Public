#include "EnemyManager.h"
#include "Enemy.h"
#include "../Core/Scene.h"
#include <DirectXMath.h>
#include <vector>
#include "../Core/Manager.h"

namespace
{
	// 敵の初期配置データ
	const XMFLOAT3 INITIAL_ENEMY_POSITIONS[] = {
		{   8.0f,   0.0f, -21.0f },
		{  10.0f,   0.0f,  21.0f },
		{ -15.0f,   0.0f,  21.0f },
		{ -10.0f,   0.0f,  16.0f },
		{ -20.0f,   0.0f,   1.0f },
		{  20.0f,   0.0f,   1.0f },
		{   0.0f,   0.0f,  21.0f },
		{   0.0f,   0.0f, -21.0f },
		{   0.0f,   0.0f,  20.0f }
	};
}

void EnemyManager::Init()
{
	// 登録された初期位置すべてに敵を生成する
	int index = 0;
	for (const auto& pos : INITIAL_ENEMY_POSITIONS)
	{
		const std::string id = "Enemy_" + std::to_string(++index);
		Manager::GetScene()->AddGameObject<Enemy>(eLayer::ENEMY, id, pos);
	}
}

int EnemyManager::GetInitialEnemyCount() const
{
	// 配列の要素数を返す
	return static_cast<int>(std::size(INITIAL_ENEMY_POSITIONS));
}
