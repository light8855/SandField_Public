cbuffer SunFlareBuffer : register(b10)
{
	float4 FlareViewport; // 左上と大きさ
	float4 FlareCenter;   // 太陽の画素座標、円盤半径、合成強度
	float4 FlareColor;
};

struct SunFlarePixel
{
	float4 position : SV_Position;
	nointerpolation float coverage : TEXCOORD0;
};
