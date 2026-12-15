#pragma once
#include "../Core/GameObject.h"
#include "../Utils/AnimBlendController.h"
#include "../Rendering/SandFootprints.h"
#include "../Components/PlayerInput.h"
#include <cstdint>

class SkinmeshModel;
class SandField;
class Camera;
class RigidBody;
struct GroundInfo;

class Player : public GameObject
{
private:
	enum class JumpState
	{
		Ground,
		Air,
		Land,
	};

	enum class ThrowState
	{
		None,
		Aim,
		Throw,
	};

	struct SupportInfo
	{
		float height = 0.0f;
		DirectX::XMFLOAT3 normal{};
		bool onBoxTop = false;
	};

	// --- 入力状態の管理 ---
	InputState inputState_{};             // 現在のフレームの入力状態

	// --- 状態管理 ---
	bool isGrounded_ = false;             // 現在接地しているか（ジャンプ制限用）
	JumpState jumpState_ = JumpState::Ground; // ジャンプモーションの進行状態
	ThrowState throwState_ = ThrowState::None; // 投擲モーションの進行状態
	bool bombReleased_ = false;              // モーション中に爆弾を発射済みか
	std::uint64_t jumpCount_ = 0;            // 実際にジャンプが成立した累計回数
	std::uint64_t captureCount_ = 0;         // 実際に敵を捕獲した累計回数

	bool run_ = false;                    // 走っている（ダッシュ）状態か

	// --- パラメータ・チューニング ---
	// 移動制御に関するパラメータ
	float slopeSpeedFactor_ = 3.0f;       // 坂道での速度変化係数（下りは速く、上りは遅く）
	float minSlopeSpeed_ = 0.2f;          // 最高速度変動の倍率下限
	float maxSlopeSpeed_ = 3.0f;          // 最高速度変動の倍率上限
	float snapDist_ = 0.05f;              // 接地と判定する許容範囲（距離）

	// 加減速と空中制御
	float groundAccel_ = 35.0f;           // 地上での加速度
	float groundDecel_ = 30.0f;           // 地上での減速度
	// 空中の加減速には2回掛かるため、同じ表面物性なら地上のairControl_の二乗倍になる。
	float airControl_ = 0.4f;             // tractionと加減速項に適用する空中制御係数（0.0〜1.0）

	// 斜面での浮き防止アタッチメント設定
	float downForce_ = 2.5f;              // 近接スナップ時に設定する下向き速度の大きさ（ワールド単位/秒）
	float maxSnapDist_ = 0.25f;           // 地面への下向き補正と、箱上面への埋まり補正の許容距離
	float boxFriction_ = 3.0f;            // StageProp（箱など）の上で止まりやすくするための摩擦係数倍率

	// --- 依存コンポーネント・参照オブジェクト ---
	SkinmeshModel* skinmesh_ = nullptr;   // プレイヤーの3Dモデル（スキンメッシュ）描画用
	AnimBlendController anim_{ 0.1f };    // アニメーションブレンド制御用
#ifdef SAND_FOOTPRINTS
	FootprintActorState footprintState_{};
#endif
	SandField* sandField_ = nullptr;      // 地形情報（取得／操作対象）
	Camera* camera_ = nullptr;            // カメラの参照（移動方向の基準）
	RigidBody* rigidbody_ = nullptr;      // 物理制御（移動・落下など）用の剛体コンポーネント

	class PlayerInput* inputComponent_ = nullptr;
	class PlayerActionBomb* actionBomb_ = nullptr;
	class PlayerActionSand* actionSand_ = nullptr;

	/// <summary>
	/// 入力情報に基づいて物理的な移動・斜面制御・速度計算を行います。
	/// </summary>
	/// <remarks>
	/// Update() の中でComponent更新後に呼ばれます。
	/// </remarks>
	void UpdateMovement(float dt, const DirectX::XMFLOAT3& forward);

	/// <summary>
	/// 砂地形と箱上面を比較し、プレイヤーを支える接地面情報を取得します。
	/// </summary>
	SupportInfo GetSupportInfo(const GroundInfo& ground) const;

	/// <summary>
	/// 投擲入力、照準カメラ、投擲モーションと爆弾発射を同期します。
	/// </summary>
	void UpdateThrowAction();

	/// <summary>
	/// 砂地形・箱上面への沈み込み防止と、坂道での浮き防止のための接地補正を行います。
	/// </summary>
	/// <remarks>
	/// Update() の終盤で呼ばれます。
	/// </remarks>
	void ApplyGroundSnap();

public:
	void Init() override;
	void Update() override;
	void Draw() override;

	void OnColliderHit(GameObject* other) override;

	SkinmeshModel* GetSkinmeshModel() { return skinmesh_; }
	std::uint64_t GetJumpCount() const { return jumpCount_; }
	std::uint64_t GetCaptureCount() const { return captureCount_; }
	std::uint64_t GetSandOperationCount() const;
	std::uint64_t GetBombThrowCount() const;
};
