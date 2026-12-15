#pragma once

#include <string>
#include <unordered_map>

// ゲーム側ヘッダへの依存を増やさないため、前方宣言にしておく
class SkinmeshModel;

// アニメーションの「遷移」「ブレンド」「フレーム管理」だけを担当する小さなヘルパー。
// - 現在/次の状態名
// - 各状態のフレームカウンタ
// - ブレンド率(0..1)
//
// Player（などのGameObject）は「今なってほしい状態」を Request() するだけでよくなり、
// Player.cpp に遷移の帳尻合わせロジックが散らばらないようにする。
class AnimBlendController
{
public:
	explicit AnimBlendController(float blendSpeedPerTick = 0.1f);

	// 状態をフレームテーブルに登録（存在しなければ追加）。再生倍率はその状態だけに適用する。
	void Register(const std::string& state, int frameCount = 0, bool loop = true, float playbackRate = 1.0f);

	// 初期状態を強制設定（ブレンド無し）
	void SetDefault(const std::string& state);

	// 状態遷移リクエスト（既に同じ状態なら何もしない）
	void Request(const std::string& state);

	// フレームやブレンド率を進める
	// frameDeltaは秒ではなくキー配列上のフレーム進行量。小数部分は描画側で補間する。
	void Tick(float frameDelta = 1.0f);

	// 指定状態を先頭フレームへ戻す
	void Reset(const std::string& state);

	// 指定状態が非ループ再生の終端まで到達したか取得する
	bool IsFinished(const std::string& state) const;

	// 指定状態の現在フレームを取得する
	int GetFrame(const std::string& state) const;
#ifdef _DEBUG
	// 描画に渡される小数フレームを診断記録に残す。
	float GetPlaybackFrame(const std::string& state) const
	{
		const auto it = states_.find(state);
		return it == states_.end() ? 0.f : it->second.frame;
	}
#endif

	// 現在の状態/ブレンド情報を SkinmeshModel に反映
	void Apply(SkinmeshModel* skinmesh) const;

	const std::string& Current() const;
	const std::string& Next() const;
	bool IsBlending() const;
	float BlendRate() const;

private:
	struct StateInfo
	{
		float frame = 0.0f;
		int frameCount = 0;
		bool loop = true;
		float playbackRate = 1.0f;
	};

	void Advance(const std::string& state, float frameDelta);

	std::unordered_map<std::string, StateInfo> states_{};
	std::string current_{};
	std::string next_{};
	bool blending_ = false;
	float blend_ = 1.0f;
	float blendSpeedPerTick_ = 0.1f;
};


