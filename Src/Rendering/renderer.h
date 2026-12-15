#pragma once
#include <string>

#include "../main.h"

struct VERTEX_3D
{
	XMFLOAT3 Position;
	XMFLOAT3 Normal;
	XMFLOAT4 Diffuse;
	XMFLOAT2 TexCoord;
};

struct MATERIAL
{
	XMFLOAT4	Ambient;
	XMFLOAT4	Diffuse;
	XMFLOAT4	Specular;
	XMFLOAT4	Emission;
	float		Shininess;
	BOOL		TextureEnable;
	float		Dummy[2];
};

struct LIGHT
{
	BOOL		Enable;
	BOOL		Dummy[3];
	XMFLOAT4	Direction;
	XMFLOAT4	Diffuse;
	XMFLOAT4	Ambient;
};

enum class ShadowCascade : UINT
{
	NEAR_RANGE,
	FAR_RANGE,
	COUNT
};

inline constexpr UINT SHADOW_CASCADE_COUNT = static_cast<UINT>(ShadowCascade::COUNT);

struct ShadowConstantBuffer
{
	XMFLOAT4X4 lightViewProjection_[SHADOW_CASCADE_COUNT];
	XMFLOAT2 texelSize_;
	float depthBias_;
	float shadowStrength_;
	UINT activeCascade_;
	UINT enabled_;
	float cascadeSplitDepth_;
	float cascadeBlendStart_;
};

// マテリアル構造体
struct MODEL_MATERIAL
{
	char Name[256];
	MATERIAL Material;
	char TextureName[256];
	ID3D11ShaderResourceView* Texture;
};

// 描画サブセット構造体
struct SUBSET
{
	unsigned int StartIndex;
	unsigned int IndexNum;
	MODEL_MATERIAL Material;
};

// モデル構造体
struct MODEL_OBJ
{
	VERTEX_3D* VertexArray;
	unsigned int VertexNum;

	unsigned int* IndexArray;
	unsigned int IndexNum;

	SUBSET* SubsetArray;
	unsigned int SubsetNum;
};

struct MODEL
{
	ID3D11Buffer* VertexBuffer;
	ID3D11Buffer* IndexBuffer;

	SUBSET* SubsetArray;
	unsigned int SubsetNum;
};

class SceneDepth;
class DistanceFogPass;
struct DistanceFogSettings;

class Renderer
{
private:

	static D3D_FEATURE_LEVEL       s_featureLevel;

	static ID3D11Device*           s_device;
	static ID3D11DeviceContext*    s_deviceContext;
	static IDXGISwapChain*         s_swapChain;
	static ID3D11RenderTargetView* s_renderTargetView;
	static SceneDepth s_sceneDepth;
	static DistanceFogPass s_distanceFog;

	static ID3D11Buffer*			s_worldBuffer;
	static ID3D11Buffer*			s_viewBuffer;
	static ID3D11Buffer*			s_projectionBuffer;
	static ID3D11Buffer*			s_materialBuffer;
	static ID3D11Buffer*			s_lightBuffer;
	static ID3D11Buffer*			s_shadowBuffer;

	static ID3D11DepthStencilView* s_shadowDepthStencilViews[SHADOW_CASCADE_COUNT];
	static ID3D11ShaderResourceView* s_shadowShaderResourceView;
	static ID3D11SamplerState* s_shadowSamplerState;
	static ID3D11SamplerState* s_samplerState;
	static ID3D11RasterizerState* s_shadowRasterizerState;
	static ID3D11VertexShader* s_shadowVertexShader;
	static ID3D11InputLayout* s_shadowVertexLayout;
	static XMFLOAT4 s_lightDirection;


	static ID3D11DepthStencilState* s_depthStateEnable;
	static ID3D11DepthStencilState* s_depthStateDisable;

	static ID3D11BlendState*		s_blendState;
	static ID3D11BlendState*		s_blendStateATC;
	static ID3D11BlendState*		s_blendStateAdd;

	static ID3D11RasterizerState*	s_rasterizerStateCullBack;
	static ID3D11RasterizerState*	s_rasterizerStateCullNone;

public:
	static bool Init();
	static bool ValidateStartupShaders(std::wstring& error);
	static void Uninit();
	static void Begin();
	static void End();

	static void SetDepthEnable(bool Enable);
	static void SetATCEnable(bool Enable);
	static void SetBlendStateAdd();
	static void SetCullMode(D3D11_CULL_MODE CullMode);
	static void SetWorldViewProjection2D();
	static void SetWorldMatrix(XMMATRIX WorldMatrix);
	static void SetViewMatrix(XMMATRIX ViewMatrix);
	static void SetProjectionMatrix(XMMATRIX ProjectionMatrix);
	static void SetMaterial(MATERIAL Material);
	static void SetLight(LIGHT Light);
	static const XMFLOAT4& GetLightDirection() { return s_lightDirection; }
	static bool BeginShadowPass(const XMFLOAT3& sceneCenter,
		FXMMATRIX cameraView, CXMMATRIX cameraProjection);
	static void SetShadowCascade(ShadowCascade cascade);
	static void EndShadowPass();

	static const SceneDepth& GetSceneDepth() { return s_sceneDepth; }
	static bool PrepareDistanceFog(FXMMATRIX view, CXMMATRIX projection, const DistanceFogSettings& settings);
	static void CompositeDistanceFog();
	static bool BindFoggedTransparency();
	static void EndFoggedTransparency();

	static ID3D11Device* GetDevice( void ){ return s_device; }
	static ID3D11DeviceContext* GetDeviceContext( void ){ return s_deviceContext; }

	static void CreateVertexShader(ID3D11VertexShader** VertexShader, ID3D11InputLayout** VertexLayout, const char* FileName);
	static void CreatePixelShader(ID3D11PixelShader** PixelShader, const char* FileName);
};
