#include <cfloat>
#include "StageFile.h"
#include "DebugSystem.h"
#include "SandMaterialDebug.h"
#include "FootprintRecording.h"
#include "FileIO.h"
#include "../../IMGUI/imgui.h"
#include "../../IMGUI/imgui_impl_dx11.h"
#include "../../IMGUI/imgui_impl_win32.h"
#include "../Rendering/Renderer.h"
#include "../Rendering/ParticleEmitter.h"
#include "../Core/Manager.h"
#include "../Core/Scene.h"
#include "../Scenes/SceneStageEdit.h"
#include "../Scenes/SceneInGame.h"
#include "../GameObjects/Player.h"
#include "../GameObjects/Camera.h"
#include "../GameObjects/Enemy.h"
#include "../GameObjects/StageProp.h"
#include "../GameObjects/EditorGhostProp.h"
#include "../GameObjects/UI/TutorialUI.h"
#include "../Rendering/SandField.h"
#include "../Navigation/NavGrid.h"
#include "../Physics/BoxCollider.h"
#include "../Input/Input.h"
#include <vector>
#include <cstdio>
#include <bit>
#include <cmath>
#include <string>
#include <filesystem>
#include <algorithm>
#include <unordered_map>
#include <fstream>
#include <cstring>
#include "json.hpp"
DebugSystem* DebugSystem::_instance = nullptr;

namespace
{
	// 定数
	constexpr const char* kImGuiJapaneseFontPath = "Asset\\Font\\MPLUS1-Regular.ttf";
	constexpr float kImGuiJapaneseFontSize = 18.0f;

	// DangerMap オーバーレイの描画範囲（中心セルからの半径、セル単位）
	constexpr int kDangerDrawRadius = 80;

	// セルを描画する際のセルサイズへの縮小係数（隣接セルとの視覚的隙間確保）
	constexpr float kDangerCellDrawRatio = 0.45f;

	// 危険度オーバーレイの地面からの浮き量（Z-ファイティング防止）
	constexpr float kDangerOverlayYOffset = 0.1f;

	// パスラインの地面からの浮き量（地面への埋まり防止）
	constexpr float kPathLineYOffset = 0.5f;

	// モデルリスト・ヒエラルキーリストの表示高さ（ピクセル）
	constexpr float kListBoxHeight = 180.0f;



	bool s_editorEnabled = false;
	int   s_rotStep = 0; // 0..3 => 0/90/180/270
	char  s_stagePath[256] = "main2.json";
	char  s_sandPath[256]  = "stage_01.sand";

	std::vector<StageProp*> s_spawnedProps;
	StageProp* s_selectedProp = nullptr;

	StageProp* DuplicateProp(Scene* scene, StageProp* src)
	{
		if (scene == nullptr || src == nullptr) return nullptr;
		if (src->IsDestroy()) return nullptr;

		const char* mp = src->GetModelPath();
		if (mp == nullptr || mp[0] == '\0') return nullptr;
		StageProp* p = scene->AddGameObject<StageProp>();
		p->SetModelPath(mp);

		// Transform
		XMFLOAT3 pos = src->GetPosition();
		XMFLOAT3 rot = src->GetRotation();
		XMFLOAT3 scl = src->GetScale();

		// ちょいズラし（重なり防止）
		const float nudge = 0.5f;
		pos.x += nudge;

		p->SetPosition(pos);
		p->SetRotation(rot);
		p->SetScale(scl);

		// Collider（AABB）
		if (auto* sb = src->GetComponent<BoxCollider>())
		{
			p->SetColliderHalfSize(sb->GetHalfSize());
			p->SetColliderCenterOffset(sb->GetCenterOffset());
		}

		s_spawnedProps.push_back(p);
		return p;
	}



	XMFLOAT3 s_nextSpawnPos{ 0,0,0 }; // "Create" ボタンの配置先座標
	bool s_hasLastSpawnPos = false;    // 初回 Create 前は (0,0,0) を使う

	// モデルパスごとに記憶するデフォルトスケール（次回 Create に引き継がれる）
	std::unordered_map<std::string, XMFLOAT3> s_defaultScaleByModelPath;
	XMFLOAT3 s_defaultCreateScale{ 1,1,1 };
	bool s_linkDefaultScaleXYZ = true;     // デフォルトスケールの XYZ 連動フラグ
	bool s_linkInspectorScaleXYZ = true;   // Inspectorのスケール XYZ 連動フラグ
	std::string s_lastCreateModelPath;     // 直前に使ったモデルパス（スケール記憶の照合用）

	// ゴーストプレビュー（配置前にモデルを半透明で3D表示する機能）
	bool s_showGhostPreview = true;
	float s_ghostAlpha = 0.35f;           // 半透明度
	float s_turntableDegPerSec = 35.0f;   // ターンテーブル回転速度
	float s_turntableYawDeg = 0.0f;       // 現在のターンテーブル角度
	EditorGhostProp* s_ghostProp = nullptr;
	Scene* s_ghostScene = nullptr;
	Scene* s_stageEditScene = nullptr;

	void ClearStageEditReferences()
	{
		s_spawnedProps.clear();
		s_selectedProp = nullptr;
		s_ghostProp = nullptr;
		s_ghostScene = nullptr;
	}

	bool WorldToScreen(const XMFLOAT3& worldPos, const XMMATRIX& view, const XMMATRIX& proj, const ImVec2& screenSize, ImVec2& outPos)
	{
		// まず XMFLOAT3 で渡された3D座標を、SIMD計算用の XMVECTOR 型へ変換します。
		XMVECTOR v = XMLoadFloat3(&worldPos);
		
		// ビュー行列（カメラの向き・位置が掛かった空間）へと座標を変換します。
		XMVECTOR vView = XMVector3TransformCoord(v, view);
		
		// 変換後のZ値（奥行き）をチェックし、0.1f 未満（＝カメラより後ろ、または近すぎる視界外）なら描画対象外として false を返します。
		if (XMVectorGetZ(vView) < 0.1f) return false;

		// XMVector3Project関数を使って、3D座標から実際の画面上の2Dピクセル座標へと投影変換（パースペクティブ投影）を行います。
		XMVECTOR p = XMVector3Project(v, 0, 0, screenSize.x, screenSize.y, 0, 1, proj, view, XMMatrixIdentity());
		
		// 変換された XMVECTOR を、扱いやすい XMFLOAT3 構造体に格納しなおします。
		XMFLOAT3 s;
		XMStoreFloat3(&s, p);

		// ImGuiで使う描画座標（X, Yピクセル）として引数の outPos に結果を詰め込みます。
		outPos = ImVec2(s.x, s.y);
		return true;
	}

	std::vector<std::string> s_assetModels; // "Asset\\Model\\xxx.obj"
	int s_assetModelIndex = 0;

	void RefreshAssetModels()
	{
		// 古いリストをクリアして空っぽにします。
		s_assetModels.clear();
		try
		{
			// 検索対象となるフォルダパスを決定します。
			const std::filesystem::path dir("Asset\\StageProps");
			
			// そのディレクトリが実際に存在し、かつディレクトリ（フォルダ）として正しいかチェックします。
			if (std::filesystem::exists(dir) && std::filesystem::is_directory(dir))
			{
				// ディレクトリ内（サブフォルダも含む）の全てのファイル・フォルダを再帰的に順番に見ていきます。
				for (const auto& ent : std::filesystem::recursive_directory_iterator(dir))
				{
					// 通常のファイルでないもの（ショートカットやフォルダそのもの）は無視して次へ行きます。
					if (!ent.is_regular_file()) continue;
					
					// ファイルのパスを取得します。
					const auto p = ent.path();
					
					// ファイルの拡張子を取得し、比較しやすいようすべて小文字（tolower）に変換します。
					auto ext = p.extension().string();
					for (auto& c : ext) c = (char)tolower((unsigned char)c);
					
					// 拡張子が ".obj" でなければ、3Dモデルではないと判定して無視します。
					if (ext != ".obj") continue;

					// 基準フォルダ(dir)からの相対パス（例: obj/test.obj）を取得します。
					std::filesystem::path relPath = p.lexically_relative(dir);
					
					// 実際にプログラム内で使う形式である "Asset\StageProps\" に、その相対パスをガッチャンコして繋げます。
					std::string rel = std::string("Asset\\StageProps\\") + relPath.generic_string();
					
					// パスの区切り文字でスラッシュ（/）が混ざっていないかチェックし、すべてWindows標準のバックスラッシュ（\）に統一します。
					for (auto& c : rel)
					{
						if (c == '/') c = '\\';
					}
					
					// 完成したモデルファイルへの文字列パスを、リストの末尾に追加します。
					s_assetModels.push_back(rel);
				}
			}
		}
		catch (...)
		{
			// ファイル検索中にアクセス権限がないなどのエラーが起きた場合でもクラッシュしないよう、エラーは握りつぶします。
		}

		// 見つかったモデルパスのリストを、ABCのアルファベット順（辞書順）にきれいにソート（並べ替え）します。
		std::sort(s_assetModels.begin(), s_assetModels.end());
		
		// 現在選択中のモデル番号（インデックス）がモデル数以上なら、0に戻します。
		if (s_assetModelIndex >= (int)s_assetModels.size()) s_assetModelIndex = 0;
	}

	float Snap(float v, float grid)
	{
		// グリッド幅が極端に小さい場合（ゼロ除算防止）や無効な場合は、スナップさせずそのままの値を返します。
		if (grid <= 0.0001f) return v;
		
		// 現在の値をグリッド幅で割り、四捨五入（+0.5してfloor）して一番近いグリッドの倍数を求め、それに再度グリッド幅を掛けて吸着させた位置を返します。
		return floorf(v / grid + 0.5f) * grid;
	}

	void ClearStage()
	{
		// 配置されているオブジェクトのリストをすべて順番に確認します
		for (StageProp* p : s_spawnedProps)
		{
			if (p != nullptr)
			{
				// オブジェクトが存在していれば、削除（破棄）フラグを立ててお掃除対象にします
				p->Destroy();
			}
		}
		
		// リスト自体を空っぽにして、何も配置されていない状態にします
		s_spawnedProps.clear();
		
		// 何も選択されていない状態に戻します
		s_selectedProp = nullptr;
	}

	bool SaveStage()
	{
		// C++標準ライブラリの ofstream と json.hpp を使ってJSONファイルへ書き込みます
		using json = nlohmann::json;
		json jArray = json::array(); // 全オブジェクトをまとめる配列

		// 現在シーンに配置されているすべてのオブジェクトについて順番に処理します
		for (StageProp* p : s_spawnedProps)
		{
			// すでに削除されたオブジェクトや無効なものはスキップします
			if (p == nullptr) continue;
			if (p->IsDestroy()) continue;

			// 1つのオブジェクトを表現するJSON用入れ物
			json jProp;

			// モデルが未設定のオブジェクトは保存しない
			const char* modelPath = p->GetModelPath();
			if (modelPath == nullptr || modelPath[0] == '\0') continue;
			jProp["modelPath"] = modelPath;

			// オブジェクトの各トランスフォーム・プロパティ取得とJSON化
			const XMFLOAT3 pos = p->GetPosition();
			const XMFLOAT3 rot = p->GetRotation();
			const XMFLOAT3 scl = p->GetScale();
			
			// 位置情報をオブジェクトとして格納
			jProp["position"] = { {"x", pos.x}, {"y", pos.y}, {"z", pos.z} };
			// Y軸回転を人間が読みやすい度数法で格納
			jProp["rotationY_deg"] = XMConvertToDegrees(rot.y);
			// スケールをオブジェクトとして格納
			jProp["scale"] = { {"x", scl.x}, {"y", scl.y}, {"z", scl.z} };

			// コライダ（BoxCollider）が存在する場合はその情報（HalfSize, Offset）も保存する
			if (auto* box = p->GetComponent<BoxCollider>())
			{
				XMFLOAT3 hs = box->GetHalfSize();
				XMFLOAT3 off = box->GetCenterOffset();
				jProp["collider"] = {
					{ "halfSize", { {"x", hs.x}, {"y", hs.y}, {"z", hs.z} } },
					{ "offset", { {"x", off.x}, {"y", off.y}, {"z", off.z} } }
				};
			}

			// 配列に追加
			jArray.push_back(jProp);
		}

		// 出力するファイル名を「.stage」から「.json」に変換する
		std::string jsonPath = s_stagePath;
		size_t dotPos = jsonPath.find_last_of('.');
		if (dotPos != std::string::npos) {
			jsonPath = jsonPath.substr(0, dotPos) + ".json";
		} else {
			jsonPath += ".json";
		}

		// JSON形式でファイルに書き出す（引数"4"はインデントとして空白4つを入れて綺麗に整形する設定）
		return FileIO::WriteFileAtomically(jsonPath.c_str(), jArray.dump(4) + "\n");
	}

