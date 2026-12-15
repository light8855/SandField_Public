#pragma once
#include "../Core/GameObject.h"
#include "Renderer.h"
#include "../Physics/GroundInfo.h"
#include "../Physics/SurfaceType.h"
#include "../Terrain/TerrainData.h"
#include "SandMaterial.h"
#include "SandFootprints.h"
#ifdef _DEBUG
#include <optional>
#include "../Utils/SandScenePresets.h"
#endif
#if defined(SAND_FORMAL_RENDERING) || defined(_DEBUG) || (defined(SAND_BENCHMARK_SUBDIVISION) && SAND_BENCHMARK_SUBDIVISION > 1)
#define SAND_DENSE_MESH
#include "SandSurfaceInterpolation.h"
#endif
#if defined(_DEBUG) || defined(SAND_BENCHMARK_SUBDIVISION)
#include <chrono>
#endif

class SandField : public GameObject
{
private:
	// 地形データ（データ層）
	TerrainData* terrain_ = nullptr;

	ID3D11Buffer* vertexBuffer_{};
	ID3D11Buffer* indexBuffer_{};
	ID3D11ShaderResourceView* texture_{};
#ifdef SAND_SURFACE_RENDERING
	Shader* legacyShader_ = nullptr;
	SandMaterial sandMaterial_;
#ifdef SAND_FOOTPRINTS
	SandFootprints footprints_;
#ifdef _DEBUG
	std::optional<SandMaterialPresets::Document> appliedSandPreset_;
	SandScenePresets::Applied scenePresets_;
#endif
#endif
#endif

	int wide_ = 64;	  // 幅
	int height_ = 64;  // 高さ
	float cell_ = 1.0f; // セルサイズ

	// GPU転送用 dirty 範囲（1フレームに一度だけまとめて転送）
	int dirtyZ0_ = INT_MAX;  // dirty範囲のZ開始（0オリジン）
	int dirtyZ1_ = -1;       // dirty範囲のZ終了（inclusive, -1はdirtyなし）

	std::vector<VERTEX_3D> vertices_; // 頂点データ配列
	std::vector<uint32_t>  indices_;  // インデックスデータ配列

	// SandField 全体の素材
	SurfaceType surfaceType_ = SurfaceType::Sand;

	// 砂の高さ制限（ワールドY）
	float sandMinHeight_ = 0.0f;
	float sandMaxHeight_ = 11.0f;

public:
	void Init() override;
	void Uninit() override;
	void Update() override;
	void Draw() override;
	void DrawShadow() override;

#ifdef SAND_FOOTPRINTS
	SandFootprints& Footprints() { return footprints_; }
	const SandFootprints& Footprints() const { return footprints_; }
#endif

#ifdef SAND_SURFACE_RENDERING
	float GetFootprintDisplayHeight(XMFLOAT3 position);
	XMFLOAT3 GetFootprintDisplayNormal(XMFLOAT3 position);
	bool SetSandMaterialMode(SandMaterialMode mode);
	SandMaterialMode GetSandMaterialMode() const { return sandMaterial_.Mode(); }
	SandMaterialSettings& GetSandMaterialSettings() { return sandMaterial_.Settings(); }
	bool SetSandRippleMode(bool enabled, SandRippleMethod method) { return sandMaterial_.SetRippleMode(enabled, method); }
	void SetBaseWindDirection(XMFLOAT2 direction) { sandMaterial_.SetBaseWindDirection(direction); }
	XMFLOAT2 GetBaseWindDirection() const { return sandMaterial_.BaseWindDirection(); }
	GeneratedSandPreset GetGeneratedSandPreset() const { return sandMaterial_.GeneratedPreset(); }
	bool SetGeneratedSandPreset(GeneratedSandPreset preset) { return sandMaterial_.SetGeneratedPreset(preset); }
	bool SetGeneratedColorVariant(GeneratedColorVariant variant) { return sandMaterial_.SetGeneratedColorVariant(variant); }
	GeneratedNormalMode GetGeneratedNormalMode() const { return sandMaterial_.NormalMode(); }
	bool GetStrongGeneratedMips() const { return sandMaterial_.StrongNormalMips(); }
	bool GetAlternateGeneratedNormal() const { return sandMaterial_.AlternateGeneratedNormal(); }
	bool SetGeneratedNormal(GeneratedNormalMode mode, bool strong, bool alternate = false)
	{
		return sandMaterial_.SetGeneratedNormal(mode, strong, alternate);
	}
	SandMaterialPresetState GetSandPresetState() const { return sandMaterial_.GetPresetState(); }
	bool ApplySandPresetState(const SandMaterialPresetState& state)
	{
		return legacyShader_ && sandMaterial_.ApplyPresetState(state);
	}
	void RestorePresetWind(XMFLOAT2 direction) { sandMaterial_.RestorePresetWind(direction); }
#ifdef _DEBUG
	std::optional<SandMaterialPresets::Document>& AppliedSandPreset() { return appliedSandPreset_; }
	SandScenePresets::Applied& AppliedScenePresets() { return scenePresets_; }
	TriplanarDiagnostics& GetTriplanarDiagnostics() { return sandMaterial_.Diagnostics(); }
	bool HasTriplanarReference() const { return sandMaterial_.HasTriplanarReference(); }
	bool CaptureTriplanarReference();
#endif
#endif

#ifdef SAND_BENCHMARK_SUBDIVISION
	double GetMeshUpdateMs() const { return meshUpdateMs_; }
#endif

