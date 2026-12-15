#include "EndingPlayer.h"
#include "../Rendering/SkinmeshModel.h"
#include "../Rendering/Shader.h"
#include "../Core/Manager.h"

void EndingPlayer::Setup(const char* motionPath, const char* motionName, DirectX::XMFLOAT3 position)
{
	motionPath_ = motionPath;
	motionName_ = motionName;
	spawnPos_ = position;
	
	position_ = spawnPos_;

	// Init() よりも後に呼ばれるため、ここでロードする
	if (skinmesh_ && !motionPath_.empty() && !motionName_.empty())
	{
		skinmesh_->LoadAnimation(motionPath_.c_str(), motionName_.c_str());
		anim_.Register(motionName_);
		anim_.SetDefault(motionName_);
		anim_.Request(motionName_);
	}
}

void EndingPlayer::Init()
{
	// 3Dライティング用のシェーダーを追加
	AddComponent<Shader>()->Load("Shader\\vertexLightingVS.cso", "Shader\\vertexLightingPS.cso");

	// モデルの追加と読み込み
	skinmesh_ = AddComponent<SkinmeshModel>();
	skinmesh_->Load("Asset\\Model\\Arrebola.fbx");

	// スケールと座標の設定
	scale_ = DirectX::XMFLOAT3(0.15f, 0.15f, 0.15f);
	
	// カメラの方を向くように180度回転させる
	rotation_ = DirectX::XMFLOAT3(0.0f, DirectX::XMConvertToRadians(180.0f), 0.0f); 
}

void EndingPlayer::Update()
{
	anim_.Tick(1.0f);
	anim_.Apply(skinmesh_);

	GameObject::Update();
}

void EndingPlayer::Draw()
{
	GameObject::Draw();
}
