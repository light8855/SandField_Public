#include "Scene.h"
#include "../Physics/RigidBody.h"
#include "../Physics/Physics.h"
#include "../Physics/BoxCollider.h"
#include "../Physics/CircleCollider.h"
#include "../Rendering/SandField.h"
#include "../Rendering/Renderer.h"
#include "../Rendering/SkyBox.h"
#ifdef SAND_FORMAL_RENDERING
#include "../GameObjects/OrbitCamera.h"
#ifdef _DEBUG
#include "../GameObjects/EditorCamera.h"
#endif
#endif
#include "../Core/Manager.h"
#include "../Audio/SoundManager.h"
#include <algorithm>
#ifdef _DEBUG
#include <chrono>
#include "../Utils/FootprintRecording.h"
#endif
#include <cmath>
#include <cfloat>

namespace
{
	CollisionResponse GetPairCollisionResponse(const ColliderBase* a, const ColliderBase* b)
	{
		const CollisionResponse responseA = a->GetResponseTo(b->GetCollisionType());
		const CollisionResponse responseB = b->GetResponseTo(a->GetCollisionType());

		if (responseA == CollisionResponse::Ignore || responseB == CollisionResponse::Ignore)
		{
			return CollisionResponse::Ignore;
		}

		if (a->IsTrigger() || b->IsTrigger() ||
			responseA == CollisionResponse::Overlap || responseB == CollisionResponse::Overlap)
		{
			return CollisionResponse::Overlap;
		}

		return CollisionResponse::Block;
	}
}

void Scene::Init()
{
}

void Scene::OnEscapePressed()
{
	Manager::RequestExit();
}

void Scene::Uninit()
{
	// シーン終了時に鳴っている音をすべて止める
	SoundManager::Instance().StopAll();

	for (auto& list : gameObjectList_)
	{
		for (auto& obj : list)
		{
			obj->Uninit();
			delete obj;
		}
		list.clear();
	}

	// お片付け
	colliderList_.clear();
}

void Scene::Update()
{
#ifdef _DEBUG
	// このフレームの計測値をリセットする。RaycastはGameObject更新中にも呼ばれるため、
	// UpdateCollisionではなくフレームの先頭でリセットする。
	collisionDebugStats_ = {};
	collisionDebugStats_.colliderCount = static_cast<int>(colliderList_.size());
#endif

	// 一時的な危険度（プレイヤー周囲など）を毎フレームクリア
	if (SandField* sandField = GetGameObject<SandField>())
	{
		if (TerrainData* terrain = sandField->GetTerrain())
		{
			terrain->ClearDynamicDanger();
		}
	}

	UpdatePhysics();
	UpdateGameObjects();
	UpdateCollision();
#ifdef _DEBUG
	if (auto& recorder = FootprintRecording::Get(); recorder.HasFrame()) recorder.AfterCollision();
#endif
	CleanupDestroyedObjects();
}

void Scene::UpdatePhysics()
{
	// 各GameObjectの物理挙動と地面（砂地形・箱上面）との接地面判定を更新する
	const float deltaTime = Manager::GetDeltaTime();
	const XMFLOAT3 gravity = Physics::Instance().GetGravity();
	SandField* sandField = GetGameObject<SandField>();

	for (auto& list : gameObjectList_)
	{
		for (auto& obj : list)
		{
			if (!obj->GetActive() || obj->IsDestroy()) { continue; }
			
			RigidBody* rb = obj->GetComponent<RigidBody>();
			if (rb == nullptr || !rb->IsEnabled()) { continue; }

			rb->PhysicsUpdate(deltaTime, gravity);
			UpdateGroundCollision(obj, rb, deltaTime, sandField);
		}
	}
}

