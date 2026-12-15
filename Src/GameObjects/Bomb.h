#pragma once
#include "../Core/GameObject.h"
#include "../main.h"

/// <summary>
/// 爆弾クラス
/// 一定時間後に爆発する
/// </summary>
class Bomb : public GameObject
{
private:
	GameObject* owner_ = nullptr;  // 衝突を無視する発生元（プレイヤーまたは敵）への非所有参照
	float lifetime_ = 3.0f;        // 生存時間
	float age_ = 0.0f;             // 経過時間
	bool hasExploded_ = false;     // 爆発済みフラグ
	bool isHeld_ = false;          // プレイヤーが構えているか
	
	// 爆発パラメータ
	float explosionRadius_ = 4.0f;
	float explosionDamage_ = 50.0f;
	float sandDigDepth_ = 3.5f;
	float shakeTime_ = 0.2f;  // カメラ揺れの時間（秒）
	float shakePower_ = 0.3f; // カメラ揺れの強さ

	// ビルボード描画用
	ID3D11Buffer* vertexBuffer_ = nullptr;
	ID3D11ShaderResourceView* texture_ = nullptr;
	float size_ = 1.25f;

	// 爆発エフェクト用テクスチャ（全Bombで共有、初回のみGPU確保）
	static ID3D11ShaderResourceView* s_particleTex_;
	static int s_bombInstanceCount_; // 生存中のBomb数（最後の1個の消滅時にテクスチャを解放）

	void CreateVertexBuffer();
	void LoadTexture(const wchar_t* filename);
	void Explode();

public:
	Bomb() = default;
	~Bomb() override = default;

	void Init() override;
	void Uninit() override;
	void Update() override;
	void Draw() override;
	void OnColliderHit(GameObject* other) override;

	/// <summary>
	/// 衝突を無視する発生元を設定する。
	/// </summary>
	/// <param name="owner">比較用に保持する非所有ポインタ。発生元や爆弾の所有権は移さない。</param>
	void SetOwner(GameObject* owner) { owner_ = owner; }

	/// <summary>
	/// 構え中の物理・寿命・爆発判定を切り替えます。
	/// </summary>
	void SetHeld(bool held);

	/// <summary>
	/// 爆発パラメータ設定
	/// </summary>
	void SetExplosionParams(float radius, float damage, float digDepth);
};
