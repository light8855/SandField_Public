#include "Enemy.h"
#include "../Utils/json.hpp"
#include <fstream>
#include <iomanip>
#include "Item.h"
#include "../Rendering/SkinmeshModel.h"
#include "../Rendering/Shader.h"
#include "../Rendering/Renderer.h"
#include "../Physics/BoxCollider.h"
#include "../Core/Manager.h"
#include "../Core/Scene.h"
#include "Score.h"
#include "../Audio/SoundManager.h"
#include "Player.h"
#include "Bomb.h"
#include "../Physics/Physics.h"
#include "../Rendering/SandField.h"
#include "../Utils/SandScenePresets.h"
#ifdef _DEBUG
#include "../Utils/FootprintRecording.h"
#endif
#include "../Physics/RigidBody.h"
#include "../Rendering/ParticleEmitter.h"
#include "../Components/EnemyNavigator.h"
#include <cstdlib>
#include <ctime>
#include <cmath>
#include <algorithm>

namespace
{
	// --- 逃走関連 ---
	constexpr float ESCAPE_STOP_DIST = 30.0f;

	// --- 初期化・基本パラメータ関連 ---
	// Floating.fbx の高さは約 5.2。プレイヤーの約8〜9割の高さに合わせる。
	constexpr float MODEL_SCALE = 0.40f;
	const XMFLOAT3 ENEMY_COL_HALF_SIZE = XMFLOAT3(0.55f, 1.0f, 0.55f);
	// FBX の原点は足元にあるため、コライダだけを半身分上へ移動する。
	const XMFLOAT3 ENEMY_COL_OFFSET    = XMFLOAT3(0.0f, 1.0f, 0.0f);
	constexpr float MOVING_SPEED_THRESHOLD = 0.1f;
	// Happy Idle は60 Hzでサンプリングされているため、60 FPS基準で等速再生する。
	constexpr float IDLE_PLAYBACK_RATE = 1.0f;
#if defined(SAND_FORMAL_RENDERING) || defined(_DEBUG)
	// 採用クリップはPAKから読み、通常x64の両構成で同じサンプル速度を使う。
	constexpr auto WALK_ANIMATION_PATH = SandScenePresets::FormalWalkClip;
	constexpr float WALK_PLAYBACK_RATE = SandScenePresets::FormalWalkPlaybackRate;
#else
	// 既存ベンチ構成では計測時の旧クリップと再生速度を維持する。
	constexpr char WALK_ANIMATION_PATH[] = "Asset\\Model\\Monkey\\Walk.fbx";
	// 通常移動を8m/sから4m/sへ落とすため、Walkだけを半速にする。
	constexpr float WALK_PLAYBACK_RATE = 0.5f;
#endif

	// --- 攻撃関連 ---
	constexpr float BOMB_SPAWN_OFFSET_Y = 1.5f;
	constexpr float BOMB_SPAWN_OFFSET_FORWARD = 0.8f;
	constexpr float BOMB_KICK_SPEED = 20.0f;
	constexpr float BOMB_KICK_FORWARD_RATIO = 0.6f;
	constexpr float BOMB_KICK_UPWARD_RATIO  = 1.0f;

	// 破棄確定時に適用する残存エネミー数の変化量
	constexpr int SCORE_PENALTY_DESTROY = -1;

	// --- 効果音制御関連 ---
	constexpr float WALK_STEP_INTERVAL = 0.55f;
	constexpr float RUN_STEP_INTERVAL  = 0.35f;

	// --- 捕獲演出・エフェクト関連 ---
	constexpr float CAPTURE_SHRINK_DURATION       = 0.5f;
	constexpr float CAPTURE_WAIT_DURATION         = 0.5f;
	constexpr float CAPTURE_JUMP_SPEED            = 8.0f;
	constexpr float CAPTURE_VELOCITY_RETAIN_XZ    = 0.1f;
	const XMFLOAT3  CAPTURE_EFFECT_GRAVITY        = { 0.0f, -4.0f, 0.0f };
	const XMFLOAT4  CAPTURE_EFFECT_COLOR          = { 1.0f, 1.0f, 0.4f, 1.0f };
	constexpr int   CAPTURE_EFFECT_TRAIL_COUNT    = 40;
	constexpr float CAPTURE_EFFECT_TRAIL_LIFETIME = 0.6f;
	constexpr float CAPTURE_EFFECT_TRAIL_SPEED    = 4.0f;
	constexpr float CAPTURE_EFFECT_TRAIL_SIZE     = 0.3f;
	constexpr int   CAPTURE_EFFECT_BURST_COUNT    = 60;
	constexpr float CAPTURE_EFFECT_BURST_SPEED    = 15.0f;
	constexpr float CAPTURE_EFFECT_BURST_SIZE     = 0.3f;
}


