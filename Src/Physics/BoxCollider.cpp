#include "BoxCollider.h"
#include "CircleCollider.h"
#include "CylinderCollider.h"
#include "../Core/GameObject.h"
#ifdef _DEBUG
#include "../Rendering/Renderer.h"
#endif
#include <algorithm>
#include <cmath>

#ifdef _DEBUG
bool BoxCollider::s_debugDrawEnabled_ = false;
#endif

namespace
{
#ifdef _DEBUG
	// デバッグ描画用の共有リソース
	// 複数のBoxColliderインスタンスで共有するため、namespace内の変数として保持
	int s_dbgRefCount = 0;
	ID3D11Buffer* s_dbgVB = nullptr;
	ID3D11Buffer* s_dbgIB = nullptr;

	// デバッグ表示の線色（蛍光緑）
	const XMFLOAT4 kDebugLineColor = XMFLOAT4(0.223f, 1.0f, 0.078f, 1.0f);
#endif

	float ClampFloat(float v, float a, float b)
	{
		return std::max(a, std::min(v, b));
	}

	// Sphere vs AABB（3D）
	bool SphereVsAabb(const XMFLOAT3& sCenter, float radius, const XMFLOAT3& bCenter, const XMFLOAT3& bHalf)
	{
		const float minX = bCenter.x - bHalf.x;
		const float maxX = bCenter.x + bHalf.x;
		const float minY = bCenter.y - bHalf.y;
		const float maxY = bCenter.y + bHalf.y;
		const float minZ = bCenter.z - bHalf.z;
		const float maxZ = bCenter.z + bHalf.z;

		const float cx = ClampFloat(sCenter.x, minX, maxX);
		const float cy = ClampFloat(sCenter.y, minY, maxY);
		const float cz = ClampFloat(sCenter.z, minZ, maxZ);

		const float dx = sCenter.x - cx;
		const float dy = sCenter.y - cy;
		const float dz = sCenter.z - cz;
		return (dx * dx + dy * dy + dz * dz) <= (radius * radius);
	}

	// Y方向に高さを持つ円柱（XZ半径 + Y範囲） vs AABB
	bool CylinderVsAabb(const XMFLOAT3& cylBase, float radius, float height, const XMFLOAT3& bCenter, const XMFLOAT3& bHalf)
	{
		const float minX = bCenter.x - bHalf.x;
		const float maxX = bCenter.x + bHalf.x;
		const float minY = bCenter.y - bHalf.y;
		const float maxY = bCenter.y + bHalf.y;
		const float minZ = bCenter.z - bHalf.z;
		const float maxZ = bCenter.z + bHalf.z;

		const float cylMinY = cylBase.y;
		const float cylMaxY = cylBase.y + height;
		if (cylMaxY < minY || cylMinY > maxY) return false;

		const float cx = ClampFloat(cylBase.x, minX, maxX);
		const float cz = ClampFloat(cylBase.z, minZ, maxZ);
		const float dx = cylBase.x - cx;
		const float dz = cylBase.z - cz;
		return (dx * dx + dz * dz) <= (radius * radius);
	}

#ifdef _DEBUG
	// デバッグ描画用の共有リソース（頂点・インデックスバッファ）を遅延初期化で生成・確保する。
	void EnsureDebugBuffers()
	{
		if (s_dbgVB != nullptr && s_dbgIB != nullptr) return;

		// 8頂点のワイヤーフレーム箱
		VERTEX_3D vertex[8]{};
		for (int i = 0; i < 8; ++i)
		{
			vertex[i].Position = XMFLOAT3(0, 0, 0);
			vertex[i].Normal = XMFLOAT3(0, 1, 0);
			vertex[i].Diffuse = kDebugLineColor;
			vertex[i].TexCoord = XMFLOAT2(0, 0);
		}

		// 12本のライン（24インデックス）
		unsigned int index[24] =
		{
			0,1,  1,3,  3,2,  2,0,
			4,5,  5,7,  7,6,  6,4,
			0,4,  1,5,  2,6,  3,7
		};

		// VB: dynamic
		{
			D3D11_BUFFER_DESC bd{};
			bd.Usage = D3D11_USAGE_DYNAMIC;
			bd.ByteWidth = sizeof(VERTEX_3D) * 8;
			bd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
			bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;

			D3D11_SUBRESOURCE_DATA sd{};
			sd.pSysMem = vertex;
			Renderer::GetDevice()->CreateBuffer(&bd, &sd, &s_dbgVB);
		}

		// IB: default
		{
			D3D11_BUFFER_DESC bd{};
			bd.Usage = D3D11_USAGE_DEFAULT;
			bd.ByteWidth = sizeof(unsigned int) * 24;
			bd.BindFlags = D3D11_BIND_INDEX_BUFFER;
			bd.CPUAccessFlags = 0;

			D3D11_SUBRESOURCE_DATA sd{};
			sd.pSysMem = index;
			Renderer::GetDevice()->CreateBuffer(&bd, &sd, &s_dbgIB);
		}
	}

