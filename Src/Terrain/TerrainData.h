#pragma once
#include "../main.h"
#include "../Physics/GroundInfo.h"
#include <vector>

struct NavCell
{
	bool walkable = true; // 歩行可能かどうか
	float cost = 1.0f;    // 移動コスト
};

/// <summary>
/// 地形の高さとナビゲーション情報を管理するデータクラス
/// </summary>
/// <remarks>
/// 描画（レンダリング）とは独立した純粋なデータ層です。
/// AIの経路探索やキャラクターの接地判定に使用されます。
/// </remarks>
class TerrainData
{
public:
	/// <summary>
	/// 地形データを初期化します。
	/// ゲーム開始時やステージロード時に一度だけ呼び出してください。
	/// </summary>
	/// <param name="wide">グリッドの幅（X方向の高さサンプル数）</param>
	/// <param name="height">グリッドの奥行き（Z方向の高さサンプル数）</param>
	/// <param name="cellSize">1セルのワールド空間での大きさ（メートル単位）</param>
	void Init(int wide, int height, float cellSize);

	/// <summary>
	/// 地形データの各配列の要素を消去します。確保済み容量は保持されます。
	/// </summary>
	void Uninit();

	// グリッド設定取得

	/// <summary>
	/// グリッドの幅（X軸方向の高さサンプル数）を取得します。
	/// </summary>
	/// <remarks>
	/// 使用用途: ループ処理の上限値として使用します。
	/// </remarks>
	int GetWidth() const { return wide_; }

	/// <summary>
	/// グリッドの奥行き（Z軸方向の高さサンプル数）を取得します。
	/// </summary>
	/// <remarks>
	/// 使用用途: ループ処理の上限値として使用します。
	/// </remarks>
	int GetHeight() const { return height_; }

	/// <summary>
	/// 1セルのワールド空間での大きさ（幅・奥行き）を取得します。
	/// </summary>
	/// <remarks>
	/// 使用用途: ワールド座標とセル座標の変換計算時に使用します。
	/// </remarks>
	float GetCellSize() const { return cell_; }

	// セルはSandFieldの描画頂点に対応する高さサンプルで、四角形区画の中心ではない。
	// 配列中央をワールド原点に置き、X添字の増加を+X、Z添字の増加を-Zへ対応させる。
	// WorldToCellはfloorでインデックスを求め、範囲外の値も返す。

	/// <summary>
	/// ワールドX座標をセルXインデックスに変換します。
	/// </summary>
	/// <remarks>
	/// 使用用途: オブジェクト位置からグリッドの列(X)を特定する際に使用します。
	/// </remarks>
	/// <param name="worldX">ワールドX座標</param>
	/// <returns>対応するセル配列のXインデックス</returns>
	int WorldToCellX(float worldX) const;

	/// <summary>
	/// ワールドZ座標をセルZインデックスに変換します。
	/// </summary>
	/// <remarks>
	/// 使用用途: オブジェクト位置からグリッドの行(Z)を特定する際に使用します。
	/// </remarks>
	/// <param name="worldZ">ワールドZ座標</param>
	/// <returns>対応するセル配列のZインデックス</returns>
	int WorldToCellZ(float worldZ) const;

	/// <summary>
	/// セルXインデックスを高さサンプルのワールドX座標に変換します。
	/// </summary>
	/// <remarks>
	/// 経路探索ノードなどを、対応する高さサンプルの位置へ配置する際に使う。
	/// </remarks>
	/// <param name="cellX">セル配列のXインデックス</param>
	/// <returns>対応するワールドX座標</returns>
	float CellToWorldX(int cellX) const;

	/// <summary>
	/// セルZインデックスを高さサンプルのワールドZ座標に変換します。
	/// </summary>
	/// <remarks>
	/// 経路探索ノードなどを、対応する高さサンプルの位置へ配置する際に使う。
	/// </remarks>
	/// <param name="cellZ">セル配列のZインデックス</param>
	/// <returns>対応するワールドZ座標</returns>
	float CellToWorldZ(int cellZ) const;

	/// <summary>
	/// 指定したセル座標がグリッドの範囲内かどうかを判定します。
	/// </summary>
	/// <param name="cellX">セルX座標</param>
	/// <param name="cellZ">セルZ座標</param>
	/// <returns>範囲内ならtrue、範囲外ならfalse</returns>
	bool IsCellInBounds(int cellX, int cellZ) const;

