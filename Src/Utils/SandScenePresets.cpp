#include "SandScenePresets.h"

#if defined(_DEBUG) || defined(SAND_FORMAL_RENDERING)
#include "SandPresetJson.h"
#include "../Rendering/SandField.h"
#include <cmath>
#include <stdexcept>

namespace SandScenePresets
{
	namespace
	{
		using Json = nlohmann::json;
		using SandMaterialPresets::DecodeMaterial;
		using SandMaterialPresets::EncodeMaterial;
		constexpr std::array names{ "Global", "Terrain", "Footprints", "Environment", "GroundDust" };
		constexpr std::array interpolation{ "Triangles", "Bilinear", "MonotoneBicubic" };

		template<bool Read>
		class Fields
		{
		public:
			explicit Fields(Json& data) : data_(data)
			{
				if constexpr (Read)
					if (!data_.is_object()) throw std::runtime_error("Expected a settings object.");
			}

			void Flag(const char* key, bool& value)
			{
				if constexpr (Read) value = data_.at(key).get<bool>();
				else data_[key] = value;
			}

			void Number(const char* key, float& value, float low, float high)
			{
				if constexpr (Read)
				{
					const auto& node = data_.at(key);
					if (!node.is_number()) Fail(key);
					const auto number = node.get<float>();
					if (!std::isfinite(number) || number < low || number > high) Fail(key);
					value = static_cast<float>(number);
				}
				else data_[key] = value;
			}

			void Integer(const char* key, int& value, int low, int high)
			{
				if constexpr (Read)
				{
					const auto& node = data_.at(key);
					if (!node.is_number_integer()) Fail(key);
					const auto number = node.get<double>();
					if (number < low || number > high) Fail(key);
					value = static_cast<int>(number);
				}
				else data_[key] = value;
			}

			template<class E, size_t N>
			void Choice(const char* key, E& value, const std::array<const char*, N>& choices)
			{
				if constexpr (Read)
				{
					const auto name = data_.at(key).get<std::string>();
					const auto it = std::find(choices.begin(), choices.end(), name);
					if (it == choices.end()) Fail(key);
					value = static_cast<E>(it - choices.begin());
				}
				else data_[key] = choices.at(static_cast<size_t>(value));
			}

			static void Fail(const char* key)
			{
				throw std::runtime_error(std::string("Invalid setting: ") + key);
			}

		private:
			Json& data_;
		};

		template<bool Read>
		Json& Group(Json& parent, const char* key)
		{
			if constexpr (Read) return parent.at(key);
			return parent[key];
		}

		template<bool Read>
		void Sole(Json& data, SandFootprints::SoleProfile& p)
		{
			Fields<Read> f(data);
			f.Number("width", p.width, .05f, .45f);
			f.Number("length", p.length, .10f, .65f);
			f.Number("thickness", p.thickness, .005f, .08f);
			f.Number("enter", p.enter, .005f, .065f);
			f.Number("exit", p.exit, p.enter, .10f);
			f.Number("offsetRight", p.offset.x, -.12f, .12f);
			f.Number("offsetUp", p.offset.y, -.12f, .12f);
			f.Number("offsetForward", p.offset.z, -.12f, .12f);
			const float maxRotation = XMConvertToRadians(30.f);
			f.Number("rotationRightRadians", p.rotation.x, -maxRotation, maxRotation);
			f.Number("rotationUpRadians", p.rotation.y, -maxRotation, maxRotation);
			f.Number("rotationForwardRadians", p.rotation.z, -maxRotation, maxRotation);
		}

