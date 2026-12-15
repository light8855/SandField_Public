


cbuffer WorldBuffer : register(b0)
{
	matrix World;
}
cbuffer ViewBuffer : register(b1)
{
	matrix View;
}
cbuffer ProjectionBuffer : register(b2)
{
	matrix Projection;
}




struct MATERIAL
{
	float4 Ambient;
	float4 Diffuse;
	float4 Specular;
	float4 Emission;
	float Shininess;
	bool TextureEnable;
	float2 Dummy;
};

cbuffer MaterialBuffer : register(b3)
{
	MATERIAL Material;
}




struct LIGHT
{
	bool Enable;
	bool3 Dummy;
	float4 Direction;
	float4 Diffuse;
	float4 Ambient;
};

cbuffer LightBuffer : register(b4)
{
	LIGHT Light;
}

// スライス番号は C++ 側の ShadowCascade に合わせる。
static const uint NEAR_SHADOW_CASCADE = 0;
static const uint FAR_SHADOW_CASCADE = 1;

// Directional Light の Shadow Map 変換と調整値。
// C++ 側の ShadowConstantBuffer とレイアウトを一致させる。
cbuffer ShadowBuffer : register(b5)
{
	matrix LightViewProjection[2];
	float2 ShadowTexelSize;
	float ShadowDepthBias;
	float ShadowStrength;
	uint ActiveShadowCascade;
	uint ShadowEnabled;
	float ShadowSplitDepth;
	float ShadowBlendStart;
}





struct VS_IN
{
	float4 Position		: POSITION0;
	float4 Normal		: NORMAL0;
	float4 Diffuse		: COLOR0;
	float2 TexCoord		: TEXCOORD0;
};


struct PS_IN
{
	float4 Position		: SV_POSITION;
	float4 Diffuse		: COLOR0;
	float2 TexCoord		: TEXCOORD0;
};
