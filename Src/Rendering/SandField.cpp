#include "SandField.h"
#include "Renderer.h"
#include "Shader.h"
#include <cmath>
#include <algorithm>
#include "../Physics/SurfaceDatabase.h"
#include <cstdio>
#include "../Utils/FileIO.h"
#include "ParticleEmitter.h"
#include "../Core/Scene.h"
#include "../Core/Manager.h"
#include "../Terrain/TerrainData.h"
#ifdef SAND_DENSE_MESH
#include <wrl/client.h>
#endif
#ifdef SAND_BENCHMARK_SUBDIVISION
#include <cstdlib>
#endif

namespace
{
	std::vector<uint32_t> MakeTerrainIndices(int width, int height)
	{
		std::vector<uint32_t> indices;
		indices.reserve((width - 1) * (height - 1) * 6);
		for (int z = 0; z < height - 1; ++z)
		{
			for (int x = 0; x < width - 1; ++x)
			{
				const uint32_t i0 = z * width + x;
				const uint32_t i1 = i0 + 1;
				const uint32_t i2 = i0 + width;
				const uint32_t i3 = i2 + 1;
				indices.push_back(i0); indices.push_back(i1); indices.push_back(i2);
				indices.push_back(i2); indices.push_back(i1); indices.push_back(i3);
			}
		}
		return indices;
	}
}

void SandField::Init()
{
	auto* legacyShader = AddComponent<Shader>();
	legacyShader->Load("Shader\\vertexLightingVS.cso", "Shader\\vertexLightingPS.cso");
#ifdef SAND_SURFACE_RENDERING
	legacyShader_ = legacyShader;
#endif
#ifdef SAND_BENCHMARK_SUBDIVISION
	sandMaterial_.Settings().glitterSoftEnabled = SandMaterialBenchmarkUsesBothReflections() ? 1u : 0u;
	const auto benchmarkMaterial = GetSandMaterialBenchmarkMode();
	if ((benchmarkMaterial == SandMaterialMode::GeneratedPbr && (!SetGeneratedSandPreset(GetGeneratedSandBenchmarkPreset()) ||
		!SetGeneratedNormal(GetGeneratedNormalBenchmarkMode(), true))) ||
		!SetSandMaterialMode(benchmarkMaterial))
	{
		MessageBoxW(GetWindow(), L"Could not load the selected sand material.",
			L"SandField benchmark", MB_OK | MB_ICONERROR);
		std::exit(EXIT_FAILURE);
	}
#endif

	// TerrainDataを生成
	terrain_ = new TerrainData();
	terrain_->Init(wide_, height_, cell_);

	// 砂の初期高さを設定（terrain_のバッファを直接使用）
	std::vector<float>& heights = terrain_->GetHeightBuffer();
	for (float& h : heights)
	{
		h = std::clamp(7.5f, sandMinHeight_, sandMaxHeight_);
	}

	int W = wide_;     // 横
	int H = height_;   // 奥行

	// 頂点バッファ生成
	{
		vertices_.resize(wide_ * height_);
		float fx = (wide_ - 1) * 0.5f;
		float fz = (height_ - 1) * 0.5f;
		
		for (int z = 0; z < height_; ++z)
		{
			for (int x = 0; x < wide_; ++x)
			{
				int i = Idx(x, z, wide_);
				float y = heights[i];  // terrain_の高さを使用
				vertices_[i].Position = XMFLOAT3((x - fx) * cell_, y, -(z - fz) * cell_);
				vertices_[i].Normal = XMFLOAT3(0, 1, 0);
				vertices_[i].Diffuse = XMFLOAT4(1, 1, 1, 1);
				vertices_[i].TexCoord = XMFLOAT2(x * 0.5f, z * 0.5f);
			}
		}

		D3D11_BUFFER_DESC bd;
		ZeroMemory(&bd, sizeof(bd));
		bd.Usage = D3D11_USAGE_DEFAULT;
		bd.ByteWidth = static_cast<UINT>(sizeof(VERTEX_3D) * vertices_.size());
		bd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
		bd.CPUAccessFlags = 0;

		D3D11_SUBRESOURCE_DATA sd;
		ZeroMemory(&sd, sizeof(sd));
		sd.pSysMem = vertices_.data();

		Renderer::GetDevice()->CreateBuffer(&bd, &sd, &vertexBuffer_);
	}

	// インデックスバッファ生成
	{
		indices_ = MakeTerrainIndices(wide_, height_);

		D3D11_BUFFER_DESC bd{};
		bd.Usage = D3D11_USAGE_IMMUTABLE; // インデックスは基本不変
		bd.ByteWidth = static_cast<UINT>(sizeof(uint32_t) * indices_.size());
		bd.BindFlags = D3D11_BIND_INDEX_BUFFER;

		D3D11_SUBRESOURCE_DATA sd{};
		sd.pSysMem = indices_.data();

		Renderer::GetDevice()->CreateBuffer(&bd, &sd, &indexBuffer_);

		// テクスチャ読み込み
		TexMetadata metadata;
		ScratchImage image;
		LoadFromWICFile(L"Asset\\Texture\\SandWave.png", WIC_FLAGS_NONE, &metadata, image);
		CreateShaderResourceView(Renderer::GetDevice(), image.GetImages(), image.GetImageCount(), metadata, &texture_);
		assert(texture_);
	}
#if defined(SAND_BENCHMARK_SUBDIVISION) && SAND_BENCHMARK_SUBDIVISION > 1
	if (!SetSurfacePreview(SandSurface::Interpolation::Bicubic, SAND_BENCHMARK_SUBDIVISION))
	{
		MessageBoxW(GetWindow(), L"Could not create the fixed sand benchmark mesh.",
			L"SandField benchmark", MB_OK | MB_ICONERROR);
		std::exit(EXIT_FAILURE);
	}
#endif
}