		template<bool Read>
		void Footprints(Json& data, SandFootprints::Settings& s)
		{
			Fields<Read> f(data);
			f.Flag("enabled", s.enabled);
			f.Flag("playerEnabled", s.actors[0]);
			f.Flag("monkeyEnabled", s.actors[1]);
			f.Integer("maximum", s.maximum, 16, SandFootprints::MaxMarks);
			f.Number("lifetime", s.lifetime, 2.f, 40.f);
			f.Number("fade", s.fade, .15f, 15.f);
			f.Choice("rendering", s.rendering, std::array{ "IndividualStamps", "DeformationMap" });
			f.Choice("method", s.method, std::array{ "Points", "SoleOBB" });
			f.Choice("shape", s.shape, std::array{ "Baseline", "SimpleFoot", "DetailedFoot" });
			f.Choice("sliding", s.sliding, std::array{ "Baseline", "ContinuousTrace" });
			f.Number("traceSpacing", s.traceSpacing, .07f, .22f);
			f.Number("traceStrength", s.traceStrength, 0.f, 1.f);
			f.Number("shoeWidth", s.size[0].x, .08f, .60f);
			f.Number("shoeLength", s.size[0].y, .10f, .85f);
			f.Number("shoeRelief", s.relief[0], 0.f, 2.f);
			f.Number("monkeyWidth", s.size[1].x, .08f, .60f);
			f.Number("monkeyLength", s.size[1].y, .10f, .85f);
			f.Number("monkeyRelief", s.relief[1], 0.f, 2.f);
			f.Number("depression", s.depression, 0.f, .10f);
			f.Number("rim", s.rim, 0.f, .04f);
			f.Number("color", s.color, 0.f, .15f);
			f.Number("micro", s.micro, 0.f, 1.f);
			f.Number("ripple", s.ripple, 0.f, 1.f);
			f.Number("glitter", s.glitter, 0.f, 1.f);
			f.Number("roughness", s.roughness, -.20f, .20f);
			Sole<Read>(Group<Read>(data, "playerSole"), s.sole[0]);
			Sole<Read>(Group<Read>(data, "monkeySole"), s.sole[1]);
			f.Number("solePenetration", s.solePenetration, .015f, .10f);
			f.Number("soleFollow", s.soleFollow, .015f, .12f);
			f.Number("soleDeadband", s.soleDeadband, .001f, .02f);
			f.Number("contactRise", s.contactRise, .02f, .18f);
			f.Number("contactTolerance", s.contactTolerance, .04f, .55f);
			f.Number("minimumSpeed", s.minimumSpeed, .05f, 2.f);
			f.Number("minimumInterval", s.minimumInterval, .04f, .55f);
			f.Number("minimumSpacing", s.minimumSpacing, .05f, .50f);

			Fields<Read> map(Group<Read>(data, "map"));
			map.Integer("resolution", s.mapResolution, 1024, 8192);
			if (s.mapResolution != 1024 && s.mapResolution != 2048 && s.mapResolution != 4096 && s.mapResolution != 8192)
				f.Fail("map.resolution");
			map.Flag("partialContact", s.partialContact);
			map.Number("imprintDepth", s.mapDepth, .15f, 2.f);
			map.Number("edgeSoftness", s.mapSoftness, .025f, .35f);

			Fields<Read> monkey(Group<Read>(data, "monkeyMap"));
			monkey.Choice("preset", s.monkeyMap.preset,
				std::array{ "Current", "Spaced", "PerContact", "ReducedTrace", "Recommended" });
			monkey.Number("minimumDistance", s.monkeyMap.spacing, 0.f, .80f);
			monkey.Number("minimumTime", s.monkeyMap.interval, 0.f, .50f);
			monkey.Flag("holdContact", s.monkeyMap.holdContact);
			monkey.Flag("trace", s.monkeyMap.trace);
			monkey.Number("traceStrength", s.monkeyMap.traceStrength, -1.f, 1.f);
			if (s.monkeyMap.traceStrength < 0.f && s.monkeyMap.traceStrength != -1.f)
				f.Fail("monkeyMap.traceStrength");

			Fields<Read> downhill(Group<Read>(data, "downhill"));
			downhill.Choice("preset", s.playerDownhill, std::array{ "Current", "ContactImprint" });
			downhill.Number("minimumGrade", s.downhillGrade, .04f, .40f);
			Fields<Read> shade(Group<Read>(data, "shade"));
			shade.Choice("preset", s.shadePreset, std::array{ "Baseline", "BaseColorContrast", "LocalAmbientOcclusion", "Combined" });
			shade.Number("baseColor", s.shadeColor, 0.f, .30f);
			shade.Number("ambientOcclusion", s.shadeAo, 0.f, .40f);
		}

