cbuffer GroundDustBuffer : register(b9)
{
	float4x4 DustInverseProjection;
	float4 DustDepthParameters;
	float4 DustFogColorDensity;
	float4 DustFogStart;
	float4 DustPassOptions; // x: 深度フェード、yzw: 比較用。
	float4 DustAppearance; // 蛇行、内部速度、ノイズスケール
	float4 DustBaseWindMode; // ワールドXZの単位風向、外観モード
	float4 DustVariation;
	float4 DustLayers;
	float4 DustDetail;
	float4 DustAirAndLight; // 空中変形モード、照明モード、強さ、色モード
	float4 DustTint;
}

struct DustPixel
{
	float4 position : SV_Position;
	float2 uv : TEXCOORD0;
	float3 viewPosition : TEXCOORD1;
	float4 nearShadow : TEXCOORD2;
	float4 farShadow : TEXCOORD3;
	nointerpolation float3 motion : TEXCOORD4;
	nointerpolation float terrain : TEXCOORD5; // 先端の透過率。負値は霧散中。
	nointerpolation float4 dispersal : TEXCOORD6; // 経過率、消失前線、拡散幅、拡散濃度
	float3 ribbon : TEXCOORD7; // 地表との交差マスク、拡散強度、局所霧散の進行率
};