void SandField::Uninit()
{
#ifdef SAND_SURFACE_RENDERING
	sandMaterial_.Reset();
#ifdef SAND_FOOTPRINTS
	footprints_.Reset();
#endif
#ifdef _DEBUG
	appliedSandPreset_.reset();
#endif
	legacyShader_ = nullptr;
#endif
#ifdef SAND_DENSE_MESH
	ReleaseSurfacePreview();
	surfaceInterpolation_ = SandSurface::Interpolation::Triangles;
	surfaceSubdivision_ = 1;
#endif
#ifdef _DEBUG
	surfaceComparison_ = {};
	nextSurfaceComparison_ = {};
#endif
#ifdef SAND_BENCHMARK_SUBDIVISION
	meshUpdateMs_ = -1.0;
#endif
	if (terrain_ != nullptr)
	{
		terrain_->Uninit();
		delete terrain_;
		terrain_ = nullptr;
	}

	if (vertexBuffer_ != nullptr)
	{
		vertexBuffer_->Release();
		vertexBuffer_ = nullptr;
	}
	if (indexBuffer_ != nullptr)
	{
		indexBuffer_->Release();
		indexBuffer_ = nullptr;
	}
	if (texture_ != nullptr)
	{
		texture_->Release();
		texture_ = nullptr;
	}

	GameObject::Uninit();
}

void SandField::Update()
{
	GameObject::Update();
#ifdef SAND_FOOTPRINTS
	footprints_.PrepareDeformation(*this);
	footprints_.Update(Manager::GetDeltaTime());
#endif
}

#ifdef SAND_SURFACE_RENDERING
float SandField::GetFootprintDisplayHeight(XMFLOAT3 position)
{
#ifdef SAND_DENSE_MESH
	if (!surfaceVertices_.empty())
	{
		const float gx = std::clamp(position.x / cell_ + (wide_ - 1) * .5f, 0.f, float(wide_ - 1));
		const float gz = std::clamp(-position.z / cell_ + (height_ - 1) * .5f, 0.f, float(height_ - 1));
		return GetSurfaceMeshHeight(gx, gz);
	}
#endif
	return GetHeight(position);
}

XMFLOAT3 SandField::GetFootprintDisplayNormal(XMFLOAT3 position)
{
	constexpr float step = .10f;
	const float dx = GetFootprintDisplayHeight({position.x + step, 0, position.z}) -
		GetFootprintDisplayHeight({position.x - step, 0, position.z});
	const float dz = GetFootprintDisplayHeight({position.x, 0, position.z + step}) -
		GetFootprintDisplayHeight({position.x, 0, position.z - step});
	XMFLOAT3 result;
	XMStoreFloat3(&result, XMVector3Normalize(XMVectorSet(-dx, 2.f * step, -dz, 0.f)));
	return result;
}

bool SandField::SetSandMaterialMode(SandMaterialMode mode)
{
	if (legacyShader_ == nullptr || !sandMaterial_.SetMode(mode)) return false;
	return true;
}
#ifdef _DEBUG
bool SandField::CaptureTriplanarReference()
{
	const auto& activeMesh = surfaceVertices_.empty() ? vertices_ : surfaceVertices_;
	return sandMaterial_.CaptureTriplanarReference(activeMesh, GetWorldMatrix());
}
#endif
#endif

void SandField::Draw()
{
#ifdef SAND_SURFACE_RENDERING
	const bool customShader = sandMaterial_.UsesCustomShader();
	legacyShader_->SetEnabled(!customShader);
#endif
	GameObject::Draw();

	auto* ctx = Renderer::GetDeviceContext();

	// マテリアル/テクスチャ
	MATERIAL material{};
	material.Diffuse = XMFLOAT4(1, 1, 1, 1);
	// Shadow 中も地形の凹凸を読み取れるよう、Directional Light とは別の Ambient を残す。
	material.Ambient = XMFLOAT4(1, 1, 1, 1);
	material.TextureEnable = true;
#ifdef SAND_SURFACE_RENDERING
	if (sandMaterial_.Mode() == SandMaterialMode::SolidColor ||
		(!customShader && (sandMaterial_.Mode() == SandMaterialMode::DetailNormal ||
			sandMaterial_.Mode() == SandMaterialMode::SoftSpecular || sandMaterial_.Mode() == SandMaterialMode::Glitter)))
	{
		const auto& color = sandMaterial_.Settings().color;
		material.Diffuse = material.Ambient = XMFLOAT4(color.x, color.y, color.z, 1.0f);
		material.TextureEnable = false;
	}
#endif
	Renderer::SetMaterial(material);
#ifdef SAND_SURFACE_RENDERING
#ifdef _DEBUG
	if (!customShader) footprints_.ObserveDraw("legacy_path",false,false);
#endif
	if (customShader)
	{
		sandMaterial_.Bind();
#ifdef SAND_FOOTPRINTS
		footprints_.Bind(Renderer::GetDevice(), ctx, sandMaterial_.Mode() == SandMaterialMode::GeneratedPbr);
#endif
	}
	else
#endif
	ctx->PSSetShaderResources(0, 1, &texture_);

	DrawTerrainMesh();
#ifdef SAND_SURFACE_RENDERING
	if (customShader)
	{
#ifdef SAND_FOOTPRINTS
		footprints_.Unbind(ctx);
#endif
		sandMaterial_.Unbind();
	}
#endif
}

void SandField::DrawShadow()
{
	Renderer::SetWorldMatrix(GetWorldMatrix());
	DrawTerrainMesh();
}

void SandField::DrawTerrainMesh()
{
	// 影と本描画で同じメッシュを使い、編集行は先に描くパスで一度だけ転送する。
	UploadDirtyVertices();

	auto* vertices = vertexBuffer_;
	auto* indices = indexBuffer_;
	UINT indexCount = static_cast<UINT>(indices_.size());
#ifdef SAND_DENSE_MESH
	if (surfaceVertexBuffer_ != nullptr)
	{
		UploadSurfaceRows();
		vertices = surfaceVertexBuffer_;
		indices = surfaceIndexBuffer_;
		indexCount *= surfaceSubdivision_ * surfaceSubdivision_;
	}
#endif
	UINT stride = sizeof(VERTEX_3D);
	UINT offset = 0;
	auto* context = Renderer::GetDeviceContext();
	context->IASetVertexBuffers(0, 1, &vertices, &stride, &offset);
	context->IASetIndexBuffer(indices, DXGI_FORMAT_R32_UINT, 0);
	context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	context->DrawIndexed(indexCount, 0, 0);
}

