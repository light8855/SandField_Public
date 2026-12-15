#include "Bomb.h"
#include "../Core/Manager.h"
#include "../Core/Scene.h"
#include "../Physics/RigidBody.h"
#include "../Physics/CircleCollider.h"
#include "../Rendering/Shader.h"
#include "../Rendering/Renderer.h"
#include "../Rendering/SandField.h"
#include "../Rendering/ParticleEmitter.h"
#include "../Components/Shake.h"
#include "Camera.h"
#include "../Audio/SoundManager.h"

using namespace DirectX;

// staticメンバの定義（リンカーに1個だけ存在させる）
ID3D11ShaderResourceView* Bomb::s_particleTex_  = nullptr;
int                        Bomb::s_bombInstanceCount_ = 0;

void Bomb::Init()
{
	// RigidBody追加
	RigidBody* rb = AddComponent<RigidBody>();
	rb->SetUseGravity(true);
	rb->SetIsKinematic(false);
	rb->SetMass(10.0f);  // 力に対する加速度を決める質量。重力加速度は変わらない

	// CircleCollider追加（物理衝突）
	CircleCollider* collider = AddComponent<CircleCollider>();
	collider->SetCollisionProfile(CollisionProfile::Bomb);
	collider->SetLength(0.3f);

	// Shader追加
	AddComponent<Shader>()->Load("Shader\\unlitTextureVS.cso", "Shader\\unlitTexturePS.cso");

	// 描画リソース作成
	CreateVertexBuffer();
	LoadTexture(L"Asset\\Texture\\Bomb.png");

	// エフェクト用テクスチャ：初回のみルートからロードし、以降はポインタを共有
	if (s_particleTex_ == nullptr)
	{
		TexMetadata metadata;
		ScratchImage image;
		if (SUCCEEDED(LoadFromWICFile(L"Asset\\Texture\\Mask.png", WIC_FLAGS_NONE, &metadata, image)))
		{
			CreateShaderResourceView(Renderer::GetDevice(), image.GetImages(), image.GetImageCount(), metadata, &s_particleTex_);
		}
	}
	++s_bombInstanceCount_;
}

void Bomb::Uninit()
{
	if (vertexBuffer_)
	{
		vertexBuffer_->Release();
		vertexBuffer_ = nullptr;
	}
	if (texture_)
	{
		texture_->Release();
		texture_ = nullptr;
	}
	// 最後の1個が消滅する時にエフェクト用共有テクスチャを解放
	--s_bombInstanceCount_;
	if (s_bombInstanceCount_ <= 0 && s_particleTex_ != nullptr)
	{
		s_particleTex_->Release();
		s_particleTex_ = nullptr;
		s_bombInstanceCount_ = 0;
	}

	GameObject::Uninit();
}

void Bomb::Update()
{
	if (hasExploded_) return;
	if (isHeld_) return;

	// 寿命チェック
	age_ += Manager::GetDeltaTime();
	if (age_ >= lifetime_)
	{
		Explode();
		return;
	}

	// 地面との接触チェック
	Scene* scene = Manager::GetScene();
	if (scene)
	{
		SandField* sandField = scene->GetGameObject<SandField>();
		if (sandField)
		{
			XMFLOAT3 pos = GetPosition();
			float groundHeight = sandField->GetHeight(pos);
			
			// ボム中心のY座標が「地面の高さ＋0.2」以下になったら爆発
			if (pos.y <= groundHeight + 0.2f)
			{
				Explode();
				return;
			}
		}
	}
}

