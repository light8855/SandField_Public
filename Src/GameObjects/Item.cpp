// BOM: UTF-8
#include "Item.h"
#include "../Rendering/ModelRender.h"
#include "../Rendering/SkinmeshModel.h"
#include "../Rendering/Shader.h"
#include "../Rendering/Renderer.h"
#include "../Physics/CircleCollider.h"
#include "../Core/Manager.h"
#include "../Audio/SoundManager.h"
#include "../Rendering/ParticleEmitter.h"
#include "../Core/Scene.h"
#include "../Core/Scene.h"
#include "../GameObjects/Player.h"
#include "../GameObjects/Enemy.h"
#include <cmath>

namespace
{
	// --- 定数定義 ---
	// 見た目・当たり判定
	const XMFLOAT3 ITEM_MODEL_SCALE = XMFLOAT3(0.5f, 0.5f, 0.5f);
	constexpr float ITEM_COLLIDER_RADIUS = 1.0f;

	// 取得エフェクト（パーティクル）
	constexpr float EFFECT_LIFETIME = 0.8f;
	constexpr float EFFECT_INITIAL_SPEED = 5.0f;
	constexpr float EFFECT_SIZE = 0.6f;
	const XMFLOAT4 EFFECT_COLOR = XMFLOAT4(1.0f, 1.0f, 0.2f, 1.0f); // 黄色
	constexpr int EFFECT_EMIT_COUNT = 20;

	// パラメータ
	constexpr int BOMB_ADD_AMOUNT = 1;
}

void Item::Init()
{
	AddComponent<Shader>()->Load("Shader\\vertexLightingVS.cso", "Shader\\vertexLightingPS.cso");

	// アイテムモデルに差し替え
	AddComponent<SkinmeshModel>()->Load("Asset\\Model\\battery1.obj");
	scale_ = ITEM_MODEL_SCALE; // 少し大きめに

	auto* col = AddComponent<CircleCollider>();
	col->SetCollisionProfile(CollisionProfile::Item);
	col->SetLength(ITEM_COLLIDER_RADIUS);
}

void Item::Update()
{
	const float dt = Manager::GetDeltaTime();

	// 上下の揺れ
	bobTimer_ += dt * bobSpeed_;
	position_.y = baseY_ + std::sinf(bobTimer_) * bobHeight_;

	// Y回転
	rotation_.y += rotateSpeed_ * dt;
}

void Item::Draw()
{
	if (isDestroy_) { return; }

	XMMATRIX world, scale, rot, trans;
	scale = XMMatrixScaling(scale_.x, scale_.y, scale_.z);
	rot = XMMatrixRotationRollPitchYaw(rotation_.x, rotation_.y, rotation_.z);
	trans = XMMatrixTranslation(position_.x, position_.y, position_.z);
	world = scale * rot * trans;
	Renderer::SetWorldMatrix(world);

	for (auto comp : components_)
	{
		comp->Draw();
	}
}

void Item::Collect(GameObject* collector)
{
	// 取得エフェクト
	Scene* scene = Manager::GetScene();
	if (scene)
	{
		GameObject* effectObj = scene->AddGameObject<>();
		effectObj->SetPosition(position_);

		ParticleEmitter* emitter = effectObj->AddComponent<ParticleEmitter>();
		emitter->SetEmitRate(0.0f);
		emitter->SetLifetime(EFFECT_LIFETIME);
		emitter->SetInitialSpeed(EFFECT_INITIAL_SPEED);
		emitter->SetSize(EFFECT_SIZE);
		emitter->SetStartColor(EFFECT_COLOR);
		emitter->Emit(EFFECT_EMIT_COUNT);
	}

	Destroy();
}