	// 高さデータ操作

	/// <summary>
	/// 指定したセルの高さを取得します。
	/// </summary>
	/// <remarks>
	/// 使用用途: 特定のグリッド座標の地形高さを知りたい場合や、地形変形処理などで現在の高さを参照する場合に使用します。
	/// </remarks>
	/// <param name="cellX">セルX座標</param>
	/// <param name="cellZ">セルZ座標</param>
	/// <returns>高さ（Y座標）</returns>
	float GetHeight(int cellX, int cellZ) const;

	/// <summary>
	/// 指定したセルの高さを絶対値で設定する。
	/// </summary>
	/// <remarks>
	/// 高さデータだけを編集する場合に使う。範囲外なら何もしない。
	/// 高さの制限、描画用頂点・法線・危険度の更新は行わない。
	/// </remarks>
	/// <param name="cellX">セルX座標</param>
	/// <param name="cellZ">セルZ座標</param>
	/// <param name="height">設定する高さ</param>
	void SetHeight(int cellX, int cellZ, float height);

	/// <summary>
	/// 保存や一括処理に使う、所有する高さ配列への参照を取得する。
	/// </summary>
	/// <remarks>
	/// 要素はz * wide_ + xの順。Init()で確保した要素数を維持する。
	/// 直接編集しても危険度やSandFieldの描画用データは更新されない。
	/// </remarks>
	std::vector<float>& GetHeightBuffer() { return heights_; }
	const std::vector<float>& GetHeightBuffer() const { return heights_; }

	/// <summary>
	/// 指定したワールド座標の地面詳細情報（高さ、法線、傾斜）を取得します。
	/// </summary>
	/// <remarks>
	/// 接地処理などに使う。高さは周囲4点からバイリニア補間し、法線は所属セルで計算する。
	/// Init()で幅・奥行きを2以上、セルサイズを正の値にしておく。範囲外ではvalidがfalseの既定値を返す。
	/// </remarks>
	/// <param name="worldPos">調査したいワールド座標</param>
	/// <returns>高さや法線を含むGroundInfo構造体</returns>
	GroundInfo SampleGround(XMFLOAT3 worldPos) const;

	/// <summary>
	/// 指定したセルが歩行可能かを判定します。
	/// </summary>
	/// <remarks>
	/// 使用用途: 経路探索（A*）のノード展開時やキャラクターの移動可否判定に使用します。傾斜、段差、障害物の有無を考慮します。
	/// </remarks>
	/// <param name="cellX">セルX座標</param>
	/// <param name="cellZ">セルZ座標</param>
	/// <param name="maxSlope">登れる最大傾斜（cos値。1.0で水平、0.0で垂直）</param>
	/// <param name="maxStep">登れる最大段差（メートル）</param>
	/// <returns>歩行可能ならtrue</returns>
	bool IsWalkable(int cellX, int cellZ, float maxSlope, float maxStep) const;

	/// <summary>
	/// 地形変形時にナビゲーション情報を一括更新します。
	/// </summary>
	/// <remarks>
	/// 使用用途: 地形の形状が変化した後に、歩行可能エリアを再計算する場合に使用します。
	/// </remarks>
	/// <param name="maxSlope">登れる最大傾斜（cos値）</param>
	void UpdateNavigation(float maxSlope);

	// 危険度マップ（Danger Map）

	/// <summary>
	/// 指定セルの危険度を取得します。
	/// </summary>
	/// <remarks>
	/// 使用用途: 経路探索のコスト計算や、AIの危険地帯回避判断に使用します。
	/// </remarks>
	/// <param name="cellX">セルX座標</param>
	/// <param name="cellZ">セルZ座標</param>
	/// <returns>危険度（0.0：安全 ～ 1.0：超危険）</returns>
	float GetDanger(int cellX, int cellZ) const;

	/// <summary>
	/// 全セルの危険度マップを再計算します。
	/// </summary>
	/// <remarks>
	/// 使用用途: 初期化時や大規模な地形変化後に危険度を全体更新する場合に使用します。崖や急斜面を自動検出してスコア付けを行います。
	/// </remarks>
	/// <param name="maxSlope">登れる最大傾斜（cos値）</param>
	void UpdateDangerMap(float maxSlope);

