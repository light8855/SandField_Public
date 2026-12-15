#pragma once
#include "../Core/GameObject.h"
#include "../Utils/AnimBlendController.h"
#include <string>
#include <DirectXMath.h>

class SkinmeshModel;

class EndingPlayer : public GameObject
{
private:
	SkinmeshModel* skinmesh_ = nullptr;
	AnimBlendController anim_{ 0.1f };
	
	std::string motionPath_;
	std::string motionName_;
	DirectX::XMFLOAT3 spawnPos_ = { 0.0f, 7.5f, 0.0f };

public:
	// モーションのパスと、登録名、配置座標を設定する
	void Setup(const char* motionPath, const char* motionName, DirectX::XMFLOAT3 position);

	void Init() override;
	void Update() override;
	void Draw() override;
};
