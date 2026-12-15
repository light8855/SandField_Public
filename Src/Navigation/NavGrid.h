#pragma once
#include "../main.h"
#include "../Terrain/TerrainData.h"
#include <vector>

struct Cell
{
	int x = 0; // セルX座標
	int z = 0; // セルZ座標

	bool operator==(const Cell& other) const { return x == other.x && z == other.z; }
	bool operator!=(const Cell& other) const { return !(*this == other); }
};

/// <summary>
/// A*経路探索を行うナビゲーショングリッドクラス
/// </summary>
class NavGrid
{
public:
	static Cell WorldToCell(const XMFLOAT3& worldPos, const TerrainData* terrain);
	static XMFLOAT3 CellToWorld(const Cell& cell, const TerrainData* terrain);

	/// <summary>
	/// 歩行可否と危険度を考慮してA*経路を探索する
	/// </summary>
	/// <param name="maxSlope">登れる最大傾斜（cos値）</param>
	/// <param name="maxStep">登れる最大段差（メートル）</param>
	/// <param name="dangerWeight">危険セルを避ける重み。0.0fなら無視する</param>
	/// <returns>startからgoalまでのセル。到達不能なら空配列</returns>
	static std::vector<Cell> FindPath(
		const Cell& start,
		const Cell& goal,
		TerrainData* terrain,
		float maxSlope = 0.70f,  // 約45度
		float maxStep = 1.0f,
		float dangerWeight = 0.0f
	);

private:
	static float Heuristic(const Cell& a, const Cell& b);
};
