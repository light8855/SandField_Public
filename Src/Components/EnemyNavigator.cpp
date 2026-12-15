#include "EnemyNavigator.h"
#include "../Core/Manager.h"
#include "../Core/Scene.h"
#include "../Core/GameObject.h"
#include "../Rendering/SandField.h"
#include "../Physics/RigidBody.h"
#include "../Physics/Physics.h"
#include "../Physics/BoxCollider.h"
#include "../Physics/Ray.h"
#include <cstdlib>
#include <cmath>
#include <algorithm>

using namespace DirectX;

namespace
{
	// --- 逃走関連 ---
	constexpr float kESCAPE_STOP_DIST        = 30.0f;  // この距離（ワールド単位）まで離れたら逃走を終了する
	constexpr float kNAV_DANGER_WEIGHT       = 50.0f;  // A* 経路計算でのセル危険度の重み（大きいほど危険なセルを強く避ける）
	constexpr float kFLEE_RADIUS             = 15.0f;  // 逃走先候補のサンプリングリング半径（セル数）
	constexpr int   kFLEE_SAMPLE_COUNT       = 8;      // サンプリングする方向の数（360度を8等分）
	constexpr float kFLEE_PLAYER_DIST_WEIGHT = 1.0f;   // 「プレイヤーから遠いほど高スコア」への重み
	constexpr float kFLEE_DANGER_WEIGHT      = 3.0f;   // 「危険度が低いほど高スコア」への重み
	constexpr float kFLEE_STRAIGHT_BONUS     = 10.0f;   // 直進性へのボーナス（現在の移動方向と同じなら加点）

	// --- 移動・物理挙動関連 ---
	constexpr float kNORMAL_SPEED           = 4.0f;   // 通常・巡回時の目標移動速度（m/s）
	constexpr float kESCAPE_SPEED           = 10.0f;  // 逃走時の目標移動速度（m/s）
	constexpr float kGROUND_ACCEL           = 35.0f;  // 加速度（m/s²）。大きいほど目標速度に素早く到達する
	constexpr float kGROUND_DECEL           = 30.0f;  // 減速度（m/s²）。移動指示がない場合の摩擦制動力
	constexpr float kNO_CLIMB_SLOPE_COS     = 0.70f;  // 登攀可能な斜面の閾値（cosθ）。これ未満の急斜面は「壁」として登れない
	constexpr float kUPHILL_SLOW_FACTOR     = 0.85f;  // 緩い上り坂の減速係数（0でこの項による減速なし、大きいほど減速する）
	constexpr float kSLOPE_GRAVITY_SCALE    = 0.75f;  // 法線から求める滑り加速度の係数（Physicsの重力設定値とは独立）
	constexpr float kWANDER_RADIUS          = 15.0f;  // 徘徊可能範囲の半径（m）。中心座標からこの距離を超えたら中心に向かう
	constexpr float kWANDER_CHANGE_INTERVAL = 1.0f;   // 徘徊方向を変えるインターバル（秒）
	constexpr float kWAYPOINT_REACH_DIST    = 2.0f;   // ウェイポイントへの到達とみなす距離（m）
	constexpr float kPATH_UPDATE_INTERVAL   = 1.5f;   // NavGrid 経路を再計算するインターバル（秒）

	// --- 障害物回避パラメータ ---
	constexpr bool  kAVOID_ENABLED           = true;   // 障害物回避機能のON/OFFスイッチ
	constexpr float kAVOID_LOOK_AHEAD_TIME   = 0.25f;  // 「この秒数後にいる予測位置まで」レイを飛ばす先読み時間
	constexpr float kAVOID_MIN_DISTANCE      = 2.5f;   // レイの最短距離（m）。速度が遅くてもこの距離は必ず確認する
	constexpr float kAVOID_RAY_HEIGHT        = 0.8f;   // レイの発射高さ（キャラ足元からのオフセット）
	constexpr float kAVOID_SIDE_ANGLE_DEG    = 35.0f;  // 左右の斜め方向レイの角度（度）
	constexpr float kAVOID_STRENGTH          = 1.0f;   // 回避力の強さ。壁法線ベクトルにこの係数を掛けて元の方向に加算する
	constexpr float kAVOID_WALL_NORMAL_Y_MAX = 0.55f;  // 法線のY成分がこれを超えたら「床」と判定して無視する

	XMFLOAT3 NormalizeXZ(const XMFLOAT3& v)
	{
		const float lenSq = v.x * v.x + v.z * v.z;
		if (lenSq < 1e-8f) return XMFLOAT3(0.0f, 0.0f, 0.0f); // ほぼ0ベクトルなら0を返す（ゼロ除算防止）
		const float inv = 1.0f / std::sqrtf(lenSq); // sqrt の逆数を使って割り算を1回の掛け算に最適化
		return XMFLOAT3(v.x * inv, 0.0f, v.z * inv);
	}

