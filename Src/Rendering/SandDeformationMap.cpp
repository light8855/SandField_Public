#include "SandDeformationMap.h"
#include "CompiledShaderPath.h"

#ifdef SAND_FOOTPRINTS
#include "SandField.h"
#include <algorithm>
#include <cmath>
#include <dxgi1_4.h>
#include <fstream>
#include <iterator>

using Microsoft::WRL::ComPtr;

namespace
{
	uint64_t LocalHeadroom(ID3D11Device* device)
	{
		ComPtr<IDXGIDevice> dxgi;
		ComPtr<IDXGIAdapter> adapter;
		ComPtr<IDXGIAdapter3> budgetAdapter;
		DXGI_QUERY_VIDEO_MEMORY_INFO info{};
		if (FAILED(device->QueryInterface(IID_PPV_ARGS(&dxgi))) ||
			FAILED(dxgi->GetAdapter(&adapter)) || FAILED(adapter.As(&budgetAdapter)) ||
			FAILED(budgetAdapter->QueryVideoMemoryInfo(0,DXGI_MEMORY_SEGMENT_GROUP_LOCAL,&info))) return 0;
		return info.Budget > info.CurrentUsage ? info.Budget-info.CurrentUsage : 0;
	}
}

bool SandDeformationMap::Configure(const SandField& field, int requested)
{
	auto* device = Renderer::GetDevice();
	if (!device || !Renderer::GetDeviceContext()) return false;
	const int width = field.GetnWidth(), height = field.GetnHeight();
	const float cell = field.GetCellSize();
	if (requested_ == requested && width_ == width && height_ == height && cell_ == cell)
		return resolution_ != 0;
	Reset();
	requested_ = requested;
	width_ = width;
	height_ = height;
	cell_ = cell;
	if (width < 2 || height < 2 || cell <= 0.f) return false;
	extent_ = {(width-1)*cell,(height-1)*cell};
	budget_ = LocalHeadroom(device);
	const bool valid = requested == 1024 || requested == 2048 || requested == 4096 || requested == 8192;
	const bool fallback = requested == 8192 && budget_ < (320ull << 20);
	const int size = !valid || fallback ? 4096 : requested;
	UINT support = 0;
	constexpr UINT required = D3D11_FORMAT_SUPPORT_TEXTURE2D | D3D11_FORMAT_SUPPORT_SHADER_LOAD |
		D3D11_FORMAT_SUPPORT_TYPED_UNORDERED_ACCESS_VIEW;
	if (FAILED(device->CheckFormatSupport(DXGI_FORMAT_R32_UINT,&support)) || (support&required) != required)
	{
		status_ = "R32_UINT shader load/UAV unavailable";
		return false;
	}
	std::ifstream stream(CompiledShaderPath("Shader/sandDeformationCS.cso"), std::ios::binary);
	const std::vector<char> bytecode((std::istreambuf_iterator<char>(stream)),std::istreambuf_iterator<char>());
	if (bytecode.empty() || FAILED(device->CreateComputeShader(bytecode.data(),bytecode.size(),nullptr,&shader_)))
	{
		status_ = "sandDeformationCS.cso unavailable";
		return false;
	}
	const D3D11_BUFFER_DESC params{sizeof(DispatchData),D3D11_USAGE_DEFAULT,D3D11_BIND_CONSTANT_BUFFER};
	if (FAILED(device->CreateBuffer(&params,nullptr,&constants_)) || !Allocate(size))
	{
		status_ = "Deformation allocation failed";
		return false;
	}
	resolution_ = size;
	revisions_.assign(static_cast<size_t>(width)*height,0);
	Clear();
	status_ = fallback ? "8192 needs 320 MiB local headroom; using 4096" : "Ready";
	return true;
}

bool SandDeformationMap::Allocate(int resolution)
{
	auto* device = Renderer::GetDevice();
	D3D11_TEXTURE2D_DESC desc{};
	desc.Width = desc.Height = static_cast<UINT>(resolution);
	desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
	desc.Format = DXGI_FORMAT_R32_UINT;
	desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS;
	ComPtr<ID3D11Texture2D> texture;
	ComPtr<ID3D11ShaderResourceView> view;
	ComPtr<ID3D11UnorderedAccessView> uav;
	if (FAILED(device->CreateTexture2D(&desc,nullptr,&texture)) ||
		FAILED(device->CreateShaderResourceView(texture.Get(),nullptr,&view)) ||
		FAILED(device->CreateUnorderedAccessView(texture.Get(),nullptr,&uav))) return false;
	view_ = std::move(view);
	map_ = std::move(uav);
	return true;
}

