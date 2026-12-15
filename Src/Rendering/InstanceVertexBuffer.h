#pragma once
#include "../main.h"
#include <algorithm>
#include <bit>
#include <utility>
#include <wrl/client.h>

// インスタンスのレイアウトごとに動的バッファを使い回す。
template<class Instance>
class InstanceVertexBuffer
{
public:
	bool Ensure(ID3D11Device* device, UINT count)
	{
		if (count <= capacity_) return true;
		constexpr UINT maxInstances = UINT_MAX / sizeof(Instance);
		if (count > maxInstances) return false;
		const UINT capacity = std::min(maxInstances, std::bit_ceil(std::max(count, 64u)));
		const D3D11_BUFFER_DESC desc{capacity * static_cast<UINT>(sizeof(Instance)),
			D3D11_USAGE_DYNAMIC, D3D11_BIND_VERTEX_BUFFER, D3D11_CPU_ACCESS_WRITE};
		Microsoft::WRL::ComPtr<ID3D11Buffer> next;
		if (FAILED(device->CreateBuffer(&desc, nullptr, &next))) return false;
		buffer_ = std::move(next);
		capacity_ = capacity;
		return true;
	}
	ID3D11Buffer* Get() const { return buffer_.Get(); }

private:
	Microsoft::WRL::ComPtr<ID3D11Buffer> buffer_;
	UINT capacity_ = 0;
};