	XMFLOAT3 RotateY_XZ(const XMFLOAT3& v, float rad)
	{
		const float c = std::cosf(rad);
		const float s = std::sinf(rad);
		// 2D回転行列: [cos, -sin; sin, cos] を XZ に適用（Yは0を維持）
		return XMFLOAT3(v.x * c + v.z * s, 0.0f, -v.x * s + v.z * c);
	}

	float MoveTowardsFloat(float current, float target, float maxDelta)
	{
		if (std::fabs(target - current) <= maxDelta) return target; // すでに目標以内なら即到達
		return current + ((target > current) ? maxDelta : -maxDelta);
	}
}

void EnemyNavigator::Init()
{
	ClearPath();
	// 同じGameObjectにアタッチされた RigidBody を取得しておく（毎フレーム GetComponent しないようにキャッシュ）
	rb_ = gameObject_->GetComponent<RigidBody>();

	// シーン内の SandField（地形）を検索してキャッシュ
	if (auto* scene = Manager::GetScene())
	{
		sandField_ = scene->GetGameObject<SandField>();
	}
}

void EnemyNavigator::StopMoving()
{
	// 気絶・捕獲時など、物理演算を介さずに瞬時に足を止める
	SetVelocityXZ(0.0f, 0.0f);
}

void EnemyNavigator::ClearPath()
{
	// 状態遷移時に古い経路とジグザグ防止キャッシュをリセットする
	currentPath_.clear();
	currentPathIndex_ = 0;
	pathUpdateTimer_  = kPATH_UPDATE_INTERVAL;
	lastFleeTarget_   = { -1, -1 };
}

// 徘徊（ランダム移動）

void EnemyNavigator::UpdateWander(const XMFLOAT3& center, float dt)
{
	const XMFLOAT3 pos = gameObject_->GetPosition();

	// --- 一定時間ごとにランダムな移動方向を更新 ---
	wanderTimer_ += dt;
	if (wanderTimer_ >= kWANDER_CHANGE_INTERVAL)
	{
		wanderTimer_ = 0.0f;

		// -1.0 〜 1.0 のランダムな XZ ベクトルを生成
		float rx = (std::rand() / (float)RAND_MAX) * 2.0f - 1.0f;
		float rz = (std::rand() / (float)RAND_MAX) * 2.0f - 1.0f;
		XMFLOAT3 d = XMFLOAT3(rx, 0.0f, rz);
		XMVECTOR v = XMLoadFloat3(&d);

		// 長さを1に正規化してから保存（ゼロベクトルが出た場合は前の方向を維持）
		if (XMVector3LengthSq(v).m128_f32[0] > 0.000001f)
		{
			v = XMVector3Normalize(v);
			XMStoreFloat3(&wanderDir_, v);
		}
	}

	// --- 徘徊範囲の逸脱チェック ---
	// center（Init時に記録した初期位置）からどれだけ離れているかを XZ平面で計算
	XMFLOAT3 offset = { pos.x - center.x, 0.0f, pos.z - center.z };
	float distFromCenterSq = offset.x * offset.x + offset.z * offset.z;

	XMFLOAT3 moveDir = wanderDir_; // 基本は現在の徘徊方向へ向かう

	if (distFromCenterSq > kWANDER_RADIUS * kWANDER_RADIUS)
	{
		// 半径を超えたら中心へ向かう方向に上書き（エリア外に出ないようにする）
		XMFLOAT3 toCenter = { center.x - pos.x, 0.0f, center.z - pos.z };
		XMVECTOR v = XMLoadFloat3(&toCenter);
		if (XMVector3LengthSq(v).m128_f32[0] > 0.000001f)
		{
			v = XMVector3Normalize(v);
			XMStoreFloat3(&moveDir, v);
		}
	}

	// 最終的な移動方向で移動・回転を実行（障害物回避・斜面制限込み）
	MoveAndRotate(moveDir, kNORMAL_SPEED, dt);
}

// パトロール（ウェイポイント巡回）

void EnemyNavigator::UpdatePatrol(const std::vector<XMFLOAT3>& waypoints, int& waypointIndex, float dt)
{
	if (waypoints.empty()) return;

	// インデックスのバリデーション（エディタでの削除などへの対応）
	if (waypointIndex < 0 || waypointIndex >= static_cast<int>(waypoints.size()))
	{
		waypointIndex = 0;
	}

	const XMFLOAT3 pos = gameObject_->GetPosition();
	const XMFLOAT3& target = waypoints[waypointIndex];

	// --- 座標変更の検知（外部/エディタからの操作への対応）---
	// ターゲット座標が動かされた場合、即座にパスをリセット
	if (target.x != lastTargetPos_.x || target.z != lastTargetPos_.z)
	{
		ClearPath();
		lastTargetPos_ = target;
	}

	pathUpdateTimer_ += dt; 

	// --- 現在のウェイポイントへの到達判定 ---
	const float dx = target.x - pos.x;
	const float dz = target.z - pos.z;
	const float distSq = dx * dx + dz * dz; 

	if (distSq < kWAYPOINT_REACH_DIST * kWAYPOINT_REACH_DIST)
	{
		// 到達したので次のウェイポイントへ
		waypointIndex = (waypointIndex + 1) % static_cast<int>(waypoints.size());

		// インデックスが進んだら現在の経路を破棄し、即座に再計算
		ClearPath();
		pathUpdateTimer_ = kPATH_UPDATE_INTERVAL; 
		lastTargetPos_ = waypoints[waypointIndex];
	}

	// --- NavGrid 経路の再計算（初回またはインターバル経過時） ---
	if (pathUpdateTimer_ >= kPATH_UPDATE_INTERVAL)
	{
		pathUpdateTimer_ = 0.0f;
		if (sandField_ && sandField_->GetTerrain())
		{
			// ワールド座標を NavGrid 上のセル座標に変換してから A* 探索を依頼
			const Cell goalCell = NavGrid::WorldToCell(waypoints[waypointIndex], sandField_->GetTerrain());
			UpdatePath(goalCell);
		}
	}

	// 経路に沿った移動方向を取得し、実際の移動に適用
	XMFLOAT3 moveDir = CalculatePathMoveDir(0.5f);
	MoveAndRotate(moveDir, kNORMAL_SPEED, dt);
}