void SandField::UploadDirtyVertices()
{
	if (dirtyZ0_ > dirtyZ1_) return;

	UploadVertexRows(dirtyZ0_, dirtyZ1_);
	dirtyZ0_ = INT_MAX;
	dirtyZ1_ = -1;
}

#ifdef SAND_DENSE_MESH
bool SandField::SetSurfacePreview(SandSurface::Interpolation interpolation, int subdivision,
	const SandMaterialPresetState* material
#ifdef _DEBUG
	, bool preserveProjection
#endif
)
{
	const auto applyMaterial = [&] { return material == nullptr || ApplySandPresetState(*material); };
	if (vertices_.empty() || (subdivision != 1 && subdivision != 2 && subdivision != 4 && subdivision != 8))
		return false;
	if (interpolation == surfaceInterpolation_ && subdivision == surfaceSubdivision_)
		return applyMaterial();
	if (subdivision == surfaceSubdivision_)
	{
		if (!applyMaterial()) return false;
		surfaceInterpolation_ = interpolation;
		RefreshSurfaceRows(0, height_ - 1);
	}
	else if (subdivision == 1)
	{
		if (!applyMaterial()) return false;
		ReleaseSurfacePreview();
	}
	else
	{
		auto* device = Renderer::GetDevice();
		if (device == nullptr) return false;

		const int width = (wide_ - 1) * subdivision + 1;
		const int height = (height_ - 1) * subdivision + 1;
		std::vector<VERTEX_3D> vertices(width * height);
#ifdef _DEBUG
		const auto start = std::chrono::steady_clock::now();
#endif
		RebuildSurfaceRows(vertices, interpolation, subdivision, 0, height - 1);
#ifdef _DEBUG
		const double updateMs = std::chrono::duration<double, std::milli>(
			std::chrono::steady_clock::now() - start).count();
#endif
		const auto indices = MakeTerrainIndices(width, height);

		D3D11_BUFFER_DESC vertexDesc{};
		vertexDesc.Usage = D3D11_USAGE_DEFAULT;
		vertexDesc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
		vertexDesc.ByteWidth = static_cast<UINT>(vertices.size() * sizeof(VERTEX_3D));
		D3D11_SUBRESOURCE_DATA vertexData{ vertices.data() };
		Microsoft::WRL::ComPtr<ID3D11Buffer> vertexBuffer;
		if (FAILED(device->CreateBuffer(&vertexDesc, &vertexData, vertexBuffer.GetAddressOf())))
			return false;

		D3D11_BUFFER_DESC indexDesc{};
		indexDesc.Usage = D3D11_USAGE_IMMUTABLE;
		indexDesc.BindFlags = D3D11_BIND_INDEX_BUFFER;
		indexDesc.ByteWidth = static_cast<UINT>(indices.size() * sizeof(uint32_t));
		D3D11_SUBRESOURCE_DATA indexData{ indices.data() };
		Microsoft::WRL::ComPtr<ID3D11Buffer> indexBuffer;
		if (FAILED(device->CreateBuffer(&indexDesc, &indexData, indexBuffer.GetAddressOf())))
			return false;

		// GPUバッファが揃うまでは素材を切り替えず、素材が読めるまでは旧メッシュを保持する。
		if (!applyMaterial()) return false;
		ReleaseSurfacePreview();
		surfaceVertexBuffer_ = vertexBuffer.Detach();
		surfaceIndexBuffer_ = indexBuffer.Detach();
		surfaceVertices_ = std::move(vertices);
#ifdef _DEBUG
		surfaceUpdateMs_ = updateMs;
#endif
	}

#ifdef _DEBUG
	if (surfaceSubdivision_ != subdivision)
	{
		const auto diagnostics = sandMaterial_.Diagnostics();
		sandMaterial_.ClearTriplanarReference();
		if (preserveProjection) sandMaterial_.Diagnostics() = diagnostics;
	}
#endif
	surfaceInterpolation_ = interpolation;
	surfaceSubdivision_ = subdivision;
#ifdef _DEBUG
	surfaceComparison_.current = false;
	nextSurfaceComparison_ = {};
#endif
	return true;
}

void SandField::ReleaseSurfacePreview()
{
	if (surfaceVertexBuffer_) surfaceVertexBuffer_->Release();
	if (surfaceIndexBuffer_) surfaceIndexBuffer_->Release();
	surfaceVertexBuffer_ = nullptr;
	surfaceIndexBuffer_ = nullptr;
	surfaceVertices_.clear();
	surfaceDirtyZ0_ = INT_MAX;
	surfaceDirtyZ1_ = -1;
#ifdef _DEBUG
	surfaceUpdateMs_ = 0.0;
#endif
}

void SandField::RebuildSurfaceRows(std::vector<VERTEX_3D>& vertices,
	SandSurface::Interpolation interpolation, int subdivision, int z0, int z1)
{
	const int width = (wide_ - 1) * subdivision + 1;
	const int height = (height_ - 1) * subdivision + 1;
	const float centerX = (wide_ - 1) * 0.5f;
	const float centerZ = (height_ - 1) * 0.5f;
	const float invSubdivision = 1.0f / subdivision;
	const auto heightAt = [this](int x, int z)
	{
		x = std::clamp(x, 0, wide_ - 1);
		z = std::clamp(z, 0, height_ - 1);
		return vertices_[z * wide_ + x].Position.y;
	};

	for (int z = z0; z <= z1; ++z)
	{
		const float gz = z * invSubdivision;
		const int cellZ = std::min(z / subdivision, height_ - 2);
		for (int x = 0; x < width; ++x)
		{
			const float gx = x * invSubdivision;
			const int cellX = std::min(x / subdivision, wide_ - 2);
			const float y = SandSurface::SampleHeight(interpolation, cellX, cellZ,
				gx - cellX, gz - cellZ, heightAt);
			auto& vertex = vertices[z * width + x];
			vertex.Position = { (gx - centerX) * cell_, y, -(gz - centerZ) * cell_ };
			vertex.Diffuse = { 1, 1, 1, 1 };
			vertex.TexCoord = { gx * 0.5f, gz * 0.5f };
		}
	}

	// Normals on the neighboring rows also depend on these heights.
	for (int z = std::max(0, z0 - 1); z <= std::min(height - 1, z1 + 1); ++z)
	{
		for (int x = 0; x < width; ++x)
			RecalcNormalAt(x, z, width, height, vertices);
	}
}

