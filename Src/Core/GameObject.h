#pragma once
#include "../main.h"
#include "Component.h"
#include <list>
#include <type_traits>
#include <vector>

class GameObject
{
protected:
	// 位置、回転、拡縮情報
	XMFLOAT3 position_ = XMFLOAT3(0.0f, 0.0f, 0.0f);
	XMFLOAT3 rotation_ = XMFLOAT3(0.0f, 0.0f, 0.0f);
	XMFLOAT3 scale_    = XMFLOAT3(1.0f, 1.0f, 1.0f);

	bool isDestroy_ = false;

	bool isActive_ = true;

	// 親子関係
	GameObject* parent_ = nullptr;
	std::list<Component*> components_;

public:
	GameObject() = default;
	virtual ~GameObject() = default;

	XMFLOAT3 GetPosition() { return position_; }
	XMFLOAT3 GetRotation() { return rotation_; }
	XMFLOAT3 GetScale()    { return scale_; }

	void SetPosition(XMFLOAT3 pos) { position_ = pos; }
	void SetRotation(XMFLOAT3 rot) { rotation_ = rot; }
	void SetScale(XMFLOAT3 scale)  { scale_    = scale; }

	virtual void Init();
	virtual void Uninit();
	virtual void Update();
	virtual void Draw();
	virtual void DrawShadow();

	virtual void OnColliderHit();

	virtual void OnColliderHit(GameObject* other) {}

	/// <summary>
	/// Destroy予約されたオブジェクトがSceneから削除される直前に呼ばれる
	/// </summary>
	virtual void OnDestroy();

	/// <summary>
	/// Sceneからの削除を予約する
	/// </summary>
	void Destroy();

	bool IsDestroy() { return isDestroy_; }

	/// <summary>
	/// Destroy予約済みならOnDestroyとUninitを実行する
	/// </summary>
	/// <remarks>
	/// メモリの解放は行わない。trueが返ったオブジェクトは所有者のSceneがdeleteする。
	/// </remarks>
	bool FinalizeDestroy();

	/// <summary>
	/// コンポーネントを生成・追加し、Init()を呼んでから返す。
	/// </summary>
	/// <remarks>
	/// Init()が参照する依存先は追加前に用意する。返却後の設定はInit()より後に適用される。
	/// 所有者はこのGameObjectで、Uninit()時に終了処理とdeleteを行う。
	/// </remarks>
	/// <returns>所有権を移さない参照。呼び出し元でdeleteしない。</returns>
	template <typename T = Component>
	T* AddComponent()
	{
		static_assert(std::is_base_of_v<Component, T>);
		T* component = new T(this);
		components_.push_back(component);
		// 派生クラスのオーバーロードで名前が隠れていても、Componentのライフサイクル関数を呼ぶ。
		static_cast<Component*>(component)->Init();
		return component;
	}

	template <typename T = Component>
	T* GetComponent()
	{
		for (Component* comp : components_)
		{
			T* ret = dynamic_cast<T*>(comp);
			if (ret != nullptr)
			{
				return ret;
			}
		
		}
		return nullptr;
	}

	template <typename T = Component>
	std::vector<T*> GetComponents()
	{
		std::vector<T*> results;
		for (Component* comp : components_)
		{
			T* ret = dynamic_cast<T*>(comp);
			if (ret != nullptr)
			{
				results.push_back(ret);
			}
		}
		return results;
	}
	XMFLOAT3 GetForward();

	bool GetActive();	
	void SetActive(bool active);

	void SetParent(GameObject* parent) { parent_ = parent; }
	GameObject* GetParent() const { return parent_; }

	/// <summary>
	/// 親の変換を含まないローカル行列を返す
	/// </summary>
	XMMATRIX GetLocalMatrix() const;

	/// <summary>
	/// 親の変換を再帰的に適用したワールド行列を返す
	/// </summary>
	XMMATRIX GetWorldMatrix() const;	
};

