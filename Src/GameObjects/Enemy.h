#pragma once
#include "../Core/GameObject.h"
#include "../Components/EnemySensor.h"
#include "../Navigation/NavGrid.h"
#include "../Utils/AnimBlendController.h"
#include "../Rendering/SandFootprints.h"
#include <vector>
#include <string>

class SandField;
class RigidBody;
class Player;
class ParticleEmitter;
class SkinmeshModel;

class Enemy :  public GameObject
{
public:
	enum class State
	{
		NORMAL,   // 通常
		ESCAPE,   // 逃走
		CAPTURED, // 捕獲
	};

	void Init() override;
	Enemy() = default;
	Enemy(const std::string& id, const DirectX::XMFLOAT3& position);
	void Update() override;
	void OnColliderHit(GameObject* other) override;

	/// <summary>
	/// Destroy予約の確定時に、Scoreが保持する残存エネミー数を1減らす。
	/// </summary>
	/// <remarks>
	/// シーンまたはScoreを取得できなければ何もしない。
	/// </remarks>
	void OnDestroy() override;

	void KickBomb();
	State GetState() const { return state_; }
#ifdef _DEBUG
	void SetState(State s) { state_ = s; }
#endif

	/// <summary>
	/// 捕獲状態へ移行し、モーション・跳ね上がり・効果音・パーティクルを開始する。
	/// </summary>
	/// <remarks>
	/// Init()後、捕獲成立時に呼ぶ。既に捕獲中なら演出を重ねて実行しない。
	/// </remarks>
	/// <returns>新たに捕獲状態へ移行した場合はtrue、既に捕獲中ならfalse。</returns>
	bool OnCaptured();

#ifdef _DEBUG
	/// <summary>
	/// デバッグ用の検知情報を取得します。
	/// </summary>
	/// <remarks>
	/// 距離と逃走判定の値を表示する際に使う。視野・聴覚の項目は現行の判定では使用しない。
	/// </remarks>
	/// <returns>SenseDebug構造体への参照</returns>
	const SenseDebug& GetSenseDebug() const;

	/// <summary>
	/// 現在設定されている探索経路（セル配列）を取得します。
	/// </summary>
	/// <remarks>
	/// 使用用途: デバッグ描画によって、次に進むべきルートを可視化する際に使用します。
	/// </remarks>
	/// <returns>経路を示すCell配列の参照</returns>
	const std::vector<Cell>& GetCurrentPath() const;

	/// <summary>
	/// ウェイポイント（巡回中継点）のリストを取得します。
	/// </summary>
	/// <returns>ウェイポイントのリストへの参照</returns>
	std::vector<DirectX::XMFLOAT3>& GetWaypoints() { return waypoints_; }

	/// <summary>
	/// 個体識別用のID（名前）を設定します。
	/// </summary>
	/// <param name="id">識別用ID</param>
	void SetEnemyID(const std::string& id) { enemyID_ = id; }
#endif

	/// <summary>
	/// 個体識別用のID（名前）を取得します。
	/// </summary>
	/// <returns>識別用ID</returns>
	const std::string& GetEnemyID() const { return enemyID_; }

#ifdef _DEBUG
	/// <summary>
	/// AIの状態（インデックス、パス、タイマー等）を初期状態にリセットします。
	/// </summary>
	/// <remarks>
	/// 使用用途: デバッグ時やウェイポイント大幅変更時に、挙動を正常化するために使用します。
	/// </remarks>
	void ResetAI();
#endif


private:
	// --- 依存コンポーネント・参照オブジェクト ---
#ifdef SAND_FOOTPRINTS
	FootprintActorState footprintState_{};
#endif
	SandField* sandField_ = nullptr; // 地形情報取得用
	Player* player_ = nullptr;       // 逃走判定の基準となるプレイヤー参照
	RigidBody* rb_ = nullptr;        // 物理制御用剛体コンポーネント
	SkinmeshModel* skinmesh_ = nullptr; // 敵のスキンメッシュモデル
	AnimBlendController anim_{ 0.1f };  // 状態に応じたモーション遷移

	class EnemySensor*    sensorComponent_   = nullptr; // 感知コンポーネント
	class EnemyNavigator* navigatorComponent_ = nullptr; // 足回り・経路探索コンポーネント

	// --- 進行に必要な状態管理 ---
	std::string enemyID_; // 個体識別用のID（名前）
	State state_ = State::NORMAL;
	State prevState_ = State::NORMAL;

	// --- 演出・効果音 ---
	float footstepTimer_ = 0.0f;

	// --- 捕獲・演出用変数 ---
	float captureTimer_ = 0.0f;
	ParticleEmitter* particleEmitter_ = nullptr;

	// --- パトロール用（ウェイポイント。命令として保持し、足回りへ渡す） ---
	std::vector<DirectX::XMFLOAT3> waypoints_;
	int currentWaypointIndex_ = 0;

	// --- 徘徊（Wander）用中心座標 ---
	DirectX::XMFLOAT3 wanderCenter_ = DirectX::XMFLOAT3(0.0f, 0.0f, 0.0f);

	/// <summary>
	/// 通常状態の挙動処理を行います。
	/// </summary>
	/// <remarks>
	/// 使用用途: 毎フレーム呼ばれるUpdate()内から、NORMAL状態の際に使用します。
	/// </remarks>
	void NormalFunc();

	/// <summary>
	/// 逃走状態の挙動処理を行います。
	/// </summary>
	/// <remarks>
	/// 使用用途: 毎フレーム呼ばれるUpdate()内から、ESCAPE状態の際に使用します。
	/// </remarks>
	void EscapeFunc();

	/// <summary>
	/// 捕獲状態の挙動処理を行います。
	/// </summary>
	/// <remarks>
	/// 使用用途: 毎フレーム呼ばれるUpdate()内から、CAPTURED状態の際に使用します。
	/// </remarks>
	void CapturedFunc();

	/// <summary>
	/// 未取得の地形・プレイヤー参照をシーンから補完する。
	/// </summary>
	/// <remarks>
	/// Update()の冒頭で呼ぶ。取得済みの参照の生存確認は行わない。
	/// </remarks>
	void UpdateCachedReferences();

	/// <summary>
	/// 現在のAI状態に応じて足音用タイマーを更新する。
	/// </summary>
	/// <remarks>
	/// Update()から呼ぶ。現行実装では効果音を再生しない。
	/// </remarks>
	/// <param name="dt">更新間隔（秒）。</param>
	void UpdateSound(float dt);
};
