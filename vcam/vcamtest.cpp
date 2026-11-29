// vcamtest.exe - создаёт виртуальную камеру "DKeys Camera" (Session, CurrentUser) на dkvcam.dll и держит её до Enter.
//   vcamtest              создать камеру, ждать Enter, убрать
//   vcamtest /t N         держать N секунд (для скриптов), потом убрать
//   vcamtest /register    DllRegisterServer для dkvcam.dll рядом с exe (нужен администратор: HKLM)
//   vcamtest /unregister  DllUnregisterServer
// Без CRT, как DKeys.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfvirtualcamera.h>

static const wchar_t kClsidStr[] = L"{6B1E9A52-3D7C-4F08-9A25-C1D84E7F03B6}";

static void Out(const wchar_t *fmt, ...)
{
    wchar_t b[512]; va_list ap; va_start(ap, fmt); int n = wvsprintfW(b, fmt, ap); va_end(ap);
    DWORD w; HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
    if (GetConsoleMode(h, &w)) WriteConsoleW(h, b, n, &w, NULL);
    else { char u[1100]; int l = WideCharToMultiByte(CP_UTF8, 0, b, n, u, sizeof u, NULL, NULL); WriteFile(h, u, l, &w, NULL); }
}

static int RegCmd(bool reg)
{
    wchar_t p[MAX_PATH]; GetModuleFileNameW(NULL, p, MAX_PATH);
    wchar_t *s = p; for (wchar_t *q = p; *q; q++) if (*q == L'\\') s = q + 1;
    lstrcpyW(s, L"dkvcam.dll");
    HMODULE m = LoadLibraryW(p);
    if (!m) { Out(L"не загрузилась %s (ошибка %u)\r\n", p, GetLastError()); return 1; }
    HRESULT (WINAPI *f)() = (HRESULT (WINAPI *)())GetProcAddress(m, reg ? "DllRegisterServer" : "DllUnregisterServer");
    HRESULT hr = f ? f() : E_FAIL;
    Out(L"%s: 0x%08X%s\r\n", reg ? L"register" : L"unregister", hr, hr == (HRESULT)0x80070005 ? L" (нужны права администратора)" : L"");
    return FAILED(hr) ? 1 : 0;
}

extern "C" void start()
{
    int argc; wchar_t **argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    int sec = 0;
    for (int i = 1; i < argc; i++)
    {
        if (!lstrcmpiW(argv[i], L"/register")) ExitProcess(RegCmd(true));
        if (!lstrcmpiW(argv[i], L"/unregister")) ExitProcess(RegCmd(false));
        if (!lstrcmpiW(argv[i], L"/t") && i + 1 < argc) { sec = 0; for (wchar_t *c = argv[i + 1]; *c >= L'0' && *c <= L'9'; c++) sec = sec * 10 + (*c - L'0'); }
    }

    CoInitializeEx(NULL, COINIT_MULTITHREADED);
    HRESULT hr = MFStartup(MF_VERSION);
    if (FAILED(hr)) { Out(L"MFStartup 0x%08X\r\n", hr); ExitProcess(1); }
    IMFVirtualCamera *vc = NULL;
    hr = MFCreateVirtualCamera(MFVirtualCameraType_SoftwareCameraSource, MFVirtualCameraLifetime_Session,
                               MFVirtualCameraAccess_CurrentUser, L"DKeys Camera", kClsidStr, NULL, 0, &vc);
    if (FAILED(hr)) { Out(L"MFCreateVirtualCamera 0x%08X (нужна Windows 11)\r\n", hr); ExitProcess(1); }
    hr = vc->Start(NULL);
    if (FAILED(hr)) { Out(L"Start 0x%08X (dkvcam.dll зарегистрирована? vcamtest /register от администратора)\r\n", hr); vc->Remove(); vc->Release(); ExitProcess(1); }
    Out(L"DKeys Camera запущена. %s\r\n", sec ? L"Жду заданное время..." : L"Enter - убрать камеру.");
    if (sec) Sleep(sec * 1000);
    else { char c[8]; DWORD r; ReadFile(GetStdHandle(STD_INPUT_HANDLE), c, sizeof c, &r, NULL); }
    hr = vc->Remove();       // Shutdown после Remove не вызывать (двойной Shutdown источника)
    Out(L"Remove: 0x%08X\r\n", hr);
    vc->Release();
    MFShutdown();
    ExitProcess(0);
}
