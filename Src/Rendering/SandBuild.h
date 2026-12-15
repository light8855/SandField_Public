#pragma once

// x64の通常ビルドは共通の採用設定で起動する。ベンチ構成は個別条件の再現を優先する。
#if defined(_WIN64) && !defined(SAND_BENCHMARK_SUBDIVISION)
#define SAND_FORMAL_RENDERING
#endif

#if defined(_DEBUG) || defined(SAND_BENCHMARK_SUBDIVISION)
#define SAND_MATERIAL_COMPARISON
#endif

// 正式版と比較版で接地・圧力場を共有する。記録と可視化は別の条件で扱う。
#if defined(SAND_FORMAL_RENDERING) || defined(SAND_MATERIAL_COMPARISON)
#define SAND_FOOTPRINTS
#endif
