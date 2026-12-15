#include "../main.h"
#include "../Core/Manager.h"
#include "Renderer.h"
#include "Shader.h"

// シェーダファイルのロード
// vertexShader : 頂点シェーダのファイルパス
// pixelShader  : 使用するピクセルシェーダのファイルパス
void Shader::Load(const char* vertexShader, const char* pixelShader)
{
	Renderer::CreateVertexShader(&vertexShader_, &vertexLayout_, vertexShader);

	Renderer::CreatePixelShader(&pixelShader_, pixelShader);
}

void Shader::Uninit()
{
	if (vertexLayout_ != nullptr)
	{
		vertexLayout_->Release();
		vertexLayout_ = nullptr;
	}
	if (vertexShader_ != nullptr)
	{
		vertexShader_->Release();
		vertexShader_ = nullptr;
	}
	if (pixelShader_ != nullptr)
	{
		pixelShader_->Release();
		pixelShader_ = nullptr;
	}
}

void Shader::Draw()
{
	// 入力レイアウト設定
	Renderer::GetDeviceContext()->IASetInputLayout(vertexLayout_);

	// シェーダ設定
	Renderer::GetDeviceContext()->VSSetShader(vertexShader_, nullptr, 0);
	Renderer::GetDeviceContext()->PSSetShader(pixelShader_, nullptr, 0);
}
