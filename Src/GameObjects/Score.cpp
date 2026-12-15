#include "../main.h"
#include "../Core/Manager.h"
#include "../Rendering/Renderer.h"
#include "../Core/Scene.h"
#include "Score.h"
#include "Camera.h"
#include "../Rendering/Shader.h"

#include "../GameObjects/SceneTransition.h"
#include "../GameObjects/Timer.h"
#include <algorithm>
#include <string>

namespace
{
	// --- 定数定義 ---
	// 頂点情報
	constexpr float VERTEX_Z = 0.0f;
	constexpr float SCORE_WIDTH = 50.0f;
	constexpr float SCORE_HEIGHT = 50.0f;
	constexpr float SCORE_START_X = 125.0f;
	constexpr float SCORE_START_Y = 100.0f;
	constexpr float SCORE_OFFSET_X = 50.0f; // 桁あたりのX方向のずらし幅

	// テクスチャ分割情報
	constexpr int TEX_DIV_X = 13;
	constexpr int TEX_DIV_Y = 1;
	constexpr float TEX_U_STEP = 1.0f / TEX_DIV_X;
	constexpr float TEX_V_STEP = 1.0f / TEX_DIV_Y;

	// 表示桁数
	constexpr int SCORE_DIGIT_COUNT = 3;
}

void Score::AddCount(int Count)
{
	count_ += Count;
}

void Score::Init()
{
	AddComponent<Shader>()->Load("Shader\\unlitTextureVS.cso", "Shader\\unlitTexturePS.cso");

	VERTEX_3D vertex[4];

	vertex[0].Position = XMFLOAT3(0.0f, 0.0f, 0.0f);
	vertex[0].Normal = XMFLOAT3(0.0f, 1.0f, 0.0f);
	vertex[0].Diffuse = XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f);
	vertex[0].TexCoord = XMFLOAT2(0.0f, 0.0f);

	vertex[1].Position = XMFLOAT3(200.0f, 0.0f, 0.0f);
	vertex[1].Normal = XMFLOAT3(0.0f, 1.0f, 0.0f);
	vertex[1].Diffuse = XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f);
	vertex[1].TexCoord = XMFLOAT2(1.0f, 0.0f);

	vertex[2].Position = XMFLOAT3(0.0f, 200.0f, 0.0f);
	vertex[2].Normal = XMFLOAT3(0.0f, 1.0f, 0.0f);
	vertex[2].Diffuse = XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f);
	vertex[2].TexCoord = XMFLOAT2(0.0f, 1.0f);

	vertex[3].Position = XMFLOAT3(200.0f, 200.0f, 0.0f);
	vertex[3].Normal = XMFLOAT3(0.0f, 1.0f, 0.0f);
	vertex[3].Diffuse = XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f);
	vertex[3].TexCoord = XMFLOAT2(1.0f, 1.0f);

	// 頂点バッファ作成
	D3D11_BUFFER_DESC bd;
	ZeroMemory(&bd, sizeof(bd));
	bd.Usage = D3D11_USAGE_DYNAMIC;
	bd.ByteWidth = sizeof(VERTEX_3D) * 4;
	bd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
	bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;

	D3D11_SUBRESOURCE_DATA sd;
	ZeroMemory(&sd, sizeof(sd));
	sd.pSysMem = vertex;

	Renderer::GetDevice()->CreateBuffer(&bd, &sd, &vertexBuffer_);


	// テクスチャ読み込み
	TexMetadata metadata;
	ScratchImage image;
	LoadFromWICFile(L"Asset\\Texture\\number.png", WIC_FLAGS_NONE, &metadata, image);
	CreateShaderResourceView(Renderer::GetDevice(), image.GetImages(), image.GetImageCount(), metadata, &texture_);
	assert(texture_);

	count_ = 0;
	clear_ = false;
}

void Score::Update()
{
	if (count_ <= 0 && clear_ == false)
	{
		clear_ = true;
		
		// クリアした瞬間の残りタイムを取得
		float finalTime = 0.0f;
		Timer* timer = Manager::GetScene()->GetGameObject<Timer>();
		if(timer) {
			finalTime = timer->GetTimeLeft();
		}

		// 遷移管理クラスに任せる
		SceneTransition::Change(eScene::CLEAR, finalTime);
	}
}