	/// <summary>
	/// 指定範囲（矩形）の障害物危険度を、既存値と指定値の大きい方に更新します。
	/// </summary>
	/// <remarks>
	/// 使用用途: 障害物やトラップなどの危険エリアをマップに反映させる場合に使用します。
	/// </remarks>
	/// <param name="center">中心座標（ワールド）</param>
	/// <param name="halfSize">サイズ（半幅）</param>
	/// <param name="dangerValue">設定する危険度(0.0～1.0)</param>
	void AddDangerRect(const XMFLOAT3& center, const XMFLOAT3& halfSize, float dangerValue);

	/// <summary>
	/// 指定AABBのXZ範囲内で、AABBの上面が「地面の高さ＋マージン」より高く、底面がキャラクターの頭上より低いセルの障害物危険度を更新します。
	/// </summary>
	/// <remarks>
	/// 使用用途: 床のような薄いオブジェクトが頭上にある場合に、足元を危険と判定しないために使用します。地形変形でリセットされない専用マップ(obstacleDangerMap_)に書き込みます。
	/// </remarks>
	/// <param name="minPos">AABB最小点</param>
	/// <param name="maxPos">AABB最大点</param>
	/// <param name="dangerValue">設定する危険度</param>
	void AddDangerInAABB(const XMFLOAT3& minPos, const XMFLOAT3& maxPos, float dangerValue);

	/// <summary>
	/// 障害物専用の危険度マップを全てリセットします。
	/// </summary>
	/// <remarks>
	/// 使用用途: ステージの障害物を全て撤去した際や、シーンリロード時に使用します。
	/// </remarks>
	void ClearObstacleDanger();

	/// <summary>
	/// 動的な危険度マップを全てリセットします。
	/// </summary>
	/// <remarks>
	/// 使用用途: 毎フレームの更新開始時に呼び出し、前フレームの情報をクリアします。
	/// </remarks>
	void ClearDynamicDanger();

	/// <summary>
	/// 指定座標を中心とする円内の動的危険度を、既存値と距離で減衰させた指定値の大きい方に更新します。
	/// </summary>
	/// <remarks>
	/// 使用用途: プレイヤーの位置など、リアルタイムに変化する危険領域を反映させる際に使用します。
	/// </remarks>
	/// <param name="pos">中心座標</param>
	/// <param name="radius">半径</param>
	/// <param name="dangerValue">危険度(0.0～1.0)</param>
	void AddDynamicDangerCircle(const XMFLOAT3& pos, float radius, float dangerValue);

	/// <summary>
	/// 指定範囲のみ危険度を再計算します。
	/// </summary>
	/// <remarks>
	/// 使用用途: 地形変形時に局所的な更新を行うことで処理負荷を軽減する場合に使用します。
	/// </remarks>
	/// <param name="cx">中心セルX</param>
	/// <param name="cz">中心セルZ</param>
	/// <param name="radius">更新範囲（セル数）</param>
	/// <param name="maxSlope">登れる最大傾斜（cos値）</param>
	void UpdateDangerMapPartial(int cx, int cz, int radius, float maxSlope);

private:
	int wide_ = 0;   // グリッド幅
	int height_ = 0; // グリッド高さ
	float cell_ = 1.0f; // セルサイズ

	std::vector<float> heights_;          // 高さデータ
	std::vector<NavCell> navCells_;       // ナビゲーション用データ
	std::vector<float> dangerMap_;         // 地形ベースの危険度（崖・急斜面など。UpdateDangerMap系で更新される）
	std::vector<float> obstacleDangerMap_; // 障害物ベースの危険度（コライダ配置時にセット。地形変形でリセットされない）
	std::vector<float> dynamicDangerMap_;  // 動的な危険度（プレイヤー周囲など。毎フレームリセットされる）

	// 単セルの危険度を計算する内部関数
	float CalcDangerForCell(int cellX, int cellZ, float maxSlope) const;

	/// <summary>
	/// 2次元のセル座標を1次元の配列インデックスに変換します。
	/// </summary>
	/// <remarks>
	/// 使用用途: 内部の1次元配列（heights_ 等）にアクセスする際に使用します。
	/// </remarks>
	/// <param name="x">セルXインデックス</param>
	/// <param name="z">セルZインデックス</param>
	/// <returns>1次元配列のインデックス</returns>
	int Idx(int x, int z) const { return z * wide_ + x; }

	// 指定セルの法線ベクトルを計算
	XMFLOAT3 CalculateNormal(int cellX, int cellZ) const;
};
