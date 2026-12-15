#pragma once

enum class eScene
{
	TITLE,
	IN_GAME,
	CLEAR,
	GAME_OVER
};

class SceneTransition
{
public:
	// シーン遷移を一括管理する
	// param はスコアやタイムなど、シーンに渡したい任意の値
	static void Change(eScene scene, float param = 0.0f);
};
