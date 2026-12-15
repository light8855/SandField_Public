#include "TerrainData.h"
#include "../Physics/SurfaceDatabase.h"
#include "../Physics/Physics.h"
#include <cmath>
#include <algorithm>

void TerrainData::Init(int wide, int height, float cellSize)
{
	wide_ = wide;
	height_ = height;
	cell_ = cellSize;

	// グリッドの総セル数を計算
	const int totalCells = wide * height;

	// 各バッファをリサイズし、デフォルト値で初期化
	// 高さ: 全て7.5f（仮の高さ、後で上書きされることを想定）
	heights_.assign(totalCells, 7.5f);
	
	// ナビゲーションデータ: 全て「歩行可能(true)」で初期化
	navCells_.assign(totalCells, NavCell{});
	
	// 危険度マップ: 全て「安全(0.0f)」で初期化
	dangerMap_.assign(totalCells, 0.0f);

	// 障害物専用危険度マップ: 全て「安全(0.0f)」で初期化
	obstacleDangerMap_.assign(totalCells, 0.0f);
	
	// 動的危険度マップ
	dynamicDangerMap_.assign(totalCells, 0.0f);
}

void TerrainData::Uninit()
{
	heights_.clear();
	navCells_.clear();
	dangerMap_.clear();
	obstacleDangerMap_.clear();
	dynamicDangerMap_.clear();
}

void TerrainData::ClearObstacleDanger()
{
	// 全セルを 0.0f（安全）に戻す
	obstacleDangerMap_.assign(obstacleDangerMap_.size(), 0.0f);
}

void TerrainData::ClearDynamicDanger()
{
	// 毎フレームリセットされる動的危険度をクリア
	dynamicDangerMap_.assign(dynamicDangerMap_.size(), 0.0f);
}

int TerrainData::WorldToCellX(float worldX) const
{
	// (wide_ - 1) * 0.5f は高さサンプル配列の中央インデックス
	return static_cast<int>(std::floor(worldX / cell_ + (wide_ - 1) * 0.5f));
}

int TerrainData::WorldToCellZ(float worldZ) const
{
	return static_cast<int>(std::floor(-worldZ / cell_ + (height_ - 1) * 0.5f));
}

float TerrainData::CellToWorldX(int cellX) const
{
	return (cellX - (wide_ - 1) * 0.5f) * cell_;
}

float TerrainData::CellToWorldZ(int cellZ) const
{
	// WorldToCellZの逆変換（マイナス符号に注意）
	return -(cellZ - (height_ - 1) * 0.5f) * cell_;
}

bool TerrainData::IsCellInBounds(int cellX, int cellZ) const
{
	return (cellX >= 0 && cellX < wide_ && cellZ >= 0 && cellZ < height_);
}

float TerrainData::GetHeight(int cellX, int cellZ) const
{
	if (!IsCellInBounds(cellX, cellZ))
	{
		return 0.0f; // 範囲外は高さ0とする
	}
	return heights_[Idx(cellX, cellZ)];
}

void TerrainData::SetHeight(int cellX, int cellZ, float height)
{
	if (!IsCellInBounds(cellX, cellZ))
	{
		return;
	}
	heights_[Idx(cellX, cellZ)] = height;
}