		template<bool Read>
		void Sections(Json& root, Category category, Snapshot& s, int version)
		{
			const bool global = category == Category::Global;
			if (global)
			{
				if constexpr (Read) s.material = DecodeMaterial(root.at("sandMaterial")).state;
				else root["sandMaterial"] = EncodeMaterial({ "Embedded Sand Material", s.material });
			}
			if (global || category == Category::Terrain)
			{
				Fields<Read> terrain(Group<Read>(root, "terrain"));
				terrain.Choice("interpolation", s.terrain.interpolation, interpolation);
				terrain.Integer("subdivision", s.terrain.subdivision, 1, 8);
				if (s.terrain.subdivision != 1 && s.terrain.subdivision != 2 && s.terrain.subdivision != 4 && s.terrain.subdivision != 8)
					terrain.Fail("terrain.subdivision");
			}
			if (global || category == Category::Footprints)
				Footprints<Read>(Group<Read>(root, "footprints"), s.footprints);
			if (global || category == Category::Environment)
			{
				Fields<Read> env(Group<Read>(root, "environment"));
				constexpr float limit = 1.f;
				env.Number("baseWindX", s.wind.x, -limit, limit);
				env.Number("baseWindZ", s.wind.y, -limit, limit);
				if (!std::isfinite(s.wind.x) || !std::isfinite(s.wind.y) ||
					std::abs(std::hypot(s.wind.x, s.wind.y) - 1.f) > .00001f)
					env.Fail("environment.baseWind");
				if (version >= 2)
				{
					Fields<Read> fog(Group<Read>(Group<Read>(root, "environment"), "distanceFog"));
					fog.Flag("enabled", s.fog.enabled);
					fog.Number("red", s.fog.color.x, 0.f, 1.f);
					fog.Number("green", s.fog.color.y, 0.f, 1.f);
					fog.Number("blue", s.fog.color.z, 0.f, 1.f);
					fog.Number("density", s.fog.density, 0.f, .10f);
					fog.Number("startDistance", s.fog.start, 0.f, 80.f);
				}
				if (version >= 9)
				{
					Fields<Read> sun(Group<Read>(Group<Read>(root,"environment"),"sun"));
					sun.Flag("enabled",s.sun.enabled);
					sun.Number("diameter",s.sun.diameter,.25f,2.8f);
					sun.Number("red",s.sun.color.x,0.f,1.f);
					sun.Number("green",s.sun.color.y,0.f,1.f);
					sun.Number("blue",s.sun.color.z,0.f,1.f);
					sun.Number("brightness",s.sun.brightness,0.f,1.f);
					sun.Number("halo",s.sun.halo,0.f,.55f);
					sun.Number("glowRadius",s.sun.effects.glowRadius,0.f,14.f);
					sun.Number("glowStrength",s.sun.effects.glowStrength,0.f,.65f);
					sun.Number("rayLength",s.sun.effects.rayLength,0.f,14.f);
					sun.Number("rayWidth",s.sun.effects.rayWidth,.04f,.60f);
					sun.Number("rayStrength",s.sun.effects.rayStrength,0.f,.85f);
					sun.Number("flareStrength",s.sun.effects.flareStrength,0.f,.75f);
				}
			}
			if (version >= 3 && (global || category == Category::Environment || category == Category::GroundDust))
			{
				auto& json = Group<Read>(root, "groundDust");
				Fields<Read> wind(Group<Read>(json,"wind"));
				wind.Number("speed",s.dust.wind.speed,0.f,8.f);
				wind.Number("variation",s.dust.wind.variation,0.f,.60f);
				wind.Number("gust",s.dust.wind.gust,0.f,6.f);
				Fields<Read> dust(json);
				dust.Flag("enabled",s.dust.dust.enabled);
				dust.Number("spawnRate",s.dust.dust.spawnRate,0.f,8.f);
				dust.Number("length",s.dust.dust.length,1.f,8.f);
				dust.Number("height",s.dust.dust.height,.15f,2.f);
				dust.Number("opacity",s.dust.dust.opacity,0.f,.55f);
				dust.Number("lifetime",s.dust.dust.lifetime,2.f,15.f);
				dust.Number("clearance",s.dust.dust.clearance,.10f,1.5f);
				dust.Number("follow",s.dust.dust.follow,1.f,14.f);
				dust.Number("lift",s.dust.dust.lift,0.f,2.5f);
				dust.Number("gravity",s.dust.dust.gravity,.4f,7.f);
				if (version >= 4)
				{
					auto& value = s.dust.appearance;
					Fields<Read> appearance(Group<Read>(json,"appearance"));
					appearance.Choice("mode",value.mode,std::array{"Baseline","Streamer","FlowingStreamer"});
					appearance.Number("elongation",value.elongation,1.f,3.25f);
					appearance.Number("meander",value.meander,0.f,1.f);
					appearance.Number("flowSpeed",value.flowSpeed,0.f,2.f);
					appearance.Number("noiseScale",value.noiseScale,.4f,2.5f);
					if (version >= 6)
					{
						Fields<Read> detail(Group<Read>(Group<Read>(json,"appearance"),"detail"));
						detail.Number("lengthScale",value.lengthScale,.65f,1.35f);
						detail.Number("heightScale",value.heightScale,.65f,1.35f);
						detail.Number("opacityScale",value.opacityScale,.65f,1.50f);
						detail.Number("widthVariation",value.widthVariation,0.f,1.f);
						detail.Number("densityVariation",value.densityVariation,0.f,1.f);
						detail.Number("fragmentation",value.fragmentation,0.f,1.f);
						detail.Number("edgeVariation",value.edgeVariation,0.f,1.f);
						detail.Number("individuality",value.individuality,0.f,1.f);
						detail.Number("coreDensity",value.coreDensity,.50f,1.30f);
						detail.Number("hazeSpread",value.hazeSpread,1.f,2.f);
						detail.Number("hazeOpacity",value.hazeOpacity,0.f,.40f);
						detail.Number("hazeSoftness",value.hazeSoftness,0.f,1.f);
					}
				}
				if (version >= 5)
				{
					auto& value = s.dust.movement;
					Fields<Read> movement(Group<Read>(json,"movement"));
					movement.Choice("follow",value.follow,std::array{"Legacy","Direct","Smooth","WindPriority"});
					movement.Choice("speed",value.speed,std::array{"Legacy","Constant","SmoothWind","IndividualVariation"});
					movement.Choice("slopeLimit",value.slopeLimit,std::array{"Off","LocalGrade","LookAhead","ClimbCapacity"});
					movement.Choice("samples",value.samples,std::array{"Center","CenterFront","FrontCenterRear"});
					movement.Choice("ridge",value.ridge,std::array{"LegacyLift","ReducedLift","NoLift"});
					if (version >= 6)
					{
						movement.Choice("dispersal",value.dispersal,
							std::array{"Fade","SpreadFade","UpwardScatter","ProgressiveFade","ProgressiveScatter"});
						Fields<Read> progressive(Group<Read>(Group<Read>(json,"movement"),"progressive"));
						progressive.Number("sweepRate",value.sweepRate,.5f,2.f);
						progressive.Number("scatterRange",value.scatterRange,0.f,1.f);
						progressive.Number("scatterDensity",value.scatterDensity,0.f,.40f);
						progressive.Number("scatterLift",value.scatterLift,0.f,.20f);
					}
					else movement.Choice("dispersal",value.dispersal,std::array{"Fade","SpreadFade","UpwardScatter"});
					movement.Number("strength",value.strength,1.f,14.f);
					movement.Number("maxRise",value.maxRise,.2f,6.f);
					movement.Number("maxDescent",value.maxDescent,.15f,5.f);
					movement.Number("response",value.response,1.f,18.f);
					movement.Number("probeDistance",value.probeDistance,.25f,3.f);
					movement.Number("maxSeparation",value.maxSeparation,.5f,4.f);
					movement.Number("slopeDegrees",value.slopeDegrees,10.f,65.f);
					movement.Number("slopeMinRise",value.slopeMinRise,.03f,.7f);
					movement.Number("slopeHold",value.slopeHold,0.f,.5f);
					movement.Number("fadeSeconds",value.fadeSeconds,.2f,1.f);
					movement.Flag("tipFade",value.tipFade);
				}
				if (version >= 7)
				{
					auto& air = s.dust.airborne;
					Fields<Read> airborne(Group<Read>(json,"airborne"));
					if (version >= 8)
					{
						airborne.Choice("mode",air.mode,std::array{"Off","Approximate","Sampled","Dissolve"});
						Fields<Read> dissolve(Group<Read>(Group<Read>(json,"airborne"),"dissolve"));
						dissolve.Number("gap",air.dissolveGap,.10f,1.50f);
						dissolve.Number("delay",air.dissolveDelay,0.f,.80f);
						dissolve.Number("seconds",air.dissolveSeconds,.10f,2.f);
					}
					else airborne.Choice("mode",air.mode,std::array{"Off","Approximate","Sampled"});
					airborne.Number("bend",air.bend,0.f,1.10f);
					airborne.Number("response",air.response,2.f,12.f);
					airborne.Number("spread",air.spread,0.f,.70f);
					auto& color = s.dust.color;
					Fields<Read> tint(Group<Read>(json,"color"));
					if (version >= 9)
					{
						tint.Choice("mode",color.mode,std::array{"Legacy","SandColor","LightSand","DustColor","Custom"});
						Fields<Read> custom(Group<Read>(Group<Read>(json,"color"),"custom"));
						custom.Number("red",color.custom.x,0.f,1.f);
						custom.Number("green",color.custom.y,0.f,1.f);
						custom.Number("blue",color.custom.z,0.f,1.f);
					}
					else tint.Choice("mode",color.mode,std::array{"Legacy","SandColor","LightSand","DustColor"});
					tint.Number("materialMix",color.materialMix,0.f,1.f);
					tint.Number("lift",color.lift,0.f,.50f);
					auto& light = s.dust.lighting;
					Fields<Read> lighting(Group<Read>(json,"lighting"));
					lighting.Choice("mode",light.mode,std::array{"Legacy","AmbientBalanced","SoftShadow","SimpleScattering"});
					lighting.Number("strength",light.strength,0.f,1.f);
				}
			}
		}

