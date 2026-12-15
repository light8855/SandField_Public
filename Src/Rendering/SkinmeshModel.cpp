#include "../main.h"
#include "Renderer.h"
#include "SkinmeshModel.h"
#include "../Utils/AssetArchive.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <string>
#include <Shlwapi.h>

namespace
{
	struct FrameSample
	{
		unsigned int first;
		unsigned int second;
		float fraction;
	};

	// キーが1つのボーン、ループ境界、非ループ終端も配列内で補間する。
	FrameSample GetFrameSample(float frame, unsigned int keyCount, bool loop)
	{
		const float sampledFrame = loop ? std::fmod(frame, static_cast<float>(keyCount))
			: std::min(frame, static_cast<float>(keyCount - 1));
		const auto first = static_cast<unsigned int>(sampledFrame);
		const auto second = loop ? (first + 1) % keyCount : std::min(first + 1, keyCount - 1);
		return { first, second, sampledFrame - static_cast<float>(first) };
	}

	const aiScene* ImportAsset(const char* path, unsigned int flags)
	{
		AssetArchive& archive = AssetArchive::Instance();
		if (AssetArchive::IsPackedFbxPath(path))
		{
			if (archive.Exists(path))
			{
				const std::vector<uint8_t> bytes = archive.ReadFile(path);
				if (!bytes.empty() && bytes.size() <= std::numeric_limits<unsigned int>::max())
					return aiImportFileFromMemory(reinterpret_cast<const char*>(bytes.data()),
						static_cast<unsigned int>(bytes.size()), flags, "fbx");
				OutputDebugStringA("ERROR: FBX entry could not be read from GameAssets.pak\n");
				return nullptr;
			}
#ifndef _DEBUG
			OutputDebugStringA("ERROR: FBX entry missing from GameAssets.pak\n");
			return nullptr;
#endif
		}
		return aiImportFile(path, flags);
	}
}

void SkinmeshModel::Draw()
{
	if (aiScene_ == nullptr) return;
	if (vertexBuffer_ == nullptr) return;
	if (indexBuffer_ == nullptr) return;

	// トポロジー設定
	Renderer::GetDeviceContext()->IASetPrimitiveTopology(
		D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

	// マテリアル設定
	MATERIAL material;
	ZeroMemory(&material, sizeof(material));
	material.Diffuse = XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f); // 拡散反射
	material.Ambient = XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f); // 環境光
	material.TextureEnable = true;
	Renderer::SetMaterial(material);

	// 全てのメッシュを処理
	for (unsigned int m = 0; m < aiScene_->mNumMeshes; m++)
	{
		// メッシュを取得
		aiMesh* mesh = aiScene_->mMeshes[m];

		// 変数宣言
		aiString texture;  // 拡散反射テクスチャ   
		aiColor3D diffuse(1.0f, 1.0f, 1.0f); // 拡散反射色
		float opacity = 1.0f;     // 透明度

		// マテリアル取得
		aiMaterial* aimaterial = aiScene_->mMaterials[mesh->mMaterialIndex];
		aimaterial->GetTexture(aiTextureType_DIFFUSE, 0, &texture); // 拡散反射テクスチャ取得
		aimaterial->Get(AI_MATKEY_COLOR_DIFFUSE, diffuse);		    // 拡散反射色取得
		aimaterial->Get(AI_MATKEY_OPACITY, opacity);			    // 透明度取得

		if (texture == aiString(""))
		{
			// テクスチャがない場合は、テクスチャの使用を無効にする
			material.TextureEnable = false;
		}
		else
		{
			Renderer::GetDeviceContext()->PSSetShaderResources(0, 1, &texture_[texture.data]);
			material.TextureEnable = true;
		}

		// マテリアルに適用
		material.Diffuse = XMFLOAT4(diffuse.r, diffuse.g, diffuse.b, opacity);
		material.Ambient = material.Diffuse;
		Renderer::SetMaterial(material); // セット！

		UINT stride = sizeof(VERTEX_3D);
		UINT offset = 0;
		// 頂点情報をGPUに渡して、描画の準備。
		Renderer::GetDeviceContext()->IASetVertexBuffers(0, 1, &vertexBuffer_[m], &stride, &offset);
		// インデックスバッファの設定。
		Renderer::GetDeviceContext()->IASetIndexBuffer(indexBuffer_[m], DXGI_FORMAT_R32_UINT, 0);

		// 実際に描画。
		Renderer::GetDeviceContext()->DrawIndexed(mesh->mNumFaces * 3, 0, 0);
	}
}

