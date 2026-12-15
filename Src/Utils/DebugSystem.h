#pragma once

// 引数型の前方宣言（ヘッダのインクルード依存を最小限に抑えるため）
class Scene;
class SandField;

/// <summary>
/// ゲームのデバッグ表示・ステージ編集機能を一元管理するシステムクラス。
/// ImGui を用いたデバッグウィンドウ、3Dオーバーレイ、
/// ステージエディタ機能（オブジェクトの配置・編集）を提供します。
/// </summary>
class DebugSystem
{
private:
	static DebugSystem* _instance;

	/// <summary>
	/// 敵のパス情報を2D背景レイヤーにライン描画します。
	/// </summary>
	/// <remarks>
	/// 使用用途: AIの経路探索が意図通りに動作しているかを視覚的にチェック・確認するために使用します。
	/// </remarks>
	void DrawPathOverlay();

	/// <summary>
	/// 敵の索敵範囲を2D背景レイヤーに円形で描画します。
	/// </summary>
	/// <remarks>
	/// 使用用途: 敵のプレイヤー検知範囲と逃走終了範囲を視覚的に確認するために使用します。
	/// </remarks>
	void DrawEnemyDetectionOverlay();

	/// <summary>
	/// DangerMapのセルを色付きの2D四角形として背景レイヤーに描画します。
	/// 危険度が高いほど赤く、低いほど黄色く表示されます。
	/// </summary>
	/// <remarks>
	/// 使用用途: トラップなどによって生成された危険エリアや障害物情報が、
	/// NavGridに正しく反映されているかを確認するために使用します。
	/// </remarks>
	void DrawDangerMapOverlay();

	/// <summary>
	/// プレイヤー・敵・カメラ等の現在状態を表示するデバッグ情報ウィンドウを描画します。
	/// </summary>
	/// <remarks>
	/// 使用用途: ゲーム起動中の各種パラメーター（キャラクター位置、ゲーム内のコンポーネント状況等）
	/// をリアルタイムに監視するために使用します。
	/// </remarks>
	void DrawDebugInfoWindow();

	/// <summary>
	/// Tutorial UIの本番設定をリアルタイム編集・プレビューする。
	/// </summary>
	void DrawTutorialWindow();

	/// <summary>
	/// ステージエディタウィンドウを描画します。
	/// SceneStageEditシーンでのみアクティブになります。
	/// </summary>
	/// <remarks>
	/// 使用用途: SceneStageEdit（エディット用シーン）でのみ表示され、オブジェクトの配置・編集に必要なGUIを構成し、
	/// 各タブの描画関数に処理を委譲します。
	/// </remarks>
	void DrawStageEditorWindow();

	/// <summary>
	/// ステージエディタの「Create」タブを描画します。
	/// モデル選択・スケール設定・ゴーストプレビュー・配置ボタンを含みます。
	/// </summary>
	/// <param name="scene">操作対象となるシーン（ゴーストの生成や削除に使用）</param>
	/// <remarks>
	/// 使用用途: Asset/StageProps 内の .obj ファイルのリスト表示・検索フィルタリングを行い、
	/// 配置するモデルの選択やデフォルトスケールの設定、
	/// およびプレビュー用ゴーストモデルの制御を行うために使用します。
	/// </remarks>
	void DrawCreateTab(Scene* scene);

	/// <summary>
	/// ステージエディタの「Hierarchy &amp; Inspector」タブを描画します。
	/// 配置中オブジェクトの一覧表示と、選択オブジェクトの Transform・コライダ編集を行います。
	/// </summary>
	/// <param name="scene">操作対象となるシーン（小道具の複製などに使用）</param>
	/// <remarks>
	/// 使用用途: 現在マップ上に配置されている（s_spawnedPropsに登録されている）
	/// すべての StageProp をリスト表示（Hierarchy）し、
	/// 選択されたオブジェクトの各種トランスフォームやコライダ情報（Inspector）
	/// を編集可能にするために使用します。
	/// </remarks>
	void DrawHierarchyInspectorTab(Scene* scene);

	/// <summary>
	/// ステージエディタの「Settings」タブを描画します。
	/// ステージファイルの保存・読み込みと配置オブジェクトの全消去を行います。
	/// </summary>
	/// <param name="scene">操作対象となるシーン（ステージロード時に使用）</param>
	/// <remarks>
	/// 使用用途: 配置したオブジェクト情報を.jsonファイルとして
	/// 保存・読み込み・全消去するためのボタン操作を行います。
	/// </remarks>
	void DrawSettingsTab(Scene* scene);

public:
	/// <summary>
	/// DebugSystemのシングルトンインスタンスを取得します。
	/// </summary>
	/// <returns>DebugSystemの唯一のインスタンス</returns>
	static DebugSystem* GetInstance()
	{
		if (_instance == nullptr)
		{
			_instance = new DebugSystem();
		}
		return _instance;
	}

	/// <summary>
	/// ImGuiのセットアップを行います。
	/// アプリケーション起動時に一度だけ呼び出してください。
	/// </summary>
	/// <remarks>
	/// 使用用途: ImGuiのコンテキスト作成やデバイスへの関連付け、配置用モデルのファイル一覧の更新に使用します。
	/// </remarks>
	void Init();

	/// <summary>
	/// ImGuiのクリーンアップを行います。
	/// アプリケーション終了時に一度だけ呼び出してください。
	/// </summary>
	/// <remarks>
	/// アプリケーション全体で使うImGuiコンテキストと関連リソースを解放する。シーン切り替え時には呼ばない。
	/// </remarks>
	void Uninit();

	/// <summary>
	/// 毎フレーム呼ばれる更新処理。現在の実装では何も行わない。
	/// </summary>
	void Update();

	/// <summary>
	/// ImGuiのデバッグウィンドウ・オーバーレイ・ステージ編集UIを描画する。
	/// </summary>
	/// <remarks>
	/// Init()後、Manager::Draw()からシーンと遷移演出の描画後、Renderer::End()前に呼ぶ。
	/// ImGuiフレームの開始から描画までを行い、編集UIからシーンを操作する。
	/// </remarks>
	void Draw();
};
