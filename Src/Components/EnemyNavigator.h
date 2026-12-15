#pragma once
#include "../Core/Component.h"
#include "../Navigation/NavGrid.h"
#include <DirectXMath.h>
#include <vector>

class SandField;
class RigidBody;

/// <summary>
/// 経路探索、障害物回避、斜面制御をまとめて扱うエネミー移動コンポーネント
/// </summary>
class EnemyNavigator : public Component
{
public:
	using Component::Component;

	void Init() override;

	/// <summary>
	/// ウェイポイントを巡回し、到達時にwaypointIndexを次へ進める
	/// </summary>
	void UpdatePatrol(const std::vector<DirectX::XMFLOAT3>& waypoints, int& waypointIndex, float dt);

	void UpdateWander(const DirectX::XMFLOAT3& center, float dt);

	/// <summary>
	/// 安全な逃走先へ移動し、プレイヤーとのXZ距離の二乗を返す
	/// </summary>
	float UpdateEscape(const DirectX::XMFLOAT3& playerPos, float dt);

	void StopMoving();

	void ClearPath();

#ifdef _DEBUG
	const std::vector<Cell>& GetCurrentPath() const { return currentPath_; }
#endif

private:
	// 依存コンポーネント・参照
	SandField* sandField_ = nullptr;
	RigidBody* rb_ = nullptr;

	// 経路探索状態
	std::vector<Cell> currentPath_;
	int currentPathIndex_ = 0;
	float pathUpdateTimer_ = 0.0f;

	// 徘徊状態
	DirectX::XMFLOAT3 wanderDir_ = DirectX::XMFLOAT3(1.0f, 0.0f, 0.0f);
	float wanderTimer_ = 0.0f;

	// 逃走状態
	Cell lastFleeTarget_ = { -1, -1 };
	DirectX::XMFLOAT3 lastTargetPos_ = { 0.0f, 0.0f, 0.0f };

	void UpdatePath(const Cell& goalCell);
	Cell FindFleeTarget(const DirectX::XMFLOAT3& myPos, const DirectX::XMFLOAT3& playerPos);
	DirectX::XMFLOAT3 CalculatePathMoveDir(float reachDist = 0.5f);
	float UpdatePathTargetIndex(float reachDist);
	DirectX::XMFLOAT3 ComputePathBlendDirection(float reachDist, float ndistSq);
	DirectX::XMFLOAT3 ApplyObstacleAvoidanceXZ(const DirectX::XMFLOAT3& desiredDirXZ, float speed, float dt);
	void MoveAndRotate(const DirectX::XMFLOAT3& moveDir, float speed, float dt);
	void ApplySlopeLimitAndMove(const DirectX::XMFLOAT3& moveDirXZ, float baseSpeed, float dt);
	void ApplySlopeGravity(const DirectX::XMFLOAT3& groundNormal, float slopeMag, float dt);
	float CalcSpeedScaleOnSlope(const DirectX::XMFLOAT3& groundNormal, float slopeMag, const DirectX::XMFLOAT3& moveDir, float slopeCos, float& outUphillAmount);
	void SetVelocityXZ(float x, float z);
	void MoveTowardsVelocityXZ(float targetX, float targetZ, float dt, float accel);
};
