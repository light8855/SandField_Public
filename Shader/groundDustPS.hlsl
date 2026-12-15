#include "common.hlsl"
#include "sceneDepthMath.hlsli"
#include "groundDustIO.hlsli"
#include "shadowSampling.hlsli"

Texture2D<float> CameraDepth : register(t10);

float DustHash(float2 p)
{
	float3 q = frac(p.xyx * float3(0.1031,0.1099,0.0967));
	q += dot(q,q.yzx + 33.33);
	return frac((q.x + q.y) * q.z);
}

float DustNoise(float2 p)
{
	float2 cell = floor(p), f = frac(p);
	f = f*f*(3.0-2.0*f);
	return lerp(lerp(DustHash(cell),DustHash(cell + float2(1,0)),f.x),
		lerp(DustHash(cell + float2(0,1)),DustHash(cell + 1.0),f.x),f.y);
}

float BaselineDensity(float2 uv, float3 motion)
{
	float2 flow = uv * float2(2.7,1.4) + float2(motion.z - 0.52*motion.y,0.31*motion.z);
	float billow = DustNoise(flow);
	float streak = DustNoise(flow * float2(1.55,2.65) + float2(0.0,0.25*abs(motion.y)));
	// 輪郭と内部濃淡を別々に作り、長手方向に薄くちぎれる形を作る。
	float outline = abs(uv.x) * (0.60 + 0.25*abs(uv.x)) + abs(uv.y+0.18) * 0.85;
	float envelope = 1.0 - smoothstep(0.40, 0.98, outline + 0.36*(billow-0.50));
	float border = (1.0 - smoothstep(0.78,1.0,abs(uv.x))) * (1.0 - smoothstep(0.77,1.0,abs(uv.y)));
	return motion.x * border * envelope * (0.24 + 0.76*billow) * (0.42 + 0.58*streak);
}

float FilteredDustNoise(float2 p)
{
	const float2 footprint = fwidth(p);
	return lerp(DustNoise(p),0.5,smoothstep(0.30,0.95,max(footprint.x,footprint.y)));
}

float StreamerDensity(float2 uv, float3 motion)
{
	const float scale = DustAppearance.z;
	const float t = DustBaseWindMode.z == 2.0 ? motion.y * DustAppearance.y : 0.0;
	const float seed = motion.z;
	// 広い蛇行と粒の濃淡を別の速度で進め、短い周期の反復を避ける。
	const float bend = FilteredDustNoise(float2(uv.x * 1.08 - t * 0.18, seed * 0.17 + t * 0.06) + seed);
	const float center = (bend - 0.5) * DustAppearance.x * 0.64;
	const float broad = FilteredDustNoise(float2((uv.x - t * 0.34) * 2.0,uv.y * 2.7) * scale + seed);
	const float across = uv.y - center;
	const float fine = FilteredDustNoise(float2((uv.x - t * 0.68) * 3.75,across * 9.0 + broad * 0.6) *
		scale + float2(seed * 1.41,seed * .71));
	const float width = 0.27 + 0.30 * broad;
	const float edge = max(0.20, fwidth(across));
	const float body = 1.0 - smoothstep(width * 0.35,min(0.82,width + edge),abs(across));
	const float margin = 1.0 - smoothstep(0.62,0.99,abs(uv.y));
	const float end = smoothstep(-1.0,-0.48,uv.x) * (1.0 - smoothstep(0.24,1.0,uv.x));
	const float density = (0.28 + 0.72 * broad) * (0.47 + 0.53 * fine);
	return motion.x * body * margin * end * density;
}

