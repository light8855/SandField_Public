// 距離と局所座標に関する微分を一緒に返す。
float3 SandPrintEllipse(float2 q, float2 center, float2 radius, float2 sweep, float2 rotation)
{
	// 回転で楕円の中心が動く分も距離場に含める。軸は区間中央の向きを使う。
	const float2 swing = rotation * center.yx;
	float2 v = (q - center + swing) / radius;
	const float2 path = (sweep + 2.0*swing) / radius;
	v -= path*saturate(dot(v,path)/max(dot(path,path),1e-6));
	const float d = max(length(v), 1e-4);
	return float3(d - 1.0, v / (radius * d));
}

float3 SandPrintUnion(float3 a, float3 b)
{
	const float width = .21;
	const float mixAmount = saturate(.5 + .5 * (b.x - a.x) / width);
	return lerp(b, a, mixAmount) - float3(width * mixAmount * (1.0 - mixAmount), 0, 0);
}

float3 SandPrintShape(float2 q, float code, float mode, float2 sweep, float2 rotation)
{
	const float side = code < 0.0 ? -1.0 : 1.0;
	float3 shape = 0.0;
	[branch]
	if (abs(code) < 1.5)
	{
		[branch]
		if (mode > .5)
		{
			// 左右の土踏まずを反転し、丸いかかと、細い中足部、広いつま先をつなぐ。
			const float3 heel = SandPrintEllipse(q,float2(-side*.10,-.61),float2(.59,.38),sweep,rotation);
			const float3 arch = SandPrintEllipse(q,float2(side*.14,-.22),float2(.54,.49),sweep,rotation);
			const float3 fore = SandPrintEllipse(q,float2(side*.02,.43),float2(.85,.54),sweep,rotation);
			shape = SandPrintUnion(heel,SandPrintUnion(arch,fore));
			if (mode > 1.5)
			{
				// 詳細形状では、実モデルの外側の張りと、つま先の丸みを別の曲線でつなぐ。
				const float3 outer = SandPrintEllipse(q,float2(side*.31,.25),float2(.58,.37),sweep,rotation);
				const float3 toe = SandPrintEllipse(q,float2(-side*.15,.62),float2(.61,.37),sweep,rotation);
				shape = SandPrintUnion(SandPrintUnion(heel,arch),SandPrintUnion(outer,SandPrintUnion(fore,toe)));
			}
		}
		else
		{
			// かかとが細い丸角の靴底。土踏まずを左右で反転する。
			const float width = .83 + .11 * q.y;
			const float x = (q.x + side * (.07 - .11 * q.y)) / width;
			const float2 square = float2(x * x, q.y * q.y);
			const float d = pow(max(dot(square, square), 1e-8), .25);
			const float2 g = square * float2(x, q.y) / (d * d * d);
			shape = float3(d - 1.0, g.x / width, g.y + g.x * (-.11 * side - .11 * x) / width);
		}
	}
	else
	{
		// 細いかかとと前足部、小さな指。親指側は左右で反転する。
		shape = SandPrintEllipse(q, float2(0.0, -.23), float2(.67, .65),sweep,rotation);
		shape = SandPrintUnion(shape, SandPrintEllipse(q, float2(.03 * side, .22), float2(.73, .46),sweep,rotation));
		if (mode > .5 && mode < 1.5)
			shape = SandPrintUnion(shape,SandPrintEllipse(q,float2(-.07*side,.63),float2(.77,.32),sweep,rotation));
		else
		{
			shape = SandPrintUnion(shape, SandPrintEllipse(q, float2(-.60 * side, .55), float2(.27, .29),sweep,rotation));
			shape = SandPrintUnion(shape, SandPrintEllipse(q, float2(-.23 * side, .74), float2(.22, .27),sweep,rotation));
			shape = SandPrintUnion(shape, SandPrintEllipse(q, float2(.15 * side, .73), float2(.21, .25),sweep,rotation));
			shape = SandPrintUnion(shape, SandPrintEllipse(q, float2(.49 * side, .61), float2(.21, .25),sweep,rotation));
		}
	}
	return shape;
}

