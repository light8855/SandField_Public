#pragma once
#include "Renderer.h"
#include <string>
#include <unordered_map>
class ModelResourceManager
{
private:
	// リソース管理
	// 1度読み込んだものはなるべく使いまわすようにする
	static std::unordered_map<std::string, MODEL*> _modelPool;
public:
	static void Preload(const char* FileName);
	/// <summary>
	/// キャッシュ内の全モデルとGPUリソースを解放する。
	/// </summary>
	/// <remarks>
	/// 全利用オブジェクトの終了後、Renderer::Uninit()より前に呼ぶ。
	/// </remarks>
	static void UnloadAll();
	/// <summary>
	/// モデルを読み込み、同じパスで共有するキャッシュを返す。
	/// </summary>
	/// <remarks>
	/// 返却モデルはキャッシュが所有し、UnloadAll()まで有効。
	/// 呼び出し側でdeleteや内部リソースのReleaseを行わない。
	/// </remarks>
	static const MODEL* LoadModel(const char* fileName);
	static void LoadObj(const char* fileName, MODEL_OBJ* modelObj);
	static void LoadMaterial(const char* fileName, MODEL_MATERIAL** materialArray, unsigned int* materialNum);
};