float IrregularDensity(float2 uv, float3 motion)
{
	const float seed = motion.z;
	const float time = DustBaseWindMode.z == 2.0 ? motion.y*DustAppearance.y : 0.0;
	const float scale = DustAppearance.z;
	const float variant = lerp(1.0,0.81+0.38*DustHash(float2(seed,17.0)),DustDetail.x);
	const float x = uv.x * variant;
	const float bend = FilteredDustNoise(float2(x*1.08-time*.18,seed*.17+time*.06)+seed);
	const float across = uv.y-(bend-.5)*DustAppearance.x*.64;
	const float broad = FilteredDustNoise(float2((x-time*.34)*2.0,uv.y*2.7)*scale+seed);
	const float fine = FilteredDustNoise(float2((x-time*.68)*3.75,across*9.0+broad*.6)*scale+float2(seed*1.41,seed*.71));
	// 区切りと輪郭は別のスケールで評価し、砂煙全体の向きや長さを振動させない。
	const float segment = FilteredDustNoise(float2((x-time*.28)*4.6*scale,seed*.41+time*.07));
	const float rough = (fine-.5)*.40*DustVariation.w;
	const float width = clamp((.27+.30*broad)*variant + (segment-.5)*.6*DustVariation.x,.12,.62);
	const float layerWidth = DustLayers.z > 0.0 ? DustLayers.y : 1.0;
	const float edge = max(.20,fwidth(across*layerWidth));
	const float body = 1.0-smoothstep(width*.32,min(.88,width+edge),abs(across*layerWidth+rough));
	const float ends = smoothstep(-1.0,-.42,x+rough)*(1.0-smoothstep(.20,1.0,x-rough));
	const float margin = (1.0-smoothstep(.68,.995,abs(uv.y)))*(1.0-smoothstep(.81,.995,abs(uv.x)));
	const float floorDensity = (1.0-DustVariation.z)*(1.0-DustVariation.z);
	const float gaps = lerp(floorDensity,1.0,smoothstep(.24,.62,segment));
	const float density = (.28+.72*broad)*(.47+.53*fine) *
		lerp(1.0,.38+1.26*segment,DustVariation.y);
	const float core = saturate(body*density*gaps*DustLayers.x);
	float haze = 0.0;
	[branch] if (DustLayers.z > 0.0)
	{
		const float edgeStart = lerp(.40,.16,DustLayers.w);
		haze = (1.0-smoothstep(edgeStart,.98,abs(across+rough*.65))) *
			(.32+.68*broad) * DustLayers.z;
	}
	return motion.x * margin * ends * (1.0-(1.0-core)*(1.0-haze));
}

float ProgressiveDensity(float alpha, DustPixel input)
{
	const float progress = input.dispersal.x;
	const float2 uv = input.uv;
	const float dissolve = smoothstep(.01,.45,progress)*(1.0-smoothstep(.66,1.0,progress));
	const float grains = FilteredDustNoise(float2(uv.x*4.6-progress*1.25,uv.y*5.1)+input.motion.z);
	const float edge = lerp(1.27,-1.20,input.dispersal.y)+(grains-.5)*.42*dissolve;
	const float keep = 1.0-smoothstep(edge-.20,edge+.07,uv.x);
	float haze = 0.0;
	[branch] if (input.dispersal.z > 0.0)
	{
		// 接触部分の近くだけに薄い砂を残す。描画範囲は元のカード内に収める。
		const float across = abs(uv.y+(grains-.5)*.22);
		const float spread = lerp(.34,.97,input.dispersal.z*dissolve);
		const float side = 1.0-smoothstep(spread*.26,spread,across);
		const float nearFront = 1.0-smoothstep(.06,.43+.23*input.dispersal.z,abs(uv.x-edge));
		const float margin = (1.0-smoothstep(.70,.99,abs(uv.x)))*(1.0-smoothstep(.77,.99,abs(uv.y)));
		haze = side*nearFront*margin*input.dispersal.w*dissolve*(.19+.81*grains);
	}
	return min(input.motion.x,alpha*keep+input.motion.x*haze)*(1.0-smoothstep(.76,1.0,progress));
}

float AirborneDensity(float alpha, DustPixel input)
{
	const float progress = input.ribbon.z;
	const float remain = 1.0-smoothstep(0.0,1.0,progress);
	const float strength = input.ribbon.y;
	[branch] if (strength > 0.0)
	{
		const float2 uv = input.uv;
		// 既存の筋を局所的に崩し、カードの内側にだけ薄い砂を残す。
		const float grains = FilteredDustNoise(float2(uv.x*4.6-input.motion.y*.51,uv.y*5.1)+input.motion.z);
		const float breakup = smoothstep(.06,.52,progress) * strength;
		const float width = lerp(.42,.90,breakup);
		const float edge = 1.0-smoothstep(width*.33,width,abs(uv.y+(grains-.5)*.16));
		const float ends = 1.0-smoothstep(.57,1.0,abs(uv.x));
		const float haze = input.motion.x * .25 * breakup * edge * ends * (.25+.75*grains);
		return min(input.motion.x,alpha*(1.0-breakup*(1.0-.60*grains))+haze)*remain;
	}
	return alpha*remain;
}