void SkinmeshModel::DrawShadow()
{
	if (aiScene_ == nullptr || vertexBuffer_ == nullptr || indexBuffer_ == nullptr) return;

	auto* context = Renderer::GetDeviceContext();
	context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

	// SkinmeshModel は CPU Skinning 済みの動的頂点バッファを持つため、
	// 通常描画と同じ変形済み頂点を使えばアニメーション姿勢の影になる。
	for (unsigned int m = 0; m < aiScene_->mNumMeshes; ++m)
	{
		UINT stride = sizeof(VERTEX_3D);
		UINT offset = 0;
		context->IASetVertexBuffers(0, 1, &vertexBuffer_[m], &stride, &offset);
		context->IASetIndexBuffer(indexBuffer_[m], DXGI_FORMAT_R32_UINT, 0);
		context->DrawIndexed(aiScene_->mMeshes[m]->mNumFaces * 3, 0, 0);
	}
}

void SkinmeshModel::ReleaseModelResources()
{
	const unsigned int meshCount = aiScene_ != nullptr ? aiScene_->mNumMeshes : 0;

	if (vertexBuffer_ != nullptr)
	{
		for (unsigned int m = 0; m < meshCount; m++)
		{
			if (vertexBuffer_[m] != nullptr)
			{
				vertexBuffer_[m]->Release();
				vertexBuffer_[m] = nullptr;
			}
		}
		delete[] vertexBuffer_;
		vertexBuffer_ = nullptr;
	}

	if (indexBuffer_ != nullptr)
	{
		for (unsigned int m = 0; m < meshCount; m++)
		{
			if (indexBuffer_[m] != nullptr)
			{
				indexBuffer_[m]->Release();
				indexBuffer_[m] = nullptr;
			}
		}
		delete[] indexBuffer_;
		indexBuffer_ = nullptr;
	}

	if (deformVertex_ != nullptr)
	{
		delete[] deformVertex_;
		deformVertex_ = nullptr;
	}

	for (auto& pair : texture_)
	{
		if (pair.second != nullptr)
		{
			pair.second->Release();
			pair.second = nullptr;
		}
	}
	texture_.clear();
	bone_.clear();

	if (aiScene_ != nullptr)
	{
		aiReleaseImport(aiScene_);
		aiScene_ = nullptr;
	}
}

void SkinmeshModel::ReleaseAnimationResources()
{
	for (auto& pair : animation_)
	{
		if (pair.second != nullptr)
		{
			aiReleaseImport(pair.second);
		}
	}
	animation_.clear();
}