GroundInfo TerrainData::SampleGround(XMFLOAT3 worldPos) const
{
	GroundInfo info{};

	// どのセルに含まれるか計算
	const int cellX = WorldToCellX(worldPos.x);
	const int cellZ = WorldToCellZ(worldPos.z);

	// 範囲外チェック
	const bool isOutOfBounds = !IsCellInBounds(cellX, cellZ);
	info.valid = !isOutOfBounds;

	if (isOutOfBounds)
	{
		// 範囲外なら高さ0と水平面の上向き法線を返す
		info.height = 0.0f;
		info.normal = XMFLOAT3(0.0f, 1.0f, 0.0f);
		info.slopeCos = 1.0f;
		return info;
	}

	// 補間のため、基準となる左上のセルインデックスを決定
	// 配列の端を超えないようにclampする（width-2まで）
	const int x = std::clamp(cellX, 0, wide_ - 2);
	const int z = std::clamp(cellZ, 0, height_ - 2);

	// 周囲4点の高さを取得
	const float h00 = heights_[Idx(x, z)];         // 左上
	const float h10 = heights_[Idx(x + 1, z)];     // 右上
	const float h01 = heights_[Idx(x, z + 1)];     // 左下
	const float h11 = heights_[Idx(x + 1, z + 1)]; // 右下

	// セル内での相対位置（0.0～1.0）を計算
	// tx, tz は補間の重み係数となる
	const float gx = worldPos.x / cell_ + (wide_ - 1) * 0.5f;
	const float gz = -worldPos.z / cell_ + (height_ - 1) * 0.5f;
	const float tx = std::clamp(gx - x, 0.0f, 1.0f);
	const float tz = std::clamp(gz - z, 0.0f, 1.0f);

	// バイリニア補間（二次元的な線形補間）
	// まずX方向（横）に2本補間し、その結果をZ方向（縦）に補間する
	const float h0 = h00 + (h10 - h00) * tx; // 上辺の補間点
	const float h1 = h01 + (h11 - h01) * tx; // 下辺の補間点
	info.height = h0 + (h1 - h0) * tz;       // 最終的な高さ

	// 法線計算（セル単位での概算）
	// 処理負荷軽減と安定性の確保のため、セルごとの法線を近似値として使用する
	info.normal = CalculateNormal(cellX, cellZ);
	
	// 傾斜の強さ（Y成分＝cosθ）を計算
	// 1.0なら水平、0.0なら垂直の壁
	info.slopeCos = std::clamp(info.normal.y, -1.0f, 1.0f);

	// 素材タイプ（暫定：Sand固定）
	info.surface = SurfaceDatabase::GetParams(SurfaceType::Sand);

	return info;
}

bool TerrainData::IsWalkable(int cellX, int cellZ, float maxSlope, float maxStep) const
{
	if (!IsCellInBounds(cellX, cellZ))
	{
		return false;
	}

	// 法線を計算して傾斜判定
	const XMFLOAT3 normal = CalculateNormal(cellX, cellZ);
	// Y成分が maxSlope（cos制限値）より小さい＝角度が急であるため移動不可
	if (normal.y < maxSlope)
	{
		return false;
	}

	// 障害物が配置されているマスは絶対に歩行不可
	if (obstacleDangerMap_[Idx(cellX, cellZ)] > 0.0f)
	{
		return false;
	}

	// 段差判定
	// 上下左右の4方向の隣接セルとの高さの差をチェック
	const float h = heights_[Idx(cellX, cellZ)];
	const int dirs[4][2] = { {1, 0}, {-1, 0}, {0, 1}, {0, -1} };

	for (int i = 0; i < 4; ++i)
	{
		const int nx = cellX + dirs[i][0];
		const int nz = cellZ + dirs[i][1];

		if (IsCellInBounds(nx, nz))
		{
			const float nh = heights_[Idx(nx, nz)];
			// 高低差の絶対値が許容値(maxStep)を超えていたら移動不可
			if (std::abs(h - nh) > maxStep)
			{
				return false;
			}
		}
	}

	// 最後に、傾斜による歩行可否フラグを確認
	// （障害物の有無は上の障害物専用マップで判定する）
	return navCells_[Idx(cellX, cellZ)].walkable;
}

void TerrainData::UpdateNavigation(float maxSlope)
{
	for (int z = 0; z < height_; ++z)
	{
		for (int x = 0; x < wide_; ++x)
		{
			// 各セルの法線を計算し、傾斜が緩やか（normal.y >= maxSlope）なら歩行可能とする
			const XMFLOAT3 normal = CalculateNormal(x, z);
			navCells_[Idx(x, z)].walkable = (normal.y >= maxSlope);
		}
	}
}