// 逃走

float EnemyNavigator::UpdateEscape(const XMFLOAT3& playerPos, float dt)
{
	const XMFLOAT3 pos = gameObject_->GetPosition();

	// プレイヤーとの XZ 水平距離（の二乗）を計算。戻り値として呼び出し元（Enemy）に返す
	const float dx = pos.x - playerPos.x;
	const float dz = pos.z - playerPos.z;
	const float distSq = dx * dx + dz * dz;

	// 経路再計算タイマーを更新
	pathUpdateTimer_ += dt;

	// 初回または一定時間経過時に、新たな逃走先を計算して経路を更新
	if (pathUpdateTimer_ >= kPATH_UPDATE_INTERVAL)
	{
		pathUpdateTimer_ = 0.0f;
		const Cell fleeGoal = FindFleeTarget(pos, playerPos); // 最適な逃走先セルを決定
		UpdatePath(fleeGoal);                                 // そのセルまでの A* 経路を計算
	}

	XMFLOAT3 moveDir = CalculatePathMoveDir(0.5f); // NavGrid 経路から今フレームの移動方向を取得

	// --- フォールバック: 経路計算が失敗した場合 ---
	// 経路がない場合はプレイヤーと反対方向を移動目標とし、既存の障害物回避を試す
	if (currentPath_.empty())
	{
		if (distSq > 0.000001f)
		{
			// dx, dz は「自分 → プレイヤー」の逆ベクトル（自分 - プレイヤー）なのでそのまま逃走方向に使える
			const float invDist = 1.0f / std::sqrtf(distSq); // 正規化のための逆数
			moveDir = XMFLOAT3(dx * invDist, 0.0f, dz * invDist);

			// 経路がなくても、通常移動と同じ障害物回避・斜面制限・向き更新を適用する。
			MoveAndRotate(moveDir, kESCAPE_SPEED, dt);
		}
		return distSq; // 経路のない場合は直接逃走方向を使ったため、ここで戻る。
	}

	// 通常の経路追従：障害物回避・斜面制限・向き更新を全て含めて適用
	MoveAndRotate(moveDir, kESCAPE_SPEED, dt);
	return distSq;
}

// 内部ヘルパー: 経路計算

void EnemyNavigator::UpdatePath(const Cell& goalCell)
{
	currentPath_.clear();
	currentPathIndex_ = 0;
	// 負のインデックスは「無効セル」を意味する（FindFleeTarget が失敗したとき）
	if (goalCell.x < 0 || goalCell.z < 0) return;
	if (sandField_ == nullptr || sandField_->GetTerrain() == nullptr) return;

	TerrainData* terrain = sandField_->GetTerrain();
	const XMFLOAT3 pos = gameObject_->GetPosition();

	// 自分の現在位置をセル座標に変換
	const Cell startCell = NavGrid::WorldToCell(pos, terrain);

	// A* アルゴリズムで startCell から goalCell までの経路を計算
	// kNO_CLIMB_SLOPE_COS: 登れない急斜面の閾値、kNAV_DANGER_WEIGHT: 危険地帯の通行コスト重み
	currentPath_ = NavGrid::FindPath(startCell, goalCell, terrain, kNO_CLIMB_SLOPE_COS, 1.0f, kNAV_DANGER_WEIGHT);

	// path[0] は自分のいる出発セルなので、実際の移動開始は index = 1 から
	currentPathIndex_ = (currentPath_.size() >= 2) ? 1 : 0;
}