void SandField::RefreshSurfaceRows(int firstSourceRow, int lastSourceRow)
{
#ifdef _DEBUG
	surfaceComparison_.current = false;
#endif
	if (surfaceVertices_.empty()) return;

	const int subdivision = surfaceSubdivision_;
	const int lastRow = (height_ - 1) * subdivision;
	// 単調三次は対象セルの両側の格子も読むため、変更行から最大2セル分を再計算する。
	const int padding = surfaceInterpolation_ == SandSurface::Interpolation::Bicubic ? 2 : 1;
	const int z0 = std::max(0, (firstSourceRow - padding) * subdivision);
	const int z1 = std::min(lastRow, (lastSourceRow + padding) * subdivision);
#ifdef _DEBUG
	const auto start = std::chrono::steady_clock::now();
#endif
	RebuildSurfaceRows(surfaceVertices_, surfaceInterpolation_, subdivision, z0, z1);
#ifdef _DEBUG
	surfaceUpdateMs_ = std::chrono::duration<double, std::milli>(
		std::chrono::steady_clock::now() - start).count();
#endif
	surfaceDirtyZ0_ = std::min(surfaceDirtyZ0_, std::max(0, z0 - 1));
	surfaceDirtyZ1_ = std::max(surfaceDirtyZ1_, std::min(lastRow, z1 + 1));
}

void SandField::UploadSurfaceRows()
{
	if (surfaceDirtyZ0_ > surfaceDirtyZ1_) return;

	const UINT width = (wide_ - 1) * surfaceSubdivision_ + 1;
	const UINT first = surfaceDirtyZ0_ * width;
	const UINT end = (surfaceDirtyZ1_ + 1) * width;
	const UINT stride = sizeof(VERTEX_3D);
	const D3D11_BOX box{ first * stride, 0, 0, end * stride, 1, 1 };
	Renderer::GetDeviceContext()->UpdateSubresource(surfaceVertexBuffer_,
		0, &box, surfaceVertices_.data() + first, 0, 0);
	surfaceDirtyZ0_ = INT_MAX;
	surfaceDirtyZ1_ = -1;
}

float SandField::GetSurfaceMeshHeight(float gx, float gz) const
{
	const auto& vertices = surfaceVertices_.empty() ? vertices_ : surfaceVertices_;
	const int width = (wide_ - 1) * surfaceSubdivision_ + 1;
	const int height = (height_ - 1) * surfaceSubdivision_ + 1;
	gx *= surfaceSubdivision_;
	gz *= surfaceSubdivision_;
	const int x = std::min(static_cast<int>(gx), width - 2);
	const int z = std::min(static_cast<int>(gz), height - 2);
	const int i = z * width + x;
	return SandSurface::TriangleHeight(vertices[i].Position.y, vertices[i + 1].Position.y,
		vertices[i + width].Position.y, vertices[i + width + 1].Position.y, gx - x, gz - z);
}

#endif

#ifdef _DEBUG
const SandField::SurfaceComparison& SandField::GetSurfaceComparison()
{
	const auto now = std::chrono::steady_clock::now();
	if (surfaceComparison_.current || now < nextSurfaceComparison_ || vertices_.empty())
		return surfaceComparison_;

	SurfaceComparison result{};
	const float edgeX = static_cast<float>(wide_ - 1);
	const float edgeZ = static_cast<float>(height_ - 1);
	const auto sample = [&](float gx, float gz, HeightError& stats)
	{
		const XMFLOAT3 position{ (gx - edgeX * 0.5f) * cell_, 0, -(gz - edgeZ * 0.5f) * cell_ };
		const float error = std::abs(GetSurfaceMeshHeight(gx, gz) - GetHeight(position));
		stats.maximum = std::max(stats.maximum, error);
		stats.mean += error;
		++stats.samples;
	};

	// Fixed coordinates across all settings, between the 4x vertices.
	constexpr float step = 0.25f;
	for (float z = step * 0.5f; z < edgeZ; z += step)
	{
		for (float x = step * 0.5f; x < edgeX; x += step)
			sample(x, z, result.interior);
		sample(0, z, result.perimeter);
		sample(edgeX, z, result.perimeter);
	}
	for (float x = step * 0.5f; x < edgeX; x += step)
	{
		sample(x, 0, result.perimeter);
		sample(x, edgeZ, result.perimeter);
	}
	result.interior.mean /= result.interior.samples;
	result.perimeter.mean /= result.perimeter.samples;
	result.current = true;
	surfaceComparison_ = result;
	nextSurfaceComparison_ = std::chrono::steady_clock::now() + std::chrono::milliseconds(500);
	return surfaceComparison_;
}
#endif