	bool LoadStage(Scene* scene)
	{
		// 配置するシーンが渡されていない場合はエラー終了します
		if (scene == nullptr) return false;

		// JSONのファイルパスを構築
		std::string jsonPath = s_stagePath;
		size_t dotPos = jsonPath.find_last_of('.');
		if (dotPos != std::string::npos) {
			jsonPath = jsonPath.substr(0, dotPos) + ".json";
		} else {
			jsonPath += ".json";
		}

		std::vector<StageFile::PropData> data;
		if (!StageFile::ReadStageProps(jsonPath.c_str(), data)) return false;

		// 検証に成功した場合だけ現在の配置を置き換える。
		ClearStage();
		for (const auto& propData : data)
		{
			s_spawnedProps.push_back(StageFile::CreateStageProp(scene, propData));
		}

		return true;
	}



	void CompactSpawnedProps()
	{
		// リストの先頭から末尾まで順番に調べていきます。※削除に伴う要素のズレを考慮し、手動で i を進めます。
		for (size_t i = 0; i < s_spawnedProps.size();)
		{
			// i番目のオブジェクトを取り出します
			StageProp* p = s_spawnedProps[i];
			
			// オブジェクトが nullptr になっている、またはすでに「Destroy（破棄）」フラグが立てられているか確認します
			if (p == nullptr || p->IsDestroy())
			{
				// もしそれが現在エディタ上で「選択中」のオブジェクトだった場合、選択状態を解除します
				if (s_selectedProp == p) s_selectedProp = nullptr;
				
				// リストから i 番目の要素をごっそり削除します（後ろの要素が前に詰められます）
				s_spawnedProps.erase(s_spawnedProps.begin() + i);
				
				// i番目の要素が消えて後ろから詰められたため、添え字(i)は進めずに次のループへ行きます
				continue;
			}
			// 有効なオブジェクトだった場合は、問題ないので次の要素(i+1)へ進みます
			++i;
		}
	}

	std::string GetCreateModelPath()
	{
		// 現在プロジェクトの Asset/StageProps フォルダに読み込める .obj モデルが存在するかチェックします。
		if (!s_assetModels.empty())
		{
			// 選択インデックスが範囲外になっていたら安全な値（最小0〜最大要素数-1）に補正します
			if (s_assetModelIndex < 0) s_assetModelIndex = 0;
			if (s_assetModelIndex >= (int)s_assetModels.size()) s_assetModelIndex = (int)s_assetModels.size() - 1;
			
			// 選択中のモデルのファイルパス文字列を返します
			return s_assetModels[s_assetModelIndex];
		}
		
		return {};
	}

	XMFLOAT3 GetRememberedDefaultScale(const std::string& modelPath)
	{
		// 以前のスケール設定を記憶しているハッシュマップ（辞書）から、引数のパス(modelPath)に該当するものを探します
		auto it = s_defaultScaleByModelPath.find(modelPath);
		
		// もし記憶が存在していたら、その値を返します
		if (it != s_defaultScaleByModelPath.end()) return it->second;
		
		// まだ一度も配置・設定したことがないモデルの場合は、基準となる 1.0倍 のスケールを返します
		return XMFLOAT3(1.0f, 1.0f, 1.0f);
	}

	void EnsureGhost(Scene* scene, const std::string& modelPath)
	{
		// ゴーストを描画するシーン自体がまだ存在しなければ何もしません
		if (scene == nullptr) return;
		if (modelPath.empty())
		{
			if (s_ghostProp != nullptr) s_ghostProp->Destroy();
			s_ghostProp = nullptr;
			return;
		}

		// Sceneが変わったら作り直し
		// ステージを切り替えるなどして対象シーンが変わった場合、古いゴーストを捨ててシーン情報を更新します
		if (s_ghostScene != scene)
		{
			s_ghostProp = nullptr;
			s_ghostScene = scene;
		}

		// ゴーストプレビュー機能自体がOFFになっている場合
		if (!s_showGhostPreview)
		{
			// もし既にゴーストが表示されていたら Destroy(破棄) して非表示にします
			if (s_ghostProp != nullptr) s_ghostProp->Destroy();
			s_ghostProp = nullptr;
			return;
		}

		// ゴーストがまだ未生成、あるいは以前何らかの理由で破棄されてしまっている場合
		if (s_ghostProp == nullptr || s_ghostProp->IsDestroy())
		{
			// 専用の「EditorGhostProp」として、配置処理や当たり判定を持たない描画専用のプロップをシーンに作成します
			s_ghostProp = scene->AddGameObject<EditorGhostProp>();
			// 透明度を設定します
			s_ghostProp->SetAlpha(s_ghostAlpha);
			// 選択されているモデルのパスをゴーストに割り当てて表示させます
			s_ghostProp->SetModelPath(modelPath.c_str());
		}
		else
		{
			// モデルが変わったら差し替え
			// 別のモデルを選び直した場合、ゴーストに割り当てるモデルデータを動的に変更します
			if (modelPath != s_ghostProp->GetModelPath())
			{
				s_ghostProp->SetModelPath(modelPath.c_str());
			}
			// 透明度を念のため毎フレーム再設定しておきます（スライダーでリアルタイムに変更されるのを反映させるため）
			s_ghostProp->SetAlpha(s_ghostAlpha);
		}

		// Transform追従 + ターンテーブル
		// 時間経過に合わせて、ターンテーブル用（プレビュー用の自動回転）の角度を増加させます
		s_turntableYawDeg += s_turntableDegPerSec * Manager::GetDeltaTime();
		// 角度が360度を超えたらリセットします
		if (s_turntableYawDeg > 360.0f) s_turntableYawDeg -= 360.0f;

		// Createタブで指定されている「次に出現させる座標」へゴーストをぴったりと移動させます
		s_ghostProp->SetPosition(s_nextSpawnPos);
		// デフォルトスケール設定をゴーストにも反映させます
		s_ghostProp->SetScale(s_defaultCreateScale);
		
		// 「90度刻みの基本回転」と「ターンテーブルの自動回転」を足し合わせ、Y軸回転（Yaw）に変換してゴーストに設定します
		const float baseYaw = (float)(s_rotStep * 90);
		const float yaw = baseYaw + s_turntableYawDeg;
		s_ghostProp->SetRotation(XMFLOAT3(0.0f, XMConvertToRadians(yaw), 0.0f));
	}

	bool SaveEnemyWaypoints()
	{
		using json = nlohmann::json;
		json jRoot;
		json jEnemies = json::object();

		Scene* scene = Manager::GetScene();
		if (!scene) return false;

		auto enemies = scene->GetGameObjects<Enemy>();
		for (auto* enemy : enemies)
		{
			if (enemy->IsDestroy()) continue;

			json jPts = json::array();
			for (const auto& pt : enemy->GetWaypoints())
			{
				jPts.push_back({ {"x", pt.x}, {"y", pt.y}, {"z", pt.z} });
			}
			jEnemies[enemy->GetEnemyID()] = jPts;
		}

		jRoot["enemy_waypoints"] = jEnemies;
		return FileIO::WriteFileAtomically("EnemyWaypoints.json", jRoot.dump(4) + "\n");
	}
}

void DebugSystem::Init()
{
	// お約束のバージョンチェックを行い、ImGuiを使うための中枢（コンテキスト）を作成します
	IMGUI_CHECKVERSION();
	ImGui::CreateContext();
	ImGuiIO& io = ImGui::GetIO();
	ImFont* japaneseFont = io.Fonts->AddFontFromFileTTF(
		kImGuiJapaneseFontPath,
		kImGuiJapaneseFontSize,
		nullptr,
		io.Fonts->GetGlyphRangesJapanese());
	if (japaneseFont != nullptr)
	{
		io.FontDefault = japaneseFont;
	}
	else
	{
		OutputDebugStringA("ImGui Japanese font could not be loaded.\n");
	}

	// Windowsのウィンドウ(HWND)にImGuiを接続し、マウスやキーボードの入力をImGuiが受け取れるようにします
	ImGui_ImplWin32_Init(GetWindow());
	
	// DirectX11の描画デバイスにImGuiを接続し、画面にUIを描き出せるようにします
	ImGui_ImplDX11_Init(Renderer::GetDevice(), Renderer::GetDeviceContext());

	// 起動直後に一度、Assetフォルダ内の3Dモデルをスキャンしてリストアップしておきます
	RefreshAssetModels();
}

void DebugSystem::Uninit()
{
	ClearStageEditReferences();
	s_stageEditScene = nullptr;

	// DirectXとWin32の連携を切り、ImGuiの中枢システム自体を破棄（メモリ解放）します
	ImGui_ImplDX11_Shutdown();
	ImGui_ImplWin32_Shutdown();
	ImGui::DestroyContext();
}

void DebugSystem::Update()
{

}

void DebugSystem::DrawPathOverlay()
{
	// 現在動いているシーン、カメラ、および砂地形の情報を取得します
	Scene* scene = Manager::GetScene();
	auto camera = scene ? scene->GetGameObject<Camera>() : nullptr;
	auto sand = scene ? scene->GetGameObject<SandField>() : nullptr;
	
	// 必要なものが一つでも欠けていれば描画できないので終了します
	if (scene == nullptr || camera == nullptr || sand == nullptr) return;

	// ImGuiの各種設定（画面サイズなど）や、背面（3D画面上）に図形を描くためのDrawListを取得します
	const ImGuiIO& io = ImGui::GetIO();
	auto enemies = scene->GetGameObjects<Enemy>();
	const XMMATRIX view = camera->GetViewMatrix();
	const XMMATRIX proj = camera->GetProjMatrix();
	const ImVec2 screenSize = io.DisplaySize;
	ImDrawList* dl = ImGui::GetBackgroundDrawList();
	TerrainData* terrain = sand->GetTerrain();

	// シーンに存在する全ての敵キャラクターについてループします
	for (auto* enemy : enemies)
	{
		// --- 設定中のウェイポイント（巡回ルートの点と線）を表示 ---
		const auto& waypoints = enemy->GetWaypoints();
		for (size_t k = 0; k < waypoints.size(); ++k)
		{
			XMFLOAT3 p0 = waypoints[k];
			p0.y += kPathLineYOffset;

			ImVec2 s0;
			if (WorldToScreen(p0, view, proj, screenSize, s0))
			{
				// ウェイポイントを小さな矩形で表示（青色）
				dl->AddRectFilled(ImVec2(s0.x - 4, s0.y - 4), ImVec2(s0.x + 4, s0.y + 4), IM_COL32(0, 128, 255, 255));
				
				// インデックス番号を表示
				char buf[16]; sprintf_s(buf, "%d", (int)k);
				dl->AddText(ImVec2(s0.x + 6, s0.y - 6), IM_COL32(255, 255, 255, 255), buf);

				// 次の点があれば線で結ぶ（青色）
				if (k + 1 < waypoints.size())
				{
					XMFLOAT3 p1 = waypoints[k + 1];
					p1.y += kPathLineYOffset;
					ImVec2 s1;
					if (WorldToScreen(p1, view, proj, screenSize, s1))
					{
						dl->AddLine(s0, s1, IM_COL32(0, 100, 255, 180), 2.0f);
					}
				}
				// 最後なら最初と結ぶ（閉路のパトロールルート、青の点線風に表示するため透明度を落とす）
				else if (waypoints.size() > 2)
				{
					XMFLOAT3 pStart = waypoints[0];
					pStart.y += kPathLineYOffset;
					ImVec2 sStart;
					if (WorldToScreen(pStart, view, proj, screenSize, sStart))
					{
						dl->AddLine(s0, sStart, IM_COL32(0, 80, 200, 100), 1.0f);
					}
				}
			}
		}

		// --- 敵が現在たどろうとしているA*計算済み経路（Cellの配列）を取得して表示（黄色） ---
		const auto& path = enemy->GetCurrentPath();
		for (size_t k = 0; k + 1 < path.size(); ++k)
		{
			// NavGridのセルのインデックスから実際のワールド（3D空間）座標に変換する
			XMFLOAT3 p0 = NavGrid::CellToWorld(path[k],     terrain);
			XMFLOAT3 p1 = NavGrid::CellToWorld(path[k + 1], terrain);
			
			// 描画が地面やモデルに埋まらないように少し浮かせる
			p0.y += kPathLineYOffset;
			p1.y += kPathLineYOffset;
			
			ImVec2 s0, s1;

			// 両端の座標変換に成功した場合、線を描画する
			if (WorldToScreen(p0, view, proj, screenSize, s0) &&
				WorldToScreen(p1, view, proj, screenSize, s1))
			{
				// 始点(s0)から終点(s1)まで、黄色（不透明度255）で太さ3.0fの直線を描き込みます
				dl->AddLine(s0, s1, IM_COL32(255, 255, 0, 255), 3.0f); // 黄色で描画
			}
		}
	}
}