void Scene::UpdateGroundCollision(GameObject* obj, RigidBody* rb, float deltaTime, SandField* sandField)
{
	// 砂地形と箱の上面のうち高い方を地面として判定する
	if (sandField == nullptr) { return; }

	XMFLOAT3 position = obj->GetPosition();
	float groundHeight = sandField->GetHeight(position);

	float boxTopHeight = GetBoxTopHeight(obj, rb, deltaTime);
	if (boxTopHeight > groundHeight)
	{
		groundHeight = boxTopHeight;
	}

	rb->CheckGroundCollision(groundHeight);
}

float Scene::GetBoxTopHeight(GameObject* obj, RigidBody* rb, float deltaTime)
{
	// 箱の上面を地面として扱う。箱の上に乗れるようにする
	// 落下中のみ判定し、壁で吸い上がらないようにする
	const XMFLOAT3 position = obj->GetPosition();
	const float bottomY = position.y + rb->GetGroundOffset();
	const float vy = rb->GetVelocity().y;
	if (vy > 0.0f) { return -FLT_MAX; }

	const float snapEps = 0.10f;
	const float prevBottomY = (position.y - vy * deltaTime) + rb->GetGroundOffset();

	float radius = 0.0f;
	if (auto* c = obj->GetComponent<CircleCollider>())
	{
		radius = std::max(0.0f, c->GetLength());
	}
	else if (auto* b = obj->GetComponent<BoxCollider>())
	{
		const XMFLOAT3 hs = b->GetHalfSize();
		radius = std::max(std::fabs(hs.x), std::fabs(hs.z));
	}

	float maxTopY = -FLT_MAX;
	for (ColliderBase* col : colliderList_)
	{
		if (col == nullptr || !col->IsEnabled()) { continue; }
		GameObject* otherObj = col->GetGameObject();
		if (otherObj == nullptr || !otherObj->GetActive() || otherObj->IsDestroy() || otherObj == obj) { continue; }

		BoxCollider* box = dynamic_cast<BoxCollider*>(col);
		if (box == nullptr || box->IsTrigger()) { continue; }

		const XMFLOAT3 bc = box->GetCenterWorld();
		const XMFLOAT3 hs = box->GetHalfSize();
		const float topY = bc.y + hs.y;

		const bool crossedTop = (prevBottomY >= topY - snapEps) && (bottomY <= topY + snapEps);
		const bool nearTop = (bottomY >= topY - snapEps) && (bottomY <= topY + snapEps);
		if (!crossedTop && !nearTop) { continue; }

		if (position.x >= (bc.x - hs.x - radius) && position.x <= (bc.x + hs.x + radius) &&
			position.z >= (bc.z - hs.z - radius) && position.z <= (bc.z + hs.z + radius))
		{
			maxTopY = std::max(maxTopY, topY);
		}
	}

	return maxTopY;
}

void Scene::UpdateGameObjects()
{
	// 全GameObjectのUpdateを呼び出す
	for (auto& list : gameObjectList_)
	{
		for (auto& obj : list)
		{
			if (!obj->GetActive() || obj->IsDestroy()) { continue; }
			obj->Update();
		}
	}
}

