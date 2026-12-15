#include "Player.h"
#include "../Rendering/Shader.h"
#include "../Core/Manager.h"
#include "../Rendering/SkinmeshModel.h"
#include "../Physics/Ray.h"
#include "../Audio/SoundManager.h"
#include "../Physics/Physics.h"
#include <algorithm>
#include "../Components/PlayerActionBomb.h"
#include "../Components/PlayerActionSand.h"
#include "Enemy.h"
#include "../Physics/BoxCollider.h"
#include "../Core/Scene.h"
#include "../Rendering/SandField.h"
#ifdef _DEBUG
#include "../Utils/FootprintRecording.h"
#endif
#include "Camera.h"
#include "../Physics/RigidBody.h"
#include <cmath>

namespace
{
	// --- 定数定義 ---
	// ジャンプ
	constexpr float JUMP_VELOCITY_THRESH = 0.1f;    // ジャンプを許可するY軸の下向き速度閾値
	constexpr float JUMP_VELOCITY = 7.0f;           // ジャンプ時の初速
	constexpr float AIM_ZOOM_FACTOR = 0.35f;         // 照準中のカメラ距離倍率
	constexpr int THROW_RELEASE_FRAME = 7;          // 爆弾を手放す投擲モーションのフレーム
	constexpr float THROW_ANIMATION_SPEED = 3.0f;   // 投擲モーションのみの再生速度
	constexpr float PLAYER_MOVE_SPEED = 9.0f;       // 単位/秒

	// コライダ
	const XMFLOAT3 PLAYER_COL_HALF_SIZE = XMFLOAT3(0.45f, 1.15f, 0.45f);
	const XMFLOAT3 PLAYER_COL_OFFSET = XMFLOAT3(0.0f, 1.15f, 0.0f);
	
	// アニメーションモデル
	const XMFLOAT3 PLAYER_MODEL_SCALE = XMFLOAT3(0.15f, 0.15f, 0.15f);

	// 危険度（敵の経路探索回避用）
	constexpr float PLAYER_DANGER_RADIUS = 15.0f;  // プレイヤーの周囲を危険地帯とする半径
	constexpr float PLAYER_DANGER_VALUE  = 1.0f;  // 危険度の強さ(最大)
}

void Player::Init()
{
	inputComponent_ = AddComponent<PlayerInput>();
	AddComponent<Shader>()->Load("Shader\\vertexLightingVS.cso", "Shader\\vertexLightingPS.cso");
	position_ = {};

	// === Animation ===
	skinmesh_ = AddComponent<SkinmeshModel>();
	skinmesh_->Load("Asset\\Model\\Arrebola.fbx");
	// アニメーションの読み込み
	skinmesh_->LoadAnimation("Asset\\Motion\\Arrebola\\DwarfIdle.fbx", "Idle");
	skinmesh_->LoadAnimation("Asset\\Motion\\Arrebola\\Running.fbx", "Run");
	skinmesh_->LoadAnimation("Asset\\Motion\\Arrebola\\Tatumaki.fbx", "Sand");
	skinmesh_->LoadAnimation("Asset\\Motion\\Arrebola\\Jumping.fbx", "Jumping");
	skinmesh_->LoadAnimation("Asset\\Motion\\Arrebola\\Jumping_Land.fbx", "Jumping_Land");
	skinmesh_->LoadAnimation("Asset\\Motion\\Arrebola\\Aim.fbx", "Aim");
	skinmesh_->LoadAnimation("Asset\\Motion\\Arrebola\\Throw.fbx", "Throw");
	scale_ = PLAYER_MODEL_SCALE;
	anim_.Register("Idle", skinmesh_->GetAnimationFrameCount("Idle"));
	anim_.Register("Run", skinmesh_->GetAnimationFrameCount("Run"));
	anim_.Register("Sand", skinmesh_->GetAnimationFrameCount("Sand"), true, 1.5f);
	anim_.Register("Jumping", skinmesh_->GetAnimationFrameCount("Jumping"), false);
	anim_.Register("Jumping_Land", skinmesh_->GetAnimationFrameCount("Jumping_Land"), false);
	anim_.Register("Aim", skinmesh_->GetAnimationFrameCount("Aim"), false, 2.25f);
	anim_.Register("Throw", skinmesh_->GetAnimationFrameCount("Throw"), false);
	anim_.SetDefault("Idle");

	sandField_ = Manager::GetScene()->GetGameObject<SandField>();
	camera_ = Manager::GetScene()->GetGameObject<Camera>();

	rigidbody_ = AddComponent<RigidBody>();
	actionBomb_ = AddComponent<PlayerActionBomb>();
	actionSand_ = AddComponent<PlayerActionSand>();

	// 当たり判定
	auto* col = AddComponent<BoxCollider>();
	col->SetCollisionProfile(CollisionProfile::Player);
	col->SetHalfSize(PLAYER_COL_HALF_SIZE);
	col->SetCenterOffset(PLAYER_COL_OFFSET);
	if (rigidbody_ != nullptr)
	{
		// Playerのモデルは原点が足元にあるため、GroundOffsetは0.0fで良い
		rigidbody_->SetGroundOffset(0.0f);
	}
}