void Score::Uninit()
{
	if (vertexBuffer_ != nullptr)
	{
		vertexBuffer_->Release();
		vertexBuffer_ = nullptr;
	}
	if (texture_ != nullptr)
	{
		texture_->Release();
		texture_ = nullptr;
	}
	GameObject::Uninit();
}

void Score::Draw()
{
	// シェーダー設定（コンポーネントから取得）
	Shader* shader = GetComponent<Shader>();
	if (shader == nullptr) return;
	shader->Draw();

	// ワールドマトリクス設定
	Renderer::SetWorldViewProjection2D();

	// 頂点バッファ設定
	UINT stride = sizeof(VERTEX_3D);
	UINT offset = 0;
	Renderer::GetDeviceContext()->IASetVertexBuffers(0, 1, &vertexBuffer_, &stride, &offset);

	// マテリアル設定
	MATERIAL material;
	ZeroMemory(&material, sizeof(material));
	material.Diffuse = XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f);
	material.Ambient = XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f);
	material.TextureEnable = true;
	Renderer::SetMaterial(material);

	// テクスチャ設定
	Renderer::GetDeviceContext()->PSSetShaderResources(0, 1, &texture_);

	// 描画用のローカル変数countを0以上に制限する
	int count = std::max(0, count_);

	for (int i = 0; i < SCORE_DIGIT_COUNT; i++)
	{
		// 10で割った余りで表示したい数字を求める
		int number = count % 10;
		// 桁送り
		count /= 10;

		// テクスチャ座標計算
		float tx = (number % TEX_DIV_X) * TEX_U_STEP;
		float ty = (number / TEX_DIV_Y) * TEX_V_STEP;

		// 頂点データ書き換え
		D3D11_MAPPED_SUBRESOURCE msr;
		Renderer::GetDeviceContext()->Map(vertexBuffer_, 0,	D3D11_MAP_WRITE_DISCARD, 0, &msr);
		VERTEX_3D* vertex = static_cast<VERTEX_3D*>(msr.pData);

		// 位置設定
		float x = SCORE_START_X - i * SCORE_OFFSET_X;
		float y = SCORE_START_Y;

		vertex[0].Position = XMFLOAT3(x, y, VERTEX_Z);
		vertex[0].Normal = XMFLOAT3(0.0f, 1.0f, 0.0f);
		vertex[0].Diffuse = XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f);
		vertex[0].TexCoord = XMFLOAT2(tx, ty);

		vertex[1].Position = XMFLOAT3(x + SCORE_WIDTH, y, VERTEX_Z);
		vertex[1].Normal = XMFLOAT3(0.0f, 1.0f, 0.0f);
		vertex[1].Diffuse = XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f);
		vertex[1].TexCoord = XMFLOAT2(tx + TEX_U_STEP, ty);

		vertex[2].Position = XMFLOAT3(x, y + SCORE_HEIGHT, VERTEX_Z);
		vertex[2].Normal = XMFLOAT3(0.0f, 1.0f, 0.0f);
		vertex[2].Diffuse = XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f);
		vertex[2].TexCoord = XMFLOAT2(tx, ty + TEX_V_STEP);

		vertex[3].Position = XMFLOAT3(x + SCORE_WIDTH, y + SCORE_HEIGHT, VERTEX_Z);
		vertex[3].Normal = XMFLOAT3(0.0f, 1.0f, 0.0f);
		vertex[3].Diffuse = XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f);
		vertex[3].TexCoord = XMFLOAT2(tx + TEX_U_STEP, ty + TEX_V_STEP);

		Renderer::GetDeviceContext()->Unmap(vertexBuffer_, 0);

		// ループ内で毎回頂点バッファを設定（Map/Unmap後に必要）
		Renderer::GetDeviceContext()->IASetVertexBuffers(0, 1, &vertexBuffer_, &stride, &offset);

		// プリミティブトポロジ設定
		Renderer::GetDeviceContext()->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);

		// ポリゴン描画
		Renderer::GetDeviceContext()->Draw(4, 0);
	}
}
