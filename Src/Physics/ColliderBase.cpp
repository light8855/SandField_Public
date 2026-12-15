#include "ColliderBase.h"

ColliderBase::ColliderBase(GameObject* gameObject)
	: Component(gameObject)
{
	// 未設定のコライダは従来のステージ障害物として扱う。
	SetCollisionProfile(CollisionProfile::WorldStatic);
}

void ColliderBase::SetCollisionProfile(CollisionProfile profile)
{
	responses_.fill(CollisionResponse::Ignore);

	auto set = [this](CollisionType type, CollisionResponse response)
	{
		responses_[static_cast<std::size_t>(type)] = response;
	};

	switch (profile)
	{
	case CollisionProfile::WorldStatic:
		collisionType_ = CollisionType::WorldStatic;
		set(CollisionType::PlayerBody, CollisionResponse::Block);
		set(CollisionType::EnemyBody, CollisionResponse::Block);
		set(CollisionType::Bomb, CollisionResponse::Block);
		break;

	case CollisionProfile::Player:
		collisionType_ = CollisionType::PlayerBody;
		set(CollisionType::WorldStatic, CollisionResponse::Block);
		set(CollisionType::EnemyBody, CollisionResponse::Block);
		set(CollisionType::Bomb, CollisionResponse::Block);
		set(CollisionType::Item, CollisionResponse::Overlap);
		break;

	case CollisionProfile::Enemy:
		collisionType_ = CollisionType::EnemyBody;
		set(CollisionType::WorldStatic, CollisionResponse::Block);
		set(CollisionType::PlayerBody, CollisionResponse::Block);
		set(CollisionType::Bomb, CollisionResponse::Block);
		set(CollisionType::Item, CollisionResponse::Overlap);
		break;

	case CollisionProfile::Bomb:
		collisionType_ = CollisionType::Bomb;
		set(CollisionType::WorldStatic, CollisionResponse::Block);
		set(CollisionType::PlayerBody, CollisionResponse::Block);
		set(CollisionType::EnemyBody, CollisionResponse::Block);
		break;

	case CollisionProfile::Item:
		collisionType_ = CollisionType::Item;
		set(CollisionType::PlayerBody, CollisionResponse::Overlap);
		set(CollisionType::EnemyBody, CollisionResponse::Overlap);
		break;
	}
}

void ColliderBase::Update()
{
	isChecked_ = false;
}
