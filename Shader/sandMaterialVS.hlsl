#include "common.hlsl"
#include "sandMaterialIO.hlsli"

#ifdef SAND_TRIPLANAR_DEBUG
#include "sandMaterialConstants.hlsli"
struct TriplanarReferenceVertex
{
	float3 position;
	float3 normal;
};
StructuredBuffer<TriplanarReferenceVertex> TriplanarReference : register(t2);
#endif

SAND_PS_IN main(VS_IN input
#ifdef SAND_TRIPLANAR_DEBUG
	, uint vertexID : SV_VertexID
#endif
)
{
	SAND_PS_IN output;
	float4 worldPosition = mul(input.Position, World);
	float4 viewPosition = mul(worldPosition, View);
	output.Position = mul(viewPosition, Projection);
	output.Diffuse = input.Diffuse;
	output.WorldPosition = worldPosition.xyz;
	output.WorldNormal = mul(float4(input.Normal.xyz, 0.0), World).xyz;
	output.FixedUV = input.TexCoord;
	output.VertexLight = saturate(0.5 - 0.5 * dot(Light.Direction.xyz, normalize(output.WorldNormal)));
	output.NearShadowPosition = mul(worldPosition, LightViewProjection[NEAR_SHADOW_CASCADE]);
	output.FarShadowPosition = mul(worldPosition, LightViewProjection[FAR_SHADOW_CASCADE]);
	output.ViewDepth = viewPosition.z;
#ifdef SAND_TRIPLANAR_DEBUG
	output.ReferencePosition = output.WorldPosition;
	output.ReferenceNormal = output.WorldNormal;
	[branch]
	if (TriplanarFlags & (TRIPLANAR_FIXED_POSITION | TRIPLANAR_FIXED_WEIGHTS))
	{
		TriplanarReferenceVertex reference = TriplanarReference[vertexID];
		output.ReferencePosition = reference.position;
		output.ReferenceNormal = reference.normal;
	}
#endif
	return output;
}
