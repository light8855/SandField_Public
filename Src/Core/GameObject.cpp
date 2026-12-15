#include "GameObject.h"
#include "../Rendering/Renderer.h"

void GameObject::Init()
{
}

void GameObject::Uninit()
{
	for (Component* comp : components_)
	{
		comp->Uninit();
		delete comp;
	}
	components_.clear();
}

void GameObject::Update()
{
	for (Component* comp : components_)
	{
		if (comp->IsEnabled())
		{
			comp->Update();
		}
	}
}

void GameObject::Draw()
{
	if (isDestroy_) { return; }
	
	// 親子関係を考慮したワールド行列を取得して設定
	XMMATRIX world = GetWorldMatrix();
	Renderer::SetWorldMatrix(world);

	for (Component* comp : components_)
	{
		if (comp->IsEnabled())
		{
			comp->Draw();
		}
	}
}

void GameObject::DrawShadow()
{
	if (isDestroy_) { return; }

	Renderer::SetWorldMatrix(GetWorldMatrix());
	for (Component* comp : components_)
	{
		if (comp->IsEnabled())
		{
			comp->DrawShadow();
		}
	}
}

void GameObject::OnColliderHit()
{
}

void GameObject::OnDestroy()
{
}

void GameObject::Destroy()
{
	isDestroy_ = true;
}

bool GameObject::FinalizeDestroy()
{
	if (isDestroy_)
	{
		OnDestroy();
		Uninit();
		return true;
	}
	return false;
}

XMFLOAT3 GameObject::GetForward()
{
	XMMATRIX rotationMatrix;
	rotationMatrix = XMMatrixRotationRollPitchYaw(rotation_.x, rotation_.y, rotation_.z);

	XMFLOAT3 forward;
	XMStoreFloat3(&forward, rotationMatrix.r[2]);

	return forward;
}

bool GameObject::GetActive()
{
	return isActive_;
}

void GameObject::SetActive(bool active)
{
	isActive_ = active;
}

XMMATRIX GameObject::GetLocalMatrix() const
{
	XMMATRIX s = XMMatrixScaling(scale_.x, scale_.y, scale_.z);
	XMMATRIX r = XMMatrixRotationRollPitchYaw(rotation_.x, rotation_.y, rotation_.z);
	XMMATRIX t = XMMatrixTranslation(position_.x, position_.y, position_.z);
	return s * r * t;
}

XMMATRIX GameObject::GetWorldMatrix() const
{
	XMMATRIX local = GetLocalMatrix();
	if (parent_)
	{
		return local * parent_->GetWorldMatrix();
	}
	return local;
}