	void ReleaseDebugBuffers()
	{
		if (s_dbgIB) { s_dbgIB->Release(); s_dbgIB = nullptr; }
		if (s_dbgVB) { s_dbgVB->Release(); s_dbgVB = nullptr; }
	}
#endif
}

#ifdef _DEBUG
void BoxCollider::Init()
{
	++s_dbgRefCount;
}

void BoxCollider::Uninit()
{
	--s_dbgRefCount;
	if (s_dbgRefCount <= 0)
	{
		s_dbgRefCount = 0;
		ReleaseDebugBuffers();
	}
}
#endif

XMFLOAT3 BoxCollider::GetCenterWorld() const
{
	if (gameObject_ == nullptr)
	{
		return centerOffset_;
	}
	
	// 現在のワールド行列を取得
	XMMATRIX world = gameObject_->GetWorldMatrix();
	XMFLOAT4X4 worldF;
	XMStoreFloat4x4(&worldF, world);

	// ワールド行列の平行移動成分（_41, _42, _43）にオフセットを加える
	// ※簡略化のためオフセットに回転は適用していない（AABBの性質上）
	return XMFLOAT3(worldF._41 + centerOffset_.x, worldF._42 + centerOffset_.y, worldF._43 + centerOffset_.z);
}

#ifdef _DEBUG
void BoxCollider::Draw()
{
	if (!s_debugDrawEnabled_) return;			// 表示フラグのチェック
	if (gameObject_ == nullptr) return;			// 所有者(GameObject)のチェック

	EnsureDebugBuffers();						// 共有リソース(バッファ)を生成
	if (s_dbgVB == nullptr || s_dbgIB == nullptr) return;	// リソースの確保に成功したかチェック

	// 頂点を現在の halfSize に合わせて更新する
	D3D11_MAPPED_SUBRESOURCE msr{};
	if (FAILED(Renderer::GetDeviceContext()->Map(s_dbgVB, 0, D3D11_MAP_WRITE_DISCARD, 0, &msr)))
	{
		return;
	}

	VERTEX_3D* v = static_cast<VERTEX_3D*>(msr.pData);
	XMFLOAT3 h = halfSize_;
	// Z-fightingを避けるため、描画用頂点だけ少し外側に膨らませる
	h.x += 0.01f;
	h.y += 0.01f;
	h.z += 0.01f;

	v[0].Position = XMFLOAT3(-h.x, -h.y, -h.z);
	v[1].Position = XMFLOAT3( h.x, -h.y, -h.z);
	v[2].Position = XMFLOAT3(-h.x,  h.y, -h.z);
	v[3].Position = XMFLOAT3( h.x,  h.y, -h.z);
	v[4].Position = XMFLOAT3(-h.x, -h.y,  h.z);
	v[5].Position = XMFLOAT3( h.x, -h.y,  h.z);
	v[6].Position = XMFLOAT3(-h.x,  h.y,  h.z);
	v[7].Position = XMFLOAT3( h.x,  h.y,  h.z);

	for (int i = 0; i < 8; ++i)
	{
		v[i].Normal = XMFLOAT3(0, 1, 0);
		v[i].Diffuse = kDebugLineColor;
		v[i].TexCoord = XMFLOAT2(0, 0);
	}

	Renderer::GetDeviceContext()->Unmap(s_dbgVB, 0);

	// AABBは回転しない。位置（中心）だけをワールド行列で反映する。
	const XMFLOAT3 c = GetCenterWorld();
	Renderer::SetWorldMatrix(XMMatrixTranslation(c.x, c.y, c.z));

	// 頂点/インデックスを設定
	UINT stride = sizeof(VERTEX_3D);
	UINT offset = 0;
	Renderer::GetDeviceContext()->IASetVertexBuffers(0, 1, &s_dbgVB, &stride, &offset);
	Renderer::GetDeviceContext()->IASetIndexBuffer(s_dbgIB, DXGI_FORMAT_R32_UINT, 0);
	Renderer::GetDeviceContext()->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_LINELIST);

	// デバッグ描画は他の描画状態に影響を出しやすいので、最低限の状態だけ触る。
	MATERIAL material{};
	ZeroMemory(&material, sizeof(material));
	// ライト計算に依存せず、常に線色が出るようにEmissionで色を出す
	material.Diffuse = XMFLOAT4(0, 0, 0, 1);
	material.Ambient = XMFLOAT4(0, 0, 0, 1);
	material.Emission = kDebugLineColor;
	material.TextureEnable = false;
	Renderer::SetMaterial(material);

	Renderer::GetDeviceContext()->DrawIndexed(24, 0, 0);

	// 他の描画に影響を出しにくいように、マテリアルはデフォルトへ戻す
	{
		MATERIAL restore{};
		ZeroMemory(&restore, sizeof(restore));
		restore.Diffuse = XMFLOAT4(1, 1, 1, 1);
		restore.Ambient = XMFLOAT4(1, 1, 1, 1);
		restore.TextureEnable = false;
		Renderer::SetMaterial(restore);
	}

	// 他の描画への影響を減らす（後続がTriangleList前提）
	Renderer::GetDeviceContext()->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
}
#endif

