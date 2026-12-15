#pragma once

#include "SandBuild.h"

#ifdef SAND_FOOTPRINTS
#include "Renderer.h"
#include <cstdint>
#include <vector>
#include <wrl/client.h>

class SandField;

class SandDeformationMap
{
public:
	struct Pose
	{
		XMFLOAT3 center{};
		XMFLOAT2 across{}, forward{};
		uint16_t mask = 0;
	};
	struct Activity
	{
		uint64_t stampTexels = 0, editTexels = 0;
		unsigned stamps = 0, edits = 0;
	};

	bool Configure(const SandField& field, int requested);
	void Reset();
	void Clear(bool replant = false);
#ifdef SAND_MATERIAL_COMPARISON
	void BeginFrame() { activity_ = {}; }
#endif
	bool Stamp(const Pose& from, const Pose& to, unsigned steps, XMFLOAT2 halfSize, float shape, float kind,
		float strength, float softness, XMFLOAT3 timing);
	void TerrainEdited(const SandField& field, int x0, int z0, int x1, int z1);
	uint32_t EditRevision(const Pose& pose, XMFLOAT2 halfSize) const;
	ID3D11ShaderResourceView* Preview(XMFLOAT3 timing);
	int Resolution() const { return resolution_; }
	int RequestedResolution() const { return requested_; }
	void AdoptPrepared(SandDeformationMap&& map)
	{
		map.generation_ = generation_ + 1;
		*this = std::move(map);
	}
	bool HasPressure() const { return painted_; }
	XMFLOAT2 Extent() const { return extent_; }
	XMFLOAT4 Bounds() const { return bounds_; }
	uint64_t Generation() const { return generation_; }
	uint64_t LocalBudgetRemaining() const { return budget_; }
	const char* Status() const { return status_; }
#ifdef SAND_MATERIAL_COMPARISON
	const Activity& CurrentActivity() const { return activity_; }
#endif
	ID3D11ShaderResourceView* View() const { return view_.Get(); }

private:
	struct alignas(16) DispatchData
	{
		XMUINT4 rect;
		XMFLOAT4 domain, fromPose, fromAxis, toPose, toAxis, style, timing;
		XMUINT4 brush, grid;
	};
	static_assert(sizeof(DispatchData) == 160);
	static constexpr unsigned PreviewSize = 256;

	bool Allocate(int resolution);
	XMUINT4 Rectangle(XMFLOAT4 world) const;
	void Dispatch(const DispatchData& data);
	DispatchData Data(XMFLOAT3 timing = {}) const;

	Microsoft::WRL::ComPtr<ID3D11ComputeShader> shader_;
	Microsoft::WRL::ComPtr<ID3D11Buffer> constants_;
	Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> view_, deltaView_, previewView_;
	Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> map_, preview_;
	Microsoft::WRL::ComPtr<ID3D11Texture2D> delta_;
	std::vector<uint32_t> revisions_;
	std::vector<float> deltas_;
	XMFLOAT2 extent_{};
	XMFLOAT4 bounds_{};
	uint64_t generation_ = 0, budget_ = 0;
	uint32_t revision_ = 0;
	int requested_ = 0, resolution_ = 0, width_ = 0, height_ = 0;
	float cell_ = 0.f, lastPreview_ = -1.f;
	bool painted_ = false;
	const char* status_ = "Inactive";
#ifdef SAND_MATERIAL_COMPARISON
	Activity activity_{};
#endif
};
#endif