		Json Encode(const Document& doc)
		{
			const bool hasEnvironment = doc.category == Category::Global || doc.category == Category::Environment;
			const int version = hasEnvironment ? 9 : doc.category == Category::GroundDust ? 3 : 1;
			Json root{{ "version", version }, { "category", names.at(static_cast<size_t>(doc.category)) }, { "name", doc.name }};
			auto state = doc.state;
			Sections<false>(root, doc.category, state, version);
			return root;
		}

		void CheckKeys(const Json& actual, const Json& expected, const std::string& section = {})
		{
			// 旧素材JSONは従来の互換性規則を使う。拡張した側の誤記は読み込み時に通知する。
			if (!actual.is_object() || section == "sandMaterial") return;
			for (const auto& [key, value] : actual.items())
			{
				const std::string path = section.empty() ? key : section + "." + key;
				if (!expected.contains(key)) throw std::runtime_error("Unknown setting: " + path);
				CheckKeys(value, expected.at(key), path);
			}
		}

		Document Decode(Json root, Category category)
		{
			const bool hasEnvironment = category == Category::Global || category == Category::Environment;
			if (!root.is_object() || !root.at("version").is_number_integer() ||
				root.at("category").get<std::string>() != names.at(static_cast<size_t>(category)))
				throw std::runtime_error("Unsupported preset version or category.");
			const auto version = root.at("version").get<double>();
			if (category == Category::GroundDust ? version != 3 :
				(version != 1 && (!hasEnvironment || version < 2 || version > 9)))
				throw std::runtime_error("Unsupported preset version or category.");
			Document doc{category, root.at("name").get<std::string>()};
			Sections<true>(root, category, doc.state, static_cast<int>(version));
			auto schema = Encode(doc);
			if (hasEnvironment && version < 9) schema.at("environment").erase("sun");
			if (hasEnvironment && version < 2) schema.at("environment").erase("distanceFog");
			if (version < 3) schema.erase("groundDust");
			else if (hasEnvironment)
			{
				if (version < 4) schema.at("groundDust").erase("appearance");
				else if (version < 6) schema.at("groundDust").at("appearance").erase("detail");
				if (version < 5) schema.at("groundDust").erase("movement");
				else if (version < 6) schema.at("groundDust").at("movement").erase("progressive");
				if (version < 7)
				{
					auto& dust = schema.at("groundDust");
					dust.erase("airborne");
					dust.erase("color");
					dust.erase("lighting");
				}
				else if (version < 8) schema.at("groundDust").at("airborne").erase("dissolve");
				if (version >= 7 && version < 9) schema.at("groundDust").at("color").erase("custom");
			}
			CheckKeys(root, schema);
			return doc;
		}
	}

#ifdef SAND_FORMAL_RENDERING
	bool ReadFormalStartup(Snapshot& settings, std::string& error)
	{
		try
		{
			auto root = SandMaterialPresets::ReadObject(L"Asset/Config/FormalStartup.json");
			// 旧版の欠落値補完は編集用の互換経路に限る。正式版は合成済みv9を一度に読む。
			if (root.at("version") != 9)
				throw std::runtime_error("FormalStartup.json requires Global preset version 9.");
			settings = Decode(std::move(root), Category::Global).state;
			error.clear();
			return true;
		}
		catch (const std::exception& e) { error = e.what(); return false; }
	}

