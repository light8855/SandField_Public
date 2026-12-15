#pragma once

#include <unordered_map>
#include <string>
#include <vector>

// d3d11.h を直接 include しなくても良いように前方宣言しておく
struct ID3D11Buffer;
struct ID3D11ShaderResourceView;

#include "assimp/cimport.h"
#include "assimp/scene.h"
#include "assimp/postprocess.h"
#include "assimp/matrix4x4.h"
#pragma comment (lib, "assimp-vc143-mt.lib")

#include "../Core/Component.h"


//変形後頂点構造体
struct DEFORM_VERTEX
{
	aiVector3D Position;
	aiVector3D Normal;
	int				BoneNum;
	std::string		BoneName[4];//本来はボーンインデックスで管理するべき
	float			BoneWeight[4];
};

//ボーン構造体
struct BONE
{
	aiMatrix4x4 Matrix;
	aiMatrix4x4 SocketMatrix;
	aiMatrix4x4 AnimationMatrix;
	aiMatrix4x4 OffsetMatrix;
};

// スキンメッシュモデルを管理・描画するためのコンポーネントクラス
class SkinmeshModel : public Component
{
private:
	// 読み込んだモデルのシーンデータ
	const aiScene* aiScene_ = nullptr;
	// 読み込んだモデルのアニメーションデータ
	std::unordered_map<std::string, const aiScene*> animation_;

	// 頂点バッファ
	ID3D11Buffer**	vertexBuffer_ = nullptr;
	// インデックスバッファ
	ID3D11Buffer**	indexBuffer_ = nullptr;

	// テクスチャリソース
	std::unordered_map<std::string, ID3D11ShaderResourceView*> texture_;

	std::vector<DEFORM_VERTEX>* deformVertex_ = nullptr;//変形後頂点データ
	std::unordered_map<std::string, BONE> bone_;//ボーンデータ（名前で参照）

	void ReleaseModelResources();
	void ReleaseAnimationResources();

	// ボーンを再帰的に生成する関数
	void CreateBone(aiNode* Node);

	// ボーンの変形行列を再帰的に更新する関数
	void UpdateBoneMatrix(aiNode* Node, aiMatrix4x4 Matrix);

public:
	using Component::Component;

	void Load( const char *FileName );
	void LoadAnimation( const char *FileName, const char *Name );
	void Uninit() override;	
	/// <summary>
	/// 2つのアニメーションをブレンドし、CPUスキニングで描画用頂点を更新する。
	/// </summary>
	/// <remarks>
	/// 読み込んだモデルと対応するボーン名を持つ素材を使う。各ファイルの先頭アニメーションを参照する。
	/// Frame1/Frame2は秒ではなくキー配列の添字。小数部分は隣接キー間で補間する。
	/// キー時刻によるサンプリングは行わない。
	/// 素材のキー間隔に再生速度が依存するため、素材追加時に再生側のフレーム進行と対応を確認する。
	/// </remarks>
	void Update(const char *AnimationName1, float Frame1, const char *AnimationName2, float Frame2, float BlendRate, bool LoopAnimation1 = true, bool LoopAnimation2 = true);
	int GetAnimationFrameCount(const char* Name) const;
	const aiMatrix4x4* GetBoneModelMatrix(const char* name) const;
	bool GetBoneModelPosition(const char* Name, aiVector3D& Position) const;
	void Draw() override;
	void DrawShadow() override;

	std::unordered_map<std::string, BONE>& GetBoneData() { return bone_; }
	const aiScene* GetAiScene() { return aiScene_; }

};
