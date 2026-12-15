#include "EditorGhostProp.h"
#include "../Rendering/Shader.h"
#include "../Rendering/GhostModelRender.h"

void EditorGhostProp::Init()
{
	// 透明表現を効かせるため、既存のvertexLightingを使用（PSでalphaも出る）
	shader_ = AddComponent<Shader>();
	shader_->Load("Shader\\vertexLightingVS.cso", "Shader\\vertexLightingPS.cso");

	render_ = AddComponent<GhostModelRender>();

	if (!modelPath_.empty())
	{
		render_->Load(modelPath_.c_str());
	}
}

void EditorGhostProp::SetModelPath(const char* path)
{
	if (path == nullptr) return;
	modelPath_ = path;

	if (render_ != nullptr)
	{
		render_->Load(modelPath_.c_str());
	}
}

void EditorGhostProp::SetAlpha(float a)
{
	if (render_ != nullptr) render_->SetAlpha(a);
}