void Enemy::EscapeFunc()
{
	// プレイヤーが存在しない場合は逃走を中断して通常状態に戻る
	if (player_ == nullptr)
	{
		state_ = State::NORMAL;
		if (navigatorComponent_) navigatorComponent_->ClearPath();
		return;
	}

	const XMFLOAT3 playerPos = player_->GetPosition();
	const float dt = Manager::GetDeltaTime();

	// ナビゲーターに逃走移動を委譲し、返値としてプレイヤーとの距離の二乗を得る
	float distSq = 0.0f;
	if (navigatorComponent_)
	{
		distSq = navigatorComponent_->UpdateEscape(playerPos, dt);
	}

	// 十分に離れたら逃走終了
	if (distSq > ESCAPE_STOP_DIST * ESCAPE_STOP_DIST)
	{
		state_ = State::NORMAL;
		if (navigatorComponent_) navigatorComponent_->ClearPath();
	}
}

void Enemy::CapturedFunc()
{
	captureTimer_ += Manager::GetDeltaTime();

	// 縮小と上昇中（0 ～ duration）
	if (captureTimer_ < CAPTURE_SHRINK_DURATION)
	{
		float t = captureTimer_ / CAPTURE_SHRINK_DURATION;

		// スケールを元のサイズから0に向けて滑らかに縮小させる
		float currentScale = MODEL_SCALE * (1.0f - t);
		scale_ = XMFLOAT3(currentScale, currentScale, currentScale);

		// 回転も少し加えて吸い込まれる感を出す
		rotation_.y += XM_PI * 5.0f * Manager::GetDeltaTime();

		// 上昇中のエフェクト（軌跡をつくる）。毎フレーム少しずつ出す
		if (particleEmitter_ != nullptr)
		{
			particleEmitter_->Emit(1);
		}
	}
	// 縮小完了の瞬間（durationのタイミングで1度だけ呼ばれる処理）
	else if (captureTimer_ >= CAPTURE_SHRINK_DURATION && captureTimer_ - Manager::GetDeltaTime() < CAPTURE_SHRINK_DURATION)
	{
		scale_ = XMFLOAT3(0.0f, 0.0f, 0.0f); // 完全に消す（見えなくする）
		
		// 重力などを切って空中で停止させる
		if (rb_ != nullptr)
		{
			rb_->SetVelocity(XMFLOAT3(0,0,0));
			rb_->SetUseGravity(false);
		}

		// 消滅瞬間の花火（放射状にパンッと弾ける）
		if (particleEmitter_ != nullptr)
		{
			particleEmitter_->SetInitialSpeed(CAPTURE_EFFECT_BURST_SPEED); // 弾ける速度を速くする
			particleEmitter_->SetSize(CAPTURE_EFFECT_BURST_SIZE);          // 花火用のサイズ（大きすぎない程度に）
			particleEmitter_->Emit(CAPTURE_EFFECT_BURST_COUNT);             // 大量に出す
		}
		
		// パンッと弾ける音
		SoundManager::Instance().Play("EnemyDespawn");
	}
	// エフェクト残存待機後、完全に破棄
	else if (captureTimer_ >= CAPTURE_SHRINK_DURATION + CAPTURE_WAIT_DURATION)
	{
		Destroy();
	}
}

