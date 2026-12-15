struct SAND_PS_IN
{
	float4 Position : SV_POSITION;
	float4 Diffuse : COLOR0;
	float3 WorldPosition : TEXCOORD0;
	float3 WorldNormal : TEXCOORD1;
	float4 NearShadowPosition : TEXCOORD2;
	float4 FarShadowPosition : TEXCOORD3;
	float ViewDepth : TEXCOORD4;
	float2 FixedUV : TEXCOORD5;
	float VertexLight : TEXCOORD6;
#ifdef SAND_TRIPLANAR_DEBUG
	float3 ReferencePosition : TEXCOORD7;
	float3 ReferenceNormal : TEXCOORD8;
#endif
};