XMFLOAT3 TerrainData::CalculateNormal(int cellX, int cellZ) const
{
	// 範囲外や端のセルは計算できないため、真上(0,1,0)を返す
	if (cellX <= 0 || cellX >= wide_ - 1 || cellZ <= 0 || cellZ >= height_ - 1)
	{
		return XMFLOAT3(0.0f, 1.0f, 0.0f);
	}

	// 中心差分のためのオフセット定数など
	// （座標変換式の一部を展開している）
	const float fx = (wide_ - 1) * 0.5f;
	const float fz = (height_ - 1) * 0.5f;

	// 上下左右のセルの高さを取得
	const float hL = heights_[Idx(cellX - 1, cellZ)]; // 左
	const float hR = heights_[Idx(cellX + 1, cellZ)]; // 右
	const float hD = heights_[Idx(cellX, cellZ - 1)]; // 下（手前）
	const float hU = heights_[Idx(cellX, cellZ + 1)]; // 上（奥）

	// 各隣接点のワールド座標を計算
	const float xL = (cellX - 1 - fx) * cell_;
	const float xR = (cellX + 1 - fx) * cell_;
	const float zD = -(cellZ - 1 - fz) * cell_;
	const float zU = -(cellZ + 1 - fz) * cell_;

	// X軸方向の接線ベクトル (右 - 左)
	XMFLOAT3 vx{ xR - xL, hR - hL, 0.0f };
	// Z軸方向の接線ベクトル (下 - 上) ※Z軸の向きに注意
	XMFLOAT3 vz{ 0.0f, hD - hU, zD - zU };

	// 2つの接線の外積を計算することで、その面に垂直なベクトル（法線）を得る
	XMFLOAT3 n{
		vz.y * vx.z - vz.z * vx.y,
		vz.z * vx.x - vz.x * vx.z,
		vz.x * vx.y - vz.y * vx.x
	};

	// 正規化（長さを1にする）
	const float len = std::sqrt(n.x * n.x + n.y * n.y + n.z * n.z);
	if (len > 1e-6f)
	{
		n.x /= len;
		n.y /= len;
		n.z /= len;
	}
	else
	{
		// 長さが0に近い（計算不能）場合は真上とする
		n = XMFLOAT3(0.0f, 1.0f, 0.0f);
	}

	return n;
}

float TerrainData::GetDanger(int cellX, int cellZ) const
{
	if (!IsCellInBounds(cellX, cellZ))
	{
		return 1.0f; // 範囲外は最大危険度
	}
	const int idx = Idx(cellX, cellZ);
	// 地形、障害物、動的（プレイヤー等）の各危険度の中から最大値を採用
	return std::max({ dangerMap_[idx], obstacleDangerMap_[idx], dynamicDangerMap_[idx] });
}

float TerrainData::CalcDangerForCell(int cellX, int cellZ, float maxSlope) const
{
	if (!IsCellInBounds(cellX, cellZ))
	{
		return 1.0f;
	}

	// 自身の傾斜チェック
	// そもそも自分が立っていられない場所なら危険度は最大(1.0)
	const XMFLOAT3 normal = CalculateNormal(cellX, cellZ);
	if (normal.y < maxSlope)
	{
		return 1.0f;
	}

	// 崖縁判定
	// 上下左右の4方向を調べ、範囲外または傾斜条件を満たさない隣接セルを数える
	const int dirs[4][2] = { {1, 0}, {-1, 0}, {0, 1}, {0, -1} };
	int blockedCount = 0; // 範囲外または傾斜条件を満たさない隣接セルの数
	int checkedCount = 0; // チェックした方向の数

	for (int i = 0; i < 4; ++i)
	{
		const int nx = cellX + dirs[i][0];
		const int nz = cellZ + dirs[i][1];

		if (!IsCellInBounds(nx, nz))
		{
			// 範囲外の隣接セルを数える
			blockedCount++;
			checkedCount++;
			continue;
		}

		checkedCount++;
		// 隣のセルの法線をチェック
		const XMFLOAT3 nNormal = CalculateNormal(nx, nz);
		// 隣接セルが傾斜条件を満たさなければ数える
		if (nNormal.y < maxSlope)
		{
			blockedCount++;
		}
	}

	// 崖縁危険度 = (範囲外または傾斜条件を満たさない隣接セル数 / チェックしたセル数)
	// 例：4方向中2方向が範囲外または傾斜条件を満たさなければ 0.5
	const float edgeDanger = (checkedCount > 0) ? static_cast<float>(blockedCount) / checkedCount : 0.0f;

	// 傾斜による危険度（gradual slope danger）
	// 「移動不可ではないが、結構急な坂」も少し危険とみなす
	// normal.y (slopeCos) が 1.0 に近いほど平ら（安全）、maxSlopeに近いほど危険
	const float slopeCos = std::clamp(normal.y, 0.0f, 1.0f);
	float slopeDanger = 0.0f;
	
	if (slopeCos < 1.0f && maxSlope < 1.0f)
	{
		// maxSlope ～ 1.0 の範囲を 1.0 ～ 0.0 に正規化してマッピング
		const float range = 1.0f - maxSlope;
		if (range > 1e-4f)
		{
			slopeDanger = 1.0f - (slopeCos - maxSlope) / range;
			// 値を0～1にクランプ
			slopeDanger = std::clamp(slopeDanger, 0.0f, 1.0f);
		}
	}

	// 最終的な危険度を合成
	// 崖縁危険度を重視(70%)しつつ、傾斜危険度も加味(30%)する
	return std::clamp(edgeDanger * 0.7f + slopeDanger * 0.3f, 0.0f, 1.0f);
}

