#pragma once
#include "../Core/Component.h"
#include "../main.h"

class RigidBody : public Component
{
private:
	XMFLOAT3 prevPosition_ = XMFLOAT3(0.0f, 0.0f, 0.0f);  // 直前の物理更新前の位置（CCD用）
	XMFLOAT3 velocity_ = XMFLOAT3(0.0f, 0.0f, 0.0f);      // 速度ベクトル
	XMFLOAT3 acceleration_ = XMFLOAT3(0.0f, 0.0f, 0.0f);  // 次回の物理更新用の加速度。動的な更新後に0へ戻す
	float mass_ = 1.0f;                                   // 質量
	bool useGravity_ = true;                              // 重力を使用するか
	bool isKinematic_ = false;                            // trueなら物理更新と地面補正をスキップする

public:
	using Component::Component;

	// Componentの仮想関数をオーバーライド
	void Init() override;
	void Uninit() override;

	// GameObjectを取得
	GameObject* GetGameObject() { return gameObject_; }

	/// <summary>
	/// 力を質量で割った加速度を、次回の物理更新用に加算する。
	/// </summary>
	/// <remarks>
	/// 継続して力を加える場合は物理更新ごとに呼ぶ。重力加速度には質量を適用しない。
	/// </remarks>
	/// <param name="force">加える力。時間刻みはPhysicsUpdate()で適用する。</param>
	void AddForce(XMFLOAT3 force);

	// 速度を設定
	void SetVelocity(XMFLOAT3 velocity) { velocity_ = velocity; }

	// 速度を取得
	XMFLOAT3 GetVelocity() const { return velocity_; }

	// 加速度を設定
	void SetAcceleration(XMFLOAT3 acceleration) { acceleration_ = acceleration; }

	// 加速度を取得
	XMFLOAT3 GetAcceleration() const { return acceleration_; }

	// 質量を設定
	void SetMass(float mass) { mass_ = (mass > 0.0f) ? mass : 1.0f; }

	// 質量を取得
	float GetMass() const { return mass_; }

	// 重力の使用を設定
	void SetUseGravity(bool use) { useGravity_ = use; }

	// 重力を使用するか取得
	bool GetUseGravity() const { return useGravity_; }

	// キネマティックを設定
	void SetIsKinematic(bool kinematic) { isKinematic_ = kinematic; }

	// キネマティックか取得
	bool GetIsKinematic() const { return isKinematic_; }

	/// <summary>
	/// 物理更新時に速度と位置を進め、蓄積した加速度をリセットする。
	/// </summary>
	/// <remarks>
	/// ゲーム本編ではScene::UpdatePhysics()から呼ぶ。isKinematic_がtrueなら何も変更しない。
	/// </remarks>
	/// <param name="deltaTime">更新間隔（秒）。</param>
	/// <param name="gravity">useGravity_がtrueのときに加える重力加速度。</param>
	void PhysicsUpdate(float deltaTime, XMFLOAT3 gravity);

	// 物理更新前の位置（CCD用）
	XMFLOAT3 GetPrevPosition() const { return prevPosition_; }

	/// <summary>
	/// 底面が地面以下なら高さを補正し、下向きの速度を0にする。
	/// </summary>
	/// <remarks>
	/// ゲーム本編ではScene::UpdateGroundCollision()から呼ぶ。isKinematic_がtrueなら補正しない。
	/// </remarks>
	/// <param name="groundHeight">地面のワールドY座標。底面は位置のY成分にgroundOffset_を加えて求める。</param>
	void CheckGroundCollision(float groundHeight);

	// 地面との衝突判定のオフセット（オブジェクトの中心から地面までの距離）
	void SetGroundOffset(float offset) { groundOffset_ = offset; }
	float GetGroundOffset() const { return groundOffset_; }

private:
	float groundOffset_ = 0.0f; // 地面との衝突判定用のオフセット
};