void Player::Update()
{
	const float dt = Manager::GetDeltaTime();

	// Componentを登録順に1回だけ更新してから、当該フレームの入力を取得
	GameObject::Update();

	if (inputComponent_)
	{
		inputState_ = inputComponent_->GetState();
	}

	// 入力情報に基づいて、移動方向やキャラクターの向きを決定
	XMFLOAT3 forward = GetForward();
	if (inputState_.moveAxis > 0.0f)
	{
		// プレイヤーの向きを移動方向に合わせる
		rotation_.y = std::atan2f(inputState_.moveDir.x, inputState_.moveDir.z);
		forward = inputState_.moveDir;
	}

	run_ = (inputState_.moveAxis > 0.0f);

	UpdateThrowAction();

	// 構え中は移動入力を抑え、後段の速度制御で加減速する
	if (throwState_ == ThrowState::Aim)
	{
		inputState_.moveAxis *= 0.4f; // 移動入力を40%にする
		run_ = false;                 // 走るモーションは再生しない（Idleのままスライド等）
	}
	else if (throwState_ == ThrowState::Throw)
	{
		inputState_.moveAxis = 0.0f; // 投擲中は移動入力をゼロにし、後段の速度制御で減速する
		run_ = false;
	}

	// 物理移動と斜面制御の更新
	UpdateMovement(dt, forward);

	// ジャンプ入力は即座に速度と空中モーションへ反映する
	if (inputState_.jumpTrigger && throwState_ == ThrowState::None && (jumpState_ == JumpState::Ground || jumpState_ == JumpState::Land))
	{
		if (rigidbody_ != nullptr && isGrounded_)
		{
			XMFLOAT3 v = rigidbody_->GetVelocity();
			if (v.y <= JUMP_VELOCITY_THRESH)
			{
				v.y = JUMP_VELOCITY;
				rigidbody_->SetVelocity(v);
				SoundManager::Instance().Play("Jump");
				jumpState_ = JumpState::Air;
				++jumpCount_;
				anim_.Reset("Jumping");
				anim_.Request("Jumping");
			}
		}
	}

	// 接地時だけ着地モーションへ切り替える
	if (rigidbody_ != nullptr)
	{
		switch (jumpState_)
		{
		case JumpState::Ground:
			break;
		case JumpState::Air:
			if (isGrounded_ && rigidbody_->GetVelocity().y <= 0.0f)
			{
				jumpState_ = JumpState::Land;
				anim_.Reset("Jumping_Land");
				anim_.Request("Jumping_Land");
			}
			break;
		case JumpState::Land:
			// 歩行入力がある場合は、着地ポーズからRunへブレンドする
			if (run_ || anim_.IsFinished("Jumping_Land"))
			{
				jumpState_ = JumpState::Ground;
			}
			break;
		}
	}

	bool isUsingSand = actionSand_ ? actionSand_->IsUsingSand() : false;

	// アニメーション状態の適用
	if (throwState_ == ThrowState::Throw)
	{
		anim_.Request("Throw");
	}
	else if (throwState_ == ThrowState::Aim)
	{
		anim_.Request("Aim");
	}
	else if (jumpState_ == JumpState::Land)
	{
		anim_.Request("Jumping_Land");
	}
	else if (jumpState_ == JumpState::Air)
	{
		anim_.Request("Jumping");
	}
	else if (isUsingSand)
	{
		anim_.Request("Sand");
	}
	else if (run_)
	{
		anim_.Request("Run");
	}
	else
	{
		anim_.Request("Idle");
	}

	const float animationSpeed = (throwState_ == ThrowState::Throw) ? THROW_ANIMATION_SPEED : 1.0f;
	anim_.Tick(animationSpeed);
	anim_.Apply(skinmesh_);
	if (actionBomb_ && (throwState_ == ThrowState::Aim || (throwState_ == ThrowState::Throw && !bombReleased_)))
	{
		// 最新のアニメーション姿勢で右手に追従させる
		actionBomb_->UpdateHeldBomb();
	}

	// 砂の地形に対する沈み込みと強制スナップ（接地補正）
#ifdef _DEBUG
	auto& recorder = FootprintRecording::Get();
	const bool captureFootprints = recorder.Wants(FootprintKind::Player);
	const XMFLOAT3 preSnap = captureFootprints ? GetPosition() : XMFLOAT3{};
#endif
	ApplyGroundSnap();
#ifdef SAND_FOOTPRINTS
#ifdef _DEBUG
	if (captureFootprints)
	{
		const FootprintBody body{jumpState_ == JumpState::Air || (rigidbody_ && rigidbody_->GetVelocity().y > .1f),
			rigidbody_ ? rigidbody_->GetGroundOffset() : 0.f};
		const char* jump = jumpState_ == JumpState::Air ? "jump_air" : jumpState_ == JumpState::Land ? "jump_land" : "ground";
		const FootprintRecording::ActorInput input{
			.moveAxis = inputComponent_ ? inputComponent_->GetState().moveAxis : inputState_.moveAxis,
			.grounded = isGrounded_, .state = jump, .beforeSnap = preSnap,
			.velocity = rigidbody_ ? rigidbody_->GetVelocity() : XMFLOAT3{}, .animationTick = animationSpeed};
		const char* call = !sandField_ ? "no_terrain" : !skinmesh_ ? "no_model" :
			!Manager::GetScene() ? "no_scene" : "pending_track";
		recorder.ActorUpdated(*this, FootprintKind::Player, anim_, input, body, call);
	}
#endif
	if (sandField_ && skinmesh_)
	{
		const FootprintBody body{jumpState_ == JumpState::Air || (rigidbody_ && rigidbody_->GetVelocity().y > .1f),
			rigidbody_ ? rigidbody_->GetGroundOffset() : 0.f};
		if (auto* scene = Manager::GetScene())
			sandField_->Footprints().Track(*sandField_, *scene, *this, *skinmesh_, footprintState_, anim_, body, FootprintKind::Player, dt);
	}
#endif

	// 敵の経路探索用に、自分の周囲の危険度を更新
	if (sandField_)
	{
		if (TerrainData* terrain = sandField_->GetTerrain())
		{
			terrain->AddDynamicDangerCircle(position_, PLAYER_DANGER_RADIUS, PLAYER_DANGER_VALUE);
		}
	}
}

