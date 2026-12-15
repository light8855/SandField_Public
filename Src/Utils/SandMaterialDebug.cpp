#include "SandMaterialDebug.h"
#include "../Scenes/SceneInGame.h"

#ifdef _DEBUG
#include "../Rendering/SandField.h"
#include "SandMaterialPresets.h"
#include "../../IMGUI/imgui.h"
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <utility>

namespace
{
	void Help(const char* description)
	{
		if (ImGui::BeginItemTooltip())
		{
			ImGui::PushTextWrapPos(ImGui::GetFontSize() * 28.0f);
			ImGui::TextUnformatted(description);
			ImGui::PopTextWrapPos();
			ImGui::EndTooltip();
		}
	}

	void DrawGroundDustDiagnostics(SceneInGame& gameplay, SandField& sand)
	{
		if (!ImGui::TreeNode("Diagnostics")) return;
		const auto& environment = gameplay.GroundDust();
		const auto& motion = gameplay.DustMotion();
		const auto& spawns = motion.Spawns();
		const auto& draw = gameplay.DustDrawPass().LastDraw();
		const bool fog = gameplay.IsDistanceFogActive(), dust = gameplay.IsGroundDustActive();
		ImGui::TextWrapped("Live: %s | rate %.2f/s | opacity %.2f | length %.2f | height %.2f | wind speed %.2f",
			environment.dust.enabled ? "ON" : "OFF",environment.dust.spawnRate,environment.dust.opacity,
			environment.dust.length,environment.dust.height,environment.wind.speed);
		ImGui::TextWrapped("Path: %s",fog ? (dust ? "Environment (fog + dust)" : "Environment (fog only)") :
			(dust ? "Environment (dust only)" : "Legacy"));
		ImGui::TextWrapped("Last draw: %s | Soft Particle: %s",draw.status,draw.softActive ? "ON" : "OFF");
		ImGui::TextWrapped("Live %zu | Bounds in view %u | DrawInstanced %u",motion.Puffs().size(),draw.inView,draw.submitted);
		Help("視野内数は砂煙の外接矩形で判定します。描画数はGPUに送った個数で、深度テスト後に見える個数とは異なります。");
		ImGui::TextWrapped("Culled: view %u | distance %u | alpha %u",
			draw.outsideView,draw.distanceCulled,draw.alphaCulled);
		ImGui::TextWrapped("Timed spawn: attempts %llu | success %llu | rejected %llu",
			static_cast<unsigned long long>(spawns.attempts),static_cast<unsigned long long>(spawns.spawned),
			static_cast<unsigned long long>(spawns.attempts-spawns.spawned));
		ImGui::TextWrapped("Rejected: obstacle %llu | bounds %llu | capacity %llu | colliders %zu",
			static_cast<unsigned long long>(spawns.obstacle),static_cast<unsigned long long>(spawns.bounds),
			static_cast<unsigned long long>(spawns.capacity),gameplay.DustObstacleCount());
		ImGui::TextWrapped("Blocked placement candidates: %llu",static_cast<unsigned long long>(spawns.blockedCandidates));
		Help("障害物で失敗した発生位置の候補数です。別の候補地で発生できた場合も数えます。");
		if (ImGui::Button("Reset spawn counters")) gameplay.ResetDustSpawnCounts();
		Help("通常発生の累計だけをリセットします。生存中の砂煙や設定は維持します。");

		auto& options = gameplay.DustDebug();
		ImGui::Checkbox("Disable Soft Particle",&options.disableSoft);
		Help("画面深度による交差部分の減衰だけを停止します。通常の深度テストは残ります。");
		ImGui::Checkbox("Disable lighting and shadows",&options.disableLighting);
		Help("照明と影を外し、砂煙の基準色で表示します。");
		ImGui::Checkbox("Disable depth test",&options.disableDepthTest);
		Help("手前の地形・建物による通常の遮蔽を停止します。Soft Particleは独立して切り替えます。");
		ImGui::Checkbox("Force opaque blend",&options.forceOpaque);
		Help("ノイズやSoft Particleで残った部分を不透明にし、薄いアルファによる見落としを切り分けます。");
		ImGui::Checkbox("High-visibility markers",&options.markers);
		Help("中心を黄、移動中をマゼンタ、霧散中を橙色で描画します。ノイズ、照明、透明度、距離減衰、フォグを迂回します。");
		ImGui::Checkbox("Show Soft Particle fade",&options.showSoftFade);
		Help("減衰なしを緑、完全減衰を赤で表示します。マーカーをOFFにし、遮蔽された範囲まで見る場合は深度テストをOFFにします。");
		ImGui::Checkbox("Show airborne fade",&options.showAirborneFade);
		Help("断面の残存率を緑から赤で表示します。High-visibility markersはOFFにしてください。");
		if (ImGui::Button("Reset diagnostic overrides")) options = {};
		if (ImGui::Button("Spawn in front of camera")) gameplay.ForceGroundDust();
		Help("画面中央から下側に見える地表を探し、障害物を避けて砂煙を1つ追加します。");
		const char* forced = "Not requested";
		switch (gameplay.LastForcedDust())
		{
		case GroundDustSpawnResult::Spawned: forced = "Spawned"; break;
		case GroundDustSpawnResult::Capacity: forced = "Rejected: pool is full"; break;
		case GroundDustSpawnResult::Obstacle: forced = "Rejected: obstacle"; break;
		case GroundDustSpawnResult::NoGroundInView: forced = "No ground in the forward search"; break;
		case GroundDustSpawnResult::Disabled: forced = "Ground dust disabled"; break;
		default: break;
		}
		ImGui::TextWrapped("Manual spawn: %s",forced);
		if (ImGui::TreeNode("Live world positions"))
		{
			const auto& movement = environment.movement;
			const char* stops[]{"", "Field edge", "Obstacle", "Uphill limit", "Center overlap", "Too far above ground"};
			const char* samples[]{"Center", "Center + front", "Front + center + rear"};
			ImGui::TextWrapped("Terrain samples: %s | forward probe %.2f",
				samples[static_cast<size_t>(movement.samples)],movement.slopeLimit == GroundDustSlopeLimit::LocalGrade ?
					std::min(.45f,movement.probeDistance) : movement.probeDistance);
			if (ImGui::BeginTable("DustPositions",6,ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY,
				ImVec2(0.f,ImGui::GetTextLineHeightWithSpacing()*9.f)))
			{
				ImGui::TableSetupColumn("XYZ");
				ImGui::TableSetupColumn("Above ground");
				ImGui::TableSetupColumn("XZ speed");
				ImGui::TableSetupColumn("Y speed");
				ImGui::TableSetupColumn("Grade");
				ImGui::TableSetupColumn("Motion");
				ImGui::TableHeadersRow();
				for (const auto& puff : motion.Puffs())
				{
					const auto p = puff.position;
					ImGui::TableNextRow();
					ImGui::TableNextColumn();
					ImGui::Text("%.1f, %.2f, %.1f",p.x,p.y,p.z);
					ImGui::TableNextColumn();
					ImGui::Text("%+.3f",p.y-sand.GetFootprintDisplayHeight(p));
					ImGui::TableNextColumn();
					ImGui::Text("%.2f",puff.blocked ? 0.f : std::hypot(puff.velocity.x,puff.velocity.z));
					ImGui::TableNextColumn();
					ImGui::Text("%+.2f",puff.verticalStep);
					ImGui::TableNextColumn();
					if (movement.follow == GroundDustFollow::Legacy && movement.slopeLimit == GroundDustSlopeLimit::Off &&
						movement.samples == GroundDustTerrainSamples::Center) ImGui::TextUnformatted("-");
					else ImGui::Text("%+.1f deg",XMConvertToDegrees(puff.grade));
					if (ImGui::BeginItemTooltip())
					{
						const float span = environment.dust.length*environment.appearance.lengthScale*puff.size*
							(1.f+.35f*puff.age/puff.lifetime)*.5f;
						const auto wind = sand.GetBaseWindDirection();
						ImGui::Text("Center XZ %.2f, %.2f",p.x,p.z);
						if (movement.samples != GroundDustTerrainSamples::Center)
							ImGui::Text("Front XZ %.2f, %.2f",p.x+span*wind.x,p.z+span*wind.y);
						if (movement.samples == GroundDustTerrainSamples::FrontCenterRear)
							ImGui::Text("Rear XZ %.2f, %.2f",p.x-span*wind.x,p.z-span*wind.y);
						if (puff.ribbon.mode != GroundDustAirMode::Off)
						{
							ImGui::Text("Ribbon drop (rear/center/front): %.2f / %.2f / %.2f",
								puff.ribbon.drop[0],puff.ribbon.drop[1],puff.ribbon.drop[2]);
							ImGui::Text("Time airborne (s): %.2f / %.2f / %.2f; approximate %.2f",
								puff.ribbon.timeOffGround[0],puff.ribbon.timeOffGround[1],puff.ribbon.timeOffGround[2],
								puff.ribbon.approximate);
							if (puff.ribbon.mode == GroundDustAirMode::Dissolve)
								ImGui::Text("Dissolve (rear/center/front): %.0f%% / %.0f%% / %.0f%%",
									puff.ribbon.dissolve[0]*100.f,puff.ribbon.dissolve[1]*100.f,puff.ribbon.dissolve[2]*100.f);
						}
						ImGui::EndTooltip();
					}
					ImGui::TableNextColumn();
					if (puff.blocked) ImGui::TextWrapped("Dispersing: %s",stops[static_cast<size_t>(puff.stop)]);
					else ImGui::TextUnformatted(puff.airborne ? "Airborne" : "Following");
				}
				ImGui::EndTable();
			}
			ImGui::TreePop();
		}
		ImGui::TreePop();
	}

	void Slider(const char* label, float& value, float minimum, float maximum, const char* description,
		const char* format = "%.3f", ImGuiSliderFlags flags = 0)
	{
		ImGui::PushID(label);
		ImGui::TextWrapped("%s", label);
		ImGui::SetNextItemWidth(-FLT_MIN);
		ImGui::SliderFloat("##value", &value, minimum, maximum, format, flags | ImGuiSliderFlags_AlwaysClamp);
		Help(description);
		ImGui::PopID();
	}

	void Toggle(const char* label, uint32_t& value, const char* description)
	{
		bool enabled = value != 0;
		if (ImGui::Checkbox(label, &enabled)) value = enabled ? 1u : 0u;
		Help(description);
	}

	void Color(const char* label, XMFLOAT3& value, const char* description)
	{
		ImGui::ColorEdit3(label, &value.x);
		Help(description);
	}

