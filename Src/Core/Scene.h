#pragma once
#include <list>
#include <array>
#include <optional>
#include <string>
#include <typeinfo>
#include <utility>
#include "GameObject.h"
#include "../Physics/ColliderBase.h"
#include "../Physics/Ray.h"
#include "../main.h"

class RigidBody;
class SandField;
class BoxCollider;

#ifdef _DEBUG
/// <summary>
/// 1フレーム中に実行された衝突・レイ判定の計測結果。
/// 当たり判定の最適化前後を比較するデバッグ表示に使用する。
/// </summary>
struct CollisionDebugStats
{
	double collisionTimeMs = 0.0;
	int colliderCount = 0;
	int candidatePairCount = 0;
	int activePairCount = 0;
	int filteredPairCount = 0;
	int overlapPairCount = 0;
	int checkHitCount = 0;
	int ccdTestCount = 0;
	int hitCount = 0;
	int raycastCount = 0;
	int raycastColliderTestCount = 0;
};
#endif

// シーン
enum class eLayer : int
{
	DEFAULT,   // 0: 背景、地形、カメラなど（一番最初に描かれる）
	PLAYER,    // 1: プレイヤー
	ENEMY,     // 2: 敵キャラクター
	BULLET,    // 3: 弾、パーティクルなど
	BILLBOARD, // 4: 空間上に浮かぶUI（敵の体力ゲージなど）
	UI,        // 5: 画面にベタ貼りする2DUI（一番最後に描かれる）
	MAX
};

class Scene
{
protected:
	std::array<std::list<GameObject*>, (int)eLayer::MAX> gameObjectList_;
	std::vector<ColliderBase*> colliderList_;

	static void ApplyStageLight();

	// 通常描画の前に、シーンのカメラで既存の2カスケードを更新する。
	void DrawShadowPass(FXMMATRIX view, CXMMATRIX projection);

private:
#ifdef _DEBUG
	CollisionDebugStats collisionDebugStats_{};
#endif

	/// <summary>
	/// 全GameObjectの物理挙動と地面（砂地形・箱上面）との接地面判定を更新する
	/// </summary>
	/// <remarks>
	/// 使用用途: Updateの最初で呼び出し、重力や速度による基本移動と、地形（地面）との接地判定を行うために使用する。
	/// </remarks>
	void UpdatePhysics();

	/// <summary>
	/// 特定の剛体オブジェクトについて地面との衝突判定と補正を行う
	/// </summary>
	/// <remarks>
	/// 使用用途: 各剛体オブジェクトに対して、砂地形とステージ上の箱のうち高い方を基準地面として接地調整を行うために使用する。
	/// </remarks>
	/// <param name="obj">対象のゲームオブジェクト</param>
	/// <param name="rb">対象の剛体コンポーネント</param>
	/// <param name="deltaTime">デルタタイム</param>
	/// <param name="sandField">砂地形コンポーネント</param>
	void UpdateGroundCollision(GameObject* obj, RigidBody* rb, float deltaTime, SandField* sandField);

	/// <summary>
	/// 地面として扱う「箱（BoxCollider）の上面」の高さを取得する
	/// </summary>
	/// <remarks>
	/// 使用用途: ステージ上に配置された乗れる箱の上部Y座標を計算し、キャラクターが上に乗るための基準値を与えるために使用する。
	/// </remarks>
	/// <param name="obj">対象のゲームオブジェクト</param>
	/// <param name="rb">対象の剛体コンポーネント</param>
	/// <param name="deltaTime">デルタタイム</param>
	/// <returns>箱上面の最も高いY座標。乗れる箱がない場合は -FLT_MAX</returns>
	float GetBoxTopHeight(GameObject* obj, RigidBody* rb, float deltaTime);

	/// <summary>
	/// 全GameObjectのUpdate関数を呼び出す
	/// </summary>
	/// <remarks>
	/// 使用用途: すべてのオブジェクトの固有Updateを実行し、個別の毎フレームの論理更新（思考や移動ロジック等）を進行させるために使用する。
	/// </remarks>
	void UpdateGameObjects();