	// TerrainDataへのアクセサ
	TerrainData* GetTerrain() { return terrain_; }
	const TerrainData* GetTerrain() const { return terrain_; }


	float GetHeight(XMFLOAT3 Position);
	// 指定位置の地面法線（ワールド空間）を返す。範囲外は (0,1,0)。
	XMFLOAT3 GetNormal(XMFLOAT3 Position);
	// 指定位置の「地面情報」をまとめて取得する（高さ/法線/物性など）。
	GroundInfo SampleGround(XMFLOAT3 Position);
	/// <summary>
	/// 指定位置を中心に半径3.5セルのブラシで高さを加算する。
	/// </summary>
	/// <remarks>
	/// Init()後に砂を盛る・掘る操作で使う。中心が範囲外なら何もしない。
	/// 高さは許容範囲に制限し、CPU側の頂点・法線・危険度を更新する。GPUへの反映は描画時に行う。
	/// </remarks>
	/// <param name="Position">ブラシ中心のワールド座標。Y成分は使用しない。</param>
	/// <param name="inHeight">中心での加算量。正で盛り、負で掘る。外側ほど効果を弱める。</param>
	void SetHeight(XMFLOAT3 Position, float inHeight);

#ifdef _DEBUG
	// Stage Editor用：ブラシパラメータを指定して地形を編集する
	// radiusWorld はワールド単位（cell_ が 1.0f ならそのままセル半径になる）
	// deltaHeight は「加算量」（負で掘る、正で盛る）
	void ApplyBrushWorld(XMFLOAT3 worldPos, float radiusWorld, float deltaHeight);
	void ApplyFlattenWorld(XMFLOAT3 worldPos, float radiusWorld, float strength01, float targetHeight);

	struct HeightError
	{
		float maximum = 0.0f;
		double mean = 0.0;
		int samples = 0;
	};

	struct SurfaceComparison
	{
		HeightError interior;
		HeightError perimeter;
		bool current = false;
	};

	const SurfaceComparison& GetSurfaceComparison();
	double GetSurfaceUpdateMs() const { return surfaceUpdateMs_; }
#endif

#ifdef SAND_DENSE_MESH
	SandSurface::Interpolation GetSurfaceInterpolation() const { return surfaceInterpolation_; }
	int GetSurfaceSubdivision() const { return surfaceSubdivision_; }
	bool SetSurfacePreview(SandSurface::Interpolation interpolation, int subdivision,
		const SandMaterialPresetState* material = nullptr
#ifdef _DEBUG
		, bool preserveProjection = false
#endif
	);
#endif

