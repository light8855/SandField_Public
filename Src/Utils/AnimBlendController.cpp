#include "AnimBlendController.h"
#include <algorithm>
#include <cmath>
#include "../Rendering/SkinmeshModel.h"

AnimBlendController::AnimBlendController(float blendSpeedPerTick)
	: blendSpeedPerTick_(blendSpeedPerTick)
{
}

void AnimBlendController::Register(const std::string& state, int frameCount, bool loop, float playbackRate)
{
	states_.try_emplace(state, StateInfo{ 0.0f, frameCount, loop, playbackRate });
	if (current_.empty())
	{
		current_ = state;
		next_ = state;
		blending_ = false;
		blend_ = 1.0f;
	}
}

void AnimBlendController::SetDefault(const std::string& state)
{
	Register(state);
	current_ = state;
	next_ = state;
	blending_ = false;
	blend_ = 1.0f;
}

void AnimBlendController::Request(const std::string& state)
{
	Register(state);

	// すでに「その状態へ遷移中」なら継続
	if (blending_ && state == next_)
		return;

	// すでに「その状態」なら何もしない
	if (!blending_ && state == current_)
		return;

	next_ = state;
	blending_ = (current_ != next_);
	blend_ = blending_ ? 0.0f : 1.0f;
}

void AnimBlendController::Tick(float frameDelta)
{
	if (current_.empty())
		return;

	if (blending_)
	{
		Advance(current_, frameDelta);
		Advance(next_, frameDelta);

		blend_ = std::min(1.0f, blend_ + blendSpeedPerTick_);
		if (blend_ >= 1.0f)
		{
			blend_ = 1.0f;
			blending_ = false;
			current_ = next_;
		}
	}
	else
	{
		Advance(current_, frameDelta);
	}
}

void AnimBlendController::Reset(const std::string& state)
{
	Register(state);
	states_[state].frame = 0.0f;
}

bool AnimBlendController::IsFinished(const std::string& state) const
{
	const auto it = states_.find(state);
	if (it == states_.end() || it->second.loop || it->second.frameCount <= 0)
		return false;

	return it->second.frame >= static_cast<float>(it->second.frameCount - 1);
}

int AnimBlendController::GetFrame(const std::string& state) const
{
	const auto it = states_.find(state);
	return (it != states_.end()) ? static_cast<int>(it->second.frame) : 0;
}

void AnimBlendController::Advance(const std::string& state, float frameDelta)
{
	auto it = states_.find(state);
	if (it == states_.end())
		return;

	StateInfo& info = it->second;
	info.frame += frameDelta * info.playbackRate;
	if (info.frameCount <= 0)
		return;

	if (info.loop)
	{
		info.frame = std::fmod(info.frame, static_cast<float>(info.frameCount));
	}
	else
	{
		info.frame = std::min(info.frame, static_cast<float>(info.frameCount - 1));
	}
}

void AnimBlendController::Apply(SkinmeshModel* skinmesh) const
{
	if (!skinmesh || current_.empty())
		return;

	const std::string& a = current_;
	const std::string& b = blending_ ? next_ : current_;

	auto itA = states_.find(a);
	auto itB = states_.find(b);
	const float frameA = (itA != states_.end()) ? itA->second.frame : 0.0f;
	const float frameB = (itB != states_.end()) ? itB->second.frame : 0.0f;
	const bool loopA = (itA != states_.end()) ? itA->second.loop : true;
	const bool loopB = (itB != states_.end()) ? itB->second.loop : true;

	const float br = blending_ ? blend_ : 1.0f;
	skinmesh->Update(a.c_str(), frameA, b.c_str(), frameB, br, loopA, loopB);
}

const std::string& AnimBlendController::Current() const
{
	return current_;
}

const std::string& AnimBlendController::Next() const
{
	return next_;
}

bool AnimBlendController::IsBlending() const
{
	return blending_;
}

float AnimBlendController::BlendRate() const
{
	return blending_ ? blend_ : 1.0f;
}