void Scene::UpdateCollision()
{
#ifdef _DEBUG
	const auto collisionStart = std::chrono::high_resolution_clock::now();
#endif

	// すべての有効なコライダ同士の交差判定を行う
	// 高速移動時のすり抜けを防ぐため、スイープAABB判定（CCD）による補完も実施する
	// 衝突した場合は押し出し処理を実行し、OnColliderHitコールバックを呼び出す
	for (int i = 0; i < colliderList_.size(); i++)
	{
		for (int j = i + 1; j < colliderList_.size(); j++)
		{
#ifdef _DEBUG
			++collisionDebugStats_.candidatePairCount;
#endif

			if (!colliderList_[i]->IsEnabled() || !colliderList_[j]->IsEnabled()) { continue; }
			if (!colliderList_[i]->GetGameObject()->GetActive() || !colliderList_[j]->GetGameObject()->GetActive()) { continue; }

			GameObject* objI = colliderList_[i]->GetGameObject();
			GameObject* objJ = colliderList_[j]->GetGameObject();
			if (objI->IsDestroy() || objJ->IsDestroy()) continue;
			if (objI->GetParent() == objJ || objJ->GetParent() == objI) { continue; }
#ifdef _DEBUG
			++collisionDebugStats_.activePairCount;
#endif

			const CollisionResponse response = GetPairCollisionResponse(colliderList_[i], colliderList_[j]);
			if (response == CollisionResponse::Ignore)
			{
#ifdef _DEBUG
				++collisionDebugStats_.filteredPairCount;
#endif
				continue;
			}
#ifdef _DEBUG
			if (response == CollisionResponse::Overlap)
			{
				++collisionDebugStats_.overlapPairCount;
			}

			++collisionDebugStats_.checkHitCount;
#endif
			bool hit = colliderList_[i]->CheckHit(colliderList_[j]);
			if (!hit && response == CollisionResponse::Block)
			{
				// Blockする組み合わせだけ、すり抜け対策のスイープAABB判定を行う
#ifdef _DEBUG
				++collisionDebugStats_.ccdTestCount;
#endif
				hit = TrySweepBox(colliderList_[i], colliderList_[j]);
				if (!hit)
				{
#ifdef _DEBUG
					++collisionDebugStats_.ccdTestCount;
#endif
					hit = TrySweepBox(colliderList_[j], colliderList_[i]);
				}
			}

			if (hit)
			{
#ifdef _DEBUG
				++collisionDebugStats_.hitCount;
#endif
				if (response == CollisionResponse::Block)
				{
					ResolveCollision(colliderList_[i], colliderList_[j]);
				}
				
				colliderList_[i]->GetGameObject()->OnColliderHit();
				colliderList_[j]->GetGameObject()->OnColliderHit();
				colliderList_[i]->GetGameObject()->OnColliderHit(colliderList_[j]->GetGameObject());
				colliderList_[j]->GetGameObject()->OnColliderHit(colliderList_[i]->GetGameObject());
			}
		}
	}

#ifdef _DEBUG
	const auto collisionEnd = std::chrono::high_resolution_clock::now();
	collisionDebugStats_.collisionTimeMs =
		std::chrono::duration<double, std::milli>(collisionEnd - collisionStart).count();
#endif
}