float SandField::GetHeight(XMFLOAT3 Position)
{
	const int W = wide_;
	const int H = height_;
	const float cell = cell_;

	// グリッド座標（整数セル）
	int x = (int)std::floor(Position.x / cell + (W - 1) * 0.5f);
	int z = (int)std::floor(-Position.z / cell + (H - 1) * 0.5f);

	// 範囲外チェック（範囲外の場合は端の頂点の高さをそのまま返す）
	bool isOutOfBounds = (x < 0 || x >= W - 1 || z < 0 || z >= H - 1);
	if (isOutOfBounds)
	{
		// 範囲外の場合は、最も近い端の頂点の高さを返す
		x = std::clamp(x, 0, W - 1);
		z = std::clamp(z, 0, H - 1);
		return vertices_[Idx(x, z, W)].Position.y;
	}

	// 境界（x+1,z+1を使うので -2 までクランプ）
	x = std::clamp(x, 0, W - 2);
	z = std::clamp(z, 0, H - 2);

	// 4隅のワールド頂点を vector から取得
	const XMFLOAT3 pos0 = vertices_[Idx(x, z, W)].Position; // (x,z)
	const XMFLOAT3 pos1 = vertices_[Idx(x + 1, z, W)].Position; // (x+1,z)
	const XMFLOAT3 pos2 = vertices_[Idx(x, z + 1, W)].Position; // (x,z+1)
	const XMFLOAT3 pos3 = vertices_[Idx(x + 1, z + 1, W)].Position; // (x+1,z+1)

	XMFLOAT3 v12, v1p;
	v12.x = pos2.x - pos1.x;
	v12.y = pos2.y - pos1.y;
	v12.z = pos2.z - pos1.z;

	v1p.x = Position.x - pos1.x;
	v1p.y = Position.y - pos1.y;
	v1p.z = Position.z - pos1.z;

	// 外積
	float cy = v12.z * v1p.x - v12.x * v1p.z;

	XMFLOAT3 n;
	if (cy > 0.0f)
	{
		// 左上ポリゴン
		XMFLOAT3 v10;
		v10.x = pos0.x - pos1.x;
		v10.y = pos0.y - pos1.y;
		v10.z = pos0.z - pos1.z;

		// 外積
		n.x = v10.y * v12.z - v10.z * v12.y;
		n.y = v10.z * v12.x - v10.x * v12.z;
		n.z = v10.x * v12.y - v10.y * v12.x;
	}
	else
	{
		// 右下ポリゴン
		XMFLOAT3 v13;
		v13.x = pos3.x - pos1.x;
		v13.y = pos3.y - pos1.y;
		v13.z = pos3.z - pos1.z;

		// 外積
		n.x = v12.y * v13.z - v12.z * v13.y;
		n.y = v12.z * v13.x - v12.x * v13.z;
		n.z = v12.x * v13.y - v12.y * v13.x;
	}

	// 法線のY成分が0に近い場合の安全チェック
	if (std::abs(n.y) < 1e-6f)
	{
		// 法線が水平すぎる場合は、最も近い頂点の高さを返す
		return pos1.y;
	}

	// 高さ取得
	float py = -(n.x * (Position.x - pos1.x) + n.z * (Position.z - pos1.z)) / n.y + pos1.y;

	return py;
}

XMFLOAT3 SandField::GetNormal(XMFLOAT3 Position)
{
	const int W = wide_;
	const int H = height_;
	const float cell = cell_;

	// 連続的な法線が欲しいので、セル四隅の「頂点法線」を補間する。
	// ※ 三角形外積ベースよりも境界でのガタつきが減る（メッシュが粗いほど効果が出る）
	const float gx = Position.x / cell + (W - 1) * 0.5f;
	const float gz = -Position.z / cell + (H - 1) * 0.5f;

	int x0 = (int)std::floor(gx);
	int z0 = (int)std::floor(gz);

	// 範囲外は上向き
	if (x0 < 0 || x0 >= W - 1 || z0 < 0 || z0 >= H - 1)
		return XMFLOAT3(0.0f, 1.0f, 0.0f);

	x0 = std::clamp(x0, 0, W - 2);
	z0 = std::clamp(z0, 0, H - 2);

	const float tx = std::clamp(gx - (float)x0, 0.0f, 1.0f);
	const float tz = std::clamp(gz - (float)z0, 0.0f, 1.0f);

	const XMFLOAT3 n00 = vertices_[Idx(x0, z0, W)].Normal;
	const XMFLOAT3 n10 = vertices_[Idx(x0 + 1, z0, W)].Normal;
	const XMFLOAT3 n01 = vertices_[Idx(x0, z0 + 1, W)].Normal;
	const XMFLOAT3 n11 = vertices_[Idx(x0 + 1, z0 + 1, W)].Normal;

	auto lerp3 = [](const XMFLOAT3& a, const XMFLOAT3& b, float t) -> XMFLOAT3
	{
		return XMFLOAT3(
			a.x + (b.x - a.x) * t,
			a.y + (b.y - a.y) * t,
			a.z + (b.z - a.z) * t
		);
	};

	const XMFLOAT3 n0 = lerp3(n00, n10, tx);
	const XMFLOAT3 n1 = lerp3(n01, n11, tx);
	XMFLOAT3 n = lerp3(n0, n1, tz);

	float len = std::sqrt(n.x * n.x + n.y * n.y + n.z * n.z);
	if (len < 1e-6f) return XMFLOAT3(0.0f, 1.0f, 0.0f);
	n.x /= len; n.y /= len; n.z /= len;
	if (n.y < 0.0f) { n.x = -n.x; n.y = -n.y; n.z = -n.z; }
	return n;
}

GroundInfo SandField::SampleGround(XMFLOAT3 Position)
{
	GroundInfo info{};

	const int W = wide_;
	const int H = height_;
	const float cell = cell_;

	int x = (int)std::floor(Position.x / cell + (W - 1) * 0.5f);
	int z = (int)std::floor(-Position.z / cell + (H - 1) * 0.5f);
	const bool isOutOfBounds = (x < 0 || x >= W - 1 || z < 0 || z >= H - 1);

	info.valid = !isOutOfBounds;
	info.height = GetHeight(Position);
	info.normal = GetNormal(Position);
	info.slopeCos = std::clamp(info.normal.y, -1.0f, 1.0f);

	// 素材タイプに応じて物性を取得
	info.surface = SurfaceDatabase::GetParams(surfaceType_);

	return info;
}

