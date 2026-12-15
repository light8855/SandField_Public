// R32_UINT: 下位8bitは圧痕の強さ、上位24bitは1/64秒単位の最終更新時刻。
float SandPressure(uint packed, float time, float lifetime, float fade)
{
	const uint tick = (uint)(max(time,0.0)*64.0);
	const float age = (float)((tick-(packed>>8))&0xffffffu)/64.0;
	const float recovery = 1.0-smoothstep(max(0.0,lifetime-max(.01,fade)),max(.01,lifetime),age);
	return (float)(packed&255u)*(recovery/255.0);
}