	template<size_t N>
	bool Combo(const char* label, int& value, const char* const (&items)[N], const char* description)
	{
		ImGui::PushID(label);
		ImGui::TextWrapped("%s", label);
		ImGui::SetNextItemWidth(-FLT_MIN);
		const bool changed = ImGui::Combo("##value", &value, items, static_cast<int>(N));
		Help(description);
		ImGui::PopID();
		return changed;
	}

	template<class T,size_t N,class Apply>
	void DustPreset(const char* label, T& values, const char* const (&names)[N], Apply apply, const char* help)
	{
		size_t selected = N;
		for (size_t i = 0; i < N; ++i)
		{
			auto candidate = values;
			apply(candidate,i);
			if (candidate == values) { selected = i; break; }
		}
		if (ImGui::BeginCombo(label,selected < N ? names[selected] : "Custom"))
		{
			for (size_t i = 0; i < N; ++i)
				if (ImGui::Selectable(names[i],selected == i)) apply(values,i);
			ImGui::EndCombo();
		}
		Help(help);
	}

	template<class Enum,size_t N>
	void DustChoice(const char* label, Enum& setting, const char* const (&choices)[N], const char* help)
	{
		int i = static_cast<int>(setting);
		if (Combo(label,i,choices,help)) setting = static_cast<Enum>(i);
	}

	void DrawGroundDustMovement(GroundDustMovement& motion, GroundDustSettings& dust)
	{
		if (!ImGui::TreeNode("Movement and terrain")) return;
		const char* follow[]{"Legacy","Direct Follow","Smooth Follow","Wind Priority"};
		const char* speed[]{"Legacy","Constant","Smooth Wind","Individual Variation"};
		const char* limit[]{"Off","Local Grade","Look Ahead","Climb Capacity"};
		const char* samples[]{"Center","Center + front","Front + center + rear"};
		const char* ridge[]{"Legacy Lift","Reduced Lift","No Lift"};
		DustChoice("Terrain follow",motion.follow,follow,"上下方向の地形追従方式です。水平速度は別に設定します。");
		DustChoice("Horizontal speed",motion.speed,speed,"基準風速、緩やかな共通風、個体差、従来の速度の比較です。");
		DustChoice("Uphill limit",motion.slopeLimit,limit,"進行方向の上りだけを判定します。Climb Capacityは必要な上昇速度と上限を比較します。");
		DustChoice("Terrain samples",motion.samples,samples,"砂煙の中央と、長さに応じた先端・後端を調べます。");
		DustChoice("Ridge response",motion.ridge,ridge,"地表から離れる際の上向き速度です。Reduced Liftは従来値の25%です。");
		Slider("Ground clearance",dust.clearance,.1f,1.5f,"地表から砂煙の中心までの高さです。");
		Slider("Slope follow",dust.follow,1.f,14.f,"Legacyの地形高さへの追従係数です。");
		Slider("Ridge lift",dust.lift,0.f,2.5f,"稜線を離れる際の上向き速度です。");
		Slider("Fall acceleration",dust.gravity,.4f,7.f,"Legacyで離地中に適用する落下加速度です。");
		if (motion.follow != GroundDustFollow::Legacy || motion.slopeLimit == GroundDustSlopeLimit::ClimbCapacity)
		{
			Slider("Follow strength",motion.strength,1.f,14.f,"高さの差から追従速度を求める係数です。Smooth FollowとWind Priorityで使います。");
			Slider("Max rise speed",motion.maxRise,.2f,6.f,"上昇速度の上限（ワールド単位/秒）です。");
			Slider("Max descent speed",motion.maxDescent,.15f,5.f,"下降速度の上限（ワールド単位/秒）です。");
			Slider("Vertical response",motion.response,1.f,18.f,"上下速度が目標速度へ近づく速さです。");
			Slider("Max ground separation",motion.maxSeparation,.5f,4.f,"この離隔を0.45秒超え続けると霧散します。");
		}
		Slider("Terrain probe distance",motion.probeDistance,.25f,3.f,"進行方向を調べるワールド距離です。Local Gradeは最大0.45に縮めます。");
		if (motion.slopeLimit != GroundDustSlopeLimit::Off)
		{
			if (motion.slopeLimit != GroundDustSlopeLimit::ClimbCapacity)
				Slider("Uphill angle",motion.slopeDegrees,10.f,65.f,"進行方向の上り限界角です。");
			Slider("Minimum uphill rise",motion.slopeMinRise,.03f,.7f,"小さな段差を無視する高さです。");
			Slider("Uphill confirmation time",motion.slopeHold,0.f,.5f,"上り限界を超え続ける必要がある時間（秒）です。");
		}
		ImGui::Checkbox("Fade tip near terrain",&motion.tipFade);
		Help("先端を含む判定で、Streamer系の先端だけを地表との距離に応じて薄くします。");
		ImGui::TreePop();
	}

	void DrawGroundDustDispersal(GroundDustMovement& motion)
	{
		if (!ImGui::TreeNode("Dispersal")) return;
		const char* effects[]{"Fade","Spread Fade","Upward Scatter","Progressive Fade","Progressive Scatter"};
		DustChoice("Dispersal mode",motion.dispersal,effects,"時間と拡散量はそのままに、霧散の方式だけを選びます。");
		Slider("Dispersal time",motion.fadeSeconds,.2f,1.f,"地形や建物と接触してから霧散するまでの時間（秒）です。");
		if (motion.dispersal == GroundDustDispersal::ProgressiveFade || motion.dispersal == GroundDustDispersal::ProgressiveScatter)
		{
			Slider("Dispersal sweep rate",motion.sweepRate,.5f,2.f,"先端から後端へ崩れる進み方です。全体の霧散時間は維持します。");
			if (motion.dispersal == GroundDustDispersal::ProgressiveScatter)
			{
				Slider("Scatter width",motion.scatterRange,0.f,1.f,"崩れている部分の薄い砂が横へ広がる割合です。");
				Slider("Scatter density",motion.scatterDensity,0.f,.40f,"崩れている部分に残る薄い砂の濃度です。");
				Slider("Scatter lift",motion.scatterLift,0.f,.20f,"描画上の先端だけに加える上方向の最大変位です。");
			}
		}
		ImGui::TreePop();
	}

	void DrawGroundDustPresets(GroundDustEnvironment& environment)
	{
		using Presets = SandScenePresets::Category;
		const char* presentation[]{"Current","Subtle","Natural","Strong Wind"};
		DustPreset("Legacy presentation preset",environment,presentation,[](auto& state,size_t i)
			{ ApplyGroundDustPresentation(state,static_cast<GroundDustPresentation>(i)); },
			"外観・色・照明・空中変形・霧散・発生量・濃さをまとめて変更します。風速と地形追従は維持します。");
		const char* finishes[]{"Subtle","Natural","Readable","Light and Shade","Strong Wind"};
		DustPreset("Visibility preset",environment,finishes,[](auto& state,size_t i)
			{ ApplyGroundDustFinish(state,static_cast<GroundDustFinish>(i)); },
			"筋状の飛砂の色、照明、中心と周囲の濃さを変えます。風速、発生量、移動、離地霧散は維持します。");
		const char* wind[]{"Calm","Natural","Windy"};
		static const auto winds = [] {
			std::array<std::optional<WindSettings>,3> result;
			const auto folder = SandScenePresets::FoldersFor(Presets::GroundDust).standard;
			const std::array files{"Calm.json","Natural.json","Windy.json"};
			for (size_t i = 0; i < files.size(); ++i)
			{
				SandScenePresets::Document doc;
				std::string error;
				if (SandScenePresets::Read(folder/files[i],Presets::GroundDust,doc,error)) result[i] = doc.state.dust.wind;
			}
			return result;
		}();
		if (std::all_of(winds.begin(),winds.end(),[](const auto& w){return w.has_value();}))
			DustPreset("Wind preset",environment.wind,wind,[](auto& value,size_t i){value = *winds[i];},
				"既存JSONから基準風速、変動、突風だけを適用します。発生量はPresence presetで比較できます。");
		else ImGui::TextUnformatted("Wind preset files unavailable");
		const char* movement[]{"Legacy","Direct Follow","Smooth Follow","Wind Priority","Slope Dissipation","Combined"};
		DustPreset("Movement preset",environment.movement,movement,[](auto& value,size_t i)
			{ SetGroundDustMovePreset(value,static_cast<GroundDustMovePreset>(i)); },
			"地形追従、速度、上り判定を変更します。霧散方式と秒数は維持します。");
		const char* appearance[]{"Baseline","Streamer","Flowing Streamer","Adjusted Streamer","Irregular Streamer",
			"Fragmented Streamer","Layered Streamer","Natural Streamer"};
		DustPreset("Appearance preset",environment.appearance,appearance,[](auto& value,size_t i)
			{ value = MakeGroundDustAppearance(static_cast<GroundDustLook>(i)); },"密度と輪郭を比較します。");
		const char* lighting[]{"Legacy","Ambient Balanced","Soft Shadow","Simple Scattering"};
		DustPreset("Lighting preset",environment.lighting,lighting,[](auto& value,size_t i)
			{ value = MakeGroundDustLighting(static_cast<GroundDustLightMode>(i)); },"飛砂の照明と影の合成だけを変更します。");
		const char* air[]{"Off","Approximate","Soft Curve","Natural Curve","Strong Curve","Curve + Spread",
			"Airborne Fade","Airborne Scatter","Quick Scatter"};
		DustPreset("Airborne preset",environment.airborne,air,[](auto& value,size_t i)
			{ value = MakeGroundDustAirborne(static_cast<GroundDustAirPreset>(i)); },"浮遊中の湾曲と部分霧散を比較します。筋状の外観で有効です。");
		const char* effects[]{"Fade","Spread Fade","Upward Scatter","Progressive Fade","Progressive Scatter"};
		DustPreset("Dispersal preset",environment.movement,effects,[](auto& value,size_t i)
			{ SetGroundDustDispersal(value,static_cast<GroundDustDispersal>(i)); },"霧散の方式、秒数と拡散量を比較します。");
		const char* presence[]{"Subtle","Natural","Strong"};
		DustPreset("Presence preset",environment.dust,presence,[](auto& value,size_t i)
			{ SetGroundDustPresence(value,static_cast<GroundDustPresence>(i)); },"濃さと毎秒の発生数だけを比較します。");
	}

