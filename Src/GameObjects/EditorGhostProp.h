#pragma once
#include "../Core/GameObject.h"
#include <string>

class Shader;
class GhostModelRender;

// StageEditor用：選択中モデルを“ゴースト”として表示するだけのオブジェクト（当たり判定なし）
class EditorGhostProp : public GameObject
{
private:
	std::string modelPath_;
	Shader* shader_ = nullptr;
	GhostModelRender* render_ = nullptr;

public:
	void Init() override;
	void SetModelPath(const char* path);
	const char* GetModelPath() const { return modelPath_.c_str(); }
	void SetAlpha(float a);
};





