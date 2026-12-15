#include "common.hlsl"

// Depth-only pass。Pixel Shader は設定せず、Light View/Projection から見た
// SV_POSITION の深度だけを Shadow Map へ書き込む。
float4 main(VS_IN input) : SV_POSITION
{
	float4 worldPosition = mul(input.Position, World);
	return mul(worldPosition, LightViewProjection[ActiveShadowCascade]);
}