Cell EnemyNavigator::FindFleeTarget(const XMFLOAT3& myPos, const XMFLOAT3& playerPos)
{
	Cell invalid = { -1, -1 }; // 有効なセルが見つからなかった場合の「失敗値」
	if (sandField_ == nullptr || sandField_->GetTerrain() == nullptr) return invalid;

	TerrainData* terrain = sandField_->GetTerrain();

	// ワールド座標 → NavGrid のセル座標に変換
	const Cell myCell     = NavGrid::WorldToCell(myPos, terrain);
	const Cell playerCell = NavGrid::WorldToCell(playerPos, terrain);

	Cell  bestCell  = invalid;
	float bestScore = -1e10f; // 「負の無限大」から始めて最大スコアを更新していく

	// --- 現在の移動方向を取得（直進ボーナス用） ---
	XMFLOAT3 currentDir = { 0.0f, 0.0f, 0.0f };
	if (rb_)
	{
		XMFLOAT3 v = rb_->GetVelocity();
		float vlen = std::sqrtf(v.x * v.x + v.z * v.z);
		if (vlen > 0.1f)
		{
			currentDir = XMFLOAT3(v.x / vlen, 0.0f, v.z / vlen);
		}
	}

	// 360度を kFLEE_SAMPLE_COUNT 等分して、各方向に kFLEE_RADIUS セル離れた地点をサンプリング
	const float angleStep = XM_2PI / static_cast<float>(kFLEE_SAMPLE_COUNT);
	for (int i = 0; i < kFLEE_SAMPLE_COUNT; ++i)
	{
		const float angle = angleStep * i;

		// 自分のセルを中心に、半径 kFLEE_RADIUS 位置にサンプリングセルを配置
		const int cx = myCell.x + static_cast<int>(std::cosf(angle) * kFLEE_RADIUS);
		const int cz = myCell.z + static_cast<int>(std::sinf(angle) * kFLEE_RADIUS);

		// フィールド外のセルは対象外
		if (!terrain->IsCellInBounds(cx, cz)) continue;

		// 急斜面など、物理的に移動できないセルも除外
		if (!terrain->IsWalkable(cx, cz, kNO_CLIMB_SLOPE_COS, 1.0f)) continue;

		// 逃走先候補のスコアを計算する。

		// プレイヤーからの距離（セル単位、大きいほど「遠くて良い」→加点）
		const float pdx = static_cast<float>(cx - playerCell.x);
		const float pdz = static_cast<float>(cz - playerCell.z);
		const float playerDist = std::sqrtf(pdx * pdx + pdz * pdz);

		// セルの危険度（DangerMap の値、大きいほど「危険」→減点）
		const float danger = terrain->GetDanger(cx, cz);

		// 安定性ボーナス（前回の逃走目標の近くなら加点、ジグザグ移動の防止）
		float stabilityBonus = 0.0f;
		if (lastFleeTarget_.x != -1)
		{
			const float ldx = static_cast<float>(cx - lastFleeTarget_.x);
			const float ldz = static_cast<float>(cz - lastFleeTarget_.z);
			const float distToLast = std::sqrtf(ldx * ldx + ldz * ldz);
			// 5セル以内なら distance が小さいほど最大5点のボーナスを付与
			if (distToLast < 5.0f) stabilityBonus = (5.0f - distToLast) * 1.0f;
		}

		// 接近する候補を強く減点するが、候補からは除外しない
		const float curDx = static_cast<float>(myCell.x - playerCell.x);
		const float curDz = static_cast<float>(myCell.z - playerCell.z);
		const float currentDist = std::sqrtf(curDx * curDx + curDz * curDz);
		// 候補セルがプレイヤーに近づいている場合は大きなペナルティを与える
		const float approachPenalty = (playerDist < currentDist) ? -1000.0f : 0.0f;

		// 直進ボーナス（今の移動方向と同じなら加点、逆なら減点）
		float straightScore = 0.0f;
		if (currentDir.x != 0.0f || currentDir.z != 0.0f)
		{
			// 自分のセルからターゲットセルへの正規化方向を計算
			float tdx = static_cast<float>(cx - myCell.x);
			float tdz = static_cast<float>(cz - myCell.z);
			float tlen = std::sqrtf(tdx * tdx + tdz * tdz);
			if (tlen > 0.1f)
			{
				float dot = (tdx / tlen) * currentDir.x - (tdz / tlen) * currentDir.z;
				straightScore = dot * kFLEE_STRAIGHT_BONUS;
			}
		}

		// 総合スコア: 距離加点 - 危険減点 + 安定ボーナス + 接近ペナルティ + 直進ボーナス
		const float score = kFLEE_PLAYER_DIST_WEIGHT * playerDist
			- kFLEE_DANGER_WEIGHT * danger
			+ stabilityBonus
			+ approachPenalty
			+ straightScore;

		if (score > bestScore)
		{
			bestScore = score;
			bestCell  = { cx, cz };
		}
	}

	lastFleeTarget_ = bestCell; // 次フレームのジグザグ防止のために今回の選択を保存
	return bestCell;
}

// 内部ヘルパー: パス追従