	void DrawGroundDustDensity(GroundDustAppearance& a)
	{
		Slider("Visual length scale",a.lengthScale,.65f,1.35f,"Lengthに掛ける倍率です。描画と地形判定で同じ長さを使います。");
		Slider("Visual height scale",a.heightScale,.65f,1.35f,"Heightに掛ける倍率です。");
		Slider("Visual opacity scale",a.opacityScale,.65f,1.50f,"Opacityに掛ける倍率です。実効値は0.55までです。");
		Slider("Width variation",a.widthVariation,0.f,1.f,"筋の長さ方向に沿った局所的な幅の差です。");
		Slider("Density variation",a.densityVariation,0.f,1.f,"濃い部分と薄い部分の差です。");
		Slider("Fragmentation",a.fragmentation,0.f,1.f,"短い筋の間にある薄い区間を強調します。");
		Slider("Edge irregularity",a.edgeVariation,0.f,1.f,"先端、後端、側面の細かな輪郭の変化です。");
		Slider("Individual variation",a.individuality,0.f,1.f,"まとまりごとに固定した形状差です。");
		Slider("Core density",a.coreDensity,.50f,1.30f,"中心の筋の濃さです。");
		Slider("Haze spread",a.hazeSpread,1.f,2.f,"中心を細くし、既存の描画範囲内で周囲の砂埃が占める幅を広げます。");
		Slider("Haze opacity",a.hazeOpacity,0.f,.40f,"周囲の薄い砂埃の濃度です。0で二層目を無効にします。");
		Slider("Haze edge softness",a.hazeSoftness,0.f,1.f,"周囲の砂埃が側面に向かって薄くなる幅です。");
	}

	constexpr const char* materialNames[]{ "Legacy", "Solid Color", "Triplanar Sand", "Procedural Solid Sand",
		"Detail Normal Sand", "Stable Granular Solid Sand", "Soft Specular Sand", "Glitter Sand", "Generated PBR Sand" };
	bool materialLoadFailed = false;