	bool ApplyFormalStartup(SandField& field, StageEnvironment& environment, FormalScene scene, std::string& error)
	{
		Snapshot settings;
		if (!ReadFormalStartup(settings, error)) return false;
		if (!field.SetSurfacePreview(settings.terrain.interpolation, settings.terrain.subdivision, &settings.material))
		{
			error = "Could not prepare the formal sand mesh, shader or textures.";
			return false;
		}

		auto& footprints = field.Footprints();
		if (scene == FormalScene::Background)
		{
			// 背景用シーンは共通の砂を使い、演出は各シーンが管理する。足跡の圧力場は本編でのみ確保する。
			footprints.Reset();
			footprints.Options().enabled = false;
			field.RestorePresetWind(environment.baseWindDirection);
			return true;
		}

		environment = { settings.wind, settings.fog, settings.dust, settings.sun };
		field.RestorePresetWind(environment.baseWindDirection);

		// 本編シーンごとに高さ格子に対応する新しい圧力場を用意する。
		if (settings.footprints.enabled && settings.footprints.rendering == FootprintRendering::DeformationMap)
		{
			SandDeformationMap map;
			if (!map.Configure(field, settings.footprints.mapResolution))
			{
				error = map.Status();
				footprints.Options().enabled = false;
				return false;
			}
			footprints.ApplyPresetSettings(field, settings.footprints, &map);
		}
		else
			footprints.ApplyPresetSettings(field, settings.footprints);
		return true;
	}
#endif

#ifdef _DEBUG
	SandMaterialPresets::Folders FoldersFor(Category category)
	{
		const auto folder = names.at(static_cast<size_t>(category));
		return { std::filesystem::path(L"Asset/SandScenePresets") / folder, std::filesystem::path(L"SandMaterialPresets") / folder };
	}