void Bomb::Draw()
{
	if (hasExploded_) return;
	if (!vertexBuffer_ || !texture_) return;

	// カメラ取得
	Scene* scene = Manager::GetScene();
	if (!scene) return;
	Camera* camera = scene->GetGameObject<Camera>();
	if (!camera) return;

	XMMATRIX view = camera->GetViewMatrix();

	// ビルボード用の逆ビュー行列
	XMMATRIX invView = XMMatrixInverse(nullptr, view);
	invView.r[3] = XMVectorSet(0.0f, 0.0f, 0.0f, 1.0f);

	// ワールド行列 = スケール × ビルボード回転 × 移動
	XMFLOAT3 pos = GetPosition();
	XMMATRIX world = XMMatrixScaling(size_, size_, size_)
		* invView
		* XMMatrixTranslation(pos.x, pos.y, pos.z);

	Renderer::SetWorldMatrix(world);

	// Shader設定
	Shader* shader = GetComponent<Shader>();
	if (shader) shader->Draw();
	Renderer::BindFoggedTransparency();

	// 頂点バッファ設定
	UINT stride = sizeof(VERTEX_3D);
	UINT offset = 0;
	Renderer::GetDeviceContext()->IASetVertexBuffers(0, 1, &vertexBuffer_, &stride, &offset);

	// テクスチャ設定
	Renderer::GetDeviceContext()->PSSetShaderResources(0, 1, &texture_);

	// プリミティブトポロジー設定
	Renderer::GetDeviceContext()->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);

	// アルファブレンド有効化
	Renderer::SetATCEnable(true);

	// マテリアル設定（赤色で目立たせる）
	MATERIAL material;
	ZeroMemory(&material, sizeof(material));
	material.Diffuse = XMFLOAT4(1.0f, 0.3f, 0.3f, 1.0f);  // 赤っぽく
	material.Ambient = XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f);
	material.TextureEnable = true;
	Renderer::SetMaterial(material);

	Renderer::GetDeviceContext()->Draw(4, 0);

	// アルファブレンド無効化
	Renderer::SetATCEnable(false);
}

void Bomb::OnColliderHit(GameObject* other)
{
	if (isHeld_) return;

	// 所有者との衝突は無視
	if (other == owner_) return;

	// まだ爆発していなければ爆発
	if (!hasExploded_)
	{
		Explode();
	}
}

void Bomb::SetHeld(bool held)
{
	isHeld_ = held;
	if (RigidBody* rb = GetComponent<RigidBody>())
	{
		rb->SetVelocity(XMFLOAT3(0.0f, 0.0f, 0.0f));
		rb->SetUseGravity(!held);
		rb->SetIsKinematic(held);
	}
}

void Bomb::Explode()
{
	if (hasExploded_) return;
	hasExploded_ = true;

	XMFLOAT3 explosionPos = GetPosition();
	Scene* scene = Manager::GetScene();
	if (!scene) return;

	// 爆発音を鳴らす
	SoundManager::Instance().Play("Bomb");

	// カメラシェイク（画面揺らし）で爆発の衝撃を表現
	Camera* camera = scene->GetGameObject<Camera>();
	if (camera != nullptr)
	{
		if (auto shake = camera->GetComponent<Shake>())
		{
			shake->StartShake(shakeTime_, shakePower_);
		}
	}

	// 砂を削る
	SandField* sandField = scene->GetGameObject<SandField>();
	if (sandField)
	{
		sandField->RemoveSandInRadius(explosionPos, explosionRadius_, sandDigDepth_);
	}

	// 炎のパーティクル（数を絞り、サイズを大きくして視覚的な迫力を維持）
	GameObject* fireObj = scene->AddGameObject<>(eLayer::BULLET);
	fireObj->SetPosition(explosionPos);
	ParticleEmitter* fireEmitter = fireObj->AddComponent<ParticleEmitter>();
	if (s_particleTex_) fireEmitter->SetTexture(s_particleTex_); // ポインタ渡し（ロードコストゼロ）
	fireEmitter->SetEmitRate(0.0f);
	fireEmitter->SetDestroyOwnerWhenFinished(true);
	fireEmitter->SetLifetime(0.6f);
	fireEmitter->SetInitialSpeed(15.0f);
	fireEmitter->SetSize(5.0f);
	fireEmitter->SetStartColor(XMFLOAT4(1.0f, 0.5f, 0.1f, 1.0f));
	fireEmitter->Emit(10);

	// 煙のパーティクル（同様に数を絞り、サイズを大きく）
	GameObject* smokeObj = scene->AddGameObject<>(eLayer::BULLET);
	smokeObj->SetPosition(explosionPos);
	ParticleEmitter* smokeEmitter = smokeObj->AddComponent<ParticleEmitter>();
	if (s_particleTex_) smokeEmitter->SetTexture(s_particleTex_); // ポインタ渡し
	smokeEmitter->SetEmitRate(0.0f);
	smokeEmitter->SetDestroyOwnerWhenFinished(true);
	smokeEmitter->SetLifetime(2.0f);
	smokeEmitter->SetInitialSpeed(5.0f);
	smokeEmitter->SetSize(6.0f);
	smokeEmitter->SetStartColor(XMFLOAT4(0.4f, 0.4f, 0.4f, 0.7f));
	smokeEmitter->SetGravity(XMFLOAT3(0.0f, -2.0f, 0.0f));
	smokeEmitter->Emit(8);

	// 自身を削除。炎・煙は独立した単発エフェクトとして寿命まで残る。
	Destroy();
}