bool Enemy::OnCaptured()
{
	if (state_ == State::CAPTURED) return false;

	state_ = State::CAPTURED;
	captureTimer_ = 0.0f;
	// 通常・逃走中のブレンドを打ち切り、捕獲の瞬間にFloatingの先頭を反映する。
	anim_.Reset("Floating");
	anim_.SetDefault("Floating");
	anim_.Apply(skinmesh_);

	// 捕獲直後の設定
	if (rb_ != nullptr)
	{
		XMFLOAT3 currentVel = rb_->GetVelocity();
		currentVel.y = CAPTURE_JUMP_SPEED;           // 跳ね上がり
		currentVel.x *= CAPTURE_VELOCITY_RETAIN_XZ;       // 横方向の慣性を殺す（残しすぎると斜めに飛んでいく）
		currentVel.z *= CAPTURE_VELOCITY_RETAIN_XZ;
		rb_->SetVelocity(currentVel);
	}

	// パーティクル発生
	if (particleEmitter_ != nullptr)
	{
		particleEmitter_->Emit(CAPTURE_EFFECT_TRAIL_COUNT); // 捕獲瞬間の放出
	}

	// 捕獲瞬間のSE（吸い込み開始の合図）
	SoundManager::Instance().Play("Capture");
	return true;
}

void Enemy::UpdateCachedReferences()
{
	Scene* scene = Manager::GetScene();
	if (scene == nullptr)
	{
		return;
	}

	if (sandField_ == nullptr)
	{
		sandField_ = scene->GetGameObject<SandField>();
	}
	if (player_ == nullptr)
	{
		player_ = scene->GetGameObject<Player>();
	}
}

#ifdef _DEBUG
const SenseDebug& Enemy::GetSenseDebug() const
{
	static SenseDebug empty{};
	if (sensorComponent_) return sensorComponent_->GetSenseDebug();
	return empty;
}

const std::vector<Cell>& Enemy::GetCurrentPath() const
{
	static std::vector<Cell> empty{};
	if (navigatorComponent_) return navigatorComponent_->GetCurrentPath();
	return empty;
}
#endif

Enemy::Enemy(const std::string& id, const XMFLOAT3& position) : enemyID_(id)
{
	position_ = position;
}

