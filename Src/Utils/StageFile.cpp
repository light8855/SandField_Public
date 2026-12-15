#include "StageFile.h"
#include "../Core/Scene.h"
#include "../GameObjects/StageProp.h"
#include <cmath>
#include <fstream>
#include <stdexcept>
#include "json.hpp"

namespace
{
	float ReadNumber(const nlohmann::json& object, const char* key, float fallback)
	{
		if (!object.contains(key)) return fallback;
		if (!object[key].is_number()) throw std::runtime_error("Stage field must be numeric");
		const float value = object[key].get<float>();
		if (!std::isfinite(value)) throw std::runtime_error("Stage field must be finite");
		return value;
	}

	XMFLOAT3 ReadVector(const nlohmann::json& value, float fallback)
	{
		if (!value.is_object()) throw std::runtime_error("Stage vector must be an object");
		return { ReadNumber(value, "x", fallback), ReadNumber(value, "y", fallback), ReadNumber(value, "z", fallback) };
	}
}

bool StageFile::ReadStageProps(const char* path, std::vector<PropData>& output)
{
	if (path == nullptr || path[0] == '\0') return false;
	const std::string pathStr(path);
	if (pathStr.size() < 5 || pathStr.substr(pathStr.size() - 5) != ".json") return false;
	std::ifstream input(path);
	if (!input.is_open()) return false;

	try
	{
		nlohmann::json array;
		input >> array;
		if (!array.is_array()) return false;
		std::vector<PropData> parsed;
		for (const auto& row : array)
		{
			// 旧 prefabId の行を読み飛ばす既存仕様を維持する。
			if (!row.is_object() || !row.contains("modelPath") || !row["modelPath"].is_string() || row["modelPath"].get<std::string>().empty())
			{
				OutputDebugStringA("Stage prop skipped: modelPath is required.\n");
				continue;
			}
			PropData data;
			data.modelPath = row["modelPath"].get<std::string>();
			if (row.contains("position")) data.position = ReadVector(row["position"], 0.0f);
			data.rotationYDeg = ReadNumber(row, "rotationY_deg", 0.0f);
			if (row.contains("scale")) data.scale = ReadVector(row["scale"], 1.0f);
			if (row.contains("collider"))
			{
				const auto& collider = row["collider"];
				if (!collider.is_object()) throw std::runtime_error("Stage collider must be an object");
				if (collider.contains("halfSize")) data.halfSize = ReadVector(collider["halfSize"], 0.5f);
				if (collider.contains("offset")) data.offset = ReadVector(collider["offset"], 0.0f);
				if (data.halfSize && (data.halfSize->x < 0 || data.halfSize->y < 0 || data.halfSize->z < 0))
					throw std::runtime_error("Stage halfSize must be nonnegative");
			}
			parsed.push_back(std::move(data));
		}
		output = std::move(parsed);
		return true;
	}
	catch (const std::exception& error)
	{
		OutputDebugStringA(("Stage load failed: " + pathStr + ": " + error.what() + "\n").c_str());
		return false;
	}
}

StageProp* StageFile::CreateStageProp(Scene* scene, const PropData& data)
{
	if (scene == nullptr) return nullptr;
	StageProp* prop = scene->AddGameObject<StageProp>();
	prop->SetModelPath(data.modelPath.c_str());
	prop->SetPosition(data.position);
	prop->SetRotation({ 0.0f, XMConvertToRadians(data.rotationYDeg), 0.0f });
	prop->SetScale(data.scale);
	if (data.halfSize) prop->SetColliderHalfSize(*data.halfSize);
	if (data.offset) prop->SetColliderCenterOffset(*data.offset);
	return prop;
}

bool StageFile::LoadStageProps(Scene* scene, const char* path)
{
	if (scene == nullptr) return false;
	std::vector<PropData> data;
	if (!ReadStageProps(path, data)) return false;
	for (const auto& prop : data) CreateStageProp(scene, prop);
	return true;
}