void Bomb::CreateVertexBuffer()
{
	// ビルボード用の四角形頂点
	VERTEX_3D vertex[4];

	vertex[0].Position = XMFLOAT3(-1.0f, 1.0f, 0.0f);
	vertex[0].Normal = XMFLOAT3(0.0f, 1.0f, 0.0f);
	vertex[0].Diffuse = XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f);
	vertex[0].TexCoord = XMFLOAT2(0.0f, 0.0f);

	vertex[1].Position = XMFLOAT3(1.0f, 1.0f, 0.0f);
	vertex[1].Normal = XMFLOAT3(0.0f, 1.0f, 0.0f);
	vertex[1].Diffuse = XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f);
	vertex[1].TexCoord = XMFLOAT2(1.0f, 0.0f);

	vertex[2].Position = XMFLOAT3(-1.0f, -1.0f, 0.0f);
	vertex[2].Normal = XMFLOAT3(0.0f, 1.0f, 0.0f);
	vertex[2].Diffuse = XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f);
	vertex[2].TexCoord = XMFLOAT2(0.0f, 1.0f);

	vertex[3].Position = XMFLOAT3(1.0f, -1.0f, 0.0f);
	vertex[3].Normal = XMFLOAT3(0.0f, 1.0f, 0.0f);
	vertex[3].Diffuse = XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f);
	vertex[3].TexCoord = XMFLOAT2(1.0f, 1.0f);

	// 頂点バッファ作成
	D3D11_BUFFER_DESC bd{};
	ZeroMemory(&bd, sizeof(bd));
	bd.Usage = D3D11_USAGE_DEFAULT;
	bd.ByteWidth = sizeof(VERTEX_3D) * 4;
	bd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
	bd.CPUAccessFlags = 0;

	D3D11_SUBRESOURCE_DATA sd;
	ZeroMemory(&sd, sizeof(sd));
	sd.pSysMem = vertex;

	Renderer::GetDevice()->CreateBuffer(&bd, &sd, &vertexBuffer_);
}

void Bomb::LoadTexture(const wchar_t* filename)
{
	// テクスチャ読み込み
	TexMetadata metadata;
	ScratchImage image;
	HRESULT hr = LoadFromWICFile(filename, WIC_FLAGS_NONE, &metadata, image);

	if (SUCCEEDED(hr))
	{
		CreateShaderResourceView(Renderer::GetDevice(), image.GetImages(), image.GetImageCount(), metadata, &texture_);
	}
	else
	{
#ifdef _DEBUG
		char debugMsg[512];
		sprintf_s(debugMsg, "[Bomb] ERROR: Failed to load texture (HRESULT: 0x%08X)\n", hr);
		OutputDebugStringA(debugMsg);
#endif
		texture_ = nullptr;
	}
}

void Bomb::SetExplosionParams(float radius, float damage, float digDepth)
{
	explosionRadius_ = radius;
	explosionDamage_ = damage;
	sandDigDepth_ = digDepth;
}
