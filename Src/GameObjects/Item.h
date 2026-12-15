#pragma once
#include "../Core/GameObject.h"

/// <summary>
/// フィールド上で上下に揺れながら回転するアイテム
/// </summary>
/// <remarks>
/// 取得要求はCollect()で処理する。衝突時に自動取得する処理は持たない。
/// </remarks>
class Item : public GameObject
{
public:
	void Init() override;
	void Update() override;
	void Draw() override;
	void SetPosition(const XMFLOAT3& position)
	{
		GameObject::SetPosition(position);
		baseY_ = position.y;
	}

	/// <summary>
	/// 取得要求時にエフェクトを生成し、このアイテムの破棄を予約する。
	/// </summary>
	/// <remarks>
	/// シーンがなければエフェクト生成だけを省略する。アイテム数や所持数は変更しない。
	/// </remarks>
	/// <param name="collector">取得者。現行実装では使用しない。</param>
	void Collect(GameObject* collector);

private:
	float bobTimer_ = 0.0f;       // 上下揺れの位相（ラジアン）
	float bobSpeed_ = 2.0f;       // 揺れの角速度（ラジアン/秒）
	float bobHeight_ = 0.3f;      // 上下揺れの振幅
	float baseY_ = 0.0f;          // 配置時の基準高さ
	float rotateSpeed_ = 1.5f;    // Y軸回転の角速度（ラジアン/秒）
};