void DebugSystem::DrawEnemyDetectionOverlay()
{
	Scene* scene = Manager::GetScene();
	auto camera = scene ? scene->GetGameObject<Camera>() : nullptr;
	auto sand = scene ? scene->GetGameObject<SandField>() : nullptr;
	if (scene == nullptr || camera == nullptr || sand == nullptr) return;

	TerrainData* terrain = sand->GetTerrain();
	if (terrain == nullptr) return;

	const ImGuiIO& io = ImGui::GetIO();
	const XMMATRIX view = camera->GetViewMatrix();
	const XMMATRIX proj = camera->GetProjMatrix();
	const ImVec2 screenSize = io.DisplaySize;
	ImDrawList* dl = ImGui::GetBackgroundDrawList();

	// Enemy.cpp に定義されている索敵距離の定数（ベタ打ち）
	constexpr float ESCAPE_START_DIST = 20.0f;
	constexpr float FIND_TOWER_DIST   = 35.0f;
	constexpr float FIND_ITEM_DIST    = 25.0f;

	auto enemies = scene->GetGameObjects<Enemy>();
	for (Enemy* enemy : enemies)
	{
		if (enemy->IsDestroy() || enemy->GetState() == Enemy::State::CAPTURED) continue;

		const XMFLOAT3 pos = enemy->GetPosition();
		const float yOffset = 0.5f; // 地面から少し浮かせる
		const int numSegments = 32;

		// 描画する円の種類（色と半径）を状態に応じて切り替える
		const Enemy::State state = enemy->GetState();
		
		float radius = 0.0f;
		ImU32 color = 0;

		switch (state)
		{
		case Enemy::State::NORMAL:
			// 通常時：プレイヤー索敵（逃走開始）範囲 ＝ ピンク
			radius = ESCAPE_START_DIST;
			color = IM_COL32(255, 128, 255, 255);
			break;
		case Enemy::State::ESCAPE:
			// 逃走中：逃走終了（振り切り）範囲 ＝ 緑
			radius = 30.0f; // ESCAPE_STOP_DIST
			color = IM_COL32(128, 255, 128, 255);
			break;
		default:
			radius = ESCAPE_START_DIST;
			color = IM_COL32(200, 200, 200, 150);
			break;
		}

		// 円を描画する
		for (int i = 0; i < numSegments; ++i)
		{
			const float angle0 = (XM_2PI * i) / numSegments;
			const float angle1 = (XM_2PI * (i + 1)) / numSegments;

			XMFLOAT3 p0 = { pos.x + cosf(angle0) * radius, pos.y + yOffset, pos.z + sinf(angle0) * radius };
			XMFLOAT3 p1 = { pos.x + cosf(angle1) * radius, pos.y + yOffset, pos.z + sinf(angle1) * radius };

			// 地面の高さに合わせる（オプション）
			// p0.y = terrain->GetHeight(p0.x, p0.z) + yOffset;
			// p1.y = terrain->GetHeight(p1.x, p1.z) + yOffset;

			ImVec2 s0, s1;
			if (WorldToScreen(p0, view, proj, screenSize, s0) &&
				WorldToScreen(p1, view, proj, screenSize, s1))
			{
				dl->AddLine(s0, s1, color, 2.0f);
			}
		}
	}
}

void DebugSystem::DrawDangerMapOverlay()
{
	// パス描画と同じく、現在のシーン環境から必要なオブジェクト群のインスタンスを取得します
	Scene* scene = Manager::GetScene();
	auto camera = scene ? scene->GetGameObject<Camera>() : nullptr;
	auto sand = scene ? scene->GetGameObject<SandField>() : nullptr;
	if (scene == nullptr || camera == nullptr || sand == nullptr) return;

	// 地形データを表すTerrainDataを取得し、無効なら終了します
	TerrainData* terrain = sand->GetTerrain();
	if (terrain == nullptr) return;

	// ImGuiの描画リストやカメラ行列・画面サイズなど、3D→2D変換に必要なデータを準備します
	const ImGuiIO& io = ImGui::GetIO();
	const XMMATRIX view = camera->GetViewMatrix();
	const XMMATRIX proj = camera->GetProjMatrix();
	const ImVec2 screenSize = io.DisplaySize;
	ImDrawList* dl = ImGui::GetBackgroundDrawList();

	// カメラの位置と向いている方向ベクトルを取得します
	const XMFLOAT3 camPos = camera->GetPosition();
	const XMFLOAT3 camFwd = camera->GetForward();
	
	// カメラの少し（10.0f分）前方となる注視点(focusPos)を計算します。高さは地面(y=0)とします。
	const XMFLOAT3 focusPos =
	{
		camPos.x + camFwd.x * 10.0f,
		0.0f,
		camPos.z + camFwd.z * 10.0f
	};

	// その注視点が、地形グリッド（Cell）上のどこに位置するかを調べます
	const Cell c = NavGrid::WorldToCell(focusPos, terrain);
	
	// 注視点のセルを中心に、前後左右何セル分までを描画するか（描画半径）を定数から取得します
	constexpr int R = kDangerDrawRadius;
	
	// 各マス目を描画する際の、四角形の半分のサイズ（少しスキマを空けるための係数を乗算）を計算します
	const float halfCell = sand->GetCellSize() * kDangerCellDrawRatio;

	// 描画する範囲（Z軸：奥から手前）のループを回します
	for (int dz = c.z - R; dz <= c.z + R; ++dz)
	{
		// 描画する範囲（X軸：左から右）のループを回します
		for (int dx = c.x - R; dx <= c.x + R; ++dx)
		{
			// 指定したセル座標が、地形データの範囲を超えて（外側に）いないかチェックします
			if (!terrain->IsCellInBounds(dx, dz)) continue;
			
			// そのセルに設定されている「危険度（0.0〜1.0程度）」を取得します
			const float danger = terrain->GetDanger(dx, dz);
			
			// 危険度がごくわずか（0.05以下）なら、見栄えと負荷軽減のため描画をスキップします
			if (danger > 0.05f)
			{
				// セルの中心のワールド座標を取得し、描画用にY座標を少し持ち上げる
				// セルのインデックス(dx, dz)から実際のワールド座標に変換し、地形より少しだけ上に浮かします
				XMFLOAT3 wPos;
				wPos.x = terrain->CellToWorldX(dx);
				wPos.z = terrain->CellToWorldZ(dz);
				wPos.y = terrain->GetHeight(dx, dz) + kDangerOverlayYOffset;

				// セルを示す四角形の4つの頂点（四隅）を計算する
				// 中心座標から、先ほど計算した halfCell 分のオフセットを足し引きし、平面の4頂点を作ります
				const XMFLOAT3 q0 = { wPos.x - halfCell, wPos.y, wPos.z - halfCell };
				const XMFLOAT3 q1 = { wPos.x + halfCell, wPos.y, wPos.z - halfCell };
				const XMFLOAT3 q2 = { wPos.x + halfCell, wPos.y, wPos.z + halfCell };
				const XMFLOAT3 q3 = { wPos.x - halfCell, wPos.y, wPos.z + halfCell };

				ImVec2 s0, s1, s2, s3;
				// 4頂点すべての座標変換に成功した場合、四角形を描画する
				if (WorldToScreen(q0, view, proj, screenSize, s0) &&
					WorldToScreen(q1, view, proj, screenSize, s1) &&
					WorldToScreen(q2, view, proj, screenSize, s2) &&
					WorldToScreen(q3, view, proj, screenSize, s3))
				{
					// 危険度（danger: 0.0～1.0）に応じて黄(控えめ)→赤(強い)にグラデーションさせる
					// 色の基本を黄色(R:255, G:255, B:0)にしておきます
					int r = 255, g = 255, b = 0;
					
					// 透明度も危険度が高いほど濃くする
					// dangerが高い（1.0に近い）ほど、不透明でくっきり表示されるようにアルファ値(a)を計算します
					const int a = 120 + static_cast<int>(135.0f * danger);
					
					if (danger < 0.5f)
					{
						// 危険度がまだ低めの場合は、G成分を少しずつ減らして「ややオレンジがかった黄色」にします
						g = 255 - static_cast<int>(127.0f * danger * 2.0f);
					}
					else
					{
						// 危険度が高い場合は、G成分をさらに減らして最終的に「真っ赤」に近づけます
						g = 128 - static_cast<int>(128.0f * (danger - 0.5f) * 2.0f);
					}
					
					// 色の値が 0〜255 を超えないように範囲内にクリッピング（制限）します
					r = std::clamp(r, 0, 255);
					g = std::clamp(g, 0, 255);
					
					// 計算した色と4つの2D頂点情報を使って、画面上に塗りつぶされた四角形（QuadFilled）を描画します
					dl->AddQuadFilled(s0, s1, s2, s3, IM_COL32(r, g, b, a));
				}
			}
		}
	}
}