void SkinmeshModel::Load(const char* FileName)
{
	// 引数のパス名を保存
	const std::string modelPath(FileName);

	// モデルデータの読み込み。左手座標系に変換。
	const aiScene* newScene = ImportAsset(FileName, aiProcessPreset_TargetRealtime_MaxQuality | aiProcess_ConvertToLeftHanded);
	
	// デバッグ: 読み込み失敗時にファイル名を出力
	if (newScene == nullptr)
	{
#ifdef _DEBUG
		char debugMsg[512];
		sprintf_s(debugMsg, "ERROR: Failed to load model file: %s\n", FileName);
		OutputDebugStringA(debugMsg);
#endif
	}
	
	assert(newScene);
	if (newScene == nullptr)
	{
		return;
	}

	ReleaseModelResources();
	aiScene_ = newScene;

	// 頂点データ保存
	vertexBuffer_ = new ID3D11Buffer * [aiScene_->mNumMeshes]{};
	// インデックスバッファ保存
	indexBuffer_ = new ID3D11Buffer * [aiScene_->mNumMeshes]{};
	// 
	deformVertex_ = new std::vector<DEFORM_VERTEX>[aiScene_->mNumMeshes];

	// ボーンを再帰的に生成。
	CreateBone(aiScene_->mRootNode);


	// 全てのメッシュを処理
	for (unsigned int m = 0; m < aiScene_->mNumMeshes; m++)
	{
		// メッシュを取得
		aiMesh* mesh = aiScene_->mMeshes[m];

		{
			// メッシュの頂点数分の頂点データ配列を確保
			VERTEX_3D* vertex = new VERTEX_3D[mesh->mNumVertices];

			// 頂点データを設定
			for (unsigned int v = 0; v < mesh->mNumVertices; v++)
			{
				// 頂点の位置、法線、テクスチャ座標を設定
				vertex[v].Position = XMFLOAT3(mesh->mVertices[v].x, mesh->mVertices[v].y, mesh->mVertices[v].z);
				// 法線ベクトルを設定
				vertex[v].Normal = XMFLOAT3(mesh->mNormals[v].x, mesh->mNormals[v].y, mesh->mNormals[v].z);
				// テクスチャ座標を設定
				vertex[v].TexCoord = mesh->HasTextureCoords(0) ? XMFLOAT2(mesh->mTextureCoords[0][v].x, mesh->mTextureCoords[0][v].y) : XMFLOAT2(0, 0);
				// 拡散反射色を設定（デフォルトは白）
				vertex[v].Diffuse = XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f);
			}

			// 頂点バッファの設定			
			D3D11_BUFFER_DESC bd;
			ZeroMemory(&bd, sizeof(bd));
			// この頂点バッファはCPUから頻繁に書き換える用途で使う
			bd.Usage = D3D11_USAGE_DYNAMIC;
			// 頂点バッファのサイズを設定
			bd.ByteWidth = sizeof(VERTEX_3D) * mesh->mNumVertices;
			// 頂点バッファのバインドフラグを設定
			bd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
			// CPUから書き込み可能にするフラグを設定
			bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;

			// GPUに渡す用のデータを宣言
			D3D11_SUBRESOURCE_DATA sd;
			ZeroMemory(&sd, sizeof(sd));
			// CPUから書き込むデータを設定
			sd.pSysMem = vertex;

			// 頂点バッファを作成
			Renderer::GetDevice()->CreateBuffer(&bd, &sd,
				&vertexBuffer_[m]);
			// 頂点データの配列を解放
			delete[] vertex;
		}


		{
			// メッシュのインデックス数分のインデックスデータ配列を確保
			unsigned int* index = new unsigned int[mesh->mNumFaces * 3];

			// インデックスデータを設定
			for (unsigned int f = 0; f < mesh->mNumFaces; f++)
			{
				// 各フェイスのインデックスを取得
				const aiFace* face = &mesh->mFaces[f];

				// 三角形のインデックス数は3であることを確認
				assert(face->mNumIndices == 3);

				// インデックス配列にインデックスを設定
				index[f * 3 + 0] = face->mIndices[0];
				index[f * 3 + 1] = face->mIndices[1];
				index[f * 3 + 2] = face->mIndices[2];
			}

			// インデックスバッファの設定
			D3D11_BUFFER_DESC bd;
			ZeroMemory(&bd, sizeof(bd));
			// このインデックスバッファは頻繁に書き換えない用途で使う
			bd.Usage = D3D11_USAGE_DEFAULT;
			// インデックスバッファのサイズを設定
			bd.ByteWidth = sizeof(unsigned int) * mesh->mNumFaces * 3;
			// インデックスバッファのバインドフラグを設定
			bd.BindFlags = D3D11_BIND_INDEX_BUFFER;
			// CPUから書き込み可能にするフラグは設定しない
			bd.CPUAccessFlags = 0;

			// インデックスバッファのデータを設定
			D3D11_SUBRESOURCE_DATA sd;
			ZeroMemory(&sd, sizeof(sd));
			// CPUから書き込むデータを設定
			sd.pSysMem = index;

			// インデックスバッファを作成
			Renderer::GetDevice()->CreateBuffer(&bd, &sd, &indexBuffer_[m]);

			// インデックスデータの配列を解放
			delete[] index;
		}

		// 変数宣言
		aiString textureName;
		aiColor3D diffuse(1.0f, 1.0f, 1.0f);
		float opacity = 1.0f;

		// マテリアルから拡散反射テクスチャ、拡散反射色、透明度を取得
		aiMaterial* aimaterial = aiScene_->mMaterials[mesh->mMaterialIndex];
		aimaterial->GetTexture(aiTextureType_DIFFUSE, 0, &textureName);
		aimaterial->Get(AI_MATKEY_COLOR_DIFFUSE, diffuse);
		aimaterial->Get(AI_MATKEY_OPACITY, opacity);

		// テクスチャ数が0の時は、マテリアルから抽出する
		if (textureName != aiString("") && aiScene_->mNumTextures == 0)
		{
			ID3D11ShaderResourceView* texture = nullptr;
			char dir[MAX_PATH]{};
			strncpy_s(dir, FileName, _TRUNCATE);
			PathRemoveFileSpec(dir);

			const char* textureSuffix = strrchr(textureName.C_Str(), '\\');
			std::string texturePath = dir;
			if (textureSuffix == nullptr)
			{
				texturePath += "\\";
				texturePath += textureName.C_Str();
			}
			else
			{
				texturePath += textureSuffix;
			}

			TexMetadata metadata;
			ScratchImage image;
			wchar_t wc[MAX_PATH]{};

			// テクスチャ名をワイド文字列に変換
			mbstowcs(wc, texturePath.c_str(), _countof(wc) - 1);
			std::string str = texturePath;
			// テクスチャの拡張子をチェック
			if (str.find(".tga") != std::string::npos)
			{
				LoadFromTGAFile(wc, &metadata, image);
			}
			else
			{
				LoadFromWICFile(wc, WIC_FLAGS_NONE, &metadata, image);
			}
			// テクスチャをGPUに転送
			CreateShaderResourceView(Renderer::GetDevice(), image.GetImages(), image.GetImageCount(), metadata, &texture);
			// テクスチャが正しく読み込まれたか確認
			assert(texture);

			// テクスチャをマップに保存
			if (texture != nullptr)
			{
				auto textureIt = texture_.find(textureName.C_Str());
				if (textureIt != texture_.end() && textureIt->second != nullptr)
				{
					textureIt->second->Release();
				}
				texture_[textureName.C_Str()] = texture;
			}

		}

		//変形後頂点データ初期化
		for (unsigned int v = 0; v < mesh->mNumVertices; v++)
		{
			// 変形後頂点データを初期化
			DEFORM_VERTEX deformVertex;
			deformVertex.Position = mesh->mVertices[v];
			deformVertex.Normal = mesh->mNormals[v];
			deformVertex.BoneNum = 0;

			// 各頂点のボーン名とウェイトを初期化
			for (unsigned int b = 0; b < 4; b++)
			{
				// ボーン名とウェイトを初期化
				deformVertex.BoneName[b] = "";
				deformVertex.BoneWeight[b] = 0.0f;
			}

			// 変形後頂点データを保存
			deformVertex_[m].push_back(deformVertex);
		}


		//ボーンデータ初期化
		for (unsigned int b = 0; b < mesh->mNumBones; b++)
		{
			// ボーンを取得
			aiBone* bone = mesh->mBones[b];

			// ボーン名をマップに登録
			bone_[bone->mName.C_Str()].OffsetMatrix = bone->mOffsetMatrix;

			//変形後頂点にボーンデータ格納
			for (unsigned int w = 0; w < bone->mNumWeights; w++)
			{
				// ウェイトを取得
				aiVertexWeight weight = bone->mWeights[w];

				// ボーン名を取得
				int num = deformVertex_[m][weight.mVertexId].BoneNum;

				assert(num < 4); // ボーン数は最大4つまで
				deformVertex_[m][weight.mVertexId].BoneWeight[num] = weight.mWeight;
				deformVertex_[m][weight.mVertexId].BoneName[num] = bone->mName.C_Str();
				deformVertex_[m][weight.mVertexId].BoneNum++;

				// ボーン数が4を超えないようにチェック
				assert(deformVertex_[m][weight.mVertexId].BoneNum <= 4);
			}
		}
	}


	//テクスチャ読み込み
	for (unsigned int i = 0; i < aiScene_->mNumTextures; i++)
	{
		// テクスチャを取得
		aiTexture* aitexture = aiScene_->mTextures[i];

		ID3D11ShaderResourceView* texture = nullptr;

		// テクスチャ読み込み
		TexMetadata metadata;
		ScratchImage image;
		LoadFromWICMemory(reinterpret_cast<uint8_t*>(aitexture->pcData), static_cast<size_t>(aitexture->mWidth), WIC_FLAGS_NONE, &metadata, image);
		CreateShaderResourceView(Renderer::GetDevice(), image.GetImages(), image.GetImageCount(), metadata, &texture);
		assert(texture);

		// テクスチャリソースをマップに保存
		if (texture != nullptr)
		{
			auto textureIt = texture_.find(aitexture->mFilename.data);
			if (textureIt != texture_.end() && textureIt->second != nullptr)
			{
				textureIt->second->Release();
			}
			texture_[aitexture->mFilename.data] = texture;
		}
	}



}