float EnemyNavigator::UpdatePathTargetIndex(float reachDist)
{
	// 経路が空か最後まで到達していれば -1.0f（終了を示す特殊値）を返す
	if (currentPath_.empty() || currentPathIndex_ >= static_cast<int>(currentPath_.size())) return -1.0f;
	if (sandField_ == nullptr || sandField_->GetTerrain() == nullptr) return -1.0f;

	TerrainData* terrain = sandField_->GetTerrain();
	const XMFLOAT3 pos = gameObject_->GetPosition();

	// --- 逆走防止（スキップ処理）---
	// 物理移動のオーバーシュートや急なパス切り替えで、すでに先の方のセルが最近傍になっている場合、
	// インデックスを適切に進めることで無駄な折り返しを防ぐ
	float minDistSq  = 1e9f;
	int closestIdx   = currentPathIndex_;
	// 現在インデックスから5セル先までしか調べない（遠くまで調べると間違って飛びすぎることがある）
	int checkEnd = std::min(currentPathIndex_ + 5, static_cast<int>(currentPath_.size()));
	for (int i = currentPathIndex_; i < checkEnd; ++i)
	{
		const XMFLOAT3 p = NavGrid::CellToWorld(currentPath_[i], terrain);
		float distSq = (p.x - pos.x) * (p.x - pos.x) + (p.z - pos.z) * (p.z - pos.z);
		if (distSq < minDistSq) { minDistSq = distSq; closestIdx = i; }
	}
	// 最近傍セルが現在インデックスより先なら、一気にジャンプ（逆走防止）
	if (closestIdx > currentPathIndex_) currentPathIndex_ = closestIdx;

	if (currentPathIndex_ >= static_cast<int>(currentPath_.size())) return -1.0f;

	// --- 現在のターゲットセルまでの距離を計算 ---
	const XMFLOAT3 nextPos = NavGrid::CellToWorld(currentPath_[currentPathIndex_], terrain);
	const float ndx     = nextPos.x - pos.x;
	const float ndz     = nextPos.z - pos.z;
	const float ndistSq = ndx * ndx + ndz * ndz;

	bool  isLastCell        = (currentPathIndex_ == static_cast<int>(currentPath_.size()) - 1);
	// 中間セルは通過速度を上げるために到達判定を少し広め（reachDist * 1.8）にする
	float effectiveReachDist = isLastCell ? reachDist : (reachDist * 1.8f);

	// --- 最終目的地での停止処理 ---
	// 最終セルに近づいたら到達とみなし、移動方向をゼロにして後段の速度制御で減速する
	if (isLastCell && ndistSq < (reachDist * 1.5f) * (reachDist * 1.5f))
	{
		currentPathIndex_++;
		return -1.0f;
	}

	// 通常の到達判定：判定距離内に入ったら次のセルへインデックスを進める
	if (ndistSq < effectiveReachDist * effectiveReachDist)
	{
		++currentPathIndex_;
		if (currentPathIndex_ >= static_cast<int>(currentPath_.size())) return -1.0f;
		const XMFLOAT3 target = NavGrid::CellToWorld(currentPath_[currentPathIndex_], terrain);
		const float dx = target.x - pos.x;
		const float dz = target.z - pos.z;
		return dx * dx + dz * dz;
	}

	return ndistSq; // 現在のターゲットセルまでの距離の二乗を返す（ComputePathBlendDirection で使用）
}

XMFLOAT3 EnemyNavigator::ComputePathBlendDirection(float reachDist, float ndistSq)
{
	if (sandField_ == nullptr || sandField_->GetTerrain() == nullptr) return XMFLOAT3(0, 0, 0);
	TerrainData* terrain = sandField_->GetTerrain();
	const XMFLOAT3 pos = gameObject_->GetPosition();

	// 現在のターゲットセルへの方向ベクトルを計算
	const XMFLOAT3 nextPos = NavGrid::CellToWorld(currentPath_[currentPathIndex_], terrain);
	const float ndx = nextPos.x - pos.x;
	const float ndz = nextPos.z - pos.z;
	// 1 / sqrt（距離の二乗）= 1 / 距離 → 正規化の逆数
	const float invLen = 1.0f / std::sqrtf(ndistSq);
	XMFLOAT3 moveDir(ndx * invLen, 0.0f, ndz * invLen); // 「次のセル」への正規化方向

	bool  isLastCell        = (currentPathIndex_ == static_cast<int>(currentPath_.size()) - 1);
	float effectiveReachDist = isLastCell ? reachDist : (reachDist * 1.8f);

	// --- 2つ先のセルとのブレンド（コーナー補間）---
	// 「次のセル方向」と「2つ先のセル方向」を補間することで、直角の曲がり角でも
	// 滑らかな曲線を描いて移動できるようにする
	if (!isLastCell && currentPathIndex_ + 1 < static_cast<int>(currentPath_.size()))
	{
		const XMFLOAT3 nextNextPos = NavGrid::CellToWorld(currentPath_[currentPathIndex_ + 1], terrain);
		float nndx    = nextNextPos.x - pos.x;
		float nndz    = nextNextPos.z - pos.z;
		float nndistSq = nndx * nndx + nndz * nndz;

		if (nndistSq > 0.01f)
		{
			float nnInvLen = 1.0f / std::sqrtf(nndistSq);
			XMFLOAT3 nextNextDir(nndx * nnInvLen, 0.0f, nndz * nnInvLen); // 「2つ先のセル」への正規化方向

			// 現在のターゲットセルに近いほどブレンド比率を上げる（もうすぐ曲がるから先を向く）
			// distFactor: 0.0（遠い）〜 1.0（すぐそこ）の数値
			float distFactor  = std::max(0.0f, 1.0f - (std::sqrtf(ndistSq) / (effectiveReachDist * 2.0f)));
			float blendWeight = distFactor * 0.6f; // 最大60% を次の方向にブレンド

			// (1 - weight) * 現在方向 + weight * 2つ先方向 = 加重平均で補間
			moveDir.x = moveDir.x * (1.0f - blendWeight) + nextNextDir.x * blendWeight;
			moveDir.z = moveDir.z * (1.0f - blendWeight) + nextNextDir.z * blendWeight;

			// ブレンド後は長さが1でなくなるので再正規化する
			float finalSq = moveDir.x * moveDir.x + moveDir.z * moveDir.z;
			if (finalSq > 0.01f)
			{
				float finalInv = 1.0f / std::sqrtf(finalSq);
				moveDir.x *= finalInv;
				moveDir.z *= finalInv;
			}
		}
	}
	return moveDir;
}