void SandDeformationMap::Reset()
{
	shader_.Reset(); constants_.Reset(); view_.Reset(); map_.Reset();
	previewView_.Reset(); preview_.Reset(); deltaView_.Reset(); delta_.Reset();
	revisions_.clear(); deltas_.clear();
	requested_ = resolution_ = 0;
	status_ = "Inactive";
	++generation_;
}

void SandDeformationMap::Clear(bool replant)
{
	if (replant) ++generation_;
	if (map_ && Renderer::GetDeviceContext())
	{
		const UINT values[4]{};
		Renderer::GetDeviceContext()->ClearUnorderedAccessViewUint(map_.Get(),values);
	}
	painted_ = false;
	bounds_ = {extent_.x*.5f,extent_.y*.5f,-extent_.x*.5f,-extent_.y*.5f};
	std::fill(revisions_.begin(),revisions_.end(),0);
	revision_ = 0;
#ifdef SAND_MATERIAL_COMPARISON
	activity_ = {};
#endif
	lastPreview_ = -1.f;
}

XMUINT4 SandDeformationMap::Rectangle(XMFLOAT4 world) const
{
	const auto coordinate = [&](float p, float extent, bool upper) {
		const float texel = (p/extent+.5f)*resolution_;
		return static_cast<unsigned>(std::clamp(upper ? std::ceil(texel) : std::floor(texel),0.f,float(resolution_)));
	};
	const unsigned x0 = coordinate(world.x,extent_.x,false), z0 = coordinate(world.y,extent_.y,false);
	return {x0,z0,coordinate(world.z,extent_.x,true)-x0,coordinate(world.w,extent_.y,true)-z0};
}

SandDeformationMap::DispatchData SandDeformationMap::Data(XMFLOAT3 timing) const
{
	DispatchData data{};
	data.domain = {extent_.x,extent_.y,float(resolution_),cell_};
	data.timing = {timing.x,timing.y,timing.z,0};
	data.grid = {unsigned(width_),unsigned(height_),0,0};
	return data;
}

void SandDeformationMap::Dispatch(const DispatchData& data)
{
	if (!data.rect.z || !data.rect.w) return;
	auto* ctx = Renderer::GetDeviceContext();
	ID3D11ShaderResourceView* noSrv = nullptr;
	// 通常描画・ImGuiのSRVとCSのUAVを同時にバインドしない。
	ctx->PSSetShaderResources(9,1,&noSrv);
	if (data.brush.x == 2) ctx->PSSetShaderResources(0,1,&noSrv);
	ID3D11UnorderedAccessView* views[]{map_.Get(),data.brush.x == 2 ? preview_.Get() : nullptr};
	ID3D11Buffer* constant = constants_.Get();
	ID3D11ShaderResourceView* delta = data.brush.x == 1 ? deltaView_.Get() : nullptr;
	ctx->UpdateSubresource(constant,0,nullptr,&data,0,0);
	ctx->CSSetShader(shader_.Get(),nullptr,0);
	ctx->CSSetConstantBuffers(0,1,&constant);
	ctx->CSSetShaderResources(0,1,&delta);
	ctx->CSSetUnorderedAccessViews(0,2,views,nullptr);
	ctx->Dispatch((data.rect.z+7)/8,(data.rect.w+7)/8,1);
	ID3D11UnorderedAccessView* noUav[2]{};
	ctx->CSSetUnorderedAccessViews(0,2,noUav,nullptr);
	ctx->CSSetShaderResources(0,1,&noSrv);
	constant = nullptr;
	ctx->CSSetConstantBuffers(0,1,&constant);
	ctx->CSSetShader(nullptr,nullptr,0);
}

bool SandDeformationMap::Stamp(const Pose& from, const Pose& to, unsigned steps, XMFLOAT2 halfSize,
	float shape, float kind, float strength, float softness, XMFLOAT3 timing)
{
	if (!resolution_ || strength <= 0.f) return false;
	const float margin = 1.46f*std::hypot(halfSize.x,halfSize.y)+std::max(extent_.x,extent_.y)/resolution_;
	const XMFLOAT4 region{std::min(from.center.x,to.center.x)-margin,std::min(from.center.z,to.center.z)-margin,
		std::max(from.center.x,to.center.x)+margin,std::max(from.center.z,to.center.z)+margin};
	auto data = Data(timing);
	data.rect = Rectangle(region);
	if (!data.rect.z || !data.rect.w) return false;
	data.fromPose = {from.center.x,from.center.z,from.across.x,from.across.y};
	data.fromAxis = {from.forward.x,from.forward.y,0,0};
	data.toPose = {to.center.x,to.center.z,to.across.x,to.across.y};
	data.toAxis = {to.forward.x,to.forward.y,0,0};
	data.style = {shape,kind,strength,softness};
	data.brush = {0,steps,from.mask,to.mask};
	Dispatch(data);
	painted_ = true;
	bounds_ = {std::min(bounds_.x,region.x),std::min(bounds_.y,region.y),
		std::max(bounds_.z,region.z),std::max(bounds_.w,region.w)};
#ifdef SAND_MATERIAL_COMPARISON
	++activity_.stamps;
	activity_.stampTexels += uint64_t(data.rect.z)*data.rect.w;
#endif
	return true;
}