// アニメーションデータ読み込み処理
void SkinmeshModel::LoadAnimation(const char* FileName, const char* Name)
{
	const aiScene* newAnimation = ImportAsset(FileName, aiProcess_ConvertToLeftHanded);

	// アニメーションデータの読み込みが成功したか確認
	assert(newAnimation);
	if (newAnimation == nullptr)
	{
		return;
	}

	auto animationIt = animation_.find(Name);
	if (animationIt != animation_.end())
	{
		if (animationIt->second != nullptr && animationIt->second != newAnimation)
		{
			aiReleaseImport(animationIt->second);
		}
		animationIt->second = newAnimation;
	}
	else
	{
		animation_[Name] = newAnimation;
	}
}

int SkinmeshModel::GetAnimationFrameCount(const char* Name) const
{
	auto it = animation_.find(Name);
	if (it == animation_.end() || !it->second || !it->second->HasAnimations())
		return 0;

	const aiAnimation* animation = it->second->mAnimations[0];
	int frameCount = 0;
	for (unsigned int channel = 0; channel < animation->mNumChannels; ++channel)
	{
		const aiNodeAnim* nodeAnim = animation->mChannels[channel];
		frameCount = std::max(frameCount, static_cast<int>(nodeAnim->mNumPositionKeys));
		frameCount = std::max(frameCount, static_cast<int>(nodeAnim->mNumRotationKeys));
	}
	return frameCount;
}

