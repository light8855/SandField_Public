#pragma once
#include "../Core/Component.h"
#include <DirectXMath.h>
#include <cstdint>

// 前方宣言
class PlayerInput;
class SandField;
class ParticleEmitter;

/// <summary>
/// プレイヤーのフィールド干渉（砂の隆起・陥没）と土埃エフェクトを制御するコンポーネント
/// </summary>
class PlayerActionSand : public Component
{
private:
	// --- 状態管理 ---
	bool isUsingSand_ = false;      // 現在砂を操作中か
	std::uint64_t operationCount_ = 0; // 実際に地形へ砂操作を適用した累計回数

	// --- 依存コンポーネント・参照オブジェクト ---
	PlayerInput* inputComponent_ = nullptr;
	SandField* sandField_ = nullptr;
	ParticleEmitter* sandEffect_ = nullptr;    // 砂操作時の土埃エフェクト用エミッタ

public:
	using Component::Component;

	void Init() override;
	void Update() override;
	bool IsUsingSand() const { return isUsingSand_; }
	std::uint64_t GetOperationCount() const { return operationCount_; }
};