float4 main(DustPixel input) : SV_Target
{
	float2 uv = input.uv;
#ifdef SAND_DUST_DIAGNOSTICS
	// 通常の濃淡・フェード・照明から独立した中心マーカー。
	[branch] if (DustPassOptions.z == 1.0)
	{
		bool cross = (abs(uv.x) < 0.05 && abs(uv.y) < 0.85) ||
			(abs(uv.y) < 0.25 && abs(uv.x) < 0.38);
		const float3 marker = input.terrain < 0.0 ? float3(1.0,0.27,0.06) : float3(0.85,0.02,0.6);
		return float4(cross ? float3(1.0,1.0,0.1) : marker,1.0);
	}
#endif
	float alpha;
	[branch] if (DustBaseWindMode.z == 0.0) alpha = BaselineDensity(uv,input.motion);
	else
	{
		const bool localDissolve = DustAirAndLight.x == 3.0;
		const float spread = localDissolve ? 0.0 : input.ribbon.y;
		const float2 shapeUV = float2(uv.x,uv.y*(1.0-.32*spread));
		[branch] if (DustDetail.y != 0.0) alpha = IrregularDensity(shapeUV,input.motion);
		else alpha = StreamerDensity(shapeUV,input.motion);
		if (spread > 0.0) alpha *= (1.0-.28*spread)*(1.0-smoothstep(.81,.995,abs(uv.y)));
		[branch] if (localDissolve && input.dispersal.x < 0.0) alpha = AirborneDensity(alpha,input);
		const float tipFade = input.terrain < 0.0 ? -input.terrain-1.0 : input.terrain;
		if (tipFade < 1.0) alpha *= lerp(1.0,tipFade,smoothstep(0.12,0.96,uv.x));
	}
	[branch] if (input.dispersal.x >= 0.0)
	{
		alpha = ProgressiveDensity(alpha,input);
		if (DustAirAndLight.x == 3.0) alpha *= 1.0-smoothstep(0.0,1.0,input.ribbon.z);
	}
	alpha *= input.ribbon.x;
#ifdef SAND_DUST_DIAGNOSTICS
	if (DustPassOptions.z != 3.0)
#endif
		clip(alpha - 0.002);
	float soft = 1.0;
	[branch] if (DustPassOptions.x != 0.0)
	{
		float raw = CameraDepth.Load(int3(int2(input.position.xy),0));
		float sceneZ = ScreenToView(input.position.xy,raw,DustDepthParameters.xy,DustInverseProjection).z;
		soft = smoothstep(0.0,DustDepthParameters.z,sceneZ-input.viewPosition.z);
	}
#ifdef SAND_DUST_DIAGNOSTICS
	if (DustPassOptions.z == 2.0)
		return float4(1.0 - soft,soft,0.08,1.0);
	if (DustPassOptions.z == 3.0)
	{
		// 元のカード上に残存率を表示し、不透明化しても霧散の前線を読めるようにする。
		const float remaining = 1.0-smoothstep(0.0,1.0,input.ribbon.z);
		const float3 color = lerp(float3(.85,.13,.05),float3(.08,.91,.63),remaining);
		return float4(color,soft*input.ribbon.x*.88);
	}
#endif
	alpha *= soft;
	clip(alpha - 0.002);

	float3 color = DustTint.rgb;
#ifdef SAND_DUST_DIAGNOSTICS
	[branch] if (DustPassOptions.y != 0.0)
#endif
	{
		float visible = CalculateShadowVisibility(input.nearShadow,input.farShadow,input.viewPosition.z);
		if (ShadowEnabled != 0 && ShadowStrength > 0.0)
			visible = saturate(1.0 + (visible - 1.0) / ShadowStrength);
		float3 toEye = normalize(-input.viewPosition);
		float3 lightTravel = normalize(mul(float4(Light.Direction.xyz,0.0),View).xyz);
		float forward = pow(saturate(dot(toEye,lightTravel)),4.0);
		float3 indirect = 0.46 + 0.5 * Light.Ambient.rgb;
		float scatter = 0.44 + 0.32*forward;
		// 完全遮光時の直射は0のまま。環境光と透過を分けて比較する。
		if (DustAirAndLight.y == 1.0) indirect += DustAirAndLight.z*(.10+.30*saturate(Light.Ambient.rgb));
		else if (DustAirAndLight.y == 2.0) visible = lerp(visible,sqrt(saturate(visible)),DustAirAndLight.z);
		else if (DustAirAndLight.y == 3.0)
		{
			float cosine = saturate(dot(toEye,lightTravel));
			scatter += DustAirAndLight.z*.32*cosine*cosine;
		}
		float3 direct = Light.Enable ? saturate(Light.Diffuse.rgb * 0.50) * visible * scatter : 0.0;
		color *= saturate(indirect + direct);
	}
	float transmittance = DistanceTransmittance(length(input.viewPosition),DustFogColorDensity.w,DustFogStart.x);
#ifdef SAND_DUST_DIAGNOSTICS
	if (DustPassOptions.w != 0.0) alpha = 1.0;
#endif
	return float4(lerp(DustFogColorDensity.rgb,color,transmittance),alpha);
}