XMFLOAT3 EnemyNavigator::CalculatePathMoveDir(float reachDist)
{
	XMFLOAT3 moveDir(0.0f, 0.0f, 0.0f); // デフォルトは「停止」方向
	if (sandField_ == nullptr || sandField_->GetTerrain() == nullptr) return moveDir;

	// インデックス更新：すでに到達しているセルはスキップし現在の目標セルへ
	float ndistSq = UpdatePathTargetIndex(reachDist);
	if (ndistSq < 0.0f) return moveDir; // 負の値なら経路終端としてゼロベクトルを返し、後段の速度制御で減速する

	// 方向計算：目標セルへの直線 + 2つ先のセルへのブレンドで滑らかな曲線を生成
	if (ndistSq > 0.01f) moveDir = ComputePathBlendDirection(reachDist, ndistSq);

	return moveDir;
}

// 内部ヘルパー: 障害物回避

XMFLOAT3 EnemyNavigator::ApplyObstacleAvoidanceXZ(const XMFLOAT3& desiredDirXZ, float speed, float dt)
{
	(void)dt; // dt は現在未使用（将来の時間依存ロジック拡張のために持たせている）

	if (!kAVOID_ENABLED) return desiredDirXZ; // フラグがOFFなら何もしない

	Scene* scene = Manager::GetScene();
	if (scene == nullptr) return desiredDirXZ;

	// 前進方向（正規化済み）を取得。ゼロベクトルなら静止中なので回避不要
	const XMFLOAT3 fwd = NormalizeXZ(desiredDirXZ);
	if (fwd.x == 0.0f && fwd.z == 0.0f) return desiredDirXZ;

	// コライダのサイズから回避用半径を取得（自分の「太さ」分だけレイを長くする）
	float radius = 0.5f;
	if (auto* b = gameObject_->GetComponent<BoxCollider>())
	{
		const XMFLOAT3 hs = b->GetHalfSize();
		radius = std::max({ hs.x, hs.z }); // XZ の大きい方を使用
	}

	// lookDist: 「速度 × 先読み時間 + 回避用半径」と「最短距離」の大きい方
	// = 速度が速いほど先を見る（高速移動時の検出精度を高める）
	const float lookDist = std::max(kAVOID_MIN_DISTANCE, speed * kAVOID_LOOK_AHEAD_TIME + radius);
	const float sideRad  = XMConvertToRadians(kAVOID_SIDE_ANGLE_DEG);

	// 3方向（正面・左斜め・右斜め）にレイを飛ばして壁を検出する
	const XMFLOAT3 dirs[3]   = { fwd, RotateY_XZ(fwd, sideRad), RotateY_XZ(fwd, -sideRad) };
	const float    weights[3] = { 1.0f, 0.75f, 0.75f }; // 正面のレイが最も強く回避に影響する

	const XMFLOAT3 pos = gameObject_->GetPosition();
	Ray ray{};
	ray.origin = XMFLOAT3(pos.x, pos.y + kAVOID_RAY_HEIGHT, pos.z); // 足元より少し上から発射

	// push: 壁法線ベクトルの重み付き合計（複数の壁があれば合成されて避ける量が増える）
	XMFLOAT3 push(0.0f, 0.0f, 0.0f);
	for (int i = 0; i < 3; ++i)
	{
		ray.dir = dirs[i];
		RaycastHit hit{};
		// 物理的にすり抜けられる猿を除外し、その奥にある壁も検出する。
		if (scene->Raycast(ray, lookDist, hit, gameObject_, CollisionType::EnemyBody))
		{
			// hit した面の法線の Y 成分が大きければ「床」なので無視（垂直な壁だけ反応させる）
			if (hit.normal.y > kAVOID_WALL_NORMAL_Y_MAX) continue;

			XMFLOAT3 n = NormalizeXZ(hit.normal); // 壁の法線を XZ に投影
			if (n.x == 0.0f && n.z == 0.0f) continue;

			// 近いほど強く押される（t が 0 に近いほど push の重みが大きくなる）
			const float t = std::clamp(hit.distance / lookDist, 0.0f, 1.0f);
			const float w = (1.0f - t) * weights[i];
			push.x += n.x * w;
			push.z += n.z * w;
		}
	}

	// push が小さすぎる場合は回避不要
	const float pushLenSq = push.x * push.x + push.z * push.z;
	if (pushLenSq < 1e-8f) return desiredDirXZ;

	// 前進方向 + 壁から押し出す力 = 回避済みの新しい方向（正規化して長さを1に戻す）
	XMFLOAT3 out = XMFLOAT3(fwd.x + push.x * kAVOID_STRENGTH, 0.0f, fwd.z + push.z * kAVOID_STRENGTH);
	return NormalizeXZ(out);
}

