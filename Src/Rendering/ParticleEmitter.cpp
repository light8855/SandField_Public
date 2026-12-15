#include "ParticleEmitter.h"
#include "CompiledShaderPath.h"
#include "InstanceVertexBuffer.h"
#include "../Core/Manager.h"
#include "../Core/Scene.h"
#include "../GameObjects/Camera.h"
#include "Renderer.h"
#include "Shader.h"
#include <algorithm>
#include <cstddef>
#include <cstring>
#include <fstream>
#include <iterator>
#include <random>
#include <wrl/client.h>
#include "../Core/GameObject.h"

namespace
{
	using Microsoft::WRL::ComPtr;

	struct ParticleInstance
	{
		XMFLOAT3 position;
		float size;
		XMFLOAT4 color;
	};
	static_assert(sizeof(ParticleInstance) == 32 && offsetof(ParticleInstance, color) == 16);

	// 回転は現在のカメラ正対方式と同じで、全粒子で共有する。
	// 動的バッファは全エミッタで再利用し、上限を超えたときだけ拡張する。
	struct ParticleDrawResources
	{
		ComPtr<ID3D11VertexShader> vertexShader;
		ComPtr<ID3D11InputLayout> layout;
		InstanceVertexBuffer<ParticleInstance> instances;
		bool shaderLoadAttempted = false;