void Enemy::Init()
{
	AddComponent<Shader>()->Load("Shader\\vertexLightingVS.cso", "Shader\\vertexLightingPS.cso");

	// Floating は描画用メッシュを持つため、敵の本体モデルとして読み込む。
	// 他の FBX は同一スケルトン用のモーションとして登録する。
	skinmesh_ = AddComponent<SkinmeshModel>();
	skinmesh_->Load("Asset\\Model\\Monkey\\Floating.fbx");
	skinmesh_->LoadAnimation("Asset\\Model\\Monkey\\Happy Idle.fbx", "Idle");
	skinmesh_->LoadAnimation("Asset\\Model\\Monkey\\Floating.fbx", "Floating");
	skinmesh_->LoadAnimation(WALK_ANIMATION_PATH, "Walk");
	skinmesh_->LoadAnimation("Asset\\Model\\Monkey\\Running.fbx", "Running");
	skinmesh_->LoadAnimation("Asset\\Model\\Monkey\\Reacting.fbx", "Reacting");

	anim_.Register("Idle", skinmesh_->GetAnimationFrameCount("Idle"), true, IDLE_PLAYBACK_RATE);
	anim_.Register("Floating", skinmesh_->GetAnimationFrameCount("Floating"));
	anim_.Register("Walk", skinmesh_->GetAnimationFrameCount("Walk"), true, WALK_PLAYBACK_RATE);
	anim_.Register("Running", skinmesh_->GetAnimationFrameCount("Running"));
	anim_.Register("Reacting", skinmesh_->GetAnimationFrameCount("Reacting"), false);
	anim_.SetDefault("Idle");
	anim_.Apply(skinmesh_);
	scale_ = XMFLOAT3(MODEL_SCALE, MODEL_SCALE, MODEL_SCALE);

	auto* col = AddComponent<BoxCollider>();
	col->SetCollisionProfile(CollisionProfile::Enemy);
	col->SetHalfSize(ENEMY_COL_HALF_SIZE);
	col->SetCenterOffset(ENEMY_COL_OFFSET);

	Scene* scene = Manager::GetScene();
	sandField_ = scene->GetGameObject<SandField>();
	if (enemyID_.empty()) position_ = { 0.f, 0.0f, 10.0f };
	player_ = scene->GetGameObject<Player>();

	rb_                 = AddComponent<RigidBody>();
	sensorComponent_    = AddComponent<EnemySensor>();
	navigatorComponent_ = AddComponent<EnemyNavigator>();
	rb_->SetUseGravity(true);

	// Monkey の FBX 原点は足元なので、モデル原点をそのまま地面へ置く。
	rb_->SetGroundOffset(0.0f);

	if (sandField_ != nullptr)
	{
		float groundY = sandField_->GetHeight(position_);
		position_.y = groundY - rb_->GetGroundOffset();
	}

	// 徘徊の中心座標
	wanderCenter_ = position_;

	// SE初期化
	prevState_ = state_;
	footstepTimer_ = 0.0f;

	// パーティクルの初期化（捕獲演出用）
	particleEmitter_ = AddComponent<ParticleEmitter>();
	if (particleEmitter_)
	{
		particleEmitter_->LoadTexture(L"Asset\\Texture\\Mask.png");
		particleEmitter_->SetStartColor(CAPTURE_EFFECT_COLOR);
		particleEmitter_->SetSize(CAPTURE_EFFECT_TRAIL_SIZE);
		particleEmitter_->SetInitialSpeed(CAPTURE_EFFECT_TRAIL_SPEED);
		particleEmitter_->SetLifetime(CAPTURE_EFFECT_TRAIL_LIFETIME);
		particleEmitter_->SetGravity(CAPTURE_EFFECT_GRAVITY);
		particleEmitter_->SetAdditiveBlend(true);
		particleEmitter_->SetEmitRate(0.0f);
	}

	static bool s_seeded = false;
	if (!s_seeded)
	{
		std::srand((unsigned int)std::time(nullptr));
		s_seeded = true;
	}

	// --- 個体識別IDの初期設定（名前が未設定なら連番で自動生成） ---
	if (enemyID_.empty())
	{
		static int s_enemyCounter = 0;
		char buf[64];
		sprintf_s(buf, "Enemy_%d", ++s_enemyCounter);
		enemyID_ = buf;
	}

	// --- 巡回ルートのロード（EnemyWaypoints.json） ---
	std::ifstream input_file("EnemyWaypoints.json");
	if (input_file.is_open())
	{
		try {
			nlohmann::json j;
			input_file >> j;
			if (j.contains("enemy_waypoints") && j["enemy_waypoints"].contains(enemyID_))
			{
				waypoints_.clear();
				for (const auto& pt : j["enemy_waypoints"][enemyID_])
				{
					waypoints_.push_back(DirectX::XMFLOAT3(pt["x"], pt["y"], pt["z"]));
				}
			}
		}
		catch (...) {}
	}
}

void Enemy::Update()
{
	UpdateCachedReferences();
	const float dt = Manager::GetDeltaTime();

	// 状態ごとの更新
	switch (state_)
	{
	case State::NORMAL:
		NormalFunc();
		break;

	case State::ESCAPE:
		EscapeFunc();
		break;

	case State::CAPTURED:
		CapturedFunc();
		break;
	}

	UpdateSound(dt);

	// 捕獲モーションはOnCapturedで確定し、通常・逃走中はAI状態と水平速度に従う。
	if (state_ == State::ESCAPE)
	{
		anim_.Request("Running");
	}
	else if (state_ == State::NORMAL)
	{
		const XMFLOAT3 velocity = rb_ ? rb_->GetVelocity() : XMFLOAT3{};
		const float horizontalSpeedSq = velocity.x * velocity.x + velocity.z * velocity.z;
		anim_.Request(horizontalSpeedSq > MOVING_SPEED_THRESHOLD * MOVING_SPEED_THRESHOLD ? "Walk" : "Idle");
	}

	anim_.Tick();
	anim_.Apply(skinmesh_);
#ifdef SAND_FOOTPRINTS
#ifdef _DEBUG
	if (FootprintRecording::Get().Wants(FootprintKind::Monkey))
	{
		const FootprintBody body{state_ == State::CAPTURED || (rb_ && rb_->GetVelocity().y > .1f),
			rb_ ? rb_->GetGroundOffset() : 0.f};
		auto& recorder = FootprintRecording::Get();
		const char* ai = state_ == State::CAPTURED ? "captured" : state_ == State::ESCAPE ? "escape" : "normal";
		const FootprintRecording::ActorInput input{
			.state = ai, .beforeSnap = GetPosition(), .velocity = rb_ ? rb_->GetVelocity() : XMFLOAT3{}};
		const char* call = !sandField_ ? "no_terrain" : !skinmesh_ ? "no_model" :
			!Manager::GetScene() ? "no_scene" : "pending_track";
		recorder.ActorUpdated(*this, FootprintKind::Monkey, anim_, input, body, call);
	}
#endif
	if (sandField_ && skinmesh_)
	{
		const FootprintBody body{state_ == State::CAPTURED || (rb_ && rb_->GetVelocity().y > .1f),
			rb_ ? rb_->GetGroundOffset() : 0.f};
		if (auto* scene = Manager::GetScene())
			sandField_->Footprints().Track(*sandField_, *scene, *this, *skinmesh_, footprintState_, anim_, body, FootprintKind::Monkey, dt);
	}
#endif

	// 自オブジェクトが持つコンポーネント（ParticleEmitterなど）の更新を呼ぶ
	GameObject::Update();
}

