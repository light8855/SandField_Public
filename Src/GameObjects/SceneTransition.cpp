#include "SceneTransition.h"
#include "../Core/Manager.h"
#include "../Audio/SoundManager.h"

// 遷移先の各シーン
#include "../Scenes/SceneTitle.h"
#include "../Scenes/SceneInGame.h"
#include "../Scenes/SceneClear.h"
#include "../Scenes/SceneGameOver.h"

void SceneTransition::Change(eScene scene, float param)
{
	// 遷移時のSE再生（共通）
	SoundManager::Instance().Play("EnemyDespawn");

	// フェードアウト開始
	Manager::FadeOut([scene, param]()
	{
		// フェードアウト完了時にシーン切り替え
		switch (scene)
		{
		case eScene::TITLE:
			Manager::ChangeScene(new SceneTitle());
			break;
		case eScene::IN_GAME:
			Manager::ChangeScene(new SceneInGame());
			break;
		case eScene::CLEAR:
			Manager::ChangeScene(new SceneClear(param));
			break;
		case eScene::GAME_OVER:
			Manager::ChangeScene(new SceneGameOver());
			break;
		}

		// シーン切り替え後にフェードイン
		Manager::FadeIn(nullptr);
	});
}