void DebugSystem::DrawDebugInfoWindow()
{
	// 各種ゲーム内コンポーネントを取得します
	Scene* scene = Manager::GetScene();
	auto player = scene ? scene->GetGameObject<Player>() : nullptr;
	auto camera = scene ? scene->GetGameObject<Camera>() : nullptr;
	auto sand = scene ? scene->GetGameObject<SandField>() : nullptr;

#ifdef _DEBUG
	const auto drawFootprintControls = [](SandField& sand)
	{
		auto& footprints = sand.Footprints();
		auto& s = footprints.Options();
		const char* renderingMethods[]{"Individual Stamps","Deformation Map"};
		int rendering = static_cast<int>(s.rendering);
		ImGui::TextWrapped("%s", "Footprint rendering method");
		ImGui::SetNextItemWidth(-FLT_MIN);
		if (ImGui::Combo("##Footprint rendering method",&rendering,renderingMethods,IM_ARRAYSIZE(renderingMethods)))
			s.rendering = static_cast<FootprintRendering>(rendering);
		ImGui::SetItemTooltip("方式・解像度の切り替えで現在の足跡を消去します。変形マップの接触判定にはBを使います。");
		const bool map = s.rendering == FootprintRendering::DeformationMap;
		ImGui::Text("Contact method: %s",map || s.method == FootprintMethod::SoleBox ?
			"B: Sole OBB" : "A: Toe and heel points");
		ImGui::Checkbox("Player footprints", &s.actors[0]);
		ImGui::SetItemTooltip("プレイヤーの靴底型を表示・生成します。変形マップでは種類切り替え時に過去の圧痕を消します。");
		ImGui::SameLine();
		ImGui::Checkbox("Monkey footprints", &s.actors[1]);
		ImGui::SetItemTooltip("猿の足裏型を表示・生成します。変形マップでは種類切り替え時に過去の圧痕を消します。");
		const auto slider = [](const char* name, float& value, float min, float max, const char* help) {
			ImGui::PushID(name);
			ImGui::TextWrapped("%s", name);
			ImGui::SetNextItemWidth(-FLT_MIN);
			ImGui::SliderFloat("##value", &value, min, max, "%.3f", ImGuiSliderFlags_AlwaysClamp);
			ImGui::SetItemTooltip("%s", help);
			ImGui::PopID();
		};
		if (map && ImGui::TreeNode("Deformation Map"))
		{
			constexpr int sizes[]{1024,2048,4096,8192};
			const char* labels[]{"1024","2048","4096","8192 (budget check)"};
			int selected = s.mapResolution == 8192 ? 3 : s.mapResolution == 2048 ? 1 : s.mapResolution == 1024 ? 0 : 2;
			ImGui::TextWrapped("%s", "Resolution");
			ImGui::SetNextItemWidth(-FLT_MIN);
			if (ImGui::Combo("##Resolution",&selected,labels,IM_ARRAYSIZE(labels))) s.mapResolution = sizes[selected];
			ImGui::SetItemTooltip("地形全域の変形マップの解像度です。変更すると圧痕を消去します。8192はGPUメモリ予算により4096に切り替わります。");
			ImGui::Checkbox("Partial Contact",&s.partialContact);
			ImGui::SetItemTooltip("足裏9点から滑らかな接触範囲を作ります。変更は以後の描き込みに反映されます。");
			slider("Imprint Depth",s.mapDepth,.15f,2.f,"変形マップから算出する凹みの深さです。");
			slider("Trace Strength",s.traceStrength,0.f,1.f,"接地したまま移動した区間の圧痕の強さです。0では移動区間への描き込みを抑えます。");
			slider("Edge Softness",s.mapSoftness,.025f,.35f,"これから描き込む足形の境界幅です。");
			auto& deformation = footprints.Deformation();
			const auto& work = deformation.CurrentActivity();
			ImGui::Text("%s | %d x %d | %.0f MiB",deformation.Status(),deformation.Resolution(),deformation.Resolution(),
				double(deformation.Resolution())*deformation.Resolution()*4.0/(1024.0*1024.0));
			ImGui::Text("Stamp / edit dispatches: %u / %u",work.stamps,work.edits);
			ImGui::Text("Stamp / edit texels: %llu / %llu",static_cast<unsigned long long>(work.stampTexels),
				static_cast<unsigned long long>(work.editTexels));
			static bool preview = false;
			ImGui::Checkbox("Grayscale preview",&preview);
			ImGui::SetItemTooltip("ワールド全域の圧痕を濃淡で表示します。表示中は専用のプレビューテクスチャを更新します。");
			if (preview)
				if (auto* srv = deformation.Preview(footprints.DeformationTiming()))
					ImGui::Image((ImTextureID)(intptr_t)srv,{256,256},{0,1},{1,0});
			ImGui::TreePop();
		}
		if (ImGui::TreeNode("Footprint appearance"))
		{
			const char* looks[]{"Footprint Baseline", "Footprint Soft", "Footprint Natural", "Footprint Strong"};
			for (int i = 0; i < IM_ARRAYSIZE(looks); ++i)
				if (ImGui::SmallButton(looks[i])) footprints.ApplyLook(static_cast<FootprintLook>(i));
			slider("Lifetime (s)", s.lifetime, 2.f, 40.f, "発生から消滅するまでの秒数です。");
			slider("Fade (s)", s.fade, .15f, 15.f, "寿命の末尾のこの時間で凹凸と色差を弱めます。");
			const char* shapeNames[]{"Baseline","Simple Foot","Detailed Foot"};
			int shape = static_cast<int>(s.shape);
			ImGui::TextWrapped("%s", "Footprint shape");
			ImGui::SetNextItemWidth(-FLT_MIN);
			if (ImGui::Combo("##Footprint shape",&shape,shapeNames,IM_ARRAYSIZE(shapeNames)))
				s.shape = static_cast<FootprintShape>(shape);
			ImGui::SetItemTooltip("描画用の足形を切り替えます。接地判定のOBB寸法には影響しません。");
			const char* slidingNames[]{"Baseline","Continuous Trace"};
			int sliding = static_cast<int>(s.sliding);
			ImGui::BeginDisabled(map);
			ImGui::TextWrapped("%s", "Footprint sliding");
			ImGui::SetNextItemWidth(-FLT_MIN);
			if (ImGui::Combo("##Footprint sliding",&sliding,slidingNames,IM_ARRAYSIZE(slidingNames)))
				s.sliding = static_cast<FootprintSliding>(sliding);
			ImGui::SetItemTooltip("B方式の接地中の移動と回転を、砂面に残る短い区間として描きます。");
			if (s.sliding == FootprintSliding::Continuous)
			{
				slider("Trace segment spacing",s.traceSpacing,.07f,.22f,"擦れ跡を確定する移動間隔です。");
				slider("Trace strength",s.traceStrength,0.f,1.f,"擦れた砂の凹凸と表面変化の強さです。");
				const auto traces = std::count_if(footprints.Marks().begin(),footprints.Marks().end(),
					[](const auto& mark){ return mark.trace; });
				ImGui::Text("Retained trace segments: %zu",static_cast<size_t>(traces));
			}
			ImGui::EndDisabled();
			slider("Shoe width", s.size[0].x, .08f, .60f, "プレイヤーの靴底の幅です。ワールド単位。");
			slider("Shoe length", s.size[0].y, .10f, .85f, "プレイヤーの靴底の長さです。ワールド単位。");
			slider("Shoe relief", s.relief[0], 0.f, 2.f, "プレイヤーだけの凹みと縁の倍率です。");
			slider("Monkey width", s.size[1].x, .08f, .60f, "猿の足裏の幅です。ワールド単位。");
			slider("Monkey length", s.size[1].y, .10f, .85f, "猿の足裏の長さです。ワールド単位。");
			slider("Monkey relief", s.relief[1], 0.f, 2.f, "猿だけの凹みと縁の倍率です。");
			slider("Depression", s.depression, 0.f, .10f, "踏み込んだ部分の法線を変える強さです。物理地形は変わりません。");
			slider("Raised rim", s.rim, 0.f, .04f, "押し出された砂の縁を強調します。");
			slider("Color change", s.color, 0.f, .15f, "足跡内部の砂色を相対的に暗くする量です。");
			slider("Micro normal reduction", s.micro, 0.f, 1.f, "圧縮された部分で砂粒の細かな法線を弱めます。");
			slider("Ripple reduction", s.ripple, 0.f, 1.f, "足跡の中だけ風紋の法線を弱めます。");
			slider("Glitter reduction", s.glitter, 0.f, 1.f, "足跡の中だけ砂粒の反射を弱めます。");
			slider("Roughness offset", s.roughness, -.20f, .20f, "GGXの粗さに加える値です。0で変化しません。");
			ImGui::TreePop();
		}
		if (!map && ImGui::TreeNode("Individual stamp limits"))
		{
			const auto activeCount = std::count_if(footprints.Marks().begin(), footprints.Marks().end(),
				[](const auto& mark) { return mark.held; });
			ImGui::Text("Marks: %zu active / %zu total", static_cast<size_t>(activeCount), footprints.Marks().size());
			ImGui::SliderInt("Maximum marks", &s.maximum, 16, SandFootprints::MaxMarks);
			ImGui::SetItemTooltip("接地中の凹みのため、確定済みの古い足跡から整理します。上限を下げても接地中のものは離地まで保持します。");
			ImGui::TreePop();
		}
		if (ImGui::TreeNode("Footprint contact"))
		{
			const char* methods[]{"A: Toe and heel points", "B: Sole OBB"};
			ImGui::BeginDisabled(map);
			int method = static_cast<int>(s.method);
			ImGui::TextWrapped("%s", "Contact detection method");
			ImGui::SetNextItemWidth(-FLT_MIN);
			if (ImGui::Combo("##Contact detection method", &method, methods, IM_ARRAYSIZE(methods)))
				s.method = static_cast<FootprintMethod>(method);
			ImGui::SetItemTooltip("Aは従来の近似点、Bは足ボーンに追従する底面9点を描画面と比較します。");
			ImGui::EndDisabled();
			if (map || s.method == FootprintMethod::SoleBox)
			{
				for (int i = 0; i < 2; ++i)
				{
					ImGui::PushID(i);
					if (ImGui::TreeNode(i == 0 ? "Player sole box" : "Monkey sole box"))
					{
						auto& p = s.sole[i];
						slider("Width", p.width, .05f, .45f, "判定箱の横幅。ワールド単位。");
						slider("Length", p.length, .10f, .65f, "判定箱の長さ。ワールド単位。");
						slider("Thickness", p.thickness, .005f, .080f, "底面から上方向への厚みです。接触には底面を使います。");
						slider("Sole contact gap", p.enter, .005f, .065f, "新規接触として扱う、描画面からの高さの上限です。");
						p.exit = std::max(p.enter, p.exit);
						slider("Sole release gap", p.exit, p.enter, .10f, "接地を維持できる高さの上限です。");
						ImGui::TextWrapped("%s", "Offset (right/up/forward)");
						ImGui::SetNextItemWidth(-FLT_MIN);
						ImGui::SliderFloat3("##Sole offset", &p.offset.x, -.12f, .12f, "%.3f");
						ImGui::SetItemTooltip("モデルに合わせた底面中心からの追加移動です。");
						XMFLOAT3 degrees{XMConvertToDegrees(p.rotation.x), XMConvertToDegrees(p.rotation.y),
							XMConvertToDegrees(p.rotation.z)};
						ImGui::TextWrapped("%s", "Rotation (degrees)");
						ImGui::SetNextItemWidth(-FLT_MIN);
						if (ImGui::SliderFloat3("##Sole rotation", &degrees.x, -30.f, 30.f, "%.1f"))
							p.rotation = {XMConvertToRadians(degrees.x), XMConvertToRadians(degrees.y), XMConvertToRadians(degrees.z)};
						ImGui::SetItemTooltip("足裏のローカル基準からの追加回転です。");
						ImGui::TreePop();
					}
					ImGui::PopID();
				}
				slider("Sole penetration limit", s.solePenetration, .015f, .10f, "深いめり込みを接触から除外します。");
				slider("Sole follow radius", s.soleFollow, .015f, .12f, "Bで大きな位置補正として診断に出す距離です。消去・砂操作後、別の位置への移動を判断する距離にも使います。");
				slider("Sole position deadband", s.soleDeadband, .001f, .02f, "微小な足の揺れによる更新を抑えます。");
			}
			else
			{
				slider("Lift hysteresis", s.contactRise, .02f, .18f, "接地を維持する高さの余裕です。靴底と足裏で実測した異なる倍率を使用します。");
				slider("Displacement tolerance", s.contactTolerance, .04f, .55f, "つま先・かかとの近似点が砂面へ潜りすぎたサンプルを除く許容差です。");
			}
			slider("Minimum speed", s.minimumSpeed, .05f, 2.f, "足が接地したまま踏み直したかを確認する足裏の速度です。着地や初回接地には適用しません。");
			slider("Minimum interval (s)", s.minimumInterval, .04f, .55f, "接地を保ったままの踏み直しを連続検出しないための間隔です。");
			slider("Minimum spacing", s.minimumSpacing, .05f, .50f, "接地した足の踏み直しを判定する基準距離です。着地を直接制限しません。");
			ImGui::TreePop();
		}
		if (map && ImGui::TreeNode("Player downhill comparison"))
		{
			const char* playerPresets[]{"Current","Downhill Contact Imprint"};
			int playerPreset = static_cast<int>(s.playerDownhill);
			ImGui::TextWrapped("%s", "Player downhill preset");
			ImGui::SetNextItemWidth(-FLT_MIN);
			if (ImGui::Combo("##Player downhill preset",&playerPreset,playerPresets,IM_ARRAYSIZE(playerPresets)))
			{
				s.playerDownhill = static_cast<PlayerDownhillPreset>(playerPreset);
				s.downhillGrade = .10f;
			}
			ImGui::SetItemTooltip("プレイヤーの変形マップだけを比較します。接地開始と停止時の圧痕を残し、下り中の追加描き込みを抑えます。");
			if (ImGui::TreeNode("Player downhill settings"))
			{
				slider("Minimum downhill grade",s.downhillGrade,.04f,.40f,"進行方向の物理地形の落差を水平移動量で割った値です。接地の閾値は変更しません。");
				ImGui::TreePop();
			}
			ImGui::TreePop();
		}
		if (map && ImGui::TreeNode("Monkey footprint comparison"))
		{
			const char* monkeyPresets[]{"Current","Spaced","Per Contact","Reduced Trace","Recommended"};
			int monkeyPreset = static_cast<int>(s.monkeyMap.preset);
			ImGui::TextWrapped("%s", "Monkey Footprint Preset");
			ImGui::SetNextItemWidth(-FLT_MIN);
			if (ImGui::Combo("##Monkey Footprint Preset",&monkeyPreset,monkeyPresets,IM_ARRAYSIZE(monkeyPresets)))
				footprints.ApplyMonkeyPreset(static_cast<MonkeyFootprintPreset>(monkeyPreset));
			ImGui::SetItemTooltip("猿の変形マップだけに適用します。すでに残った圧痕はそのままです。比較する場合は消去して踏み直してください。");
			if (ImGui::TreeNode("Monkey footprint settings"))
			{
				auto& monkey = s.monkeyMap;
				ImGui::Checkbox("Hold imprint per contact",&monkey.holdContact);
				ImGui::SetItemTooltip("接地開始位置に凹みを維持し、接触マスクは同じ凹みへ補完します。");
				ImGui::BeginDisabled(monkey.holdContact);
				slider("Minimum distance",monkey.spacing,0.f,.80f,"接地中の追加圧痕に必要なXZ平面上の移動距離です。着地には適用しません。");
				slider("Minimum time (s)",monkey.interval,0.f,.50f,"接地中の追加圧痕の時間間隔です。着地には適用しません。");
				ImGui::Checkbox("Monkey traces",&monkey.trace);
				ImGui::SetItemTooltip("猿の移動・回転区間を描き込みます。OFFでも着地の凹みは残ります。");
				bool shared = monkey.traceStrength < 0.f;
				if (ImGui::Checkbox("Use shared trace strength",&shared)) monkey.traceStrength = shared ? -1.f : s.traceStrength;
				if (!shared)
					slider("Monkey trace strength",monkey.traceStrength,0.f,1.f,"猿の擦れ跡の強さです。0では移動中の擦れ跡を描きません。");
				ImGui::EndDisabled();
				ImGui::TreePop();
			}
			ImGui::TreePop();
		}
		if (ImGui::TreeNode("Footprint shade comparison"))
		{
			const char* shadePresets[]{"Baseline","Base Color Contrast","Local Ambient Occlusion","Combined"};
			int shadePreset = static_cast<int>(s.shadePreset);
			ImGui::TextWrapped("%s", "Footprint shade preset");
			ImGui::SetNextItemWidth(-FLT_MIN);
			if (ImGui::Combo("##Footprint shade preset",&shadePreset,shadePresets,IM_ARRAYSIZE(shadePresets)))
				footprints.ApplyShadePreset(static_cast<FootprintShadePreset>(shadePreset));
			ImGui::SetItemTooltip("Generated PBR Sandで、既にある圧痕の陰影を切り替えます。足跡の位置や猿の設定は変わりません。");
			if (ImGui::TreeNode("Footprint shade settings"))
			{
				slider("Base color contrast",s.shadeColor,0.f,.30f,"圧痕内部の砂色を少し暗くします。効果は影の中で強くなります。");
				slider("Local ambient occlusion",s.shadeAo,0.f,.40f,"圧痕の環境光のみを局所的に弱めます。直接光や影は追加しません。");
			ImGui::TreePop();
			}
			ImGui::TreePop();
		}
		if (ImGui::TreeNode("Footprint recording"))
		{
			static bool monkeys = false;
			auto& recorder = FootprintRecording::Get();
			ImGui::BeginDisabled(recorder.Recording() || recorder.Pending());
			ImGui::Checkbox("Include monkeys", &monkeys);
			ImGui::SetItemTooltip("既定ではプレイヤーだけを記録します。猿を含めると記録行数の上限に早く達します。");
			if (ImGui::Button("Start recording")) recorder.Start(sand,monkeys);
			ImGui::EndDisabled();
			ImGui::SameLine();
			ImGui::BeginDisabled(!recorder.Recording() && !recorder.Pending());
			if (ImGui::Button("Stop and export")) recorder.StopAndExport();
			ImGui::EndDisabled();
			ImGui::Text("Recording status: %s",recorder.Status().c_str());
			ImGui::Text("Recorded frames: %zu / %zu",recorder.Frames(),FootprintRecording::FrameLimit);
			if (recorder.Truncated())
				ImGui::TextWrapped("Recording incomplete. Dropped actor rows: %zu. Dropped events: %zu.",
					recorder.DroppedActors(),recorder.DroppedEvents());
			ImGui::TextWrapped("Output path: %s",recorder.OutputPath().empty() ?
				FootprintRecording::DefaultDirectory() : recorder.OutputPath().c_str());
			ImGui::TreePop();
		}
		if (ImGui::TreeNode("Footprint diagnostics"))
		{
			ImGui::Checkbox("Show diagnostics", &footprints.showDiagnostics);
			ImGui::SetItemTooltip("足跡の中心・向きと、左右の足の接地候補をゲーム画面上に表示します。");
			ImGui::Checkbox("Sole wireframes", &footprints.showSoleBoxes);
			ImGui::Checkbox("Sole samples / sand", &footprints.showSoleSamples);
			ImGui::Checkbox("Active centers / headings", &footprints.showActiveMarks);
			ImGui::Checkbox("Persistent centers / headings", &footprints.showPersistentMarks);
			ImGui::TreePop();
		}
	};

	const auto drawFootprintOverlay = [](SandField& sand, Camera* camera)
	{
		auto& footprints = sand.Footprints();
		const auto& s = footprints.Options();
		if (!footprints.showDiagnostics) return;
		if (camera == nullptr) return;

		const auto view = camera->GetViewMatrix(), projection = camera->GetProjMatrix();
		const auto screen = ImGui::GetIO().DisplaySize;
		auto* overlay = ImGui::GetForegroundDrawList();
		for (const auto& mark : footprints.Marks())
		{
			if (mark.held ? !footprints.showActiveMarks : !footprints.showPersistentMarks) continue;
			if (mark.trace && s.sliding == FootprintSliding::Baseline) continue;
			XMFLOAT3 center = mark.center;
			center.y = sand.GetFootprintDisplayHeight(center);
			XMFLOAT3 tip{center.x + .30f * mark.forward.x, center.y, center.z + .30f * mark.forward.z};
			tip.y = sand.GetFootprintDisplayHeight(tip);
			ImVec2 a, b;
			const ImU32 color = mark.kind == FootprintKind::Player ? IM_COL32(255, 216, 111, 255) : IM_COL32(115, 224, 251, 255);
			if (WorldToScreen(center, view, projection, screen, a) && WorldToScreen(tip, view, projection, screen, b))
			{
				overlay->AddCircleFilled(a, 2.f, color);
				overlay->AddLine(a, b, color, 1.5f);
				if (mark.trace)
				{
					ImVec2 start;
					if (WorldToScreen(mark.traceStart,view,projection,screen,start))
						overlay->AddLine(start,a,IM_COL32(210,143,255,255),2.f);
					continue;
				}
				overlay->AddText(b, color, mark.held ? (mark.left ? "L active" : "R active") :
					(mark.left ? "L trail" : "R trail"));
			}
		}
		for (const auto& probe : footprints.Probes())
		{
			if (probe.hasBox)
			{
				const ImU32 contactColor = IM_COL32(113, 255, 155, 255);
				const ImU32 airColor = IM_COL32(255, 130, 123, 255);
				const ImU32 boundaryColor = IM_COL32(255, 223, 90, 255);
				if (footprints.showSoleBoxes)
				{
					const ImU32 wire = probe.down && probe.result != FootprintResult::Obstacle ? contactColor :
						(probe.boundaryMask && probe.bodyOnSand && probe.result != FootprintResult::Obstacle ? boundaryColor : airColor);
					for (int i = 0; i < 8; ++i)
						for (int axis : {1, 2, 4})
						{
							if (i & axis) continue;
							ImVec2 a,b;
							if (WorldToScreen(probe.corners[i], view, projection, screen, a) &&
								WorldToScreen(probe.corners[i | axis], view, projection, screen, b))
								overlay->AddLine(a, b, wire);
						}
				}
				if (footprints.showSoleSamples)
					for (int i = 0; i < 9; ++i)
					{
						const unsigned bit = 1u << i;
						ImVec2 point, surface;
						if (!WorldToScreen(probe.samples[i], view, projection, screen, point)) continue;
						const ImU32 color = probe.contactMask & bit ? contactColor :
							(probe.boundaryMask & bit ? boundaryColor : airColor);
						overlay->AddCircleFilled(point, 2.5f, color);
						if ((probe.validMask & bit) && WorldToScreen(probe.surfacePoints[i], view, projection, screen, surface))
						{
							overlay->AddLine(point, surface, color);
							overlay->AddCircle(surface, 2.f, color);
						}
					}
			}
			ImVec2 where;
			if (!WorldToScreen(probe.position, view, projection, screen, where)) continue;
			const ImU32 color = probe.down ? IM_COL32(113, 255, 155, 255) : IM_COL32(255, 130, 123, 255);
			overlay->AddCircle(where, 4.f, color);
			char label[176];
			if (probe.hasReference && (probe.referenceHeld ? footprints.showActiveMarks : footprints.showPersistentMarks))
			{
				ImVec2 markAt;
				if (WorldToScreen(probe.referenceCenter,view,projection,screen,markAt))
				{
					const ImU32 line = IM_COL32(209,164,255,255);
					overlay->AddLine(where,markAt,line,1.5f);
					std::snprintf(label,sizeof(label),"XZ %.3f",std::hypot(probe.position.x-probe.referenceCenter.x,
						probe.position.z-probe.referenceCenter.z));
					overlay->AddText(markAt,line,label);
				}
			}
			overlay->AddText({where.x+5.f,where.y+(probe.left ? -39.f : 30.f)},color,probe.decision);
			if (probe.hasBox)
				std::snprintf(label, sizeof(label), "%c %s/%s %d/9 d=%+.3f corr=%+.3f G/U/F %u/%u/%u",
					probe.left ? 'L' : 'R', FootprintResultName(probe.result), SoleContactName(probe.soleContact),
					std::popcount(probe.contactMask), probe.gap, probe.heightCorrection, probe.generated, probe.updated, probe.finalized);
			else if (probe.measured)
				std::snprintf(label, sizeof(label), "%c %s  d=%+.3f  move=%.3f  #%u",
					probe.left ? 'L' : 'R', FootprintResultName(probe.result), probe.gap, probe.travel, probe.generated);
			else
				std::snprintf(label, sizeof(label), "%c %s  #%u", probe.left ? 'L' : 'R',
					FootprintResultName(probe.result), probe.generated);
			const float textY = where.y + (probe.left ? -26.f : 4.f);
			overlay->AddText({where.x + 5.f, textY}, color, label);
			const char* bodyLabel = probe.bodyOnSand ? "sand" : "no sand support";
			if (probe.nextAnimation.empty())
				std::snprintf(label, sizeof(label), "%s %d  %s", probe.animation.c_str(), probe.frame, bodyLabel);
			else
				std::snprintf(label, sizeof(label), "%s %d  -> %s %d  %.0f%%  %s", probe.animation.c_str(), probe.frame,
					probe.nextAnimation.c_str(), probe.nextFrame, probe.blend * 100.f, bodyLabel);
			overlay->AddText({where.x + 5.f, textY + 13.f}, color, label);
		}
	};
#endif

	static bool s_showCollider = false;

	// 時間系の値は0.5秒間集計し、平均と最大をまとめて更新する。
	// 回数系は集計更新時の直近フレームを保持する。
	struct PerformanceDisplayState
	{
		Scene* scene = nullptr;
		float elapsedSec = 0.0f;
		int sampleCount = 0;
		double frameMsSum = 0.0;
		double frameMsMax = 0.0;
		double collisionMsSum = 0.0;
		double collisionMsMax = 0.0;
		double displayedFrameMsAvg = 0.0;
		double displayedFrameMsMax = 0.0;
		double displayedCollisionMsAvg = 0.0;
		double displayedCollisionMsMax = 0.0;
		CollisionDebugStats displayedStats{};
	};
	static PerformanceDisplayState s_performance{};

	if (s_performance.scene != scene)
	{
		s_performance = {};
		s_performance.scene = scene;
	}

	if (scene != nullptr)
	{
		constexpr float kDISPLAY_UPDATE_INTERVAL_SEC = 0.5f;
		const CollisionDebugStats& currentStats = scene->GetCollisionDebugStats();
		const double currentFrameMs = static_cast<double>(Manager::GetDeltaTime()) * 1000.0;

		s_performance.elapsedSec += ImGui::GetIO().DeltaTime;
		++s_performance.sampleCount;
		s_performance.frameMsSum += currentFrameMs;
		s_performance.frameMsMax = std::max(s_performance.frameMsMax, currentFrameMs);
		s_performance.collisionMsSum += currentStats.collisionTimeMs;
		s_performance.collisionMsMax = std::max(s_performance.collisionMsMax, currentStats.collisionTimeMs);

		// 最初のフレームから値を表示し、その後は0.5秒ごとに安定した値へ更新する。
		if (s_performance.displayedFrameMsAvg <= 0.0)
		{
			s_performance.displayedFrameMsAvg = currentFrameMs;
			s_performance.displayedFrameMsMax = currentFrameMs;
			s_performance.displayedCollisionMsAvg = currentStats.collisionTimeMs;
			s_performance.displayedCollisionMsMax = currentStats.collisionTimeMs;
			s_performance.displayedStats = currentStats;
		}

		if (s_performance.elapsedSec >= kDISPLAY_UPDATE_INTERVAL_SEC)
		{
			const double sampleCount = static_cast<double>(s_performance.sampleCount);
			s_performance.displayedFrameMsAvg = s_performance.frameMsSum / sampleCount;
			s_performance.displayedFrameMsMax = s_performance.frameMsMax;
			s_performance.displayedCollisionMsAvg = s_performance.collisionMsSum / sampleCount;
			s_performance.displayedCollisionMsMax = s_performance.collisionMsMax;
			s_performance.displayedStats = currentStats;

			s_performance.elapsedSec = 0.0f;
			s_performance.sampleCount = 0;
			s_performance.frameMsSum = 0.0;
			s_performance.frameMsMax = 0.0;
			s_performance.collisionMsSum = 0.0;
			s_performance.collisionMsMax = 0.0;
		}
	}
	
	// 「Debug Information」という名前のImGuiウィンドウを作成して描画を開始します
	ImGui::Begin("Debug Information");

#ifdef _DEBUG
	if (sand != nullptr) DrawIntegratedSandPresets(*sand, dynamic_cast<SceneInGame*>(scene));
	if (ImGui::CollapsingHeader("Particle Rendering"))
	{
		int mode = static_cast<int>(ParticleEmitter::GetRenderingMode());
		if (ImGui::Combo("Rendering method##particles", &mode, "Baseline\0Instanced\0"))
			ParticleEmitter::SetRenderingMode(static_cast<ParticleEmitter::RenderingMode>(mode));
		ImGui::SetItemTooltip("Baselineは粒子ごと、Instancedは同じエミッタを1回で描画します。発生や寿命は同じです。");
	}
	if (sand != nullptr && ImGui::CollapsingHeader("Sand Material Comparison"))
		DrawSandMaterialComparison(*sand);
	if (sand != nullptr && ImGui::CollapsingHeader("Footprints"))
	{
		ImGui::PushID("FootprintControls");
		drawFootprintControls(*sand);
		ImGui::PopID();
	}
	if (sand != nullptr) drawFootprintOverlay(*sand, camera);
#endif

#ifdef _DEBUG
	if (sand != nullptr && ImGui::CollapsingHeader("Sand Surface Comparison"))
	{
		using SandSurface::Interpolation;
		const char* modes[] = { "Triangles", "Bilinear", "Bicubic (monotone)" };
		const char* subdivisions[] = { "1x", "2x", "4x", "8x" };
		int mode = static_cast<int>(sand->GetSurfaceInterpolation());
		const int currentSubdivision = sand->GetSurfaceSubdivision();
		int subdivisionIndex = currentSubdivision == 8 ? 3 : currentSubdivision == 4 ? 2 : currentSubdivision - 1;
		const bool modeChanged = ImGui::Combo("Height interpolation", &mode, modes, IM_ARRAYSIZE(modes));
		ImGui::SetItemTooltip("描画面だけに使う高さ補間です。接地判定は元の格子を参照します。");
		const bool subdivisionChanged = ImGui::Combo("Mesh subdivision", &subdivisionIndex,
			subdivisions, IM_ARRAYSIZE(subdivisions));
		ImGui::SetItemTooltip("各セルを指定倍率で細分化します。倍率を上げると描画・メッシュ更新の負荷が増えます。");
		static bool s_previewFailed = false;
		if (modeChanged || subdivisionChanged)
			s_previewFailed = !sand->SetSurfacePreview(static_cast<Interpolation>(mode), 1 << subdivisionIndex);
		if (s_previewFailed)
			ImGui::TextUnformatted("Could not create the preview buffers. Previous settings are active.");

		const int factor = sand->GetSurfaceSubdivision();
		const int cellsX = (sand->GetnWidth() - 1) * factor;
		const int cellsZ = (sand->GetnHeight() - 1) * factor;
		ImGui::Text("%.1f FPS | %d vertices | %d triangles",
			ImGui::GetIO().Framerate, (cellsX + 1) * (cellsZ + 1), 2 * cellsX * cellsZ);
		if (factor == 1)
			ImGui::TextUnformatted("1x uses only the original grid points.");
		else
			ImGui::Text("Last preview mesh CPU update: %.3f ms", sand->GetSurfaceUpdateMs());

		const auto& error = sand->GetSurfaceComparison();
		ImGui::TextUnformatted("Rendered mesh vs. gameplay height (absolute Y error)");
		ImGui::Text("Interior: max %.5f, mean %.5f (%d samples)",
			error.interior.maximum, error.interior.mean, error.interior.samples);
		ImGui::Text("Perimeter: max %.5f, mean %.5f (%d samples)",
			error.perimeter.maximum, error.perimeter.mean, error.perimeter.samples);
		if (!error.current) ImGui::TextUnformatted("Waiting for the next error sample.");
	}
#endif

	// オーバーレイ設定（パス・危険マップ・コライダ可視化の切り替え）
	// コライダの当たり判定の箱（AABB）を可視化するかどうかのチェックボックスを表示し、フラグを更新させます
	if (ImGui::Checkbox("Show Collider (AABB)", &s_showCollider))
	{
		BoxCollider::SetDebugDrawEnabled(s_showCollider);
	}

	ImGui::Separator();

	// 衝突最適化の変更前後を比較するための計測値
	if (scene != nullptr && ImGui::CollapsingHeader("Performance / Collision", ImGuiTreeNodeFlags_DefaultOpen))
	{
		const CollisionDebugStats& stats = s_performance.displayedStats;
		const double fps = s_performance.displayedFrameMsAvg > 0.0
			? 1000.0 / s_performance.displayedFrameMsAvg : 0.0;

		ImGui::Text("Frame       : %.2f ms avg / %.2f ms max (%.1f FPS)",
			s_performance.displayedFrameMsAvg, s_performance.displayedFrameMsMax, fps);
		ImGui::Text("Collision   : %.3f ms avg / %.3f ms max",
			s_performance.displayedCollisionMsAvg, s_performance.displayedCollisionMsMax);
		ImGui::Text("Colliders   : %d", stats.colliderCount);
		ImGui::Text("Pairs       : %d candidates / %d active",
			stats.candidatePairCount, stats.activePairCount);
		ImGui::Text("Filtered    : %d ignored / %d overlap",
			stats.filteredPairCount, stats.overlapPairCount);
		ImGui::Text("CheckHit    : %d", stats.checkHitCount);
		ImGui::Text("CCD tests   : %d", stats.ccdTestCount);
		ImGui::Text("Hits        : %d", stats.hitCount);
		ImGui::Text("Raycasts    : %d calls / %d collider tests",
			stats.raycastCount, stats.raycastColliderTestCount);
	}

	ImGui::Separator();

	// プレイヤー情報
	if (player != nullptr)
	{
		// プレイヤーが存在する場合は、現在の絶対座標（XYZ）と回転角度を取得してテキストで表示します
		const XMFLOAT3 p_pos = player->GetPosition();
		const XMFLOAT3 p_rot = player->GetRotation();
		ImGui::Text("Player  Pos : %.2f, %.2f, %.2f", p_pos.x, p_pos.y, p_pos.z);
		ImGui::Text("Player  Rot : %.2f, %.2f, %.2f", p_rot.x, p_rot.y, p_rot.z);
	}
	else
	{
		// プレイヤーが存在しなければ「(none)」と表示します
		ImGui::Text("Player: (none)");
	}

	// 敵の状態一覧
	if (scene != nullptr)
	{
		// シーンに存在する全ての敵クラスを取得します
		auto enemies = scene->GetGameObjects<Enemy>();
		if (!enemies.empty())
		{
			// 敵が1体以上存在する場合は何体いるかを表示します
			ImGui::Separator();
			ImGui::Text("Enemies: %d", static_cast<int>(enemies.size()));

			// 各敵について、今の状態（巡回中、逃避中など）を調べてツリーノードに表示します
			for (int i = 0; i < static_cast<int>(enemies.size()); ++i)
			{
				Enemy* enemy = enemies[i];

				// AIの現在のState（状態）を取得し、表示用の文字列に変換します
				const Enemy::State st = enemy->GetState();
				const char* stName = "UNKNOWN";
				switch (st)
				{
				case Enemy::State::NORMAL:       stName = "NORMAL";       break;
				case Enemy::State::ESCAPE:       stName = "ESCAPE";       break;
				case Enemy::State::CAPTURED:     stName = "CAPTURED";     break;
				}

				// センサー情報を取得（距離などの表示用）
				EnemySensor* sensor = enemy->GetComponent<EnemySensor>();
				float dist = 0.0f;
				bool inFov = false;
				if (sensor)
				{
					const auto& sd = sensor->GetSenseDebug();
					dist = sqrtf(sd.distSq);
					inFov = sd.inFov;
				}

				// ラベルに固定の個体IDを使用（これにより状態変化でもノードが閉じない）
				char label[128];
				sprintf_s(label, "[%s]##e%d", enemy->GetEnemyID().c_str(), i);

				if (ImGui::TreeNode(label))
				{
					// ツリーの内部に現在の状態や距離といった動的な情報を移動
					ImGui::Text("Status: %s", stName);
					ImGui::SameLine();
					ImGui::Text(" | Dist: %.1f%s", dist, inFov ? " (VISIBLE)" : "");
					// --- デバッグ用：状態操作 ---
					ImGui::Text("Debug Controls:");
					if (ImGui::Button("Reset AI & Path")) enemy->ResetAI();
					ImGui::SameLine();
					if (ImGui::Button("Force ESCAPE")) enemy->SetState(Enemy::State::ESCAPE);
					ImGui::SameLine();
					if (ImGui::Button("Force NORMAL")) enemy->SetState(Enemy::State::NORMAL);

					ImGui::Separator();

					// --- 個体名（ID）の編集 ---
					char idBuf[64];
					strcpy_s(idBuf, enemy->GetEnemyID().c_str());
					if (ImGui::InputText("Name/ID", idBuf, sizeof(idBuf)))
					{
						enemy->SetEnemyID(idBuf);
					}

					// --- 座標表示 ---
					const XMFLOAT3 pos = enemy->GetPosition();
					ImGui::Text("Current Pos : %.2f, %.2f, %.2f", pos.x, pos.y, pos.z);

					ImGui::Separator();
					ImGui::Text("Waypoints (Patrol Route):");

					// --- ウェイポイントリストの編集 ---
					auto& wps = enemy->GetWaypoints();
					int deleteIdx = -1;
					for (int k = 0; k < (int)wps.size(); ++k)
					{
						ImGui::PushID(k);
						float p[3] = { wps[k].x, wps[k].y, wps[k].z };
						char wpLabel[32]; sprintf_s(wpLabel, "Pt %d", k);
						if (ImGui::DragFloat3(wpLabel, p, 0.1f))
						{
							wps[k] = XMFLOAT3(p[0], p[1], p[2]);
						}
						ImGui::SameLine();
						if (ImGui::Button("Del")) { deleteIdx = k; }
						ImGui::PopID();
					}

					if (deleteIdx >= 0) wps.erase(wps.begin() + deleteIdx);

					// --- 自分の足元をウェイポイントに追加 ---
					if (ImGui::Button("Add Current Position as Waypoint"))
					{
						wps.push_back(pos);
					}

					ImGui::TreePop();
				}
			}

			ImGui::Separator();
			if (ImGui::Button("Save ALL Enemy Waypoints to JSON", ImVec2(-1, 0)))
			{
				const bool saved = SaveEnemyWaypoints();
				OutputDebugStringA(saved ? "Enemy waypoints saved.\n" : "Enemy waypoint save failed.\n");
			}
		}
	}

	ImGui::Separator();
	ImGui::Text("Camera: %s",    camera ? "OK" : "(none)");
	ImGui::Text("SandField: %s", sand   ? "OK" : "(none)");

	ImGui::End();
}