void Player::UpdateThrowAction()
{
	if (camera_)
	{
		camera_->SetTargetZoomFactor(throwState_ == ThrowState::Aim ? AIM_ZOOM_FACTOR : 1.0f);
	}

	switch (throwState_)
	{
	case ThrowState::None:
		if (inputState_.throwBombHold)
		{
			throwState_ = ThrowState::Aim;
			if (camera_)
			{
				rotation_.y = camera_->GetYaw();
			}
			anim_.Reset("Aim");
			anim_.Request("Aim");
			if (actionBomb_)
			{
				actionBomb_->BeginAim();
			}
			if (camera_)
			{
				camera_->SetTargetZoomFactor(AIM_ZOOM_FACTOR);
			}
		}
		break;
	case ThrowState::Aim:
		if (actionBomb_)
		{
			actionBomb_->UpdateHeldBomb();
		}
		if (camera_)
		{
			// 構え中は見た目の向きを投擲方向と一致させる
			rotation_.y = camera_->GetYaw();
		}
		if (inputState_.throwBombRelease)
		{
			throwState_ = ThrowState::Throw;
			bombReleased_ = false;
			anim_.Reset("Throw");
			anim_.Request("Throw");
			if (camera_)
			{
				camera_->SetTargetZoomFactor(1.0f);
			}
		}
		break;
	case ThrowState::Throw:
	{
		if (!bombReleased_ && actionBomb_)
		{
			actionBomb_->UpdateHeldBomb();
		}
		const int throwFrameCount = skinmesh_->GetAnimationFrameCount("Throw");
		const int releaseFrame = std::min(THROW_RELEASE_FRAME, std::max(0, throwFrameCount - 1));
		if (!bombReleased_ && anim_.GetFrame("Throw") >= releaseFrame)
		{
			if (actionBomb_)
			{
				actionBomb_->ThrowBomb();
			}
			bombReleased_ = true;
		}
		if (anim_.IsFinished("Throw"))
		{
			throwState_ = ThrowState::None;
		}
		break;
	}
	}
}

