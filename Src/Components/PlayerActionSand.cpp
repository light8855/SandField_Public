#include "PlayerActionSand.h"
#include "PlayerInput.h"
#include "../Core/Manager.h"
#include "../Core/Scene.h"
#include "../Rendering/SandField.h"
#include "../Rendering/ParticleEmitter.h"
#include "../Core/GameObject.h"

namespace
{
	// --- 定数定義 (Constants) ---
	// 砂操作・エフェクト
	constexpr float kSAND_HEIGHT_SPEED = 0.1f;       // 1フレームあたりの砂の高さ変化量
	constexpr float kSAND_EMIT_ACTIVE = 50.0f;       // 砂操作中のパーティクル発生レート（個/秒）
	constexpr float kSAND_EMIT_INACTIVE = 0.0f;      // 砂操作停止中のパーティクル発生レート

	// エフェクト見た目パラメータ
	constexpr float kEFFECT_LIFETIME = 3.0f;
	constexpr float kEFFECT_SPEED = 10.0f;
	constexpr float kEFFECT_SIZE = 2.0f;
}

void PlayerActionSand::Init()
{
	inputComponent_ = gameObject_->GetComponent<PlayerInput>();
	if (auto* scene = Manager::GetScene())
	{
		sandField_ = scene->GetGameObject<SandField>();
	}

	// 砂操作時の土埃エフェクト（パーティクルエミッタ）の初期化
	// GameObjectが所有するコンポーネントを追加し、操作用の参照を保持する
	sandEffect_ = gameObject_->AddComponent<ParticleEmitter>();
	if (sandEffect_)
	{
		sandEffect_->LoadTexture(L"Asset\\Texture\\Mask.png");         // エフェクト用のテクスチャを指定
		sandEffect_->SetEmitRate(kSAND_EMIT_INACTIVE);                 // 初期状態は非アクティブ（パーティクル放出停止）
		sandEffect_->SetLifetime(kEFFECT_LIFETIME);                    // パーティクルの生存時間
		sandEffect_->SetInitialSpeed(kEFFECT_SPEED);                   // パーティクル発生時の初速
		sandEffect_->SetSize(kEFFECT_SIZE);                            // パーティクルの描画サイズ
		
		// 砂ぼこりを模した土色の設定
		sandEffect_->SetStartColor(DirectX::XMFLOAT4(0.6f, 0.4f, 0.2f, 1.0f));
		// 落下挙動に使う重力を設定
		sandEffect_->SetGravity(DirectX::XMFLOAT3(0.0f, -3.0f, 0.0f));
	}
}

void PlayerActionSand::Update()
{
	isUsingSand_ = false;

	if (inputComponent_ == nullptr || sandField_ == nullptr) return;

	const InputState& inputState = inputComponent_->GetState();
	const DirectX::XMFLOAT3 pos = gameObject_->GetPosition();
	bool isSandOperation = false;
	
	// Q/Eキーで砂操作（地形の隆起・陥没）
	if (inputState.sandUpTrigger)
	{
		sandField_->SetHeight(pos, kSAND_HEIGHT_SPEED);
		++operationCount_;
		isUsingSand_ = true;
		isSandOperation = true;
	}
	else if (inputState.sandDownTrigger)
	{
		sandField_->SetHeight(pos, -kSAND_HEIGHT_SPEED);
		++operationCount_;
		isUsingSand_ = true;
		isSandOperation = true;
	}
	
	// 砂操作と連動した砂埃パーティクルの放出量制御
	if (sandEffect_)
	{
		if (isSandOperation)
		{
			sandEffect_->SetEmitRate(kSAND_EMIT_ACTIVE);  // 操作中は放出レートを上げる
		}
		else
		{
			sandEffect_->SetEmitRate(kSAND_EMIT_INACTIVE);  // 停止中は放出しない
		}
	}
}
