
#define _CRT_SECURE_NO_WARNINGS
#include <stdio.h>
#include <shlwapi.h>
namespace
{
	bool ReadFaceToken(FILE* file, char* token)
	{
		int c;
		do { c = fgetc(file); } while (c == ' ' || c == '\t');
		if (c == '#')
		{
			while (c != '\n' && c != EOF) c = fgetc(file);
			return false;
		}
		if (c == '\n' || c == '\r' || c == EOF) return false;
		ungetc(c, file);
		return fscanf(file, "%255s", token) == 1;
	}
}
#pragma comment(lib, "shlwapi.lib")
#include "ModelResourceManager.h"
std::unordered_map<std::string, MODEL*> ModelResourceManager::_modelPool;

void ModelResourceManager::Preload(const char* FileName)
{
	LoadModel(FileName);
}

void ModelResourceManager::UnloadAll()
{
	for (std::pair<const std::string, MODEL*> pair : _modelPool)
	{
		MODEL* model = pair.second;
		if (model == nullptr)
		{
			continue;
		}

		if (model->VertexBuffer != nullptr)
		{
			model->VertexBuffer->Release();
			model->VertexBuffer = nullptr;
		}

		if (model->IndexBuffer != nullptr)
		{
			model->IndexBuffer->Release();
			model->IndexBuffer = nullptr;
		}

		if (model->SubsetArray != nullptr)
		{
			for (unsigned int i = 0; i < model->SubsetNum; i++)
			{
				if (model->SubsetArray[i].Material.Texture != nullptr)
				{
					model->SubsetArray[i].Material.Texture->Release();
					model->SubsetArray[i].Material.Texture = nullptr;
				}
			}

			delete[] model->SubsetArray;
			model->SubsetArray = nullptr;
			model->SubsetNum = 0;
		}

		delete model;
	}

	_modelPool.clear();
}

// モデルの読み込み
const MODEL* ModelResourceManager::LoadModel(const char* FileName)
{
	if (FileName == nullptr || FileName[0] == '\0') return nullptr;
	// 既に読み込まれているならその情報を使いまわす
	if (_modelPool.count(FileName) > 0)
	{
		return _modelPool[FileName];
	}

	MODEL* modelData = new MODEL{};

	MODEL_OBJ modelObj{};
	LoadObj(FileName, &modelObj);
	if (modelObj.VertexNum == 0 || modelObj.IndexNum == 0)
	{
		delete[] modelObj.VertexArray;
		delete[] modelObj.IndexArray;
		delete[] modelObj.SubsetArray;
		delete modelData;
		return nullptr;
	}

	// 頂点バッファ生成
	{
		D3D11_BUFFER_DESC bd;
		ZeroMemory(&bd, sizeof(bd));
		bd.Usage = D3D11_USAGE_DEFAULT;
		bd.ByteWidth = sizeof(VERTEX_3D) * modelObj.VertexNum;
		bd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
		bd.CPUAccessFlags = 0;

		D3D11_SUBRESOURCE_DATA sd;
		ZeroMemory(&sd, sizeof(sd));
		sd.pSysMem = modelObj.VertexArray;

		Renderer::GetDevice()->CreateBuffer(&bd, &sd, &modelData->VertexBuffer);
	}

	// インデックスバッファ生成
	{
		D3D11_BUFFER_DESC bd;
		ZeroMemory(&bd, sizeof(bd));
		bd.Usage = D3D11_USAGE_DEFAULT;
		bd.ByteWidth = sizeof(unsigned int) * modelObj.IndexNum;
		bd.BindFlags = D3D11_BIND_INDEX_BUFFER;
		bd.CPUAccessFlags = 0;

		D3D11_SUBRESOURCE_DATA sd;
		ZeroMemory(&sd, sizeof(sd));
		sd.pSysMem = modelObj.IndexArray;

		Renderer::GetDevice()->CreateBuffer(&bd, &sd, &modelData->IndexBuffer);
	}

	// サブセット設定
	{
		modelData->SubsetArray = new SUBSET[modelObj.SubsetNum];
		modelData->SubsetNum = modelObj.SubsetNum;

		for (unsigned int i = 0; i < modelObj.SubsetNum; i++)
		{
			modelData->SubsetArray[i].StartIndex = modelObj.SubsetArray[i].StartIndex;
			modelData->SubsetArray[i].IndexNum = modelObj.SubsetArray[i].IndexNum;

			modelData->SubsetArray[i].Material.Material = modelObj.SubsetArray[i].Material.Material;

			modelData->SubsetArray[i].Material.Texture = nullptr;

			// テクスチャ読み込み
			TexMetadata metadata;
			ScratchImage image;
			wchar_t wc[256]{};
			mbstowcs(wc, modelObj.SubsetArray[i].Material.TextureName, _countof(wc) - 1);
			LoadFromWICFile(wc, WIC_FLAGS_NONE, &metadata, image);
			CreateShaderResourceView(Renderer::GetDevice(), image.GetImages(), image.GetImageCount(), metadata, &modelData->SubsetArray[i].Material.Texture);

			if (modelData->SubsetArray[i].Material.Texture)
				modelData->SubsetArray[i].Material.Material.TextureEnable = true;
			else
				modelData->SubsetArray[i].Material.Material.TextureEnable = false;
		}
	}

	delete[] modelObj.VertexArray;
	delete[] modelObj.IndexArray;
	delete[] modelObj.SubsetArray;
	// 読み込んだものはキャッシュしておく
	_modelPool[FileName] = modelData;
	return modelData;
}