bool Scene::TrySweepBox(ColliderBase* moverCol, ColliderBase* otherCol)
{
	// 前フレームから現在への移動軌跡と障害物とのスイープAABB（CCD）判定を行い、すり抜けを防ぐ
	// 衝突した場合はめり込む直前の位置に戻し、速度を障害物に沿わせるように修正する
	BoxCollider* moverBox = dynamic_cast<BoxCollider*>(moverCol);
	BoxCollider* otherBox = dynamic_cast<BoxCollider*>(otherCol);
	if (moverBox == nullptr || otherBox == nullptr) { return false; }

	GameObject* moverObj = moverCol->GetGameObject();
	GameObject* otherObj = otherCol->GetGameObject();
	if (moverObj == nullptr || otherObj == nullptr) { return false; }

	RigidBody* rb = moverObj->GetComponent<RigidBody>();
	if (rb == nullptr || rb->GetIsKinematic()) { return false; }

	const XMFLOAT3 off = moverBox->GetCenterOffset();
	const XMFLOAT3 prevPos = rb->GetPrevPosition();
	const XMFLOAT3 currPos = moverObj->GetPosition();

	XMFLOAT3 prevC(prevPos.x + off.x, prevPos.y + off.y, prevPos.z + off.z);
	XMFLOAT3 currC(currPos.x + off.x, currPos.y + off.y, currPos.z + off.z);

	// 移動ベクトルを計算
	float mvx = currC.x - prevC.x;
	float mvy = currC.y - prevC.y;
	float mvz = currC.z - prevC.z;
	float lenSq = mvx * mvx + mvy * mvy + mvz * mvz;
	if (lenSq < 1e-8f) { return false; }

	float len = std::sqrt(lenSq);
	float invLen = 1.0f / len;
	float dx = mvx * invLen;
	float dy = mvy * invLen;
	float dz = mvz * invLen;

	// Minkowski和で拡張AABBを作成
	const XMFLOAT3 oc = otherBox->GetCenterWorld();
	const XMFLOAT3 oh = otherBox->GetHalfSize();
	const XMFLOAT3 mh = moverBox->GetHalfSize();
	
	float ex = oh.x + mh.x;
	float ey = oh.y + mh.y;
	float ez = oh.z + mh.z;

	float minX = oc.x - ex;
	float maxX = oc.x + ex;
	float minY = oc.y - ey;
	float maxY = oc.y + ey;
	float minZ = oc.z - ez;
	float maxZ = oc.z + ez;

	// 既に内側にいる場合は通常の衝突判定に任せる
	const float epsInside = 1e-4f;
	bool inside =
		(prevC.x > minX + epsInside && prevC.x < maxX - epsInside) &&
		(prevC.y > minY + epsInside && prevC.y < maxY - epsInside) &&
		(prevC.z > minZ + epsInside && prevC.z < maxZ - epsInside);
	if (inside) { return false; }

	// スラブ法でレイと拡張AABBの交差を判定
	float tmin = 0.0f;
	float tmax = len;

	auto slab = [&](float o, float d, float mn, float mx) -> bool
	{
		if (std::fabs(d) < 1e-6f) { return (o >= mn && o <= mx); }
		float inv = 1.0f / d;
		float t1 = (mn - o) * inv;
		float t2 = (mx - o) * inv;
		if (t1 > t2) std::swap(t1, t2);
		tmin = std::max(tmin, t1);
		tmax = std::min(tmax, t2);
		return (tmin <= tmax);
	};

	if (!slab(prevC.x, dx, minX, maxX)) { return false; }
	if (!slab(prevC.y, dy, minY, maxY)) { return false; }
	if (!slab(prevC.z, dz, minZ, maxZ)) { return false; }

	float tHit = tmin;
	if (tHit <= 1e-5f || tHit > len) { return false; }

	// 衝突面の法線を計算
	float hx = prevC.x + dx * tHit;
	float hy = prevC.y + dy * tHit;
	float hz = prevC.z + dz * tHit;

	XMFLOAT3 n(0, 0, 0);
	const float eps = 1e-3f;
	if (std::fabs(hx - minX) < eps) n = XMFLOAT3(-1, 0, 0);
	else if (std::fabs(hx - maxX) < eps) n = XMFLOAT3(1, 0, 0);
	else if (std::fabs(hy - minY) < eps) n = XMFLOAT3(0, -1, 0);
	else if (std::fabs(hy - maxY) < eps) n = XMFLOAT3(0, 1, 0);
	else if (std::fabs(hz - minZ) < eps) n = XMFLOAT3(0, 0, -1);
	else if (std::fabs(hz - maxZ) < eps) n = XMFLOAT3(0, 0, 1);

	// 位置を衝突位置の少し手前に戻す
	const float skin = 0.01f;
	XMFLOAT3 newCenter(
		prevC.x + dx * std::max(0.0f, tHit - skin),
		prevC.y + dy * std::max(0.0f, tHit - skin),
		prevC.z + dz * std::max(0.0f, tHit - skin)
	);

	XMFLOAT3 newPos(newCenter.x - off.x, newCenter.y - off.y, newCenter.z - off.z);
	moverObj->SetPosition(newPos);

	// 速度の法線方向成分を除去して壁に沿って滑らせる
	if (n.x != 0.0f || n.y != 0.0f || n.z != 0.0f)
	{
		XMFLOAT3 v = rb->GetVelocity();
		float vn = v.x * n.x + v.y * n.y + v.z * n.z;
		if (vn < 0.0f)
		{
			v.x -= n.x * vn;
			v.y -= n.y * vn;
			v.z -= n.z * vn;
			rb->SetVelocity(v);
		}
	}

	return true;
}