		bool Prepare(ID3D11Device* device, UINT count)
		{
			if (!shaderLoadAttempted)
			{
				shaderLoadAttempted = true;
				std::ifstream stream(CompiledShaderPath("Shader/particleInstancedVS.cso"), std::ios::binary);
				const std::vector<char> bytecode((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
				const D3D11_INPUT_ELEMENT_DESC elements[]
				{
					{ "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(VERTEX_3D, Position), D3D11_INPUT_PER_VERTEX_DATA, 0 },
					{ "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(VERTEX_3D, TexCoord), D3D11_INPUT_PER_VERTEX_DATA, 0 },
					{ "PARTICLE_POSITION", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 0, D3D11_INPUT_PER_INSTANCE_DATA, 1 },
					{ "PARTICLE_COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, offsetof(ParticleInstance, color), D3D11_INPUT_PER_INSTANCE_DATA, 1 },
				};
				if (bytecode.empty() ||
					FAILED(device->CreateVertexShader(bytecode.data(), bytecode.size(), nullptr, &vertexShader)) ||
					FAILED(device->CreateInputLayout(elements, ARRAYSIZE(elements), bytecode.data(), bytecode.size(), &layout)))
				{
					vertexShader.Reset();
					return false;
				}
			}
			return vertexShader && layout && instances.Ensure(device,count);
		}
	};

	ParticleDrawResources s_particleDraw;
	ParticleEmitter::DrawQueue* s_transparentDraws = nullptr;
#ifdef _DEBUG
	ParticleEmitter::RenderingMode s_renderingMode = ParticleEmitter::RenderingMode::Instanced;
#endif

	// ランダム生成器
	std::random_device s_rd;
	std::mt19937 s_gen(s_rd());
	std::uniform_real_distribution<float> s_dist(0.0f, 1.0f);

	// ランダムな角度を生成
	float RandomAngle()
	{
		return s_dist(s_gen) * 3.14159f * 2.0f;
	}

	// -1.0 ~ 1.0のランダム値
	float RandomRange()
	{
		return s_dist(s_gen) * 2.0f - 1.0f;
	}
}

void ParticleEmitter::Init()
{
	// パーティクルプール確保
	particles_.resize(maxParticles_);
	for (auto& p : particles_)
	{
		p.active_ = false;
	}

	// Shader設定
	shader_ = GetGameObject()->AddComponent<Shader>();
	shader_->Load("Shader\\unlitTextureVS.cso", "Shader\\unlitTexturePS.cso");

	// DirectX11リソース作成
	CreateVertexBuffer();
	// 既存のSandEffectと同じテクスチャを使用
	LoadTexture(L"Asset\\Texture\\sand_brush_spritesheet_circular_masked_6x6_256.png");
}

void ParticleEmitter::Uninit()
{
	if (vertexBuffer_)
	{
		vertexBuffer_->Release();
		vertexBuffer_ = nullptr;
	}
	// ownsTexture_=true の場合のみ Release
	if (texture_ && ownsTexture_)
	{
		texture_->Release();
	}
	texture_ = nullptr;
	ownsTexture_ = false;
}

void ParticleEmitter::Update()
{
	if (!IsEnabled()) return;

	float deltaTime = Manager::GetDeltaTime();

	// 自動発生処理
	if (emitRate_ > 0.0f)
	{
		emitTimer_ += deltaTime;
		while (emitTimer_ >= 1.0f / emitRate_)
		{
			Emit(1);
			emitTimer_ -= 1.0f / emitRate_;
		}
	}

	// 全パーティクルを更新
	for (auto& p : particles_)
	{
		if (!p.active_) continue;

		// 寿命チェック
		p.age_ += deltaTime;
		if (p.age_ >= p.lifetime_)
		{
			p.active_ = false;
			continue;
		}

		// 物理更新
		p.velocity_.x += gravity_.x * deltaTime;
		p.velocity_.y += gravity_.y * deltaTime;
		p.velocity_.z += gravity_.z * deltaTime;

		p.position_.x += p.velocity_.x * deltaTime;
		p.position_.y += p.velocity_.y * deltaTime;
		p.position_.z += p.velocity_.z * deltaTime;

		// フェードアウト
		float t = p.age_ / p.lifetime_;
		p.color_.w = 1.0f - t;
	}

	if (destroyOwnerWhenFinished_ && hasEmitted_ && emitRate_ <= 0.0f)
	{
		bool hasActiveParticle = false;
		for (const auto& p : particles_)
		{
			if (p.active_)
			{
				hasActiveParticle = true;
				break;
			}
		}

		if (!hasActiveParticle)
		{
			GetGameObject()->Destroy();
		}
	}
}

void ParticleEmitter::CollectTransparentDraws(DrawQueue* queue)
{
	s_transparentDraws = queue;
}

void ParticleEmitter::Draw()
{
	if (!IsEnabled() || !vertexBuffer_ || !texture_) return;
	const UINT activeCount = ActiveCount();
	if (activeCount == 0) return;
	if (s_transparentDraws)
	{
		s_transparentDraws->emplace_back(this);
		return;
	}

	Scene* scene = Manager::GetScene();
	if (!scene) return;
	Camera* camera = scene->GetGameObject<Camera>();
	if (camera) DrawParticles(camera->GetViewMatrix(), activeCount);
}

void ParticleEmitter::ReleaseDrawResources()
{
	s_particleDraw = {};
}

#ifdef _DEBUG
ParticleEmitter::RenderingMode ParticleEmitter::GetRenderingMode()
{
	return s_renderingMode;
}

void ParticleEmitter::SetRenderingMode(RenderingMode mode)
{
	s_renderingMode = mode;
}
#endif

UINT ParticleEmitter::ActiveCount() const
{
	return static_cast<UINT>(std::count_if(particles_.begin(), particles_.end(),
		[](const Particle& particle) { return particle.active_; }));
}

UINT ParticleEmitter::DrawParticles(FXMMATRIX view, UINT activeCount)
{
	if (activeCount == 0) return 0;

	// ビュー逆行列(回転部分のみ)
	XMMATRIX invView = XMMatrixInverse(nullptr, view);
	invView.r[3] = XMVectorSet(0.0f, 0.0f, 0.0f, 1.0f);

	auto* context = Renderer::GetDeviceContext();
	bool instanced = false;
#ifdef _DEBUG
	if (s_renderingMode == RenderingMode::Instanced)
#endif
	{
		D3D11_MAPPED_SUBRESOURCE mapped{};
		if (s_particleDraw.Prepare(Renderer::GetDevice(), activeCount) &&
			SUCCEEDED(context->Map(s_particleDraw.instances.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped)))
		{
			auto* destination = static_cast<std::byte*>(mapped.pData);
			// 個別描画と同じスロット順で書き、半透明の重なり順を保つ。
			for (const auto& p : particles_)
			{
				if (!p.active_) continue;
				const ParticleInstance instance{ p.position_, p.size_, p.color_ };
				std::memcpy(destination, &instance, sizeof(instance));
				destination += sizeof(instance);
			}
			context->Unmap(s_particleDraw.instances.Get(), 0);
			instanced = true;
		}
	}

	if (shader_) shader_->Draw();
	const bool fogged = Renderer::BindFoggedTransparency();

	const UINT stride = sizeof(VERTEX_3D);
	const UINT offset = 0;
	context->IASetVertexBuffers(0, 1, &vertexBuffer_, &stride, &offset);
	context->PSSetShaderResources(0, 1, &texture_);
	context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);

	// 深度テストは継続し、書き込みのみ停止する。呼び出し元の状態は描画後に戻す。
	ComPtr<ID3D11DepthStencilState> previousDepth;
	UINT stencilRef = 0;
	context->OMGetDepthStencilState(&previousDepth, &stencilRef);
	ComPtr<ID3D11BlendState> previousBlend;
	float blendFactor[4]{};
	UINT sampleMask = 0;
	context->OMGetBlendState(&previousBlend, blendFactor, &sampleMask);
	Renderer::SetDepthEnable(false);
	if (useAdditiveBlend_) Renderer::SetBlendStateAdd();
	else Renderer::SetATCEnable(true);

	MATERIAL material{};
	material.Ambient = XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f);
	material.TextureEnable = true;
	if (fogged && useAdditiveBlend_) material.Emission.w = 1.f;
	if (instanced)
	{
		ComPtr<ID3D11Buffer> previousInstances;
		UINT previousStride = 0, previousOffset = 0;
		context->IAGetVertexBuffers(1, 1, &previousInstances, &previousStride, &previousOffset);
		auto* instances = s_particleDraw.instances.Get();
		const UINT instanceStride = sizeof(ParticleInstance);
		context->IASetVertexBuffers(1, 1, &instances, &instanceStride, &offset);
		context->IASetInputLayout(s_particleDraw.layout.Get());
		context->VSSetShader(s_particleDraw.vertexShader.Get(), nullptr, 0);
		Renderer::SetWorldMatrix(invView);
		material.Diffuse = XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f);
		Renderer::SetMaterial(material);
		context->DrawInstanced(4, activeCount, 0, 0);
		instances = previousInstances.Get();
		context->IASetVertexBuffers(1, 1, &instances, &previousStride, &previousOffset);
		if (shader_) shader_->Draw();
	}
	else
	{
		// 比較用の個別描画。インスタンス用リソースを使えない場合にも使用する。
		for (const auto& p : particles_)
		{
			if (!p.active_) continue;
			const XMMATRIX world = XMMatrixScaling(p.size_, p.size_, p.size_) * invView
				* XMMatrixTranslation(p.position_.x, p.position_.y, p.position_.z);
			Renderer::SetWorldMatrix(world);
			material.Diffuse = p.color_;
			Renderer::SetMaterial(material);
			context->Draw(4, 0);
		}
	}

	context->OMSetBlendState(previousBlend.Get(), blendFactor, sampleMask);
	context->OMSetDepthStencilState(previousDepth.Get(), stencilRef);
	return instanced ? 1u : activeCount;
}

void ParticleEmitter::Emit(int count)
{
	if (count > 0)
	{
		hasEmitted_ = true;
	}

	XMFLOAT3 emitPos = GetGameObject()->GetPosition();

	int emitted = 0;
	for (int i = 0; i < count; i++)
	{
		// 非アクティブなパーティクルを探す
		Particle* p = nullptr;
		for (auto& particle : particles_)
		{
			if (!particle.active_)
			{
				p = &particle;
				break;
			}
		}

		if (!p) continue;

		p->active_ = true;
		p->age_ = 0.0f;
		p->lifetime_ = particleLifetime_;
		p->position_ = emitPos;
		p->color_ = startColor_;
		p->size_ = particleSize_;

		// ランダムな方向に発射
		float angleXZ = RandomAngle();
		float angleY = s_dist(s_gen) * 0.5f - 0.25f;

		p->velocity_.x = cosf(angleXZ) * initialSpeed_;
		p->velocity_.y = initialSpeed_ * angleY;
		p->velocity_.z = sinf(angleXZ) * initialSpeed_;

		emitted++;
	}

}

void ParticleEmitter::SetTexture(ID3D11ShaderResourceView* tex)
{
	if (tex)
	{
		tex->AddRef();
	}

	if (texture_ && ownsTexture_)
	{
		texture_->Release();
	}

	texture_ = tex;
	ownsTexture_ = (texture_ != nullptr);
}

void ParticleEmitter::CreateVertexBuffer()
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

void ParticleEmitter::LoadTexture(const wchar_t* filename)
{
	TexMetadata metadata;
	ScratchImage image;
	HRESULT hr = LoadFromWICFile(filename, WIC_FLAGS_NONE, &metadata, image);

	if (SUCCEEDED(hr))
	{
		ID3D11ShaderResourceView* newTexture = nullptr;
		hr = CreateShaderResourceView(Renderer::GetDevice(), image.GetImages(), image.GetImageCount(), metadata, &newTexture);
		if (SUCCEEDED(hr) && newTexture != nullptr)
		{
			SetTexture(newTexture);
			newTexture->Release();
			return;
		}
		if (newTexture != nullptr)
		{
			newTexture->Release();
		}
	}

#ifdef _DEBUG
	char debugMsg[512];
	sprintf_s(debugMsg, "[ParticleEmitter] ERROR: Failed to load texture (HRESULT: 0x%08X)\n", hr);
	OutputDebugStringA(debugMsg);
#endif
}