const aiMatrix4x4* SkinmeshModel::GetBoneModelMatrix(const char* name) const
{
	const auto bone = bone_.find(name);
	return bone == bone_.end() ? nullptr : &bone->second.SocketMatrix;
}

bool SkinmeshModel::GetBoneModelPosition(const char* Name, aiVector3D& Position) const
{
	const auto* socket = GetBoneModelMatrix(Name);
	if (!socket) return false;
	Position = aiVector3D(socket->a4, socket->b4, socket->c4);
	return true;
}

// ボーンを再帰的に生成する関数
void SkinmeshModel::CreateBone(aiNode* node)
{

	BONE bone;
	// ボーン名を設定
	bone_[node->mName.C_Str()] = bone;

	// 子ノードを再帰的に処理する
	for (unsigned int n = 0; n < node->mNumChildren; n++)
	{
		// 再帰的にボーンを生成
		CreateBone(node->mChildren[n]);
	}

}

void SkinmeshModel::Uninit()
{
	ReleaseModelResources();
	ReleaseAnimationResources();
}

// アニメーション更新処理
void SkinmeshModel::Update(const char* AnimationName1, float Frame1, const char* AnimationName2, float Frame2, float BlendRate, bool LoopAnimation1, bool LoopAnimation2)
{
	if (aiScene_ == nullptr || AnimationName1 == nullptr || AnimationName2 == nullptr) return;
	Frame1 = std::max(0.0f, Frame1);
	Frame2 = std::max(0.0f, Frame2);
	// アニメーション名が存在するか確認
	if (animation_.count(AnimationName1) == 0)
		return;
	if (animation_.count(AnimationName2) == 0)
		return;

	if (!animation_[AnimationName1]->HasAnimations())
		return;
	if (!animation_[AnimationName2]->HasAnimations())
		return;

	//アニメーションデータからボーンマトリクス算出
	aiAnimation* animation1 = animation_[AnimationName1]->mAnimations[0];
	aiAnimation* animation2 = animation_[AnimationName2]->mAnimations[0];


	// ボーンマトリクスを初期化
	for (auto pair : bone_)
	{
		// ボーン名を取得
		BONE* bone = &bone_[pair.first];

		// ボーン名に一致するアニメーションノードを検索する
		aiNodeAnim* nodeAnim1 = nullptr;
		// animation1のボーンアニメーションを取得
		for (unsigned int c = 0; c < animation1->mNumChannels; c++)
		{
			// ボーン名と一致するノードアニメーションを探す
			if (animation1->mChannels[c]->mNodeName == aiString(pair.first))
			{
				// 一致するノードアニメーションを見つけたら設定
				nodeAnim1 = animation1->mChannels[c];
				break;
			}
		}

		aiNodeAnim* nodeAnim2 = nullptr;
		// animation2のボーンアニメーションを取得
		for (unsigned int c = 0; c < animation2->mNumChannels; c++)
		{
			// ボーン名と一致するノードアニメーションを探す
			if (animation2->mChannels[c]->mNodeName == aiString(pair.first))
			{
				// 一致するノードアニメーションを見つけたら設定
				nodeAnim2 = animation2->mChannels[c];
				break;
			}
		}

		aiQuaternion rot1; // 回転
		aiVector3D pos1;   // 位置

		// ボーンアニメーションが存在する場合、回転と位置を取得
		if (nodeAnim1 && nodeAnim1->mNumRotationKeys > 0)
		{
			const auto sample = GetFrameSample(Frame1, nodeAnim1->mNumRotationKeys, LoopAnimation1);
			aiQuaternion::Interpolate(rot1, nodeAnim1->mRotationKeys[sample.first].mValue,
				nodeAnim1->mRotationKeys[sample.second].mValue, sample.fraction);
		}
		if (nodeAnim1 && nodeAnim1->mNumPositionKeys > 0)
		{
			const auto sample = GetFrameSample(Frame1, nodeAnim1->mNumPositionKeys, LoopAnimation1);
			pos1 = nodeAnim1->mPositionKeys[sample.first].mValue * (1.0f - sample.fraction)
				+ nodeAnim1->mPositionKeys[sample.second].mValue * sample.fraction;
		}

		aiQuaternion rot2; // 回転
		aiVector3D pos2;   // 位置

		// ボーンアニメーションが存在する場合、回転と位置を取得
		if (nodeAnim2 && nodeAnim2->mNumRotationKeys > 0)
		{
			const auto sample = GetFrameSample(Frame2, nodeAnim2->mNumRotationKeys, LoopAnimation2);
			aiQuaternion::Interpolate(rot2, nodeAnim2->mRotationKeys[sample.first].mValue,
				nodeAnim2->mRotationKeys[sample.second].mValue, sample.fraction);
		}
		if (nodeAnim2 && nodeAnim2->mNumPositionKeys > 0)
		{
			const auto sample = GetFrameSample(Frame2, nodeAnim2->mNumPositionKeys, LoopAnimation2);
			pos2 = nodeAnim2->mPositionKeys[sample.first].mValue * (1.0f - sample.fraction)
				+ nodeAnim2->mPositionKeys[sample.second].mValue * sample.fraction;
		}

		aiVector3D pos;
		pos = pos1 * (1.0f - BlendRate) + pos2 * BlendRate;//線形補間

		aiQuaternion rot;
		aiQuaternion::Interpolate(rot, rot1, rot2, BlendRate);//球面線形補間

		// ボーンのアニメーションマトリクスを設定
		bone->AnimationMatrix = aiMatrix4x4(aiVector3D(1.0f, 1.0f, 1.0f), rot, pos);
	}

	//再帰的にボーンマトリクスを更新
	aiMatrix4x4 rootMatrix = aiMatrix4x4(aiVector3D(1.0f, 1.0f, 1.0f), aiQuaternion((float)AI_MATH_PI, 0.0f, 0.0f), aiVector3D(0.0f, 0.0f, 0.0f));
	UpdateBoneMatrix(aiScene_->mRootNode, rootMatrix);

	//頂点変換（CPUスキニング）
	for (unsigned int m = 0; m < aiScene_->mNumMeshes; m++)
	{
		aiMesh* mesh = aiScene_->mMeshes[m];

		// GPUの頂点バッファをマッピングして、書き込み可能にする
		D3D11_MAPPED_SUBRESOURCE ms{};
		// 更新に失敗したメッシュは前回の頂点を使い、他のメッシュは更新する。
		if (!vertexBuffer_[m] || FAILED(Renderer::GetDeviceContext()->Map(vertexBuffer_[m], 0,
			D3D11_MAP_WRITE_DISCARD, 0, &ms)))
			continue;

		VERTEX_3D* vertex = static_cast<VERTEX_3D*>(ms.pData);

		for (unsigned int v = 0; v < mesh->mNumVertices; v++)
		{
			// この頂点のボーン情報を取得
			DEFORM_VERTEX* deformVertex = &deformVertex_[m][v];

			// この頂点に影響する最大4本のボーンの変形行列を取得
			aiMatrix4x4 matrix[4];
			aiMatrix4x4 outMatrix; // ボーンウェイトに応じて合成される最終変形行列

			matrix[0] = bone_[deformVertex->BoneName[0]].Matrix;
			matrix[1] = bone_[deformVertex->BoneName[1]].Matrix;
			matrix[2] = bone_[deformVertex->BoneName[2]].Matrix;
			matrix[3] = bone_[deformVertex->BoneName[3]].Matrix;

			{
				outMatrix.a1 = matrix[0].a1 * deformVertex->BoneWeight[0]
					+ matrix[1].a1 * deformVertex->BoneWeight[1]
					+ matrix[2].a1 * deformVertex->BoneWeight[2]
					+ matrix[3].a1 * deformVertex->BoneWeight[3];

				outMatrix.a2 = matrix[0].a2 * deformVertex->BoneWeight[0]
					+ matrix[1].a2 * deformVertex->BoneWeight[1]
					+ matrix[2].a2 * deformVertex->BoneWeight[2]
					+ matrix[3].a2 * deformVertex->BoneWeight[3];

				outMatrix.a3 = matrix[0].a3 * deformVertex->BoneWeight[0]
					+ matrix[1].a3 * deformVertex->BoneWeight[1]
					+ matrix[2].a3 * deformVertex->BoneWeight[2]
					+ matrix[3].a3 * deformVertex->BoneWeight[3];

				outMatrix.a4 = matrix[0].a4 * deformVertex->BoneWeight[0]
					+ matrix[1].a4 * deformVertex->BoneWeight[1]
					+ matrix[2].a4 * deformVertex->BoneWeight[2]
					+ matrix[3].a4 * deformVertex->BoneWeight[3];



				outMatrix.b1 = matrix[0].b1 * deformVertex->BoneWeight[0]
					+ matrix[1].b1 * deformVertex->BoneWeight[1]
					+ matrix[2].b1 * deformVertex->BoneWeight[2]
					+ matrix[3].b1 * deformVertex->BoneWeight[3];

				outMatrix.b2 = matrix[0].b2 * deformVertex->BoneWeight[0]
					+ matrix[1].b2 * deformVertex->BoneWeight[1]
					+ matrix[2].b2 * deformVertex->BoneWeight[2]
					+ matrix[3].b2 * deformVertex->BoneWeight[3];

				outMatrix.b3 = matrix[0].b3 * deformVertex->BoneWeight[0]
					+ matrix[1].b3 * deformVertex->BoneWeight[1]
					+ matrix[2].b3 * deformVertex->BoneWeight[2]
					+ matrix[3].b3 * deformVertex->BoneWeight[3];

				outMatrix.b4 = matrix[0].b4 * deformVertex->BoneWeight[0]
					+ matrix[1].b4 * deformVertex->BoneWeight[1]
					+ matrix[2].b4 * deformVertex->BoneWeight[2]
					+ matrix[3].b4 * deformVertex->BoneWeight[3];



				outMatrix.c1 = matrix[0].c1 * deformVertex->BoneWeight[0]
					+ matrix[1].c1 * deformVertex->BoneWeight[1]
					+ matrix[2].c1 * deformVertex->BoneWeight[2]
					+ matrix[3].c1 * deformVertex->BoneWeight[3];

				outMatrix.c2 = matrix[0].c2 * deformVertex->BoneWeight[0]
					+ matrix[1].c2 * deformVertex->BoneWeight[1]
					+ matrix[2].c2 * deformVertex->BoneWeight[2]
					+ matrix[3].c2 * deformVertex->BoneWeight[3];

				outMatrix.c3 = matrix[0].c3 * deformVertex->BoneWeight[0]
					+ matrix[1].c3 * deformVertex->BoneWeight[1]
					+ matrix[2].c3 * deformVertex->BoneWeight[2]
					+ matrix[3].c3 * deformVertex->BoneWeight[3];

				outMatrix.c4 = matrix[0].c4 * deformVertex->BoneWeight[0]
					+ matrix[1].c4 * deformVertex->BoneWeight[1]
					+ matrix[2].c4 * deformVertex->BoneWeight[2]
					+ matrix[3].c4 * deformVertex->BoneWeight[3];



				outMatrix.d1 = matrix[0].d1 * deformVertex->BoneWeight[0]
					+ matrix[1].d1 * deformVertex->BoneWeight[1]
					+ matrix[2].d1 * deformVertex->BoneWeight[2]
					+ matrix[3].d1 * deformVertex->BoneWeight[3];

				outMatrix.d2 = matrix[0].d2 * deformVertex->BoneWeight[0]
					+ matrix[1].d2 * deformVertex->BoneWeight[1]
					+ matrix[2].d2 * deformVertex->BoneWeight[2]
					+ matrix[3].d2 * deformVertex->BoneWeight[3];

				outMatrix.d3 = matrix[0].d3 * deformVertex->BoneWeight[0]
					+ matrix[1].d3 * deformVertex->BoneWeight[1]
					+ matrix[2].d3 * deformVertex->BoneWeight[2]
					+ matrix[3].d3 * deformVertex->BoneWeight[3];

				outMatrix.d4 = matrix[0].d4 * deformVertex->BoneWeight[0]
					+ matrix[1].d4 * deformVertex->BoneWeight[1]
					+ matrix[2].d4 * deformVertex->BoneWeight[2]
					+ matrix[3].d4 * deformVertex->BoneWeight[3];

			}

			// 元のローカル頂点位置を取得
			deformVertex->Position = mesh->mVertices[v];
			// 合成行列で頂点座標を変形
			deformVertex->Position *= outMatrix;

			//法線変換用に移動成分を削除
			outMatrix.a4 = 0.0f;
			outMatrix.b4 = 0.0f;
			outMatrix.c4 = 0.0f;

			deformVertex->Normal = mesh->mNormals[v];
			deformVertex->Normal *= outMatrix;

			//頂点バッファへ書き込み
			vertex[v].Position.x = deformVertex->Position.x;
			vertex[v].Position.y = deformVertex->Position.y;
			vertex[v].Position.z = deformVertex->Position.z;

			vertex[v].Normal.x = deformVertex->Normal.x;
			vertex[v].Normal.y = deformVertex->Normal.y;
			vertex[v].Normal.z = deformVertex->Normal.z;

			vertex[v].TexCoord = mesh->HasTextureCoords(0) ? XMFLOAT2(mesh->mTextureCoords[0][v].x, mesh->mTextureCoords[0][v].y) : XMFLOAT2(0, 0);

			vertex[v].Diffuse = XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f);
		}
		// 書き込んだ頂点バッファのロックを解除する。
		Renderer::GetDeviceContext()->Unmap(vertexBuffer_[m], 0);
	}
}

// ボーンマトリクスを再帰的に更新する関数
void SkinmeshModel::UpdateBoneMatrix(aiNode* node, aiMatrix4x4 matrix)
{
	// 現在のnode名からボーンを取得
	BONE* bone = &bone_[node->mName.C_Str()];

	//マトリクスの乗算順番に注意
	aiMatrix4x4 worldMatrix;

	// 親ボーンから渡されたワールド行列
	worldMatrix *= matrix;
	// 自身のアニメーション変形行列を乗算
	worldMatrix *= bone->AnimationMatrix;
	// アタッチメント用に、頂点変形オフセット適用前の行列を保存する
	bone->SocketMatrix = worldMatrix;


	// 最終的なボーン行列 = ワールド行列 × オフセット行列
	// オフセット行列（逆バインド行列）：メッシュ空間からバインド姿勢のボーンローカル空間へ変換する
	bone->Matrix = worldMatrix;
	bone->Matrix *= bone->OffsetMatrix;

	// 子ノード（子ボーン）に対して再帰的に更新
	for (unsigned int n = 0; n < node->mNumChildren; n++)
	{
		UpdateBoneMatrix(node->mChildren[n], worldMatrix);
	}
}

