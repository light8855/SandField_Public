#pragma once
#include <DirectXMath.h>
#include <optional>
#include <string>
#include <vector>

class Scene;
class StageProp;

namespace StageFile
{
	struct PropData
	{
		std::string modelPath;
		DirectX::XMFLOAT3 position{ 0, 0, 0 };
		float rotationYDeg = 0.0f;
		DirectX::XMFLOAT3 scale{ 1, 1, 1 };
		std::optional<DirectX::XMFLOAT3> halfSize;
		std::optional<DirectX::XMFLOAT3> offset;
	};

	/// <summary>
	/// ステージ配置JSONを検証し、生成前の配置データを取得する。
	/// </summary>
	/// <remarks>
	/// オブジェクトでない行や、有効なmodelPath文字列を持たない行は読み飛ばす。
	/// 読み取る数値・ベクトル・コライダ設定が不正なら失敗とする。モデルファイルの存在確認は行わない。
	/// </remarks>
	/// <param name="path">拡張子が小文字の.jsonである読み込み元パス。</param>
	/// <param name="output">全件の読み取りに成功した場合に置き換える配置データ。</param>
	/// <returns>成功ならtrue。パス・読み込み・形式の不正ならfalseで、outputを変更しない。</returns>
	bool ReadStageProps(const char* path, std::vector<PropData>& output);
	/// <summary>
	/// 検証済みの配置データから小道具を生成し、シーンに追加する。
	/// </summary>
	/// <remarks>
	/// ReadStageProps()で取得したデータなどに使う。返却値はモデル資源の読み込み成功を保証しない。
	/// </remarks>
	/// <param name="scene">追加先の初期化済みシーン。生成した小道具を所有する。</param>
	/// <param name="data">位置・Y回転（度）・スケールと任意のコライダ設定。</param>
	/// <returns>シーンが所有する小道具。sceneがnullptrならnullptr。</returns>
	StageProp* CreateStageProp(Scene* scene, const PropData& data);
	/// <summary>
	/// 配置JSONを読み取り、小道具をシーンに追加する。
	/// </summary>
	/// <remarks>
	/// ステージ配置の復元に使う。既存オブジェクトは削除しない。モデル資源の読み込み結果は判定しない。
	/// </remarks>
	/// <param name="scene">追加先の初期化済みシーン。生成した小道具を所有する。</param>
	/// <param name="path">ReadStageProps()で読み取る.jsonファイルのパス。</param>
	/// <returns>追加処理が完了すればtrue。sceneがnullptr、またはJSONの読み取り失敗ならfalseで、シーンを変更しない。</returns>
	bool LoadStageProps(Scene* scene, const char* path);
}