	Snapshot Capture(const SandField& field, const DistanceFogSettings* fog, const GroundDustEnvironment* dust,
		const SkySunSettings* sun)
	{
		return { field.GetSandPresetState(), { field.GetSurfaceInterpolation(), field.GetSurfaceSubdivision() },
			field.Footprints().Options(), field.GetBaseWindDirection(), fog ? *fog : DistanceFogSettings{},
			dust ? *dust : GroundDustEnvironment{}, sun ? *sun : SkySunSettings{} };
	}

	bool Matches(const Document& expected, const Snapshot& current)
	{
		if (expected.category == Category::Global &&
			!SandMaterialPresets::SameSettings(expected.state.material, current.material)) return false;
		// 保存に使うフィールドと差分表示の対象を同じにする。
		return Encode(expected) == Encode({ expected.category, expected.name, current });
	}

	bool Read(const std::filesystem::path& path, Category category, Document& document, std::string& error)
	{
		try { document = Decode(SandMaterialPresets::ReadObject(path), category); error.clear(); return true; }
		catch (const std::exception& e) { error = e.what(); return false; }
	}

	bool SaveNew(const SandMaterialPresets::Folders& folders, const Document& document,
		std::filesystem::path& saved, std::string& error)
	{
		try
		{
			auto root = Encode(document);
			Decode(root, document.category);
			return SandMaterialPresets::SaveObject(folders, root, saved, error);
		}
		catch (const std::exception& e) { error = e.what(); return false; }
	}