// モデル読込
void ModelResourceManager::LoadObj(const char* FileName, MODEL_OBJ* ModelObj)
{
	if (ModelObj == nullptr) return;
	*ModelObj = {};
	if (FileName == nullptr || FileName[0] == '\0') return;
	char dir[MAX_PATH]{};
	strncpy_s(dir, FileName, _TRUNCATE);
	PathRemoveFileSpec(dir);

	XMFLOAT3* positionArray;
	XMFLOAT3* normalArray;
	XMFLOAT2* texcoordArray;

	unsigned int	positionNum = 0;
	unsigned int	normalNum = 0;
	unsigned int	texcoordNum = 0;
	unsigned int	vertexNum = 0;
	unsigned int	indexNum = 0;
	unsigned int	in = 0;
	unsigned int	subsetNum = 0;

	MODEL_MATERIAL* materialArray = nullptr;
	unsigned int	materialNum = 0;

	char str[256];

	FILE* file;
	file = fopen(FileName, "rt");
	if (file == nullptr)
	{
		OutputDebugStringA("Model or material file could not be opened.\n");
		return;
	}

	//要素数カウント
	while (true)
	{
		fscanf(file, "%255s", str);

		if (feof(file) != 0)
			break;

		if (strcmp(str, "v") == 0)
		{
			positionNum++;
		}
		else if (strcmp(str, "vn") == 0)
		{
			normalNum++;
		}
		else if (strcmp(str, "vt") == 0)
		{
			texcoordNum++;
		}
		else if (strcmp(str, "usemtl") == 0)
		{
			subsetNum++;
		}
		else if (strcmp(str, "f") == 0)
		{
			in = 0;

			while (ReadFaceToken(file, str))
			{
				vertexNum++;
				in++;
			}
			if (in < 3)
			{
				fclose(file);
				OutputDebugStringA("OBJ faces need at least three vertices.\n");
				return;
			}

			//四角は三角に分割
			if (in == 4)
				in = 6;

			indexNum += in;
		}
	}

	//メモリ確保
	positionArray = new XMFLOAT3[positionNum];
	normalArray = new XMFLOAT3[normalNum];
	texcoordArray = new XMFLOAT2[texcoordNum];

	ModelObj->VertexArray = new VERTEX_3D[vertexNum]{};
	ModelObj->VertexNum = vertexNum;

	ModelObj->IndexArray = new unsigned int[indexNum];
	ModelObj->IndexNum = indexNum;

	ModelObj->SubsetArray = new SUBSET[subsetNum];
	ModelObj->SubsetNum = subsetNum;

	// 初期化（mtlが無い/不完全でも真っ黒にならないように）
	for (unsigned int i = 0; i < subsetNum; ++i)
	{
		ZeroMemory(&ModelObj->SubsetArray[i], sizeof(SUBSET));
		ModelObj->SubsetArray[i].Material.Material.Ambient = XMFLOAT4(1, 1, 1, 1);
		ModelObj->SubsetArray[i].Material.Material.Diffuse = XMFLOAT4(1, 1, 1, 1);
		ModelObj->SubsetArray[i].Material.Material.Specular = XMFLOAT4(0, 0, 0, 1);
		ModelObj->SubsetArray[i].Material.Material.Emission = XMFLOAT4(0, 0, 0, 0);
		ModelObj->SubsetArray[i].Material.Material.Shininess = 0.0f;
		ModelObj->SubsetArray[i].Material.Material.TextureEnable = false;
		ModelObj->SubsetArray[i].Material.Texture = nullptr;
		ModelObj->SubsetArray[i].Material.TextureName[0] = '\0';
	}

	//要素読込
	XMFLOAT3* position = positionArray;
	XMFLOAT3* normal = normalArray;
	XMFLOAT2* texcoord = texcoordArray;

	unsigned int vc = 0;
	unsigned int ic = 0;
	unsigned int sc = 0;
	bool valid = true;

	fseek(file, 0, SEEK_SET);

	while (valid)
	{
		fscanf(file, "%255s", str);

		if (feof(file) != 0)
			break;

		if (strcmp(str, "mtllib") == 0)
		{
			//マテリアルファイル
			fscanf(file, "%255s", str);

			char path[256]{};
			strncpy_s(path, dir, _TRUNCATE);
			strncat_s(path, "\\", _TRUNCATE);
			strncat_s(path, str, _TRUNCATE);

			delete[] materialArray;
			LoadMaterial(path, &materialArray, &materialNum);
		}
		else if (strcmp(str, "o") == 0)
		{
			//オブジェクト名
			fscanf(file, "%255s", str);
		}
		else if (strcmp(str, "v") == 0)
		{
			//頂点座標
			fscanf(file, "%f", &position->x);
			fscanf(file, "%f", &position->y);
			fscanf(file, "%f", &position->z);
			position++;
		}
		else if (strcmp(str, "vn") == 0)
		{
			//法線
			fscanf(file, "%f", &normal->x);
			fscanf(file, "%f", &normal->y);
			fscanf(file, "%f", &normal->z);
			normal++;
		}
		else if (strcmp(str, "vt") == 0)
		{
			//テクスチャ座標
			fscanf(file, "%f", &texcoord->x);
			fscanf(file, "%f", &texcoord->y);
			texcoord->x = 1.0f - texcoord->x;
			texcoord->y = 1.0f - texcoord->y;
			texcoord++;
		}
		else if (strcmp(str, "usemtl") == 0)
		{
			//マテリアル
			fscanf(file, "%255s", str);

			if (sc != 0)
				ModelObj->SubsetArray[sc - 1].IndexNum = ic - ModelObj->SubsetArray[sc - 1].StartIndex;

			ModelObj->SubsetArray[sc].StartIndex = ic;


			for (unsigned int i = 0; i < materialNum; i++)
			{
				if (strcmp(str, materialArray[i].Name) == 0)
				{
					ModelObj->SubsetArray[sc].Material.Material = materialArray[i].Material;
					strncpy_s(ModelObj->SubsetArray[sc].Material.TextureName, materialArray[i].TextureName, _TRUNCATE);
					strncpy_s(ModelObj->SubsetArray[sc].Material.Name, materialArray[i].Name, _TRUNCATE);

					break;
				}
			}

			sc++;
		}
		else if (strcmp(str, "f") == 0)
		{
			//面
			in = 0;

			while (ReadFaceToken(file, str))
			{

				int positionIndex = 0, texcoordIndex = 0, normalIndex = 0;
				const bool hasUv = strstr(str, "//") == nullptr;
				const int fields = hasUv ? sscanf(str, "%d/%d/%d", &positionIndex, &texcoordIndex, &normalIndex)
					: sscanf(str, "%d//%d", &positionIndex, &normalIndex);
				if (fields != (hasUv ? 3 : 2) || positionIndex <= 0 || positionIndex > static_cast<int>(positionNum)
					|| normalIndex <= 0 || normalIndex > static_cast<int>(normalNum)
					|| (hasUv && (texcoordIndex <= 0 || texcoordIndex > static_cast<int>(texcoordNum))))
				{
					valid = false;
					break;
				}
				ModelObj->VertexArray[vc].Position = positionArray[positionIndex - 1];
				if (hasUv) ModelObj->VertexArray[vc].TexCoord = texcoordArray[texcoordIndex - 1];
				ModelObj->VertexArray[vc].Normal = normalArray[normalIndex - 1];

				ModelObj->VertexArray[vc].Diffuse = XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f);

				ModelObj->IndexArray[ic] = vc;
				ic++;
				vc++;

				in++;
			}

			//四角は三角に分割
			if (in == 4)
			{
				ModelObj->IndexArray[ic] = vc - 4;
				ic++;
				ModelObj->IndexArray[ic] = vc - 2;
				ic++;
			}
		}
	}

	if (sc != 0)
		ModelObj->SubsetArray[sc - 1].IndexNum = ic - ModelObj->SubsetArray[sc - 1].StartIndex;

	fclose(file);

	delete[] positionArray;
	delete[] normalArray;
	delete[] texcoordArray;
	delete[] materialArray;
	if (!valid)
	{
		delete[] ModelObj->VertexArray;
		delete[] ModelObj->IndexArray;
		delete[] ModelObj->SubsetArray;
		*ModelObj = {};
		OutputDebugStringA("OBJ face indices or format are invalid.\n");
	}
}




