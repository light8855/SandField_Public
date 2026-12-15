#include "CylinderObject.h"
#include "../Physics/CylinderCollider.h"
#include "../Rendering/Shader.h"
#include "../Rendering/ModelRender.h"
void CylinderObject::Init()
{
	AddComponent<Shader>()->Load("Shader\\vertexLightingVS.cso", "Shader\\vertexLightingPS.cso");
	AddComponent<ModelRender>()->Load("Asset\\Model\\cylinder.obj");
	AddComponent<CylinderCollider>()->SetCollisionProfile(CollisionProfile::WorldStatic);
}