	bool Overwrite(const SandMaterialPresets::Folders& folders, const SandMaterialPresets::Entry& entry,
		const Document& document, std::string& error)
	{
		try
		{
			Document old;
			if (!Read(entry.path, document.category, old, error)) return false;
			auto root = Encode({ document.category, old.name, document.state });
			Decode(root, document.category);
			return SandMaterialPresets::OverwriteObject(folders, entry, root, error);
		}
		catch (const std::exception& e) { error = e.what(); return false; }
	}

	bool Apply(SandField& field, const Document& document, std::string& error, DistanceFogSettings* fog,
		GroundDustEnvironment* dust, SkySunSettings* sun)
	{
		try
		{
			const auto doc = Decode(Encode(document), document.category);
			const auto& s = doc.state;
			const bool global = doc.category == Category::Global;
			const bool environment = global || doc.category == Category::Environment;
			if (environment && s.sun.enabled && !sun)
			{
				error = "Sky sun is available in the gameplay scene.";
				return false;
			}
			if (environment && s.fog.enabled && !fog)
			{
				error = "Distance fog is available in the gameplay scene.";
				return false;
			}
			const bool usesDust = environment || doc.category == Category::GroundDust;
			if (usesDust && s.dust.dust.enabled && !dust)
			{
				error = "Ground dust is available in the gameplay scene.";
				return false;
			}
			const bool footprints = global || doc.category == Category::Footprints;
			auto& live = field.Footprints();
			std::optional<SandDeformationMap> map;
			if (footprints && s.footprints.enabled && s.footprints.rendering == FootprintRendering::DeformationMap &&
				(live.Deformation().Resolution() == 0 ||
					live.Deformation().RequestedResolution() != s.footprints.mapResolution))
			{
				// 現在の圧痕に触る前に、確保できることを確認する。
				map.emplace();
				if (!map->Configure(field, s.footprints.mapResolution))
				{
					error = map->Status();
					return false;
				}
			}

			const auto* material = global && !SandMaterialPresets::SameSettings(s.material, field.GetSandPresetState()) ?
				&s.material : nullptr;
			if ((global || doc.category == Category::Terrain) &&
				!field.SetSurfacePreview(s.terrain.interpolation, s.terrain.subdivision, material, true))
			{
				error = "Could not prepare terrain or sand material resources. Previous settings are active.";
				return false;
			}
			if (footprints) live.ApplyPresetSettings(field, s.footprints, map ? &*map : nullptr);
			if (environment)
			{
				field.RestorePresetWind(s.wind);
				if (fog) *fog = s.fog;
				if (sun) *sun = s.sun;
			}
			if (usesDust && dust)
			{
				dust->wind = s.dust.wind;
				dust->dust = s.dust.dust;
				if (environment)
				{
					dust->appearance = s.dust.appearance;
					dust->movement = s.dust.movement;
					dust->airborne = s.dust.airborne;
					dust->color = s.dust.color;
					dust->lighting = s.dust.lighting;
				}
			}
			error.clear();
			return true;
		}
		catch (const std::exception& e) { error = e.what(); return false; }
	}
#endif
}
#endif