	/// <summary>
	/// 爆発などで砂を球状に削る
	/// </summary>
	/// <param name="center">爆発中心のワールド座標</param>
	/// <param name="radius">爆発半径</param>
	/// <param name="depth">削る深さ（中心での深さ、外側は減衰）</param>
	void RemoveSandInRadius(XMFLOAT3 center, float radius, float depth);

	/// <summary>
	/// 現在の高さマップを保存する。
	/// </summary>
	/// <remarks>
	/// ステージ編集結果の保存に使う。保存先フォルダが存在し、書き込み・置換できる必要がある。
	/// </remarks>
	/// <param name="path">空でない保存先パス。</param>
	/// <returns>保存できればtrue。地形未初期化や書き込み・置換失敗ならfalseで、既存ファイルを保持する。</returns>
	bool SaveHeightmap(const char* path) const;
	/// <summary>
	/// 現在の解像度・セルサイズに一致する高さマップを読み込み、描画用データも更新する。
	/// </summary>
	/// <remarks>
	/// Init()後のステージ復元に使う。有限な高さは許容範囲に制限する。
	/// CPU頂点への高さ反映に加え、地形由来の危険度を全体再計算し、法線・GPU頂点を更新する。
	/// </remarks>
	/// <param name="path">空でない読み込み元パス。</param>
	/// <returns>成功ならtrue。未初期化、読み込み失敗、形式・寸法・値の不正ならfalseで、現在の地形を保持する。</returns>
	bool LoadHeightmap(const char* path);

	// SandField 全体の素材を変更したい場合に利用
	void SetSurfaceType(SurfaceType type) { surfaceType_ = type; }
	SurfaceType GetSurfaceType() const { return surfaceType_; }

	inline int Idx(int x, int z, int W) {return z * W + x;}

public:
	/// <summary>
	/// 砂地のグリッドの横幅（頂点数）を取得します。
	/// 用途: ナビゲーションメッシュの構築や、フィールド境界の判定、配列のインデックス計算などに使用します。
	/// </summary>
	int GetnWidth()  const { return wide_; }

	/// <summary>
	/// 砂地のグリッドの奥行き（頂点数）を取得します。
	/// 用途: 幅と同様に、地形データの範囲チェックやループ処理の終了条件などに使用します。
	/// </summary>
	int GetnHeight() const { return height_; }

	/// <summary>
	/// 砂地の1セル（グリッド1マス）あたりのワールド空間でのサイズを取得します。
	/// 用途: グリッド座標からワールド座標への変換、またはワールド座標からグリッド座標への逆変換に使用します。
	/// </summary>
	float GetCellSize() const { return cell_; }

	/// <summary>
	/// 保存や一括処理に使う、TerrainDataの高さ配列への参照を取得する。
	/// </summary>
	/// <remarks>
	/// Init()後からUninit()前まで使用できる。要素はz * wide_ + xの順で、配列のサイズを変更しない。
	/// 直接書き換えても頂点・法線・危険度・GPUは同期されない。通常の編集にはブラシAPIを使う。
	/// </remarks>
	std::vector<float>& GetHeightBuffer();
	const std::vector<float>& GetHeightBuffer() const;

	/// <summary>
	/// CPU側の描画用頂点配列への参照を取得する。
	/// </summary>
	/// <remarks>
	/// 参照はこのSandFieldが所有する。直接編集してもTerrainDataの高さ・危険度やGPUには反映されない。
	/// </remarks>
	std::vector<VERTEX_3D>& GetVertexBufferCPU() { return vertices_; }
	const std::vector<VERTEX_3D>& GetVertexBufferCPU() const { return vertices_; }

