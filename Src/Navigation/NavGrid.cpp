#include "NavGrid.h"
#include <queue>
#include <unordered_map>
#include <cmath>
#include <algorithm>

namespace
{
	struct AStarNode
	{
		Cell cell;           // セル座標
		float g = 0.0f;      // スタートからの実コスト（移動コストの合計）
		float h = 0.0f;      // ゴールまでの推定コスト（ヒューリスティック）
		float f = 0.0f;      // 総コスト (f = g + h)。探索の優先度決定に使う
		Cell parent = { -1, -1 }; // 親セル（どこから来たか）。経路復元に使用する
		bool closed = false; // 探索済みフラグ。Closedリスト代わりに使う
		
		// priority_queueの先頭に最小f値のノードを置く。
		bool operator>(const AStarNode& other) const
		{
			return f > other.f;
		}
	};

	struct CellHash
	{
		std::size_t operator()(const Cell& c) const
		{
			return std::hash<int>()(c.x) ^ (std::hash<int>()(c.z) << 1);
		}
	};

	// 重み付きヒューリスティックの倍率（1.0 = 最短優先, 大きいほど速度優先・精度低下）
	constexpr float HEURISTIC_WEIGHT = 1.5f;
	// 壁際ペナルティの1マスあたりの加算コスト
	constexpr float WALL_MARGIN_PENALTY = 3.0f;
}

Cell NavGrid::WorldToCell(const XMFLOAT3& worldPos, const TerrainData* terrain)
{
	if (terrain == nullptr)
	{
		return Cell{ 0, 0 };
	}

	Cell result;
	result.x = terrain->WorldToCellX(worldPos.x);
	result.z = terrain->WorldToCellZ(worldPos.z);
	return result;
}

XMFLOAT3 NavGrid::CellToWorld(const Cell& cell, const TerrainData* terrain)
{
	if (terrain == nullptr)
	{
		return XMFLOAT3(0.0f, 0.0f, 0.0f);
	}

	XMFLOAT3 result;
	result.x = terrain->CellToWorldX(cell.x);
	result.z = terrain->CellToWorldZ(cell.z);
	// グリッド上の座標に対応する高さを取得
	result.y = terrain->GetHeight(cell.x, cell.z);
	return result;
}

