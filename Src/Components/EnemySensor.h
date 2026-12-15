#pragma once
#include "../Core/Component.h"

class Player;

#ifdef _DEBUG
/// <summary>
/// 索敵判定のデバッグ表示に使う中間値
/// </summary>
struct SenseDebug
{
	float distSq = 0.0f;
	float dot = 0.0f;
	float cosHalfFov = 0.0f;
	bool inHearRange = false;
	bool withinEscapeDist = false;
	bool inFov = false;
	bool shouldEscape = false;
};
#endif

/// <summary>
/// プレイヤーとのXZ平面上の距離から逃走条件を判定するコンポーネント
/// </summary>
class EnemySensor : public Component
{
private:
	class Player* player_ = nullptr;
#ifdef _DEBUG
	SenseDebug senseDebug_{};
#endif

public:
	using Component::Component;

	void Init() override;
	/// <summary>
	/// プレイヤーとの距離を調べ、逃走するかを返す。
	/// </summary>
	/// <remarks>
	/// 敵の行動更新から呼ぶ。視野や聴覚は判定しない。
	/// 取得したプレイヤー参照を保持するため、その存続中に使用する。
	/// </remarks>
	/// <returns>XZ平面上の距離が20未満ならtrue。プレイヤーを取得できない場合はfalse。</returns>
	bool ShouldEscape();
#ifdef _DEBUG
	const SenseDebug& GetSenseDebug() const { return senseDebug_; }
#endif
};
