#pragma once
#include "../Core/Component.h"
#include "Ray.h"
#include <array>
#include <cstddef>

/// <summary>
/// コライダがゲーム内で何を表すか。
/// </summary>
enum class CollisionType : std::size_t
{
	WorldStatic, // 動かないステージ障害物
	PlayerBody,  // プレイヤー本体
	EnemyBody,   // 敵本体
	Bomb,        // 投げられた爆弾
	Item,        // 拾得アイテム
	Count
};

/// <summary>
/// 相手の種類に対して行う処理。
/// </summary>
enum class CollisionResponse
{
	Ignore,  // 詳細判定も通知も行わない
	Overlap, // 重なりを通知するが押し出さない
	Block    // 重なりを通知し、物理的な衝突として扱う
};

/// <summary>
/// よく使うCollisionTypeとResponse一式のプリセット。
/// </summary>
enum class CollisionProfile
{
	WorldStatic,
	Player,
	Enemy,
	Bomb,
	Item
};

class ColliderBase :  public Component
{
protected:
	bool isChecked_ = false;
	bool isTrigger_ = false;
	CollisionType collisionType_ = CollisionType::WorldStatic;
	std::array<CollisionResponse, static_cast<std::size_t>(CollisionType::Count)> responses_{};
	
public:
	GameObject* GetGameObject() { return gameObject_; }
	bool IsChecked() { return isChecked_; }
	explicit ColliderBase(GameObject* gameObject);
	
	void SetTrigger(bool trigger) { isTrigger_ = trigger; }
	bool IsTrigger() const { return isTrigger_; }

	void SetCollisionProfile(CollisionProfile profile);
	CollisionType GetCollisionType() const { return collisionType_; }
	CollisionResponse GetResponseTo(CollisionType other) const
	{
		return responses_[static_cast<std::size_t>(other)];
	}
	
	virtual bool CheckHit(ColliderBase* other) { return false; }
	virtual bool Raycast(const Ray& ray, float maxDist, RaycastHit& outHit) = 0;
	void Update() override;
};