//マテリアル読み込み
void ModelResourceManager::LoadMaterial(const char* FileName, MODEL_MATERIAL** MaterialArray, unsigned int* MaterialNum)
{
	if (MaterialArray == nullptr || MaterialNum == nullptr) return;
	*MaterialArray = nullptr;
	*MaterialNum = 0;
	if (FileName == nullptr) return;
	char dir[MAX_PATH]{};
	strncpy_s(dir, FileName, _TRUNCATE);
	PathRemoveFileSpec(dir);

	char str[256];

	FILE* file;
	file = fopen(FileName, "rt");
	if (file == nullptr)
	{
		OutputDebugStringA("Model or material file could not be opened.\n");
		return;
	}

	MODEL_MATERIAL* materialArray;
	unsigned int materialNum = 0;

	//要素数カウント
	while (true)
	{
		fscanf(file, "%255s", str);

		if (feof(file) != 0)
			break;


		if (strcmp(str, "newmtl") == 0)
		{
			materialNum++;
		}
	}

	//メモリ確保
	materialArray = new MODEL_MATERIAL[materialNum];


	//要素読込
	int mc = -1;

	fseek(file, 0, SEEK_SET);

	while (true)
	{
		fscanf(file, "%255s", str);

		if (feof(file) != 0)
			break;

		if (strcmp(str, "newmtl") == 0)
		{
			//マテリアル名
			mc++;
			fscanf(file, "%255s", materialArray[mc].Name);
			materialArray[mc].TextureName[0] = '\0';
			materialArray[mc].Texture = nullptr;

			// デフォルト（mtlが不完全でも真っ黒にならない）
			materialArray[mc].Material.Ambient = XMFLOAT4(1, 1, 1, 1);
			materialArray[mc].Material.Diffuse = XMFLOAT4(1, 1, 1, 1);
			materialArray[mc].Material.Specular = XMFLOAT4(0, 0, 0, 1);
			materialArray[mc].Material.Emission = XMFLOAT4(0, 0, 0, 0);
			materialArray[mc].Material.Shininess = 0.0f;
			materialArray[mc].Material.TextureEnable = false;

			materialArray[mc].Material.Emission.x = 0.0f;
			materialArray[mc].Material.Emission.y = 0.0f;
			materialArray[mc].Material.Emission.z = 0.0f;
			materialArray[mc].Material.Emission.w = 0.0f;
		}
		else if (mc < 0) continue;
		else if (strcmp(str, "Ka") == 0)
		{
			//アンビエント
			fscanf(file, "%f", &materialArray[mc].Material.Ambient.x);
			fscanf(file, "%f", &materialArray[mc].Material.Ambient.y);
			fscanf(file, "%f", &materialArray[mc].Material.Ambient.z);
			materialArray[mc].Material.Ambient.w = 1.0f;
		}
		else if (strcmp(str, "Kd") == 0)
		{
			//ディフューズ
			fscanf(file, "%f", &materialArray[mc].Material.Diffuse.x);
			fscanf(file, "%f", &materialArray[mc].Material.Diffuse.y);
			fscanf(file, "%f", &materialArray[mc].Material.Diffuse.z);
			materialArray[mc].Material.Diffuse.w = 1.0f;
		}
		else if (strcmp(str, "Ks") == 0)
		{
			//スペキュラ
			fscanf(file, "%f", &materialArray[mc].Material.Specular.x);
			fscanf(file, "%f", &materialArray[mc].Material.Specular.y);
			fscanf(file, "%f", &materialArray[mc].Material.Specular.z);
			materialArray[mc].Material.Specular.w = 1.0f;
		}
		else if (strcmp(str, "Ns") == 0)
		{
			//スペキュラ強度
			fscanf(file, "%f", &materialArray[mc].Material.Shininess);
		}
		else if (strcmp(str, "d") == 0)
		{
			//アルファ
			fscanf(file, "%f", &materialArray[mc].Material.Diffuse.w);
		}
		else if (strcmp(str, "map_Kd") == 0)
		{
			//テクスチャ
			fscanf(file, "%255s", str);

			char path[256]{};
			strncpy_s(path, dir, _TRUNCATE);
			strncat_s(path, "\\", _TRUNCATE);
			strncat_s(path, str, _TRUNCATE);

			strncpy_s(materialArray[mc].TextureName, path, _TRUNCATE);
		}
	}

	fclose(file);

	*MaterialArray = materialArray;
	*MaterialNum = materialNum;
}