	/// <summary>
	/// すべての有効なコライダ同士の交差判定と衝突解決を行う
	/// </summary>
	/// <remarks>
	/// 使用用途: UpdateGameObjectsの直後に呼び出し、オブジェクト同士の接触判定や物理的なめり込み解決を行うために使用する。
	/// </remarks>
	void UpdateCollision();

	/// <summary>
	/// 前フレームから現在への移動軌跡と障害物とのスイープAABB（CCD）判定を行い、すり抜けを防ぐ
	/// </summary>
	/// <remarks>
	/// 使用用途: 高速移動する物体（落下中など）が壁や床をすり抜けるのを防止するためのCCD（連続衝突判定）処理として使用する。
	/// </remarks>
	/// <param name="moverCol">移動オブジェクトのコライダ</param>
	/// <param name="otherCol">障害物となるコライダ</param>
	/// <returns>衝突があり補正を実施した場合はtrue</returns>
	bool TrySweepBox(ColliderBase* moverCol, ColliderBase* otherCol);

	/// <summary>
	/// コライダ同士のめり込みを計算し、押し出し処理を実行する
	/// </summary>
	/// <remarks>
	/// 非トリガーのBoxCollider同士に限定する。球・円柱の交差は通知のみで、ここでは位置を補正しない。
	/// </remarks>
	/// <param name="col1">コライダ1</param>
	/// <param name="col2">コライダ2</param>
	void ResolveCollision(ColliderBase* col1, ColliderBase* col2);

	/// <summary>
	/// BoxCollider同士のめり込みを解消するための押し出し処理を実行する
	/// </summary>
	/// <remarks>
	/// 最小侵入軸で、片方だけがRigidBodyを持つ組み合わせを押し出す。
	/// 両方がRigidBodyを持つ場合と、両方が持たない場合は補正しない。
	/// </remarks>
	/// <param name="box1">ボックスコライダ1</param>
	/// <param name="box2">ボックスコライダ2</param>
	void ResolveBoxCollision(BoxCollider* box1, BoxCollider* box2);

	/// <summary>
	/// 破棄フラグが立っているオブジェクトとコライダをリストから削除する
	/// </summary>
	/// <remarks>
	/// 使用用途: 1フレームの終わりに呼び出し、Destroy()されたオブジェクトやコライダをリストおよびメモリから安全に削除するために使用する。
	/// </remarks>
	void CleanupDestroyedObjects();

public:
	Scene() = default;
	virtual ~Scene() = default;

	virtual void Init();
	virtual void Uninit();

	/// <summary>
	/// Scene入場時にマウスをキャプチャするかを返す。
	/// </summary>
	/// <remarks>
	/// UI主体のSceneは既定のfalseを使い、マウスルックが必要なSceneだけoverrideする。
	/// </remarks>
	virtual bool ShouldCaptureMouseOnEnter() const { return false; }

	/// <summary>
	/// Escキーが押された時のScene固有処理。
	/// </summary>
	/// <remarks>
	/// 既定ではゲームを終了する。Pause Menu追加時は対象Sceneでoverrideする。
	/// </remarks>
	virtual void OnEscapePressed();

	/// <summary>
	/// 物理、GameObject、衝突判定、破棄予約の確定の順に更新する。
	/// </summary>
	/// <remarks>
	/// GameObject更新中に変更した速度・加速度は、次回の物理積分で位置へ反映される。
	/// 動的危険度は先頭で消去し、PLAYERの書き込み後にENEMYが参照する（レイヤー順）。
	/// 衝突通知中の参照を維持するため、破棄予約の確定とメモリ解放は最後に行う。
	/// </remarks>
	virtual void Update();
	virtual void Draw();

#ifdef _DEBUG
	/// <summary>
	/// 直前のフレームで計測した衝突・レイ判定の統計を取得する。
	/// </summary>
	const CollisionDebugStats& GetCollisionDebugStats() const { return collisionDebugStats_; }
#endif