void SandField::SetHeight(XMFLOAT3 Position, float inHeight)
{
	const int   W = wide_;
	const int   H = height_;
	const float cell = cell_;

	// ワールド→グリッド（原点はグリッド中心）
	int cx = (int)std::floor(Position.x / cell + (W - 1) * 0.5f);
	int cz = (int)std::floor(-Position.z / cell + (H - 1) * 0.5f);
	if (cx < 0 || cx >= W || cz < 0 || cz >= H) return; // 画外

	// ブラシ設定
	float radiusCells = 3.5f;    // 掘る範囲
	float strength = inHeight;   // 負で掘る／正で盛る

	// 円形ソフトブラシで高さ配列（vector）を書き換え
	SoftBrush(terrain_->GetHeightBuffer().data(), W, H, cx, cz, radiusCells, strength);

	// 影響範囲（+1セル余裕）
	int x0 = (int)std::floor(cx - radiusCells) - 1;
	int x1 = (int)std::ceil(cx + radiusCells) + 1;
	int z0 = (int)std::floor(cz - radiusCells) - 1;
	int z1 = (int)std::ceil(cz + radiusCells) + 1;
	x0 = std::clamp(x0, 0, W - 1); x1 = std::clamp(x1, 0, W - 1);
	z0 = std::clamp(z0, 0, H - 1); z1 = std::clamp(z1, 0, H - 1);

	// CPU頂点・法線・危険度を更新し、GPU転送用の変更範囲を記録する
	HeightToVertices(x0, z0, x1, z1);
}

#ifdef _DEBUG
void SandField::ApplyBrushWorld(XMFLOAT3 worldPos, float radiusWorld, float deltaHeight)
{
	const int   W = wide_;
	const int   H = height_;
	const float cell = cell_;
	if (W <= 0 || H <= 0) return;

	// ワールド→グリッド
	const int cx = (int)std::floor(worldPos.x / cell + (W - 1) * 0.5f);
	const int cz = (int)std::floor(-worldPos.z / cell + (H - 1) * 0.5f);
	if (cx < 0 || cx >= W || cz < 0 || cz >= H) return;

	const float radiusCells = std::max(0.01f, radiusWorld / cell);
	SoftBrush(terrain_->GetHeightBuffer().data(), W, H, cx, cz, radiusCells, deltaHeight);

	// 影響範囲（+1セル余裕）
	int x0 = (int)std::floor(cx - radiusCells) - 1;
	int x1 = (int)std::ceil(cx + radiusCells) + 1;
	int z0 = (int)std::floor(cz - radiusCells) - 1;
	int z1 = (int)std::ceil(cz + radiusCells) + 1;
	x0 = std::clamp(x0, 0, W - 1); x1 = std::clamp(x1, 0, W - 1);
	z0 = std::clamp(z0, 0, H - 1); z1 = std::clamp(z1, 0, H - 1);
	HeightToVertices(x0, z0, x1, z1);
}

void SandField::ApplyFlattenWorld(XMFLOAT3 worldPos, float radiusWorld, float strength01, float targetHeight)
{
	const int   W = wide_;
	const int   H = height_;
	const float cell = cell_;
	if (W <= 0 || H <= 0) return;

	// ワールド→グリッド
	const int cx = (int)std::floor(worldPos.x / cell + (W - 1) * 0.5f);
	const int cz = (int)std::floor(-worldPos.z / cell + (H - 1) * 0.5f);
	if (cx < 0 || cx >= W || cz < 0 || cz >= H) return;

	const float radiusCells = std::max(0.01f, radiusWorld / cell);
	const float s = std::clamp(strength01, 0.0f, 1.0f);

	const int x0 = std::max(0, (int)std::floor(cx - radiusCells));
	const int z0 = std::max(0, (int)std::floor(cz - radiusCells));
	const int x1 = std::min(W - 1, (int)std::ceil(cx + radiusCells));
	const int z1 = std::min(H - 1, (int)std::ceil(cz + radiusCells));

	const float invR = 1.0f / radiusCells;
	const float tgt = std::clamp(targetHeight, sandMinHeight_, sandMaxHeight_);
	for (int z = z0; z <= z1; ++z)
	{
		for (int x = x0; x <= x1; ++x)
		{
			const float dx = float(x - cx);
			const float dz = float(z - cz);
			const float r = std::sqrt(dx * dx + dz * dz);
			if (r > radiusCells) continue;

			const float t = r * invR;          // 0..1
			const float w = 0.5f * (std::cos(PI * t) + 1.0f);

			float& v = terrain_->GetHeightBuffer()[Idx(x, z, W)];
			v = std::clamp(v + (tgt - v) * (s * w), sandMinHeight_, sandMaxHeight_);
		}
	}

	// 影響範囲（+1セル余裕）
	int ux0 = x0 - 1, ux1 = x1 + 1, uz0 = z0 - 1, uz1 = z1 + 1;
	ux0 = std::clamp(ux0, 0, W - 1); ux1 = std::clamp(ux1, 0, W - 1);
	uz0 = std::clamp(uz0, 0, H - 1); uz1 = std::clamp(uz1, 0, H - 1);
	HeightToVertices(ux0, uz0, ux1, uz1);
}
#endif