void Scene::ResolveCollision(ColliderBase* col1, ColliderBase* col2)
{
	// トリガーでない場合のみ物理的な押し出しを行う
	bool iTrigger = col1->IsTrigger();
	bool jTrigger = col2->IsTrigger();
	if (iTrigger || jTrigger) { return; }

	BoxCollider* box1 = dynamic_cast<BoxCollider*>(col1);
	BoxCollider* box2 = dynamic_cast<BoxCollider*>(col2);
	if (box1 == nullptr || box2 == nullptr) { return; }

	ResolveBoxCollision(box1, box2);
}

void Scene::ResolveBoxCollision(BoxCollider* box1, BoxCollider* box2)
{
	// 最小侵入軸で押し出し。SATの簡易版
	// 各軸の重なり量を計算し、最小の軸方向に押し出す
	// RigidBodyを持つ方だけを移動させる
	XMFLOAT3 c1 = box1->GetCenterWorld();
	XMFLOAT3 c2 = box2->GetCenterWorld();
	XMFLOAT3 h1 = box1->GetHalfSize();
	XMFLOAT3 h2 = box2->GetHalfSize();

	float overlapX = (h1.x + h2.x) - std::fabs(c1.x - c2.x);
	float overlapY = (h1.y + h2.y) - std::fabs(c1.y - c2.y);
	float overlapZ = (h1.z + h2.z) - std::fabs(c1.z - c2.z);

	if (overlapX <= 0 || overlapY <= 0 || overlapZ <= 0) { return; }

	// 最小侵入軸を見つける
	XMFLOAT3 pushDir(0, 0, 0);
	float minOverlap = overlapX;
	pushDir.x = (c1.x > c2.x) ? 1.0f : -1.0f;

	if (overlapY < minOverlap)
	{
		minOverlap = overlapY;
		pushDir = XMFLOAT3(0, (c1.y > c2.y) ? 1.0f : -1.0f, 0);
	}
	if (overlapZ < minOverlap)
	{
		minOverlap = overlapZ;
		pushDir = XMFLOAT3(0, 0, (c1.z > c2.z) ? 1.0f : -1.0f);
	}

	// RigidBodyを持つ方だけを押し出し、速度も修正する
	GameObject* obj1 = box1->GetGameObject();
	GameObject* obj2 = box2->GetGameObject();
	RigidBody* rb1 = obj1->GetComponent<RigidBody>();
	RigidBody* rb2 = obj2->GetComponent<RigidBody>();

	if (rb1 != nullptr && rb2 == nullptr)
	{
		XMFLOAT3 pos = obj1->GetPosition();
		pos.x += pushDir.x * minOverlap;
		pos.y += pushDir.y * minOverlap;
		pos.z += pushDir.z * minOverlap;
		obj1->SetPosition(pos);

		// 押し出し方向の速度成分を除去
		XMFLOAT3 v = rb1->GetVelocity();
		float vn = v.x * pushDir.x + v.y * pushDir.y + v.z * pushDir.z;
		if (vn < 0.0f)
		{
			v.x -= pushDir.x * vn;
			v.y -= pushDir.y * vn;
			v.z -= pushDir.z * vn;
			rb1->SetVelocity(v);
		}
	}
	else if (rb2 != nullptr && rb1 == nullptr)
	{
		XMFLOAT3 pos = obj2->GetPosition();
		pos.x -= pushDir.x * minOverlap;
		pos.y -= pushDir.y * minOverlap;
		pos.z -= pushDir.z * minOverlap;
		obj2->SetPosition(pos);

		// 押し出し方向の速度成分を除去
		XMFLOAT3 v = rb2->GetVelocity();
		float vn = -(v.x * pushDir.x + v.y * pushDir.y + v.z * pushDir.z);
		if (vn < 0.0f)
		{
			v.x += pushDir.x * vn;
			v.y += pushDir.y * vn;
			v.z += pushDir.z * vn;
			rb2->SetVelocity(v);
		}
	}
}