void TerrainData::UpdateDangerMap(float maxSlope)
{
	const int total = wide_ * height_;
	// サイズが変わっていればリサイズ（通常は起きない）
	if (static_cast<int>(dangerMap_.size()) != total)
	{
		dangerMap_.assign(total, 0.0f);
	}

	// 全セルについて危険度を計算して格納
	for (int z = 0; z < height_; ++z)
	{
		for (int x = 0; x < wide_; ++x)
		{
			dangerMap_[Idx(x, z)] = CalcDangerForCell(x, z, maxSlope);
		}
	}
}

void TerrainData::UpdateDangerMapPartial(int cx, int cz, int radius, float maxSlope)
{
	// 更新範囲を決定（配列外にはみ出さないようにclamp）
	const int xMin = std::max(0, cx - radius);
	const int xMax = std::min(wide_ - 1, cx + radius);
	const int zMin = std::max(0, cz - radius);
	const int zMax = std::min(height_ - 1, cz + radius);

	// 範囲内のみループして再計算
	for (int z = zMin; z <= zMax; ++z)
	{
		for (int x = xMin; x <= xMax; ++x)
		{
			dangerMap_[Idx(x, z)] = CalcDangerForCell(x, z, maxSlope);
		}
	}
}

void TerrainData::AddDynamicDangerCircle(const XMFLOAT3& pos, float radius, float dangerValue)
{
	// ワールド中心座標からセル座標へ変換
	int cx = WorldToCellX(pos.x);
	int cz = WorldToCellZ(pos.z);

	// 半径をセル数に変換
	int r = static_cast<int>(std::ceil(radius / cell_));

	// 範囲をクランプ
	int x0 = std::clamp(cx - r, 0, wide_ - 1);
	int x1 = std::clamp(cx + r, 0, wide_ - 1);
	int z0 = std::clamp(cz - r, 0, height_ - 1);
	int z1 = std::clamp(cz + r, 0, height_ - 1);

	float radiusSq = radius * radius;

	for (int z = z0; z <= z1; ++z)
	{
		for (int x = x0; x <= x1; ++x)
		{
			// セルの中心のワールド座標を取得
			XMFLOAT3 cellPos = { CellToWorldX(x), 0.0f, CellToWorldZ(z) };
			float dx = cellPos.x - pos.x;
			float dz = cellPos.z - pos.z;
			float distSq = dx * dx + dz * dz;

			if (distSq <= radiusSq)
			{
				float dist = std::sqrt(distSq);
				// 中心ほど 1.0 に近く、外側(radius)へ行くほど 0.0 に近づく係数
				float factor = 1.0f - (dist / radius);
				// 勾配を付けるために係数を適用
				float finalDanger = dangerValue * factor;

				int idx = Idx(x, z);
				dynamicDangerMap_[idx] = std::max(dynamicDangerMap_[idx], finalDanger);
			}
		}
	}
}