uint32_t SandDeformationMap::EditRevision(const Pose& pose, XMFLOAT2 half) const
{
	if (revisions_.empty() || !revision_) return 0;
	const int x0 = std::clamp(int(std::floor((pose.center.x-half.x)/cell_+(width_-1)*.5f)),0,width_-1);
	const int x1 = std::clamp(int(std::ceil((pose.center.x+half.x)/cell_+(width_-1)*.5f)),0,width_-1);
	const int z0 = std::clamp(int(std::floor((-pose.center.z-half.y)/cell_+(height_-1)*.5f)),0,height_-1);
	const int z1 = std::clamp(int(std::ceil((-pose.center.z+half.y)/cell_+(height_-1)*.5f)),0,height_-1);
	uint32_t seen = 0;
	for (int z=z0;z<=z1;++z)
		for (int x=x0;x<=x1;++x) seen = std::max(seen,revisions_[z*width_+x]);
	return seen;
}

void SandDeformationMap::TerrainEdited(const SandField& field, int x0, int z0, int x1, int z1)
{
	if (!painted_ || !resolution_) return;
	const auto& before = field.GetVertexBufferCPU();
	const auto& after = field.GetHeightBuffer();
	deltas_.assign(revisions_.size(),0.f);
	int minX = width_, minZ = height_, maxX = -1, maxZ = -1;
	for (int z=z0;z<=z1;++z)
		for (int x=x0;x<=x1;++x)
		{
			const int i = z*width_+x;
			const float change = std::abs(after[i]-before[i].Position.y);
			if (change <= .0005f) continue;
			deltas_[i] = change;
			revisions_[i] = revision_+1;
			minX = std::min(minX,x); minZ = std::min(minZ,z);
			maxX = std::max(maxX,x); maxZ = std::max(maxZ,z);
		}
	if (maxX < 0) return;
	++revision_;
	if (!deltaView_)
	{
		D3D11_TEXTURE2D_DESC desc{};
		desc.Width = width_; desc.Height = height_;
		desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
		desc.Format = DXGI_FORMAT_R32_FLOAT;
		desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
		auto* device = Renderer::GetDevice();
		if (FAILED(device->CreateTexture2D(&desc,nullptr,&delta_)) ||
			FAILED(device->CreateShaderResourceView(delta_.Get(),nullptr,&deltaView_))) return;
	}
	auto* ctx = Renderer::GetDeviceContext();
	ctx->UpdateSubresource(delta_.Get(),0,nullptr,deltas_.data(),width_*sizeof(float),0);
	auto data = Data();
	data.brush.x = 1;
	const XMFLOAT4 region{(minX-1)*cell_-extent_.x*.5f,extent_.y*.5f-(maxZ+1)*cell_,
		(maxX+1)*cell_-extent_.x*.5f,extent_.y*.5f-(minZ-1)*cell_};
	data.rect = Rectangle(region);
	Dispatch(data);
#ifdef SAND_MATERIAL_COMPARISON
	++activity_.edits;
	activity_.editTexels += uint64_t(data.rect.z)*data.rect.w;
#endif
	lastPreview_ = -1.f;
}

ID3D11ShaderResourceView* SandDeformationMap::Preview(XMFLOAT3 timing)
{
	if (!resolution_) return nullptr;
	if (!previewView_)
	{
		D3D11_TEXTURE2D_DESC desc{};
		desc.Width = desc.Height = PreviewSize;
		desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
		desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
		desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS;
		ComPtr<ID3D11Texture2D> texture;
		auto* device = Renderer::GetDevice();
		if (FAILED(device->CreateTexture2D(&desc,nullptr,&texture)) ||
			FAILED(device->CreateUnorderedAccessView(texture.Get(),nullptr,&preview_)) ||
			FAILED(device->CreateShaderResourceView(texture.Get(),nullptr,&previewView_))) return nullptr;
	}
	if (lastPreview_ < 0.f || timing.x-lastPreview_ >= .25f)
	{
		auto data = Data(timing);
		data.rect = {0,0,PreviewSize,PreviewSize};
		data.brush.x = 2;
		Dispatch(data);
		lastPreview_ = timing.x;
	}
	return previewView_.Get();
}
#endif
