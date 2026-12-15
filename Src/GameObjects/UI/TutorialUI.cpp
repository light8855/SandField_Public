#include "TutorialUI.h"
#include "../../Core/Manager.h"
#include "../../Core/Scene.h"
#include "../../Rendering/Shader.h"
#include "../../Rendering/SpriteRenderer.h"
#include "../../Rendering/TextRenderer.h"
#include "../../Utils/json.hpp"
#include "../Player.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#ifdef _DEBUG
#include "../../Utils/FileIO.h"
#endif

bool TutorialUI::s_hasStartedThisRun = false;

namespace
{
	constexpr const char* kSettingsPath = "Asset\\Config\\Tutorial.json";

	std::string Utf8(const char8_t* text)
	{
		return reinterpret_cast<const char*>(text);
	}

	DirectX::XMFLOAT4 ReadColor(const nlohmann::json& object, const char* key, const DirectX::XMFLOAT4& fallback)
	{
		if (!object.contains(key) || !object[key].is_array() || object[key].size() != 4) return fallback;
		return {
			object[key][0].get<float>(), object[key][1].get<float>(),
			object[key][2].get<float>(), object[key][3].get<float>()
		};
	}

#ifdef _DEBUG
	nlohmann::json WriteColor(const DirectX::XMFLOAT4& color)
	{
		return { color.x, color.y, color.z, color.w };
	}
#endif
}

void TutorialUI::SetDefaultSettings()
{
	settings_ = {};
	settings_.steps[0] = { Utf8(u8"WASDで移動してみよう"), 4.0f };
	settings_.steps[1] = { Utf8(u8"Spaceでジャンプしてみよう"), 1.0f };
	settings_.steps[2] = { Utf8(u8"Q / Eで砂を動かしてみよう"), 1.0f };
	settings_.steps[3] = { Utf8(u8"FでBombを投げてみよう"), 1.0f };
	settings_.steps[4] = { Utf8(u8"敵を捕まえてみよう！"), 1.0f };
}

void TutorialUI::Init()
{
	SetDefaultSettings();
	ReloadSettings();

	progressionEnabled_ = !s_hasStartedThisRun;
	s_hasStartedThisRun = true;

	shader_ = AddComponent<Shader>();
	shader_->Load("Shader\\unlitTextureVS.cso", "Shader\\unlitTexturePS.cso");
	borderRenderer_ = AddComponent<SpriteRenderer>();
	borderRenderer_->InitSolidColor();
	backgroundRenderer_ = AddComponent<SpriteRenderer>();
	backgroundRenderer_->InitSolidColor();
	textRenderer_ = AddComponent<TextRenderer>();
	if (!textRenderer_->LoadFont(settings_.fontPath.c_str()))
	{
		OutputDebugStringA("TutorialUI: bundled font could not be loaded.\n");
	}

	if (Scene* scene = Manager::GetScene())
	{
		player_ = scene->GetGameObject<Player>();
	}
	BeginStep(TutorialStep::Move);
}

void TutorialUI::BeginStep(TutorialStep step)
{
	currentStep_ = step;
	accumulatedMoveDistance_ = 0.0f;
	if (player_ != nullptr)
	{
		previousPlayerPosition_ = player_->GetPosition();
	}
	actionCountAtStepStart_ = GetCurrentActionCount();
}

std::uint64_t TutorialUI::GetCurrentActionCount() const
{
	if (player_ == nullptr) return 0;
	switch (currentStep_)
	{
	case TutorialStep::Jump: return player_->GetJumpCount();
	case TutorialStep::Sand: return player_->GetSandOperationCount();
	case TutorialStep::Bomb: return player_->GetBombThrowCount();
	case TutorialStep::Capture: return player_->GetCaptureCount();
	default: return 0;
	}
}

void TutorialUI::AdvanceStep()
{
	const int next = static_cast<int>(currentStep_) + 1;
	if (next >= static_cast<int>(TutorialStep::Complete))
	{
		currentStep_ = TutorialStep::Complete;
		completed_ = true;
		return;
	}
	BeginStep(static_cast<TutorialStep>(next));
}