void DebugSystem::DrawStageEditorWindow()
{
	// 現在のシーン・カメラ・砂地形を取得する
	Scene* scene = Manager::GetScene();
	auto camera = scene ? scene->GetGameObject<Camera>() : nullptr;
	auto sand = scene ? scene->GetGameObject<SandField>() : nullptr;
	const ImGuiIO& io = ImGui::GetIO();

	// 現在のシーンがStageEditかどうか確認する
	const bool isStageEditScene = (dynamic_cast<SceneStageEdit*>(scene) != nullptr);
	
	static bool s_wasStageEdit = false;
	
	// エディットシーン以外ではエディタ機能を無効化して処理を打ち切る
	if (!isStageEditScene)
	{
		ClearStageEditReferences();
		s_stageEditScene = nullptr;
		s_editorEnabled = false;
		s_wasStageEdit = false;
		return;
	}

	if (s_stageEditScene != scene)
	{
		ClearStageEditReferences();
		s_stageEditScene = scene;
	}

	// 別のシーンから初めてStageEditへ遷移した瞬間にエディタを自動でONにする
	if (!s_wasStageEdit)
	{
		s_editorEnabled = true;
	}
	s_wasStageEdit = true;

	// 破棄済みのオブジェクトを管理リストから除去する
	CompactSpawnedProps();

	// エディタが有効な場合のみ各個別ウィンドウを表示する
	if (s_editorEnabled)
	{
		DrawCreateTab(scene);
		DrawHierarchyInspectorTab(scene);
		DrawSettingsTab(scene);
	}
}

