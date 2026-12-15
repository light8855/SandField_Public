#pragma once
#include "../Core/Component.h"
#include "../main.h"
#include <vector>
#include <variant>
class Shader;

/// <summary>
/// パーティクルエフェクトを発生させるコンポーネント
/// </summary>
/// <remarks>
/// ビルボード描画でテクスチャ付きパーティクルを表示
/// 物理演算で重力と速度を適用
/// </remarks>
class ParticleEmitter : public Component
{
private:
	// パーティクル1個分のデータ
	struct Particle
	{
		XMFLOAT3 position_;
		XMFLOAT3 velocity_;
		XMFLOAT4 color_;
		float size_;
		float lifetime_;
		float age_;
		bool active_;
	};

	std::vector<Particle> particles_;

#ifdef _DEBUG
	friend struct ParticleEmitterTestAccess;
#endif

	// DirectX11描画リソース
	ID3D11Buffer* vertexBuffer_ = nullptr;
	Shader* shader_ = nullptr;
	ID3D11ShaderResourceView* texture_ = nullptr;
	bool ownsTexture_ = false; // texture_のCOM参照を保持している場合はtrueにし、Uninit()でRelease()
	bool useAdditiveBlend_ = false; // 加算合成を使用するかどうか
	bool destroyOwnerWhenFinished_ = false; // 単発エフェクト完了後に所有GameObjectも破棄する
	bool hasEmitted_ = false; // 単発エフェクトの発生後かどうか

	// エミッタ設定
	int maxParticles_ = 100;
	float emitRate_ = 10.0f;
	float emitTimer_ = 0.0f;

	// パーティクル初期値
	float particleLifetime_ = 2.0f;
	float initialSpeed_ = 5.0f;
	float particleSize_ = 1.0f;
	XMFLOAT3 gravity_ = { 0.0f, -9.8f, 0.0f };
	XMFLOAT4 startColor_ = { 1.0f, 1.0f, 1.0f, 1.0f };

	void CreateVertexBuffer();
	UINT ActiveCount() const;
	UINT DrawParticles(FXMMATRIX view, UINT activeCount);

public:
	ParticleEmitter(GameObject* obj) : Component(obj) {}
	~ParticleEmitter() override = default;

	void Init() override;
	void Uninit() override;
	void Update() override;
	void Draw() override;

	// 本編のフォグ経路だけで使用し、物体と粒子の半透明描画順を保存する。
	using DrawQueue = std::vector<std::variant<GameObject*, ParticleEmitter*>>;
	static void CollectTransparentDraws(DrawQueue* queue);

	// レンダラーと同じ寿命で、エミッタ間の共有描画リソースを解放する。
	static void ReleaseDrawResources();

#ifdef _DEBUG
	enum class RenderingMode { Baseline, Instanced };
	static RenderingMode GetRenderingMode();
	static void SetRenderingMode(RenderingMode mode);
#endif

	/// <summary>
	/// パーティクルを発生させる
	/// </summary>
	/// <param name="count">発生させる個数</param>
	void Emit(int count);
	
	/// <summary>
	/// テクスチャを読み込む
	/// </summary>
	void LoadTexture(const wchar_t* filename);

	/// <summary>
	/// 外部で事前ロードしたテクスチャを設定する。
	/// COM参照を保持するため、呼び出し元のリソースが先に解放されても安全に描画できる。
	/// </summary>
	void SetTexture(ID3D11ShaderResourceView* tex);

	/// <summary>
	/// 毎秒の発生レートを設定
	/// </summary>
	void SetEmitRate(float rate) { emitRate_ = rate; }

	/// <summary>
	/// パーティクルの寿命を設定
	/// </summary>
	void SetLifetime(float lifetime) { particleLifetime_ = lifetime; }

	/// <summary>
	/// 初速を設定
	/// </summary>
	void SetInitialSpeed(float speed) { initialSpeed_ = speed; }

	/// <summary>
	/// パーティクルサイズを設定
	/// </summary>
	void SetSize(float size) { particleSize_ = size; }

	/// <summary>
	/// 重力を設定
	/// </summary>
	void SetGravity(XMFLOAT3 gravity) { gravity_ = gravity; }
	void SetAdditiveBlend(bool enable) { useAdditiveBlend_ = enable; }
	void SetDestroyOwnerWhenFinished(bool enable) { destroyOwnerWhenFinished_ = enable; }

	/// <summary>
	/// 開始色を設定
	/// </summary>
	void SetStartColor(XMFLOAT4 color) { startColor_ = color; }
};