std::vector<Cell> NavGrid::FindPath(
	const Cell& start,
	const Cell& goal,
	TerrainData* terrain,
	float maxSlope,
	float maxStep,
	float dangerWeight)
{
	std::vector<Cell> path; // 結果格納用

	if (terrain == nullptr)
	{
		return path;
	}

	// 事前チェック
	// ゴールが範囲外・または歩行不可の場合は即座に終了（ゴールは到達可能な場所である必要がある）
	bool isValidGoal = terrain->IsCellInBounds(goal.x, goal.z) &&
		terrain->IsWalkable(goal.x, goal.z, maxSlope, maxStep);
	if (!isValidGoal)
	{
		return path;
	}

	// 開始地点が範囲外の場合は終了
	if (!terrain->IsCellInBounds(start.x, start.z))
	{
		return path;
	}
	
	// すでにゴールにいる場合（移動不要）
	if (start == goal)
	{
		path.push_back(start);
		return path;
	}

	// 探索用データ構造の準備
	// Openリスト: これから調べるノードの候補（f値でソートされるキュー）
	std::priority_queue<AStarNode, std::vector<AStarNode>, std::greater<AStarNode>> openList;
	// Node管理マップ: 各セルの探索状況（g値, h値, parent, closedフラグなど）を保持
	std::unordered_map<Cell, AStarNode, CellHash> allNodes;

	// スタートノードの登録
	AStarNode startNode;
	startNode.cell = start;
	startNode.g = 0.0f; // スタートなので移動コストは0
	startNode.h = Heuristic(start, goal); // ゴールまでの推定距離
	startNode.f = startNode.g + startNode.h; // 総コスト
	startNode.parent = { -1, -1 }; // 親無し

	openList.push(startNode);
	allNodes[start] = startNode;

	// 移動方向（4近傍：上下左右）
	// 斜め移動を許可するには、方向配列への要素追加と要素数の変更、探索ループ上限の変更が必要
	const int dirs[4][2] = { {1, 0}, {-1, 0}, {0, 1}, {0, -1} };

	// メインループ（Openリストが空になるまで探索）
	while (!openList.empty())
	{
		// 最も有望な（f値が最小の）ノードを取り出す
		AStarNode current = openList.top();
		openList.pop();

		// 取り出したノードが既にClosed（探索完了済み）ならスキップ
		// （priority_queueには同じセルの更新版が複数入る可能性があるため）
		if (allNodes[current.cell].closed)
		{
			continue;
		}

		// ノードをClosedにする（探索済みとしてマーク）
		allNodes[current.cell].closed = true;

		// ゴール判定
		if (current.cell == goal)
		{
			// ゴールに到達した！経路を復元する
			Cell c = goal;
			// 親を辿ってスタートまで戻る
			while (c.x != -1 && c.z != -1)
			{
				path.push_back(c);
				c = allNodes[c].parent; // 親へ移動
			}
			// ゴール→スタートの順になっているので反転して、スタート→ゴール順にする
			std::reverse(path.begin(), path.end());
			return path;
		}

		// 隣接セルの展開
		for (int i = 0; i < 4; ++i)
		{
			Cell neighbor;
			neighbor.x = current.cell.x + dirs[i][0];
			neighbor.z = current.cell.z + dirs[i][1];

			// 範囲外チェック
			if (!terrain->IsCellInBounds(neighbor.x, neighbor.z))
			{
				continue;
			}

			// 歩行可能チェック（傾斜や段差）
			if (!terrain->IsWalkable(neighbor.x, neighbor.z, maxSlope, maxStep))
			{
				continue;
			}

			// 既にClosed（探索済み）なら無視（より良い経路は見つからないと仮定）
			if (allNodes.count(neighbor) > 0 && allNodes[neighbor].closed)
			{
				continue;
			}

			// 移動コスト計算 (g値)
			// 基本コスト(距離1) + 危険度ペナルティ
			// dangerWeightが大きければ、危険な場所を通るコストが跳ね上がるため、
			// 探索アルゴリズムはそこを避けて遠回りするようになる
			const float danger = terrain->GetDanger(neighbor.x, neighbor.z);
			const float baseCost = 1.0f; // 上下左右なので距離1

			// 壁際へ近づかないための大回り処理
			float wallMarginPenalty = 0.0f;
			for (int dx = -1; dx <= 1; ++dx)
			{
				for (int dz = -1; dz <= 1; ++dz)
				{
					if (dx == 0 && dz == 0) continue;
					// 隣接する8マスのうちどれかが歩行不可（壁や急斜面）ならペナルティを加算
					if (!terrain->IsWalkable(neighbor.x + dx, neighbor.z + dz, maxSlope, maxStep))
					{
						wallMarginPenalty += WALL_MARGIN_PENALTY;
					}
				}
			}

			const float moveCost = baseCost * (1.0f + dangerWeight * danger) + wallMarginPenalty;

			const float newG = current.g + moveCost;

			// ノード情報の更新または新規登録
			// まだ訪れていない、または既存の経路よりコストが低い（近道発見）場合
			if (allNodes.count(neighbor) == 0 || newG < allNodes[neighbor].g)
			{
				AStarNode neighborNode;
				neighborNode.cell = neighbor;
				neighborNode.g = newG;
				// 重み付きヒューリスティック（Greedy A*）: ゴール方向に積極的に進み、探索範囲を削減する
				neighborNode.h = Heuristic(neighbor, goal) * HEURISTIC_WEIGHT;
				neighborNode.f = neighborNode.g + neighborNode.h; // 総コスト更新
				neighborNode.parent = current.cell; // 親を更新（ここから来た）

				// マップに保存してOpenリストに追加
				allNodes[neighbor] = neighborNode;
				openList.push(neighborNode);
			}
		}
	}

	// ループを抜けた＝ゴールに到達できずに候補が無くなった
	// おそらく到達不能な場所にゴールがある
	return path; // 空のリストを返す
}

float NavGrid::Heuristic(const Cell& a, const Cell& b)
{
	// マンハッタン距離 = X差分の絶対値 + Z差分の絶対値
	return static_cast<float>(std::abs(a.x - b.x) + std::abs(a.z - b.z));
}