void DebugSystem::DrawCreateTab(Scene* scene)
{
	// Createタブウィンドウを開始する
	ImGui::Begin("Stage Editor - Create");

	// エディタ機能有効フラグのチェックボックスと、モデルリスト更新ボタンを横並びで表示する
	ImGui::Checkbox("Enable Editor Features", &s_editorEnabled);
	ImGui::SameLine();
	if (ImGui::Button("Refresh Asset Models"))
	{
		// ボタンが押された場合、Asset/StagePropフォルダを再スキャンしてリストを更新する
		RefreshAssetModels();
	}
	ImGui::Separator();

	// Asset/StagePropフォルダに.objが存在する場合はモデル選択リストを表示する
	if (!s_assetModels.empty())
	{
		// 選択インデックスが範囲外にならないよう補正する
		if (s_assetModelIndex < 0) s_assetModelIndex = 0;
		if (s_assetModelIndex >= (int)s_assetModels.size()) s_assetModelIndex = (int)s_assetModels.size() - 1;

		// フィルタ入力欄を表示し、文字列でリストを絞り込めるようにする
		static char s_modelFilter[128] = "";
		ImGui::InputTextWithHint("Filter", "type to filter (filename/path)", s_modelFilter, (int)sizeof(s_modelFilter));

		// フィルタ適用後の表示件数をカウントして上部に案内表示する
		int shownCount = 0;
		{
			auto toLowerCount = [](std::string s)
			{
				for (char& c : s) c = (char)tolower((unsigned char)c);
				return s;
			};
			const std::string needleCount = toLowerCount(std::string(s_modelFilter));
			const bool useFilterCount = !needleCount.empty();
			if (!useFilterCount)
			{
				// フィルタが空の場合は全件が表示対象になる
				shownCount = (int)s_assetModels.size();
			}
			else
			{
				// フィルタ文字列が含まれるパスだけをカウントする
				for (int i = 0; i < (int)s_assetModels.size(); ++i)
				{
					const std::string hay = toLowerCount(s_assetModels[i]);
					if (hay.find(needleCount) == std::string::npos) continue;
					++shownCount;
				}
			}
		}
		ImGui::Text("Showing: %d / %d", shownCount, (int)s_assetModels.size());

		// スクロール可能な子ウィンドウにモデル一覧を表示する
		if (ImGui::BeginChild("ModelList", ImVec2(0, kListBoxHeight), true))
		{
			auto toLower = [](std::string s)
			{
				for (char& c : s) c = (char)tolower((unsigned char)c);
				return s;
			};
			const std::string needle = toLower(std::string(s_modelFilter));
			const bool useFilter = !needle.empty();

			if (!useFilter)
			{
				// フィルタなしの場合はImGuiListClipperで画面外の項目描画をスキップし、大量リストを高速に描画する
				ImGuiListClipper clipper;
				clipper.Begin((int)s_assetModels.size());
				while (clipper.Step())
				{
					for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i)
					{
						const bool selected = (i == s_assetModelIndex);
						// ファイル名のみを取り出して番号付きで表示ラベルを作る
						const std::string filename = std::filesystem::path(s_assetModels[i]).filename().string();
						const std::string display = std::to_string(i + 1) + ": " + filename;
						if (ImGui::Selectable((display + "##model" + std::to_string(i)).c_str(), selected))
						{
							// 選択された項目のインデックスを記憶する
							s_assetModelIndex = i;
						}
						// ホバー時にフルパスをツールチップで表示する
						if (ImGui::IsItemHovered())
						{
							ImGui::BeginTooltip();
							ImGui::TextUnformatted(s_assetModels[i].c_str());
							ImGui::EndTooltip();
						}
						if (selected) ImGui::SetItemDefaultFocus();
					}
				}
			}
			else
			{
				// フィルタ有りの場合はClipperを使わず全件を走査して、一致したもののみ表示する
				for (int i = 0; i < (int)s_assetModels.size(); ++i)
				{
					const std::string hay = toLower(s_assetModels[i]);
					if (hay.find(needle) == std::string::npos) continue;

					const bool selected = (i == s_assetModelIndex);
					const std::string filename = std::filesystem::path(s_assetModels[i]).filename().string();
					const std::string display = std::to_string(i + 1) + ": " + filename;
					if (ImGui::Selectable((display + "##model" + std::to_string(i)).c_str(), selected))
					{
						s_assetModelIndex = i;
					}
					if (ImGui::IsItemHovered())
					{
						ImGui::BeginTooltip();
						ImGui::TextUnformatted(s_assetModels[i].c_str());
						ImGui::EndTooltip();
					}
				}
			}
			ImGui::EndChild();
			ImGui::Text("Selected: %s", s_assetModels[s_assetModelIndex].c_str());
		}
	}
	else
	{
		// 配置可能なモデルが無ければ作成を停止する
		ImGui::Text("No .obj found in Asset\\StageProps");
		ImGui::Text("Put placeable models here: Asset\\StageProps\\*.obj");
	}

	// 選択中のモデルが切り替わった場合、記憶しておいたデフォルトスケールを復元する
	{
		const std::string createModelPath = GetCreateModelPath();
		if (createModelPath != s_lastCreateModelPath)
		{
			s_lastCreateModelPath = createModelPath;
			s_defaultCreateScale = GetRememberedDefaultScale(createModelPath);
		}

		// XYZ連動フラグがONの場合は均一スケール、OFFの場合はXYZ個別に変更できる
		ImGui::Checkbox("Link Default Scale XYZ", &s_linkDefaultScaleXYZ);
		if (s_linkDefaultScaleXYZ)
		{
			float u = s_defaultCreateScale.x;
			if (ImGui::DragFloat("Default Scale", &u, 0.02f, 0.0f, 0.0f, "%.3f"))
			{
				s_defaultCreateScale = XMFLOAT3(u, u, u);
				s_defaultScaleByModelPath[createModelPath] = s_defaultCreateScale;
			}
		}
		else
		{
			float v[3]{ s_defaultCreateScale.x, s_defaultCreateScale.y, s_defaultCreateScale.z };
			if (ImGui::DragFloat3("Default Scale", v, 0.02f))
			{
				s_defaultCreateScale = XMFLOAT3(v[0], v[1], v[2]);
				s_defaultScaleByModelPath[createModelPath] = s_defaultCreateScale;
			}
		}
	}

	// ゴーストプレビューの表示ON/OFFと、透明度・回転速度を調整するスライダーを表示する
	{
		ImGui::Checkbox("Ghost Preview", &s_showGhostPreview);
		if (s_showGhostPreview)
		{
			ImGui::SliderFloat("Ghost Alpha", &s_ghostAlpha, 0.05f, 0.95f);
			ImGui::SliderFloat("Turntable (deg/s)", &s_turntableDegPerSec, 0.0f, 180.0f);
		}
	}

	// 次にオブジェクトを出現させるワールド座標を手動で設定できるようにする
	{
		float p[3]{ s_nextSpawnPos.x, s_nextSpawnPos.y, s_nextSpawnPos.z };
		if (ImGui::DragFloat3("Next Spawn Position", p, 0.05f))
		{
			s_nextSpawnPos = XMFLOAT3(p[0], p[1], p[2]);
		}
	}

	// 初期回転を90度刻みで設定するスライダーを表示する（0=0度, 1=90度, 2=180度, 3=270度）
	ImGui::SliderInt("Default Rotation (90deg step)", &s_rotStep, 0, 3);

	// Createボタンが押されたら指定座標にオブジェクトを生成してシーンへ追加する
	ImGui::BeginDisabled(s_assetModels.empty());
	if (ImGui::Button("Create"))
	{
		if (scene != nullptr && !s_assetModels.empty())
		{
			StageProp* prop = scene->AddGameObject<StageProp>();
			const std::string& path = s_assetModels[s_assetModelIndex];
			prop->SetModelPath(path.c_str());
			// 設定された座標・回転・スケールを適用し、管理リストへ追加する
			s_hasLastSpawnPos = true;
			prop->SetPosition(s_nextSpawnPos);
			prop->SetRotation(XMFLOAT3(0.0f, XMConvertToRadians((float)(s_rotStep * 90)), 0.0f));
			prop->SetScale(s_defaultCreateScale);
			s_spawnedProps.push_back(prop);
			s_selectedProp = prop;
		}
	}
	ImGui::EndDisabled();

	// Createボタンを押す前にゴーストで配置を確認できるよう毎フレーム更新する
	if (s_editorEnabled && scene != nullptr)
	{
		const std::string createModelPath = GetCreateModelPath();
		EnsureGhost(scene, createModelPath);
	}
	ImGui::End();
}

