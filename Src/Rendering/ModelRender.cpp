#include "../main.h"
#include "ModelRender.h"
#include "ModelResourceManager.h"

void ModelRender::Load(const char* fileName)
{
	model_ = ModelResourceManager::LoadModel(fileName);
}

void ModelRender::Draw()
{
	if (model_ == nullptr) return;
	if (model_->VertexBuffer == nullptr) return;
	if (model_->IndexBuffer == nullptr) return;
	if (model_->SubsetArray == nullptr) return;

	// 頂点バッファ設定
	UINT stride = sizeof(VERTEX_3D);
	UINT offset = 0;
	Renderer::GetDeviceContext()->IASetVertexBuffers(0, 1, &model_->VertexBuffer, &stride, &offset);

	// インデックスバッファ設定
	Renderer::GetDeviceContext()->IASetIndexBuffer(model_->IndexBuffer, DXGI_FORMAT_R32_UINT, 0);
	
	// プリミティブトポロジ設定
	Renderer::GetDeviceContext()->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

	for (unsigned int i = 0; i < model_->SubsetNum; i++)
	{
		// マテリアル設定
		Renderer::SetMaterial(model_->SubsetArray[i].Material.Material);

		// テクスチャ設定
		if (model_->SubsetArray[i].Material.Texture)
		{
			Renderer::GetDeviceContext()->PSSetShaderResources(0, 1, &model_->SubsetArray[i].Material.Texture);
		}

		Renderer::GetDeviceContext()->DrawIndexed(model_->SubsetArray[i].IndexNum, model_->SubsetArray[i].StartIndex, 0);
	}
}

void ModelRender::DrawShadow()
{
	if (model_ == nullptr || model_->VertexBuffer == nullptr || model_->IndexBuffer == nullptr ||
		model_->SubsetArray == nullptr)
	{
		return;
	}

	UINT stride = sizeof(VERTEX_3D);
	UINT offset = 0;
	auto* context = Renderer::GetDeviceContext();
	context->IASetVertexBuffers(0, 1, &model_->VertexBuffer, &stride, &offset);
	context->IASetIndexBuffer(model_->IndexBuffer, DXGI_FORMAT_R32_UINT, 0);
	context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

	// Depth-only pass ではマテリアルやテクスチャを設定しない。
	for (unsigned int i = 0; i < model_->SubsetNum; ++i)
	{
		context->DrawIndexed(model_->SubsetArray[i].IndexNum, model_->SubsetArray[i].StartIndex, 0);
	}
}