// 内部ヘルパー: 移動適用（障害物回避 + 斜面制限 + 向き更新の一括処理）

void EnemyNavigator::MoveAndRotate(const XMFLOAT3& moveDir, float speed, float dt)
{
	// 障害物回避：レイキャストで壁を検出し、当たらないように方向を修正
	XMFLOAT3 finalDir = ApplyObstacleAvoidanceXZ(moveDir, speed, dt);

	// 斜面制限：急坂では減速・停止させ、RigidBody の XZ 速度を更新
	ApplySlopeLimitAndMove(finalDir, speed, dt);

	// 向き更新：移動方向に GameObject を向ける（atan2 で YAW 角を計算）
	if (std::abs(finalDir.x) > 0.0001f || std::abs(finalDir.z) > 0.0001f)
	{
		// atan2(x, z) で、Monkey FBX の正面（+Z）を移動方向へ向ける。
		float yaw = std::atan2(finalDir.x, finalDir.z);
		gameObject_->SetRotation(XMFLOAT3(0.0f, yaw, 0.0f));
	}
}

// 内部ヘルパー: 物理速度制御

void EnemyNavigator::SetVelocityXZ(float x, float z)
{
	if (rb_ == nullptr) return;
	XMFLOAT3 v = rb_->GetVelocity();
	v.x = x; v.z = z; // Y（重力方向）はそのまま維持して水平速度だけ上書き
	rb_->SetVelocity(v);
}

void EnemyNavigator::MoveTowardsVelocityXZ(float targetX, float targetZ, float dt, float accel)
{
	if (rb_ == nullptr) return;
	XMFLOAT3 v = rb_->GetVelocity();
	// 現在速度から目標速度へ accel * dt（= このフレームで加速できる最大量）だけ近づける
	// → 急な速度変化を防いで慣性のある滑らかな加速/減速を実現する
	v.x = MoveTowardsFloat(v.x, targetX, accel * dt);
	v.z = MoveTowardsFloat(v.z, targetZ, accel * dt);
	rb_->SetVelocity(v);
}

// 内部ヘルパー: 斜面処理

void EnemyNavigator::ApplySlopeGravity(const XMFLOAT3& groundNormal, float slopeMag, float dt)
{
	if (rb_ == nullptr || slopeMag <= 0.05f) return; // 平坦に近い地形は無視

	// 法線のXZ成分にY成分を掛けた値を、滑り用の加速度として使う。
	// Physicsの重力値は使わず、強さはkSLOPE_GRAVITY_SCALEで調整する。
	XMFLOAT3 gParallelXZ(groundNormal.x * groundNormal.y, 0.0f, groundNormal.z * groundNormal.y);
	XMFLOAT3 v = rb_->GetVelocity();
	v.x += gParallelXZ.x * dt * kSLOPE_GRAVITY_SCALE;
	v.z += gParallelXZ.z * dt * kSLOPE_GRAVITY_SCALE;
	rb_->SetVelocity(v);
}