	void DrawScenePresetTab(SandField& sand, SandScenePresets::Category category, DistanceFogSettings* fog = nullptr,
		GroundDustEnvironment* dust = nullptr, SkySunSettings* sun = nullptr)
	{
		namespace Presets = SandScenePresets;
		struct Menu
		{
			std::vector<SandMaterialPresets::Entry> entries;
			std::filesystem::path selection;
			std::optional<SandMaterialPresets::Entry> overwrite;
			char newName[81]{};
			std::string status;
			bool initialized = false;
		};
		static std::array<Menu, static_cast<size_t>(Presets::Category::Count)> menus;
		const auto index = static_cast<size_t>(category);
		auto& menu = menus[index];
		auto& applied = sand.AppliedScenePresets()[index];
		const auto folders = Presets::FoldersFor(category);
		const auto refresh = [&] {
			return SandMaterialPresets::List(folders, menu.entries, menu.status);
		};
		if (!menu.initialized)
		{
			refresh();
			menu.initialized = true;
		}
		auto selection = [&]() -> const SandMaterialPresets::Entry* {
			const auto it = std::find_if(menu.entries.begin(), menu.entries.end(),
				[&](const auto& entry){ return menu.selection == entry.path; });
			return it == menu.entries.end() ? nullptr : &*it;
		};
		const auto* selected = selection();
		const auto label = [](const SandMaterialPresets::Entry& item) {
			return item.label + (item.standard ? "  [Standard]" : "  [User]");
		};
		const auto preview = selected ? label(*selected) : std::string("Select a preset");
		ImGui::SetNextItemWidth(-FLT_MIN);
		if (ImGui::BeginCombo("##preset", preview.c_str()))
		{
			for (const auto& entry : menu.entries)
			{
				const auto id = entry.path.u8string();
				ImGui::PushID(reinterpret_cast<const char*>(id.c_str()));
				if (ImGui::Selectable(label(entry).c_str(), menu.selection == entry.path))
					menu.selection = entry.path;
				Help("Standardは読み込み専用、Userはこの作業ディレクトリに保存したファイルです。");
				ImGui::PopID();
			}
			ImGui::EndCombo();
		}
		Help(preview.c_str());
		selected = selection();
		ImGui::BeginDisabled(!selected);
		if (ImGui::Button("Load"))
		{
			Presets::Document doc;
			if (Presets::Read(selected->path, category, doc, menu.status) &&
				Presets::Apply(sand, doc, menu.status, fog, dust, sun))
			{
				applied = doc;
				if (category == Presets::Category::Global)
				{
					sand.AppliedSandPreset() = SandMaterialPresets::Document{ doc.name + " / Sand Material", doc.state.material };
					for (size_t i = 1; i < sand.AppliedScenePresets().size(); ++i)
						sand.AppliedScenePresets()[i] = Presets::Document{
							static_cast<Presets::Category>(i), doc.name, doc.state };
				}
				menu.status = "Loaded " + doc.name;
			}
		}
		ImGui::EndDisabled();
		Help("検証後に適用します。足跡の方式・解像度・変形マップの対象種別を変更すると圧痕が消えます。");
		ImGui::SameLine();
		ImGui::BeginDisabled(!selected || selected->standard);
		if (ImGui::Button("Overwrite"))
		{
			menu.overwrite = *selected;
			ImGui::OpenPopup("Overwrite user preset");
		}
		ImGui::EndDisabled();
		Help("選択したユーザープリセットに、現在の設定を保存します。標準プリセットには書き込めません。");
		ImGui::SameLine();
		if (ImGui::Button("Refresh")) refresh();
		Help("プリセットの一覧を読み直します。現在のゲーム内設定は変わりません。");

		if (ImGui::BeginPopupModal("Overwrite user preset", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
		{
			if (menu.overwrite) ImGui::TextWrapped("%s", menu.overwrite->label.c_str());
			if (ImGui::Button("Overwrite selected") && menu.overwrite)
			{
				const Presets::Document doc{ category, menu.overwrite->label, Presets::Capture(sand, fog, dust, sun) };
				if (Presets::Overwrite(folders, *menu.overwrite, doc, menu.status))
				{
					applied = doc;
					refresh();
					menu.status = "Saved " + doc.name;
				}
				menu.overwrite.reset();
				ImGui::CloseCurrentPopup();
			}
			ImGui::SameLine();
			if (ImGui::Button("Cancel"))
			{
				menu.overwrite.reset();
				ImGui::CloseCurrentPopup();
			}
			ImGui::EndPopup();
		}
		ImGui::SetNextItemWidth(-FLT_MIN);
		ImGui::InputTextWithHint("##new-name", "New preset name", menu.newName, IM_ARRAYSIZE(menu.newName));
		ImGui::BeginDisabled(menu.newName[0] == '\0');
		if (ImGui::Button("Save New"))
		{
			const Presets::Document doc{ category, menu.newName, Presets::Capture(sand, fog, dust, sun) };
			if (Presets::SaveNew(folders, doc, menu.selection, menu.status))
			{
				applied = doc;
				refresh();
				menu.status = "Saved " + doc.name;
				menu.newName[0] = '\0';
			}
		}
		ImGui::EndDisabled();
		Help("現在値を新規保存します。適用済みの値と異なる場合も現在値を使います。");
		if (applied)
			ImGui::TextWrapped("Active: %s%s", applied->name.c_str(),
				Presets::Matches(*applied, Presets::Capture(sand, fog, dust, sun)) ? "" : "  (Modified)");
		else ImGui::TextUnformatted("Active: manual settings");
		if (!menu.status.empty()) ImGui::TextWrapped("%s", menu.status.c_str());
	}


	bool DrawPresets(SandField& sand)
	{
		using namespace SandMaterialPresets;
		static const Folders folders;
		static std::vector<Entry> entries;
		static std::filesystem::path selectedPath;
		static std::optional<Entry> overwriteTarget;
		static char name[81]{};
		static std::string message;
		static bool initialized = false;
		static bool failed = false;
		bool applied = false;
		const auto status = [&](bool success, std::string text)
		{
			failed = !success;
			message = std::move(text);
		};
		const auto refresh = [&]
		{
			std::string error;
			if (!List(folders, entries, error))
			{
				status(false, std::move(error));
				return false;
			}
			return true;
		};
		if (!initialized)
		{
			initialized = true;
			refresh();
		}

		auto& active = sand.AppliedSandPreset();
		if (active)
		{
			const bool modified = !SameSettings(active->state, sand.GetSandPresetState());
			ImGui::TextWrapped("Active: %s%s", active->name.c_str(), modified ? " (Modified)" : "");
			if (modified) Help("最後に読み込んだ、または保存したプリセットから現在の設定が変更されています。");
		}
		else ImGui::TextUnformatted("Active: None");

		const auto selected = std::find_if(entries.begin(), entries.end(),
			[&](const Entry& entry) { return entry.path == selectedPath; });
		const bool hasSelection = selected != entries.end();
		ImGui::SetNextItemWidth(-FLT_MIN);
		if (ImGui::BeginCombo("##material-preset", hasSelection ? selected->label.c_str() : "Select a preset"))
		{
			for (size_t i = 0; i < entries.size(); ++i)
			{
				const auto& entry = entries[i];
				const bool current = entry.path == selectedPath;
				ImGui::PushID(static_cast<int>(i));
				const std::string label = entry.label + (entry.standard ? " [Standard]" : " [User]");
				if (ImGui::Selectable(label.c_str(), current)) selectedPath = entry.path;
				if (current) ImGui::SetItemDefaultFocus();
				ImGui::PopID();
			}
			ImGui::EndCombo();
		}
		Help("一覧で比較条件を選び、Loadで適用します。選択しただけでは描画を切り替えません。");

		ImGui::BeginDisabled(!hasSelection);
		if (ImGui::Button("Load"))
		{
			Document document;
			std::string error;
			if (!Read(selectedPath, document, error)) status(false, std::move(error));
			else if (!sand.ApplySandPresetState(document.state))
				status(false, "プリセットの描画リソースを読み込めませんでした。");
			else
			{
				active = std::move(document);
				status(true, "プリセットを読み込みました。");
				applied = true;
			}
		}
		ImGui::EndDisabled();
		Help("選んだプリセットから材質と全パラメータを復元します。");
		ImGui::SameLine();
		if (ImGui::Button("Refresh") && refresh()) status(true, "一覧を再読み込みしました。");
		Help("外部で追加・編集・削除したJSONを一覧に反映します。");

		ImGui::TextUnformatted("New preset name");
		ImGui::SetNextItemWidth(-FLT_MIN);
		ImGui::InputText("##New preset name", name, IM_ARRAYSIZE(name));
		Help("新規保存する名前です。日本語を使えます。既存名は新規保存で上書きされません。");
		if (ImGui::Button("Save New"))
		{
			Document document{ name, sand.GetSandPresetState() };
			std::filesystem::path saved;
			std::string error;
			if (!SaveNew(folders, document, saved, error)) status(false, std::move(error));
			else
			{
				active = std::move(document);
				selectedPath = std::move(saved);
				if (refresh()) status(true, "新しいプリセットを保存しました。");
			}
		}
		Help("現在の全マテリアル設定を新しいユーザープリセットに保存します。");
		ImGui::SameLine();
		const auto overwriteEntry = std::find_if(entries.begin(), entries.end(),
			[&](const Entry& entry) { return entry.path == selectedPath; });
		const bool canOverwrite = overwriteEntry != entries.end() && !overwriteEntry->standard;
		ImGui::BeginDisabled(!canOverwrite);
		if (ImGui::Button("Overwrite...") && canOverwrite)
		{
			overwriteTarget = *overwriteEntry;
			ImGui::OpenPopup("Overwrite sand preset");
		}
		ImGui::EndDisabled();
		Help("選んだユーザープリセットを現在の設定で上書きします。標準プリセットには使えません。");

		if (ImGui::BeginPopupModal("Overwrite sand preset", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
		{
			if (overwriteTarget)
				ImGui::Text("Overwrite \"%s\" with the current settings?", overwriteTarget->label.c_str());
			if (ImGui::Button("Overwrite") && overwriteTarget)
			{
				const auto state = sand.GetSandPresetState();
				std::string error;
				if (!Overwrite(folders, *overwriteTarget, state, error)) status(false, std::move(error));
				else
				{
					active = Document{ overwriteTarget->label, state };
					status(true, "ユーザープリセットを上書きしました。");
				}
				overwriteTarget.reset();
				ImGui::CloseCurrentPopup();
			}
			ImGui::SameLine();
			if (ImGui::Button("Cancel"))
			{
				overwriteTarget.reset();
				ImGui::CloseCurrentPopup();
			}
			ImGui::EndPopup();
		}
		if (!message.empty())
		{
			ImGui::PushStyleColor(ImGuiCol_Text, failed ? ImVec4(1.f,.55f,.45f,1.f) : ImVec4(.64f,.90f,.64f,1.f));
			ImGui::TextWrapped("%s", message.c_str());
			ImGui::PopStyleColor();
		}
		ImGui::Separator();
		return applied;
	}

	void DrawTriplanar(SandField& sand, SandMaterialSettings& s)
	{
		Slider("Grain tile size (world units)", s.tileSize, .25f, 8.f, "投影タイルのワールド寸法です。大きいほど模様が大きくなります。");
		Slider("Projection blend sharpness", s.blendSharpness, 1.f, 12.f, "軸ごとの法線重みの指数です。上げると支配的な投影軸がより強く出ます。");
		const bool open = ImGui::TreeNode("Triplanar slip diagnostics");
		Help("地形変形中の模様のずれを切り分ける診断です。基準メッシュの確保はキャプチャ操作で行います。");
		if (!open) return;
		auto& d = sand.GetTriplanarDiagnostics();
		static bool captureFailed = false;
		if (ImGui::Button("Capture current mesh reference")) captureFailed = !sand.CaptureTriplanarReference();
		Help("現在の地形の頂点位置と法線をGPUの診断用バッファに記録します。");
		if (captureFailed) ImGui::TextUnformatted("Capture failed; the previous reference is unchanged.");
		const bool hasReference = sand.HasTriplanarReference();
		ImGui::TextUnformatted(hasReference ? "Reference saved" : "No reference saved (A is active)");
		const char* conditions[]{ "A: Current position and weights", "B: Fixed position",
			"C: Fixed weights", "D: Fixed position and weights" };
		int condition = static_cast<int>(d.projection);
		ImGui::BeginDisabled(!hasReference);
		if (Combo("Projection condition", condition, conditions,
			"Aは現在の位置と混合率、Bは位置のみ固定、Cは法線由来の混合率のみ固定、Dは両方を固定します。固定にはキャプチャが必要です。"))
			d.projection = static_cast<TriplanarProjectionMode>(condition);
		ImGui::EndDisabled();
		ImGui::Checkbox("Grain color only (no lighting or mottling)", &d.grainOnly);
		Help("色の粒模様のみを表示し、照明や低周波の色むらを外して投影を確認します。");
		ImGui::TextUnformatted("Changing subdivision requires a new reference.");
		ImGui::TreePop();
	}

	void DrawGeneratedTextures(SandField& sand, SandMaterialSettings& s, bool& failed)
	{
		const char* presets[]{ "Fine", "Coarse", "Mixed" };
		int preset = static_cast<int>(sand.GetGeneratedSandPreset());
		if (Combo("Generated preset", preset, presets, "生成済みの色・粗さとAの高さ由来法線を切り替えます。B～Gは法線の比較用DDSを使用します。"))
			failed = !sand.SetGeneratedSandPreset(static_cast<GeneratedSandPreset>(preset));
		bool baseColorMap = (s.generatedMaps & GeneratedBaseColor) != 0;
		if (ImGui::Checkbox("Base Color map", &baseColorMap)) s.generatedMaps ^= GeneratedBaseColor;
		Help("色テクスチャの効果を切り替えます。OFFではBase sand colorの単色です。");
		const char* variants[]{ "Legacy (preset color)", "Fine Color Variation", "Correlated Color Variation", "Multi-Scale Color Variation" };
		int variant = static_cast<int>(s.generatedColorVariant);
		if (Combo("Base Color variant", variant, variants, "色マップの方式です。新方式は基準色に線形RGBの色差を重ねます。"))
			failed |= !sand.SetGeneratedColorVariant(static_cast<GeneratedColorVariant>(variant));
		if (!baseColorMap || s.generatedColorVariant != GeneratedColorVariant::Legacy)
			Color("Base sand color", s.color, "単色または新しい色マップの基準色です。");
		if (s.generatedColorVariant != GeneratedColorVariant::Legacy)
		{
			Slider("Color variation strength", s.generatedColorVariation, 0.f, 2.f, "色のばらつきの強さです。0は基準色だけになります。");
			Slider("Base Color repeats per world unit", s.generatedColorRepeats, .05f, 2.f,
				"新しい色マップの繰り返し回数です。上げると細かくなります。法線と粗さの尺度は変わりません。", "%.2f");
		}
		Slider("Texture repeats per world unit", s.generatedRepeats, .05f, 2.f,
			"上げると1ワールド単位に貼る回数が増え、模様が細かくなります。Mip選択とテクセルのフットプリント減衰にも影響します。",
			"%.2f", ImGuiSliderFlags_Logarithmic);
	}

	void DrawSlopeProjection(SandMaterialSettings& s)
	{
		Toggle("Slope triplanar", s.generatedProjectionEnabled, "色と微細法線を斜面の向きに合わせて投影します。風紋、粗さ、Glitterは従来の座標を使います。");
		Slider("Slope transition start", s.generatedProjectionStart, 0.f, 79.f, "水平からの角度です。この角度までは従来のXZ投影を維持します。", "%.1f deg");
		s.generatedProjectionEnd = (std::max)(s.generatedProjectionEnd, s.generatedProjectionStart + 1.f);
		Slider("Slope transition end", s.generatedProjectionEnd, s.generatedProjectionStart + 1.f, 80.f,
			"3方向の重みへ完全に移行する角度です。開始と終了の間は滑らかに混合します。", "%.1f deg");
		Slider("Axis blend sharpness", s.generatedProjectionSharpness, 1.f, 8.f,
			"上げると面が向いている方向の投影に寄ります。低い値では模様が混ざりやすくなります。");
	}

	void DrawGlitterProjection(SandMaterialSettings& s)
	{
		Toggle("Glitter surface-distance correction", s.glitterShapeEnabled,
			"XZ上の中心を固定し、上り下り方向の支持域を縮めて地表上で点の形を整えます。");
		Slider("Glitter shape strength", s.glitterShapeStrength, 0.f, 1.f,
			"地表距離の補正量です。1は傾斜の上限内で完全補正、0は従来の形です。");
		Toggle("Glitter pixel-coverage filter", s.glitterCoverageEnabled,
			"画素の異方的な広がりと面積補償を使い、隣接セルも評価します。距離減衰は維持します。");
		Slider("Coverage filter strength", s.glitterCoverageFilter, 0.f, 1.f,
			"画素の広がりを点の支持域へ反映する量です。0.67は箱形の画素フィルタを近似する値です。");
		Slider("Coverage radius cap", s.glitterCoverageRadiusCap, .28f, .60f,
			"縮小時に広げる反射点の半径上限です。単位はセル幅です。");
		Slider("Coverage footprint limit", s.glitterCoverageFarLimit, .65f, 3.f,
			"このセル幅/画素で点を消します。カメラ深度の距離減衰とは独立です。");
	}

	void DrawGeneratedNormals(SandField& sand, SandMaterialSettings& s, bool& failed)
	{
		bool normalMap = (s.generatedMaps & GeneratedNormal) != 0;
		if (ImGui::Checkbox("Normal map", &normalMap)) s.generatedMaps ^= GeneratedNormal;
		Help("砂粒の微細法線を切り替えます。風紋とGlitterは独立しています。");
		const char* modes[]{ "A: Height-Based Normal", "B: Gaussian / standard mips",
			"C: Gaussian / compensated mips", "D: Gaussian / compensated + adaptive fade",
			"E: Spatially Correlated Normal", "F: Sparse Detail Normal", "G: Multi-Scale Normal" };
		int mode = static_cast<int>(sand.GetGeneratedNormalMode());
		if (Combo("Normal experiment", mode, modes,
			"A: 高さの差分。B: 独立ガウス傾斜、標準Mip。C: 同じ法線のMip補強。D: CにAdaptive Fadeを追加。\n"
			"E: 近傍で相関する傾斜。F: 疎な局所凹凸。G: 広域の傾斜と疎な粒を1枚に合成。"))
			failed = !sand.SetGeneratedNormal(static_cast<GeneratedNormalMode>(mode), sand.GetStrongGeneratedMips());
		const auto normal = sand.GetGeneratedNormalMode();
		if (normal >= GeneratedNormalMode::Spatial)
		{
			const char* variants[]{ "Standard", normal == GeneratedNormalMode::Spatial ? "Wider correlation" :
				normal == GeneratedNormalMode::Sparse ? "Lower density" : "Stronger broad layer" };
			int variant = sand.GetAlternateGeneratedNormal() ? 1 : 0;
			if (Combo("Normal variant", variant, variants,
				"Eは相関距離を広げ、Fは凹凸の配置密度を下げ、Gは広域成分を強めます。生成済みDDSを切り替えます。"))
				failed = !sand.SetGeneratedNormal(normal, sand.GetStrongGeneratedMips(), variant == 1);
		}
		Slider("Normal map strength", s.generatedNormalStrength, 0.f, 2.5f,
			"微細法線の接空間傾斜を増減します。0で微細法線を外します。拡散・鏡面への反映量は照明側でも調整できます。");
	}

	void DrawGeneratedRoughness(SandMaterialSettings& s)
	{
		bool roughnessMap = (s.generatedMaps & GeneratedRoughness) != 0;
		const bool legacy = s.generatedGgxMode == GeneratedGgxMode::LegacyLinked;
		bool ggx = legacy ? roughnessMap : s.generatedGgxMode == GeneratedGgxMode::Enabled;
		bool changed = ImGui::Checkbox("GGX reflection", &ggx);
		Help("GGX反射の有無です。Glitterは独立しています。");
		if (ImGui::Checkbox("Roughness map", &roughnessMap))
		{
			s.generatedMaps ^= GeneratedRoughness;
			changed = true;
		}
		Help("粗さのばらつきを粗さマップから取得します。OFFでは基準の粗さでGGXを計算できます。");
		if (legacy) ImGui::TextUnformatted("Legacy GGX / roughness link");
		const float oldBase = s.generatedBaseRoughness, oldVariation = s.generatedRoughnessVariation;
		Slider("Base roughness", s.generatedBaseRoughness, .24f, 1.f,
			"独立設定時の基準の粗さです。高いほど反射が広く弱くなります。旧連動値を調整すると独立設定になります。");
		Slider("Roughness variation strength", s.generatedRoughnessVariation, 0.f, 1.f,
			"基準の粗さに足すマップのばらつきです。0は均一です。旧連動値を調整すると独立設定になります。");
		if (changed || (legacy && (s.generatedBaseRoughness != oldBase || s.generatedRoughnessVariation != oldVariation)))
			s.generatedGgxMode = ggx ? GeneratedGgxMode::Enabled : GeneratedGgxMode::Disabled;
	}

	void DrawGeneratedDiffuse(SandMaterialSettings& s)
	{
		const char* modes[]{ "1: Original Lighting", "2: Separated Normal Influence",
			"3: Dark Grain Suppression", "4: Combined", "5: Macro Lighting Preservation" };
		int mode = static_cast<int>(s.generatedLightingMode);
		if (Combo("Lighting experiment", mode, modes,
			"Originalは元の微細法線、Separatedは拡散と鏡面を個別調整、Suppressionは暗粒補正、Combinedは両者を併用します。Macroは地形の拡散を保ち、直射と面の向きで微細な拡散差を制限します。"))
			s.generatedLightingMode = static_cast<GeneratedLightingMode>(mode);
		const bool macro = s.generatedLightingMode == GeneratedLightingMode::MacroPreservation;
		const bool separated = s.generatedLightingMode == GeneratedLightingMode::Separated;
		const bool combined = s.generatedLightingMode == GeneratedLightingMode::Combined;
		if (macro || separated || combined)
			Slider("Diffuse normal influence", macro ? s.generatedMacroDiffuseInfluence : s.generatedDiffuseNormalInfluence,
				0.f, 1.f, "拡散における地形法線と微細法線の混合量です。上げると粒の明暗が増えます。Macroでは遮光と面の向きで減衰します。");
		if (macro || combined || s.generatedLightingMode == GeneratedLightingMode::Suppression)
			Slider("Dark grain suppression", macro ? s.generatedMacroDarkGrainSuppression : s.generatedDarkGrainSuppression,
				0.f, 1.f, "微細法線によって地形法線より暗くなった分を補います。0で補正なし、上げると暗い粒が弱まります。");
		if (macro)
			Slider("Macro lighting transition width", s.generatedMacroTransitionWidth, .01f, 1.f,
				"地形法線と光方向の内積に対する遷移幅です。広げると明暗境界付近の微細な拡散差がより広い範囲で減衰します。");
		if (ImGui::Button("Reset lighting experiment"))
		{
			const SandMaterialSettings defaults;
			s.generatedLightingMode = defaults.generatedLightingMode;
			s.generatedDiffuseNormalInfluence = defaults.generatedDiffuseNormalInfluence;
			s.generatedSpecularNormalInfluence = defaults.generatedSpecularNormalInfluence;
			s.generatedDarkGrainSuppression = defaults.generatedDarkGrainSuppression;
			s.generatedMacroDiffuseInfluence = defaults.generatedMacroDiffuseInfluence;
			s.generatedMacroSpecularInfluence = defaults.generatedMacroSpecularInfluence;
			s.generatedMacroDarkGrainSuppression = defaults.generatedMacroDarkGrainSuppression;
			s.generatedMacroTransitionWidth = defaults.generatedMacroTransitionWidth;
		}
		Help("Lighting experimentをOriginalに戻し、拡散、鏡面、暗粒補正、Macroの各係数を既定値に戻します。");
	}

	void DrawGlitterSpecular(SandMaterialSettings& s, bool generated)
	{
		Toggle("Glitter reflection", generated ? s.generatedGlitterEnabled : s.glitterEnabled,
			generated ? "Generated PBR Sandの粒状反射をON/OFFします。拡散・法線・GGXの設定は維持します。" :
			"角度に応じて輝く粒状反射をON/OFFします。診断表示は独立しています。");
		Slider("Glitter strength", s.glitterStrength, 0.f, 6.f, generated ?
			"合成前の線形RGBの粒状反射強度です。ピークの圧縮はGlitter highlight shapingで調整できます。" :
			"合成前の粒状反射の強さです。Legacyでは色合成が明るい下地上で反射を圧縮します。");
		Slider("Glitter density", s.glitterDensity, 0.f, 1.f, "反射候補になるセルの割合です。空間上のセル数はCell frequencyで変えます。");
		Slider("Glitter radius (cell units)", s.glitterRadius, .07f, .28f, "セルの辺を1とした反射点の半径です。上げると点が大きくなります。");
		Slider("Glitter sharpness", s.glitterPower, 32.f, 720.f,
			"粒単体の反射ローブの指数です。上げると狭い角度で光ります。反射面の傾斜範囲はFacet max angleで変えます。",
			"%.0f", ImGuiSliderFlags_Logarithmic);
		Color("Glitter tint", s.glitterColor, "粒状反射の色です。線形加算経路ではこの色をsRGBとして復号します。");

		if (s.glitterPositionJitter < 0.f || s.glitterFacetMaxAngle < 0.f)
			Slider("Glitter randomness (legacy link)", s.glitterRandomness, 0.f, 1.f,
				"従来の連動値です。上げると、Legacyに連動中の位置のばらつき、最大傾斜角、または両方が大きくなります。");

		float jitter = s.glitterPositionJitter < 0.f ? s.glitterRandomness : s.glitterPositionJitter;
		const float initialJitter = jitter;
		Slider("Glitter position jitter", jitter, 0.f, 1.f, "セル内の点の中心位置のみを散らします。0でセル中央、1で最大のばらつきです。");
		if (jitter != initialJitter) s.glitterPositionJitter = jitter;
		ImGui::SameLine();
		if (ImGui::SmallButton("Use legacy jitter")) s.glitterPositionJitter = -1.f;
		Help("旧プリセットのRandomnessから位置のばらつきを求めます。");

		float angle = s.glitterFacetMaxAngle < 0.f ?
			std::atan(.98f * s.glitterRandomness / std::sqrt(2.f)) * (180.f / XM_PI) : s.glitterFacetMaxAngle;
		const float initialAngle = angle;
		Slider("Glitter facet max angle", angle, 0.f, 80.f,
			"地形法線から離れる最大傾斜角です。Legacyでは正方形の対角で最大となり、軸方向はこれより小さくなります。", "%.1f deg");
		if (angle != initialAngle) s.glitterFacetMaxAngle = angle;
		ImGui::SameLine();
		if (ImGui::SmallButton("Use legacy angle")) s.glitterFacetMaxAngle = -1.f;
		Help("旧Randomnessの傾斜範囲を使います。Legacy分布と組み合わせると従来の反射面になります。");

		const char* distributions[]{ "Legacy", "Uniform Disk", "Uniform Cone" };
		int distribution = static_cast<int>(s.glitterDistribution);
		if (Combo("Glitter facet distribution", distribution, distributions,
			"LegacyはXとZの独立な傾斜、Diskは接平面上の円盤に一様、Coneは指定した円錐の立体角に一様です。粒の向きは固定セル乱数で決まります。"))
			s.glitterDistribution = static_cast<GlitterDistribution>(distribution);
		Slider("Glitter cell frequency (per world unit)", s.glitterCellFrequency, .5f, 16.f,
			"水平1ワールド単位のセル数です。上げるとセルは増えますが、同じRadiusでも点は小さくなり、画面上の減衰にも影響します。");

		if (generated) return;
		const char* composites[]{ "Legacy Headroom", "Linear Additive", "Adjustable Headroom" };
		int composite = static_cast<int>(s.glitterComposite);
		if (Combo("Glitter composite", composite, composites,
			"Legacyは従来の表示RGBで反射を圧縮します。Linear Additiveは線形RGBで加算して表示RGBに戻します。Adjustableは2方式の表示結果を混ぜます。加算は白飛びに注意します。"))
			s.glitterComposite = static_cast<GlitterComposite>(composite);
		if (s.glitterComposite == GlitterComposite::AdjustableHeadroom)
			Slider("Glitter headroom mix", s.glitterHeadroomMix, 0.f, 1.f, "0はLegacy、1はLinear Additiveの表示です。明るい下地でも反射が見える量を調整します。");

		const char* diagnostics[]{ "Off", "Candidate cells", "Half-vector alignment", "Footprint fade",
			"View-depth fade", "Reflection before composite (4x)", "Filtered spot coverage", "Light gates (RGB)" };
		int diagnostic = static_cast<int>(s.glitterDiagnostic);
		if (Combo("Glitter diagnostic", diagnostic, diagnostics,
			"候補セル、反射面とハーフベクトルの一致度、各減衰、合成前の反射、被覆を表示します。Light gatesのRGBは光向き・視線向き・PCF可視率です。通常比較はOffにします。"))
			s.glitterDiagnostic = static_cast<GlitterDiagnostic>(diagnostic);
	}

	void DrawGlitterLod(SandMaterialSettings& s)
	{
		Toggle("Glitter footprint fade", s.glitterFootprintFade, "1ピクセルが覆うセル幅で粒を弱めます。OFFでも視点深度の減衰と影は維持されます。");
		if (s.glitterFootprintFade)
		{
			Slider("Glitter footprint fade start", s.glitterFootprintStart, 0.f, 1.99f, "セル単位の画素幅です。上げると縮小時の減衰が始まるまで粒が残ります。");
			s.glitterFootprintEnd = (std::max)(s.glitterFootprintEnd, s.glitterFootprintStart + .01f);
			Slider("Glitter footprint fade end", s.glitterFootprintEnd, s.glitterFootprintStart + .01f, 2.f,
				"セル単位の画素幅がこの値に達すると粒が消えます。上げると遠方で残りやすくなりますが、ちらつきに注意します。");
		}
		Toggle("Glitter distance fade", s.glitterDistanceFade,
			"カメラ座標系の前方深度によって粒を弱めます。カメラから点までの直線距離とは異なります。");
		if (s.glitterDistanceFade)
		{
			bool linked = s.glitterFadeStart < 0.f;
			if (ImGui::Checkbox("Glitter use legacy fade start (45%)", &linked))
				s.glitterFadeStart = linked ? -1.f : .45f * s.glitterFadeEnd;
			Help("ONでは開始深度を終了深度の45%に保ちます。OFFでは独立に設定できます。");
			if (!linked)
				Slider("Glitter fade start (view depth)", s.glitterFadeStart, 0.f, s.glitterFadeEnd - .1f,
					"減衰を始める視点深度です。上げると粒を減衰なしで保つ範囲が広がります。", "%.1f");
			Slider("Glitter fade end (view depth)", s.glitterFadeEnd,
				linked ? 6.f : (std::max)(6.f, s.glitterFadeStart + .1f), 128.f,
				"粒が消える視点深度です。上げると遠方まで粒が残ります。フットプリント減衰は別に適用されます。", "%.1f");
		}
		Slider("Glitter radius expansion", s.glitterRadiusExpansion, 0.f, 2.f,
			"画素フットプリントの二乗に掛ける半径拡張係数です。上げると縮小時に点の支持域を広げます。");
		Slider("Glitter filtered radius cap", s.glitterFilterMaxRadius, .28f, .49f,
			"縮小補正後のセル内半径の上限です。実際の上限は中心のばらつきを加味してセル境界の手前に制限されます。");
		Slider("Glitter area compensation", s.glitterAreaCompensation, 0.f, 1.f,
			"1は旧方式の面積比補償、0.5は部分補償です。下げるほど拡張時の点が明るく残りますが、エネルギー保存とちらつきのバランスを取ってください。");
	}


	void DrawWindRipples(SandField& sand, SandMaterialSettings& s, bool& failed)
	{
		bool enabled = s.rippleEnabled != 0;
		int method = static_cast<int>(s.rippleMethod);
		bool changed = ImGui::Checkbox("Ripple enabled", &enabled);
		Help("既存の砂粒法線に風紋を重ねます。OFFで風紋の追加分が消えます。");
		const char* methods[]{ "B - Procedural Ripple", "C - Warped Normal Map" };
		changed |= Combo("Ripple method", method, methods, "Bは高さ関数の解析勾配、Cは自作DDSと座標変形を使用します。");
		if (changed && !sand.SetSandRippleMode(enabled, static_cast<SandRippleMethod>(method))) failed = true;

		Slider("Ripple wavelength", s.rippleWavelength, .25f, 4.f, "風向に沿った基準間隔です。単位はワールド単位です。", "%.2f");
		Slider("Ripple strength", s.rippleStrength, 0.f, 1.f, "風紋法線の傾きです。0で風紋の凹凸が消えます。");
		Slider("Ripple sharpness", s.rippleSharpness, 0.f, 1.f, "位相を非対称に圧縮し、片側を急にします。");
		Slider("Ripple distortion", s.rippleDistortion, 0.f, 2.f, "稜線の曲がりの最大幅を波の周期単位で調整します。");
		Slider("Ripple variation", s.rippleVariation, 0.f, 1.f, "局所的な波間隔と強さのばらつきです。");
		Slider("Ripple coverage", s.rippleCoverage, 0.f, 1.f, "風紋の出現範囲です。0は消去、1は全面です。");
		Slider("Ripple noise scale", s.rippleNoiseScale, .03f, .8f, "ばらつきの周波数です。下げると曲がり・途切れの間隔が広がります。");
		Slider("Ripple slope fade", s.rippleSlopeFade, 0.f, 1.f, "急斜面での引き延ばしを抑えます。1で地形法線のY成分0.40～0.88に応じて減衰します。");
		Slider("Ripple footprint fade start", s.rippleFootprintStart, .05f, .49f,
			"画素あたりの波数が増えると減衰します。この値から抑制を開始します。");
		s.rippleFootprintEnd = (std::max)(s.rippleFootprintEnd, s.rippleFootprintStart + .01f);
		Slider("Ripple footprint fade end", s.rippleFootprintEnd, s.rippleFootprintStart + .01f, .8f,
			"この波数/画素に達すると風紋を消します。大きすぎると遠方でちらつく場合があります。");

		const auto wind = sand.GetBaseWindDirection();
		float angle = XMConvertToDegrees(std::atan2(wind.y, wind.x));
		if (ImGui::SliderFloat("Base wind preview (XZ)", &angle, -180.f, 180.f, "%.0f deg", ImGuiSliderFlags_AlwaysClamp))
		{
			const float radians = XMConvertToRadians(angle);
			sand.SetBaseWindDirection({ std::cos(radians), std::sin(radians) });
		}
		Help("基本風向の描画プレビューです。0度は+X、90度は+Zへ吹きます。材質プリセットには保存しません。");
	}

	void DrawGeneratedLod(SandField& sand, SandMaterialSettings& s, bool& failed)
	{
		const auto mode = sand.GetGeneratedNormalMode();
		if (mode == GeneratedNormalMode::Compensated || mode == GeneratedNormalMode::Adaptive)
		{
			const char* gains[]{ "1.5x", "2.0x" };
			int gain = sand.GetStrongGeneratedMips() ? 1 : 0;
			if (Combo("Offline mip compensation", gain, gains, "C/D用の生成済みMip補強DDSを選びます。2.0xの方が粗いMipでも傾斜が残り、正のLOD Biasの効果が弱い場合があります。"))
				failed = !sand.SetGeneratedNormal(mode, gain == 1);
		}
		if (mode == GeneratedNormalMode::Adaptive)
		{
			Toggle("Adaptive fade", s.generatedAdaptiveEnabled,
				"D用の減衰です。UVの画面上の異方性と視線の浅さに応じて法線を弱めます。カメラまでの距離に基づくDistance Fadeとは別です。");
			Slider("Adaptive fade start", s.generatedFadeStart, 1.f, 12.f,
				"異方性と視線の浅さから求める指標の減衰開始値です。下げると早く弱まります。");
			s.generatedFadeEnd = (std::max)(s.generatedFadeEnd, s.generatedFadeStart + .1f);
			Slider("Adaptive fade end", s.generatedFadeEnd, s.generatedFadeStart + .1f, 24.f,
				"この指標で微細法線が消えます。上げると強い異方性や浅い視線でも粒が残ります。");
		}
		Slider("Normal Mip LOD Bias", s.generatedNormalMipBias, -1.f, 3.f,
			"正の値は粗いMip、負の値は細かいMipを参照します。対象はNormalのみ。0は通常のサンプリングです。");
		Toggle("Distance Fade", s.generatedDistanceFade,
			"カメラから砂面までのワールド距離で微細法線を弱めます。有効時はフットプリント減衰やAdaptive Fadeと乗算します。");
		if (s.generatedDistanceFade)
		{
			Slider("Distance Fade Start", s.generatedDistanceFadeStart, 0.f, 39.f,
				"距離減衰を始めるワールド距離です。上げると近くの粒を保つ範囲が広がります。", "%.1f");
			s.generatedDistanceFadeEnd = (std::max)(s.generatedDistanceFadeEnd, s.generatedDistanceFadeStart + .1f);
			Slider("Distance Fade End", s.generatedDistanceFadeEnd, s.generatedDistanceFadeStart + .1f, 40.f,
				"距離減衰が完了するワールド距離です。上げると遠くまで粒が残ります。", "%.1f");
		}
	}
}


void DrawIntegratedSandPresets(SandField& sand, SceneInGame* gameplay)
{
	auto* fog = gameplay ? &gameplay->DistanceFog() : nullptr;
	auto* dust = gameplay ? &gameplay->GroundDust() : nullptr;
	auto* sun = gameplay ? &gameplay->Sun() : nullptr;
	namespace Presets = SandScenePresets;
	auto& footprints = sand.Footprints();
	auto& s = footprints.Options();
	const char* algorithms[]{"Triangles","Bilinear","Monotone Bicubic"};
	ImGui::TextWrapped("%s | %s x%d | %s",
		materialNames[static_cast<int>(sand.GetSandMaterialMode())],
		algorithms[static_cast<int>(sand.GetSurfaceInterpolation())], sand.GetSurfaceSubdivision(),
		s.rendering == FootprintRendering::DeformationMap ? "Deformation Map" : "Individual Stamps");
	if (s.rendering == FootprintRendering::DeformationMap && s.enabled)
	{
		const auto& map = footprints.Deformation();
		ImGui::TextWrapped("Map: requested %d / active %d | %s", s.mapResolution, map.Resolution(), map.Status());
	}
	ImGui::Checkbox("Footprints enabled", &s.enabled);
	Help("足跡の生成と描画を切り替えます。表示にはGenerated PBR Sandを使います。");
	if (ImGui::GetContentRegionAvail().x > 280.f) ImGui::SameLine();
	if (ImGui::Button("Clear footprints")) footprints.Clear();
	Help("現在の足跡を消去します。");
	if (sand.GetSandMaterialMode() == SandMaterialMode::GeneratedPbr)
	{
		auto& material = sand.GetSandMaterialSettings();
		bool ripples = material.rippleEnabled != 0;
		if (ImGui::Checkbox("Wind ripples enabled", &ripples))
			materialLoadFailed = !sand.SetSandRippleMode(ripples, material.rippleMethod);
		Help("Generated PBR Sandの風紋だけを切り替えます。環境の基準風向は保持します。");
		if (materialLoadFailed) ImGui::TextWrapped("Could not load the selected sand material resources.");
	}
	if (!ImGui::BeginTabBar("Sandfield preset categories")) return;
	if (ImGui::BeginTabItem("Global Preset"))
	{
		DrawScenePresetTab(sand, Presets::Category::Global, fog, dust, sun);
		ImGui::EndTabItem();
	}
	if (ImGui::BeginTabItem("Sand Material"))
	{
		if (DrawPresets(sand)) materialLoadFailed = false;
		ImGui::EndTabItem();
	}
	if (ImGui::BeginTabItem("Terrain"))
	{
		DrawScenePresetTab(sand, Presets::Category::Terrain);
		ImGui::EndTabItem();
	}
	if (ImGui::BeginTabItem("Footprints"))
	{
		DrawScenePresetTab(sand, Presets::Category::Footprints);
		ImGui::EndTabItem();
	}
	if (ImGui::BeginTabItem("Environment"))
	{
		DrawScenePresetTab(sand, Presets::Category::Environment, fog, dust, sun);
		if (dust && ImGui::TreeNode("Ground dust"))
		{
			auto& s = dust->dust;
			auto& wind = dust->wind;
			auto& appearance = dust->appearance;
			ImGui::Checkbox("Ground dust enabled", &s.enabled);
			Help("地表を流れる砂煙を有効にします。距離フォグの設定とは独立しています。");
			const char* looks[]{"Subtle","Natural","Readable","Strong Wind"};
			constexpr GroundDustFinish lookSettings[]{GroundDustFinish::Subtle,GroundDustFinish::Natural,
				GroundDustFinish::Readable,GroundDustFinish::StrongWind};
			DustPreset("Dust look",*dust,looks,[&](auto& value,size_t i)
				{ ApplyGroundDustLookPreset(value,lookSettings[i]); },
				"Combined、Natural Streamer、Airborne Scatterを設定し、色・照明・濃さを調整します。風、発生量、衝突時の霧散は維持します。");
			ImGui::TextWrapped("Choose a look first, then adjust speed, amount and color.");
			Slider("Wind speed",wind.speed,0.f,8.f,"風下に流れる速さです。単位はワールド単位/秒です。");
			Slider("Spawn rate",s.spawnRate,0.f,8.f,"1秒あたりに発生を試みる砂煙の数です。一つずつの濃さはOpacityで調整します。");
			Slider("Opacity",s.opacity,0.f,.55f,"一つずつの砂煙の濃さです。");
			const char* colors[]{"Legacy","Sand Color","Light Sand","Dust Color","Custom Color"};
			int colorMode = static_cast<int>(dust->color.mode);
			if (ImGui::Combo("Color preset",&colorMode,colors,static_cast<int>(std::size(colors))))
			{
				const auto custom = dust->color.custom;
				dust->color = MakeGroundDustColor(static_cast<GroundDustColorMode>(colorMode));
				dust->color.custom = custom;
			}
			Help("Custom Colorでは任意色を指定します。ほかの方式へ切り替えると明るさと地表色の混合を既定値に戻します。");
			static bool invalidHex = false;
			if (dust->color.mode == GroundDustColorMode::Custom)
			{
				auto& rgb = dust->color.custom;
				if (ImGui::ColorEdit3("Custom color",&rgb.x,ImGuiColorEditFlags_NoInputs|ImGuiColorEditFlags_InputRGB))
					invalidHex = false;
				const auto byte = [](float f) { return static_cast<int>(std::lround(f*255.f)); };
				int bytes[]{byte(rgb.x),byte(rgb.y),byte(rgb.z)};
				if (ImGui::InputInt3("RGB (0-255)",bytes))
				{
					rgb = {std::clamp(bytes[0],0,255)/255.f,std::clamp(bytes[1],0,255)/255.f,
						std::clamp(bytes[2],0,255)/255.f};
					invalidHex = false;
				}
				char hex[32]{};
				std::snprintf(hex,sizeof(hex),"#%02X%02X%02X",static_cast<unsigned>(byte(rgb.x)),
					static_cast<unsigned>(byte(rgb.y)),static_cast<unsigned>(byte(rgb.z)));
				if (ImGui::InputText("Hex (#RRGGBB)",hex,sizeof(hex)))
					invalidHex = !ParseGroundDustHex(hex,rgb);
				Help("#に続く6桁の16進数がそろうと反映します。");
				if (invalidHex) ImGui::TextUnformatted("Invalid #RRGGBB. Color unchanged.");
			}
			else if (dust->color.mode != GroundDustColorMode::Legacy)
				Slider("Color lift",dust->color.lift,0.f,.50f,"砂煙の色を明るくします。光源の強度や影は変えません。");
			const auto velocity = gameplay->CurrentWind();
			ImGui::Text("Puffs: %zu | Wind XZ: %.2f, %.2f", gameplay->DustMotion().Puffs().size(), velocity.x, velocity.y);
			if (s.enabled && !gameplay->IsGroundDustActive())
				ImGui::TextWrapped("Ground dust draw pass inactive");
			if (ImGui::TreeNode("Advanced dust settings"))
			{
				if (ImGui::TreeNode("Component comparisons"))
				{
					ImGui::TextWrapped("Component presets replace the listed settings. Apply Dust look first for a complete comparison.");
					DrawGroundDustPresets(*dust);
					ImGui::TreePop();
				}
				if (ImGui::TreeNode("Wind variation and lifetime"))
				{
					Slider("Wind variation",wind.variation,0.f,.60f,"風速の緩やかな周期変動の割合です。");
					Slider("Gust speed",wind.gust,0.f,6.f,"突風で追加する最大速度です。0で無効になります。");
					Slider("Lifetime",s.lifetime,2.f,15.f,"消えるまでの秒数の目安です。まとまりごとにばらつきます。");
					if (ImGui::TreeNode("Wind preset files"))
					{
						DrawScenePresetTab(sand,Presets::Category::GroundDust,nullptr,dust);
						ImGui::TreePop();
					}
					ImGui::TreePop();
				}
				DrawGroundDustMovement(dust->movement,s);
				if (ImGui::TreeNode("Shape and density"))
				{
					Slider("Length",s.length,1.f,8.f,"風に沿う横幅です。障害物を避ける余白にも影響します。");
					Slider("Height",s.height,.15f,2.f,"砂煙のリボンの厚みです。");
					if (appearance.mode != GroundDustAppearanceMode::Baseline)
					{
						Slider("Streak elongation",appearance.elongation,1.f,3.25f,"長さを保ったまま横幅を細くします。");
						Slider("Streak meander",appearance.meander,0.f,1.f,"風向に沿う筋の中心が左右に曲がる量です。");
						if (appearance.mode == GroundDustAppearanceMode::FlowingStreamer)
							Slider("Internal flow speed",appearance.flowSpeed,0.f,2.f,"筋の中の濃淡が風下へ移る速さです。0で流動を停止します。");
						Slider("Noise scale",appearance.noiseScale,.4f,2.5f,"上げるほど筋の中の密度変化が細かくなります。");
						DrawGroundDustDensity(appearance);
					}
					ImGui::TreePop();
				}
				if (ImGui::TreeNode("Color and lighting"))
				{
					if (dust->color.mode != GroundDustColorMode::Legacy && dust->color.mode != GroundDustColorMode::Custom)
					{
						Slider("Sand color mix",dust->color.materialMix,0.f,1.f,"地形マテリアルの代表色を混ぜる割合です。");
					}
					if (dust->lighting.mode != GroundDustLightMode::Legacy)
						Slider("Lighting strength",dust->lighting.strength,0.f,1.f,"選んだ環境光、影の緩和、散乱の強さです。");
					if (dust->color.mode == GroundDustColorMode::Legacy && dust->lighting.mode == GroundDustLightMode::Legacy)
						ImGui::TextUnformatted("Legacy color and lighting");
					ImGui::TreePop();
				}
				if (ImGui::TreeNode("Airborne deformation"))
				{
					if (dust->airborne.mode == GroundDustAirMode::Off) ImGui::TextUnformatted("Airborne deformation is off");
					else if (dust->airborne.mode == GroundDustAirMode::Dissolve)
					{
						auto& air = dust->airborne;
						Slider("Dissolve gap",air.dissolveGap,.10f,1.50f,"Ground clearanceを超えてさらに必要な地表との距離です。");
						Slider("Dissolve delay",air.dissolveDelay,0.f,.80f,"離隔状態が始まってから霧散を開始するまでの秒数です。");
						Slider("Dissolve time",air.dissolveSeconds,.10f,2.f,"霧散し始めた断面が完全に消えるまでの秒数です。");
						Slider("Scatter strength",air.spread,0.f,.70f,"霧散する部分の輪郭を崩して薄く広げます。0で透明度だけが変化します。");
					}
					else
					{
						Slider("Bend amount",dust->airborne.bend,0.f,1.10f,"断面の最大変位です。移動中心や衝突位置は変更しません。");
						Slider("Bend response",dust->airborne.response,2.f,12.f,"変形が目標位置へ近づく速さです。");
						if (dust->airborne.mode == GroundDustAirMode::Sampled)
							Slider("Airborne spread",dust->airborne.spread,0.f,.70f,"浮いた部分で密度を薄く広げます。");
					}
					ImGui::TreePop();
				}
				DrawGroundDustDispersal(dust->movement);
				ImGui::TreePop();
			}
			DrawGroundDustDiagnostics(*gameplay,sand);
			ImGui::TreePop();
		}
		if (fog && ImGui::TreeNode("Distance fog"))
		{
			ImGui::Checkbox("Distance fog enabled", &fog->enabled);
			Help("距離フォグを有効にします。砂煙も無効な場合は従来の描画順です。");
			ImGui::ColorEdit3("Fog color", &fog->color.x);
			Help("遠くの地形や空へ混ぜる表示色です。濃度を上げるとこの色に近付きます。");
			ImGui::SliderFloat("Density", &fog->density, 0.f, .10f, "%.3f / unit", ImGuiSliderFlags_AlwaysClamp);
			Help("距離1ワールド単位あたりの減衰率です。0で効果がなく、上げるほど短い距離で霞みます。");
			ImGui::SliderFloat("Start distance", &fog->start, 0.f, 80.f, "%.1f units", ImGuiSliderFlags_AlwaysClamp);
			Help("近景を保護するカメラからの距離です。この内側では減衰しません。");
			ImGui::TextUnformatted(gameplay->IsDistanceFogActive() ? "Active" : "Inactive");
			Help("有効・正の密度でも画面深度やシェーダーを確保できない場合は従来描画を使用します。");
			ImGui::TreePop();
		}
		if (sun && ImGui::TreeNode("Sky sun"))
		{
			const char* names[]{"Off","Subtle","Clear","Desert Sun","Desert Starburst","Desert Flare","Cinematic Desert"};
			DustPreset("Sun preset",*sun,names,[](auto& value,size_t i)
				{ value = MakeSkySunSettings(static_cast<SkySunPreset>(i)); },
				"方向は平行光源から取得します。調整値はEnvironment／Globalプリセットで保存できます。");
			ImGui::Checkbox("Sun enabled",&sun->enabled);
			if (ImGui::TreeNode("Sun details"))
			{
				Slider("Angular diameter",sun->diameter,.25f,2.8f,"太陽の円盤直径を度数で指定します。","%.2f deg");
				ImGui::ColorEdit3("Sun color",&sun->color.x);
				Slider("Sun brightness",sun->brightness,0.f,1.f,"円盤を空色から太陽色へ混ぜる強さです。");
				Slider("Halo strength",sun->halo,0.f,.55f,"円盤の周囲に描く薄いにじみの強さです。");
				auto& fx = sun->effects;
				Slider("Outer glow radius",fx.glowRadius,0.f,14.f,"広いグローの半径です。0で外側のグローを消します。","%.1f deg");
				Slider("Outer glow strength",fx.glowStrength,0.f,.65f,"外周の暖かい光を空色に混ぜる強さです。");
				Slider("Starburst length",fx.rayLength,0.f,14.f,"十字の片側の長さです。","%.1f deg");
				Slider("Starburst width",fx.rayWidth,.04f,.60f,"光条の中心付近の幅です。","%.2f deg");
				Slider("Starburst strength",fx.rayStrength,0.f,.85f,"光条の濃さです。0で光条を消します。");
				Slider("Lens flare strength",fx.flareStrength,0.f,.75f,"深度で遮蔽する光輪・ゴーストの濃さです。0で無効になります。");
				ImGui::TreePop();
			}
			const auto direction = Renderer::GetLightDirection();
			const float horizontal = std::hypot(direction.x,direction.z);
			if (std::hypot(horizontal,direction.y) >= .01f)
			{
				float azimuth = XMConvertToDegrees(std::atan2(-direction.z,-direction.x));
				if (azimuth < 0.f) azimuth += 360.f;
				ImGui::Text("Sun azimuth %.1f deg | elevation %.1f deg",azimuth,
					XMConvertToDegrees(std::atan2(-direction.y,horizontal)));
			}
			ImGui::TreePop();
		}
		if (ImGui::TreeNode("Environment details"))
		{
			const auto wind = sand.GetBaseWindDirection();
			float angle = XMConvertToDegrees(std::atan2(wind.y, wind.x));
			if (angle < 0.f) angle += 360.f;
			ImGui::TextWrapped("Base wind direction (XZ): %.3f, %.3f", wind.x, wind.y);
			if (ImGui::SliderFloat("Azimuth", &angle, 0.f, 360.f, "%.1f deg", ImGuiSliderFlags_AlwaysClamp))
			{
				const float radians = XMConvertToRadians(angle);
				sand.SetBaseWindDirection({ std::cos(radians), std::sin(radians) });
			}
			Help("ワールド+Xから+Zへ測る度数です。風紋と環境砂煙が参照する基準風向を変えます。");
			ImGui::TreePop();
		}
		ImGui::EndTabItem();
	}
	ImGui::EndTabBar();
}

void DrawSandMaterialComparison(SandField& sand)
{
	auto& failed = materialLoadFailed;
	auto& s = sand.GetSandMaterialSettings();

	const bool materialOpen = ImGui::CollapsingHeader("Material / Texture", ImGuiTreeNodeFlags_None);
	if (materialOpen)
	{
		int mode = static_cast<int>(sand.GetSandMaterialMode());
		if (Combo("Sand material", mode, materialNames, "砂地形の描画方式を切り替えます。他方式の調整値もプリセットには保存されます。"))
			failed = !sand.SetSandMaterialMode(static_cast<SandMaterialMode>(mode));
	}
	const auto selected = sand.GetSandMaterialMode();
	const bool procedural = selected == SandMaterialMode::Procedural;
	const bool triplanar = selected == SandMaterialMode::Triplanar;
	const bool detail = selected == SandMaterialMode::DetailNormal;
	const bool stable = selected == SandMaterialMode::StableGranular;
	const bool soft = selected == SandMaterialMode::SoftSpecular;
	const bool glitter = selected == SandMaterialMode::Glitter;
	const bool generated = selected == SandMaterialMode::GeneratedPbr;

	if (materialOpen)
	{
		if (selected != SandMaterialMode::Legacy && !generated)
			Color("Base sand color", s.color, "砂のベース色です。");
		if (procedural || triplanar)
		{
			Slider("Grain color strength", s.grainStrength, 0.f, .8f, "微細な粒模様から色へ加える変化量を増減します。");
			Slider("Broad color variation", s.mottleStrength, 0.f, .4f, "粒より低い周波数のゆるやかな色むらを増減します。");
		}
		if (triplanar) DrawTriplanar(sand, s);
		if (procedural)
		{
			Slider("3D grain frequency (per world unit)", s.noiseFrequency, 4.f, 80.f,
				"3Dノイズのワールド周波数です。上げると粒が細かくなり、画面上の減衰にも影響します。");
			Slider("3D grain strength", s.noiseStrength, 0.f, 1.f, "3Dノイズの粒成分の色と傾きの振幅を増減します。");
		}
		if (detail)
			Slider("Normal tile size (world units)", s.detailTileSize, .5f, 8.f, "法線タイルのワールド寸法です。上げると凹凸模様が大きくなります。");
		if (stable)
		{
			Slider("Grain radius (cell units)", s.stableRadius, .45f, 1.4f, "粒を評価するボリューム内の半径を変えます。");
			Slider("Grain distribution warp", s.stableIrregularity, 0.f, 1.5f, "座標のゆがみによる粒の配置の不規則さを増減します。");
			Slider("Grain color contrast", s.stableGrainColor, 0.f, .30f, "粒とその周囲の色差を増減します。");
			Slider("Broad color variation", s.stableMottle, 0.f, .18f, "ワールドXZの低周波な色むらを増減します。");
			Slider("XZ frequency (cells per unit)", s.stableXZFrequency, 2.f, 20.f, "水平面の模様の密度です。上げると水平の粒が細かくなります。");
			Slider("Y frequency (0 = anchored XZ)", s.stableYFrequency, 0.f, 20.f,
				"ワールドY方向の模様の周波数です。0ではYの変形に対して模様をXZに固定します。");
		}
		if (generated)
		{
			DrawGeneratedTextures(sand, s, failed);
			if (ImGui::TreeNode("Slope projection"))
			{
				DrawSlopeProjection(s);
				ImGui::TreePop();
			}
		}
	}

	if ((procedural || triplanar || detail || stable || generated) && ImGui::CollapsingHeader("Normal Detail"))
	{
		if (procedural || triplanar)
			Slider("Micro normal strength (0 = off)", s.normalStrength, 0.f, .6f, "微細勾配による法線の傾きです。0で傾きの追加を止めます。");
		if (detail)
			Slider("Detail normal strength (0 = Solid Color)", s.detailNormalStrength, 0.f, 1.f,
				"法線テクスチャによる細かな陰影の強さです。0ではSolid Colorと同じ描画経路になります。");
		if (stable)
			Slider("Grain normal strength", s.stableNormal, 0.f, 1.5f, "ボリュームの粒の勾配が拡散に作る微細な陰影を増減します。");
		if (generated) DrawGeneratedNormals(sand, s, failed);
	}

	if (generated && ImGui::CollapsingHeader("Diffuse Lighting"))
		DrawGeneratedDiffuse(s);

	if ((soft || glitter || generated) && ImGui::CollapsingHeader("Specular Lighting"))
	{
		if ((glitter || generated) && ImGui::TreeNode("Glitter reflection controls"))
		{
			DrawGlitterSpecular(s, generated);
			if (generated && ImGui::TreeNode("Glitter highlight shaping"))
			{
				Slider("Glitter spot tightness", s.glitterTightness, 0.f, 1.f,
					"粒の半径を絞ります。0は従来、1ではコアの半径が35%になります。縮小時は画素フィルタの広がりを保ちます。");
				Slider("Glitter peak preservation", s.glitterPeakPreservation, 0.f, 1.f,
					"0は従来の圧縮です。上げると明るい粒が反射色へ近づきます。上限へは滑らかに近づけます。");
				Slider("GGX reduction at glints", s.glitterGgxSeparation, 0.f, 1.f,
					"粒の反射が強い画素だけGGXを弱めます。面反射を全体で切る比較にはGGX reflectionをOFFにします。");
				ImGui::TreePop();
			}
			ImGui::TreePop();
		}
		if (generated)
		{
			DrawGeneratedRoughness(s);
			Slider("GGX reflection strength", s.generatedReflectionStrength, 0.f, 4.f,
				"GGX反射項の強さです。0ではGGX反射を加えません。");
			const auto lighting = s.generatedLightingMode;
			const bool macro = lighting == GeneratedLightingMode::MacroPreservation;
			if (macro || lighting == GeneratedLightingMode::Separated || lighting == GeneratedLightingMode::Combined)
				Slider("Specular normal influence", macro ? s.generatedMacroSpecularInfluence : s.generatedSpecularNormalInfluence,
					0.f, 1.f, "GGXへ渡す法線の混合量です。0は地形法線、1は微細法線。拡散の設定とは独立です。");
		}
		else
		{
			Toggle("Soft specular enabled", glitter ? s.glitterSoftEnabled : s.specularEnabled, "砂面全体の柔らかな鏡面反射をON/OFFします。");
			Slider("Specular strength", glitter ? s.glitterSoftStrength : s.specularStrength, 0.f, 3.f, "柔らかな鏡面反射の加算強度です。");
			Slider("Specular exponent (lower = broader)", glitter ? s.glitterSoftPower : s.specularPower, 2.f, 96.f,
				"反射ローブの指数です。下げると広く、上げると狭くなります。", "%.1f", ImGuiSliderFlags_Logarithmic);
			if (soft) Color("Specular tint", s.specularColor, "柔らかな鏡面反射に掛ける色です。Glitterの柔らかな反射でも共有します。");
		}
	}

	if ((detail || stable || glitter || generated) && ImGui::CollapsingHeader("LOD / Fade"))
	{
		if (detail)
		{
			Slider("Detail fade end (view depth)", s.detailFadeEnd, 6.f, 60.f, "微細法線を消す視点深度です。上げると遠方まで法線が残ります。");
			Slider("Extra mip blur (LOD bias)", s.detailMipBias, 0.f, 2.f, "Detail Normalの微分に倍率を掛け、上げるほど粗いMipを参照します。");
		}
		if (stable)
			Slider("Grain fade end (view depth)", s.stableFadeEnd, 8.f, 100.f, "ボリュームの粒成分を消す視点深度です。上げると遠方まで粒が残ります。");
		if ((glitter || generated) && ImGui::TreeNode("Glitter fade and filtering"))
		{
			DrawGlitterLod(s);
			if (generated) DrawGlitterProjection(s);
			ImGui::TreePop();
		}
		if (generated) DrawGeneratedLod(sand, s, failed);
	}
	if (generated && ImGui::CollapsingHeader("Wind Ripples"))
		DrawWindRipples(sand, s, failed);
	if (failed) ImGui::TextUnformatted("Could not load the material. Previous selection is active.");
	const float fps = ImGui::GetIO().Framerate;
	ImGui::Text("%.1f FPS / %.2f ms", fps, fps > 0.f ? 1000.f / fps : 0.f);
}
#endif