void DebugSystem::DrawHierarchyInspectorTab(Scene* scene)
{
	ImGui::Begin("Stage Editor - Hierarchy & Inspector");

	// 現在スポーン済みのオブジェクト（StageProp）がある場合はヒエラルキーリストを表示する
	if (!s_spawnedProps.empty())
	{
		// 破棄されていない有効なオブジェクト数を求めて件数表示する
		int aliveCount = 0;
		for (StageProp* p : s_spawnedProps)
		{
			if (p == nullptr) continue;
			if (p->IsDestroy()) continue;
			++aliveCount;
		}
		ImGui::Text("Showing: %d / %d", aliveCount, (int)s_spawnedProps.size());

		// スクロール可能な子ウィンドウにオブジェクト一覧をリスト表示する
		const float listH = kListBoxHeight;
		if (ImGui::BeginChild("HierarchyList", ImVec2(0, listH), true))
		{
			int deleteIndex = -1;
			for (int i = 0; i < (int)s_spawnedProps.size(); ++i)
			{
				StageProp* p = s_spawnedProps[i];
				if (p == nullptr || p->IsDestroy()) continue;

				// ファイル名のみを取り出してリスト項目のラベルを作る
				const char* model = p->GetModelPath();
				std::string label;
				if (model != nullptr && model[0] != '\0')
				{
					label = std::to_string(i + 1) + ": " + std::filesystem::path(model).filename().string();
				}
				else
				{
					label = std::to_string(i + 1) + ": StageProp";
				}
				label += "##" + std::to_string(i);

				ImGui::PushID(i);
				const bool selected = (p == s_selectedProp);
				// 選択された項目をs_selectedPropとして記憶する
				if (ImGui::Selectable(label.c_str(), selected, ImGuiSelectableFlags_AllowDoubleClick))
				{
					s_selectedProp = p;
				}
				ImGui::SameLine();
				// 各項目の横にDeleteボタンを表示し、押されたら削除インデックスを記録する
				if (ImGui::SmallButton("Delete"))
				{
					deleteIndex = i;
				}
				ImGui::PopID();
			}

			// Deleteボタンが押されていた場合、ループ外で安全に削除する
			if (deleteIndex >= 0 && deleteIndex < (int)s_spawnedProps.size())
			{
				StageProp* p = s_spawnedProps[deleteIndex];
				if (p != nullptr)
				{
					p->Destroy();
				}
				if (s_selectedProp == p) s_selectedProp = nullptr;
				s_spawnedProps.erase(s_spawnedProps.begin() + deleteIndex);
			}
		}
		ImGui::EndChild();
	}
	else
	{
		// オブジェクトが一つもない場合は案内テキストを表示する
		ImGui::Text("(empty) - Create an object to populate the list.");
	}

	// Inspectorセクションに選択中オブジェクトのTransform・コライダの編集UIを表示する
	ImGui::Separator();
	ImGui::Text("Inspector");
	if (s_selectedProp != nullptr && !s_selectedProp->IsDestroy())
	{
		// 選択中オブジェクトの現在のTransform値を取得しておく
		XMFLOAT3 pos = s_selectedProp->GetPosition();
		XMFLOAT3 rot = s_selectedProp->GetRotation();
		XMFLOAT3 scl = s_selectedProp->GetScale();
		float posV[3]{ pos.x, pos.y, pos.z };
		// 内部はラジアンなので、Inspector上は度数法（deg）に変換して表示する
		float rotDeg[3]{ XMConvertToDegrees(rot.x), XMConvertToDegrees(rot.y), XMConvertToDegrees(rot.z) };
		float sclV[3]{ scl.x, scl.y, scl.z };

		// 位置をドラッグで変更できるUIを表示する
		if (ImGui::DragFloat3("Position", posV, 0.05f))
		{
			s_selectedProp->SetPosition(XMFLOAT3(posV[0], posV[1], posV[2]));
		}
		// 回転をドラッグで変更し、入力値はラジアンに戻してセットする
		if (ImGui::DragFloat3("Rotation (deg)", rotDeg, 1.0f))
		{
			s_selectedProp->SetRotation(XMFLOAT3(
				XMConvertToRadians(rotDeg[0]),
				XMConvertToRadians(rotDeg[1]),
				XMConvertToRadians(rotDeg[2])
			));
		}
		// XYZ連動フラグがONの場合は均一スケール、OFFの場合はXYZ個別に変更できる
		ImGui::Checkbox("Link Scale XYZ", &s_linkInspectorScaleXYZ);
		if (s_linkInspectorScaleXYZ)
		{
			float u = scl.x;
			if (ImGui::DragFloat("Scale", &u, 0.02f, 0.0f, 0.0f, "%.3f"))
			{
				XMFLOAT3 ns(u, u, u);
				s_selectedProp->SetScale(ns);
				// スケールを変更した場合、そのモデルのデフォルトスケールとして記憶しておく
				const char* mp = s_selectedProp->GetModelPath();
				if (mp != nullptr && mp[0] != '\0')
				{
					s_defaultScaleByModelPath[mp] = ns;
					if (s_lastCreateModelPath == mp) s_defaultCreateScale = ns;
				}
			}
		}
		else
		{
			if (ImGui::DragFloat3("Scale", sclV, 0.02f))
			{
				XMFLOAT3 ns(sclV[0], sclV[1], sclV[2]);
				s_selectedProp->SetScale(ns);
				const char* mp = s_selectedProp->GetModelPath();
				if (mp != nullptr && mp[0] != '\0')
				{
					s_defaultScaleByModelPath[mp] = ns;
					if (s_lastCreateModelPath == mp) s_defaultCreateScale = ns;
				}
			}
		}

		// 選択中オブジェクトのモデルパスをテキストで表示する
		ImGui::Text("Model: %s", s_selectedProp->GetModelPath());

		// コライダ（AABB）の編集
		if (auto* box = s_selectedProp->GetComponent<BoxCollider>())
		{
			ImGui::Separator();
			ImGui::Text("Collider (AABB)");

			// ハーフサイズ（当たり判定の半サイズ）を編集する
			const XMFLOAT3 hs = box->GetHalfSize();
			float hsV[3]{ hs.x, hs.y, hs.z };
			if (ImGui::DragFloat3("Half Size", hsV, 0.02f, 0.01f, 0.0f, "%.3f"))
			{
				s_selectedProp->SetColliderHalfSize(XMFLOAT3(hsV[0], hsV[1], hsV[2]));
			}

			// コライダ中心のオフセット（ズレ量）を編集する
			const XMFLOAT3 off = box->GetCenterOffset();
			float offV[3]{ off.x, off.y, off.z };
			if (ImGui::DragFloat3("Center Offset", offV, 0.02f, 0.0f, 0.0f, "%.3f"))
			{
				s_selectedProp->SetColliderCenterOffset(XMFLOAT3(offV[0], offV[1], offV[2]));
			}
		}

		ImGui::Text("Hint: Set Next Spawn Position = Selected Position");
		// 選択中オブジェクトの座標を次回スポーン位置にワンクリックでコピーするボタン
		if (ImGui::Button("Use Selected Position for Next Spawn"))
		{
			s_nextSpawnPos = s_selectedProp->GetPosition();
			s_hasLastSpawnPos = true;
		}
		// 選択中オブジェクトをシーンから削除するボタン
		if (ImGui::Button("Delete Selected"))
		{
			s_selectedProp->Destroy();
			for (size_t i = 0; i < s_spawnedProps.size(); ++i)
			{
				if (s_spawnedProps[i] == s_selectedProp)
				{
					s_spawnedProps.erase(s_spawnedProps.begin() + i);
					break;
				}
			}
			s_selectedProp = nullptr;
		}
		ImGui::SameLine();
		// 選択中オブジェクトを複製し、X方向に0.5ずらして生成するボタン
		if (ImGui::Button("Duplicate Selected") && scene != nullptr)
		{
			StageProp* dup = DuplicateProp(scene, s_selectedProp);
			if (dup != nullptr)
			{
				s_selectedProp = dup;
			}
		}
	}
	else
	{
		// 何も選択されていない場合は案内テキストを表示する
		ImGui::Text("(none)  - Select from Hierarchy.");
	}
	ImGui::End();
}



