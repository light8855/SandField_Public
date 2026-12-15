#pragma once
#include "../../Core/GameObject.h"
#include <array>
#include <cstdint>
#include <string>

class Player;
class Shader;
class SpriteRenderer;
class TextRenderer;

enum class TutorialStep : int
{
	Move,
	Jump,
	Sand,
	Bomb,
	Capture,
	Complete,
};

enum class TutorialTextAlign : int
{
	Left,
	Center,
	Right,
};

struct TutorialStepSettings
{
	std::string text;
	float requiredValue = 1.0f;
};

struct TutorialUISettings
{
	std::string fontPath = "Asset\\Font\\MPLUS1-Regular.ttf";
	float positionX = 640.0f;
	float positionY = 36.0f;
	float panelWidth = 620.0f;
	float panelHeight = 82.0f;
	float fontSize = 30.0f;
	float padding = 18.0f;
	float textOffsetX = 0.0f;
	float textOffsetY = 0.0f;
	DirectX::XMFLOAT4 textColor = { 1.0f, 1.0f, 1.0f, 1.0f };
	DirectX::XMFLOAT4 backgroundColor = { 0.035f, 0.05f, 0.075f, 0.78f };
	DirectX::XMFLOAT4 borderColor = { 0.8f, 0.9f, 1.0f, 0.9f };
	float borderThickness = 2.0f;
	TutorialTextAlign textAlign = TutorialTextAlign::Center;
	std::array<TutorialStepSettings, 5> steps{};
};

/// In-game tutorial overlay and progression for the first play of an app run.
class TutorialUI : public GameObject
{
private:
	static bool s_hasStartedThisRun;

	TutorialUISettings settings_{};
	TutorialStep currentStep_ = TutorialStep::Move;
	bool progressionEnabled_ = false;
	bool completed_ = false;
#ifdef _DEBUG
	int previewStep_ = -1;
#endif

	Player* player_ = nullptr;
	DirectX::XMFLOAT3 previousPlayerPosition_{};
	float accumulatedMoveDistance_ = 0.0f;
	std::uint64_t actionCountAtStepStart_ = 0;

	Shader* shader_ = nullptr;
	SpriteRenderer* borderRenderer_ = nullptr;
	SpriteRenderer* backgroundRenderer_ = nullptr;
	TextRenderer* textRenderer_ = nullptr;

	void SetDefaultSettings();
	void BeginStep(TutorialStep step);
	void AdvanceStep();
	std::uint64_t GetCurrentActionCount() const;
	int GetDrawStepIndex() const;
	void DrawPanel(float x, float y, float width, float height);

public:
	void Init() override;
	void Update() override;
	void Draw() override;

	/// <summary>
	/// チュートリアルの設定ファイルを再読み込みし、取得済みの描画コンポーネントにフォントを読み直す。
	/// </summary>
	/// <remarks>
	/// 設定の再適用に使う。途中で失敗した場合、既に反映した設定値は元に戻さない。
	/// </remarks>
	/// <returns>設定の読み込み処理が完了すればtrue。フォント読み込みだけの失敗はtrueのまま。ファイルを開けない場合や例外発生時はfalse。</returns>
	bool ReloadSettings();
	bool IsCompleted() const { return completed_; }

#ifdef _DEBUG
	/// <summary>
	/// 現在のチュートリアル設定を設定ファイルへ保存する。
	/// </summary>
	/// <remarks>
	/// 設定編集後に使う。保存先フォルダが存在し、書き込み・置換できる必要がある。
	/// </remarks>
	/// <returns>保存できればtrue。シリアライズや書き込み・置換の失敗ならfalseで、既存ファイルを保持する。</returns>
	bool SaveSettings() const;
	TutorialUISettings& GetSettings() { return settings_; }
	const TutorialUISettings& GetSettings() const { return settings_; }
	TutorialStep GetCurrentStep() const { return currentStep_; }
	bool IsProgressionEnabled() const { return progressionEnabled_; }

	void SetPreviewStep(int stepIndex);
	int GetPreviewStep() const { return previewStep_; }
	static const char* GetStepName(TutorialStep step);
#endif
};