void Scene::CleanupDestroyedObjects()
{
	// 破棄されたオブジェクトをリストから削除する
	for (int i = 0; i < colliderList_.size(); i++)
	{
		if (colliderList_[i]->GetGameObject()->IsDestroy())
		{
			colliderList_.erase(colliderList_.begin() + i);
			i--;
		}
	}

	for (auto& list : gameObjectList_)
	{
		list.remove_if([](GameObject* obj)
		{
			if (!obj->FinalizeDestroy()) { return false; }
			// FinalizeDestroyは終了処理のみ。所有者であるSceneがメモリを解放する。
			delete obj;
			return true;
		});
	}
}

void Scene::ApplyStageLight()
{
	// 砂の起伏が見える斜めの平行光。SetLightが陰影とシャドウカメラに同じ方向を渡す。
	LIGHT light{};
	light.Enable = true;
	light.Direction = XMFLOAT4(0.45f, -1.0f, 0.35f, 0.0f);
	light.Ambient = XMFLOAT4(0.1f, 0.1f, 0.1f, 1.0f);
	light.Diffuse = XMFLOAT4(1.5f, 1.5f, 1.5f, 1.0f);
	Renderer::SetLight(light);
}

void Scene::DrawShadowPass(FXMMATRIX view, CXMMATRIX projection)
{
	if (!Renderer::BeginShadowPass({0.0f, 7.5f, 0.0f}, view, projection)) return;

	for (const auto cascade : { ShadowCascade::NEAR_RANGE, ShadowCascade::FAR_RANGE })
	{
		Renderer::SetShadowCascade(cascade);
		// 画面外の物体も影を落とす。空とUIを除き、両方のカスケードで同じ候補を使う。
		for (int layer = static_cast<int>(eLayer::DEFAULT); layer <= static_cast<int>(eLayer::ENEMY); ++layer)
		{
			for (auto* object : gameObjectList_[layer])
			{
				if (object == nullptr || !object->GetActive() || dynamic_cast<SkyBox*>(object) != nullptr) continue;
				object->DrawShadow();
			}
		}
	}
	Renderer::EndShadowPass();
}

void Scene::Draw()
{
#ifdef SAND_FORMAL_RENDERING
	// 本編は専用の描画順で先にシャドウを生成する。ここでは背景と編集用のカメラを使う。
	if (auto* camera = GetGameObject<OrbitCamera>(); camera && camera->GetActive() && !camera->IsDestroy())
		DrawShadowPass(camera->GetViewMatrix(), camera->GetProjMatrix());
#ifdef _DEBUG
	else if (auto* editor = GetGameObject<EditorCamera>(); editor && editor->GetActive() && !editor->IsDestroy())
		DrawShadowPass(editor->GetViewMatrix(), editor->GetProjMatrix());
#endif
#endif
	for (auto& list : gameObjectList_)
	{
		for (auto& obj : list)
		{
			if (!obj->GetActive() || obj->IsDestroy()) { continue; }
			obj->Draw();
		}
	}
}

bool Scene::Raycast(const Ray& ray, float maxDist, RaycastHit& outHit, const GameObject* ignore,
	std::optional<CollisionType> excludedType)
{
#ifdef _DEBUG
	++collisionDebugStats_.raycastCount;
#endif

	// レイと全コライダの交差を判定し、最も近いヒットを返す
	bool  hitAny = false;
	float closest = maxDist;

	for (ColliderBase* col : colliderList_)
	{
		if (!col->IsEnabled() || !col->GetGameObject()->GetActive() || col->GetGameObject()->IsDestroy()) continue;
		if (ignore != nullptr && col->GetGameObject() == ignore) continue;
		if (excludedType && col->GetCollisionType() == *excludedType) continue;
#ifdef _DEBUG
		++collisionDebugStats_.raycastColliderTestCount;
#endif

		RaycastHit temp{};
		if (col->Raycast(ray, maxDist, temp))
		{
			if (temp.distance < closest)
			{
				closest = temp.distance;
				outHit = temp;
				hitAny = true;
			}
		}
	}

	return hitAny;
}