	/// <summary>
	/// 現在のCPU頂点から法線を再計算し、GPU頂点バッファを全更新する。
	/// </summary>
	/// <remarks>
	/// CPU頂点を更新した後の描画反映に使う。TerrainDataの高さを頂点へコピーする処理や危険度の更新は行わない。
	/// GPU転送は頂点バッファと描画コンテキストがある場合に行う。
	/// </remarks>
	void RecalcNormalsAndUploadAll();

private:
	void DrawTerrainMesh();

#ifdef SAND_BENCHMARK_SUBDIVISION
	double meshUpdateMs_ = -1.0;
#endif
#ifdef SAND_DENSE_MESH
	// 細分化は描画用。物理・経路探索は64×64の高さ格子と元の三角形を参照する。
	SandSurface::Interpolation surfaceInterpolation_ = SandSurface::Interpolation::Triangles;
	int surfaceSubdivision_ = 1;
	std::vector<VERTEX_3D> surfaceVertices_;
	ID3D11Buffer* surfaceVertexBuffer_ = nullptr;
	ID3D11Buffer* surfaceIndexBuffer_ = nullptr;
	int surfaceDirtyZ0_ = INT_MAX;
	int surfaceDirtyZ1_ = -1;
	void ReleaseSurfacePreview();
	void RebuildSurfaceRows(std::vector<VERTEX_3D>& vertices, SandSurface::Interpolation interpolation,
		int subdivision, int z0, int z1);
	void RefreshSurfaceRows(int firstSourceRow, int lastSourceRow);
	void UploadSurfaceRows();
	float GetSurfaceMeshHeight(float gx, float gz) const;
#endif
#ifdef _DEBUG
	double surfaceUpdateMs_ = 0.0;
	SurfaceComparison surfaceComparison_{};
	std::chrono::steady_clock::time_point nextSurfaceComparison_{};
#endif

	/// <summary>
	/// 指定した中心座標と半径で、2D配列 h にブラシを適用する。
	/// </summary>
	/// <param name="h">高さデータの配列。 float 型の 2D配列へのポインタ。</param>
	/// <param name="W">配列の幅（X方向のサイズ）。</param>
	/// <param name="H">配列の高さ（Z方向のサイズ）。</param>
	/// <param name="cx">ブラシの中心 X 座標。</param>
	/// <param name="cz">ブラシの中心 Z 座標。</param>
	/// <param name="radius">ブラシの半径。</param>
	/// <param name="strength">ブラシの強さ。</param>
	void SoftBrush(float* h, int W, int H, int cx, int cz, float radius, float strength);

	/// <summary>
	/// 高さ編集後、指定範囲のCPU頂点と周辺法線・危険度を更新する。
	/// </summary>
	/// <remarks>
	/// 更新した行を記録し、GPUへの転送は描画時に行う。
	/// </remarks>
	/// <param name="x0">範囲の開始Xインデックス。</param>
	/// <param name="z0">範囲の開始Zインデックス。</param>
	/// <param name="x1">範囲に含める最後のXインデックス。</param>
	/// <param name="z1">範囲に含める最後のZインデックス。</param>
	void HeightToVertices(int x0, int z0, int x1, int z1);

	/// <summary>
	/// 指定した位置の法線ベクトルを計算する。
	/// </summary>
	/// <param name="x">計算する頂点のX座標。</param>
	/// <param name="z">計算する頂点のZ座標。</param>
	/// <param name="W">頂点グリッドの幅。</param>
	/// <param name="H">頂点グリッドの高さ。</param>
	/// <param name="vertices">VERTEX_3D型の頂点データを格納したstd::vectorへの参照。</param>
	void RecalcNormalAt(int x, int z, int W, int H, std::vector<VERTEX_3D>& vertices);

	/// <summary>
	/// 指定したZ行範囲だけ頂点バッファをGPUに部分転送する。
	/// 全体の UpdateSubresource の代わりに呼び、転送対象を変更範囲に限定してGPU転送コストを抑える。
	/// </summary>
	/// <param name="z0">転送開始Z行（0オリジン）</param>
	/// <param name="z1">転送終了Z行（inclusive）</param>
	void UploadVertexRows(int z0, int z1);
	void UploadDirtyVertices();

	/// <summary>
	/// 変更されたZ行範囲をdirty範囲に追加（拡張）する。
	/// GPU転送は行わず、Draw()時にまとめて行う。
	/// </summary>
	void MarkDirty(int z0, int z1);
};

