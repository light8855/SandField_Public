#include "../main.h"
#include "GhostModelRender.h"
#include "ModelResourceManager.h"

void GhostModelRender::Load(const char* fileName)
{
	model_ = ModelResourceManager::LoadModel(fileName);
}

void GhostModelRender::Draw()
{
	if (model_ == nullptr) return;
	if (model_->VertexBuffer == nullptr) return;
	if (model_->IndexBuffer == nullptr) return;
	if (model_->SubsetArray == nullptr) return;

	UINT stride = sizeof(VERTEX_3D);
	UINT offset = 0;
	Renderer::GetDeviceContext()->IASetVertexBuffers(0, 1, &model_->VertexBuffer, &stride, &offset);
	Renderer::GetDeviceContext()->IASetIndexBuffer(model_->IndexBuffer, DXGI_FORMAT_R32_UINT, 0);
	Renderer::GetDeviceContext()->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

	for (unsigned int i = 0; i < model_->SubsetNum; i++)
	{
		// マテリアルを複製してαだけ上書き
		MATERIAL mat = model_->SubsetArray[i].Material.Material;
		mat.Diffuse.w *= alpha_;
		mat.Ambient.w *= alpha_;
		mat.Specular.w *= alpha_;
		mat.Emission.w *= alpha_;
		Renderer::SetMaterial(mat);

		if (model_->SubsetArray[i].Material.Texture)
		{
			Renderer::GetDeviceContext()->PSSetShaderResources(0, 1, &model_->SubsetArray[i].Material.Texture);
		}

		Renderer::GetDeviceContext()->DrawIndexed(model_->SubsetArray[i].IndexNum, model_->SubsetArray[i].StartIndex, 0);
	}
}