bool BoxCollider::CheckHit(ColliderBase* other)
{
	if (other == nullptr) return false;
	if (gameObject_ == nullptr) return false;
	if (other->GetGameObject() == nullptr) return false;

	BoxCollider* b2 = dynamic_cast<BoxCollider*>(other);
	if (b2 != nullptr)
	{
		const XMFLOAT3 c1 = GetCenterWorld();
		const XMFLOAT3 c2 = b2->GetCenterWorld();
		const XMFLOAT3 h1 = halfSize_;
		const XMFLOAT3 h2 = b2->halfSize_;

		// AABB同士の判定
		if (std::fabs(c1.x - c2.x) > (h1.x + h2.x)) return false;
		if (std::fabs(c1.y - c2.y) > (h1.y + h2.y)) return false;
		if (std::fabs(c1.z - c2.z) > (h1.z + h2.z)) return false;
		return true;
	}

	// Circle / Cylinder
	if (CircleCollider* c2 = dynamic_cast<CircleCollider*>(other))
	{
		XMMATRIX cWorld = other->GetGameObject()->GetWorldMatrix();
		XMFLOAT4X4 cWorldF;
		XMStoreFloat4x4(&cWorldF, cWorld);
		const XMFLOAT3 cPos = XMFLOAT3(cWorldF._41, cWorldF._42, cWorldF._43);

		const float r = c2->GetLength();
		const XMFLOAT3 bCenter = GetCenterWorld();
		return SphereVsAabb(cPos, r, bCenter, halfSize_);
	}

	if (CylinderCollider* y2 = dynamic_cast<CylinderCollider*>(other))
	{
		XMMATRIX yWorld = other->GetGameObject()->GetWorldMatrix();
		XMFLOAT4X4 yWorldF;
		XMStoreFloat4x4(&yWorldF, yWorld);
		const XMFLOAT3 yPos = XMFLOAT3(yWorldF._41, yWorldF._42, yWorldF._43);

		const float r = y2->GetRadius();
		const float h = std::max(0.0f, y2->GetHeight() - yPos.y);
		const XMFLOAT3 bCenter = GetCenterWorld();
		return CylinderVsAabb(yPos, r, h, bCenter, halfSize_);
	}

	return false;
}

bool BoxCollider::Raycast(const Ray& ray, float maxDist, RaycastHit& outHit)
{
	if (gameObject_ == nullptr) return false;

	// レイとAABBの交差判定。スラブ法で t の範囲を絞り込む。
	const XMFLOAT3 c = GetCenterWorld();
	const XMFLOAT3 h = halfSize_;

	const float minX = c.x - h.x;
	const float maxX = c.x + h.x;
	const float minY = c.y - h.y;
	const float maxY = c.y + h.y;
	const float minZ = c.z - h.z;
	const float maxZ = c.z + h.z;

	float tmin = 0.0f;
	float tmax = maxDist;

	auto slab = [&](float o, float d, float mn, float mx, float& ioMin, float& ioMax) -> bool
	{
		if (std::fabs(d) < 1e-6f)
		{
			// レイが軸に平行なら、軸方向が範囲外の場合は当たらない
			return (o >= mn && o <= mx);
		}
		float inv = 1.0f / d;
		float t1 = (mn - o) * inv;
		float t2 = (mx - o) * inv;
		if (t1 > t2) std::swap(t1, t2);
		ioMin = std::max(ioMin, t1);
		ioMax = std::min(ioMax, t2);
		return (ioMin <= ioMax);
	};

	XMFLOAT3 o = ray.origin;
	XMFLOAT3 d = ray.dir;
	if (!slab(o.x, d.x, minX, maxX, tmin, tmax)) return false;
	if (!slab(o.y, d.y, minY, maxY, tmin, tmax)) return false;
	if (!slab(o.z, d.z, minZ, maxZ, tmin, tmax)) return false;

	const float tHit = tmin;
	if (tHit < 0.0f || tHit > maxDist) return false;

	outHit.distance = tHit;
	outHit.point = XMFLOAT3(o.x + d.x * tHit, o.y + d.y * tHit, o.z + d.z * tHit);
	outHit.object = gameObject_;
	outHit.collider = this;

	// 法線は「どの面に当たったか」を近さで判定する
	const float eps = 1e-3f;
	XMFLOAT3 n{ 0,0,0 };
	if (std::fabs(outHit.point.x - minX) < eps) n = XMFLOAT3(-1, 0, 0);
	else if (std::fabs(outHit.point.x - maxX) < eps) n = XMFLOAT3(1, 0, 0);
	else if (std::fabs(outHit.point.y - minY) < eps) n = XMFLOAT3(0, -1, 0);
	else if (std::fabs(outHit.point.y - maxY) < eps) n = XMFLOAT3(0, 1, 0);
	else if (std::fabs(outHit.point.z - minZ) < eps) n = XMFLOAT3(0, 0, -1);
	else if (std::fabs(outHit.point.z - maxZ) < eps) n = XMFLOAT3(0, 0, 1);
	outHit.normal = n;

	return true;
}