void SandField::RemoveSandInRadius(XMFLOAT3 center, float radius, float depth)
{
	const int W = wide_;
	const int H = height_;
	const float cell = cell_;
	if (W <= 0 || H <= 0 || radius <= 0.0f) return;

	// ワールド→グリッド
	const int cx = (int)std::floor(center.x / cell + (W - 1) * 0.5f);
	const int cz = (int)std::floor(-center.z / cell + (H - 1) * 0.5f);
	if (cx < 0 || cx >= W || cz < 0 || cz >= H) return;

	const float radiusCells = std::max(0.01f, radius / cell);

	// 球状に削る（中心で最も深く、外側に向かって減衰）
	const int x0 = std::max(0, (int)std::floor(cx - radiusCells));
	const int z0 = std::max(0, (int)std::floor(cz - radiusCells));
	const int x1 = std::min(W - 1, (int)std::ceil(cx + radiusCells));
	const int z1 = std::min(H - 1, (int)std::ceil(cz + radiusCells));

	const float invR = 1.0f / radiusCells;

	for (int z = z0; z <= z1; ++z)
	{
		for (int x = x0; x <= x1; ++x)
		{
			const float dx = float(x - cx);
			const float dz = float(z - cz);
			const float r = std::sqrt(dx * dx + dz * dz);
			if (r > radiusCells) continue;

			// 減衰カーブ（中心で1.0、外側で0.0）
			const float t = r * invR;  // 0..1
			const float w = 0.5f * (std::cos(PI * t) + 1.0f);

			// 砂を削る（負の値）
			float& v = terrain_->GetHeightBuffer()[Idx(x, z, W)];
			v = std::clamp(v - depth * w, sandMinHeight_, sandMaxHeight_);
		}
	}

	// 影響範囲の頂点を更新
	int ux0 = x0 - 1, ux1 = x1 + 1, uz0 = z0 - 1, uz1 = z1 + 1;
	ux0 = std::clamp(ux0, 0, W - 1); ux1 = std::clamp(ux1, 0, W - 1);
	uz0 = std::clamp(uz0, 0, H - 1); uz1 = std::clamp(uz1, 0, H - 1);
	HeightToVertices(ux0, uz0, ux1, uz1);


}

bool SandField::SaveHeightmap(const char* path) const
{
	if (terrain_ == nullptr || path == nullptr || path[0] == '\0') return false;
	const char magic[8] = { 'S','A','N','D','v','1','\0','\0' };
	const int32_t W = wide_, H = height_;
	const auto& heights = terrain_->GetHeightBuffer();
	const uint32_t count = static_cast<uint32_t>(heights.size());
	std::string contents(magic, sizeof(magic));
	contents.append(reinterpret_cast<const char*>(&W), sizeof(W));
	contents.append(reinterpret_cast<const char*>(&H), sizeof(H));
	contents.append(reinterpret_cast<const char*>(&cell_), sizeof(cell_));
	contents.append(reinterpret_cast<const char*>(&count), sizeof(count));
	if (count > 0) contents.append(reinterpret_cast<const char*>(heights.data()), count * sizeof(float));
	return FileIO::WriteFileAtomically(path, contents);
}

bool SandField::LoadHeightmap(const char* path)
{
	if (terrain_ == nullptr || path == nullptr || path[0] == '\0') return false;
	FILE* f = nullptr;
	fopen_s(&f, path, "rb");
	if (f == nullptr) return false;
	const char expected[8] = { 'S','A','N','D','v','1','\0','\0' };
	char magic[8]{};
	int32_t W = 0, H = 0;
	float cell = 0.0f;
	uint32_t count = 0;
	const bool headerRead = fread(magic, 1, sizeof(magic), f) == sizeof(magic)
		&& fread(&W, sizeof(W), 1, f) == 1
		&& fread(&H, sizeof(H), 1, f) == 1
		&& fread(&cell, sizeof(cell), 1, f) == 1
		&& fread(&count, sizeof(count), 1, f) == 1;
	if (!headerRead || memcmp(magic, expected, sizeof(magic)) != 0
		|| W != wide_ || H != height_ || count != static_cast<uint32_t>(wide_ * height_)
		|| !std::isfinite(cell) || cell != cell_)
	{
		fclose(f);
		return false;
	}
	std::vector<float> loaded(count);
	const bool dataRead = fread(loaded.data(), sizeof(float), count, f) == count;
	const bool closed = fclose(f) == 0;
	if (!dataRead || !closed) return false;
	for (float& value : loaded)
	{
		if (!std::isfinite(value)) return false;
		value = std::clamp(value, sandMinHeight_, sandMaxHeight_);
	}
#ifdef SAND_FOOTPRINTS
	footprints_.Clear();
#endif
	// 完全に読み終えてからデータと表示を同時に更新する。
	terrain_->GetHeightBuffer() = std::move(loaded);
	const auto& heights = terrain_->GetHeightBuffer();
	for (size_t i = 0; i < vertices_.size() && i < heights.size(); ++i)
		vertices_[i].Position.y = heights[i];
	terrain_->UpdateDangerMap(0.70f);
	RecalcNormalsAndUploadAll();
	return true;
}

void SandField::SoftBrush(float* h, int W, int H, int cx, int cz, float radius, float strength)
{
	if (radius <= 0.0f || !h) return;

	const int x0 = std::max(0, (int)std::floor(cx - radius));
	const int z0 = std::max(0, (int)std::floor(cz - radius));
	const int x1 = std::min(W - 1, (int)std::ceil (cx + radius));
	const int z1 = std::min(H - 1, (int)std::ceil (cz + radius));

	const float invR = 1.0f / radius;

	for (int z = z0; z <= z1; ++z)
	{
		for (int x = x0; x <= x1; ++x)
		{
			const float dx = float(x - cx);
			const float dz = float(z - cz);
			const float r  = std::sqrt(dx*dx + dz*dz);
			if (r > radius) continue;

			// 滑らかな減衰カーブ（レイズドコサイン関数）: w = 0.5 * (cos(pi * t) + 1),  t = r/R
			const float t = r * invR;          // 0..1
			const float w = 0.5f * (std::cos(PI * t) + 1.0f);

			float& v = h[z * W + x];
			v = std::clamp(v + strength * w, sandMinHeight_, sandMaxHeight_);
		}
	}
}