	/// <summary>
	/// シーンに登録されたコライダを調べ、最も近い交差を返す。
	/// </summary>
	/// <remarks>
	/// 無効なコライダ、非アクティブ・破棄予約済みのオブジェクトは除外する。
	/// 衝突プロファイルやトリガーによる絞り込みは行わない。
	/// </remarks>
	/// <param name="ray">ワールド座標の始点と、正規化済みの方向。</param>
	/// <param name="maxDist">探索する距離の上限。交差距離がこの値未満の場合に採用する。</param>
	/// <param name="outHit">成功時のみ更新する交差結果。ポインタの所有権は移さず、対象の破棄後は使用できない。</param>
	/// <param name="ignore">除外するGameObject。nullptrなら個別の除外を行わない。</param>
	/// <param name="excludedType">指定した衝突種別を交差判定の対象から除外する。</param>
	/// <returns>交差があればtrue。falseの場合、outHitは変更しない。</returns>
	bool Raycast(const Ray& ray, float maxDist, RaycastHit& outHit, const GameObject* ignore = nullptr,
		std::optional<CollisionType> excludedType = std::nullopt);

	/// <summary>
	/// シーン内の指定した型の最初のGameObjectを取得する
	/// </summary>
	/// <remarks>
	/// 使用用途: プレイヤークラスの座標取得時や、シーン内に1つしか存在しない管理用オブジェクト（UI管理やコンボ管理など）を検索・取得する際に使用する。
	/// </remarks>
	/// <typeparam name="T">取得するGameObjectの型</typeparam>
	/// <returns>見つかった場合はそのポインタ、見つからなかった場合はnullptr</returns>
	template <typename T = GameObject>
	T* GetGameObject()
	{
		for (auto& list : gameObjectList_)
		{
			for (GameObject* obj : list)
			{
				T* ret = dynamic_cast<T*>(obj);
				if (ret != nullptr)
				{
					return ret;
				}
			}
		}
		return nullptr;
	}

	/// <summary>
	/// シーン内の指定した型のすべてのGameObjectを取得する
	/// </summary>
	/// <remarks>
	/// 使用用途: 複数の敵オブジェクトなどを一度にまとめて取得し、全アイテムを配列で受け取って距離計算や一括更新などを実行したい場合に使用する。
	/// </remarks>
	/// <typeparam name="T">取得するGameObjectの型</typeparam>
	/// <returns>見つかったGameObjectのポインタの配列</returns>
	template <typename T = GameObject>
	std::vector<T*> GetGameObjects()
	{
		std::vector<T*> results;
		for (auto& list : gameObjectList_)
		{
			for (GameObject* obj : list)
			{
				T* ret = dynamic_cast<T*>(obj);
				if (ret != nullptr)
				{
					results.push_back(ret);
				}
			}
		}
		return results;
	}

	/// <summary>
	/// GameObjectを生成してシーンに追加し、Init()とコライダ登録を行う。
	/// </summary>
	/// <remarks>
	/// 生成後の設定はInit()より後になる。Init()で必要な値はコンストラクタ引数で渡す。
	/// コライダ登録はInit()直後の一度だけで、返却後に追加したコライダは自動登録されない。
	/// オブジェクトはシーンが所有し、破棄予約の処理時またはシーン終了時に解放する。
	/// </remarks>
	/// <typeparam name="T">生成するGameObjectの型。</typeparam>
	/// <param name="layer">追加先の有効なレイヤー。</param>
	/// <param name="args">Tのコンストラクタへ転送する引数。</param>
	/// <returns>シーンが所有するオブジェクト。呼び出し元でdeleteしない。</returns>
	template <typename T = GameObject, typename... Args>
	T* AddGameObject(eLayer layer = eLayer::DEFAULT, Args&&... args)
	{
		T* gameObject = new T(std::forward<Args>(args)...);
		gameObjectList_[(int)layer].push_back(gameObject);
		gameObject->Init();

		// すべてのコライダを登録（GameObjectが複数のコライダを持つ可能性に対応）
		auto components = gameObject->GetComponents<ColliderBase>();

		for (ColliderBase* collider : components)
		{
			if (collider != nullptr)
			{
				colliderList_.push_back(collider);
			}
		}

		return gameObject;
	}
};