void Player::UpdateMovement(float dt, const XMFLOAT3& forward)
{
	if (rigidbody_ == nullptr) return;

	// 地面（地形）の情報を取得
	GroundInfo ground{};
	if (sandField_) ground = sandField_->SampleGround(position_);

	const float maxInputSpeed = PLAYER_MOVE_SPEED * ground.surface.maxSpeedScale;
	const float friction = ground.surface.friction;
	const float bottomY = position_.y + rigidbody_->GetGroundOffset();

	// 箱や地形との衝突判定を加味し、現在の正しい接地点（高さと法線）を計算する
	const SupportInfo support = GetSupportInfo(ground);

	// 接地判定（キャラクターの足元が想定地面の高さ近くにあるか）
	const XMFLOAT3 groundN = support.normal;
	const bool onGround = (bottomY <= support.height + snapDist_);
	isGrounded_ = onGround;

	// 進行方向ベクトルを地形の法線（傾き）に沿わせる
	XMFLOAT3 dir = forward;
	dir.y = 0.0f;
	float dotDN = dir.x * groundN.x + dir.y * groundN.y + dir.z * groundN.z;
	dir.x -= groundN.x * dotDN;
	dir.y -= groundN.y * dotDN;
	dir.z -= groundN.z * dotDN;
	
	float dlen = std::sqrtf(dir.x * dir.x + dir.y * dir.y + dir.z * dir.z);
	if (dlen > 0.0001f)
	{
		dir.x /= dlen; dir.y /= dlen; dir.z /= dlen;
	}

	XMFLOAT3 v = rigidbody_->GetVelocity();

	auto moveTowards = [](float current, float target, float maxDelta) -> float
	{
		const float delta = target - current;
		if (std::fabsf(delta) <= maxDelta) return target;
		return current + (delta > 0.0f ? maxDelta : -maxDelta);
	};

	XMFLOAT3 f = dir;
	const float flen = sqrtf(f.x * f.x + f.z * f.z);
	if (flen > 1e-4f)
	{
		f.x /= flen;
		f.z /= flen;
	}

	// 進行方向の斜面傾斜を計算し、上り坂での減速・下り坂での加速をスケール値として求める
	float slopeDirDot = 0.0f;
	float slopeMag = 0.0f;
	XMFLOAT3 gParallelXZ{ 0.0f, 0.0f, 0.0f };
	
	if (onGround)
	{
		const XMFLOAT3 g = Physics::Instance().GetGravity();
		const float dotGN = g.x * groundN.x + g.y * groundN.y + g.z * groundN.z;
		gParallelXZ = XMFLOAT3(
			g.x - groundN.x * dotGN,
			0.0f,
			g.z - groundN.z * dotGN
		);

		const float glen = std::sqrtf(gParallelXZ.x * gParallelXZ.x + gParallelXZ.z * gParallelXZ.z);
		if (glen > 1e-4f)
		{
			const float inv = 1.0f / glen;
			const XMFLOAT3 slopeDir{ gParallelXZ.x * inv, 0.0f, gParallelXZ.z * inv };
			slopeDirDot = slopeDir.x * f.x + slopeDir.z * f.z;
			const float c = std::clamp(ground.slopeCos, -1.0f, 1.0f);
			slopeMag = std::sqrtf(std::max(0.0f, 1.0f - c * c));
		}
	}

	// 地形摩擦や空中制御係数を加味した加減速設定
	const float traction = onGround ? ground.surface.traction : (ground.surface.traction * airControl_);
	const float slopeTerm = onGround ? (slopeSpeedFactor_ * slopeDirDot * slopeMag) : 0.0f;
	float speedScale = 1.0f + slopeTerm;
	speedScale = std::clamp(speedScale, minSlopeSpeed_, maxSlopeSpeed_);
	
	const float maxSpeed = maxInputSpeed * speedScale;
	const float desiredSpeed = maxSpeed * inputState_.moveAxis;
	const float desiredVX = f.x * desiredSpeed;
	const float desiredVZ = f.z * desiredSpeed;

	// 接地中は斜面に沿った重力のXZ成分を速度に加算する
	if (onGround)
	{
		const float slopeGravityScale = ground.surface.slopeGravityScale;
		v.x += gParallelXZ.x * dt * slopeGravityScale;
		v.z += gParallelXZ.z * dt * slopeGravityScale;
	}

	// 現在の速度を目標速度に向けて近づける処理（加速・減速）
	const float accel = (onGround ? groundAccel_ : (groundAccel_ * airControl_)) * traction;
	const float decel = (onGround ? groundDecel_ : (groundDecel_ * airControl_)) * traction;
	const float maxDeltaAccel = accel * dt;
	const float maxDeltaDecel = decel * dt;

	if (inputState_.moveAxis > 0.0f)
	{
		v.x = moveTowards(v.x, desiredVX, maxDeltaAccel);
		v.z = moveTowards(v.z, desiredVZ, maxDeltaAccel);
	}
	else
	{
		// 無入力時は徐々にブレーキをかける。箱の上なら摩擦係数を増幅して滑りにくくする
		float stopFriction = friction;
		if (onGround && support.onBoxTop)
		{
			stopFriction *= boxFriction_;
		}
		v.x = moveTowards(v.x, 0.0f, maxDeltaDecel * stopFriction);
		v.z = moveTowards(v.z, 0.0f, maxDeltaDecel * stopFriction);
	}

	// 最高速度のクランプ処理（勢いがつきすぎないように制限）
	const float vAlong = v.x * f.x + v.z * f.z;
	if (vAlong > maxSpeed) { v.x -= f.x * (vAlong - maxSpeed); v.z -= f.z * (vAlong - maxSpeed); }
	if (vAlong < -maxSpeed) { v.x -= f.x * (vAlong + maxSpeed); v.z -= f.z * (vAlong + maxSpeed); }

	// 最終計算された速度を剛体へ適用
	rigidbody_->SetVelocity(v);
}

