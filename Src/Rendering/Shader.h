#pragma once
#include "../Core/Component.h"
#include "../main.h"
class Shader : public Component
{
private:
	ID3D11VertexShader* vertexShader_{};
	ID3D11PixelShader* pixelShader_{};
	ID3D11InputLayout* vertexLayout_{};

public:

	using Component::Component;

	void Load(const char* vertexShader, const char* pixelShader);
	bool IsReady() const { return vertexShader_ && pixelShader_ && vertexLayout_; }
	void Uninit() override;
	void Draw() override;
};