void DebugSystem::DrawSettingsTab(Scene* scene)
{
	ImGui::Begin("Stage Editor - Settings");
	ImGui::Text("Stage");
	// ステージファイルのパスを手動で入力できるようにする
	ImGui::InputText("Stage File", s_stagePath, sizeof(s_stagePath));
	static std::string fileStatus;

	// Save/Load/Clearボタンを横並びで表示する
	if (ImGui::Button("Save"))
	{
		// 現在の配置状態をファイルへ書き出す
		fileStatus = SaveStage() ? "Saved." : "Save failed. Previous file retained.";
	}
	ImGui::SameLine();
	if (ImGui::Button("Load"))
	{
		// 指定したファイルから配置情報を読み込んでシーンに復元する
		fileStatus = LoadStage(scene) ? "Loaded." : "Load failed. Current stage retained.";
	}
	ImGui::SameLine();
	if (ImGui::Button("Clear"))
	{
		// 現在配置されているすべてのオブジェクトを削除してシーンを空にする
		ClearStage();
	}

	ImGui::Separator();
	if (!fileStatus.empty()) ImGui::TextUnformatted(fileStatus.c_str());
	ImGui::Text("Debug Display");
	static bool s_showColliderSettings = false;
	if (ImGui::Checkbox("Show Collider (AABB)", &s_showColliderSettings))
	{
		BoxCollider::SetDebugDrawEnabled(s_showColliderSettings);
	}

	ImGui::End();
}

void DebugSystem::DrawTutorialWindow()
{
	Scene* scene = Manager::GetScene();
	TutorialUI* tutorial = scene ? scene->GetGameObject<TutorialUI>() : nullptr;
	if (tutorial == nullptr) return;

	static TutorialUI* s_lastTutorial = nullptr;
	static int s_previewSelection = 0; // 0: actual, 1-5: individual steps
	static int s_bufferStep = -1;
	static char s_textBuffer[512]{};
	static const char* s_status = "";

	ImGui::Begin("Tutorial UI Tuning");
	ImGui::Text("Progress: %s%s",
		TutorialUI::GetStepName(tutorial->GetCurrentStep()),
		tutorial->IsProgressionEnabled() ? "" : " (hidden after first play)");

	const char* previewItems = "Actual Progress\0Move\0Jump\0Sand\0Bomb\0Capture\0";
	if (ImGui::Combo("Preview Step", &s_previewSelection, previewItems))
	{
		tutorial->SetPreviewStep(s_previewSelection - 1);
		s_bufferStep = -1;
	}
	else if (s_lastTutorial != tutorial)
	{
		s_previewSelection = 0;
		tutorial->SetPreviewStep(-1);
		s_bufferStep = -1;
	}
	s_lastTutorial = tutorial;

	TutorialUISettings& settings = tutorial->GetSettings();
	int editStep = tutorial->GetPreviewStep();
	if (editStep < 0)
	{
		editStep = std::min(static_cast<int>(tutorial->GetCurrentStep()), static_cast<int>(settings.steps.size()) - 1);
	}

	if (s_bufferStep != editStep)
	{
		strncpy_s(s_textBuffer, settings.steps[editStep].text.c_str(), _TRUNCATE);
		s_bufferStep = editStep;
	}
	ImGui::Separator();
	ImGui::Text("Editing: %s", TutorialUI::GetStepName(static_cast<TutorialStep>(editStep)));
	if (ImGui::InputText("Text", s_textBuffer, sizeof(s_textBuffer)))
	{
		settings.steps[editStep].text = s_textBuffer;
	}

	ImGui::DragFloat2("Position X / Y", &settings.positionX, 1.0f);
	ImGui::DragFloat2("Panel Width / Height", &settings.panelWidth, 1.0f, 80.0f, 1280.0f);
	ImGui::DragFloat("Font Size", &settings.fontSize, 0.5f, 8.0f, 96.0f);
	ImGui::DragFloat("Padding", &settings.padding, 0.5f, 0.0f, 100.0f);
	ImGui::DragFloat2("Text Offset", &settings.textOffsetX, 0.5f, -200.0f, 200.0f);
	int alignment = static_cast<int>(settings.textAlign);
	if (ImGui::Combo("Text Alignment", &alignment, "Left\0Center\0Right\0"))
	{
		settings.textAlign = static_cast<TutorialTextAlign>(alignment);
	}
	ImGui::ColorEdit4("Text Color", &settings.textColor.x);
	ImGui::ColorEdit4("Background Color / Alpha", &settings.backgroundColor.x);
	ImGui::ColorEdit4("Border Color", &settings.borderColor.x);
	ImGui::DragFloat("Border Thickness", &settings.borderThickness, 0.1f, 0.0f, 16.0f);

	const char* thresholdLabel = (editStep == static_cast<int>(TutorialStep::Move))
		? "Move Required Distance" : "Required Action Count";
	ImGui::DragFloat(thresholdLabel, &settings.steps[editStep].requiredValue, 0.1f, 1.0f, 100.0f);

	ImGui::Separator();
	if (ImGui::Button("Reload"))
	{
		s_status = tutorial->ReloadSettings() ? "Reloaded" : "Reload failed";
		s_bufferStep = -1;
	}
	ImGui::SameLine();
	if (ImGui::Button("Save"))
	{
		s_status = tutorial->SaveSettings() ? "Saved" : "Save failed";
	}
	ImGui::SameLine();
	ImGui::TextUnformatted(s_status);
	ImGui::End();
}

void DebugSystem::Draw()
{
	// 現在のシーンと砂地形を取得する
	auto scene = Manager::GetScene();
	auto sand = scene ? scene->GetGameObject<SandField>() : nullptr;

	// ImGuiの1フレーム描画サイクルを開始する
	ImGui_ImplDX11_NewFrame();
	ImGui_ImplWin32_NewFrame();
	ImGui::NewFrame();

	// インゲームシーンの場合のみパスと危険度マップのオーバーレイを表示する
	const bool isInGameScene = (dynamic_cast<SceneInGame*>(scene) != nullptr);

	if (isInGameScene)
	{
		// オーバーレイ制御フラグ
		static bool s_showPath   = true;
		static bool s_showDanger = true;
		static bool s_showSense  = true;

		if (s_showPath)   DrawPathOverlay();
		if (s_showDanger) DrawDangerMapOverlay();
		if (s_showSense)  DrawEnemyDetectionOverlay();

		// オーバーレイ（Show Path / Show Danger Map / Show Enemy Sense）の切り替え設定
		// オーバーレイの描画後にチェックボックスでフラグを更新する
		// 設定変更は次の描画フレームに反映される
		ImGui::Begin("Debug Information");
		ImGui::Checkbox("Show Path",       &s_showPath);
		ImGui::SameLine();
		ImGui::Checkbox("Show Danger Map", &s_showDanger);
		ImGui::SameLine();
		ImGui::Checkbox("Show Enemy Sense", &s_showSense);
		ImGui::End();

		// プレイヤー座標・敵AI状態などを一覧表示するデバッグウィンドウを描画する
		DrawDebugInfoWindow();
		DrawTutorialWindow();
	}

	// ステージエディタのUI（StageEditシーン以外では自動で非表示）を描画する
	DrawStageEditorWindow();

	// ImGuiの描画コマンドをGPUに送信してDX11で実際に画面へ出力する
	ImGui::Render();
	ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());

	// マルチビューポート有効時は、別ウィンドウにも描画コンテンツを反映する
	const ImGuiIO& io = ImGui::GetIO();
	if (io.ConfigFlags & ImGuiConfigFlags_ViewportsEnable)
	{
		ImGui::UpdatePlatformWindows();
		ImGui::RenderPlatformWindowsDefault();
	}
}