Player::SupportInfo Player::GetSupportInfo(const GroundInfo& ground) const
{
	SupportInfo support{};
	support.height = ground.height;
	support.normal = ground.normal;

	Ray ray{};
	ray.origin = XMFLOAT3(position_.x, position_.y + 2.0f, position_.z);
	ray.dir = XMFLOAT3(0.0f, -1.0f, 0.0f);
	RaycastHit hit{};

	if (auto* scene = Manager::GetScene())
	{
		if (scene->Raycast(ray, 5.0f, hit, this))
		{
			if (hit.normal.y > 0.5f && hit.point.y > support.height)
			{
				support.height = hit.point.y;
				support.normal = hit.normal;
				support.onBoxTop = (dynamic_cast<BoxCollider*>(hit.collider) != nullptr);
			}
		}
	}

	return support;
}

void Player::ApplyGroundSnap()
{
	if (sandField_)
	{
		// 上向きに飛んでいる（ジャンプ中など）場合は地面に吸い付ける処理を行わない
		// （これがないと、ジャンプした直後に強制的に地面に引き戻されてしまう不具合が起きる）
		if (rigidbody_ != nullptr && rigidbody_->GetVelocity().y > 0.01f)
		{
			return;
		}

		GroundInfo ground = sandField_->SampleGround(position_);
		const SupportInfo support = GetSupportInfo(ground);

		const float groundOffset = rigidbody_ != nullptr ? rigidbody_->GetGroundOffset() : 0.0f;
		const float bottomY = position_.y + groundOffset;
		const float snappedPositionY = support.height - groundOffset;

		if (bottomY < support.height)
		{
			const float penetration = support.height - bottomY;
			if (!support.onBoxTop || penetration <= maxSnapDist_)
			{
				position_.y = snappedPositionY;
			}
		}
		else
		{
			const float gap = bottomY - support.height;
			if (gap <= maxSnapDist_)
			{
				position_.y = snappedPositionY;
				if (rigidbody_)
				{
					XMFLOAT3 v = rigidbody_->GetVelocity();
					if (v.y <= 0.0f) v.y = -downForce_;
					rigidbody_->SetVelocity(v);
				}
			}
		}
	}
}

void Player::OnColliderHit(GameObject* other)
{
	// 敵との接触で捕獲
	Enemy* enemy = dynamic_cast<Enemy*>(other);
	if (enemy != nullptr)
	{
		if (enemy->OnCaptured())
		{
			++captureCount_;
		}
	}
}

std::uint64_t Player::GetSandOperationCount() const
{
	return actionSand_ != nullptr ? actionSand_->GetOperationCount() : 0;
}

std::uint64_t Player::GetBombThrowCount() const
{
	return actionBomb_ != nullptr ? actionBomb_->GetThrowCount() : 0;
}


void Player::Draw()
{
	GameObject::Draw();
}