void TutorialUI::Update()
{
	if (!progressionEnabled_ || completed_) return;
	if (player_ == nullptr)
	{
		if (Scene* scene = Manager::GetScene()) player_ = scene->GetGameObject<Player>();
		if (player_ == nullptr) return;
		BeginStep(currentStep_);
	}

	const int stepIndex = static_cast<int>(currentStep_);
	const float required = settings_.steps[stepIndex].requiredValue;
	if (currentStep_ == TutorialStep::Move)
	{
		const XMFLOAT3 current = player_->GetPosition();
		const float dx = current.x - previousPlayerPosition_.x;
		const float dz = current.z - previousPlayerPosition_.z;
		accumulatedMoveDistance_ += std::sqrt(dx * dx + dz * dz);
		previousPlayerPosition_ = current;
		if (accumulatedMoveDistance_ >= required) AdvanceStep();
		return;
	}

	const std::uint64_t requiredCount = static_cast<std::uint64_t>(std::ceil(std::max(1.0f, required)));
	if (GetCurrentActionCount() >= actionCountAtStepStart_ + requiredCount)
	{
		AdvanceStep();
	}
}

int TutorialUI::GetDrawStepIndex() const
{
#ifdef _DEBUG
	if (previewStep_ >= 0 && previewStep_ < static_cast<int>(settings_.steps.size())) return previewStep_;
#endif
	if (!progressionEnabled_ || completed_) return -1;
	const int current = static_cast<int>(currentStep_);
	return current < static_cast<int>(settings_.steps.size()) ? current : -1;
}

void TutorialUI::DrawPanel(float x, float y, float width, float height)
{
	const float thickness = std::max(0.0f, settings_.borderThickness);
	backgroundRenderer_->DrawEx(x, y, width, height, settings_.backgroundColor);
	if (thickness <= 0.0f) return;
	borderRenderer_->DrawEx(x, y, width, thickness, settings_.borderColor);
	borderRenderer_->DrawEx(x, y + height - thickness, width, thickness, settings_.borderColor);
	borderRenderer_->DrawEx(x, y, thickness, height, settings_.borderColor);
	borderRenderer_->DrawEx(x + width - thickness, y, thickness, height, settings_.borderColor);
}

void TutorialUI::Draw()
{
	const int stepIndex = GetDrawStepIndex();
	if (stepIndex < 0 || shader_ == nullptr || textRenderer_ == nullptr) return;

	shader_->Draw();
	const float panelX = settings_.positionX - settings_.panelWidth * 0.5f;
	const float panelY = settings_.positionY;
	DrawPanel(panelX, panelY, settings_.panelWidth, settings_.panelHeight);

	textRenderer_->SetText(settings_.steps[stepIndex].text);
	textRenderer_->SetFontSize(settings_.fontSize);
	textRenderer_->SetColor(settings_.textColor);
	const float textWidth = textRenderer_->GetTextWidth();
	const float textHeight = textRenderer_->GetTextHeight();

	float textX = panelX + settings_.padding;
	if (settings_.textAlign == TutorialTextAlign::Center)
	{
		textX = panelX + (settings_.panelWidth - textWidth) * 0.5f;
	}
	else if (settings_.textAlign == TutorialTextAlign::Right)
	{
		textX = panelX + settings_.panelWidth - settings_.padding - textWidth;
	}
	const float textY = panelY + (settings_.panelHeight - textHeight) * 0.5f;
	textRenderer_->DrawAt(textX + settings_.textOffsetX, textY + settings_.textOffsetY);
}

#ifdef _DEBUG
void TutorialUI::SetPreviewStep(int stepIndex)
{
	previewStep_ = (stepIndex >= 0 && stepIndex < static_cast<int>(settings_.steps.size())) ? stepIndex : -1;
}

