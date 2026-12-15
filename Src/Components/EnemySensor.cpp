#include "EnemySensor.h"
#include "../Core/Manager.h"
#include "../Core/Scene.h"
#include "../GameObjects/Player.h"
#include "../Core/GameObject.h"

namespace
{
	// --- 定数定義 (Constants) ---
	constexpr float kEscapeStartDist = 20.0f; // 逃走開始距離
}

void EnemySensor::Init()
{
	if (auto* scene = Manager::GetScene())
	{
		player_ = scene->GetGameObject<Player>();
	}
}

bool EnemySensor::ShouldEscape()
{
#ifdef _DEBUG
	// デバッグ情報の初期化
	senseDebug_ = SenseDebug{};
#endif

	if (player_ == nullptr)
	{
		// 未取得の場合は、シーンからプレイヤーを再検索する
		if (auto* scene = Manager::GetScene())
		{
			player_ = scene->GetGameObject<Player>();
		}

		if (player_ == nullptr)
		{
#ifdef _DEBUG
			senseDebug_.shouldEscape = false;
#endif
			return false;
		}
	}

	const DirectX::XMFLOAT3 myPos = gameObject_->GetPosition();
	const DirectX::XMFLOAT3 playerPos = player_->GetPosition();

	DirectX::XMFLOAT3 toPlayer{ playerPos.x - myPos.x, 0.0f, playerPos.z - myPos.z };
	const float distSq = toPlayer.x * toPlayer.x + toPlayer.z * toPlayer.z;
#ifdef _DEBUG
	senseDebug_.distSq = distSq;
#endif

	// 距離による判定のみ（現時点では視野角や向きに関係なく一律で逃げる）
	if (distSq < kEscapeStartDist * kEscapeStartDist)
	{
#ifdef _DEBUG
		senseDebug_.withinEscapeDist = true;
		senseDebug_.shouldEscape = true;
#endif
		return true;
	}

#ifdef _DEBUG
	senseDebug_.withinEscapeDist = false;
	senseDebug_.shouldEscape = false;
#endif
	return false;
}