void Enemy::OnColliderHit(GameObject* other)
{
	// 物理的な押し出しは Scene.cpp が担当
	// ここではゲームロジックのみを記述
}

void Enemy::KickBomb()
{
	Scene* scene = Manager::GetScene();
	if (!scene) return;

	Bomb* bomb = scene->AddGameObject<Bomb>();
	if (!bomb) return;

	XMFLOAT3 spawnPos = position_;
	XMFLOAT3 forward = { std::sinf(rotation_.y), 0.0f, std::cosf(rotation_.y) };

	spawnPos.y += BOMB_SPAWN_OFFSET_Y;
	spawnPos.x += forward.x * BOMB_SPAWN_OFFSET_FORWARD;
	spawnPos.z += forward.z * BOMB_SPAWN_OFFSET_FORWARD;
	bomb->SetPosition(spawnPos);
	bomb->SetOwner(this);

	RigidBody* rb = bomb->GetComponent<RigidBody>();
	if (rb)
	{
		XMFLOAT3 vel;
		float speed = BOMB_KICK_SPEED;
		vel.x = forward.x * speed * BOMB_KICK_FORWARD_RATIO;
		vel.z = forward.z * speed * BOMB_KICK_FORWARD_RATIO;
		vel.y = speed * BOMB_KICK_UPWARD_RATIO;
		rb->SetVelocity(vel);
	}
}

void Enemy::OnDestroy()
{
	Scene* scene = Manager::GetScene();
	if (scene == nullptr) return;
	Score* score = scene->GetGameObject<Score>();
	if (score == nullptr) return;
	score->AddCount(SCORE_PENALTY_DESTROY);
}

void Enemy::NormalFunc()
{
	// 逃走開始判定
	if (sensorComponent_ != nullptr && sensorComponent_->ShouldEscape())
	{
		state_ = State::ESCAPE;
		if (navigatorComponent_) navigatorComponent_->ClearPath();
		return;
	}

	const float dt = Manager::GetDeltaTime();

	// 移動モードの実行（それぞれナビゲーターに委譲）
	if (!waypoints_.empty())
	{
		if (navigatorComponent_) navigatorComponent_->UpdatePatrol(waypoints_, currentWaypointIndex_, dt);
	}
	else
	{
		if (navigatorComponent_) navigatorComponent_->UpdateWander(wanderCenter_, dt);
	}
}

void Enemy::UpdateSound(float dt)
{
	// 前回のAI状態を更新する
	if (state_ != prevState_)
	{
		prevState_ = state_;
	}

	const bool moving = (state_ == State::NORMAL) || (state_ == State::ESCAPE);
	if (!moving)
	{
		footstepTimer_ = 0.0f;
		return;
	}

	footstepTimer_ += dt;
	const float interval = (state_ == State::ESCAPE) ? RUN_STEP_INTERVAL : WALK_STEP_INTERVAL;
	if (footstepTimer_ >= interval)
	{
		footstepTimer_ = 0.0f;
	}
}

#ifdef _DEBUG
void Enemy::ResetAI()
{
	currentWaypointIndex_ = 0;
	if (navigatorComponent_)
	{
		navigatorComponent_->ClearPath();
	}
	state_ = State::NORMAL; // 状態も通常に戻す
}
#endif