void TerrainData::AddDangerRect(const XMFLOAT3& center, const XMFLOAT3& halfSize, float dangerValue)
{
	// AABB（最小点、最大点）からグリッド上のセル範囲を求める
	float minX = center.x - halfSize.x;
	float maxX = center.x + halfSize.x;
	float minZ = center.z - halfSize.z;
	float maxZ = center.z + halfSize.z;

	// ワールド座標からセル座標へ変換
	int x0 = WorldToCellX(minX);
	int x1 = WorldToCellX(maxX);
	int z0 = WorldToCellZ(minZ);
	int z1 = WorldToCellZ(maxZ);

	// 大小関係を整理（念のため）
	if (x0 > x1) std::swap(x0, x1);
	if (z0 > z1) std::swap(z0, z1);

	// 少し広めに判定するためのマージン（完全に重なっていなくても隣接していれば危険とする等）
	int margin = 1;

	// グリッド範囲内に収める
	x0 = std::clamp(x0 - margin, 0, wide_ - 1);
	x1 = std::clamp(x1 + margin, 0, wide_ - 1);
	z0 = std::clamp(z0 - margin, 0, height_ - 1);
	z1 = std::clamp(z1 + margin, 0, height_ - 1);

	// 該当範囲をループ
	for (int z = z0; z <= z1; ++z)
	{
		for (int x = x0; x <= x1; ++x)
		{
			// 障害物専用マップに書き込む（地形変形でリセットされない）
			// std::maxで既存の危険度と指定値の大きい方を保持する
			obstacleDangerMap_[Idx(x, z)] = std::max(obstacleDangerMap_[Idx(x, z)], dangerValue);
		}
	}
}

void TerrainData::AddDangerInAABB(const XMFLOAT3& minPos, const XMFLOAT3& maxPos, float dangerValue)
{
	// ワールド座標からセル座標へ変換
	int x0 = WorldToCellX(minPos.x);
	int x1 = WorldToCellX(maxPos.x);
	int z0 = WorldToCellZ(minPos.z);
	int z1 = WorldToCellZ(maxPos.z);

	// 大小関係整理
	if (x0 > x1) std::swap(x0, x1);
	if (z0 > z1) std::swap(z0, z1);

	// グリッド範囲内クランプ
	x0 = std::clamp(x0, 0, wide_ - 1);
	x1 = std::clamp(x1, 0, wide_ - 1);
	z0 = std::clamp(z0, 0, height_ - 1);
	z1 = std::clamp(z1, 0, height_ - 1);

	// キャラクターの身長（目安：2.0m）
	// 地面の高さ(groundY)から、この高さまでの空間を「通行エリア」とみなす
	const float charHeight = 2.0f;
	// 床の厚みや砂の傾斜誤差を吸収するためのマージン（これより低い/薄いものは無視する）
	const float epsilon = 0.25f;

	for (int z = z0; z <= z1; ++z)
	{
		for (int x = x0; x <= x1; ++x)
		{
			// その場所の地面の高さ
			float groundY = heights_[Idx(x, z)];

			// キャラクターが存在する高さ範囲（足元～頭上）
			float charMinY = groundY;
			float charMaxY = groundY + charHeight;

			// AABBとの交差判定 (Y軸のみ)
			// オブジェクトの上面(maxPos.y)が、地面(groundY)よりも epsilon 以上高いこと（＝ただの床ではない）
			// オブジェクトの底面(minPos.y)が、キャラクターの頭上(charMaxY)よりも低いこと（＝空中浮遊していて下をくぐれるものではない）
			bool intersectY = (maxPos.y > groundY + epsilon) && (minPos.y < charMaxY);

			if (intersectY)
			{
				// 障害物専用マップに書き込む（地形変形でリセットされない）
				obstacleDangerMap_[Idx(x, z)] = std::max(obstacleDangerMap_[Idx(x, z)], dangerValue);
			}
		}
	}
}
