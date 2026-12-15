#pragma once
#include "../Core/GameObject.h"
#include "SandField.h"

class SandEffect : public GameObject
{
private:
	ID3D11Buffer* vertexBuffer_{};
	ID3D11ShaderResourceView* texture_{};

	int count_ = 0;

	SandField* sandField_ = nullptr;

public:
	void Load();
	void Unload();

	void Init() override;
	void Uninit() override;
	void Update() override;
	void Draw() override;

	void SetSandField(SandField* inSand) { sandField_ = inSand; }
};