float EnemyNavigator::CalcSpeedScaleOnSlope(const XMFLOAT3& groundNormal, float slopeMag, const XMFLOAT3& moveDir, float slopeCos, float& outUphillAmount)
{
	outUphillAmount = 0.0f;
	float speedScale = 1.0f;

	// 重力ベクトルから「坂の下り方向（XZ水平成分）」を求める
	// 重力ベクトルを地面法線の方向に投影し、その残余（平行成分）が坂の下り方向
	const XMFLOAT3 g = Physics::Instance().GetGravity();
	const float dotGN = g.x * groundNormal.x + g.y * groundNormal.y + g.z * groundNormal.z; // 重力 ⋅ 法線
	XMFLOAT3 gParallelXZ = XMFLOAT3(
		g.x - groundNormal.x * dotGN,  // 法線方向成分を除いた残余 = 地面に平行な重力成分
		0.0f,
		g.z - groundNormal.z * dotGN
	);

	const float glen = std::sqrt(gParallelXZ.x * gParallelXZ.x + gParallelXZ.z * gParallelXZ.z);
	if (glen > 1e-4f)
	{
		const float inv = 1.0f / glen;
		XMFLOAT3 slopeDownDir(gParallelXZ.x * inv, 0.0f, gParallelXZ.z * inv); // 坂下方向の単位ベクトル

		// 移動方向と坂下方向の内積：
		//   正（同じ方向）→ 坂を下っている（out変数は負値になる）
		//   負（逆方向）  → 坂を上っている（out 変数は正値になる）
		const float slopeDirDot = slopeDownDir.x * moveDir.x + slopeDownDir.z * moveDir.z;
		outUphillAmount = -slopeDirDot; // 上向きなら正の値
	}

	if (slopeCos < kNO_CLIMB_SLOPE_COS && outUphillAmount > 1e-4f)
	{
		// 急斜面を上ろうとする入力の目標速度を0にする。実際の速度は後段で減速する。
		speedScale = 0.0f;
	}
	else if (outUphillAmount > 1e-4f)
	{
		// 緩やかな上り坂では slopeMag（傾斜の急さ）と uphillAmount（どれだけ真っ直ぐ上るか）に応じて減速
		speedScale = std::clamp(1.0f - kUPHILL_SLOW_FACTOR * slopeMag * outUphillAmount, 0.0f, 1.0f);
	}
	// それ以外（下り坂・平坦）は減速なし（speedScale = 1.0f のまま）

	return speedScale;
}

void EnemyNavigator::ApplySlopeLimitAndMove(const XMFLOAT3& moveDirXZ, float baseSpeed, float dt)
{
	if (rb_ == nullptr) return;

	// 移動ベクトルを XZ 平面に制限（Y成分は物理に任せるので0にする）
	XMFLOAT3 dir = moveDirXZ;
	dir.y = 0.0f;
	const float dirLenSq = dir.x * dir.x + dir.z * dir.z;

	// 移動指示がない（ほぼゼロベクトル）場合は徐々に減速して停止させる
	if (dirLenSq < 1e-6f)
	{
		MoveTowardsVelocityXZ(0.0f, 0.0f, dt, kGROUND_DECEL);
		return;
	}

	// 進行方向の正規化単位ベクトル f を作成
	const float invDirLen = 1.0f / std::sqrt(dirLenSq);
	const XMFLOAT3 f{ dir.x * invDirLen, 0.0f, dir.z * invDirLen };

	// 足元の地形情報（法線・高さ・傾斜）を取得
	GroundInfo ground{};
	const XMFLOAT3 pos = gameObject_->GetPosition();
	if (sandField_) ground = sandField_->SampleGround(pos);

	// 「足元 Y 座標」が地面の高さに近ければ接地していると判定
	const float bottomY = pos.y + rb_->GetGroundOffset(); // GetGroundOffset は足元オフセット（通常は負値）
	const bool onGround = (sandField_ && ground.valid) ? (bottomY <= ground.height + 0.05f) : false;

	float speedScale = 1.0f; // 速度の乗数（0.0 = 完全停止、1.0 = フル速度）
	bool  isBlocked  = false; // 急斜面で詰まっているフラグ

	if (onGround)
	{
		// slopeCos: 地面法線と上方向(0,1,0)の内積 = 傾斜の余弦（1.0 = 平坦、0 = 垂直壁）
		const float c = std::clamp(ground.slopeCos, -1.0f, 1.0f);
		// slopeMag: 傾きの大きさ（sinθ に相当、0 = 平坦、1 = 垂直）
		float slopeMag = std::sqrt(std::max(0.0f, 1.0f - c * c));

		// 法線から求めた加速度で斜面を滑らせる
		ApplySlopeGravity(ground.normal, slopeMag, dt);

		// 速度スケールと「登れない壁」の判定
		float uphillAmount = 0.0f;
		speedScale = CalcSpeedScaleOnSlope(ground.normal, slopeMag, f, ground.slopeCos, uphillAmount);
		if (speedScale == 0.0f) isBlocked = true; // 急斜面を登ろうとして壁判定
	}

	if (isBlocked)
	{
		// 急坂の前でスリップしないように、強い減速で素早く速度を殺す
		XMFLOAT3 v = rb_->GetVelocity();
		const float currentSpeedXZ = std::sqrt(v.x * v.x + v.z * v.z);
		if (currentSpeedXZ > 0.01f)
		{
			const float decelAmount = kGROUND_DECEL * 3.0f * dt; // 通常の3倍速で制動
			if (decelAmount >= currentSpeedXZ)
			{
				v.x = 0.0f; v.z = 0.0f; // 止まりきる場合は即ゼロ
			}
			else
			{
				// 速度の向きを維持したまま大きさだけ縮小する
				const float scale = (currentSpeedXZ - decelAmount) / currentSpeedXZ;
				v.x *= scale; v.z *= scale;
			}
			rb_->SetVelocity(v);
		}
	}
	else
	{
		// 通常移動: 目標速度 = 進行方向 × baseSpeed × 斜面減速係数 へ向けて加速
		MoveTowardsVelocityXZ(f.x * baseSpeed * speedScale, f.z * baseSpeed * speedScale, dt, kGROUND_ACCEL);
	}
}