const char* TutorialUI::GetStepName(TutorialStep step)
{
	switch (step)
	{
	case TutorialStep::Move: return "Move";
	case TutorialStep::Jump: return "Jump";
	case TutorialStep::Sand: return "Sand";
	case TutorialStep::Bomb: return "Bomb";
	case TutorialStep::Capture: return "Capture";
	case TutorialStep::Complete: return "Complete";
	default: return "Unknown";
	}
}
#endif

bool TutorialUI::ReloadSettings()
{
	std::ifstream input(kSettingsPath);
	if (!input.is_open()) return false;
	try
	{
		nlohmann::json root;
		input >> root;
		settings_.fontPath = root.value("fontPath", settings_.fontPath);
		if (root.contains("position") && root["position"].is_array() && root["position"].size() == 2)
		{
			settings_.positionX = root["position"][0].get<float>();
			settings_.positionY = root["position"][1].get<float>();
		}
		if (root.contains("panelSize") && root["panelSize"].is_array() && root["panelSize"].size() == 2)
		{
			settings_.panelWidth = root["panelSize"][0].get<float>();
			settings_.panelHeight = root["panelSize"][1].get<float>();
		}
		if (root.contains("textOffset") && root["textOffset"].is_array() && root["textOffset"].size() == 2)
		{
			settings_.textOffsetX = root["textOffset"][0].get<float>();
			settings_.textOffsetY = root["textOffset"][1].get<float>();
		}
		settings_.fontSize = root.value("fontSize", settings_.fontSize);
		settings_.padding = root.value("padding", settings_.padding);
		settings_.borderThickness = root.value("borderThickness", settings_.borderThickness);
		settings_.textAlign = static_cast<TutorialTextAlign>(std::clamp(root.value("textAlign", 1), 0, 2));
		settings_.textColor = ReadColor(root, "textColor", settings_.textColor);
		settings_.backgroundColor = ReadColor(root, "backgroundColor", settings_.backgroundColor);
		settings_.borderColor = ReadColor(root, "borderColor", settings_.borderColor);

		if (root.contains("steps") && root["steps"].is_array())
		{
			for (size_t i = 0; i < settings_.steps.size() && i < root["steps"].size(); ++i)
			{
				settings_.steps[i].text = root["steps"][i].value("text", settings_.steps[i].text);
				settings_.steps[i].requiredValue = root["steps"][i].value("requiredValue", settings_.steps[i].requiredValue);
			}
		}

		if (textRenderer_ != nullptr && textRenderer_->LoadFont(settings_.fontPath.c_str()) == false)
		{
			OutputDebugStringA("TutorialUI: font reload failed.\n");
		}
		return true;
	}
	catch (...)
	{
		return false;
	}
}

#ifdef _DEBUG
bool TutorialUI::SaveSettings() const
{
	try
	{
		nlohmann::json root;
		root["fontPath"] = settings_.fontPath;
		root["position"] = { settings_.positionX, settings_.positionY };
		root["panelSize"] = { settings_.panelWidth, settings_.panelHeight };
		root["fontSize"] = settings_.fontSize;
		root["padding"] = settings_.padding;
		root["textOffset"] = { settings_.textOffsetX, settings_.textOffsetY };
		root["textAlign"] = static_cast<int>(settings_.textAlign);
		root["textColor"] = WriteColor(settings_.textColor);
		root["backgroundColor"] = WriteColor(settings_.backgroundColor);
		root["borderColor"] = WriteColor(settings_.borderColor);
		root["borderThickness"] = settings_.borderThickness;
		root["steps"] = nlohmann::json::array();
		for (size_t i = 0; i < settings_.steps.size(); ++i)
		{
			root["steps"].push_back({
				{ "name", GetStepName(static_cast<TutorialStep>(i)) },
				{ "text", settings_.steps[i].text },
				{ "requiredValue", settings_.steps[i].requiredValue }
			});
		}

		return FileIO::WriteFileAtomically(kSettingsPath, root.dump(2) + "\n");
	}
	catch (...)
	{
		return false;
	}
}
#endif
