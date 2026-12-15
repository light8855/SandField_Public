#pragma once

/// <summary>
/// ゲームオブジェクトにアタッチされるコンポーネントの基底クラス
/// </summary>
/// <remarks>
/// すべてのコンポーネントはこのクラスを継承する。
/// Init() や Update() などは GameObject からそれぞれのタイミングで呼ばれる。
/// </remarks>
class Component
{
protected:
	class GameObject* gameObject_ = nullptr;
	bool enabled_ = true;
	
public:
	Component() = delete;

	explicit Component(GameObject* gameObject) : gameObject_(gameObject) {}
	virtual ~Component() = default;

	virtual void Init() {}
	virtual void Uninit() {}
	virtual void Update() {}
	virtual void Draw() {}
	// Shadow Pass は通常の Draw と分離し、Shader コンポーネントによる
	// シェーダー上書きを避ける。影を落とす描画コンポーネントだけが実装する。
	virtual void DrawShadow() {}

	void SetEnabled(bool enabled) { enabled_ = enabled; }
	bool IsEnabled() const { return enabled_; }
	
	GameObject* GetGameObject() { return gameObject_; }
};

