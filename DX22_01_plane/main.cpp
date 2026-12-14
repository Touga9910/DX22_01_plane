#include    "main.h"
#include    "Application.h"

#if defined(DX22_DISTRIBUTION)
namespace
{
	// Shortcuts and launchers may use another working directory. Distribution
	// resources and saves always belong to the folder containing this executable.
	bool SetDistributionWorkingDirectory()
	{
		std::wstring executablePath(512, L'\0');
		for (;;)
		{
			const DWORD length = GetModuleFileNameW(
				nullptr, executablePath.data(), static_cast<DWORD>(executablePath.size()));
			if (length == 0) return false;
			if (length < executablePath.size())
			{
				executablePath.resize(length);
				const auto separator = executablePath.find_last_of(L"\\/");
				if (separator == std::wstring::npos)
				{
					SetLastError(ERROR_BAD_PATHNAME);
					return false;
				}
				// Keep the separator so a drive root remains C:\ rather than C:.
				executablePath.resize(separator + 1);
				return SetCurrentDirectoryW(executablePath.c_str()) != FALSE;
			}
			if (executablePath.size() >= 32768)
			{
				SetLastError(ERROR_FILENAME_EXCED_RANGE);
				return false;
			}
			executablePath.resize(executablePath.size() * 2);
		}
	}
}
#endif

/// <summary>
/// デバッグビルドではメモリリークの検査を設定し、アプリケーションを生成して実行する。
/// </summary>
int main(void)
{
#if defined(DEBUG) || defined(_DEBUG)
	_CrtSetDbgFlag(_CRTDBG_ALLOC_MEM_DF | _CRTDBG_LEAK_CHECK_DF);
#endif // デバッグビルド用の設定

#if defined(DX22_DISTRIBUTION)
	if (!SetDistributionWorkingDirectory())
	{
		const DWORD error = GetLastError();
		wchar_t message[256]{};
		swprintf_s(message,
			L"CAROMINO could not access the game folder (Windows error %lu).\n"
			L"Extract the full ZIP to a writable folder and launch CAROMINO.exe again.",
			error);
		MessageBoxW(nullptr, message, L"CAROMINO - Startup error", MB_OK | MB_ICONERROR);
		return 1;
	}
#endif

	// アプリケーション実行
	Application app(SCREEN_WIDTH, SCREEN_HEIGHT);
	app.Run();

	return 0;
}