void SandField::HeightToVertices(int x0, int z0, int x1, int z1)
{
	int W = wide_, H = height_;
	if (W <= 0 || H <= 0) return;
#ifdef SAND_BENCHMARK_SUBDIVISION
	const auto meshStart = std::chrono::steady_clock::now();
#endif

	// 範囲をクランプ
	x0 = std::clamp(x0, 0, W - 1);
	x1 = std::clamp(x1, 0, W - 1);
	z0 = std::clamp(z0, 0, H - 1);
	z1 = std::clamp(z1, 0, H - 1);

#ifdef SAND_FOOTPRINTS
	footprints_.TerrainEdited(*this, x0, z0, x1, z1);
#endif
	// 高さを反映
	std::vector<float>& tHeights = terrain_->GetHeightBuffer();

	for (int z = z0; z <= z1; ++z)
	{
		for (int x = x0; x <= x1; ++x) 
		{
			int i = Idx(x, z, W);
			float h = tHeights[i];
			vertices_[i].Position.y = h;
		}
	}

	// 法線を更新（+1セル広めに）。最外周も片側差分で計算する。
	int nx0 = std::clamp(x0 - 1, 0, W - 1);
	int nx1 = std::clamp(x1 + 1, 0, W - 1);
	int nz0 = std::clamp(z0 - 1, 0, H - 1);
	int nz1 = std::clamp(z1 + 1, 0, H - 1);

	for (int z = nz0; z <= nz1; ++z)
	{
		for (int x = nx0; x <= nx1; ++x)
		{
			RecalcNormalAt(x, z, wide_, height_, vertices_);
		}
	}

	// GPU転送は行わず、dirty範囲を記録する（描画時にまとめて転送）
	MarkDirty(nz0, nz1);
#ifdef SAND_DENSE_MESH
	RefreshSurfaceRows(z0, z1);
#endif
#ifdef SAND_BENCHMARK_SUBDIVISION
	meshUpdateMs_ = std::chrono::duration<double, std::milli>(
		std::chrono::steady_clock::now() - meshStart).count();
#endif

	// 変更された範囲のDangerMap（危険度マップ）を部分更新する（地形の傾斜に基づいて危険度を再計算）
	if (terrain_ != nullptr)
	{
		int cx = (x0 + x1) / 2;
		int cz = (z0 + z1) / 2;
		int rw = (x1 - x0) / 2 + 4;
		int rh = (z1 - z0) / 2 + 4;
		int radius = std::max(rw, rh);
		terrain_->UpdateDangerMapPartial(cx, cz, radius, 0.70f);
	}
}

void SandField::RecalcNormalAt(int x, int z, int W, int H, std::vector<VERTEX_3D>& vertices)
{
	if (W <= 0 || H <= 0 || x < 0 || x >= W || z < 0 || z >= H) return;

	const int xLeft = std::max(x - 1, 0);
	const int xRight = std::min(x + 1, W - 1);
	const int zDown = std::max(z - 1, 0);
	const int zUp = std::min(z + 1, H - 1);

	const auto& vL = vertices[Idx(xLeft, z, W)];
	const auto& vR = vertices[Idx(xRight, z, W)];
	const auto& vD = vertices[Idx(x, zDown, W)];
	const auto& vU = vertices[Idx(x, zUp, W)];

	XMFLOAT3 vx{ vR.Position.x - vL.Position.x,
				 vR.Position.y - vL.Position.y,
				 vR.Position.z - vL.Position.z };

	XMFLOAT3 vz{ vD.Position.x - vU.Position.x,
				 vD.Position.y - vU.Position.y,
				 vD.Position.z - vU.Position.z };

	XMFLOAT3 n{
		vz.y * vx.z - vz.z * vx.y,
		vz.z * vx.x - vz.x * vx.z,
		vz.x * vx.y - vz.y * vx.x
	};

	float len = std::sqrt(n.x * n.x + n.y * n.y + n.z * n.z);
	if (len > 1e-6f)
	{
		n.x /= len; n.y /= len; n.z /= len;
		vertices[Idx(x, z, W)].Normal = n;
	}
	else
	{
		vertices[Idx(x, z, W)].Normal = XMFLOAT3(0.0f, 1.0f, 0.0f);
	}
}

void SandField::MarkDirty(int z0, int z1)
{
	// GPUへの部分転送を最適化するため、変更（ダーティ）があったZ座標の範囲を包含・拡張する
	dirtyZ0_ = std::min(dirtyZ0_, z0);
	dirtyZ1_ = std::max(dirtyZ1_, z1);
}

void SandField::UploadVertexRows(int z0, int z1)
{
	const int W = wide_;
	const int H = height_;
	z0 = std::clamp(z0, 0, H - 1);
	z1 = std::clamp(z1, 0, H - 1);

	auto* ctx = Renderer::GetDeviceContext();
	const UINT rowBytes = static_cast<UINT>(W) * sizeof(VERTEX_3D);

	for (int z = z0; z <= z1; ++z)
	{
		// z行目の先頭バイトオフセット（頂点配列はIdx(x,z)=z*W+x で連続）
		const UINT startByte = static_cast<UINT>(z * W) * sizeof(VERTEX_3D);

		D3D11_BOX box{};
		box.left   = startByte;
		box.right  = startByte + rowBytes;
		box.top    = 0; box.bottom = 1;
		box.front  = 0; box.back   = 1;

		// 該当行の先頭ポインタだけを渡す
		ctx->UpdateSubresource(vertexBuffer_, 0, &box, vertices_.data() + z * W, 0, 0);
	}
}

void SandField::RecalcNormalsAndUploadAll()
{
#ifdef SAND_BENCHMARK_SUBDIVISION
	const auto meshStart = std::chrono::steady_clock::now();
#endif
	int W = wide_;
	int H = height_;

	for (int z = 0; z < H; ++z)
	{
		for (int x = 0; x < W; ++x)
		{
			RecalcNormalAt(x, z, W, H, vertices_);
		}
	}

#ifdef SAND_DENSE_MESH
	RefreshSurfaceRows(0, H - 1);
#endif
#ifdef SAND_BENCHMARK_SUBDIVISION
	meshUpdateMs_ = std::chrono::duration<double, std::milli>(
		std::chrono::steady_clock::now() - meshStart).count();
#endif

	// GPUへ転送
	if (vertexBuffer_ != nullptr && Renderer::GetDeviceContext() != nullptr)
	{
		Renderer::GetDeviceContext()->UpdateSubresource(
			vertexBuffer_, 0, nullptr, vertices_.data(), 0, 0);
	}
}

std::vector<float>& SandField::GetHeightBuffer()
{
	return terrain_->GetHeightBuffer(); 
}
const std::vector<float>& SandField::GetHeightBuffer() const 
{
	return terrain_->GetHeightBuffer();
}
