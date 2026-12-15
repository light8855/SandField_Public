#include "../main.h"
#include "Renderer.h"
#include "EnemyCountUI.h"
#include "Shader.h"
#include "SpriteRenderer.h"

void EnemyCountUI::Init()
{
	AddComponent<Shader>()->Load("Shader\\unlitTextureVS.cso", "Shader\\unlitTexturePS.cso");

	AddComponent<SpriteRenderer>()->Init(0, 0, 200, 200, "Asset\\Texture\\Count.png");
}