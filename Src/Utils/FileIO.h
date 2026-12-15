#pragma once
#include "../main.h"
#include <filesystem>
#include <fstream>
#include <string>

namespace FileIO
{
	// 同じフォルダに書き終えてから公開する。新規保存では同名ファイルを上書きしない。
	inline bool WriteFileAtomically(const std::filesystem::path& path, const std::string& contents,
		bool replaceExisting)
	{
		if (path.empty()) return false;
		const auto parent = path.parent_path();
		const auto directory = parent.empty() ? std::filesystem::path(L".") : parent;
		wchar_t temporary[MAX_PATH]{};
		if (GetTempFileNameW(directory.c_str(), L"SFD", 0, temporary) == 0) return false;
		bool written = false;
		{
			std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
			output.write(contents.data(), static_cast<std::streamsize>(contents.size()));
			output.flush();
			written = output.good();
			output.close();
			written = written && !output.fail();
		}
		const DWORD flags = MOVEFILE_WRITE_THROUGH | (replaceExisting ? MOVEFILE_REPLACE_EXISTING : 0);
		if (written && MoveFileExW(temporary, path.c_str(), flags)) return true;
		DeleteFileW(temporary);
		return false;
	}

	/// <summary>
	/// 同じフォルダの一時ファイルへ書き終えてから、保存先を置き換える。
	/// </summary>
	/// <remarks>
	/// 既存ファイルを保護して保存したい場合に使う。親フォルダが存在し、作成・置換できる必要がある。
	/// 文字コード・BOM・改行は変換しない。ファイルシステム操作などの例外は呼び出し元へ伝わる。
	/// </remarks>
	/// <param name="path">保存先パス。nullptrや空文字列ならfalseを返す。</param>
	/// <param name="contents">そのまま書き込むバイト列。</param>
	/// <returns>置換できればtrue。検出した作成・書き込み・置換の失敗はfalseで、既存ファイルを保持する。</returns>
	inline bool WriteFileAtomically(const char* path, const std::string& contents)
	{
		return path != nullptr && path[0] != '\0' &&
			WriteFileAtomically(std::filesystem::path(path), contents, true);
	}
}
