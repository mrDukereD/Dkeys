// DKeys - крошечный трей-комбайн: мульти-буфер обмена + хоткеи + быстрый запуск.
// Чистый WinAPI, без CRT. Сборка: build.cmd
#define WIN32_LEAN_AND_MEAN
#define UNICODE
#define _UNICODE
#define WINVER 0x0A00
#define _WIN32_WINNT 0x0A00
#include <winsock2.h>
#include <windows.h>
#include <iphlpapi.h>
#include <bcrypt.h>
#include <ws2tcpip.h>
#include <ws2ipdef.h>
#include <tlhelp32.h>
#include <objbase.h>
#include <shellapi.h>
#include <shlobj.h>
#include <commdlg.h>
#include <xmmintrin.h>
#include <gdiplus.h>
#define NO_DSHOW_STRSAFE
#include <dshow.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfvirtualcamera.h>
#include <mfreadwrite.h>
#include <initguid.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <endpointvolume.h>
#include <uiautomation.h>
#include <wtsapi32.h>
#include <propidl.h>
#include <exdisp.h>
#include <shldisp.h>
#include <wincodec.h>                                    // маска SVG оверлея камеры: WIC + Direct2D (d2d1.dll грузится динамически, только когда нужна svg-маска)
#include <d2d1_3.h>
DEFINE_GUID(CLSID_MMDeviceEnumerator, 0xBCDE0395, 0xE52F, 0x467C, 0x8E, 0x3D, 0xC4, 0x57, 0x92, 0x91, 0x69, 0x2E);
DEFINE_GUID(IID_IMMDeviceEnumerator, 0xA95664D2, 0x9614, 0x4F35, 0xA7, 0x46, 0xDE, 0x8D, 0xB6, 0x36, 0x17, 0xE6);
DEFINE_GUID(IID_IAudioMeterInformation, 0xC02216F6, 0x8C67, 0x4B5B, 0x9D, 0x00, 0xD0, 0x08, 0xE7, 0x3E, 0x00, 0x64);
DEFINE_GUID(IID_IAudioEndpointVolume, 0x5CDF2C82, 0x841E, 0x4546, 0x97, 0x22, 0x0C, 0xF7, 0x40, 0x78, 0x22, 0x9A);
DEFINE_GUID(IID_IAudioClient,0x1CB9AD4C, 0xDBFA, 0x4C32, 0xB1, 0x78, 0xC2, 0xF5, 0x68, 0xA7, 0x03, 0xB2);
DEFINE_GUID(IID_IAudioRenderClient, 0xF294ACFC, 0x3146, 0x4483, 0xA7, 0xBF, 0xAD, 0xDC, 0xA7, 0xC2, 0x60, 0xE2);
DEFINE_GUID(IID_IAudioCaptureClient, 0xC8ADBD64, 0xE71E, 0x48A0, 0xA4, 0xDE, 0x18, 0x5C, 0x39, 0x5C, 0xD3, 0x17);
#include <stdarg.h>
#include <mfplay.h>
#include <mftransform.h>
#include <mferror.h>
#include <codecapi.h>
#include "cutter.h"
#include "..\vcam\vcamshm.h"
#pragma comment(lib, "mfplay.lib")
#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "bcrypt.lib")

#pragma comment(lib, "kernel32.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "oleaut32.lib")
#pragma comment(lib, "strmiids.lib")
#pragma comment(lib, "uuid.lib")
#pragma comment(lib, "comdlg32.lib")
#pragma comment(lib, "wtsapi32.lib")
#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "mfplat.lib")
#pragma comment(lib, "mfreadwrite.lib")
#pragma comment(lib, "mfuuid.lib")
#pragma comment(lib, "winmm.lib")
#pragma comment(lib, "iphlpapi.lib")

#pragma optimize("", off)
extern "C" {
void *memset(void *d, int c, size_t n) { BYTE *p = (BYTE *)d; while (n--) *p++ = (BYTE)c; return d; }
void *memcpy(void *d, const void *s, size_t n) { BYTE *p = (BYTE *)d; const BYTE *q = (const BYTE *)s; while (n--) *p++ = *q++; return d; }
int _fltused = 0;      // нужен, раз используются float без CRT
int memcmp(const void *a, const void *b, size_t n) {
    const BYTE *p = (const BYTE *)a, *q = (const BYTE *)b;
    while (n--) { if (*p != *q) return *p < *q ? -1 : 1; p++; q++; }
    return 0;
}
void *memmove(void *d, const void *s, size_t n) {
    BYTE *p = (BYTE *)d; const BYTE *q = (const BYTE *)s;
    if (p < q) { while (n--) *p++ = *q++; } else { p += n; q += n; while (n--) *--p = *--q; }
    return d;
}
}
#pragma optimize("", on)

#define DKMARK ((ULONG_PTR)0x444B4559)
enum { DM_CTRL = 1, DM_ALT = 2, DM_SHIFT = 4, DM_WIN = 8 };
/* Действия хоткеев, расписания, пульта и голоса - единственный список: id, имя в ini, аргумент.
   Новое действие: строка здесь + case в ExecBind (+ описание в шаблоне ini и README). Синонимы имён - kActAlias в ParseAction. */
enum { AK_NONE, AK_BUF, AK_CMD, AK_PASTE, AK_BUFOPT, AK_DUR, AK_SCRN, AK_SCNOPT, AK_SCBTN };   // аргумент: нет | буфер 1-9 | команда [@ папка] | буфер и запись | [буфер] | [время] | номер скрипта 1-10 | [номер сцены] | кнопка сцены 1-5
#define ACTION_LIST(X) \
X(A_COPY, "copy", AK_BUF) X(A_PASTE, "paste", AK_PASTE) X(A_BUFFER, "buffer", AK_BUFOPT) X(A_HIST, "history", AK_NONE) X(A_LAUNCH, "launcher", AK_NONE) \
X(A_RUN, "run", AK_CMD) X(A_ADMIN, "admin", AK_CMD) X(A_PY, "py", AK_CMD) X(A_PYRUN, "pyrun", AK_NONE) X(A_TOPMOST, "topmost", AK_NONE) \
X(A_TOTRAY, "totray", AK_NONE) X(A_LAYOUT, "layout", AK_NONE) X(A_PAUSE, "pause", AK_NONE) X(A_WEBCAM, "webcam", AK_NONE) X(A_STOPWATCH, "stopwatch", AK_NONE) \
X(A_TIMER, "timer", AK_DUR) X(A_DRAW, "draw", AK_NONE) X(A_PICKER, "picker", AK_NONE) X(A_RECORD, "record", AK_NONE) X(A_SCRIPTS, "scripts", AK_NONE) \
X(A_VOL, "volume", AK_NONE) X(A_VOLSET, "volumeset", AK_NONE) X(A_DUP, "duplicate", AK_NONE) X(A_PHVERT, "phonevertical", AK_NONE) X(A_MACRO, "macro", AK_NONE) X(A_RECORDS, "records", AK_NONE) \
X(A_AUDIO, "audio", AK_NONE) X(A_CUTTER, "cutter", AK_CMD) X(A_VOICE, "voice", AK_NONE) X(A_SCRIPTN, "script", AK_SCRN) X(A_VOICECMD, "voicecmd", AK_NONE) X(A_TRAYMENU, "traymenu", AK_NONE) X(A_TAKE, "take", AK_NONE) X(A_CALENDAR, "calendar", AK_CMD) X(A_EXIT, "exit", AK_NONE) X(A_KILL, "kill", AK_CMD) X(A_SCENE, "scene", AK_SCNOPT) X(A_SCENEBTN, "scenebtn", AK_SCBTN)
#define ACT_ID(id, nm, k) id,
enum { A_NONE, ACTION_LIST(ACT_ID) A_COUNT };
#undef ACT_ID
enum { PM_BUF, PM_HIST, PM_LAUNCH, PM_SCRIPTS, PM_RECORDS, PM_COUNT };   // режимы окна; новый режим - перед PM_COUNT и имя вкладки в kModeTab
enum {
    WM_APP_HOT = WM_APP + 1, WM_APP_KEY, WM_APP_CLOSE, WM_APP_PCLICK, WM_APP_PTAB, WM_APP_PIMG, WM_APP_MACRO, WM_APP_DPY, WM_APP_SPEC, WM_TRAY, WM_APP_RENDERED, WM_APP_VCMD, WM_APP_SYNC, WM_APP_SETUP, WM_APP_CALHOOK, WM_APP_SCHSTOP, WM_APP_FG, WM_APP_TMCLICK,
    TM_MOUSE = WM_APP + 20, TM_REHOOK
};
#define TID_RESTORE 1
#define TID_POPWATCH 2
#define TID_LAYOUT 3
#define TID_POPFG 4
#define TID_TRAY 5
#define TID_NAV 6
#define TID_SCHED 7
#define TID_SELCOPY 8
#define TID_DEFER 9
#define TID_REM 10
#define TID_SYNC 11                                    // календарь: периодическая синхронизация ([Calendar] SyncMinutes)
#define TID_SYNCQ 12                                   // календарь: синхронизация через 3 с после правки (склеивается)
#define TID_SYNCD 13                                   // календарь: результат или запуск ждёт, пока закроется диалог
#define VISROWS g_vr

struct Bind { UINT mods, key; int act, n, n2; wchar_t *arg, *dir; int lau; };      // lau: хоткей задан строкой меню запуска [Launcher]
struct KV { wchar_t *k, *v; };
struct Row { wchar_t *label, *title, *text, *hk, *dir; int ref, act, fav; };      // act != 0: строка из хоткея ini (run/admin/py), hk - его имя
struct Snap { UINT fmt[64]; HGLOBAL h[64]; int n; };
struct Buf { wchar_t *p; int n, cap; };
static void CamOpen(void);
static void CalOpen(void), CalRefresh(void), CalClose(void), RemDirty(void), RemSync(void), RemPoke(void), RemStart(void);
static void CalAction(const wchar_t *arg), CalHookRun(wchar_t *t), CalSyncNow(void), CalSyncStart(void), CalSyncTimer(UINT id), CalSyncDone(void *job), CalSetupDone(void), CalDiscover(void);
static IUnknown *CamObj(int k);
static void TmToggle(int mode);
static void DrawOpen(void);
static void PickerOpen(void);
static void RecOpen(void), RecAudioOpen(void), CutOpen(const wchar_t *), VoiceToggle(void), VoiceCmdToggle(void), VoiceCmdInit(void), VoiceCmd(const wchar_t *), TmStartFor(int), RunScriptN(int);
static BOOL RegClass(const wchar_t *name, WNDPROC proc, UINT style);
struct BB { BYTE *p; DWORD n, cap; };

/* ---------- globals ---------- */
static HANDLE g_heap;
static HINSTANCE g_inst;
static HWND g_hwnd, g_hwndPop, g_hwndToast, g_popFg; static int g_popGrace;
static HWND g_hwndClip;   // владелец буфера обмена: окно потока хука, который всегда качает сообщения
static wchar_t g_dir[MAX_PATH], g_ini[MAX_PATH], g_memDir[MAX_PATH], g_pyDir[MAX_PATH], g_runDir[MAX_PATH], g_recDir[MAX_PATH], g_exe[MAX_PATH];
static volatile LONG g_modBits, g_popup, g_paused, g_modal; static BOOL g_menuOpen;   // g_modal: открыт диалог правки; g_menuOpen: открыто меню трея
static volatile LONG g_voiceSt; static wchar_t g_vcModel[40] = L"small", g_vcLang[8]; static int g_vcThr, g_vcPause = 600, g_vcMaxChunk = 15, g_vcSil = 300; static BOOL g_vcStream, g_vcLive = TRUE, g_vcDebug; static wchar_t g_vcPrompt[200], g_vcCmdModel[40], g_cmdPrompt[360]; static volatile LONG g_vcCmd; static BOOL g_cmdGo, g_remote, g_cmdDirty = TRUE;   // голосовые команды: модель, подсказка, режим команды, словарь устарел   // голосовой набор: состояние (0 пусто, 1 запись, 2 распознавание, 3 скачивание), модель, язык, потоки
static BOOL g_selCopy; static wchar_t g_selIgn[2048]; static POINT g_selDn, g_selUpP; static DWORD g_selUpT;   // автокопирование выделенного мышью
static volatile LONG g_caps;
static DWORD g_hookTid;
static UINT g_msgTaskbar;
static BOOL g_elev;
static int g_admin = 1, g_admCmd = -1;   // [General] Admin: 0 - не работать от администратора (запущенный от админа перезапустится без прав); g_admCmd - ключ /admin или /noadmin (важнее ini)
static BOOL WantAdmin(void) { return g_admCmd >= 0 ? g_admCmd : g_admin; }
static HICON g_icon, g_iconRec; static BOOL g_recDot;
static int g_mouseSlow = 4;   // [General] MouseSlow: во сколько раз замедлять мышь при зажатом Alt в пипетке (0/1 - выкл)
static volatile LONG g_pickActive;
static int g_rAk = 128;                                                              // [Record] AudioKbps: качество диктофона
static int g_mHover = 300, g_mPos[2] = {-99999, -99999};              // запись действий: порог остановки курсора (мс), позиция кнопки
static BOOL g_rNoTb = TRUE, g_rCur = TRUE; static int g_rFps = 30, g_rPos[2] = {-99999, -99999}, g_rScr;   // g_rScr: 0 - монитор с кнопкой, -1 - весь рабочий стол, N - монитор N
static BOOL g_rDummy, g_rFx = TRUE, g_ringOn = TRUE, g_ringUp = TRUE, g_fxAll = TRUE;   // g_fxAll: общий выключатель эффектов; g_rFx: подсветка курсора, g_ringOn: кольцо при клике, g_ringUp: кольцо при отпускании
#define FX_HALO (g_fxAll && g_rFx)
#define FX_RING (g_fxAll && g_ringOn)
#define FX_UP (g_fxAll && g_ringOn && g_ringUp)
static int g_hlR = 22, g_hlA = 24, g_ringMs = 450, g_ringSz = 34;                    // радиус и яркость (%) подсветки, длительность (мс) и размер кольца
static DWORD g_hlCol = 0xFFD60A, g_clL = 0x0A84FF, g_clR = 0xFF453A;                 // цвета 0xRRGGBB: подсветка, левый и правый клик
struct OvCfg { wchar_t stem[64]; int mode, x, y, sc; };      // mode: 0 выкл, 1 на видео, 2 отдельный файл; x,y - доля кадра в ‰; sc - масштаб в %
static OvCfg g_ovc[24]; static int g_novc; static int g_scene; static BOOL g_rSceneBtn = TRUE; static BOOL g_rPwd = TRUE, g_rShow, g_rOvOn = TRUE;   // g_rOvOn: оверлеи включены (общий выключатель: и запись, и показ на экране; режимы пресетов не трогает)
static void RecShowSync(void); static BOOL RecBusy(void); static void RecMark(void); static void RecScene(int n), RecSceneBtn(int b);
static volatile LONG g_vOn; static int g_vLim = 50, g_vCeil, g_vBoost; static wchar_t g_vDev[80];     // стабильная громкость: вкл, порог пика %, потолок громкости %, подтяжка тихого %, устройство
static void VolToggle(void); static void VolOpen(void); static void VolSync(void);
static volatile LONG g_dOn; static wchar_t g_dSrc[80], g_dDst[80]; static int g_dLat = 20; static void DupSync(void), DupToggle(void), MacroToggle(DWORD mods);      // дублирование звука: вкл, источник (пусто - по умолчанию), приёмник
// камера телефона ([Phone]): поток H.264 с телефона -> общая память -> dkvcam.dll («DKeys Camera»). Ini разбирается в g_phc, в рабочие переменные - PhCommit.
struct PhCfg { LONG on, vert, cam, mode; int port; wchar_t adb[260], serial[64], host[64], pin[16]; };   // mode: 0 USB (adb), 1 Wi-Fi, 2 авто (сначала USB)
static PhCfg g_phc; static volatile LONG g_phVert, g_phMode; static int g_phPort = 28700; static wchar_t g_phAdb[260], g_phSerial[64], g_phHost[64], g_phPin[16]; static void PhSync(void), PhVertToggle(void), PhMenuFill(HMENU m), PhMenuCmd(int c);
static volatile BYTE g_ioKey[65536], g_ioMouse[8]; static volatile DWORD g_ioHit[65536], g_ioMHit[8], g_ioMUp[8]; static volatile DWORD g_ioWheelT; static volatile int g_ioWheelD;   // состояние ввода для оверлея (из хуков)
static OvCfg *OvCfgGet(const wchar_t *stem, BOOL create) {
    for (int i = 0; i < g_novc; i++) if (!lstrcmpiW(g_ovc[i].stem, stem)) return &g_ovc[i];
    if (!create || g_novc >= 24) return NULL;
    OvCfg *c = &g_ovc[g_novc++]; lstrcpynW(c->stem, stem, 64); c->mode = 0; c->x = 700; c->y = 650; c->sc = 100; return c;
}
struct OvPos { wchar_t stem[64], mon[24]; int x, y, sc; };    // положение оверлея для конкретного монитора ([OverlayPos] имя|монитор=x,y,масштаб)
static OvPos g_opos[96]; static int g_nopos;
static OvPos *OvPosGet(const wchar_t *stem, const wchar_t *mon, BOOL create) {
    for (int i = 0; i < g_nopos; i++) if (!lstrcmpiW(g_opos[i].stem, stem) && !lstrcmpiW(g_opos[i].mon, mon)) return &g_opos[i];
    if (!create || g_nopos >= 96) return NULL;
    OvPos *p = &g_opos[g_nopos++]; lstrcpynW(p->stem, stem, 64); lstrcpynW(p->mon, mon, 24); p->x = 700; p->y = 650; p->sc = 100; return p;
}
static void OvPosApply(const wchar_t *mon) {                  // подставить сохранённые для монитора положения (нет записи - остаются прежние)
    for (int i = 0; i < g_novc; i++) { OvPos *p = OvPosGet(g_ovc[i].stem, mon, FALSE); if (p) { g_ovc[i].x = p->x; g_ovc[i].y = p->y; g_ovc[i].sc = p->sc; } }
}
static BOOL g_rLvl = TRUE;   // [Record] Levels: столбики уровня звука по дорожкам справа от кнопки записи
static wchar_t g_rTrk[3][80]; static BOOL g_rBeep = TRUE; static int g_rBeepHz = 15000;   // [Record] Track2..4: доп. дорожки звука (sys / sys:имя / mic:имя), TakeBeep/TakeBeepHz: сигнал метки дубля
static wchar_t g_rMic[80], g_rDir[MAX_PATH];   // [Record] в ini: без панели задач, курсор, кадры/с, позиция кнопки
static BOOL g_dLive; static int g_dCol, g_dWid = 1; static wchar_t g_dSaveDir[MAX_PATH];   // [Draw] в ini: режим, цвет, толщина, папка
static COLORREF g_tmFg = RGB(255, 255, 255), g_tmBg = RGB(0, 0, 0);               // [Timer] в ini
static int g_tmFav[10], g_tmNFav;                                                  // избранное: секунды
static int g_tmAlpha = 60, g_tmSize = 48;                                          // прозрачность фона %, высота шрифта
struct TmState { HWND hwnd; int mode, end, pos[2], blinkLeft, blinkRound; BOOL run, blinkOff; ULONGLONG start, acc, target, deadline, blinkNext, blinkAgainAt; wchar_t last[16]; };
static TmState g_tmState[5]; static int g_tmCurrent, g_tmMenuSlot;
static volatile LONG g_tmClickN, g_tmClickCnt; static int g_tmClickSlot;           // секундомер «Старт по клику»: сколько кликов ждём, сколько было, чей слот
#define g_hwndTm (g_tmState[g_tmCurrent].hwnd)
#define g_tmMode (g_tmState[g_tmCurrent].mode)
#define g_tmEnd (g_tmState[g_tmCurrent].end)
#define g_tmPos (g_tmState[g_tmCurrent].pos)
#define g_tmRun (g_tmState[g_tmCurrent].run)
#define g_tmStart (g_tmState[g_tmCurrent].start)
#define g_tmAcc (g_tmState[g_tmCurrent].acc)
#define g_tmTarget (g_tmState[g_tmCurrent].target)
#define g_tmDeadline (g_tmState[g_tmCurrent].deadline)
#define g_tmBlinkLeft (g_tmState[g_tmCurrent].blinkLeft)
#define g_tmBlinkRound (g_tmState[g_tmCurrent].blinkRound)
#define g_tmBlinkOff (g_tmState[g_tmCurrent].blinkOff)
#define g_tmBlinkNext (g_tmState[g_tmCurrent].blinkNext)
#define g_tmBlinkAgainAt (g_tmState[g_tmCurrent].blinkAgainAt)
#define g_tmLast (g_tmState[g_tmCurrent].last)
struct CamRec { wchar_t name[64]; int on, interval, limitMB, quality, minFree, hFrom, hTo, motion, dark, stamp, rot; wchar_t dir[MAX_PATH]; };      // регистратор камеры: секция [Cam:имя]; rot - поворот картинки (0..3 по 90° по часовой), общий с окном вебкамеры (ключ Rotate)
static CamRec g_cr[16]; static int g_ncr;
static void CamRecSync(void); static void CamRecToggle(const wchar_t *n); static void CamRecDlg(const wchar_t *n); static BOOL CamRecOn(const wchar_t *n);
static wchar_t g_cfgCamDev[80]; static int g_cfgCamW, g_cfgCamH, g_cfgCamFps, g_cfgWin[4], g_cfgCamTop;   // [Camera] в ini: камера, разрешение, x,y,ширина,высота окна, поверх окон
static DWORD g_ignoreSeq, g_ownSeq;
struct CalSrc { wchar_t id[24]; COLORREF col; BOOL show, sync, prov; };             // источник календаря: id (local | имя | имя:профиль), цвет плашек, показывать, синхронизируется ли (подключён - тогда удаление надгробие, пока не отправлено), prov - есть скрипт в папке calendars
static int g_calSyncMin = 15;                                                       // [Calendar] SyncMinutes: период синхронизации, минут (0 - только вручную)
static CalSrc g_calSrc[8]; static int g_ncalSrc = 1;
static int g_calWk[2] = {8, 20}; static int g_calView, g_calWs, g_calWkn, g_calPanel = 1, g_calWin[5], g_calAlarm = 10, g_calPopSec, g_calAdTod = 9 * 3600; static BOOL g_calDemo, g_calHid, g_calRem = TRUE, g_calSound = TRUE; static wchar_t g_calDefSrc[24], g_calOn[3][260]; static BOOL g_calFromHook;   // g_calOn - OnReminder, OnCreate, OnChange (действие DKeys для скрипта события); g_calFromHook - выполняется действие, пришедшее из скрипта события (DKeys.exe do из него): OnCreate для созданного так не вызывается (защита от зацикливания)   // [Calendar] в ini: вид (0 месяц, 1 неделя, 2 день, 3 список), рабочие часы (начало, конец), первый день недели (0 пн, 1 вс), номера недель, мини-панель, окно x,y,w,h,развёрнуто, тестовые события, напоминание по умолчанию (минут, 0 - без), источник по умолчанию, показывать скрытые; напоминания: включены, звук, автозакрытие (с, 0 - нет), час целодневных (секунды от полуночи)

static wchar_t g_editor[MAX_PATH];                                                      // [General] Editor: свой редактор (иначе Notepad++ / Блокнот)
static int g_histOn, g_histMax = 50, g_pasteDelay = 300, g_copyTimeout = 600, g_pyPause = 1, g_toasts = 1;
static wchar_t g_python[MAX_PATH] = L"python.exe";

static wchar_t *g_buf[10][10]; static int g_bufN[10];   // буферы 1..9, в каждом до 10 записей, новые сверху
static int g_bufMax = 10, g_curBuf = 1;
static int g_layoutWord, g_layoutSwitch = 1;
static wchar_t **g_hist; static int g_nhist, g_histCap;
static KV *g_launch; static int g_nlaunch;
static KV g_qr[64]; static int g_nqr;                                                   // [QuickRun]: Название=команда
struct ScrEnt { wchar_t *title, *arg, *dir, *hk; };                                       // строка секции [Scripts]: title может быть NULL, hk - имя хоткея или ""
static ScrEnt *g_scrIni; static int g_nscrIni;

static Bind *g_bind; static int g_nbind;
static Bind *g_bnew; static int g_nbnew, g_bnewCap;
static SRWLOCK g_bindLock = SRWLOCK_INIT;

static HWND g_hid[32]; static int g_nhid;
static Snap g_ps; static BOOL g_psPending; static volatile LONG g_rendered;   // g_rendered: приложение уже забрало текст вставки
static wchar_t *g_pasteTxt; static SRWLOCK g_pasteLock = SRWLOCK_INIT;   // текст вставки, отдаётся приложению по требованию (WM_RENDERFORMAT)

/* ---------- тексты интерфейса (langs\<Language>.ini, секция [Text]; здесь - встроенные русские по умолчанию) ---------- */
#define LANG_LIST(X) \
X(L_TRAY_BUF, "tray.buffers", L"Буферы…") \
X(L_TRAY_HIST, "tray.history", L"История…") \
X(L_TRAY_LAUNCH, "tray.launcher2", L"Запуск…") \
X(L_TRAY_QUICK, "tray.quickrun", L"Быстрый запуск") \
X(L_QR_EMPTY, "tray.quickrun_empty", L"(пусто: Num+ на пункте в списках)") \
X(L_T_QRADD, "toast.qr_add", L"Добавлено в быстрый запуск") \
X(L_T_QRDEL, "toast.qr_del", L"Убрано из быстрого запуска") \
X(L_T_QRGONE, "toast.qr_gone", L"Пункт быстрого запуска не найден: %s") \
X(L_T_QRNO, "toast.qr_no", L"В быстрый запуск добавляются пункты запуска, скриптов и записей (до 64)") \
X(L_TRAY_CAM, "tray.webcam", L"Вебкамеры…") \
X(L_TRAY_DRAW, "tray.draw", L"Рисовалка на экране…") \
X(L_TRAY_PICK, "tray.picker", L"Пипетка (цвет в буфер)…") \
X(L_TRAY_REC, "tray.record", L"Запись экрана…") \
X(L_TRAY_RECSTOP, "tray.record_stop", L"Остановить запись") \
X(L_TRAY_RECSET, "tray.record_settings", L"Настройки записи") \
X(L_TRAY_VOL, "tray.volume", L"Стабильная громкость") \
X(L_VOL_ON, "vol.on", L"Включена") \
X(L_TRAY_DUP, "tray.dup", L"Дублирование звука") \
X(L_DUP_ON, "dup.menu_on", L"Дублирование") \
X(L_DUP_SRC, "dup.src", L"Источник") \
X(L_DUP_DST, "dup.dst", L"Приёмник") \
X(L_DUP_DEF, "dup.default", L"Устройство по умолчанию") \
X(L_DUP_TOASTON, "dup.toast_on", L"Дублирование звука: включено") \
X(L_DUP_TOASTOFF, "dup.toast_off", L"Дублирование звука: выключено") \
X(L_DUP_NODST,"dup.nodst", L"Выберите приёмник в меню «Дублирование звука»") \
X(L_TRAY_PHONE, "tray.phone", L"Камера телефона") \
X(L_PH_VERT, "phone.vertical2", L"Вертикально 9:16 (если камера 16:9)") \
X(L_PH_CAM, "phone.camsize", L"Камера: %dx%d") \
X(L_PH_ST0, "phone.st_nocam", L"Камера DKeys не создана") \
X(L_PH_ST1, "phone.st_idle", L"Камеру не открыли") \
X(L_PH_ST2, "phone.st_wait", L"Ждём телефон…") \
X(L_PH_ST3, "phone.st_on2", L"Подключено (%s): %dx%d, %d fps") \
X(L_PH_STPIN, "phone.st_badpin", L"Неверный PIN (или Wi-Fi телефона заблокирован на минуту)") \
X(L_PH_MUSB, "phone.m_usb", L"Подключение: USB") \
X(L_PH_MWIFI, "phone.m_wifi", L"Подключение: Wi-Fi") \
X(L_PH_MAUTO, "phone.m_auto", L"Подключение: авто (USB, иначе Wi-Fi)") \
X(L_PH_FIND, "phone.find", L"Найти телефон по Wi-Fi…") \
X(L_PH_PIN, "phone.pin", L"PIN…") \
X(L_PH_PINT, "phone.pin_title", L"PIN телефона (из приложения WebCam, 6 цифр)") \
X(L_PH_NOFIND, "phone.nofind", L"Телефон по Wi-Fi не найден: включите Wi-Fi в приложении WebCam и запустите трансляцию") \
X(L_PH_FOUND, "phone.found", L"Телефон: %s (%s)") \
X(L_PH_STREG, "phone.st_noreg", L"Камера не зарегистрирована") \
X(L_PH_STERR, "phone.st_err", L"Камера не создана (ошибка 0x%08X)") \
X(L_PH_STWIN, "phone.st_nowin", L"Камера недоступна (нужна Windows 11)") \
X(L_PH_REG, "phone.register", L"Зарегистрировать камеру…") \
X(L_PH_LAT, "phone.latency", L"Задержка на ПК: %d.%d мс (в камере ещё %d.%d)") \
X(L_PH_REGFAIL, "phone.regfail", L"Не удалось зарегистрировать камеру (код %d)") \
X(L_VOL_SET, "vol.set", L"Окно настройки порога…") \
X(L_VOL_DEV, "vol.device", L"Устройство вывода") \
X(L_VOL_DEVDEF, "vol.device_def", L"По умолчанию") \
X(L_VOL_BOOST, "vol.boost", L"Подтягивать тихое") \
X(L_VOL_BOOSTOFF, "vol.boost_off2", L"выкл") \
X(L_VOL_BOOSTN, "vol.boost_n2", L"+%d%%") \
X(L_VOL_TITLE, "vol.title", L"Стабильная громкость") \
X(L_VOL_LIM, "vol.limit", L"Порог пика: %d%%") \
X(L_VOL_CEIL, "vol.ceil", L"Максимальная громкость: %d%%") \
X(L_VOL_CHK, "vol.check", L"Включено (Win+A)") \
X(L_VOL_TOASTON, "vol.toast_on", L"Стабильная громкость: включена") \
X(L_VOL_TOASTOFF, "vol.toast_off", L"Стабильная громкость: выключена") \
X(L_REC_NOTB, "rec.no_taskbar", L"Не снимать панель задач") \
X(L_REC_CUR, "rec.cursor", L"Снимать курсор мыши") \
X(L_REC_FX, "rec.halo", L"Подсвечивать курсор") \
X(L_REC_TRK, "rec.track", L"Дорожка %d") \
X(L_REC_TRK_OFF, "rec.track_off", L"Нет") \
X(L_REC_TRK_SYS, "rec.track_sys", L"Системный звук (по умолчанию)") \
X(L_REC_TRK_SYSN, "rec.track_sysn", L"Системный звук: %s") \
X(L_REC_TRK_MIC, "rec.track_mic", L"Микрофон: %s") \
X(L_REC_BEEP, "rec.beep", L"Сигнал на дорожках при метке дубля") \
X(L_REC_LVL, "rec.levels", L"Уровень звука у кнопки записи") \
X(L_REC_TAKE, "rec.take", L"Метка дубля %d") \
X(L_REC_FXCFG, "rec.fxcfg", L"Настройки курсора и кликов…") \
X(L_FX_TITLE, "fx.title", L"Курсор мыши в записи") \
X(L_FX_RING, "fx.ring", L"Кольцо при клике") \
X(L_FX_REL, "fx.release", L"Кольцо при отпускании") \
X(L_FX_R, "fx.radius", L"Размер подсветки") \
X(L_FX_A, "fx.opacity", L"Яркость подсветки, %") \
X(L_FX_MS, "fx.ms", L"Длительность кольца, мс") \
X(L_FX_SZ, "fx.size", L"Размер кольца") \
X(L_FX_CH, "fx.colhalo", L"Цвет подсветки") \
X(L_FX_CL, "fx.colleft", L"Левый клик") \
X(L_FX_CR, "fx.colright", L"Правый клик") \
X(L_REC_FPS, "rec.fps", L"%d кадров/с") \
X(L_REC_ALL, "rec.desktop", L"Весь рабочий стол") \
X(L_REC_AREA, "rec.area", L"Выбрать область…") \
X(L_REC_BTN, "rec.btn_monitor", L"Монитор с кнопкой") \
X(L_REC_MON, "rec.monitor", L"Монитор %d (%dx%d)") \
X(L_REC_MIC, "rec.mic", L"Микрофон") \
X(L_REC_MICDEF, "rec.mic_default", L"По умолчанию") \
X(L_REC_MICOFF, "rec.mic_off", L"Без звука") \
X(L_REC_DIR, "rec.open_dir", L"Папка с видео") \
X(L_REC_SAVED, "rec.saved", L"Видео сохранено: %s") \
X(L_REC_AUDSAVED, "rec.audio_saved", L"Звук сохранён: %s") \
X(L_REC_AUDKB, "rec.audio_kbps", L"Диктофон: %d кбит/с") \
X(L_TRAY_AUD, "tray.dictaphone", L"Диктофон") \
X(L_TRAY_CUT, "tray.cut", L"Обрезать запись…") \
X(L_CUT_TITLE, "cut.title", L"Обрезка записи") \
X(L_CUT_OPEN, "cut.open", L"Файл…") \
X(L_CUT_PLAY, "cut.play", L"Играть") \
X(L_CUT_PLAYALL, "cut.play_all", L"Играть всё") \
X(L_CUT_PAUSE, "cut.pause", L"Пауза") \
X(L_CUT_MARKA, "cut.mark_start2", L"Начало") \
X(L_CUT_MARKB, "cut.mark_end2", L"Конец") \
X(L_CUT_CUT, "cut.cut2", L"Удалить") \
X(L_CUT_EDIT, "cut.edit", L"Правка") \
X(L_CUT_UNDO, "cut.undo", L"Отменить") \
X(L_CUT_REDO, "cut.redo", L"Повтор") \
X(L_CUT_RESET, "cut.reset", L"Сбросить") \
X(L_CUT_SAVE, "cut.save", L"Сохранить") \
X(L_CUT_NOTHING, "cut.nothing2", L"Нечего сохранять: нет вырезанных кусков") \
X(L_CUT_SAVING, "cut.saving", L"Сохранение…") \
X(L_CUT_SAVING_PCT, "cut.saving_pct", L"Сохранение… %d%%") \
X(L_CUT_SAVED, "cut.saved", L"Сохранено: %s") \
X(L_CUT_CANCELLED, "cut.cancelled", L"Сохранение отменено") \
X(L_CUT_FAIL, "cut.fail", L"Не удалось сохранить обрезанный файл") \
X(L_CUT_OPENFAIL, "cut.open_fail", L"Не удалось открыть файл: %s") \
X(L_CUT_READY, "cut.ready2", L"Отметьте «Начало» и «Конец» выделения и нажмите «Удалить»") \
X(L_CUT_HINT, "cut.hint2", L"Мышью - выделить, «Начало»/«Конец» - границы, Esc - сброс выделения. Delete - удалить, Ctrl+Z/Ctrl+Shift+Z - отмена/повтор, ←/→ - по ключевым кадрам, Space - играть. «Правка» - вернуть кусок из-под курсора.") \
X(L_CUT_NONE, "cut.no_cuts", L"Нет вырезанных кусков") \
X(L_CUT_CUTS, "cut.cuts", L"Вырезано:") \
X(L_CUT_NOFILE, "cut.no_file", L"Файл не открыт") \
X(L_CUT_LEN, "cut.len", L"Длительность") \
X(L_CUT_STREAMS, "cut.video", L"Видео") \
X(L_CUT_AUDIO, "cut.audio", L"Звук") \
X(L_CUT_KEYS, "cut.keys", L"Ключевых кадров") \
X(L_CUT_FILTER_MEDIA, "cut.filter_media", L"Видео и звук") \
X(L_CUT_FILTER_ALL, "cut.filter_all", L"Все файлы") \
X(L_CUT_CONFIRM, "cut.confirm_reset", L"Сбросить все вырезанные куски?") \
X(L_CUT_NOSEL, "cut.no_selection", L"Сначала отметьте «Начало» и «Конец» выделения") \
X(L_CUT_MANY, "cut.too_many", L"Слишком много вырезанных кусков") \
X(L_CUT_DELETED, "cut.deleted", L"Кусок удалён из записи; Ctrl+Z - отменить") \
X(L_CUT_NOZONE, "cut.no_zone", L"Курсор не внутри вырезанного куска") \
X(L_CUT_EDITING, "cut.editing", L"Кусок возвращён в выделение - поправьте границы и нажмите «Удалить»") \
X(L_CUT_UNDONE, "cut.undone", L"Отменено") \
X(L_CUT_REDONE, "cut.redone", L"Повторено") \
X(L_CUT_RESETDONE, "cut.reset_done", L"Все вырезанные куски сброшены") \
X(L_TRAY_VOICE, "tray.voice", L"Голосовой набор") \
X(L_VOICE_ASK, "voice.ask2", L"Для голосового набора нужно скачать распознаватель речи Whisper (около 3 МБ, github.com) и модель «%s» (huggingface.co; small - около 465 МБ). Файлы сохранятся в папку whisper рядом с программой, дальше всё работает без интернета. Скачать сейчас?") \
X(L_VOICE_REC, "voice.rec", L"Говорите... Ещё раз - закончить") \
X(L_VOICE_WORK, "voice.work", L"Распознаю...") \
X(L_VOICE_DLENG, "voice.dl_engine", L"Скачиваю распознаватель Whisper...") \
X(L_VOICE_DLPROG, "voice.dl_progress", L"Скачиваю модель: %s") \
X(L_VOICE_DLMB, "voice.dl_mb", L"%d МБ") \
X(L_VOICE_READY, "voice.ready", L"Whisper установлен. Голосовой набор готов") \
X(L_VOICE_DLERR, "voice.dl_error2", L"Не удалось скачать Whisper (нужны интернет и Python)") \
X(L_VOICE_EMPTY, "voice.empty", L"Речь не распознана") \
X(L_VOICE_ERR, "voice.error", L"Голосовой набор: ошибка распознавания") \
X(L_VOICE_CMDREC, "voice.cmd_listen2", L"Говорите команду...") \
X(L_VOICE_CMD, "voice.cmd", L"Команда: %s") \
X(L_VOICE_NOCMD, "voice.cmd_unknown", L"Не понял: %s") \
X(L_VOICE_AMBIG, "voice.cmd_ambiguous", L"Не уверен, какая команда: %s") \
X(L_VOICE_CONFIRM, "voice.cmd_confirm", L"Выполнить команду «%s»?") \
X(L_VOICE_BUSY, "voice.busy", L"Голосовой набор сейчас недоступен (идёт запись, распознавание или загрузка)") \
X(L_REC_FAIL, "rec.fail", L"Не удалось начать запись") \
X(L_REC_OV, "rec.ov", L"Оверлей ввода (клавиши, мышь)") \
X(L_REC_OV_ON, "rec.ov_on", L"Включить") \
X(L_REC_OV_OFF, "rec.ov_off", L"Выключен") \
X(L_REC_OV_VID, "rec.ov_video", L"На видео") \
X(L_REC_OV_FILE, "rec.ov_file", L"Отдельным файлом (зелёный фон)") \
X(L_REC_OV_CFG, "rec.ov_cfgall", L"Настроить положение и размер всех…") \
X(L_REC_OV_SHOW, "rec.ov_show", L"Показывать на экране") \
X(L_REC_OV_NOSEL, "rec.ov_nosel", L"Нет включённых оверлеев - выберите режим «На видео» или «Отдельным файлом»") \
X(L_REC_OV_TAG, "rec.ov_tag", L"файл") \
X(L_REC_OV_CAM, "rec.ov_cam", L" [камера]") \
X(L_CC_MENU, "cc.menu", L"Настройка…") \
X(L_CC_TITLE, "cc.title", L"Настройка камеры: %s") \
X(L_CC_W, "cc.w", L"Ширина, px") \
X(L_CC_H, "cc.h", L"Высота, px") \
X(L_CC_ZOOM, "cc.zoom", L"Приближение, %") \
X(L_CC_SHX, "cc.shx", L"Сдвиг по X, %") \
X(L_CC_SHY, "cc.shy", L"Сдвиг по Y, %") \
X(L_CC_CT, "cc.crop_t", L"Обрезка сверху, %") \
X(L_CC_CR, "cc.crop_r", L"Обрезка справа, %") \
X(L_CC_CB, "cc.crop_b", L"Обрезка снизу, %") \
X(L_CC_CL, "cc.crop_l", L"Обрезка слева, %") \
X(L_CC_BRI, "cc.bri", L"Яркость") \
X(L_CC_CON, "cc.con", L"Контраст") \
X(L_CC_SAT, "cc.sat", L"Насыщенность") \
X(L_CC_GAM, "cc.gam", L"Гамма, %") \
X(L_CC_CHK, "cc.chroma", L"Хромакей: убрать цвет") \
X(L_CC_CHC, "cc.chroma_col", L"Цвет…") \
X(L_CC_CHT, "cc.chroma_tol", L"Допуск цвета") \
X(L_CC_CHS, "cc.chroma_soft", L"Мягкость края") \
X(L_CC_RAD, "cc.radius", L"Скругление, px") \
X(L_CC_BW, "cc.bw", L"Рамка, px") \
X(L_CC_BO, "cc.bop", L"Непрозр. рамки, %") \
X(L_CC_BC, "cc.bcol", L"Цвет рамки…") \
X(L_CC_SS, "cc.shadow", L"Тень: размер, px") \
X(L_CC_SO, "cc.shadow_op", L"Непрозр. тени, %") \
X(L_CC_SX, "cc.shadow_x", L"Тень: сдвиг по X") \
X(L_CC_SY, "cc.shadow_y", L"Тень: сдвиг по Y") \
X(L_CC_OP, "cc.opacity", L"Непрозрачность, %") \
X(L_CC_ANG, "cc.angle", L"Наклон, градусы") \
X(L_CC_FPS, "cc.fps", L"Кадров/с (0 - авто)") \
X(L_CC_DEV, "cc.dev", L"Камера") \
X(L_CC_DEV0, "cc.dev0", L"По умолчанию") \
X(L_CC_RES, "cc.res", L"Разрешение") \
X(L_CC_RES0, "cc.res0", L"Авто") \
X(L_CC_ROT, "cc.rot", L"Поворот кадра") \
X(L_CC_MIR, "cc.mirror", L"Зеркало") \
X(L_CC_FIT, "cc.fit", L"Вписать целиком") \
X(L_CC_SHAPE, "cc.shape", L"Форма") \
X(L_CC_SH0, "cc.shape0", L"Прямоугольник") \
X(L_CC_SH1, "cc.shape1", L"Скруглённый прямоугольник") \
X(L_CC_SH2, "cc.shape2", L"Эллипс / круг") \
X(L_CC_MASK, "cc.mask", L"Маска svg/png…") \
X(L_CC_MASKX, "cc.maskx", L"Убрать") \
X(L_CC_NOMASK, "cc.nomask", L"(нет)") \
X(L_CC_SAVE, "cc.save", L"Сохранить") \
X(L_CC_SAVEAS, "cc.saveas", L"Сохранить как…") \
X(L_CC_CLOSE, "cc.close", L"Закрыть") \
X(L_CC_RESETALL, "cc.resetall", L"Сбросить всё") \
X(L_CC_SAVED, "cc.saved", L"Сохранено: %s") \
X(L_CC_FAIL, "cc.fail", L"Не удалось сохранить") \
X(L_CC_ASKSAVE, "cc.asksave", L"Сохранить изменения пресета?") \
X(L_SC_MENU, "sc.menu", L"Сцены") X(L_SC_NEW, "sc.new", L"Сохранить раскладку как новую сцену") X(L_SC_OVR, "sc.overwrite", L"Перезаписать текущую сцену") X(L_SC_REN, "sc.rename", L"Переименовать текущую…") X(L_SC_BTN, "sc.button", L"Кнопка текущей") X(L_SC_BTN0, "sc.button_none", L"нет") X(L_SC_DEL, "sc.delete", L"Удалить текущую") X(L_SC_SHOWBTN, "sc.show_buttons", L"Показывать кнопки сцен") X(L_SC_DIR, "sc.dir", L"Папка scenes") X(L_SC_NAME_T, "sc.name_title", L"Имя сцены") X(L_SC_SAVED, "sc.saved", L"Сцена %d сохранена") X(L_SC_APPLIED, "sc.applied", L"Сцена %d") X(L_SC_EMPTY, "sc.empty", L"Сцен нет") \
X(L_SC_NOSUCH, "sc.nosuch", L"Сцены %d нет") X(L_SC_NOBTN, "sc.nobtn", L"На кнопке %d нет сцены") X(L_SC_DELD, "sc.deleted", L"Сцена %d удалена (в Корзину)") X(L_SC_FAIL, "sc.fail", L"Не удалось выполнить действие со сценой") X(L_REC_OV_PWD, "rec.ov_pwd", L"Не показывать клавиши в полях пароля") \
X(L_REC_OV_DIR, "rec.ov_dir", L"Папка overlays") \
X(L_REC_OV_NONE, "rec.ov_none", L"Пресетов нет (папка overlays)") \
X(L_REC_OV_BAD, "rec.ov_bad", L"Не удалось загрузить пресет") \
X(L_REC_OV_HINT, "rec.ov_hint3", L"Тянуть - перенос, углы или колесо - масштаб, Enter или средний клик - готово, Esc - отмена. Все включённые оверлеи показаны сразу") \
X(L_REC_OV_WARN, "rec.ov_warn", L"Внимание: нажатые клавиши видны в видео - не вводите пароли") \
X(L_PK_COPIED, "picker.copied", L"Цвет %s скопирован в буфер") \
X(L_TRAY_TIMER, "tray.timer", L"Секундомер и таймер") \
X(L_TRAY_CAL, "tray.calendar", L"Календарь") \
X(L_CAL_WND, "cal.window", L"Календарь") \
X(L_CAL_TODAY, "cal.today", L"Сегодня") \
X(L_CAL_MONTHS, "cal.months", L"Январь,Февраль,Март,Апрель,Май,Июнь,Июль,Август,Сентябрь,Октябрь,Ноябрь,Декабрь") \
X(L_CAL_DAYS, "cal.days", L"Пн,Вт,Ср,Чт,Пт,Сб,Вс") \
X(L_CAL_MORE, "cal.more", L"+%d ещё") \
X(L_CAL_CALS, "cal.calendars", L"Календари") \
X(L_CAL_LOCAL, "cal.local", L"Локально") \
X(L_CAL_NOTITLE, "cal.untitled", L"(без названия)") \
X(L_CAL_YEARIN, "cal.year_enter", L"Ввести год…") \
X(L_CAL_COPIED, "cal.copied", L"Скопировано в буфер обмена") \
X(L_CAL_M_DONE, "cal.menu_done", L"Отметить выполненной") \
X(L_CAL_M_UNDONE, "cal.menu_undone", L"Снять отметку выполнения") \
X(L_CAL_YEARIN_T, "cal.year_title", L"Год (число)") \
X(L_CAL_ADD, "cal.add", L"+ Событие") \
X(L_CAL_V_MONTH, "cal.view_month", L"Месяц") \
X(L_CAL_V_WEEK, "cal.view_week", L"Неделя") \
X(L_CAL_V_DAY, "cal.view_day", L"День") \
X(L_CAL_V_LIST, "cal.view_list", L"Список") \
X(L_CAL_V_ALLDAY, "cal.view_allday", L"весь день") \
X(L_CAL_V_TOMORROW, "cal.view_tomorrow", L"Завтра") \
X(L_CAL_V_NONE, "cal.view_none", L"Нет событий") \
X(L_CAL_QUICK, "cal.quick", L"Быстро:") \
X(L_CAL_QHINT, "cal.quick_hint", L"завтра 15:00 встреча, каждый понедельник 10:00 летучка") \
X(L_CAL_SHOWHID, "cal.show_hidden", L"Показывать скрытые") \
X(L_CAL_SAVEFAIL, "cal.save_failed", L"Не удалось сохранить календарь") \
X(L_CAL_M_EDIT, "cal.menu_edit", L"Изменить…") \
X(L_CAL_M_DUP, "cal.menu_dup", L"Дублировать") \
X(L_CAL_M_DEL, "cal.menu_del", L"Удалить…") \
X(L_CAL_M_MOVE, "cal.menu_move", L"Перенести в") \
X(L_CAL_M_UNHIDE, "cal.menu_unhide", L"Вернуть в календарь") \
X(L_CAL_M_NEW, "cal.menu_new", L"Новое событие…") \
X(L_CAL_ED_NEW, "cal.ed_new", L"Новое событие") \
X(L_CAL_ED_EDIT, "cal.ed_edit", L"Событие") \
X(L_CAL_ED_NAME, "cal.ed_name", L"Название") \
X(L_CAL_ED_ALLDAY, "cal.ed_allday", L"Весь день") \
X(L_CAL_ED_START, "cal.ed_start", L"Начало") \
X(L_CAL_ED_END, "cal.ed_end", L"Конец") \
X(L_CAL_ED_TZ, "cal.ed_tz", L"Часовой пояс") \
X(L_CAL_ED_FLOAT, "cal.ed_floating", L"Плавающий (местное время)") \
X(L_CAL_ED_TZLOCAL, "cal.ed_tz_local", L"= %s по местному") \
X(L_CAL_ED_REPEAT, "cal.ed_repeat", L"Повтор") \
X(L_CAL_ED_REPS, "cal.ed_repeats", L"Не повторять,Каждый день,Каждую неделю,Каждый месяц,Каждый год,Свой…") \
X(L_CAL_ED_REPRAW, "cal.ed_repeat_raw", L"Свой (RRULE=%s)") \
X(L_CAL_ED_EVERY, "cal.ed_every", L"Каждые") \
X(L_CAL_ED_UNITS, "cal.ed_units", L"дней,недель,месяцев,лет") \
X(L_CAL_ED_ENDS, "cal.ed_ends", L"Без конца,До даты,Число раз") \
X(L_CAL_ED_ALARMS, "cal.ed_alarms", L"Напоминания") \
X(L_CAL_ED_AUNITS, "cal.ed_alarm_units", L"минут,часов,дней") \
X(L_CAL_ED_AFMT, "cal.ed_alarm_fmt", L"за %d мин,за %d ч,за %d дн,в момент начала") \
X(L_CAL_ED_AADD, "cal.ed_alarm_add", L"Добавить") \
X(L_CAL_ED_ADEL, "cal.ed_alarm_del", L"Убрать") \
X(L_CAL_ED_LOC, "cal.ed_location", L"Место") \
X(L_CAL_ED_DESC, "cal.ed_desc", L"Описание") \
X(L_CAL_ED_SRC, "cal.ed_source", L"Источник") \
X(L_CAL_ED_KEEP, "cal.ed_keep", L"Оставить копию в прежнем источнике") \
X(L_CAL_ED_SAVE, "cal.ed_save", L"Сохранить") \
X(L_CAL_ED_DEL, "cal.ed_delete", L"Удалить…") \
X(L_CAL_ED_SERIES, "cal.ed_series", L"Повторяющееся событие: правка относится ко всей серии") \
X(L_CAL_ED_RECID, "cal.ed_recid", L"Изменённое вхождение серии: правится как обычное событие") \
X(L_CAL_ED_BADDATE, "cal.ed_bad_date", L"Неверная дата (дд.мм.гггг)") \
X(L_CAL_ED_BADTIME, "cal.ed_bad_time", L"Неверное время (чч:мм)") \
X(L_CAL_ED_BADNUM, "cal.ed_bad_number", L"Введите число больше нуля") \
X(L_CAL_DEL_TITLE, "cal.del_title", L"Удаление события") \
X(L_CAL_DEL_ASK, "cal.del_ask", L"Удалить «%s»?") \
X(L_CAL_DEL_SERIES, "cal.del_series", L"Событие повторяется: действие относится ко всей серии.") \
X(L_CAL_DEL_ALL, "cal.del_all", L"Удалить везде") \
X(L_CAL_DEL_HIDE, "cal.del_hide", L"Убрать только из DKeys") \
X(L_CAL_DEL_HINT, "cal.del_hint", L"«Удалить везде» - событие исчезнет и из источника; «Убрать» - останется в источнике, но DKeys его не покажет.") \
X(L_CAL_R_ON, "cal.rem_on", L"Напоминания") \
X(L_CAL_R_SNOOZE, "cal.rem_snooze", L"Отложить") \
X(L_CAL_R_OPEN, "cal.rem_open", L"Открыть") \
X(L_CAL_R_CLOSE, "cal.rem_close", L"Закрыть") \
X(L_CAL_R_SNZ, "cal.rem_snooze_items", L"На 5 минут,На 10 минут,На 30 минут,На 1 час,До начала") \
X(L_CAL_R_IN, "cal.rem_in", L"через %s") \
X(L_CAL_R_AGO, "cal.rem_ago", L"началось %s назад") \
X(L_CAL_R_NOW, "cal.rem_now", L"сейчас") \
X(L_CAL_R_UNITS, "cal.rem_units", L"мин,ч,дн") \
X(L_CAL_R_DAYS, "cal.rem_days", L"сегодня,завтра,весь день") \
X(L_CAL_R_MISSED, "cal.rem_missed", L"Пропущено напоминаний: %d") \
X(L_CAL_SYNC, "cal.sync", L"Синхронизировать") \
X(L_CAL_CONN, "cal.connect", L"Подключить…") \
X(L_CAL_M_COLOR, "cal.menu_color", L"Цвет…") \
X(L_CAL_S_OFF, "cal.sync_off", L"не подключён") \
X(L_CAL_S_BUSY, "cal.sync_busy", L"Синхронизация…") \
X(L_CAL_S_NEVER, "cal.sync_never", L"Ещё не синхронизировалось") \
X(L_CAL_S_NONE, "cal.sync_none", L"Нет подключённых источников: положите скрипт в папку calendars и нажмите «Подключить…»") \
X(L_CAL_S_LAST, "cal.sync_last", L"Синхронизировано в %s") \
X(L_CAL_S_ERR, "cal.sync_error", L"%s: %s") \
X(L_CAL_E_RUN, "cal.err_run", L"не удалось запустить Python (проверьте [General] Python)") \
X(L_CAL_E_TIME, "cal.err_timeout", L"скрипт не ответил за 60 с") \
X(L_CAL_E_EXIT, "cal.err_exit", L"ошибка скрипта (код %d): %s") \
X(L_CAL_E_BAD, "cal.err_bad", L"некорректный ответ скрипта") \
X(L_CAL_E_EVT, "cal.err_events", L"часть событий не отправлена: %s") \
X(L_CAL_E_OFF, "cal.err_off", L"источник не подключён - нажмите «Подключить…»") \
X(L_CAL_T_OK, "cal.sync_done", L"Календарь синхронизирован") \
X(L_CAL_T_NONE, "cal.sync_nothing", L"Нет подключённых источников календаря") \
X(L_CAL_A_ADDED, "cal.act_added", L"Добавлено: «%s» · %s") \
X(L_CAL_A_EMPTY, "cal.act_empty", L"Не получилось добавить событие: нет текста") \
X(L_CAL_A_HEAD, "cal.act_head", L"Сегодня,Завтра,На неделе") \
X(L_CAL_A_NONE, "cal.act_none", L"событий нет") \
X(L_CAL_A_NEXT, "cal.act_next", L"Следующее: «%s» · %s · %s") \
X(L_CAL_A_NONEXT, "cal.act_nonext", L"Ближайших событий нет") \
X(L_TRAY_HISTON, "tray.history_on", L"Своя история буфера") \
X(L_TRAY_SELCOPY, "tray.selcopy", L"Автокопирование выделенного мышью") \
X(L_TRAY_AUTO, "tray.autostart", L"Автозапуск") \
X(L_TRAY_PAUSE, "tray.pause", L"Пауза") \
X(L_TRAY_SCHED, "tray.schedule", L"Расписание") \
X(L_TRAY_GUARD, "tray.guard", L"Сторож VPN") \
X(L_SCH_ON, "schedule.on", L"Включено") \
X(L_SCH_NONE, "schedule.none", L"Нет заданий (секция [Schedule] в ini)") \
X(L_SCH_RUN, "schedule.run", L"Расписание: %s") \
X(L_SCH_BAD, "schedule.bad", L"Расписание: не понял условие «%s»") \
X(L_SCH_END, "schedule.end", L"Расписание: «%s» выполнено и выключено") \
X(L_TRAY_ELEV, "tray.elevate", L"Перезапустить от администратора") \
X(L_TRAY_UNELEV, "tray.unelevate", L"Перезапустить без прав администратора") \
X(L_T_UNELEVFAIL, "toast.unelevate_failed", L"Не удалось запустить DKeys без прав администратора") \
X(L_TRAY_NONAME, "tray.noname", L"(без названия)") \
X(L_TRAY_HIDDEN, "tray.hidden", L"Спрятанные окна") \
X(L_TRAY_INI, "tray.open_ini", L"Открыть DKeys.ini") \
X(L_TRAY_MEM, "tray.open_memory", L"Открыть папку memory") \
X(L_TRAY_RELOAD, "tray.reload", L"Перечитать настройки") \
X(L_TRAY_EXIT, "tray.exit", L"Выход") \
X(L_TRAY_ABOUT, "tray.about", L"О программе") \
X(L_ABOUT_TXT, "about.title", L"DKeys %s — твои самые горячие клавиши!") \
X(L_ABOUT_BODY, "about.body7", L"Помнит всё, что ты копировал (а выделенное мышкой может копировать само), и не осуждает. Набрал «ghbdtn» вместо «привет» — починит. Умеет печатать под диктовку, слушаться голосовых команд и приказов извне — хоть от ИИ-агента. А главное — на хоткей можно повесить что угодно: запуск программы или скрипта, рисование прямо на экране, захват цвета пикселя, запись видео и звука, запись и повтор своих действий мышью и клавиатурой, веб-камеру, секундомер и таймер, укрощение громких звуков и дублирование звука на второе устройство. А ещё всё это умеет срабатывать само — по расписанию, в нужный день и час. А сторож VPN закроет указанные программы, как только трафик пойдёт мимо туннеля, и не даст запустить их без ВПН.") \
X(L_ABOUT_AUTH, "about.authors", L"Придумал DukereD, написал Claude. Ни одна клавиша не пострадала.") \
X(L_ABOUT_ASK, "about.ask", L"Открыть страницу проекта на GitHub?") \
X(L_TRAY_TIPADM, "tray.tip_admin", L"DKeys (администратор)") \
X(L_TAB_HIST, "popup.tab_history", L"История") \
X(L_TAB_LAUNCH, "popup.tab_launch", L"Запуск") \
X(L_TAB_SCR, "popup.tab_scripts", L"Скрипты") \
X(L_TAB_REC, "popup.tab_records", L"Записи") \
X(L_INFO_REC, "popup.info_records3", L"Enter - запустить   Ctrl+Enter - править   Ctrl+E - обрезать   Shift+Enter - папка   Num+ - \u2605   Tab - режим   Esc - закрыть") \
X(L_EMPTY_REC, "popup.records_empty", L"В папке records нет записей. Win+Shift+M - записать действия клавиатуры и мыши") \
X(L_TRAY_MACRO, "tray.macro", L"Запись действий") \
X(L_TRAY_RECS, "tray.records", L"Записи…") \
X(L_DPY_ERR, "dpy.error", L"Скрипт .dpy завершился с ошибкой (код %d)") \
X(L_M_START, "macro.start", L"Запись действий пошла: повторное нажатие или кнопка - стоп") \
X(L_M_SAVED, "macro.saved", L"Записано: records\\%s") \
X(L_M_FOLDER, "macro.folder", L"Папка записей") \
X(L_M_HOVER, "macro.hover", L"Остановка курсора") \
X(L_M_MS, "macro.ms", L"%d мс") \
X(L_M_EMPTY, "macro.empty", L"Запись пуста: ни одного действия") \
X(L_M_STOPPED, "macro.stopped", L"Воспроизведение остановлено") \
X(L_M_UIA, "macro.uia_install", L"Ставлю python-пакет uiautomation (для клика по кнопке)…") \
X(L_M_UIAOK, "macro.uia_ok", L"uiautomation установлен") \
X(L_M_UIAFAIL, "macro.uia_fail", L"Не удалось установить uiautomation: pip install uiautomation") \
X(L_NOEDIT, "toast.not_editable", L"Редактировать можно скрипты и текстовые файлы") \
X(L_INFO_SCR, "popup.info_scripts4", L"T - tmp.py, 1-9 - остальные, Enter - запустить   Ctrl+Enter - править   Shift+Enter - папка   Num+ - \u2605   Tab - режим   Esc - закрыть") \
X(L_EMPTY_SCR, "popup.scripts_empty3", L"В папке scripts нет скриптов (*.py, *.bat, *.cmd, *.ps1, *.vbs)") \
X(L_TRAY_SCR, "tray.scripts", L"Скрипты…") \
X(L_SEARCH, "popup.search", L"Введите для поиска…") \
X(L_INFO_LAUNCH, "popup.info_launch4", L"Enter - запустить   Ctrl+Enter - править скрипт   Shift+Enter - папка   Num+ - \u2605   Tab - режим   Esc - закрыть") \
X(L_INFO_BUF, "popup.info_buffer2", L"%d симв.   цифра/Enter - вставить   Ctrl+цифра - картинка   Del - удалить   F2 - правка   Ins - новая") \
X(L_INFO_HIST, "popup.info_history", L"%d симв.   Enter - вставить   Del - удалить   F2 - правка   Ctrl+1..9 - в буфер") \
X(L_EMPTY_NF, "popup.not_found", L"Ничего не найдено") \
X(L_EMPTY_BUF, "popup.buffer_empty2", L"Буфер %d пуст. Ctrl+Num%d копирует сюда выделенный текст или картинку из буфера обмена, Ins - ввести вручную") \
X(L_EMPTY_HIST, "popup.history_empty", L"История пуста") \
X(L_CANCEL, "dialog.cancel", L"Отмена") \
X(L_ED_NEW, "dialog.buffer_new", L"Буфер %d: новая запись") \
X(L_BUF_FULL, "dialog.buffer_full", L"Буфер %d заполнен. Номер записи для замены (1-%d)") \
X(L_ED_BUF, "dialog.buffer_entry", L"Буфер %d: запись %d") \
X(L_ED_HIST, "dialog.history_entry", L"Запись истории") \
X(L_T_RUNFAIL, "toast.run_failed", L"Не удалось запустить: %.120s") \
X(L_T_PYFAIL, "toast.python_failed", L"Не удалось запустить Python (%.80s)") \
X(L_T_NOFILE, "toast.no_file", L"Файл не найден") \
X(L_T_NOSEL,"toast.no_selection", L"Нет выделенного текста") \
X(L_T_NOSEL2, "toast.no_selection_img", L"Нет выделенного текста и картинки в буфере обмена") \
X(L_T_TOIMG, "toast.to_buffer_img", L"→ буфер %d   (картинка)") \
X(L_T_NOIMG, "toast.no_image", L"В буфере %d нет картинки %d") \
X(L_T_TOPON, "toast.topmost_on", L"Поверх всех: ВКЛ  —  %s") \
X(L_T_TOPOFF, "toast.topmost_off", L"Поверх всех: ВЫКЛ  —  %s") \
X(L_T_TOTRAY, "toast.to_tray", L"Спрятано в трей: %s") \
X(L_T_NOLAYOUT, "toast.need_layouts", L"Для смены раскладки нужны раскладки EN и RU") \
X(L_T_NOLAYTXT, "toast.no_layout_text", L"Нет текста для смены раскладки") \
X(L_T_TOBUF, "toast.to_buffer_len", L"→ буфер %d   (%d симв.)") \
X(L_T_TOBUF2, "toast.to_buffer", L"→ буфер %d") \
X(L_T_NOITEM, "toast.no_item", L"В буфере %d нет записи %d") \
X(L_T_PAUSED, "toast.paused", L"DKeys: пауза") \
X(L_T_WORKING, "toast.working", L"DKeys: работает") \
X(L_T_LISTINI, "toast.launcher_in_ini", L"Список запуска правится в DKeys.ini") \
X(L_T_AUTOFAIL, "toast.autostart_failed", L"Не удалось создать задачу автозапуска") \
X(L_T_RELOADED, "toast.reloaded", L"Настройки перечитаны") \
X(L_CAM_NAME, "cam.default_name", L"Камера") \
X(L_CAM_P0, "cam.prop_device", L"Камера: яркость, контраст…") \
X(L_CAM_P1, "cam.prop_capture", L"Видеопоток: формат (capture pin)…") \
X(L_CAM_P2, "cam.prop_preview", L"Видеопоток: предпросмотр (preview pin)…") \
X(L_CAM_P3, "cam.prop_crossbar", L"Видеовход (crossbar)…") \
X(L_CAM_PTITLE, "cam.prop_title", L"Настройки камеры") \
X(L_CAM_BUSY, "cam.open_failed", L"Не удалось открыть камеру (занята другим приложением?)") \
X(L_CAM_TITLE, "cam.title_fmt", L"Вебкамера - %s") \
X(L_CAM_NONE, "cam.none", L"Камеры не найдены") \
X(L_CAM_MCAM, "cam.menu_camera", L"Камера") \
X(L_CAM_MRES, "cam.menu_resolution", L"Разрешение") \
X(L_CAM_MSET, "cam.menu_settings", L"Настройки") \
X(L_CAM_FULL, "cam.menu_fullscreen", L"Полный экран (F11)") \
X(L_CAM_TOP, "cam.menu_ontop", L"Поверх окон") \
X(L_CAM_WND, "cam.window", L"Вебкамера") \
X(L_CAM_MREC, "cam.menu_rec", L"Регистратор") \
X(L_CAM_ROT, "cam.menu_rotate", L"Поворот") \
X(L_CAM_RECON, "cam.rec_on", L"Записывать кадры") \
X(L_CAM_RECSET, "cam.rec_set", L"Настройки регистратора…") \
X(L_CR_TITLE, "camrec.title", L"Регистратор: %s") \
X(L_CR_INT, "camrec.interval", L"Кадр раз в (секунд):") \
X(L_CR_DIR, "camrec.dir", L"Папка (кадры - в Камера\\год\\месяц\\день):") \
X(L_CR_LIM, "camrec.limit", L"Лимит размера папки (МБ):") \
X(L_CR_Q, "camrec.quality", L"Качество JPEG (10-100):") \
X(L_CR_BAD, "camrec.bad", L"Проверьте значения") \
X(L_CR_FREE, "camrec.minfree", L"Мин. свободно на диске, МБ (0 - не проверять):") \
X(L_CR_HRS, "camrec.hours", L"Писать с часа (0-24) по час:") \
X(L_CR_MOT, "camrec.motion", L"Только при движении, порог 1-50 (0 - выкл):") \
X(L_CR_DARK, "camrec.dark", L"Пропускать тёмные кадры") \
X(L_CR_STAMP, "camrec.stamp", L"Дата и время на кадре") \
X(L_CR_OPEN, "camrec.open", L"Открыть папку") \
X(L_CR_BROWSE, "camrec.browse", L"Папка для кадров") \
X(L_TM_DONE, "timer.done", L"Таймер: время вышло") \
X(L_TM_NEEDTIME, "timer.need_time2", L"Задайте время: меню - Ввести время или Избранное") \
X(L_TM_INPUT, "timer.input_title", L"Таймер: минуты, м:с или ч:м:с") \
X(L_TM_BYTIME, "timer.by_time", L"По времени") \
X(L_TM_BADTIME, "timer.bad_time", L"Введите время в формате ч:м или ч:м:с (часы 0-23)") \
X(L_TM_CANCELED, "timer.shutdown_canceled", L"Выключение отменено") \
X(L_TM_SHUTMSG, "timer.shutdown_note", L"DKeys: таймер") \
X(L_TM_SWPAUSE, "timer.sw_pause", L"Секундомер: пауза") \
X(L_TM_SWSTART, "timer.sw_start", L"Секундомер: старт") \
X(L_TM_SWRESET, "timer.sw_reset", L"Секундомер: сбросить") \
X(L_TM_SWOPEN, "timer.sw_open", L"Секундомер") \
X(L_TM_CLICKST, "timer.click_start", L"Старт по клику") \
X(L_TM_CLICK1, "timer.click_n1", L"%d клик") \
X(L_TM_CLICK2, "timer.click_n2", L"%d клика") \
X(L_TM_CLICK5, "timer.click_n5", L"%d кликов") \
X(L_TM_TPAUSE, "timer.t_pause", L"Таймер: пауза") \
X(L_TM_TSTART, "timer.t_start", L"Таймер: старт") \
X(L_TM_TRESET, "timer.t_reset", L"Таймер: сбросить") \
X(L_TM_ENTER, "timer.enter_time", L"Ввести время…") \
X(L_TM_FAVADD, "timer.fav_add", L"Добавить текущее в избранное") \
X(L_TM_FAVDEL, "timer.fav_remove", L"Убрать из избранного") \
X(L_TM_TIME, "timer.favorites", L"Избранное") \
X(L_TM_SLOT, "timer.slot_num", L"%d") \
X(L_TM_E0, "timer.end_signal2", L"писк") \
X(L_TM_E1, "timer.end_off2", L"выключить") \
X(L_TM_E2, "timer.end_reboot2", L"перезагрузка") \
X(L_TM_FAVCHK, "timer.fav_check", L"в избранное") \
X(L_TM_END, "timer.end_action", L"По окончании таймера") \
X(L_TM_FG, "timer.color_font", L"Цвет цифр…") \
X(L_TM_BG, "timer.color_bg", L"Цвет фона…") \
X(L_TM_ALPHA, "timer.opacity", L"Непрозрачность фона") \
X(L_TM_SIZE, "timer.size", L"Размер цифр") \
X(L_TM_VIEW, "timer.view", L"Вид") \
X(L_TM_CANCEL, "timer.cancel_shutdown", L"Отменить выключение/перезагрузку") \
X(L_TM_CLOSE, "timer.close", L"Закрыть") \
X(L_D_TT0, "draw.tip_pen", L"Перо") \
X(L_D_TT1, "draw.tip_marker", L"Маркер") \
X(L_D_TT2, "draw.tip_arrow", L"Стрелка") \
X(L_D_TT3, "draw.tip_line", L"Линия") \
X(L_D_TT4, "draw.tip_rect", L"Прямоугольник") \
X(L_D_TT5, "draw.tip_ellipse", L"Овал") \
X(L_D_TT6, "draw.tip_text", L"Текст (Enter - готово, Shift+Enter - новая строка)") \
X(L_D_TT7, "draw.tip_number", L"Нумерованная метка") \
X(L_D_TT8, "draw.tip_blur", L"Скрыть (пикселизация), например пароль") \
X(L_D_TT9, "draw.tip_eraser", L"Ластик (убирает фигуру целиком)") \
X(L_D_TT10, "draw.tip_spot", L"Выделить область: всё остальное затемняется") \
X(L_D_TT11, "draw.tip_crop", L"Область сохранения: в буфер и в файл попадёт только она") \
X(L_D_TT12, "draw.tip_loupe", L"Лупа: увеличивает круг (радиус - до курсора, толщина - степень)") \
X(L_D_TT13, "draw.tip_undo", L"Отменить") \
X(L_D_TT14, "draw.tip_redo", L"Вернуть") \
X(L_D_TT15, "draw.tip_mode", L"Режим: снимок экрана / поверх живого экрана") \
X(L_D_TT16, "draw.tip_monitor", L"Следующий монитор, с Shift - предыдущий (рисунки очищаются)") \
X(L_D_TT17, "draw.tip_copy", L"Копировать в буфер и закрыть") \
X(L_D_TT18, "draw.tip_save", L"Сохранить в PNG и закрыть") \
X(L_D_TT19, "draw.tip_close", L"Закрыть без сохранения") \
X(L_D_TTHALO, "draw.tip_halo", L"Подсветка курсора (для показа экрана)") \
X(L_D_TTCOL, "draw.tip_color", L"Цвет") \
X(L_D_TTWID, "draw.tip_width", L"Толщина") \
X(L_D_STATIC, "draw.mode_static", L"Фото") \
X(L_D_COPIED, "draw.copied", L"Скриншот скопирован в буфер обмена") \
X(L_D_COPYFAIL, "draw.copy_failed", L"Не удалось скопировать скриншот") \
X(L_D_SAVED, "draw.saved", L"Сохранено: %s") \
X(L_D_SAVEFAIL, "draw.save_failed", L"Не удалось сохранить PNG") \
X(L_D_GDIFAIL, "draw.gdi_failed", L"Не удалось запустить GDI+") \
X(L_D_MEMFAIL, "draw.no_memory", L"Не хватает памяти для снимка экрана")
#define LE_(e, k, t) e,
#define LT_(e, k, t) {L##k, t},
enum { LANG_LIST(LE_) L_COUNT };
struct LangEnt { const wchar_t *key, *def; };
static const LangEnt kLang[L_COUNT] = { LANG_LIST(LT_) };
static wchar_t *g_lsTxt[L_COUNT]; static wchar_t g_lang[16] = L"ru";
static const wchar_t *Tr(int id) { return g_lsTxt[id] ? g_lsTxt[id] : kLang[id].def; }

/* ---------- util ---------- */
static void *Alloc(SIZE_T n) { return HeapAlloc(g_heap, HEAP_ZERO_MEMORY, n ? n : 1); }
static void *Realloc(void *p, SIZE_T n) { return p ? HeapReAlloc(g_heap, HEAP_ZERO_MEMORY, p, n) : Alloc(n); }
static void Free(void *p) { if (p) HeapFree(g_heap, 0, p); }
static wchar_t *DupN(const wchar_t *s, int n) { wchar_t *p = (wchar_t *)Alloc((n + 1) * sizeof(wchar_t)); memcpy(p, s, n * sizeof(wchar_t)); return p; }
static wchar_t *Dup(const wchar_t *s) { if (!s) s = L""; return DupN(s, lstrlenW(s)); }
static void Cat(wchar_t *d, int cap, const wchar_t *s) { int n = lstrlenW(d); lstrcpynW(d + n, s, cap - n); }

static void BufAdd(Buf *b, const wchar_t *s, int n = -1) {
    if (n < 0) n = lstrlenW(s);
    if (b->n + n + 1 > b->cap) {
        int c = b->cap ? b->cap : 256;
        while (c < b->n + n + 1) c *= 2;
        b->p = (wchar_t *)Realloc(b->p, c * sizeof(wchar_t)); b->cap = c;
    }
    memcpy(b->p + b->n, s, n * sizeof(wchar_t)); b->n += n; b->p[b->n] = 0;
}
static void BBAdd(BB *b, const void *s, DWORD n) {
    if (b->n + n > b->cap) {
        DWORD c = b->cap ? b->cap : 1024;
        while (c < b->n + n) c *= 2;
        b->p = (BYTE *)Realloc(b->p, c); b->cap = c;
    }
    memcpy(b->p + b->n, s, n); b->n += n;
}
static int ToInt(const wchar_t *s) {
    while (*s == L' ') s++;
    int sg = 1; if (*s == L'-') { sg = -1; s++; }
    int v = 0; while (*s >= L'0' && *s <= L'9') v = v * 10 + (*s++ - L'0');
    return v * sg;
}
static DWORD HexVal(const wchar_t *s) {
    if (*s == L'#') s++;
    DWORD v = 0;
    for (;; s++) { int d; wchar_t c = *s; if (c >= L'0' && c <= L'9') d = c - L'0'; else if ((c | 32) >= L'a' && (c | 32) <= L'f') d = (c | 32) - L'a' + 10; else break; v = v * 16 + d; }
    return v & 0xFFFFFF;
}
static int Clamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static wchar_t Low(wchar_t c) { return (wchar_t)(UINT_PTR)CharLowerW((LPWSTR)(UINT_PTR)c); }
static BOOL ContainsI(const wchar_t *h, const wchar_t *nd) {
    if (!*nd) return TRUE;
    int nl = lstrlenW(nd);
    for (; *h; h++) {
        int i = 0;
        while (i < nl && h[i] && Low(h[i]) == Low(nd[i])) i++;
        if (i == nl) return TRUE;
    }
    return FALSE;
}

static wchar_t *FromUtf8(const char *s, int n) {
    if (n >= 3 && (BYTE)s[0] == 0xEF && (BYTE)s[1] == 0xBB && (BYTE)s[2] == 0xBF) { s += 3; n -= 3; }
    int w = n > 0 ? MultiByteToWideChar(CP_UTF8, 0, s, n, NULL, 0) : 0;
    wchar_t *p = (wchar_t *)Alloc((w + 1) * sizeof(wchar_t));
    if (w) MultiByteToWideChar(CP_UTF8, 0, s, n, p, w);
    return p;
}
static char *ToUtf8(const wchar_t *s, int *len) {
    int n = lstrlenW(s);
    int b = n ? WideCharToMultiByte(CP_UTF8, 0, s, n, NULL, 0, NULL, NULL) : 0;
    char *p = (char *)Alloc(b + 1);
    if (b) WideCharToMultiByte(CP_UTF8, 0, s, n, p, b, NULL, NULL);
    *len = b; return p;
}
static BYTE *ReadAll(const wchar_t *path, DWORD *size) {
    HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
    if (h == INVALID_HANDLE_VALUE) return NULL;
    DWORD sz = GetFileSize(h, NULL), got = 0;
    BYTE *p = (BYTE *)Alloc(sz + 2);
    if (!ReadFile(h, p, sz, &got, NULL)) got = 0;
    CloseHandle(h); *size = got; return p;
}
static BOOL WriteAtomic(const wchar_t *path, const void *data, DWORD size) {
    wchar_t tmp[MAX_PATH + 8];
    lstrcpynW(tmp, path, MAX_PATH); Cat(tmp, MAX_PATH + 8, L".tmp");
    HANDLE h = CreateFileW(tmp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return FALSE;
    DWORD w = 0;
    BOOL ok = WriteFile(h, data, size, &w, NULL) && w == size;
    if (ok) FlushFileBuffers(h);
    CloseHandle(h);
    if (ok) ok = MoveFileExW(tmp, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
    if (!ok) DeleteFileW(tmp);
    return ok;
}
static void WriteText(const wchar_t *path, const wchar_t *text) {
    int n; char *u = ToUtf8(text, &n);
    WriteAtomic(path, u, n); Free(u);
}
static void MemPath(wchar_t *out, const wchar_t *name) { lstrcpynW(out, g_memDir, MAX_PATH); Cat(out, MAX_PATH, name); }
#include "calendar.h"                                   // ядро календаря (события, ICS, повторы, часовые пояса); tests\run.cmd
#include "calview.h"                                   // логика вида календаря (сетка месяца, события по дням); tests\run.cmd
#include "calsync.h"                                   // синхронизация календаря со скриптами-источниками (слияние, запуск скрипта); tests\run.cmd

static BOOL IsDark(void) {
    DWORD v = 1, sz = 4;
    RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                 L"AppsUseLightTheme", RRF_RT_REG_DWORD, NULL, &v, &sz);
    return v == 0;
}

#ifdef DKDEBUG
static void Log(const wchar_t *fmt, ...) {
    wchar_t b[600], p[MAX_PATH]; int n = wsprintfW(b, L"%u.%03u ", GetTickCount() / 1000 % 1000, GetTickCount() % 1000);
    va_list ap; va_start(ap, fmt); n += wvsprintfW(b + n, fmt, ap); va_end(ap);
    lstrcpyW(b + n, L"\r\n"); n += 2;
    GetTempPathW(MAX_PATH, p); lstrcatW(p, L"dkeys.log");
    char u[1300]; int l = WideCharToMultiByte(CP_UTF8, 0, b, n, u, 1300, NULL, NULL);
    HANDLE h = CreateFileW(p, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_ALWAYS, 0, NULL);
    if (h != INVALID_HANDLE_VALUE) { DWORD w; WriteFile(h, u, l, &w, NULL); CloseHandle(h); }
}
#else
#define Log(...) ((void)0)
#endif

// След причины выхода (всегда включён, одна строка на событие): %TEMP%\dkeys_exit.log - чтобы понять, почему DKeys пропал из трея
static void ExitTrace(const wchar_t *why, UINT64 a = 0) {
    wchar_t b[200], p[MAX_PATH]; SYSTEMTIME st; GetLocalTime(&st);
    int n = wsprintfW(b, L"%04u-%02u-%02u %02u:%02u:%02u pid=%u %s %u\r\n", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, GetCurrentProcessId(), why, (UINT)a);
    GetTempPathW(MAX_PATH, p); lstrcatW(p, L"dkeys_exit.log");
    char u[500]; int l = WideCharToMultiByte(CP_UTF8, 0, b, n, u, 500, NULL, NULL);
    HANDLE h = CreateFileW(p, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_ALWAYS, 0, NULL);
    if (h != INVALID_HANDLE_VALUE) { DWORD w; WriteFile(h, u, l, &w, NULL); CloseHandle(h); }
}

/* ---------- toast ---------- */
static wchar_t g_toastText[600]; static BOOL g_toastMulti;       // g_toastMulti: текст из нескольких строк (список событий) - слева, показывается дольше
static HFONT g_toastFont;
static BOOL g_toastDark;

static LRESULT CALLBACK ToastProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps);
        RECT rc; GetClientRect(h, &rc);
        HBRUSH bg = CreateSolidBrush(g_toastDark ? RGB(45, 45, 45) : RGB(250, 250, 250));
        HBRUSH bd = CreateSolidBrush(g_toastDark ? RGB(90, 90, 90) : RGB(160, 160, 160));
        FillRect(dc, &rc, bg); FrameRect(dc, &rc, bd);
        DeleteObject(bg); DeleteObject(bd);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, g_toastDark ? RGB(235, 235, 235) : RGB(30, 30, 30));
        SelectObject(dc, g_toastFont);
        if (g_toastMulti) { RECT t = rc; int pad = MulDiv(14, GetDpiForSystem(), 96); t.left += pad; t.right -= pad; DrawTextW(dc, g_toastText, -1, &t, DT_LEFT | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS); }
        else DrawTextW(dc, g_toastText, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
        EndPaint(h, &ps); return 0;
    }
    case WM_TIMER: KillTimer(h, 1); ShowWindow(h, SW_HIDE); return 0;
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_NCHITTEST: return HTTRANSPARENT;
    }
    return DefWindowProcW(h, m, w, l);
}
static void Toast(const wchar_t *t) {
    if (!g_toasts) return;
    int dpi = GetDpiForSystem();
    if (!g_toastFont) g_toastFont = CreateFontW(-MulDiv(11, dpi, 72), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    if (!g_hwndToast)
        g_hwndToast = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"DKToast", L"", WS_POPUP, 0, 0, 10, 10, NULL, NULL, g_inst, NULL);
    int nl = 0; for (const wchar_t *q = t; *q; q++) if (*q == L'\n') nl++;
    g_toastMulti = nl > 0; lstrcpynW(g_toastText, t, g_toastMulti ? 600 : 200);
    g_toastDark = IsDark();
    HDC dc = GetDC(NULL); HGDIOBJ o = SelectObject(dc, g_toastFont);
    SIZE sz; if (g_toastMulti) { RECT cr = {0, 0, 0, 0}; DrawTextW(dc, g_toastText, -1, &cr, DT_CALCRECT | DT_NOPREFIX); sz.cx = cr.right; sz.cy = cr.bottom; } else GetTextExtentPoint32W(dc, g_toastText, lstrlenW(g_toastText), &sz);
    SelectObject(dc, o); ReleaseDC(NULL, dc);
    int w = sz.cx + MulDiv(36, dpi, 96), h = sz.cy + MulDiv(18, dpi, 96);
    POINT pt; GetCursorPos(&pt);
    MONITORINFO mi; mi.cbSize = sizeof mi;
    GetMonitorInfoW(MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST), &mi);
    int x = (mi.rcWork.left + mi.rcWork.right - w) / 2, y = mi.rcWork.bottom - h - MulDiv(60, dpi, 96);
    SetWindowPos(g_hwndToast, HWND_TOPMOST, x, y, w, h, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    InvalidateRect(g_hwndToast, NULL, TRUE);
    SetTimer(g_hwndToast, 1, g_toastMulti ? 3500 + 600 * nl : 1100, NULL);
}

/* ---------- INI ---------- */
typedef void (*IniCb)(const wchar_t *sect, const wchar_t *key, const wchar_t *val);

static void IniParse(wchar_t *text, IniCb cb) {
    wchar_t sect[64] = L"";
    wchar_t *p = text;
    while (*p) {
        wchar_t *ls = p; while (*p && *p != L'\n') p++;
        wchar_t *le = p; if (*p) p++;
        while (le > ls && le[-1] == L'\r') le--;
        while (ls < le && (*ls == L' ' || *ls == L'\t')) ls++;
        while (le > ls && (le[-1] == L' ' || le[-1] == L'\t')) le--;
        if (ls == le || *ls == L';' || *ls == L'#') continue;
        if (*ls == L'[') {
            wchar_t *r = ls + 1; int i = 0;
            while (r < le && *r != L']' && i < 63) sect[i++] = *r++;
            sect[i] = 0; continue;
        }
        wchar_t *eq = ls; while (eq < le && *eq != L'=') eq++;
        if (eq == le) continue;
        wchar_t *ke = eq; while (ke > ls && (ke[-1] == L' ' || ke[-1] == L'\t')) ke--;
        wchar_t *vs = eq + 1; while (vs < le && (*vs == L' ' || *vs == L'\t')) vs++;
        wchar_t save = *le; *ke = 0; *le = 0;
        cb(sect, ls, vs);
        *le = save;
    }
}

static void IniSet(const wchar_t *sect, const wchar_t *key, const wchar_t *val) {
    DWORD sz = 0; BYTE *raw = ReadAll(g_ini, &sz);
    wchar_t *t = raw ? FromUtf8((char *)raw, sz) : Dup(L"");
    Free(raw);
    Buf out = {0};
    BOOL inSect = FALSE, done = FALSE, found = FALSE;
    int klen = lstrlenW(key), slen = lstrlenW(sect);
    wchar_t *p = t;
    while (*p) {
        wchar_t *ls = p; while (*p && *p != L'\n') p++;
        wchar_t *le = p; BOOL hasNl = (*p == L'\n'); if (hasNl) p++;
        wchar_t *ce = le; if (ce > ls && ce[-1] == L'\r') ce--;
        wchar_t *a = ls; while (a < ce && (*a == L' ' || *a == L'\t')) a++;
        if (a < ce && *a == L'[') {
            if (inSect && !done) { if (val) { BufAdd(&out, key); BufAdd(&out, L"="); BufAdd(&out, val); BufAdd(&out, L"\r\n"); } done = TRUE; }
            wchar_t *r = a + 1; wchar_t *rs = r;
            while (r < ce && *r != L']') r++;
            inSect = ((r - rs) == slen && CompareStringOrdinal(rs, slen, sect, slen, TRUE) == CSTR_EQUAL);
            if (inSect) found = TRUE;
            BufAdd(&out, ls, (int)(p - ls)); continue;
        }
        if (inSect && !done && a < ce && *a != L';' && *a != L'#') {
            wchar_t *eq = a; while (eq < ce && *eq != L'=') eq++;
            if (eq < ce) {
                wchar_t *ke = eq; while (ke > a && (ke[-1] == L' ' || ke[-1] == L'\t')) ke--;
                if ((ke - a) == klen && CompareStringOrdinal(a, klen, key, klen, TRUE) == CSTR_EQUAL) {
                    if (val) { BufAdd(&out, key); BufAdd(&out, L"="); BufAdd(&out, val); if (hasNl) BufAdd(&out, L"\r\n"); }          // val == NULL: строка удаляется
                    done = TRUE; continue;
                }
            }
        }
        BufAdd(&out, ls, (int)(p - ls));
    }
    if (!val) {}
    else if (inSect && !done) {
        if (out.n && out.p[out.n - 1] != L'\n') BufAdd(&out, L"\r\n");
        BufAdd(&out, key); BufAdd(&out, L"="); BufAdd(&out, val); BufAdd(&out, L"\r\n");
    } else if (!found) {
        if (out.n && out.p[out.n - 1] != L'\n') BufAdd(&out, L"\r\n");
        BufAdd(&out, L"["); BufAdd(&out, sect); BufAdd(&out, L"]\r\n");
        BufAdd(&out, key); BufAdd(&out, L"="); BufAdd(&out, val); BufAdd(&out, L"\r\n");
    }
    if (out.p) WriteText(g_ini, out.p);
    Free(out.p); Free(t);
}

static const char *kIni1 = u8R"INI(; DKeys - настройки. Комментарии - только на отдельных строках (начинаются с ; или #).
; После правки: значок в трее -> "Перечитать настройки".
; Описание - у каждой секции ниже. Секции модулей ([Draw] [Record] [Overlay] [Timer] [Camera]) правятся и из меню значка.

[General]
; Своя история буфера (Win+V). 0 - выключена и Win+V работает как в Windows. Переключается из меню в трее.
HistoryEnabled=0
HistoryMax=50
; Записей в каждом буфере 1-9 (не больше 10: цифры 1-9 и 0)
BufferSize=10
; Через сколько мс после того, как приложение забрало вставляемый текст, возвращать прежнее содержимое буфера
PasteDelay=300
; Сколько мс ждать, пока приложение скопирует выделенное
CopyTimeout=600
; Смена раскладки: 0 - весь набранный текст (с последнего Enter/клика/стрелки), 1 - только последнее слово
LayoutWord=0
; После смены раскладки текста переключить и раскладку клавиатуры
LayoutSwitch=1
; Чем запускать py-макросы: python.exe, pythonw.exe (без окна) или полный путь
Python=python.exe
; 1 - после pyrun и запуска из меню скриптов окно остаётся открытым (pause)
PyRunPause=1
; Всплывающие подсказки внизу экрана
Toasts=1
; В пипетке при зажатом Alt мышь движется медленнее в N раз (точное наведение). 0 или 1 - выключено
MouseSlow=4
; 0 - работать без прав администратора: DKeys, запущенный от админа (автозапуск, обновление, сборка), перезапустится без прав.
;   Тогда хуки не видят окон, запущенных от админа. Только для одного запуска: DKeys.exe /noadmin (или /admin)
Admin=1
; Язык интерфейса: файл langs\<язык>.ini (создаётся сам; для перевода скопируйте ru.ini и поменяйте тексты)
Language=ru

[Hotkeys]
; Клавиши = действие
;   Модификаторы: Win Ctrl Alt Shift
;   Клавиши: A-Z 0-9 F1-F24 Num0-Num9 NumDot NumMul NumAdd NumSub NumDiv Space Enter Tab Esc Back
;            Ins Del Home End PgUp PgDn Left Right Up Down Tilde Minus Equals Comma Period Slash
;            Backslash Semicolon Quote LBracket RBracket PrintScreen Pause Apps
;   Действия:
;     copy N                    выделенное - в буфер N (1-9), записью наверх; основной буфер Windows не трогается.
;                               Если вместо текста скопирована картинка (или она уже лежит в буфере Windows) - сохраняется картинка: до 10 PNG в каждом буфере
;                               (memory\N_1.png...), миниатюры внизу окна буфера, вставка - клик по миниатюре или Ctrl+цифра (0 - десятая)
;     buffer [N]                меню буфера N (без N - последний): цифра 1-9,0 или Enter вставляет запись
;     paste N M                 сразу вставить запись M (1-10) буфера N
;     history                   меню истории (работает при HistoryEnabled=1, иначе клавиша уходит системе)
;     launcher                  меню быстрого запуска (секция [Launcher] и файлы папки runs: exe, lnk, bat, ps1 или любой файл - откроется стандартной программой)
;     scripts                   меню скриптов (*.py, *.bat, *.cmd, *.ps1, *.vbs, *.dpy): заголовок из первой строки-комментария; для пары с общим именем показывается и запускается bat/cmd/vbs, заголовок читается из скрипта; T - tmp.py, цифры - остальные
;     layout                    исправить раскладку: последний набранный текст, а если его нет - выделенный (строка, если выделения нет);
;                               повторное нажатие сразу после этого возвращает текст обратно
;     run КОМАНДА [@ ПАПКА]     запустить программу/файл/ссылку (ПАПКА - рабочая папка)
;     admin КОМАНДА [@ ПАПКА]   то же от администратора
;     run noadmin КОМАНДА       без прав администратора, даже если DKeys работает от админа (и в [Scripts], [Launcher]: noadmin скрипт.py)
;     py СКРИПТ [арг] [@ ПАПКА] скрипт из папки scripts (*.py, *.bat, *.cmd, *.ps1, *.vbs, *.dpy). Выделенный текст: переменные окружения DKEYS_SEL и DKEYS_SEL_FILE
;     pyrun                     выделенный текст выполнить как скрипт Python (scripts\tmp.py)
;     topmost                   окно "поверх всех" вкл/выкл
;     totray                    спрятать окно (вернуть - из меню значка в трее)
;     pause                     пауза/продолжить хоткеи
;     webcam                    окно предпросмотра веб-камеры (секция [Camera])
;     stopwatch / timer         секундомер / таймер: старт-пауза (секция [Timer])
;     calendar [подкоманда]     календарь (секция [Calendar]); без подкоманды - окно. Подкоманды: add ФРАЗА (событие по быстрому вводу в источнике по умолчанию:
;                               «calendar add завтра 15:00 встреча»), remind ФРАЗА (то же с напоминанием в момент начала), today | tomorrow | week (окно на этом дне / неделе),
;                               agenda [today|tomorrow|week] (список событий тостом), next (ближайшее событие тостом), sync (синхронизировать без окна)
;     colorpicker / picker      пипетка: клик - цвет пикселя (#RRGGBB) в буфер, стрелки - сдвиг на 1 пиксель, Esc - отмена
;     draw                      рисовалка на экране (секция [Draw])
;     record                    запись экрана в mp4 (секции [Record] и [Overlay])
;     scene [N]                 сцена оверлеев записи №N (без номера - следующая по кругу); scenebtn N - сцена с кнопки N (1..5) под кнопкой записи
;     volume                    стабильная громкость вкл/выкл (секция [Volume])
;     volumeset                 окно настройки порога громкости
;     duplicate                 дублирование звука на второе устройство вкл/выкл (секция [Duplicate])
;     phonevertical             камера телефона: вертикальный холст 9:16 вкл/выкл (секция [Phone])
;     macro                     запись действий клавиатуры и мыши: 1-е нажатие - кнопка на экране, 2-е - старт, 3-е - стоп (или кнопка: клик - старт/пауза, Ctrl+клик - стоп);
;                               результат - скрипт records\rec_*.py (настройки скорости, повторов и клика по кнопке - в начале скрипта). Пока скрипт воспроизводится, это же
;                               действие его останавливает. Секция [Macro]: HoverMs - через сколько мс неподвижности записывать положение курсора
;     records                   меню записей (папка records)
;     audio (или dictaphone)    диктофон: запись звука с микрофона в .m4a; те же кнопка и управление, что у записи экрана (микрофон, папка, качество - в «Настройки записи»)
;     voice (или dictation), voicecmd (голосовая команда)     голосовой набор: 1-е нажатие - запись с микрофона, 2-е - распознавание (whisper.cpp, без интернета), текст вставляется в место курсора; язык - по раскладке (секция [Voice])
;     take                      метка дубля во время записи экрана / диктофона (сигнал на дорожках и строка в одноимённом .txt); traymenu во время записи делает то же
;     kill ПРОЦЕСС [, ПРОЦЕСС]      убить процессы (имя exe или часть пути) вместе с дочерними: kill claude.exe. То же делает сторож [Guard]
;     exit                          закрыть DKeys (например, DKeys.exe do exit перед заменой exe)
; Win+цифры буферов перекрывают запуск закреплённых программ на панели задач.
; В меню буфера: Del - удалить, F2 - править, Ins - новая запись, Ctrl+Вверх/Вниз - переставить,
; Влево/Вправо или Win+цифра - другой буфер, Ctrl+цифра - скопировать запись в буфер, Tab - история/запуск.
Ctrl+Num1=copy 1
Ctrl+Num2=copy 2
Ctrl+Num3=copy 3
Ctrl+Num4=copy 4
Ctrl+Num5=copy 5
Ctrl+Num6=copy 6
Ctrl+Num7=copy 7
Ctrl+Num8=copy 8
Ctrl+Num9=copy 9
Win+Num1=buffer 1
Win+Num2=buffer 2
Win+Num3=buffer 3
Win+Num4=buffer 4
Win+Num5=buffer 5
Win+Num6=buffer 6
Win+Num7=buffer 7
Win+Num8=buffer 8
Win+Num9=buffer 9
Win+Num0=buffer
Win+V=history
Win+Tilde=launcher
Win+P=scripts
Win+A=volume
Win+Shift+A=volumeset
Win+Shift+D=duplicate
Win+Shift+M=macro
Win+Shift+N=records
Ctrl+Win+S=audio
Win+G=voice
Win+Z=voicecmd
Win+Q=traymenu
Ctrl+Tilde=layout
Win+C=run calc.exe
Win+O=topmost
Win+NumMul=totray
Win+W=run python.exe wm.py @ D:\woodman
Win+Y=pyrun
Win+K=webcam
Win+S=draw
Win+Shift+C=colorpicker
Win+Shift+R=record
Alt+Win+C=calendar
)INI";
static const char *kIni2 = u8R"INI(
[Schedule]
; Расписание: Название=когда | что. Пункт «Расписание» в меню значка включает и выключает всё сразу и каждое задание отдельно
; Слово off в начале условия выключает задание (меню «Расписание» ставит и убирает его само: Отчёт=off mon,wed,fri at 09:30 | ...).
; Время последнего запуска хранится в memory\schedule.state, поэтому «раз в 2 дня» держится и после перезапуска.
; ЧТО - любое действие, как справа от хоткея: run / admin программа, py скрипт, macro, record и т.д.
;   Запись действий: py rec_имя.py (она в папке records). Скрипт .dpy вставит результат туда, где сейчас фокус.
;   admin показывает запрос UAC, если сам DKeys не запущен от администратора. Выделенный текст скриптам по расписанию не передаётся.
;   Запись (macro) не запускается на заблокированном экране - ждёт разблокировки.
; КОГДА - слова через пробел, порядок любой. Время 24 часа ЧЧ:ММ. Длительность - число и буква: 30s 5m 2h 1d 1w (без буквы - минуты).
;   Повтор:
;     every 15m / every 2h / every 30s        каждые 15 минут, 2 часа, 30 секунд (минимум 5 с) от прошлого запуска
;     every 2d at 03:00                       каждые 2 дня в 03:00 (at - одно время или несколько: at 09:00,13:30,18:00)
;     every 2w on mon at 08:00                раз в 2 недели по понедельникам
;     every 3mo on 1 at 10:00                 раз в 3 месяца, 1-го числа
;     daily at 08:00                          каждый день
;     weekdays at 09:00  /  weekends at 11:00 по будням / по выходным
;     mon,wed,fri at 18:30                    по дням недели: mon tue wed thu fri sat sun, диапазон mon-fri (sat-mon тоже можно)
;     monthly on 1,15,last at 10:00           каждый месяц: числа 1-31 и last (последний день месяца)
;     once 2026-12-31 23:59                   один раз (дату можно не писать - сегодня)
;   Ограничения для every Nm / every Nh:
;     from 09:00 to 18:00                     только в этом окне времени
;     on weekdays  /  on mon-fri  /  on sat,sun   только в эти дни
;   События (вместо времени): on start (запуск DKeys), on unlock, on lock, on wake (после сна),
;     on idle 10m (10 минут без мыши и клавиатуры - срабатывает один раз за простой), on ac / on battery (питание от сети / от батареи)
;   Дополнения:
;     delay 5m      выполнить не сразу, а через 5 минут после срабатывания (подходит и событиям: on start delay 5m)
;     catchup       если время наступило, пока компьютер спал или был выключен - выполнить один раз при включении (без него такой запуск пропускается;
;                   опоздание меньше 90 секунд считается нормой)
;     times 5       выполнить 5 раз и выключить задание (слово off в ini; включить снова - из меню, отсчёт начнётся заново)
;     until 2026-12-31 [23:59]   не выполнять после этой даты (время можно не писать - до конца дня) и выключить задание
;     until exit 13  выключить задание, когда py/run/admin завершится с кодом 13 (в скрипте sys.exit(13); другие коды - работает дальше)
; Примеры (уберите «;» в начале строки):
;   Бэкап=every 2d at 03:00 delay 5m catchup | admin backup.bat
;   Курс=every 30m from 09:00 to 18:00 on weekdays | py usd.py
;   Отчёт=mon,wed,fri at 09:30,15:00 | py rec_report.py
;   Почта=on start delay 5m | run mail.exe
;   Блокировка=on idle 15m | run lock.bat
;   Квартал=monthly on 1,last at 10:00 | run report.exe
;   Поздравить=once 2026-12-31 23:59 | run congrats.exe
;   Раз в две недели=every 2w on fri at 17:00 catchup | py cleanup.py
;   Курс=every 30m from 09:00 to 18:00 on weekdays | notify usd_nbrb.dpy yes run https://myfin.by     (окно с текстом; Да - выполнить yes)
Проверка обновлений=every 1w at 12:00 catchup delay 2m | py check_update.py
Enabled=1

[Guard]
; Сторож VPN: пока трафик к адресам из Check идёт мимо туннеля, процессы из Kill убиваются (вместе с дочерними),
; а run/admin их не запускают (в том числе AppX-приложения: run explorer.exe shell:AppsFolder\Claude_...!Claude).
; Пункт «Сторож VPN» в меню значка включает и выключает (Enabled).
; Проверка без сети: VPN-адаптер поднят, у него есть IPv4 (не 169.254.*), и лучший маршрут к Check идёт через него.
;   Check=1.1.1.1, 8.8.8.8        адреса, до которых трафик должен идти через ВПН (полный туннель)
;   Kill=claude.exe               что убить: имя exe или часть пути (claude-code\), несколько через запятую
;   Adapter=OpenVPN               часть имени или описания адаптера ВПН; пусто - OpenVPN, TAP-Windows, Wintun, WireGuard, DCO
;   Interval=250                  как часто проверять маршрут, мс (50-5000): дёшево, можно 50
;   Scan=250                      как часто искать процессы для убийства на виду, мс (50-5000): дороже, 50 - это заметная нагрузка
Enabled=0
Check=1.1.1.1, 8.8.8.8
Kill=
;Adapter=OpenVPN

[Voice]
; Голосовой набор (Win+G, действие voice): первое нажатие - запись с микрофона, второе - распознавание, текст вставляется в место курсора.
; Работает без интернета через whisper.cpp; при первом запуске DKeys предложит скачать распознаватель и модель в папку whisper\ рядом с exe.
; Model - модель (tiny, base, small, medium: больше - точнее, но медленнее; файл whisper\ggml-<Model>.bin). Language - язык: пусто - по раскладке клавиатуры, либо код (ru, en, auto).
; Threads - число потоков процессора (0 - по умолчанию).
Model=small
Language=
Threads=0
; Mode - whole: распознать всё целиком после остановки; stream: резать речь на куски по паузам и распознавать их, пока вы говорите (после остановки ждать только последний кусок).
; StreamInsert - в режиме stream: live - вставлять каждый кусок сразу, как готов; end - собрать всё и вставить в конце.
; Pause - мс тишины, после которых режется кусок. MaxChunk - самый длинный кусок, секунд. Silence - порог тишины (громкость 20-3000; сам подстраивается под шум микрофона, но не ниже этого).
; Prompt - подсказка модели: имена, термины, как вы пишете (например: Привет, DKeys, Notepad++).
Mode=whole
StreamInsert=live
Pause=600
MaxChunk=15
Silence=300
; Голосовые команды: Win+Z (действие voicecmd) - скажите команду, запись сама закончится после паузы. Фразы и действия - в файле langs\<язык>.commands.ini (создаётся сам, правьте и добавляйте свои).
; CommandModel - модель для команд (пусто - та же, что Model; для коротких фраз хватает base/tiny).
CommandModel=
; Debug=1 - писать журнал whisper\voice.log и сохранять куски записи в whisper\debug\ (для отладки; в этих файлах ваш голос, потом удалите).
Debug=0
Prompt=

[Remote]
; Управление извне: DKeys.exe do "действие" передаёт действие уже запущенному DKeys (например, из скрипта, планировщика или ИИ-агента).
; Действие записывается так же, как справа от = в хоткеях и в langs\<язык>.commands.ini: timer 3h, record, script 2, run notepad.exe...
; Enabled=1 включает приём. ВНИМАНИЕ: DKeys работает от администратора, и любая программа вашей учётной записи сможет запускать через него что угодно (run, py...). Включайте, только если это нужно.
Enabled=0

[AutoCopy]
; Автокопирование: текст, выделенный мышью (протяжка или двойной/тройной клик над текстом), сразу копируется в обычный буфер.
; Enabled - 1 вкл (переключается и из меню в трее). Ignore - программы (имена exe), в которых не копировать: игры, консоли и т.п.
; Строк Ignore можно писать сколько угодно, в каждой - одно имя или несколько через запятую.
Enabled=0
;   Ignore=game.exe, putty
;   Ignore=Code.exe

[Macro]
; Запись действий (действие macro). HoverMs - сколько мс курсор должен стоять на месте, чтобы это положение попало в запись (100-5000)
;   Кнопка: левый клик - старт/пауза, Ctrl+левый - стоп, правый - меню настроек, средний - закрыть
HoverMs=300

[Scripts]
; Скрипты (вкладка "Скрипты" и хоткеи). Форматы строки:
;   Win+W=скрипт [аргументы] [@ рабочая папка]            хоткей, название - из первой строки скрипта
;   Название=[Win+T]скрипт [аргументы] [@ рабочая папка]  своё название и хоткей
;   Название=скрипт                                       без хоткея, только в меню
; Название из ini важнее строки в скрипте. Если пути нет - скрипт ищется в папке scripts. Расширения: py, bat, cmd, ps1
; Скрипты .dpy (то, что скрипт печатает через print, вставляется в место курсора) можно показать окном вместо вставки: перед именем слово notify.
;   Название=[Win+Shift+T]notify datetime.dpy                              окно с текстом и кнопкой OK
;   Курс=[Win+Shift+U]notify usd_nbrb.dpy yes run https://myfin.by         кнопки Да/Нет: yes - что выполнить при «Да», no - при «Нет» (любое действие, как справа от хоткея)
; Если заданы и yes, и no, к кнопкам добавляется Отмена (закрыть без действий); при одном из них - только Да/Нет.
; Так же notify работает в хоткеях ([Hotkeys]) и в расписании.
[Launcher]
; Меню быстрого запуска (действие launcher): Название=команда (те же команды, что в run / admin).
; Перед командой можно указать глобальный хоткей в квадратных скобках: Калькулятор=[Win+C]calc.exe (хоткей показывается справа в меню)
Калькулятор=calc.exe
Блокнот=notepad.exe
Диспетчер задач=taskmgr.exe
Командная строка=cmd.exe
PowerShell=powershell.exe
Редактор реестра=regedit.exe
Редактор групповой политики=admin gpedit.msc
Службы=admin services.msc
Диспетчер устройств=devmgmt.msc
Управление дисками=admin diskmgmt.msc
Управление компьютером=compmgmt.msc
Планировщик заданий=taskschd.msc
Просмотр событий=eventvwr.msc
Локальные пользователи и группы=lusrmgr.msc
Монитор ресурсов=resmon.exe
Конфигурация системы=msconfig.exe
Сведения о системе=msinfo32.exe
Панель управления=control.exe
Программы и компоненты=appwiz.cpl
Сетевые подключения=ncpa.cpl
Электропитание=powercfg.cpl
Звук=mmsys.cpl
Свойства системы=sysdm.cpl
Переменные среды=rundll32.exe sysdm.cpl,EditEnvironmentVariables
Параметры Windows=ms-settings:
Параметры: Экран=ms-settings:display
Параметры: Сеть=ms-settings:network
Параметры: Обновление Windows=ms-settings:windowsupdate
Автозагрузка (папка)=shell:startup
Папка SendTo=shell:sendto

[QuickRun]
; Быстрый запуск - подменю в меню значка в трее (перед «Открыть DKeys.ini»): Название=команда (те же команды, что в run / admin / py).
; Строки добавляются и убираются клавишей Num+ (плюс на цифровой клавиатуре) на выбранном пункте в окне «Запуск», «Скрипты» или «Записи»;
; такие пункты в списках помечены звёздочкой. В строке - не копия команды, а ссылка на пункт, поэтому правка команды в [Launcher] действует и здесь:
;   Калькулятор=launcher:Калькулятор   (по названию строки [Launcher])    Мой скрипт=script:myscript.py   (из папки scripts)
;   Запись=record:rec1.py   (из папки records)    Документ=run:doc.pdf   (из папки runs)
;   Сборка=scripts:Название   (строка секции [Scripts])    Что-то=hotkey:Win+W   (действие хоткея из [Hotkeys])
; Можно написать и обычную команду, как в [Launcher]:  Блокнот=notepad.exe   (хоткеи из [Hotkeys] добавляются именно так - командой)

[Draw]
; Рисовалка на экране (действие draw). Закомментированные строки - параметры со значением по умолчанию, уберите ; чтобы изменить.
; Внутри: P перо, M маркер, A стрелка, L линия, R прямоугольник, O овал, T текст (Enter - готово), N номер, B размытие, E ластик,
;   S затемнить всё кроме области, C область сохранения, Z лупа, 1-3 толщина, H подсветка курсора, Tab живой экран / снимок,
;   D и Shift+D - следующий / предыдущий монитор, Ctrl+мышь - двигать, менять размер и поворачивать готовую фигуру,
;   Ctrl+Z / Ctrl+Y - отмена / возврат, Enter или Ctrl+C - в буфер и закрыть, Ctrl+S - PNG в папку shots, Esc - закрыть.
; Mode: static - стоп-кадр экрана | live - поверх живого экрана
;Mode=static
; Color: 0-7 - номер цвета в палитре панели
;Color=0
; Width: 0 тонкая | 1 средняя | 2 толстая
;Width=1
; SaveDir: папка для PNG (пусто - shots рядом с exe)
;SaveDir=D:\Screens

[Record]
; Запись экрана в mp4 (действие record): кнопка-кружок - клик старт/стоп, Ctrl+клик - пауза (на паузе клик - продолжить, Ctrl+клик - стоп),
;   Shift+клик - выбрать область (Shift при рисовании - пропорции экрана; клик без рамки - сбросить область); хоткей при записи = стоп.
;   Пока выбрана область и есть кнопка записи, всё вне области слегка затемнено маской (~10%, в видео не попадает).
; NoTaskbar: 1 не снимать панель задач | 0 снимать весь монитор
;NoTaskbar=1
; Cursor: 1 снимать курсор мыши | 0 нет
;Cursor=1
; Подсветка курсора и кликов в видео (удобнее настроить в меню записи: "Настройки курсора и кликов…")
; Effects: 1 общий выключатель (пункт "Подсвечивать курсор" в меню) | 0 все эффекты выключены
; Highlight: 1 подсвечивать курсор кружком | 0 нет;  HighlightRadius 8-80 px;  HighlightOpacity 5-80 %;  HighlightColor RRGGBB
; ClickRing: 1 показывать клик расходящимся кольцом | 0 нет;  ClickRelease: 1 и кольцо при отпускании кнопки | 0 нет;  ClickMs 150-1500 мс;  ClickSize 12-120 px;  ClickColorLeft / ClickColorRight RRGGBB
;Effects=1
;Highlight=1
;HighlightRadius=22
;HighlightOpacity=24
;HighlightColor=FFD60A
;ClickRing=1
;ClickRelease=1
;ClickMs=450
;ClickSize=34
;ClickColorLeft=0A84FF
;ClickColorRight=FF453A
; Fps: 15 | 30 | 60
;Fps=30
; Screen: 0 монитор с кнопкой | 1-8 монитор по номеру | all весь рабочий стол
;Screen=0
; Dir: папка для видео (пусто - стандартная "Видео" пользователя)
;Dir=D:\Videos
; Track2, Track3, Track4: дополнительные дорожки звука в видео и диктофоне (проще выбрать в меню "Микрофон"); пусто - нет, sys - системный звук,
;   sys:имя - звук устройства вывода, mic:имя - другой микрофон. Дорожка 1 - микрофон (Mic)
; Levels: 1 справа от кнопки записи (видео и диктофон) показывать столбики уровня звука - по одному на каждую выбранную дорожку (пока кнопка на экране) | 0 нет (проще в меню "Микрофон")
;Levels=1
; TakeBeep: 1 метка дубля (Win+D при записи, пауза) пишет короткий тихий сигнал на все дорожки | 0 только файл меток (одноимённый .txt)
; TakeBeepHz: частота сигнала, Гц (AAC обрезает всё выше ~15 кГц при 96-128 кбит/с, поэтому по умолчанию 15000)
; Точность: время в .txt - момент нажатия, сигнал начинается с ближайшего пакета звука, на 10-20 мс позже; точный якорь - сам сигнал, .txt даёт примерное место
;Track2=sys
;TakeBeep=1
;TakeBeepHz=15000
; Mic: пусто - микрофон по умолчанию | - без звука | точное имя устройства (проще выбрать в меню)
;Mic=
; Pos: положение кнопки записи x,y
;Pos=100,100

[Overlay]
; Оверлей ввода при записи (пресеты input-overlay: папка overlays\*\имя.json + имя.png). Строка на пресет: имя=режим,x,y,масштаб
;   режим: 0 выкл | 1 на видео | 2 отдельный mp4 на зелёном фоне (хромакей); x,y - положение в промилле кадра; масштаб в %
;   x,y и масштаб задаются в меню "Настроить положение и размер всех" (все включённые оверлеи сразу)
;   для каждого монитора положение хранится отдельно: секция [OverlayPos], имя_пресета|DISPLAYn=x,y,масштаб (создаётся при настройке)
;   веб-камера как оверлей: json с ключом "dkeys_camera" в overlays\ (готовые - overlays\cam\); строка имя=режим,x,y,масштаб такая же; поля пресета - в README
;имя_пресета=1,700,650,100
; Record: 1 оверлеи включены (пишутся по режиму пресета, а при Show=1 видны на экране) | 0 выключены все: ни в записи, ни на экране (режимы пресетов сохраняются)
;Record=1
; Show: 1 пока на экране кнопка записи, показывать на экране оверлеи "на видео" (в запись не попадают) - видно, что они перекрывают | 0 нет (нужен ещё Record=1)
;Show=0
; HidePasswords: 1 не показывать клавиши в поле пароля | 0 показывать. ВНИМАНИЕ: нажатые клавиши видны в видео - не вводите пароли
;HidePasswords=1
; Сцены: снимок раскладки оверлеев (режимы, положения, масштаб) в файле overlays\scenes\N.json; меню записи "Сцены", кнопки 1..5 под кнопкой записи, действия scene / scenebtn
; Scene: номер текущей сцены (ставится сам при применении)
;Scene=0
; SceneButtons: 1 показывать кнопки сцен под кнопкой записи (у сцен с назначенной кнопкой) | 0 нет
;SceneButtons=1

[Timer]
; Секундомер и таймер (действия stopwatch, timer)
; FontColor, BgColor: цвета цифр и фона, RRGGBB
;FontColor=FFFFFF
;BgColor=000000
; BgAlpha: непрозрачность фона 0-100 %
;BgAlpha=60
; Size: высота шрифта 12-300
;Size=48
; Действие каждого таймера задаётся в диалоге ввода времени (у первого также читается старый ключ EndAction)
;EndAction=0
; Deadline и Deadline2..5: UTC FILETIME активных таймеров, сохраняются автоматически
; Favorites: избранные времена в секундах через запятую (до 10)
;Favorites=60,300,600
; Pos: положение окна x,y
;Pos=80,80

[Calendar]
; Календарь (действие calendar, пункт меню значка). Локальные события лежат в memory\calendar\local.ics
; View: month | week | day | list - вид (запоминается при переключении в окне; клавиши M W D L)
;View=month
; WorkStart, WorkEnd: рабочие часы - к ним прокручиваются виды «неделя» и «день»
;WorkStart=8
;WorkEnd=20
; WeekStart: mon | sun - первый день недели
;WeekStart=mon
; WeekNumbers: 1 - показывать номера недель (ISO)
;WeekNumbers=0
; Panel: 1 - слева мини-месяц и список календарей (скрывается кнопкой в окне)
;Panel=1
; Show.local: 1 показывать календарь, 0 скрыть | Color.local: цвет плашек RRGGBB
;Show.local=1
;Color.local=4285F4
; DefaultSource: источник для быстрого ввода (id, по умолчанию local) | DefaultAlarm: напоминание по умолчанию в минутах (0 или пусто - без)
;DefaultSource=local
;DefaultAlarm=10
; OnReminder, OnCreate, OnChange: действие DKeys (run, py, .dpy ... как в хоткеях), которое запускается, когда сработало напоминание / событие создано / событие изменено в окне
; (правка и перетаскивание). В окружение передаются DKEYS_EVENT_TITLE, _START, _END (ГГГГ-ММ-ДД чч:мм, местное; целодневное - только дата), _PLACE, _SOURCE, _UID.
; Событие, которое скрипт сам добавил через DKeys.exe do "calendar add ..." ([Remote] Enabled=1), OnCreate не вызывает (защита от зацикливания).
;OnReminder=py onreminder.py
;OnCreate=
;OnChange=
; Reminders: 1 - показывать напоминания (всплывают в углу экрана; в игре на весь экран и при блокировке копятся) | Sound: 1 - со звуком
; PopupSeconds: закрывать напоминание само через N секунд (0 - висит, пока не нажмёшь) | AllDayTime: во сколько напоминать о целодневных (чч:мм)
;Reminders=1
;Sound=1
;PopupSeconds=0
;AllDayTime=09:00
; ShowHidden: 1 - показывать события, убранные только из DKeys (в окне есть переключатель)
;ShowHidden=0
; Источники: скрипт calendars\<имя>.py (Google, CalDAV: iCloud, Yandex, Nextcloud и др.; описание - calendars\README.md) и необязательный <имя>.ini;
; секции ini - профили (несколько аккаунтов одним скриптом, источник имя:секция). Показ и цвет - Show.<источник> и Color.<источник> (цвет меняется в окне, правая кнопка)
; SyncMinutes: как часто синхронизировать, минут (0 - только вручную; ещё синхронизация при открытии окна и через 3 с после правки)
;SyncMinutes=15
; Window: положение и размер окна x,y,ширина,высота,развёрнуто (1) - запоминается само
;Window=100,100,1000,700,0
; Demo: 1 - добавлять в память тестовые события вокруг сегодняшнего дня (в файл не пишутся)
;Demo=0

[Camera]
; Веб-камера (действие webcam)
; Device: имя камеры | Resolution: ШxВ или ШxВ@частота кадров | Window: положение и размер окна x,y,ширина,высота | OnTop: 1 окно поверх остальных (меню окна «Поверх окон»)
;Device=Integrated Camera
;Resolution=1920x1080
;Window=100,100,800,450

[Cam:Имя камеры]
; Регистратор веб-камеры: кадр раз в N секунд в Папка\Камера\год\месяц\день\чч-мм-сс.jpg. Секция на каждую камеру (имя - как в списке камер); включается из окна камеры: меню "Регистратор"
; Enabled: 1 записывать (работает и без окна камеры) | 0 нет
;Enabled=0
; Interval: секунд между кадрами (меньше 10 - камера остаётся открытой, иначе открывается только на кадр и освобождается)
;Interval=60
; Dir: папка для кадров, по умолчанию Изображения\DKeys
;Dir=
; LimitMB: предел размера папки камеры в МБ (старые кадры удаляются)
;LimitMB=2048
; Quality: качество JPEG 10-100
;Quality=85
; MinFreeMB: не писать, если на диске свободно меньше МБ (0 - не проверять)
;MinFreeMB=500
; From, To: писать только с часа From по час To (0-24; 0 и 24 - круглосуточно; From больше To - через полночь)
;From=0
;To=24
; Motion: писать только при изменении картинки, порог 1-50 (средняя разница яркости; 0 - писать всегда)
;Motion=0
; SkipDark: 1 пропускать почти чёрные кадры | 0 писать все
;SkipDark=1
; Stamp: 1 дата и время на кадре | 0 нет
;Stamp=0

[Duplicate]
; Дублирование звука: то, что играет на источнике, воспроизводится ещё и на приёмнике (задержка ~50 мс). Выбор - в меню значка
; Enabled: 1 включено | 0 выключено
;Enabled=0
; Source: имя устройства вывода-источника, пусто - устройство по умолчанию (следует за ним при смене)
;Source=
; Sink: имя устройства вывода-приёмника (из списка в меню); не должно совпадать с источником
;Sink=
; Latency: запас буфера в мс = задержка дубля (0-300, по умолчанию 20); меньше - меньше задержка, но возможны щелчки
;Latency=20

[Volume]
; Стабильная громкость (действия volume, volumeset): громкость системы сама снижается, когда пик звука выше порога, и медленно возвращается к максимуму
; Enabled: 1 включена | 0 выключена
;Enabled=0
; Limit: порог пика звука 1-100 % (задаётся в окне, там же - уровень)
;Limit=50
; Ceiling: максимальная громкость системы 1-100 % (по умолчанию - громкость на момент первого включения)
;Ceiling=20
; Boost: на сколько % подтягивать совсем тихий звук выше максимума, 0 - не подтягивать
;Boost=0
; Device: имя устройства вывода, пусто - устройство по умолчанию
;Device=

[Phone]
; Камера телефона: пока кто-то открыл виртуальную камеру «DKeys Camera», DKeys берёт поток с Android-телефона (приложение WebCam, USB-отладка, adb)
; и отдаёт его камере. Холст и статус - в меню значка («Камера телефона»)
; Enabled: 1 включена | 0 выключена
;Enabled=1
; Camera: 1 DKeys сам создаёт виртуальную камеру «DKeys Camera» (нужны Windows 11 и dkvcam.dll рядом с exe, один раз зарегистрированная: меню «Камера телефона») | 0 не создавать
; (при Enabled=0 камера тоже не создаётся). Для отладки через vcam\vcamtest.exe поставьте Camera=0 или выйдите из DKeys: две камеры с одним именем мешают друг другу
;Camera=1
; Vertical: 1 вертикальный холст 9:16 (при горизонтальном формате камеры вписывается в кадр с полями по бокам; при вертикальном формате камеры 1080x1920/720x1280 холст вертикальный всегда) | 0 горизонтальный 16:9
;Vertical=0
; Port: порт приложения на телефоне (adb forward tcp:Port tcp:Port)
;Port=28700
; Adb: путь к adb.exe, по умолчанию adb.exe из PATH
;Adb=adb.exe
; Serial: серийный номер устройства (adb devices), нужен, если подключено несколько; пусто - единственное
;Serial=
; Mode: как подключаться к телефону: usb (adb, по умолчанию) | wifi | auto (сначала USB, нет телефона по USB - Wi-Fi). Меню «Камера телефона»
;Mode=usb
; Host: IP телефона для Wi-Fi (в приложении WebCam включите Wi-Fi: там IP и PIN); пусто - искать телефон в сети (UDP-широковещание, порт 28702)
;Host=
; Pin: PIN из приложения WebCam (6 цифр) для подключения по Wi-Fi. Хранится здесь открытым текстом (файл локальный); видео по Wi-Fi не шифруется
;Pin=
)INI";

/* ---------- hotkey/config parsing ---------- */
struct KeyName { const wchar_t *n; UINT vk; };
static const KeyName kKeys[] = {
    {L"NumDot", VK_DECIMAL}, {L"NumDecimal", VK_DECIMAL}, {L"NumMul", VK_MULTIPLY}, {L"NumAdd", VK_ADD}, {L"NumPlus", VK_ADD},
    {L"NumSub", VK_SUBTRACT}, {L"NumMinus", VK_SUBTRACT}, {L"NumDiv", VK_DIVIDE}, {L"Space", VK_SPACE}, {L"Enter", VK_RETURN},
    {L"Tab", VK_TAB}, {L"Esc", VK_ESCAPE}, {L"Back", VK_BACK}, {L"Ins", VK_INSERT}, {L"Del", VK_DELETE}, {L"Home", VK_HOME},
    {L"End", VK_END}, {L"PgUp", VK_PRIOR}, {L"PgDn", VK_NEXT}, {L"Left", VK_LEFT}, {L"Right", VK_RIGHT}, {L"Up", VK_UP},
    {L"Down", VK_DOWN}, {L"Tilde", VK_OEM_3}, {L"Minus", VK_OEM_MINUS}, {L"Equals", VK_OEM_PLUS}, {L"Comma", VK_OEM_COMMA},
    {L"Period", VK_OEM_PERIOD}, {L"Slash", VK_OEM_2}, {L"Backslash", VK_OEM_5}, {L"Semicolon", VK_OEM_1}, {L"Quote", VK_OEM_7},
    {L"LBracket", VK_OEM_4}, {L"RBracket", VK_OEM_6}, {L"PrintScreen", VK_SNAPSHOT}, {L"Pause", VK_PAUSE}, {L"Apps", VK_APPS},
};

static BOOL ParseKeyName(const wchar_t *t, UINT *vk) {
    int n = lstrlenW(t);
    if (n == 1) {
        wchar_t c = t[0]; if (c >= L'a' && c <= L'z') c -= 32;
        if ((c >= L'A' && c <= L'Z') || (c >= L'0' && c <= L'9')) { *vk = c; return TRUE; }
    }
    if ((t[0] == L'F' || t[0] == L'f') && n >= 2 && n <= 3 && t[1] >= L'0' && t[1] <= L'9') {
        int v = ToInt(t + 1); if (v >= 1 && v <= 24) { *vk = VK_F1 + v - 1; return TRUE; }
    }
    if (n == 4 && CompareStringOrdinal(t, 3, L"Num", 3, TRUE) == CSTR_EQUAL && t[3] >= L'0' && t[3] <= L'9') {
        *vk = VK_NUMPAD0 + (t[3] - L'0'); return TRUE;
    }
    for (int i = 0; i < (int)(sizeof kKeys / sizeof kKeys[0]); i++)
        if (!lstrcmpiW(t, kKeys[i].n)) { *vk = kKeys[i].vk; return TRUE; }
    return FALSE;
}
static BOOL ParseHotkey(const wchar_t *spec, UINT *mods, UINT *key) {
    wchar_t tok[32]; *mods = 0; *key = 0;
    const wchar_t *p = spec;
    for (;;) {
        while (*p == L' ') p++;
        int i = 0;
        while (*p && *p != L'+' && i < 31) tok[i++] = *p++;
        while (i > 0 && tok[i - 1] == L' ') i--;
        tok[i] = 0;
        BOOL last = (*p != L'+');
        if (!last) p++;
        if (!i) return FALSE;
        if (!lstrcmpiW(tok, L"Win")) *mods |= DM_WIN;
        else if (!lstrcmpiW(tok, L"Ctrl") || !lstrcmpiW(tok, L"Control")) *mods |= DM_CTRL;
        else if (!lstrcmpiW(tok, L"Alt")) *mods |= DM_ALT;
        else if (!lstrcmpiW(tok, L"Shift")) *mods |= DM_SHIFT;
        else { if (!ParseKeyName(tok, key)) return FALSE; if (!last) return FALSE; }
        if (last) break;
    }
    return *key != 0;
}
static void HkName(UINT mods, UINT vk, wchar_t *o) {
    o[0] = 0;
    if (mods & DM_WIN) Cat(o, 48, L"Win+");
    if (mods & DM_CTRL) Cat(o, 48, L"Ctrl+");
    if (mods & DM_ALT) Cat(o, 48, L"Alt+");
    if (mods & DM_SHIFT) Cat(o, 48, L"Shift+");
    wchar_t k[16] = L"";
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) { k[0] = (wchar_t)vk; k[1] = 0; }
    else if (vk >= VK_F1 && vk <= VK_F24) wsprintfW(k, L"F%d", vk - VK_F1 + 1);
    else if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) wsprintfW(k, L"Num%d", vk - VK_NUMPAD0);
    else for (int i = 0; i < (int)(sizeof kKeys / sizeof kKeys[0]); i++) if (kKeys[i].vk == vk) { lstrcpynW(k, kKeys[i].n, 16); break; }
    Cat(o, 48, k);
}
// Хоткей первого назначения действия act (для подписи в меню).
static BOOL HkFor(int act, wchar_t *o) {
    BOOL f = FALSE; o[0] = 0;
    AcquireSRWLockShared(&g_bindLock);
    for (int i = 0; i < g_nbind; i++) if (g_bind[i].act == act) { HkName(g_bind[i].mods, g_bind[i].key, o); f = TRUE; break; }
    ReleaseSRWLockShared(&g_bindLock);
    return f;
}
// Пункт меню "текст<TAB>хоткей"
static void AddHk(HMENU m, UINT fl, UINT_PTR id, const wchar_t *text, int act) {
    wchar_t b[200], hk[48];
    lstrcpynW(b, text, 150);
    if (act && HkFor(act, hk)) { Cat(b, 200, L"\t"); Cat(b, 200, hk); }
    AppendMenuW(m, fl, id, b);
}
static void SplitDir(const wchar_t *v, Bind *b) {
    int n = lstrlenW(v), at = -1;
    for (int i = 0; i + 2 < n; i++) if (v[i] == L' ' && v[i + 1] == L'@' && v[i + 2] == L' ') { at = i; break; }
    if (at < 0) { b->arg = Dup(v); return; }
    b->arg = DupN(v, at);
    const wchar_t *d = v + at + 3; while (*d == L' ') d++;
    b->dir = Dup(d);
}
static int ParseDur(const wchar_t *v) {                                                 // "3h", "90m", "45s", "1.5h" (без единицы - минуты) -> секунды
    while (*v == L' ') v++;
    int a = 0; while (*v >= L'0' && *v <= L'9') a = a * 10 + (*v++ - L'0');
    int f = 0; if (*v == L'.' && v[1] >= L'0' && v[1] <= L'9') { f = v[1] - L'0'; v += 2; while (*v >= L'0' && *v <= L'9') v++; }
    int mul = 60; if ((*v | 32) == L's') mul = 1; else if ((*v | 32) == L'h') mul = 3600;
    long long sec = (long long)a * mul + (long long)f * mul / 10; if (sec > 7 * 86400) sec = 7 * 86400;
    return (int)sec;
}
static BOOL ParseAction(const wchar_t *v, Bind *b) {
    while (*v == L' ') v++;
    const wchar_t *start = v, *w = v;
    while (*v && *v != L' ') v++;
    wchar_t name[16]; int wl = (int)(v - w); if (wl > 15) wl = 15;
    memcpy(name, w, wl * sizeof(wchar_t)); name[wl] = 0;
    while (*v == L' ') v++;
    struct Act { const wchar_t *n; int a, kind; };
#define ACT_ROW(id, nm, k) {L##nm, id, k},
    static const Act T[] = { ACTION_LIST(ACT_ROW) };
#undef ACT_ROW
    static const struct { const wchar_t *n, *to; } kActAlias[] = { {L"slots", L"buffer"}, {L"colorpicker", L"picker"}, {L"dictaphone", L"audio"}, {L"dictation", L"voice"} };
    const wchar_t *nm = name;
    for (int i = 0; i < (int)(sizeof kActAlias / sizeof kActAlias[0]); i++) if (!lstrcmpiW(name, kActAlias[i].n)) nm = kActAlias[i].to;
    for (int i = 0; i < (int)(sizeof T / sizeof T[0]); i++) {
        if (lstrcmpiW(nm, T[i].n)) continue;
        b->act = T[i].a;
        if (T[i].kind == AK_BUF) { b->n = ToInt(v); if (b->n < 1 || b->n > 9) return FALSE; }
        else if (T[i].kind == AK_CMD) SplitDir(v, b);
        else if (T[i].kind == AK_PASTE) {
            b->n = ToInt(v); while (*v >= L'0' && *v <= L'9') v++;
            b->n2 = ToInt(v);
            if (b->n < 1 || b->n > 9 || b->n2 < 1 || b->n2 > 10) return FALSE;
        } else if (T[i].kind == AK_BUFOPT) { b->n = *v ? ToInt(v) : 0; if (b->n < 0 || b->n > 9) return FALSE; }
        else if (T[i].kind == AK_DUR) b->n = *v ? ParseDur(v) : 0;                    // timer [время]: со временем - сразу запустить
        else if (T[i].kind == AK_SCRN) { b->n = ToInt(v); if (b->n < 1 || b->n > 10) return FALSE; }
        else if (T[i].kind == AK_SCNOPT) { b->n = *v ? ToInt(v) : 0; if (b->n < 0 || b->n > 99999) return FALSE; }       // scene [N]: без номера - следующая по кругу
        else if (T[i].kind == AK_SCBTN) { b->n = ToInt(v); if (b->n < 1 || b->n > 5) return FALSE; }
        return TRUE;
    }
    if (!lstrcmpiW(name, L"notify")) { b->act = A_PY; SplitDir(start, b); return TRUE; }
    const wchar_t *we = start; while (*we && *we != L' ') we++;
    b->act = (we - start >= 4 && CompareStringOrdinal(we - 4, 4, L".dpy", 4, TRUE) == CSTR_EQUAL) ? A_PY : A_RUN;
    SplitDir(start, b);
    return *start != 0;
}

static COLORREF HexRgb(const wchar_t *s) {
    DWORD v = 0; while (*s == L'#' || *s == L' ') s++;
    for (;; s++) {
        int d;
        if (*s >= L'0' && *s <= L'9') d = *s - L'0';
        else if (*s >= L'a' && *s <= L'f') d = *s - L'a' + 10;
        else if (*s >= L'A' && *s <= L'F') d = *s - L'A' + 10;
        else break;
        v = v * 16 + d;
    }
    return RGB((v >> 16) & 255, (v >> 8) & 255, v & 255);
}
// Строка меню запуска: Название=[Хоткей]команда. Возвращает команду; хоткей (если разобран) - в mods/key, иначе key = 0.
static const wchar_t *LauncherSplit(const wchar_t *v, UINT *mods, UINT *key) {
    *mods = *key = 0;
    while (*v == L' ') v++;
    if (*v != L'[') return v;
    const wchar_t *e = v + 1; while (*e && *e != L']') e++;
    if (!*e) return v;
    wchar_t hk[48]; int l = (int)(e - v - 1); if (l > 47) l = 47;
    memcpy(hk, v + 1, l * sizeof(wchar_t)); hk[l] = 0;
    if (!ParseHotkey(hk, mods, key)) { *mods = *key = 0; }
    v = e + 1; while (*v == L' ') v++;
    return v;
}
static void CrKey(const wchar_t *nm, wchar_t *k) { int i = 0; for (; nm[i] && i < 59; i++) k[i] = nm[i] == L']' ? L'_' : nm[i]; k[i] = 0; }
static CamRec *CrGet(const wchar_t *nm, BOOL create) {
    wchar_t k[64]; CrKey(nm, k);
    for (int j = 0; j < g_ncr; j++) if (!lstrcmpiW(g_cr[j].name, k)) return &g_cr[j];
    if (!create || g_ncr >= 16) return NULL;
    CamRec *c = &g_cr[g_ncr++]; memset(c, 0, sizeof *c); lstrcpyW(c->name, k); c->interval = 60; c->limitMB = 2048; c->quality = 85; c->minFree = 500; c->hFrom = 0; c->hTo = 24; c->motion = 0; c->dark = 1; c->stamp = 0; return c;
}
/* ---------- расписание: данные ---------- */
enum { SE_NONE, SE_START, SE_UNLOCK, SE_LOCK, SE_WAKE, SE_IDLE, SE_AC, SE_BATT };
#define SCH_MAX 64
struct Sch {
    wchar_t name[64], *when, *what;
    BOOL ok, off, idleFired, weeks, catchup;
    int ev, idleSec, kind, N, at[12], nat, winFrom, winTo, delay;           // kind: 0 интервал, 1 дни/недели, 2 месяцы, 3 один раз
    int stopCode;                                                           // until exit N: код возврата py/run, после которого задание выключается (-1 - нет)
    int times, runs;                                                        // times N - выключить после N запусков (runs - сколько уже было)
    ULONGLONG untilT;                                                       // until ДАТА [ЧЧ:ММ] - после этого времени выключить (0 - нет)
    unsigned wmask, dmask;                                                  // wmask: пн=бит0..вс=бит6; dmask: бит0 - последний день, бит1..31 - числа
    ULONGLONG step, onceT, last, next, pend;                                // время - секунды местного времени (шкала FILETIME)
};
static Sch g_sch[SCH_MAX]; static int g_nsch; static BOOL g_schOn = TRUE, g_locked, g_noGrab; static int g_acPrev = -1;
static wchar_t g_schBad[64];
static void SchAdd(const wchar_t *k, const wchar_t *v);
static wchar_t g_schWatchName[64]; static int g_schWatchCode = -1;                   // на время запуска задания с until exit: за каким заданием и каким кодом следить
struct SchWatchJob { HANDLE h; wchar_t name[64]; int code; };
static DWORD WINAPI SchWatchThread(void *a) {                                          // ждёт конец процесса; код совпал - просит главный поток выключить задание
    SchWatchJob *j = (SchWatchJob *)a; DWORD c = 0;
    WaitForSingleObject(j->h, INFINITE);
    if (GetExitCodeProcess(j->h, &c) && (int)c == j->code) PostMessageW(g_hwnd, WM_APP_SCHSTOP, 0, (LPARAM)Dup(j->name));
    CloseHandle(j->h); Free(j);
    return 0;
}
static void SchWatchStart(HANDLE proc) {                                               // вызывают RunProc/RunShell сразу после запуска (в главном потоке)
    if (g_schWatchCode < 0 || !g_schWatchName[0] || !proc) return;
    SchWatchJob *j = (SchWatchJob *)Alloc(sizeof *j); j->code = g_schWatchCode; lstrcpyW(j->name, g_schWatchName);
    if (!DuplicateHandle(GetCurrentProcess(), proc, GetCurrentProcess(), &j->h, SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, 0)) { Free(j); return; }
    HANDLE t = CreateThread(NULL, 0, SchWatchThread, j, 0, NULL);
    if (t) CloseHandle(t); else { CloseHandle(j->h); Free(j); }
}

static void SchStopByName(const wchar_t *name);
static void SchClear(void), SchFinish(void), SchBadToast(void), SchEvent(int ev), SchTick(void);
// Громкость и дублирование читают свои настройки из рабочих потоков: ini разбирается в копию, а в глобальные попадают только итоговые значения.
struct AudCfg { LONG vOn; int vLim, vCeil, vBoost; wchar_t vDev[80]; LONG dOn; wchar_t dSrc[80], dDst[80]; int dLat; };
static AudCfg g_aud;
static void AudCommit(void) {
    if (g_vLim != g_aud.vLim) g_vLim = g_aud.vLim; if (g_vCeil != g_aud.vCeil) g_vCeil = g_aud.vCeil; if (g_vBoost != g_aud.vBoost) g_vBoost = g_aud.vBoost;
    if (lstrcmpW(g_vDev, g_aud.vDev)) lstrcpynW(g_vDev, g_aud.vDev, 80);
    if (g_dLat != g_aud.dLat) g_dLat = g_aud.dLat;
    if (lstrcmpW(g_dSrc, g_aud.dSrc)) lstrcpynW(g_dSrc, g_aud.dSrc, 80);
    if (lstrcmpW(g_dDst, g_aud.dDst)) lstrcpynW(g_dDst, g_aud.dDst, 80);
    InterlockedExchange(&g_vOn, g_aud.vOn); InterlockedExchange(&g_dOn, g_aud.dOn);
}
static LONG g_phOnNow, g_phCamNow;                                                    // включён ли приём и создание камеры (g_phc.on/.cam после последней перечитки)
static void PhCommit(void) {
    if (g_phPort != g_phc.port) g_phPort = g_phc.port;
    if (lstrcmpW(g_phAdb, g_phc.adb)) lstrcpynW(g_phAdb, g_phc.adb, 260);
    if (lstrcmpW(g_phSerial, g_phc.serial)) lstrcpynW(g_phSerial, g_phc.serial, 64);
    if (lstrcmpW(g_phHost, g_phc.host)) lstrcpynW(g_phHost, g_phc.host, 64);
    if (lstrcmpW(g_phPin, g_phc.pin)) lstrcpynW(g_phPin, g_phc.pin, 16);
    InterlockedExchange(&g_phMode, g_phc.mode);
    InterlockedExchange(&g_phVert, g_phc.vert); InterlockedExchange(&g_phOnNow, g_phc.on); InterlockedExchange(&g_phCamNow, g_phc.cam);
    PhSync();
}
/* ---------- сторож VPN ([Guard]): трафик идёт мимо туннеля - убить процессы ----------
   Проверка без сети и пингов: у VPN-адаптера есть IPv4 (не 169.254.*), адаптер поднят, и лучший
   маршрут к адресам из Check идёт через него. Это ровно то, что важно: попадёт ли трафик в туннель.
   Сторож живёт в своём потоке: открытый диалог, меню или пауза хоткеев ему не мешают. */
static BOOL g_guardOn;
static wchar_t g_guardKill[512], g_guardCheck[256], g_guardAdapter[80];
static DWORD g_guardTargets[8]; static int g_nGuardTargets;
static int g_guardMs = 250, g_guardScan = 250;                                          // мс: проверка маршрута, обход процессов (обход дороже)
static DWORD g_guardIf, g_guardIfAt;                                                    // кэш ifIndex VPN-адаптера: такт без обхода адаптеров стоит ~0,03 мс
static HANDLE g_guardEvt, g_guardTh;
static void GuardSync(void), GuardStop(void), GuardToggle(void);
static void GuardKillSpec(const wchar_t *spec);
static BOOL VpnUp(void), GuardBlocksRun(const wchar_t *cmd);
static DWORD WINAPI GuardThread(LPVOID);
static BOOL GuardIp4(const wchar_t *s, DWORD *o) {                                     // 10.8.0.1 -> сетевым порядком (как у GetBestRoute)
    int oct[4], n = 0, cur = 0; BOOL dig = FALSE;
    for (;; s++) {
        if (*s >= L'0' && *s <= L'9') { cur = cur * 10 + (*s - L'0'); if (cur > 255) return FALSE; dig = TRUE; }
        else if (*s == L'.' && dig && n < 3) { oct[n++] = cur; cur = 0; dig = FALSE; }
        else break;
    }
    if (!dig || n != 3) return FALSE;
    oct[3] = cur;
    *o = (DWORD)oct[0] | ((DWORD)oct[1] << 8) | ((DWORD)oct[2] << 16) | ((DWORD)oct[3] << 24);
    return TRUE;
}
static void GuardTargetsParse(void) {
    g_nGuardTargets = 0;
    const wchar_t *p = g_guardCheck;
    while (*p && g_nGuardTargets < 8) {
        while (*p == L' ' || *p == L',' || *p == L';' || *p == L'\t') p++;
        if (!*p) break;
        const wchar_t *st = p;
        while (*p && *p != L' ' && *p != L',' && *p != L';' && *p != L'\t') p++;
        wchar_t b[40]; int n = (int)(p - st); if (n > 39) n = 39;
        memcpy(b, st, n * sizeof(wchar_t)); b[n] = 0;
        DWORD ip; if (GuardIp4(b, &ip)) g_guardTargets[g_nGuardTargets++] = ip;
    }
    if (!g_nGuardTargets) { g_guardTargets[0] = 0x01010101; g_guardTargets[1] = 0x08080808; g_nGuardTargets = 2; }   // 1.1.1.1, 8.8.8.8
}
static const wchar_t *const kGuardVpn[] = {L"OpenVPN", L"TAP-Windows", L"Wintun", L"WireGuard", L"Data Channel Offload", L"Amnezia"};
static BOOL GuardAdapterHit(const IP_ADAPTER_ADDRESSES *a) {
    const wchar_t *desc = a->Description ? a->Description : L"";
    if (g_guardAdapter[0]) return (a->FriendlyName && ContainsI(a->FriendlyName, g_guardAdapter)) || ContainsI(desc, g_guardAdapter);
    for (int i = 0; i < (int)(sizeof kGuardVpn / sizeof kGuardVpn[0]); i++)
        if ((a->FriendlyName && ContainsI(a->FriendlyName, kGuardVpn[i])) || ContainsI(desc, kGuardVpn[i])) return TRUE;
    return FALSE;
}
static BOOL GuardRouteVia(DWORD ifx) {                                                  // трафик к адресам Check идёт через адаптер ifx
    for (int i = 0; i < g_nGuardTargets; i++) {
        MIB_IPFORWARDROW row; memset(&row, 0, sizeof row);
        if (GetBestRoute(g_guardTargets[i], 0, &row) != NO_ERROR || row.dwForwardIfIndex != ifx) return FALSE;
    }
    return TRUE;
}
static DWORD GuardVpnIf(void) {                                                         // ifIndex поднятого VPN-адаптера с IPv4 (0 - нет)
    ULONG sz = 24 * 1024;
    IP_ADAPTER_ADDRESSES *ad = (IP_ADAPTER_ADDRESSES *)Alloc(sz);
    if (!ad) return 0;
    ULONG r = GetAdaptersAddresses(AF_INET, GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER, NULL, ad, &sz);
    if (r == ERROR_BUFFER_OVERFLOW) { Free(ad); ad = (IP_ADAPTER_ADDRESSES *)Alloc(sz); if (ad) r = GetAdaptersAddresses(AF_INET, GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER, NULL, ad, &sz); }
    DWORD vpnIf = 0;
    if (r == NO_ERROR && ad) {
        for (IP_ADAPTER_ADDRESSES *a = ad; a && !vpnIf; a = a->Next) {
            if (!GuardAdapterHit(a) || a->OperStatus != IfOperStatusUp) continue;
            for (IP_ADAPTER_UNICAST_ADDRESS *u = a->FirstUnicastAddress; u; u = u->Next) {
                SOCKADDR *sa = u->Address.lpSockaddr;
                if (!sa || sa->sa_family != AF_INET) continue;
                DWORD ip = ((SOCKADDR_IN *)sa)->sin_addr.S_un.S_addr;
                if ((ip & 0x0000FFFF) == 0x0000FEA9) continue;                        // 169.254.* - адрес не от ВПН
                vpnIf = a->IfIndex; break;
            }
        }
    }
    Free(ad);
    return vpnIf;
}
static BOOL VpnUp(void) {                                                              // TRUE - трафик к адресам Check пойдёт в туннель
    if (g_guardIf && GuardRouteVia(g_guardIf)) return TRUE;                            // обычный такт: только GetBestRoute
    DWORD now = GetTickCount();                                                        // адаптеры (2-3 мс) - не чаще раза в секунду
    if (now - g_guardIfAt < 1000) return FALSE;
    g_guardIfAt = now;
    g_guardIf = GuardVpnIf();
    return g_guardIf && GuardRouteVia(g_guardIf);
}
static BOOL GuardNameEq(const wchar_t *a, const wchar_t *b) {                          // claude.exe == claude
    wchar_t x[260], y[260];
    lstrcpynW(x, a, 260); lstrcpynW(y, b, 260);
    int n = lstrlenW(x); if (n > 4 && CompareStringOrdinal(x + n - 4, 4, L".exe", 4, TRUE) == CSTR_EQUAL) x[n - 4] = 0;
    n = lstrlenW(y); if (n > 4 && CompareStringOrdinal(y + n - 4, 4, L".exe", 4, TRUE) == CSTR_EQUAL) y[n - 4] = 0;
    return !lstrcmpiW(x, y);
}
static int GuardKillList(const wchar_t *spec) {                                        // убить процессы из списка вместе с их детьми
    wchar_t tok[16][260]; int np = 0;
    const wchar_t *p = spec;
    while (*p && np < 16) {
        while (*p == L' ' || *p == L',' || *p == L';') p++;
        if (!*p) break;
        const wchar_t *st = p;
        while (*p && *p != L',' && *p != L';') p++;
        const wchar_t *en = p; while (en > st && en[-1] == L' ') en--;
        int n = (int)(en - st); if (n <= 0) continue; if (n > 259) n = 259;
        memcpy(tok[np], st, n * sizeof(wchar_t)); tok[np][n] = 0; np++;
    }
    if (!np) return 0;
    struct PEnt { DWORD pid, ppid; BOOL hit; };
    const int maxp = 4096;
    PEnt *pe = (PEnt *)Alloc(maxp * sizeof(PEnt));
    if (!pe) return 0;
    int npe = 0;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) { Free(pe); return 0; }
    DWORD me = GetCurrentProcessId();
    PROCESSENTRY32W e; memset(&e, 0, sizeof e); e.dwSize = sizeof e;
    if (Process32FirstW(snap, &e)) do {
        if (npe >= maxp) break;
        if (e.th32ProcessID == me || e.th32ProcessID < 8) continue;
        PEnt *x = &pe[npe]; x->pid = e.th32ProcessID; x->ppid = e.th32ParentProcessID; x->hit = FALSE;
        for (int k = 0; k < np && !x->hit; k++) {
            const wchar_t *nm = tok[k]; for (const wchar_t *q = tok[k]; *q; q++) if (*q == L'\\' || *q == L'/') nm = q + 1;
            BOOL hasSep = nm != tok[k], dirTok = hasSep && !*nm;                   // токен-папка: ...\claude-code
            if (!dirTok && !GuardNameEq(e.szExeFile, nm)) continue;
            if (!hasSep) { x->hit = TRUE; break; }                                 // только имя - путь не нужен
            wchar_t path[MAX_PATH]; path[0] = 0; DWORD pn = MAX_PATH;
            HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, e.th32ProcessID);
            if (h) { QueryFullProcessImageNameW(h, 0, path, &pn); CloseHandle(h); }
            if (path[0] && ContainsI(path, tok[k])) x->hit = TRUE;
        }
        npe++;
    } while (Process32NextW(snap, &e));
    CloseHandle(snap);
    BOOL any = FALSE; for (int i = 0; i < npe && !any; i++) any = pe[i].hit;
    if (any) for (int pass = 0; pass < 8; pass++) {                                 // дети найденных (MCP-серверы и т.п.)
        BOOL ch = FALSE;
        for (int i = 0; i < npe; i++) if (!pe[i].hit)
            for (int j = 0; j < npe; j++) if (pe[j].hit && pe[i].ppid == pe[j].pid) { pe[i].hit = TRUE; ch = TRUE; break; }
        if (!ch) break;
    }
    int nk = 0;
    for (int i = 0; i < npe; i++) if (pe[i].hit) {
        HANDLE h = OpenProcess(PROCESS_TERMINATE, FALSE, pe[i].pid);
        if (h) { if (TerminateProcess(h, 1)) nk++; CloseHandle(h); }
    }
    Free(pe);
    return nk;
}
static void GuardKillSpec(const wchar_t *spec) { if (spec && *spec) Log(L"kill %s: %d", spec, GuardKillList(spec)); }
static DWORD WINAPI GuardThread(LPVOID) {
    DWORD lastScan = 0;
#ifdef DKDEBUG
    LARGE_INTEGER q1, q2, qf; QueryPerformanceFrequency(&qf);
    LONG nTicks = 0, nScan = 0; LONGLONG tVpn = 0, tScan = 0;
    for (;;) {
        QueryPerformanceCounter(&q1);
#else
    for (;;) {
#endif
        BOOL up = VpnUp();
#ifdef DKDEBUG
        QueryPerformanceCounter(&q2); nTicks++; tVpn += q2.QuadPart - q1.QuadPart;
#endif
        if (!up) {
            DWORD now = GetTickCount();
            if (!lastScan || now - lastScan >= (DWORD)g_guardScan) {                    // обход процессов дороже проверки маршрута - реже
                lastScan = now;
                for (int i = 0; i < 3; i++) {                                          // дети успевают появиться - добить
#ifdef DKDEBUG
                    QueryPerformanceCounter(&q1);
#endif
                    int n = GuardKillList(g_guardKill);
#ifdef DKDEBUG
                    QueryPerformanceCounter(&q2); nScan++; tScan += q2.QuadPart - q1.QuadPart;
#endif
                    if (n) Log(L"guard: vpn down, killed %d", n);
                    if (!n || VpnUp()) break;
                    Sleep(30);
                }
            }
        } else lastScan = 0;
        if (WaitForSingleObject(g_guardEvt, (DWORD)g_guardMs) != WAIT_TIMEOUT) break;
    }
#ifdef DKDEBUG
    Log(L"guard stats: ticks=%d vpn=%d us (%d us/tick), scans=%d scan=%d us (%d us/scan)",
        (int)nTicks, (int)(tVpn * 1000000 / qf.QuadPart), (int)(nTicks ? tVpn * 1000000 / qf.QuadPart / nTicks : 0),
        (int)nScan, (int)(tScan * 1000000 / qf.QuadPart), (int)(nScan ? tScan * 1000000 / qf.QuadPart / nScan : 0));
#endif
    return 0;
}
static void GuardStop(void) {
    if (g_guardEvt) SetEvent(g_guardEvt);
    if (g_guardTh) { WaitForSingleObject(g_guardTh, 3000); CloseHandle(g_guardTh); g_guardTh = NULL; }
    if (g_guardEvt) { CloseHandle(g_guardEvt); g_guardEvt = NULL; }
}
static void GuardPriv(void) {                                                          // SeDebugPrivilege: убивать чужие процессы наверняка
    HANDLE t;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES, &t)) return;
    LUID l;
    if (LookupPrivilegeValueW(NULL, SE_DEBUG_NAME, &l)) {
        TOKEN_PRIVILEGES tp; tp.PrivilegeCount = 1; tp.Privileges[0].Luid = l; tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
        AdjustTokenPrivileges(t, FALSE, &tp, 0, NULL, NULL);
    }
    CloseHandle(t);
}
static void GuardSync(void) {                                                          // перечитать настройки и (пере)запустить поток
    GuardStop();
    GuardTargetsParse();
    if (!g_guardOn || !g_guardKill[0]) return;
    GuardPriv();
    g_guardEvt = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (!g_guardEvt) return;
    g_guardMs = Clamp(g_guardMs, 50, 5000);
    g_guardScan = Clamp(g_guardScan, 50, 5000);
    g_guardIf = 0; g_guardIfAt = 0;                                                    // адаптеры перечитать при первом такте
    g_guardTh = CreateThread(NULL, 0, GuardThread, NULL, 0, NULL);
    if (!g_guardTh) { CloseHandle(g_guardEvt); g_guardEvt = NULL; }
}
static void GuardToggle(void) {
    g_guardOn = !g_guardOn;
    IniSet(L"Guard", L"Enabled", g_guardOn ? L"1" : L"0");
    GuardSync();
}
static BOOL GuardBlocksRun(const wchar_t *cmd) {                                       // запуск того, что в Kill, пока ВПН нет - не начинать
    if (!g_guardOn || !g_guardTh || !g_guardKill[0]) return FALSE;
    wchar_t b[300]; int i = 0;
    const wchar_t *p = cmd; while (*p == L' ') p++;
    if (*p == L'"') p++;
    while (*p && *p != L' ' && *p != L'"' && i < 299) b[i++] = *p++;
    b[i] = 0;
    if (!lstrcmpiW(b, L"noadmin")) {                                                   // run noadmin claude.exe
        while (*p == L' ') p++;
        if (*p == L'"') p++;
        i = 0; while (*p && *p != L' ' && *p != L'"' && i < 299) b[i++] = *p++;
        b[i] = 0;
    }
    if (!b[0]) return FALSE;
    const wchar_t *nm = b; for (const wchar_t *q = b; *q; q++) if (*q == L'\\' || *q == L'/') nm = q + 1;
    BOOL hit = FALSE;
    const wchar_t *s = g_guardKill;
    while (*s && !hit) {
        while (*s == L' ' || *s == L',' || *s == L';') s++;
        if (!*s) break;
        const wchar_t *st = s;
        while (*s && *s != L',' && *s != L';') s++;
        const wchar_t *en = s; while (en > st && en[-1] == L' ') en--;
        wchar_t t[300]; int n = (int)(en - st); if (n > 299) n = 299;
        memcpy(t, st, n * sizeof(wchar_t)); t[n] = 0;
        const wchar_t *tn = t; for (const wchar_t *q = t; *q; q++) if (*q == L'\\' || *q == L'/') tn = q + 1;
        if (GuardNameEq(nm, tn)) hit = TRUE;
    }
    if (!hit) {                                                                        // AppX: run explorer.exe shell:AppsFolder\Claude_...!Claude
        const wchar_t *s2 = g_guardKill;
        while (*s2 && !hit) {
            while (*s2 == L' ' || *s2 == L',' || *s2 == L';') s2++;
            if (!*s2) break;
            const wchar_t *st = s2;
            while (*s2 && *s2 != L',' && *s2 != L';') s2++;
            const wchar_t *en = s2; while (en > st && en[-1] == L' ') en--;
            wchar_t t[300]; int n = (int)(en - st); if (n > 299) n = 299;
            memcpy(t, st, n * sizeof(wchar_t)); t[n] = 0;
            const wchar_t *tn = t; for (const wchar_t *q = t; *q; q++) if (*q == L'\\' || *q == L'/') tn = q + 1;
            wchar_t base[300]; lstrcpynW(base, tn, 300);
            n = lstrlenW(base);
            if (n > 4 && CompareStringOrdinal(base + n - 4, 4, L".exe", 4, TRUE) == CSTR_EQUAL) base[n - 4] = 0;
            if (lstrlenW(base) >= 3 && ContainsI(cmd, base)) hit = TRUE;
        }
    }
    return hit && !VpnUp();
}
// Источники-скрипты календаря: calendars\<имя>.py; секции calendars\<имя>.ini - профили (источник имя:секция). Подключён - есть ini или папка .state;
// иначе источник виден в списке, но не синхронизируется, пока не нажато «Подключить…». Вспомогательные (_*.py, dkcal.py) и тестовый stub.py без ini - не источники.
static wchar_t g_calUnc[8][24]; static int g_nUnc;                           // скрипты без ini и .state: в списке не показываются, но доступны в «Подключить…»
static void CalDiscover(void) {
    static const COLORREF pal[8] = {RGB(66, 133, 244), RGB(219, 68, 55), RGB(15, 157, 88), RGB(244, 180, 0), RGB(171, 71, 188), RGB(0, 172, 193), RGB(255, 112, 67), RGB(121, 134, 203)};
    CalSrc old[8]; memcpy(old, g_calSrc, sizeof old); int nold = g_ncalSrc;                 // показ и цвет уже известных источников сохраняются
    for (int i = 1; i < 8; i++) memset(&g_calSrc[i], 0, sizeof g_calSrc[i]);
    g_ncalSrc = 1; g_calSrc[0].prov = g_calSrc[0].sync = FALSE; g_nUnc = 0;
    wchar_t dir[MAX_PATH], pat[MAX_PATH]; lstrcpynW(dir, g_dir, MAX_PATH); Cat(dir, MAX_PATH, L"calendars\\"); lstrcpyW(pat, dir); Cat(pat, MAX_PATH, L"*.py");
    WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        int n = lstrlenW(fd.cFileName) - 3;
        if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || n <= 0 || n > 20 || lstrcmpiW(fd.cFileName + n, L".py")) continue;
        wchar_t stem[24]; lstrcpynW(stem, fd.cFileName, n + 1);
        if (stem[0] == L'_' || !lstrcmpiW(stem, L"dkcal")) continue;
        wchar_t ini[MAX_PATH], stt[MAX_PATH]; lstrcpyW(ini, dir); Cat(ini, MAX_PATH, stem); lstrcpyW(stt, ini); Cat(ini, MAX_PATH, L".ini"); Cat(stt, MAX_PATH, L".state");
        DWORD sa = GetFileAttributesW(stt); BOOL hasIni = GetFileAttributesW(ini) != INVALID_FILE_ATTRIBUTES, hasSt = sa != INVALID_FILE_ATTRIBUTES && (sa & FILE_ATTRIBUTE_DIRECTORY);
        if (!hasIni && !hasSt) { if (lstrcmpiW(stem, L"stub") && g_nUnc < 8) lstrcpyW(g_calUnc[g_nUnc++], stem); continue; }   // не подключён: нет ini - в списке не показываем
        wchar_t secs[1024]; DWORD ns = hasIni ? GetPrivateProfileSectionNamesW(secs, 1024, ini) : 0;
        for (const wchar_t *s = secs; ; ) {
            wchar_t id[24]; lstrcpyW(id, stem); BOOL last = FALSE;
            if (ns) { if (!*s) break; if (lstrlenW(stem) + 1 + lstrlenW(s) < 24) { Cat(id, 24, L":"); Cat(id, 24, s); } else id[0] = 0; s += lstrlenW(s) + 1; }
            else last = TRUE;
            if (id[0] && g_ncalSrc < 8) {
                CalSrc *c = &g_calSrc[g_ncalSrc]; lstrcpyW(c->id, id); c->col = pal[g_ncalSrc]; c->show = TRUE; c->prov = TRUE; c->sync = hasIni || hasSt;
                for (int i = 0; i < nold; i++) if (!lstrcmpiW(old[i].id, id)) { c->col = old[i].col; c->show = old[i].show; }
                g_ncalSrc++;
            }
            if (last) break;
        }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}
// Значения по умолчанию для всего, что задаётся в ini (те же, что в объявлениях): ключ, удалённый из ini, после перечитки не должен оставлять старое значение.
static void CfgDefaults(void) {
    lstrcpyW(g_lang, L"ru"); g_admin = 1; g_mouseSlow = 4; g_histOn = 0; g_histMax = 50; g_pasteDelay = 300; g_copyTimeout = 600; lstrcpyW(g_python, L"python.exe");
    g_pyPause = 1; g_toasts = 1; g_editor[0] = 0; g_bufMax = 10; g_layoutWord = 0; g_layoutSwitch = 1;
    g_dLive = FALSE; g_dCol = 0; g_dWid = 1; g_dSaveDir[0] = 0;
    g_rNoTb = TRUE; g_rCur = TRUE; g_rFx = TRUE; g_ringOn = TRUE; g_ringUp = TRUE; g_fxAll = TRUE; g_hlR = 22; g_hlA = 24; g_ringMs = 450; g_ringSz = 34; g_hlCol = 0xFFD60A; g_clL = 0x0A84FF; g_clR = 0xFF453A; g_rScr = 0; g_rMic[0] = 0; g_rDir[0] = 0; g_rTrk[0][0] = g_rTrk[1][0] = g_rTrk[2][0] = 0; g_rBeep = TRUE; g_rLvl = TRUE; g_rBeepHz = 15000; g_rAk = 128; g_rFps = 30; g_rPos[0] = g_rPos[1] = -99999;
    g_rPwd = TRUE; g_rShow = FALSE; g_rOvOn = TRUE; g_novc = 0; g_nopos = 0; g_scene = 0; g_rSceneBtn = TRUE;
    memset(&g_aud, 0, sizeof g_aud); g_aud.vLim = 50; g_aud.dLat = 20;
    memset(&g_phc, 0, sizeof g_phc); g_phc.on = 1; g_phc.cam = 1; g_phc.port = 28700; lstrcpyW(g_phc.adb, L"adb.exe");
    g_tmFg = RGB(255, 255, 255); g_tmBg = RGB(0, 0, 0); g_tmAlpha = 60; g_tmSize = 48; g_tmNFav = 0;
    for (int i = 0; i < 5; i++) {
        g_tmState[i].end = 0; g_tmState[i].pos[0] = g_tmState[i].pos[1] = 80 + i * 40; g_tmState[i].deadline = 0;
        g_tmState[i].blinkLeft = g_tmState[i].blinkRound = 0; g_tmState[i].blinkOff = FALSE; g_tmState[i].blinkNext = g_tmState[i].blinkAgainAt = 0;
    }
    g_tmCurrent = g_tmMenuSlot = 0;
    g_mHover = 300; g_mPos[0] = g_mPos[1] = -99999;
    g_cfgCamDev[0] = 0; g_cfgCamW = g_cfgCamH = g_cfgCamFps = 0; memset(g_cfgWin, 0, sizeof g_cfgWin); g_cfgCamTop = 0;
    g_calView = g_calWs = g_calWkn = 0; g_calWk[0] = 8; g_calWk[1] = 20; g_calPanel = 1; g_calDemo = g_calHid = FALSE; g_calAlarm = 10; g_calDefSrc[0] = 0; memset(g_calOn, 0, sizeof g_calOn); memset(g_calWin, 0, sizeof g_calWin);
    g_calRem = g_calSound = TRUE; g_calPopSec = 0; g_calAdTod = 9 * 3600;
    memset(g_calSrc, 0, sizeof g_calSrc); g_ncalSrc = 1; lstrcpyW(g_calSrc[0].id, L"local"); g_calSrc[0].col = RGB(66, 133, 244); g_calSrc[0].show = TRUE;
    g_calSyncMin = 15; CalDiscover();
    g_remote = FALSE; g_selCopy = FALSE; g_selIgn[0] = 0;
    g_guardOn = FALSE; g_guardKill[0] = 0; g_guardAdapter[0] = 0; lstrcpyW(g_guardCheck, L"1.1.1.1, 8.8.8.8"); g_guardMs = 250; g_guardScan = 250;
    lstrcpyW(g_vcModel, L"small"); g_vcLang[0] = 0; g_vcThr = 0; g_vcPause = 600; g_vcMaxChunk = 15; g_vcSil = 300; g_vcStream = FALSE; g_vcLive = TRUE; g_vcDebug = FALSE; g_vcPrompt[0] = 0; g_vcCmdModel[0] = 0; g_cmdDirty = TRUE;
    // [Cam:*] не сбрасываются: их читает поток регистратора; убранная секция остаётся до перезапуска
}
static void BindPush(const Bind *b) {                                       // хоткей в новый список (станет текущим в конце LoadConfig)
    if (g_nbnew >= g_bnewCap) { g_bnewCap = g_bnewCap ? g_bnewCap * 2 : 64; g_bnew = (Bind *)Realloc(g_bnew, g_bnewCap * sizeof(Bind)); }
    g_bnew[g_nbnew++] = *b;
}
static void CfgCb(const wchar_t *s, const wchar_t *k, const wchar_t *v) {
    if (s[0] == L'C' && s[1] == L'a' && s[2] == L'm' && s[3] == L':') {
        CamRec *c = CrGet(s + 4, TRUE); if (!c) return;
        if (!lstrcmpiW(k, L"Enabled")) c->on = ToInt(v) != 0;
        else if (!lstrcmpiW(k, L"Interval")) { c->interval = ToInt(v); if (c->interval < 1) c->interval = 1; if (c->interval > 86400) c->interval = 86400; }
        else if (!lstrcmpiW(k, L"LimitMB")) { c->limitMB = ToInt(v); if (c->limitMB < 10) c->limitMB = 10; }
        else if (!lstrcmpiW(k, L"Quality")) { c->quality = ToInt(v); if (c->quality < 10) c->quality = 10; if (c->quality > 100) c->quality = 100; }
        else if (!lstrcmpiW(k, L"MinFreeMB")) { c->minFree = ToInt(v); if (c->minFree < 0) c->minFree = 0; }
        else if (!lstrcmpiW(k, L"From")) { c->hFrom = ToInt(v); if (c->hFrom < 0 || c->hFrom > 24) c->hFrom = 0; }
        else if (!lstrcmpiW(k, L"To")) { c->hTo = ToInt(v); if (c->hTo < 0 || c->hTo > 24) c->hTo = 24; }
        else if (!lstrcmpiW(k, L"Motion")) { c->motion = ToInt(v); if (c->motion < 0) c->motion = 0; if (c->motion > 50) c->motion = 50; }
        else if (!lstrcmpiW(k, L"SkipDark")) c->dark = ToInt(v) != 0;
        else if (!lstrcmpiW(k, L"Stamp")) c->stamp = ToInt(v) != 0;
        else if (!lstrcmpiW(k, L"Rotate")) { int r = ToInt(v) / 90; c->rot = r < 0 ? 0 : r & 3; }
        else if (!lstrcmpiW(k, L"Dir")) lstrcpynW(c->dir, v, MAX_PATH);
        return;
    }
    if (!lstrcmpiW(s, L"General")) {
        if (!lstrcmpiW(k, L"Language")) lstrcpynW(g_lang, v, 16);
        else if (!lstrcmpiW(k, L"Admin")) g_admin = ToInt(v) != 0;
        else if (!lstrcmpiW(k, L"MouseSlow")) { g_mouseSlow = ToInt(v); if (g_mouseSlow < 0 || g_mouseSlow > 20) g_mouseSlow = 4; }
        else if (!lstrcmpiW(k, L"HistoryEnabled")) g_histOn = ToInt(v) != 0;
        else if (!lstrcmpiW(k, L"HistoryMax")) { g_histMax = ToInt(v); if (g_histMax < 5) g_histMax = 5; if (g_histMax > 1000) g_histMax = 1000; }
        else if (!lstrcmpiW(k, L"PasteDelay")) { g_pasteDelay = ToInt(v); if (g_pasteDelay < 50) g_pasteDelay = 50; }
        else if (!lstrcmpiW(k, L"CopyTimeout")) { g_copyTimeout = ToInt(v); if (g_copyTimeout < 100) g_copyTimeout = 100; }
        else if (!lstrcmpiW(k, L"Python")) { if (*v) lstrcpynW(g_python, v, MAX_PATH); }
        else if (!lstrcmpiW(k, L"PyRunPause")) g_pyPause = ToInt(v) != 0;
        else if (!lstrcmpiW(k, L"Toasts")) g_toasts = ToInt(v) != 0;
        else if (!lstrcmpiW(k, L"Editor")) { lstrcpynW(g_editor, v, MAX_PATH); int n = lstrlenW(g_editor); if (n > 1 && g_editor[0] == L'"' && g_editor[n - 1] == L'"') { g_editor[n - 1] = 0; memmove(g_editor, g_editor + 1, n * sizeof(wchar_t)); } }
        else if (!lstrcmpiW(k, L"BufferSize")) { g_bufMax = ToInt(v); if (g_bufMax < 1) g_bufMax = 1; if (g_bufMax > 10) g_bufMax = 10; }
        else if (!lstrcmpiW(k, L"LayoutWord")) g_layoutWord = ToInt(v) != 0;
        else if (!lstrcmpiW(k, L"LayoutSwitch")) g_layoutSwitch = ToInt(v) != 0;
    } else if (!lstrcmpiW(s, L"Hotkeys")) {
        Bind b; memset(&b, 0, sizeof b);
        if (!ParseHotkey(k, &b.mods, &b.key) || !ParseAction(v, &b)) { Free(b.arg); Free(b.dir); return; }
        BindPush(&b);
    } else if (!lstrcmpiW(s, L"Draw")) {
        if (!lstrcmpiW(k, L"Mode")) g_dLive = !lstrcmpiW(v, L"live");
        else if (!lstrcmpiW(k, L"Color")) { g_dCol = ToInt(v); if (g_dCol < 0 || g_dCol > 7) g_dCol = 0; }
        else if (!lstrcmpiW(k, L"Width")) { g_dWid = ToInt(v); if (g_dWid < 0 || g_dWid > 2) g_dWid = 1; }
        else if (!lstrcmpiW(k, L"SaveDir")) lstrcpynW(g_dSaveDir, v, MAX_PATH);
    } else if (!lstrcmpiW(s, L"Record")) {
        if (!lstrcmpiW(k, L"NoTaskbar")) g_rNoTb = ToInt(v) != 0;
        else if (!lstrcmpiW(k, L"Cursor")) g_rCur = ToInt(v) != 0;
        else if (!lstrcmpiW(k, L"Effects")) g_fxAll = ToInt(v) != 0;
        else if (!lstrcmpiW(k, L"ClickRelease")) g_ringUp = ToInt(v) != 0;
        else if (!lstrcmpiW(k, L"Highlight")) g_rFx = ToInt(v) != 0;
        else if (!lstrcmpiW(k, L"HighlightRadius")) g_hlR = Clamp(ToInt(v), 8, 80);
        else if (!lstrcmpiW(k, L"HighlightOpacity")) g_hlA = Clamp(ToInt(v), 5, 80);
        else if (!lstrcmpiW(k, L"HighlightColor")) g_hlCol = HexVal(v);
        else if (!lstrcmpiW(k, L"ClickRing")) g_ringOn = ToInt(v) != 0;
        else if (!lstrcmpiW(k, L"ClickMs")) g_ringMs = Clamp(ToInt(v), 150, 1500);
        else if (!lstrcmpiW(k, L"ClickSize")) g_ringSz = Clamp(ToInt(v), 12, 120);
        else if (!lstrcmpiW(k, L"ClickColorLeft")) g_clL = HexVal(v);
        else if (!lstrcmpiW(k, L"ClickColorRight")) g_clR = HexVal(v);
        else if (!lstrcmpiW(k, L"AllScreens")) { if (ToInt(v)) g_rScr = -1; }
        else if (!lstrcmpiW(k, L"Screen")) g_rScr = !lstrcmpiW(v, L"all") ? -1 : ToInt(v) > 0 && ToInt(v) <= 8 ? ToInt(v) : 0;
        else if (!lstrcmpiW(k, L"Mic")) lstrcpynW(g_rMic, v, 80);
        else if (!lstrcmpiW(k, L"Track2")) lstrcpynW(g_rTrk[0], v, 80);
        else if (!lstrcmpiW(k, L"Track3")) lstrcpynW(g_rTrk[1], v, 80);
        else if (!lstrcmpiW(k, L"Track4")) lstrcpynW(g_rTrk[2], v, 80);
        else if (!lstrcmpiW(k, L"TakeBeep")) g_rBeep = ToInt(v) != 0;
        else if (!lstrcmpiW(k, L"Levels")) g_rLvl = ToInt(v) != 0;
        else if (!lstrcmpiW(k, L"TakeBeepHz")) g_rBeepHz = Clamp(ToInt(v), 4000, 20000);
        else if (!lstrcmpiW(k, L"Dir")) lstrcpynW(g_rDir, v, MAX_PATH);
        else if (!lstrcmpiW(k, L"AudioKbps")) { g_rAk = ToInt(v); if (g_rAk != 96 && g_rAk != 192) g_rAk = 128; }
        else if (!lstrcmpiW(k, L"Fps")) { g_rFps = ToInt(v); if (g_rFps != 15 && g_rFps != 60) g_rFps = 30; }
        else if (!lstrcmpiW(k, L"Pos")) { const wchar_t *q = v; g_rPos[0] = ToInt(q); while (*q && *q != L',') q++; g_rPos[1] = *q ? ToInt(q + 1) : -99999; }
    } else if (!lstrcmpiW(s, L"Overlay")) {
        if (!lstrcmpiW(k, L"HidePasswords")) g_rPwd = ToInt(v) != 0;
        else if (!lstrcmpiW(k, L"Show")) g_rShow = ToInt(v) != 0;
        else if (!lstrcmpiW(k, L"Record")) g_rOvOn = ToInt(v) != 0;
        else if (!lstrcmpiW(k, L"Scene")) g_scene = Clamp(ToInt(v), 0, 99999);
        else if (!lstrcmpiW(k, L"SceneButtons")) g_rSceneBtn = ToInt(v) != 0;
        else { OvCfg *c = OvCfgGet(k, TRUE); if (c) { const wchar_t *q = v; c->mode = ToInt(q) & 3; if (c->mode == 3) c->mode = 1; int *f[3] = {&c->x, &c->y, &c->sc};
            for (int i = 0; i < 3; i++) { while (*q && *q != L',') q++; if (!*q) break; q++; *f[i] = ToInt(q); }
            if (c->sc < 10) c->sc = 10; if (c->sc > 600) c->sc = 600; } }
    } else if (!lstrcmpiW(s, L"OverlayPos")) {
        wchar_t st[64]; const wchar_t *bar = NULL; for (const wchar_t *q = k; *q; q++) if (*q == L'|') bar = q;
        if (bar && bar > k && bar[1]) {
            lstrcpynW(st, k, (int)(bar - k) + 1 < 64 ? (int)(bar - k) + 1 : 64);
            OvPos *p = OvPosGet(st, bar + 1, TRUE);
            if (p) { const wchar_t *q = v; int *f[3] = {&p->x, &p->y, &p->sc}; *f[0] = ToInt(q);
                for (int i = 1; i < 3; i++) { while (*q && *q != L',') q++; if (!*q) break; q++; *f[i] = ToInt(q); }
                if (p->sc < 10) p->sc = 10; if (p->sc > 600) p->sc = 600; }
        }
    } else if (!lstrcmpiW(s, L"Volume")) {
        if (!lstrcmpiW(k, L"Enabled")) g_aud.vOn = ToInt(v) != 0;
        else if (!lstrcmpiW(k, L"Limit")) { g_aud.vLim = ToInt(v); if (g_aud.vLim < 1) g_aud.vLim = 1; if (g_aud.vLim > 100) g_aud.vLim = 100; }
        else if (!lstrcmpiW(k, L"Ceiling")) { g_aud.vCeil = ToInt(v); if (g_aud.vCeil < 0) g_aud.vCeil = 0; if (g_aud.vCeil > 100) g_aud.vCeil = 100; }
        else if (!lstrcmpiW(k, L"Boost")) { g_aud.vBoost = ToInt(v); if (g_aud.vBoost < 0) g_aud.vBoost = 0; if (g_aud.vBoost > 100) g_aud.vBoost = 100; }
        else if (!lstrcmpiW(k, L"Device")) lstrcpynW(g_aud.vDev, v, 80);
    } else if (!lstrcmpiW(s, L"Duplicate")) {
        if (!lstrcmpiW(k, L"Enabled")) g_aud.dOn = ToInt(v) != 0;
        else if (!lstrcmpiW(k, L"Source")) lstrcpynW(g_aud.dSrc, v, 80);
        else if (!lstrcmpiW(k, L"Sink")) lstrcpynW(g_aud.dDst, v, 80);
        else if (!lstrcmpiW(k, L"Latency")) { g_aud.dLat = ToInt(v); if (g_aud.dLat < 0) g_aud.dLat = 0; if (g_aud.dLat > 300) g_aud.dLat = 300; }
    } else if (!lstrcmpiW(s, L"Phone")) {
        if (!lstrcmpiW(k, L"Enabled")) g_phc.on = ToInt(v) != 0;
        else if (!lstrcmpiW(k, L"Camera")) g_phc.cam = ToInt(v) != 0;
        else if (!lstrcmpiW(k, L"Vertical")) g_phc.vert = ToInt(v) != 0;
        else if (!lstrcmpiW(k, L"Port")) g_phc.port = Clamp(ToInt(v), 1, 65535);
        else if (!lstrcmpiW(k, L"Adb")) { if (*v) lstrcpynW(g_phc.adb, v, 260); }
        else if (!lstrcmpiW(k, L"Serial")) lstrcpynW(g_phc.serial, v, 64);
        else if (!lstrcmpiW(k, L"Mode")) g_phc.mode = !lstrcmpiW(v, L"wifi") ? 1 : !lstrcmpiW(v, L"auto") ? 2 : 0;
        else if (!lstrcmpiW(k, L"Host")) lstrcpynW(g_phc.host, v, 64);
        else if (!lstrcmpiW(k, L"Pin")) lstrcpynW(g_phc.pin, v, 16);
    } else if (!lstrcmpiW(s, L"Timer")) {
        if (!lstrcmpiW(k, L"FontColor")) g_tmFg = HexRgb(v);
        else if (!lstrcmpiW(k, L"BgColor")) g_tmBg = HexRgb(v);
        else if (!lstrcmpiW(k, L"BgAlpha")) { g_tmAlpha = ToInt(v); if (g_tmAlpha < 0) g_tmAlpha = 0; if (g_tmAlpha > 100) g_tmAlpha = 100; }
        else if (!lstrcmpiW(k, L"Size")) { g_tmSize = ToInt(v); if (g_tmSize < 12) g_tmSize = 12; if (g_tmSize > 300) g_tmSize = 300; }
        else if (!lstrcmpiW(k, L"EndAction")) { g_tmState[0].end = ToInt(v); if (g_tmState[0].end < 0 || g_tmState[0].end > 2) g_tmState[0].end = 0; }
        else if (!lstrcmpiW(k, L"EndAction2") || !lstrcmpiW(k, L"EndAction3") || !lstrcmpiW(k, L"EndAction4") || !lstrcmpiW(k, L"EndAction5")) {
            int i = k[9] - L'1'; g_tmState[i].end = ToInt(v); if (g_tmState[i].end < 0 || g_tmState[i].end > 2) g_tmState[i].end = 0;
        }
        else if (!lstrcmpiW(k, L"Deadline") || !lstrcmpiW(k, L"Deadline2") || !lstrcmpiW(k, L"Deadline3") || !lstrcmpiW(k, L"Deadline4") || !lstrcmpiW(k, L"Deadline5")) {
            int slot = k[8] >= L'2' && k[8] <= L'5' ? k[8] - L'1' : 0;
            ULONGLONG t = 0; int n = 0;
            const wchar_t *q = v;
            for (; *q && n < 16; q++, n++) {
                int d = *q >= L'0' && *q <= L'9' ? *q - L'0' : *q >= L'A' && *q <= L'F' ? *q - L'A' + 10 : *q >= L'a' && *q <= L'f' ? *q - L'a' + 10 : -1;
                if (d < 0) { n = -1; break; }
                t = (t << 4) | (unsigned)d;
            }
            g_tmState[slot].deadline = n == 16 && !*q ? t : 0;
        }
        else if (!lstrcmpiW(k, L"Pos") || !lstrcmpiW(k, L"Pos2") || !lstrcmpiW(k, L"Pos3") || !lstrcmpiW(k, L"Pos4") || !lstrcmpiW(k, L"Pos5")) {
            int slot = k[3] >= L'2' && k[3] <= L'5' ? k[3] - L'1' : 0;
            const wchar_t *q = v; g_tmState[slot].pos[0] = ToInt(q); while (*q && *q != L',') q++; g_tmState[slot].pos[1] = *q ? ToInt(q + 1) : 80;
        }
        else if (!lstrcmpiW(k, L"Favorites")) {
            g_tmNFav = 0; const wchar_t *q = v;
            while (*q && g_tmNFav < 10) { int t = ToInt(q); if (t > 0) g_tmFav[g_tmNFav++] = t; while (*q && *q != L',') q++; if (*q) q++; }
        }
    } else if (!lstrcmpiW(s, L"Schedule")) {
        if (!lstrcmpiW(k, L"Enabled")) g_schOn = ToInt(v) != 0; else SchAdd(k, v);
    } else if (!lstrcmpiW(s, L"Voice")) {
        if (!lstrcmpiW(k, L"Model")) { int o = 0; for (int i = 0; v[i] && o < 39; i++) if ((v[i] >= L'a' && v[i] <= L'z') || (v[i] >= L'A' && v[i] <= L'Z') || (v[i] >= L'0' && v[i] <= L'9') || v[i] == L'.' || v[i] == L'-' || v[i] == L'_') g_vcModel[o++] = v[i]; g_vcModel[o] = 0; if (!o) lstrcpyW(g_vcModel, L"small"); }
        else if (!lstrcmpiW(k, L"Language")) { int o = 0; for (int i = 0; v[i] && o < 7; i++) if ((v[i] >= L'a' && v[i] <= L'z') || (v[i] >= L'A' && v[i] <= L'Z') || v[i] == L'-') g_vcLang[o++] = v[i]; g_vcLang[o] = 0; }
        else if (!lstrcmpiW(k, L"Mode")) g_vcStream = (v[0] | 32) == L's';
        else if (!lstrcmpiW(k, L"StreamInsert")) g_vcLive = (v[0] | 32) != L'e';
        else if (!lstrcmpiW(k, L"Pause")) { g_vcPause = ToInt(v); if (g_vcPause < 200) g_vcPause = 200; if (g_vcPause > 3000) g_vcPause = 3000; }
        else if (!lstrcmpiW(k, L"MaxChunk")) { g_vcMaxChunk = ToInt(v); if (g_vcMaxChunk < 3) g_vcMaxChunk = 3; if (g_vcMaxChunk > 60) g_vcMaxChunk = 60; }
        else if (!lstrcmpiW(k, L"Silence")) { g_vcSil = ToInt(v); if (g_vcSil < 20) g_vcSil = 20; if (g_vcSil > 3000) g_vcSil = 3000; }
        else if (!lstrcmpiW(k, L"Debug")) g_vcDebug = ToInt(v) != 0;
        else if (!lstrcmpiW(k, L"CommandModel")) { int o = 0; for (int i = 0; v[i] && o < 39; i++) if ((v[i] >= L'a' && v[i] <= L'z') || (v[i] >= L'A' && v[i] <= L'Z') || (v[i] >= L'0' && v[i] <= L'9') || v[i] == L'.' || v[i] == L'-' || v[i] == L'_') g_vcCmdModel[o++] = v[i]; g_vcCmdModel[o] = 0; }
        else if (!lstrcmpiW(k, L"Prompt")) { int o = 0; for (int i = 0; v[i] && o < 199; i++) if (v[i] != L'"') g_vcPrompt[o++] = v[i]; g_vcPrompt[o] = 0; }
        else if (!lstrcmpiW(k, L"Threads")) { g_vcThr = ToInt(v); if (g_vcThr < 0 || g_vcThr > 64) g_vcThr = 0; }
    } else if (!lstrcmpiW(s, L"Remote")) {
        if (!lstrcmpiW(k, L"Enabled")) g_remote = ToInt(v) != 0;
    } else if (!lstrcmpiW(s, L"Guard")) {
        if (!lstrcmpiW(k, L"Enabled")) g_guardOn = ToInt(v) != 0;
        else if (!lstrcmpiW(k, L"Kill")) lstrcpynW(g_guardKill, v, 512);
        else if (!lstrcmpiW(k, L"Check")) lstrcpynW(g_guardCheck, v, 256);
        else if (!lstrcmpiW(k, L"Adapter")) lstrcpynW(g_guardAdapter, v, 80);
        else if (!lstrcmpiW(k, L"Interval")) { g_guardMs = ToInt(v); if (g_guardMs < 50) g_guardMs = 50; if (g_guardMs > 5000) g_guardMs = 5000; }
        else if (!lstrcmpiW(k, L"Scan")) { g_guardScan = ToInt(v); if (g_guardScan < 50) g_guardScan = 50; if (g_guardScan > 5000) g_guardScan = 5000; }
    } else if (!lstrcmpiW(s, L"AutoCopy")) {
        if (!lstrcmpiW(k, L"Enabled")) g_selCopy = ToInt(v) != 0;
        else if (!lstrcmpiW(k, L"Ignore")) { int n = lstrlenW(g_selIgn); if (n && n < 2047) g_selIgn[n++] = L','; lstrcpynW(g_selIgn + n, v, 2048 - n); }
    } else if (!lstrcmpiW(s, L"Macro")) {
        if (!lstrcmpiW(k, L"HoverMs")) { g_mHover = ToInt(v); if (g_mHover < 100) g_mHover = 100; if (g_mHover > 5000) g_mHover = 5000; }
        else if (!lstrcmpiW(k, L"Pos")) { const wchar_t *q = v; g_mPos[0] = ToInt(q); while (*q && *q != L',') q++; g_mPos[1] = *q ? ToInt(q + 1) : -99999; }
    } else if (!lstrcmpiW(s, L"Camera")) {
        if (!lstrcmpiW(k, L"Device")) lstrcpynW(g_cfgCamDev, v, 80);
        else if (!lstrcmpiW(k, L"Resolution")) {
            g_cfgCamW = ToInt(v); const wchar_t *x = v; while (*x && *x != L'x' && *x != L'X') x++;
            g_cfgCamH = *x ? ToInt(x + 1) : 0; g_cfgCamFps = 0;
            while (*x && *x != L'@') x++;
            if (*x) g_cfgCamFps = ToInt(x + 1);
        } else if (!lstrcmpiW(k, L"OnTop")) g_cfgCamTop = ToInt(v) != 0;
        else if (!lstrcmpiW(k, L"Window")) {
            const wchar_t *q = v;
            for (int i = 0; i < 4; i++) { g_cfgWin[i] = ToInt(q); while (*q && *q != L',') q++; if (*q) q++; }
        }
    } else if (!lstrcmpiW(s, L"Calendar")) {
        if (!lstrcmpiW(k, L"View")) g_calView = !lstrcmpiW(v, L"week") ? 1 : !lstrcmpiW(v, L"day") ? 2 : !lstrcmpiW(v, L"list") ? 3 : 0;
        else if (!lstrcmpiW(k, L"WorkStart")) { g_calWk[0] = ToInt(v); if (g_calWk[0] < 0 || g_calWk[0] > 23) g_calWk[0] = 8; }
        else if (!lstrcmpiW(k, L"WorkEnd")) { g_calWk[1] = ToInt(v); if (g_calWk[1] < 1 || g_calWk[1] > 24) g_calWk[1] = 20; }
        else if (!lstrcmpiW(k, L"WeekStart")) g_calWs = !lstrcmpiW(v, L"sun") || !lstrcmpiW(v, L"sunday");
        else if (!lstrcmpiW(k, L"WeekNumbers")) g_calWkn = ToInt(v) != 0;
        else if (!lstrcmpiW(k, L"Panel")) g_calPanel = ToInt(v) != 0;
        else if (!lstrcmpiW(k, L"Demo")) g_calDemo = ToInt(v) != 0;
        else if (!lstrcmpiW(k, L"ShowHidden")) g_calHid = ToInt(v) != 0;
        else if (!lstrcmpiW(k, L"DefaultAlarm")) g_calAlarm = ToInt(v) > 0 ? ToInt(v) : 0;
        else if (!lstrcmpiW(k, L"DefaultSource")) lstrcpynW(g_calDefSrc, v, 24);
        else if (!lstrcmpiW(k, L"OnReminder")) lstrcpynW(g_calOn[0], v, 260);
        else if (!lstrcmpiW(k, L"OnCreate")) lstrcpynW(g_calOn[1], v, 260);
        else if (!lstrcmpiW(k, L"OnChange")) lstrcpynW(g_calOn[2], v, 260);
        else if (!lstrcmpiW(k, L"SyncMinutes")) g_calSyncMin = ToInt(v) > 0 ? ToInt(v) : 0;
        else if (!lstrcmpiW(k, L"Reminders")) g_calRem = ToInt(v) != 0;
        else if (!lstrcmpiW(k, L"Sound")) g_calSound = ToInt(v) != 0;
        else if (!lstrcmpiW(k, L"PopupSeconds")) g_calPopSec = ToInt(v) > 0 ? ToInt(v) : 0;
        else if (!lstrcmpiW(k, L"AllDayTime")) { int t; if (Cal::ParseTodStr(v, &t)) g_calAdTod = t; }
        else if (!lstrcmpiW(k, L"Window")) { const wchar_t *q = v; for (int i = 0; i < 5; i++) { g_calWin[i] = ToInt(q); while (*q && *q != L',') q++; if (*q) q++; } }
        else if (lstrlenW(k) > 6 && (CompareStringOrdinal(k, 5, L"Show.", 5, TRUE) == CSTR_EQUAL || CompareStringOrdinal(k, 6, L"Color.", 6, TRUE) == CSTR_EQUAL)) {
            BOOL show = (k[0] | 32) == L's'; const wchar_t *id = k + (show ? 5 : 6);
            for (int i = 0; i < g_ncalSrc; i++) if (!lstrcmpiW(g_calSrc[i].id, id)) { if (show) g_calSrc[i].show = ToInt(v) != 0; else g_calSrc[i].col = HexRgb(v); }
        }
    } else if (!lstrcmpiW(s, L"Scripts")) {                                               // Хоткей=скрипт | Название=[Хоткей]скрипт | Название=скрипт; скрипт [арг] [@ папка]
        Bind b; memset(&b, 0, sizeof b); const wchar_t *cmd = v; const wchar_t *title = NULL;
        if (!ParseHotkey(k, &b.mods, &b.key)) { title = k; cmd = LauncherSplit(v, &b.mods, &b.key); }
        while (*cmd == L' ') cmd++;
        if (!*cmd) return;
        b.act = A_PY; SplitDir(cmd, &b);
        g_scrIni = (ScrEnt *)Realloc(g_scrIni, (g_nscrIni + 1) * sizeof(ScrEnt));
        ScrEnt *e = &g_scrIni[g_nscrIni++];
        wchar_t hk[48] = L""; if (b.key) HkName(b.mods, b.key, hk);
        e->title = title && *title ? Dup(title) : NULL; e->arg = Dup(b.arg); e->dir = b.dir ? Dup(b.dir) : NULL; e->hk = Dup(hk);
        if (!b.key) { Free(b.arg); Free(b.dir); return; }
        b.lau = 1;
        BindPush(&b);
    } else if (!lstrcmpiW(s, L"QuickRun")) {
        if (g_nqr < 64 && *k && *v) { g_qr[g_nqr].k = Dup(k); g_qr[g_nqr].v = Dup(v); g_nqr++; }
    } else if (!lstrcmpiW(s, L"Launcher")) {
        g_launch = (KV *)Realloc(g_launch, (g_nlaunch + 1) * sizeof(KV));
        g_launch[g_nlaunch].k = Dup(k); g_launch[g_nlaunch].v = Dup(v); g_nlaunch++;
        Bind b; memset(&b, 0, sizeof b);                                              // [Хоткей] перед командой - регистрируем как обычный хоткей
        const wchar_t *cmd = LauncherSplit(v, &b.mods, &b.key);
        if (!b.key) return;
        if (!ParseAction(cmd, &b)) { Free(b.arg); Free(b.dir); return; }
        b.lau = 1;
        BindPush(&b);
    }
}

static void FreeBinds(Bind *b, int n) {
    for (int i = 0; i < n; i++) { Free(b[i].arg); Free(b[i].dir); }
    Free(b);
}
static void LangCb(const wchar_t *s, const wchar_t *k, const wchar_t *v) {
    if (lstrcmpiW(s, L"Text")) return;
    for (int i = 0; i < L_COUNT; i++) if (!lstrcmpW(k, kLang[i].key)) { Free(g_lsTxt[i]); g_lsTxt[i] = Dup(v); return; }
}
// Читает langs\<Language>.ini; отсутствующие строки (или весь файл) дописывает из встроенных русских.
static void LoadLang(void) {
    for (int i = 0; i < L_COUNT; i++) { Free(g_lsTxt[i]); g_lsTxt[i] = NULL; }
    wchar_t dir[MAX_PATH], path[MAX_PATH];
    lstrcpynW(dir, g_dir, MAX_PATH); Cat(dir, MAX_PATH, L"\\langs");
    lstrcpynW(path, dir, MAX_PATH); Cat(path, MAX_PATH, L"\\"); Cat(path, MAX_PATH, g_lang); Cat(path, MAX_PATH, L".ini");
    DWORD sz = 0; BYTE *raw = ReadAll(path, &sz);
    Buf all = {0};
    if (raw) { wchar_t *t = FromUtf8((char *)raw, sz); Free(raw); BufAdd(&all, t); IniParse(t, LangCb); Free(t); }
    else BufAdd(&all, L"; DKeys: тексты интерфейса. Правьте только то, что после знака =. Перевод: скопируйте файл в <язык>.ini и укажите Language=<язык> в DKeys.ini [General].\r\n[Text]\r\n");
    int miss = 0;
    for (int i = 0; i < L_COUNT; i++) {
        if (g_lsTxt[i]) continue;
        if (!miss && raw && all.n && all.p[all.n - 1] != L'\n') BufAdd(&all, L"\r\n");
        miss++; BufAdd(&all, kLang[i].key); BufAdd(&all, L"="); BufAdd(&all, kLang[i].def); BufAdd(&all, L"\r\n");
    }
    if (miss || !raw) {
        CreateDirectoryW(dir, NULL);
        int n; char *u = ToUtf8(all.p, &n); if (u) { WriteAtomic(path, u, n); Free(u); }
    }
    Free(all.p);
}
static void LoadConfig(void) {
    GuardStop();                                                                         // поток сторожа не должен читать строки, пока их меняет разбор ini
    DWORD sz = 0; BYTE *raw = ReadAll(g_ini, &sz);
    if (!raw) {
        BB d = {0}; BBAdd(&d, kIni1, lstrlenA(kIni1)); BBAdd(&d, kIni2, lstrlenA(kIni2));
        WriteAtomic(g_ini, d.p, d.n); Free(d.p);
        raw = ReadAll(g_ini, &sz);
        if (!raw) return;
    }
    wchar_t *t = FromUtf8((char *)raw, sz); Free(raw);
    for (int i = 0; i < g_nlaunch; i++) { Free(g_launch[i].k); Free(g_launch[i].v); }
    Free(g_launch); g_launch = NULL; g_nlaunch = 0;
    for (int i = 0; i < g_nqr; i++) { Free(g_qr[i].k); Free(g_qr[i].v); }
    g_nqr = 0;
    for (int i = 0; i < g_nscrIni; i++) { Free(g_scrIni[i].title); Free(g_scrIni[i].arg); Free(g_scrIni[i].dir); Free(g_scrIni[i].hk); }
    Free(g_scrIni); g_scrIni = NULL; g_nscrIni = 0;
    g_bnew = NULL; g_nbnew = g_bnewCap = 0;
    SchClear(); CfgDefaults();
    IniParse(t, CfgCb);
    Free(t);
    AudCommit(); PhCommit();
    GuardSync();
    SchFinish();
    Bind *old = g_bind; int oldn = g_nbind;
    AcquireSRWLockExclusive(&g_bindLock);
    g_bind = g_bnew; g_nbind = g_nbnew;
    ReleaseSRWLockExclusive(&g_bindLock);
    FreeBinds(old, oldn);
    g_bnew = NULL;
    LoadLang();
    if (g_hwnd) ChangeWindowMessageFilterEx(g_hwnd, WM_COPYDATA, g_remote ? MSGFLT_ALLOW : MSGFLT_RESET, NULL);   // от админа сообщения других программ иначе не доходят
    VoiceCmdInit();                                                                         // создать/перечитать langs\<язык>.commands.ini
}

/* ---------- clipboard ---------- */
static UINT g_fCanHist, g_fCanCloud, g_fExclude, g_fIgnore, g_fMsdevLine, g_fVsLine, g_fChromium;
static UINT g_fPng;
static void InitFormats(void) {
    g_fPng = RegisterClipboardFormatW(L"PNG");
    g_fMsdevLine = RegisterClipboardFormatW(L"MSDEVLineSelect");
    g_fVsLine = RegisterClipboardFormatW(L"VisualStudioEditorOperationsLineCutCopyClipboardTag");
    g_fChromium = RegisterClipboardFormatW(L"Chromium Web Custom MIME Data Format");
    g_fCanHist = RegisterClipboardFormatW(L"CanIncludeInClipboardHistory");
    g_fCanCloud = RegisterClipboardFormatW(L"CanUploadToCloudClipboard");
    g_fExclude = RegisterClipboardFormatW(L"ExcludeClipboardContentFromMonitorProcessing");
    g_fIgnore = RegisterClipboardFormatW(L"Clipboard Viewer Ignore");
}
static BOOL ClipOpen(void) {
    for (int i = 0; i < 30; i++) { if (OpenClipboard(g_hwndClip ? g_hwndClip : g_hwnd)) return TRUE; Sleep(10); }
    return FALSE;
}
static HGLOBAL MakeGlobal(const void *d, SIZE_T n) {
    HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, n ? n : 1);
    if (!h) return NULL;
    void *p = GlobalLock(h);
    if (d) memcpy(p, d, n); else memset(p, 0, n);
    GlobalUnlock(h);
    return h;
}
static void SetHideFormats(void) {
    DWORD zero = 0;
    SetClipboardData(g_fCanHist, MakeGlobal(&zero, 4));
    SetClipboardData(g_fCanCloud, MakeGlobal(&zero, 4));
    SetClipboardData(g_fExclude, MakeGlobal(&zero, 4));
}
// Окно-владелец буфера обмена (живёт в потоке хука): отдаёт текст вставки в тот момент, когда приложение его реально запросило.
static LRESULT CALLBACK ClipProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_RENDERFORMAT && w == CF_UNICODETEXT) {
        AcquireSRWLockShared(&g_pasteLock);
        if (g_pasteTxt) {
            HGLOBAL g = MakeGlobal(g_pasteTxt, (lstrlenW(g_pasteTxt) + 1) * sizeof(wchar_t));
            if (g && !SetClipboardData(CF_UNICODETEXT, g)) GlobalFree(g);
        }
        ReleaseSRWLockShared(&g_pasteLock);
        Log(L"RENDER text=%d seq=%u tick=%u", g_pasteTxt ? lstrlenW(g_pasteTxt) : -1, GetClipboardSequenceNumber(), GetTickCount());
        g_ownSeq = g_ignoreSeq = GetClipboardSequenceNumber();
        InterlockedExchange(&g_rendered, 1);
        PostMessageW(g_hwnd, WM_APP_RENDERED, 0, 0);
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
static wchar_t *ClipGetText(void) {
    if (!ClipOpen()) return NULL;
    wchar_t *r = NULL;
    HANDLE h = GetClipboardData(CF_UNICODETEXT);
    if (h) { const wchar_t *p = (const wchar_t *)GlobalLock(h); if (p) { r = Dup(p); GlobalUnlock(h); } }
    CloseClipboard();
    return r;
}
static BOOL SkipFormat(UINT f) {
    if (f == CF_BITMAP || f == CF_METAFILEPICT || f == CF_PALETTE || f == CF_ENHMETAFILE || f == CF_OWNERDISPLAY) return TRUE;
    if (f >= CF_DSPTEXT && f <= CF_DSPMETAFILEPICT) return TRUE;
    if (f == CF_DSPENHMETAFILE) return TRUE;
    if (f >= CF_PRIVATEFIRST && f <= CF_GDIOBJLAST) return TRUE;
    if (f == g_fCanHist || f == g_fCanCloud || f == g_fExclude) return TRUE;
    return FALSE;
}
static void SnapFree(Snap *s) { for (int i = 0; i < s->n; i++) if (s->h[i]) GlobalFree(s->h[i]); s->n = 0; }
static void SnapTake(Snap *s) {
    s->n = 0;
    if (!ClipOpen()) return;
    UINT f = 0; SIZE_T total = 0;
    while ((f = EnumClipboardFormats(f)) != 0 && s->n < 64) {
        if (SkipFormat(f)) continue;
        HANDLE h = GetClipboardData(f);
        if (!h) continue;
        SIZE_T sz = GlobalSize(h);
        if (!sz || total + sz > (SIZE_T)64 << 20) continue;
        void *src = GlobalLock(h);
        if (!src) continue;
        HGLOBAL c = MakeGlobal(src, sz);
        GlobalUnlock(h);
        if (!c) continue;
        s->fmt[s->n] = f; s->h[s->n] = c; s->n++; total += sz;
    }
    CloseClipboard();
}
static void SnapRestore(Snap *s) {
    if (!ClipOpen()) { SnapFree(s); return; }
    EmptyClipboard();
    for (int i = 0; i < s->n; i++) {
        if (SetClipboardData(s->fmt[i], s->h[i])) s->h[i] = NULL;
    }
    SetHideFormats();
    CloseClipboard();
    SnapFree(s);
}

static int AddKey(INPUT *in, int n, WORD vk, BOOL up) {
    memset(&in[n], 0, sizeof(INPUT));
    in[n].type = INPUT_KEYBOARD; in[n].ki.wVk = vk;
    in[n].ki.wScan = (WORD)MapVirtualKeyW(vk, MAPVK_VK_TO_VSC);
    DWORD f = up ? KEYEVENTF_KEYUP : 0;
    if (vk == VK_LWIN || vk == VK_RWIN || vk == VK_RMENU || vk == VK_RCONTROL || (vk >= VK_PRIOR && vk <= VK_DOWN) || vk == VK_INSERT || vk == VK_DELETE) f |= KEYEVENTF_EXTENDEDKEY;
    in[n].ki.dwFlags = f; in[n].ki.dwExtraInfo = DKMARK;
    return n + 1;
}
// Нажать vk count раз (mod - VK_CONTROL/VK_SHIFT/0: вместе с этим модификатором); остальные удерживаемые модификаторы временно отпускаются.
static void SendKeysN(WORD vk, int count, WORD mod) {
    struct Mod { LONG bit; WORD vk; };
    static const Mod M[] = {{64, VK_LWIN}, {128, VK_RWIN}, {4, VK_LMENU}, {8, VK_RMENU}, {16, VK_LSHIFT}, {32, VK_RSHIFT}, {1, VK_LCONTROL}, {2, VK_RCONTROL}};
    for (int i = 0; i < 60 && g_modBits; i++) Sleep(10);   // даём отпустить хоткей: иначе его Ctrl может исчезнуть посреди нашей комбинации
    LONG b = g_modBits;
    INPUT *in = (INPUT *)Alloc(sizeof(INPUT) * (24 + 2 * count)); int n = 0;
    LONG mb = mod == VK_CONTROL ? 3 : mod == VK_SHIFT ? 48 : 0;
    WORD own = mod == VK_CONTROL ? VK_LCONTROL : VK_LSHIFT;
    BOOL held = (b & mb) != 0;
    for (int i = 0; i < 8; i++) if ((b & M[i].bit) && !(mb & M[i].bit)) n = AddKey(in, n, M[i].vk, TRUE);
    if (mod && !held) n = AddKey(in, n, own, FALSE);
    for (int c = 0; c < count; c++) { n = AddKey(in, n, vk, FALSE); n = AddKey(in, n, vk, TRUE); }
    if (mod && !held) n = AddKey(in, n, own, TRUE);
    for (int i = 0; i < 8; i++) if ((b & M[i].bit) && !(mb & M[i].bit)) n = AddKey(in, n, M[i].vk, FALSE);
    if (b & 192) { n = AddKey(in, n, 0xE8, FALSE); n = AddKey(in, n, 0xE8, TRUE); }
    SendInput(n, in, sizeof(INPUT));
    Free(in);
}
static void SendChord(WORD vk) { SendKeysN(vk, 1, VK_CONTROL); }

/* ---------- картинки в ячейках буфера: memory\N_I.png (I=1..10, новые под номером 1) + миниатюры memory\N_It.png ---------- */
namespace ImgNs {
using namespace Gdiplus;
using namespace Gdiplus::DllExports;
static const GUID kPngEnc = {0x557cf406, 0x1a04, 0x11d3, {0x9a, 0x73, 0x00, 0x00, 0xf8, 0x1e, 0xf3, 0x2e}};
static HBITMAP th[10]; static int thW[10], thH[10];                                  // миниатюры текущего буфера для окна
static BOOL Start(ULONG_PTR *t) { GdiplusStartupInput in; return GdiplusStartup(t, &in, NULL) == Ok; }
static void Path(int n, int i, BOOL thumb, wchar_t *o) { wchar_t nm[24]; wsprintfW(nm, thumb ? L"%d_%dt.png" : L"%d_%d.png", n, i); MemPath(o, nm); }
static BOOL Has(int n, int i) { wchar_t p[MAX_PATH]; Path(n, i, FALSE, p); return GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES; }
static BYTE *Encode(GpImage *img, DWORD *len) {                                      // GDI+ изображение -> байты PNG
    IStream *st = NULL; BYTE *r = NULL;
    if (FAILED(CreateStreamOnHGlobal(NULL, TRUE, &st))) return NULL;
    if (GdipSaveImageToStream(img, st, &kPngEnc, NULL) == Ok) {
        HGLOBAL hg = NULL; STATSTG ss; memset(&ss, 0, sizeof ss);
        if (SUCCEEDED(GetHGlobalFromStream(st, &hg)) && SUCCEEDED(st->Stat(&ss, STATFLAG_NONAME))) {
            SIZE_T n = (SIZE_T)ss.cbSize.QuadPart; void *p = GlobalLock(hg);
            if (p && n) { r = (BYTE *)Alloc(n); memcpy(r, p, n); *len = (DWORD)n; }
            GlobalUnlock(hg);
        }
    }
    st->Release(); return r;
}
static GpBitmap *FromBytes(const BYTE *d, DWORD n, IStream **keep) {                 // поток должен жить, пока жива картинка
    *keep = NULL; HGLOBAL hg = MakeGlobal(d, n); if (!hg) return NULL;
    IStream *st = NULL; if (FAILED(CreateStreamOnHGlobal(hg, TRUE, &st))) { GlobalFree(hg); return NULL; }
    GpBitmap *b = NULL; if (GdipCreateBitmapFromStream(st, &b) != Ok) b = NULL;
    *keep = st; return b;
}
static BYTE *DibToPng(const BYTE *dib, SIZE_T sz, DWORD *len) {
    const BITMAPINFOHEADER *bi = (const BITMAPINFOHEADER *)dib;
    if (sz < sizeof *bi || bi->biSize < sizeof *bi) return NULL;
    DWORD clr = bi->biClrUsed ? bi->biClrUsed : (bi->biBitCount <= 8 ? 1u << bi->biBitCount : 0);
    SIZE_T off = bi->biSize + (bi->biCompression == BI_BITFIELDS && bi->biSize == sizeof *bi ? 12 : 0) + (SIZE_T)clr * 4;
    if (off >= sz) return NULL;
    GpBitmap *b = NULL; BYTE *r = NULL;
    if (GdipCreateBitmapFromGdiDib((const BITMAPINFO *)dib, (void *)(dib + off), &b) == Ok && b) { r = Encode((GpImage *)b, len); GdipDisposeImage((GpImage *)b); }
    return r;
}
static BOOL ClipHas(void) { return IsClipboardFormatAvailable(g_fPng) || IsClipboardFormatAvailable(CF_DIB); }
static BYTE *ClipPng(DWORD *len) {                                                    // картинка из буфера обмена как PNG (NULL - картинки нет)
    *len = 0; if (!ClipHas() || !ClipOpen()) return NULL;
    BYTE *r = NULL;
    HANDLE h = IsClipboardFormatAvailable(g_fPng) ? GetClipboardData(g_fPng) : NULL;
    if (h) {
        SIZE_T sz = GlobalSize(h); const BYTE *p = (const BYTE *)GlobalLock(h);
        if (p && sz > 16 && sz < ((SIZE_T)64 << 20)) {
            SIZE_T n = sz; while (n > 12 && memcmp(p + n - 8, "IEND", 4)) n--;            // отрезаем добивку после IEND+CRC
            if (n <= 12) n = sz;
            r = (BYTE *)Alloc(n); memcpy(r, p, n); *len = (DWORD)n;
        }
        if (p) GlobalUnlock(h);
    } else if ((h = GetClipboardData(CF_DIB)) != NULL) {
        SIZE_T sz = GlobalSize(h); const BYTE *p = (const BYTE *)GlobalLock(h);
        ULONG_PTR tok; if (p && sz < ((SIZE_T)256 << 20) && Start(&tok)) { r = DibToPng(p, sz, len); GdiplusShutdown(tok); }
        if (p) GlobalUnlock(h);
    }
    CloseClipboard();
    return r;
}
static void MkThumb(int n, int i) {                                                   // GDI+ уже запущен
    wchar_t p[MAX_PATH], tp[MAX_PATH]; Path(n, i, FALSE, p); Path(n, i, TRUE, tp);
    DWORD sz; BYTE *raw = ReadAll(p, &sz); if (!raw) return;
    IStream *st = NULL; GpBitmap *b = FromBytes(raw, sz, &st);
    if (b) {
        UINT w = 0, h = 0; GdipGetImageWidth((GpImage *)b, &w); GdipGetImageHeight((GpImage *)b, &h);
        UINT tw = w, thh = h;
        if (w > 160 || h > 120) { if ((ULONGLONG)w * 120 > (ULONGLONG)h * 160) { tw = 160; thh = (UINT)((ULONGLONG)h * 160 / w); } else { thh = 120; tw = (UINT)((ULONGLONG)w * 120 / h); } }
        if (tw < 1) tw = 1; if (thh < 1) thh = 1;
        GpImage *tm = NULL;
        if (w && h && GdipGetImageThumbnail((GpImage *)b, tw, thh, &tm, NULL, NULL) == Ok && tm) { GdipSaveImageToFile(tm, tp, &kPngEnc, NULL); GdipDisposeImage(tm); }
        GdipDisposeImage((GpImage *)b);
    }
    if (st) st->Release();
    Free(raw);
}
static int FirstFree(int n) { for (int i = 1; i <= 10; i++) if (!Has(n, i)) return i; return 0; }   // первая пустая ячейка буфера n (0 - все заняты)
static BOOL Put(int n, int slot, const BYTE *png, DWORD len) {                        // картинка в ячейку slot буфера n (старая заменяется), остальные не двигаются
    ULONG_PTR tok; if (!Start(&tok)) return FALSE;
    wchar_t a[MAX_PATH];
    Path(n, slot, TRUE, a); DeleteFileW(a);
    Path(n, slot, FALSE, a); BOOL ok = WriteAtomic(a, png, len);
    if (ok) MkThumb(n, slot);
    GdiplusShutdown(tok);
    return ok;
}
static void ThumbsFree(void) { for (int i = 0; i < 10; i++) { if (th[i]) DeleteObject(th[i]); th[i] = NULL; thW[i] = thH[i] = 0; } }
static void ThumbsLoad(int n, COLORREF bg) {
    ThumbsFree();
    ULONG_PTR tok = 0; BOOL gp = FALSE;
    ARGB argb = 0xFF000000u | ((DWORD)GetRValue(bg) << 16) | ((DWORD)GetGValue(bg) << 8) | GetBValue(bg);
    for (int i = 1; i <= 10; i++) {
        if (!Has(n, i)) continue;
        if (!gp) { gp = Start(&tok); if (!gp) return; }
        wchar_t tp[MAX_PATH]; Path(n, i, TRUE, tp);
        if (GetFileAttributesW(tp) == INVALID_FILE_ATTRIBUTES) MkThumb(n, i);
        GpBitmap *b = NULL;
        if (GdipCreateBitmapFromFile(tp, &b) == Ok && b) {
            UINT w = 0, h = 0; GdipGetImageWidth((GpImage *)b, &w); GdipGetImageHeight((GpImage *)b, &h);
            HBITMAP hb = NULL;
            if (GdipCreateHBITMAPFromBitmap(b, &hb, argb) == Ok && hb) { th[i - 1] = hb; thW[i - 1] = (int)w; thH[i - 1] = (int)h; }
            GdipDisposeImage((GpImage *)b);
        }
    }
    if (gp) GdiplusShutdown(tok);
}
static HGLOBAL HbmToDib(HBITMAP hb) {                                                 // 24-бит CF_DIB (прозрачность склеена с белым)
    BITMAP bm; if (!GetObjectW(hb, sizeof bm, &bm) || bm.bmWidth <= 0 || bm.bmHeight <= 0) return NULL;
    int w = bm.bmWidth, h = bm.bmHeight, stride = (w * 3 + 3) & ~3;
    HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, sizeof(BITMAPINFOHEADER) + (SIZE_T)stride * h); if (!g) return NULL;
    BITMAPINFOHEADER *bi = (BITMAPINFOHEADER *)GlobalLock(g);
    bi->biSize = sizeof *bi; bi->biWidth = w; bi->biHeight = h; bi->biPlanes = 1; bi->biBitCount = 24; bi->biCompression = BI_RGB; bi->biSizeImage = stride * h;
    HDC dc = GetDC(NULL); int ok = GetDIBits(dc, hb, 0, h, (BYTE *)(bi + 1), (BITMAPINFO *)bi, DIB_RGB_COLORS); ReleaseDC(NULL, dc);
    GlobalUnlock(g);
    if (!ok) { GlobalFree(g); return NULL; }
    return g;
}
static BOOL Paste(int n, int i) {                                                     // вставить картинку ячейки i буфера n: PNG + DIB на время вставки
    wchar_t p[MAX_PATH]; Path(n, i, FALSE, p);
    DWORD sz = 0; BYTE *png = ReadAll(p, &sz); if (!png || !sz) { Free(png); return FALSE; }
    HGLOBAL hdib = NULL; ULONG_PTR tok;
    if (Start(&tok)) {
        IStream *st = NULL; GpBitmap *b = FromBytes(png, sz, &st);
        if (b) { HBITMAP hb = NULL; if (GdipCreateHBITMAPFromBitmap(b, &hb, 0xFFFFFFFFu) == Ok && hb) { hdib = HbmToDib(hb); DeleteObject(hb); } GdipDisposeImage((GpImage *)b); }
        if (st) st->Release();
        GdiplusShutdown(tok);
    }
    if (!g_psPending) { memset(&g_ps, 0, sizeof g_ps); SnapTake(&g_ps); g_psPending = TRUE; }
    BOOL ok = ClipOpen();
    if (ok) {
        EmptyClipboard();
        HGLOBAL hp = MakeGlobal(png, sz); if (hp && !SetClipboardData(g_fPng, hp)) GlobalFree(hp);
        if (hdib && SetClipboardData(CF_DIB, hdib)) hdib = NULL;
        SetHideFormats(); CloseClipboard();
    }
    if (hdib) GlobalFree(hdib);
    Free(png);
    if (!ok) { g_psPending = FALSE; SnapFree(&g_ps); return FALSE; }
    g_ownSeq = g_ignoreSeq = GetClipboardSequenceNumber(); InterlockedExchange(&g_rendered, 0);   // у картинки рендера нет: PasteFlush просто выждет 0,5 с
    Sleep(25);
    for (int k = 0; k < 30 && GetOpenClipboardWindow(); k++) Sleep(10);
    SendChord('V');
    SetTimer(g_hwnd, TID_RESTORE, 2500, NULL);                                        // прежний буфер вернётся, когда приложение успеет забрать картинку
    return TRUE;
}
}   // namespace ImgNs

static BOOL HasBytes(const BYTE *p, SIZE_T n, const void *needle, int m) {
    for (SIZE_T i = 0; i + m <= n; i++) {
        int j = 0; while (j < m && p[i + j] == ((const BYTE *)needle)[j]) j++;
        if (j == m) return TRUE;
    }
    return FALSE;
}
// Ctrl+C без выделения редакторы понимают как "копировать строку": Notepad++/Visual Studio помечают это своими форматами,
// VS Code кладёт флаг isFromEmptySelection в данные Chromium.
static BOOL ClipIsLineCopy(void) {
    if (IsClipboardFormatAvailable(g_fMsdevLine) || IsClipboardFormatAvailable(g_fVsLine)) return TRUE;
    if (!IsClipboardFormatAvailable(g_fChromium) || !ClipOpen()) return FALSE;
    BOOL r = FALSE;
    HANDLE h = GetClipboardData(g_fChromium);
    const BYTE *p = h ? (const BYTE *)GlobalLock(h) : NULL;
    if (p) {
        static const char a[] = "\"isFromEmptySelection\":true";
        static const wchar_t w[] = L"\"isFromEmptySelection\":true";
        SIZE_T sz = GlobalSize(h);
        r = HasBytes(p, sz, a, sizeof a - 1) || HasBytes(p, sz, w, sizeof w - sizeof(wchar_t));
        GlobalUnlock(h);
    }
    CloseClipboard();
    return r;
}

// Скопировать выделенное в приложении, не меняя основной буфер. *line - редактор скопировал всю строку (выделения не было).
static void OnRestoreTimer(void);
static void PasteFlush(void) {                                                         // довести незавершённую вставку: дождаться, пока приложение заберёт текст (до 0,5 с), и вернуть прежний буфер
    if (!g_psPending) return;
    for (int i = 0; i < 50 && !g_rendered; i++) Sleep(10);
    for (int i = 0; i < 30 && GetOpenClipboardWindow(); i++) Sleep(10);
    OnRestoreTimer();
}
static BOOL ClipSet(UINT fmt, HGLOBAL h) {                                             // положить в буфер обмена от имени пользователя (копия попадает в историю); h переходит буферу, при неудаче освобождается
    PasteFlush();
    BOOL ok = ClipOpen();
    if (ok) { EmptyClipboard(); ok = SetClipboardData(fmt, h) != NULL; CloseClipboard(); }
    if (!ok && h) GlobalFree(h);
    return ok;
}
static wchar_t *GrabSelection(BOOL *line = NULL, BYTE **img = NULL, DWORD *imgLen = NULL) {      // img: если скопирована картинка без текста - PNG (владение у вызывающего)
    if (g_noGrab) return NULL;                                                          // запуск по расписанию: Ctrl+C в чужое окно не шлём
    PasteFlush();                                                                       // прошлая вставка ещё держит буфер: снимок ниже запомнил бы её текст, а настоящий пропал бы
    Snap s; memset(&s, 0, sizeof s);
    SnapTake(&s);
    DWORD seq0 = GetClipboardSequenceNumber();
    SendChord('C');
    wchar_t *t = NULL; DWORD t0 = GetTickCount();
    for (;;) {
        if (GetClipboardSequenceNumber() != seq0) {
            t = ClipGetText();
            if (t && *t) { if (line) *line = ClipIsLineCopy(); break; }
            Free(t); t = NULL;
            if (img && ImgNs::ClipHas()) { *img = ImgNs::ClipPng(imgLen); if (*img) break; }
        }
        if (GetTickCount() - t0 > (DWORD)g_copyTimeout) break;
        Sleep(10);
    }
    Log(L"Grab seq0=%u now=%u t=%d elapsed=%u snap=%d mods=%x", seq0, GetClipboardSequenceNumber(), t ? lstrlenW(t) : -1, GetTickCount() - t0, s.n, (int)g_modBits);
    if (GetClipboardSequenceNumber() != seq0) SnapRestore(&s); else SnapFree(&s);
    g_ignoreSeq = GetClipboardSequenceNumber();
    return t;
}

static void PasteText(const wchar_t *t) {
    Log(L"PasteText len=%d mods=%x", t ? lstrlenW(t) : -1, (int)g_modBits);
    if (!t || !*t) return;
    if (!g_psPending) { memset(&g_ps, 0, sizeof g_ps); SnapTake(&g_ps); g_psPending = TRUE; }
    wchar_t *c = Dup(t);
    AcquireSRWLockExclusive(&g_pasteLock); Free(g_pasteTxt); g_pasteTxt = c; ReleaseSRWLockExclusive(&g_pasteLock);
    // Текст кладём "по требованию": прежний буфер вернём только после того, как приложение его реально прочитало.
    BOOL ok = ClipOpen();
    InterlockedExchange(&g_rendered, 0);
    if (ok) { EmptyClipboard(); SetClipboardData(CF_UNICODETEXT, NULL); SetHideFormats(); CloseClipboard(); }
    Log(L"paste ok=%d snap n=%d first=%x last=%x tick=%u", ok, g_ps.n, t[0], t[lstrlenW(t) - 1], GetTickCount());
    if (!ok) { g_psPending = FALSE; SnapFree(&g_ps); return; }
    g_ownSeq = g_ignoreSeq = GetClipboardSequenceNumber();
    // Слушатели буфера (мессенджеры и т.п.) сразу открывают его для чтения; если Ctrl+V попадёт в этот момент, приложение вставит пустоту.
    Sleep(25);
    for (int i = 0; i < 30 && GetOpenClipboardWindow(); i++) Sleep(10);
    SendChord('V');
    Log(L"chord V sent mods=%x tick=%u", (int)g_modBits, GetTickCount());
    SetTimer(g_hwnd, TID_RESTORE, 3000, NULL);   // запасной срок, если приложение так и не запросило текст
}
static void OnRestoreTimer(void) {
    KillTimer(g_hwnd, TID_RESTORE);
    if (!g_psPending) return;
    g_psPending = FALSE;
    Log(L"RESTORE seq=%u own=%u tick=%u", GetClipboardSequenceNumber(), g_ownSeq, GetTickCount());
    if (GetClipboardSequenceNumber() == g_ownSeq) { SnapRestore(&g_ps); g_ignoreSeq = GetClipboardSequenceNumber(); }
    else SnapFree(&g_ps);
}

/* ---------- slots & history ---------- */
static void BufPath(int n, wchar_t *out) { wchar_t nm[8]; wsprintfW(nm, L"%d.txt", n); MemPath(out, nm); }
// Файл списка: записи "@<байт>\n<текст UTF-8>\n" подряд.
static void PackItems(BB *b, wchar_t **it, int n) {
    for (int i = 0; i < n; i++) {
        int l; char *u = ToUtf8(it[i], &l);
        char hd[24]; int hl = wsprintfA(hd, "@%d\n", l);
        BBAdd(b, hd, hl); BBAdd(b, u, l); BBAdd(b, "\n", 1);
        Free(u);
    }
}
typedef void (*ItemCb)(wchar_t *t, void *ctx);
static void UnpackItems(BYTE *raw, DWORD sz, ItemCb cb, void *ctx) {
    DWORD i = 0;
    while (i < sz) {
        if (raw[i] != '@') { i++; continue; }
        i++; DWORD n = 0;
        while (i < sz && raw[i] >= '0' && raw[i] <= '9') { n = n * 10 + (raw[i] - '0'); i++; }
        while (i < sz && raw[i] != '\n') i++;
        i++;
        if (i + n > sz) break;
        cb(FromUtf8((char *)raw + i, (int)n), ctx);
        i += n;
    }
}

static void BufSave(int n) {
    wchar_t p[MAX_PATH]; BufPath(n, p);
    BB b = {0}; PackItems(&b, g_buf[n], g_bufN[n]);
    if (b.n) WriteAtomic(p, b.p, b.n); else DeleteFileW(p);
    Free(b.p);
}
static void BufLoadCb(wchar_t *t, void *ctx) {
    int n = (int)(INT_PTR)ctx;
    if (g_bufN[n] < 10) g_buf[n][g_bufN[n]++] = t; else Free(t);
}
static void BuffersLoad(void) {
    for (int n = 1; n <= 9; n++) {
        wchar_t p[MAX_PATH]; BufPath(n, p);
        DWORD sz; BYTE *raw = ReadAll(p, &sz);
        if (!raw) continue;
        if (sz && raw[0] != '@') BufLoadCb(FromUtf8((char *)raw, sz), (void *)(INT_PTR)n);   // старый формат: один текст
        else UnpackItems(raw, sz, BufLoadCb, (void *)(INT_PTR)n);
        Free(raw);
    }
}
// Новая запись наверх (владение переходит буферу); повтор поднимается наверх, лишнее снизу вытесняется.
// Номер записи после того, как список мог измениться: та же запись (указатель и текст), иначе первая с тем же текстом, иначе -1.
static int ItemFind(wchar_t **a, int n, const wchar_t *p, const wchar_t *t) {
    for (int i = 0; i < n; i++) if (a[i] == p && !lstrcmpW(a[i], t)) return i;
    for (int i = 0; i < n; i++) if (!lstrcmpW(a[i], t)) return i;
    return -1;
}
static void BufRemove(int n, int i) {
    wchar_t **b = g_buf[n];
    Free(b[i]);
    memmove(b + i, b + i + 1, (g_bufN[n] - i - 1) * sizeof(wchar_t *));
    b[--g_bufN[n]] = NULL;
    BufSave(n);
}
static void BufMove(int n, int i, int d) {
    int j = i + d;
    if (j < 0 || j >= g_bufN[n]) return;
    wchar_t *x = g_buf[n][i]; g_buf[n][i] = g_buf[n][j]; g_buf[n][j] = x;
    BufSave(n);
}

static void HistSave(void) {
    BB b = {0}; PackItems(&b, g_hist, g_nhist);
    wchar_t p[MAX_PATH]; MemPath(p, L"history.txt");
    if (b.n) WriteAtomic(p, b.p, b.n); else DeleteFileW(p);
    Free(b.p);
}
static void HistPush(wchar_t *t, void * = NULL) {
    if (g_nhist >= g_histCap) { g_histCap = g_histCap ? g_histCap * 2 : 64; g_hist = (wchar_t **)Realloc(g_hist, g_histCap * sizeof(wchar_t *)); }
    g_hist[g_nhist++] = t;
}
static void HistLoad(void) {
    wchar_t p[MAX_PATH]; MemPath(p, L"history.txt");
    DWORD sz; BYTE *raw = ReadAll(p, &sz);
    if (!raw) return;
    UnpackItems(raw, sz, HistPush, NULL);
    Free(raw);
    while (g_nhist > g_histMax) Free(g_hist[--g_nhist]);
}
static void HistRemove(int i) {
    Free(g_hist[i]);
    memmove(g_hist + i, g_hist + i + 1, (g_nhist - i - 1) * sizeof(wchar_t *));
    g_nhist--;
}
static void HistAdd(wchar_t *t) {
    BOOL blank = TRUE; int len = lstrlenW(t);
    for (int i = 0; i < len; i++) if (t[i] > L' ') { blank = FALSE; break; }
    if (blank || len > 200000) { Free(t); return; }
    for (int i = 0; i < g_nhist; i++) {
        if (!lstrcmpW(g_hist[i], t)) {
            if (i == 0) { Free(t); return; }
            wchar_t *x = g_hist[i]; memmove(g_hist + 1, g_hist, i * sizeof(wchar_t *)); g_hist[0] = x;
            Free(t); HistSave(); return;
        }
    }
    HistPush(t);
    memmove(g_hist + 1, g_hist, (g_nhist - 1) * sizeof(wchar_t *)); g_hist[0] = t;
    while (g_nhist > g_histMax) Free(g_hist[--g_nhist]);
    HistSave();
}
static void OnClip(void) {
    if (!g_histOn || g_psPending) return;
    DWORD seq = GetClipboardSequenceNumber();
    if ((LONG)(seq - g_ignoreSeq) <= 0) return;
    if (!ClipOpen()) return;
    BOOL skip = IsClipboardFormatAvailable(g_fExclude) || IsClipboardFormatAvailable(g_fIgnore);
    if (!skip && IsClipboardFormatAvailable(g_fCanHist)) {
        HANDLE h = GetClipboardData(g_fCanHist);
        if (h && GlobalSize(h) >= 4) { DWORD *p = (DWORD *)GlobalLock(h); if (p) { if (*p == 0) skip = TRUE; GlobalUnlock(h); } }
    }
    wchar_t *t = NULL;
    if (!skip) {
        HANDLE h = GetClipboardData(CF_UNICODETEXT);
        if (h) { const wchar_t *p = (const wchar_t *)GlobalLock(h); if (p) { t = Dup(p); GlobalUnlock(h); } }
    }
    CloseClipboard();
    if (t) HistAdd(t);
}
static void SetHistory(BOOL on) {
    g_histOn = on;
    if (on) AddClipboardFormatListener(g_hwnd); else RemoveClipboardFormatListener(g_hwnd);
    IniSet(L"General", L"HistoryEnabled", on ? L"1" : L"0");
}

/* ---------- popup ---------- */
struct Pal { COLORREF bg, hdr, fg, dim, sel, acc, bd; };
static const Pal kDark = {RGB(32, 32, 32), RGB(40, 40, 40), RGB(230, 230, 230), RGB(140, 140, 140), RGB(38, 79, 120), RGB(90, 170, 250), RGB(85, 85, 85)};
static const Pal kLight = {RGB(250, 250, 250), RGB(240, 240, 240), RGB(28, 28, 28), RGB(125, 125, 125), RGB(204, 228, 247), RGB(0, 95, 184), RGB(170, 170, 170)};
// вкладки: 0..8 - буферы 1..9, дальше по одной на каждый режим после PM_BUF (история, запуск, скрипты, записи)
#define NBUFTABS 9
#define NTABS (NBUFTABS + PM_COUNT - 1)
static const int kModeTab[PM_COUNT] = {0, L_TAB_HIST, L_TAB_LAUNCH, L_TAB_SCR, L_TAB_REC};   // имя вкладки режима
static int TabOf(int mode, int buf) { return mode == PM_BUF ? buf - 1 : NBUFTABS - 1 + mode; }
static int ModeOfTab(int i) { return i < NBUFTABS ? PM_BUF : i - (NBUFTABS - 1); }
static BOOL TabHidden(int i) { return ModeOfTab(i) == PM_HIST && !g_histOn; }

static Row *g_rows; static int g_nrows;
static wchar_t **g_scrNames; static int g_nscr;      // файлы вкладки "Скрипты" (ref строки - индекс сюда)
static int *g_vis, g_nvis, g_sel, g_top, g_pmode;
static wchar_t g_filt[64]; static int g_nfilt;
static int g_dpi = 96, g_pw, g_ph, g_rh, g_hh, g_prh, g_pad;
static HFONT g_fnt, g_fntB;
static BOOL g_dark;
static RECT g_tabRc[NTABS];
static int g_vr = 10, g_ih, g_imgHot = -1; static RECT g_imgRc[10];      // полоса миниатюр картинок внизу окна буфера

static int Sc(int v) { return MulDiv(v, g_dpi, 96); }

static wchar_t *Collapse(const wchar_t *s) {
    int n = lstrlenW(s);
    wchar_t *o = (wchar_t *)Alloc((n + 1) * sizeof(wchar_t));
    int j = 0; BOOL sp = TRUE;
    for (int i = 0; i < n && j < 300; i++) {
        wchar_t c = s[i];
        if (c == L'\r' || c == L'\n' || c == L'\t' || c == L' ') { if (!sp) { o[j++] = L' '; sp = TRUE; } }
        else { o[j++] = c; sp = FALSE; }
    }
    while (j && o[j - 1] == L' ') j--;
    o[j] = 0; return o;
}
static void FreeRows(void) {
    for (int i = 0; i < g_nrows; i++) { Free(g_rows[i].label); Free(g_rows[i].title); Free(g_rows[i].text); Free(g_rows[i].hk); Free(g_rows[i].dir); }
    Free(g_rows); Free(g_vis);
    for (int i = 0; i < g_nscr; i++) Free(g_scrNames[i]);
    Free(g_scrNames); g_scrNames = NULL; g_nscr = 0;
    g_rows = NULL; g_vis = NULL; g_nrows = g_nvis = 0;
}
static void Refilter(void) {
    g_nvis = 0;
    for (int i = 0; i < g_nrows; i++)
        if (!g_nfilt || ContainsI(g_rows[i].title, g_filt) || ContainsI(g_rows[i].text, g_filt)) g_vis[g_nvis++] = i;
    if (g_sel >= g_nvis) g_sel = g_nvis - 1;
    if (g_sel < 0) g_sel = 0;
    if (g_top > g_sel) g_top = g_sel;
    if (g_top < 0) g_top = 0;
}
// имя скрипта: первая строка-комментарий (не shebang и не "coding"), иначе имя файла
static BOOL EndsI(const wchar_t *s, const wchar_t *x) { int a = lstrlenW(s), b = lstrlenW(x); return a >= b && !lstrcmpiW(s + a - b, x); }
static BOOL IsScriptSource(const wchar_t *s) { return EndsI(s, L".py") || EndsI(s, L".pyw") || EndsI(s, L".ps1") || EndsI(s, L".dpy"); }
static BOOL IsScriptLauncher(const wchar_t *s) { return EndsI(s, L".bat") || EndsI(s, L".cmd") || EndsI(s, L".vbs"); }
static BOOL IsMenuScript(const wchar_t *s) { return IsScriptSource(s) || IsScriptLauncher(s); }
static BOOL FindSibling(const wchar_t *path, const wchar_t **ext, int count, wchar_t *out) {
    wchar_t base[MAX_PATH]; lstrcpynW(base, path, MAX_PATH);
    wchar_t *name = base;
    for (wchar_t *p = base; *p; p++) if (*p == L'\\' || *p == L'/') name = p + 1;
    wchar_t *dot = NULL; for (wchar_t *p = name; *p; p++) if (*p == L'.') dot = p;
    if (!dot) return FALSE;
    *dot = 0;
    for (int i = 0; i < count; i++) {
        lstrcpynW(out, base, MAX_PATH);
        Cat(out, MAX_PATH, ext[i]);
        DWORD attr = GetFileAttributesW(out);
        if (attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY)) return TRUE;
    }
    return FALSE;
}
static BOOL FindPairedLauncher(const wchar_t *path, wchar_t *out) {
    static const wchar_t *ext[] = {L".bat", L".cmd", L".vbs"};
    return IsScriptSource(path) && FindSibling(path, ext, 3, out);
}
static BOOL FindTitleSource(const wchar_t *path, wchar_t *out) {
    static const wchar_t *ext[] = {L".ps1", L".py", L".pyw", L".dpy"};
    lstrcpynW(out, path, MAX_PATH);
    return IsScriptLauncher(path) && FindSibling(path, ext, 4, out);
}
static void ScrName(const wchar_t *t, wchar_t *out, int cap, BOOL bat, BOOL vbs = FALSE) {      // bat: REM/::, vbs: апостроф-комментарий
    out[0] = 0;
    if (*t == 0xFEFF) t++;
    for (int ln = 0; ln < 4 && *t; ln++) {
        const wchar_t *e = t; while (*e && *e != L'\n') e++;
        const wchar_t *s = t; while (s < e && (*s == L' ' || *s == L'\t' || *s == L'\r')) s++;
        t = *e ? e + 1 : e;
        if (s >= e) continue;
        if (vbs) {
            if (*s != L'\'') return;
            s++;
        } else if (bat) {
            if (e - s >= 5 && (s[0] == L'@') && (s[1] | 32) == L'e' && (s[2] | 32) == L'c') continue;
            if (e - s >= 2 && s[0] == L':' && s[1] == L':') s += 2;
            else if (e - s >= 4 && (s[0] | 32) == L'r' && (s[1] | 32) == L'e' && (s[2] | 32) == L'm' && s[3] == L' ') s += 4;
            else return;
        } else {
            if (e - s >= 3 && (s[0] == L'"' || s[0] == L'\'') && s[1] == s[0] && s[2] == s[0]) {     // docstring модуля: первая фраза как имя
                s += 3;
                while (s < e && (*s == L' ' || *s == L'\t')) s++;
                if (s >= e) continue;                                             // """ на отдельной строке - текст на следующей
                const wchar_t *x = s; while (x + 1 < e && !(x[0] == L'.' && x[1] == L' ')) x++;
                if (x + 1 >= e) x = e;
                while (x > s && (x[-1] == L'\r' || x[-1] == L' ' || x[-1] == L'.' || x[-1] == L'"' || x[-1] == L'\'')) x--;
                int n = (int)(x - s); if (n <= 0) continue;
                if (n >= cap) n = cap - 1;
                memcpy(out, s, n * sizeof(wchar_t)); out[n] = 0;
                return;
            }
            if (*s != L'#') return;
            s++;
            if (s < e && *s == L'!') continue;
        }
        while (s < e && (*s == L' ' || *s == L'\t')) s++;
        const wchar_t *x = e; while (x > s && (x[-1] == L'\r' || x[-1] == L' ' || x[-1] == L'\t')) x--;
        int n = (int)(x - s); if (n <= 0) continue;
        if (n >= cap) n = cap - 1;
        memcpy(out, s, n * sizeof(wchar_t)); out[n] = 0;
        if (ContainsI(out, L"coding:") || ContainsI(out, L"coding=")) { out[0] = 0; continue; }
        return;
    }
}
static wchar_t **ScrList(int *cnt, const wchar_t *dir, int npat) {                   // скрипты и управляющие *.bat/*.cmd/*.vbs; парный скрипт показывается через управляющий файл
    static const wchar_t *kPat[6] = {L"*.py", L"*.bat", L"*.ps1", L"*.dpy", L"*.vbs", L"*.cmd"};
    wchar_t **a = NULL; int n = 0;
    for (int k = 0; k < npat; k++) {
        wchar_t pat[MAX_PATH]; lstrcpynW(pat, dir, MAX_PATH); Cat(pat, MAX_PATH, kPat[k]);
        WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW(pat, &fd);
        if (h == INVALID_HANDLE_VALUE) continue;
        do {
            if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || n >= 200) continue;
            int l = lstrlenW(fd.cFileName); if (k > 0 && l > 4 && fd.cFileName[l - 4] != L'.') continue;      // короткое имя 8.3 может зацепить лишнее (*.ps1 -> .ps1x)
            a = (wchar_t **)Realloc(a, (n + 1) * sizeof(wchar_t *)); a[n++] = Dup(fd.cFileName);
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    for (int i = 0; i < n;) {
        if (IsScriptSource(a[i])) {
            wchar_t path[MAX_PATH], launcher[MAX_PATH];
            lstrcpynW(path, dir, MAX_PATH); Cat(path, MAX_PATH, a[i]);
            if (FindPairedLauncher(path, launcher)) {
                Free(a[i]); memmove(a + i, a + i + 1, (n - i - 1) * sizeof(wchar_t *)); n--; continue;
            }
        }
        i++;
    }
    for (int i = 1; i < n; i++) {                                                     // вставками: tmp.py - в начало, остальные по имени
        wchar_t *x = a[i]; BOOL xt = !lstrcmpiW(x, L"tmp.py"); int j = i - 1;
        while (j >= 0 && (xt ? lstrcmpiW(a[j], L"tmp.py") != 0 : (lstrcmpiW(a[j], L"tmp.py") != 0 && lstrcmpiW(a[j], x) > 0))) { a[j + 1] = a[j]; j--; }
        a[j + 1] = x;
    }
    *cnt = n; return a;
}
static wchar_t **RunList(int *cnt) {                                                  // файлы папки runs (любые, кроме скрытых и служебных), по алфавиту
    wchar_t pat[MAX_PATH]; lstrcpynW(pat, g_runDir, MAX_PATH); Cat(pat, MAX_PATH, L"*");
    wchar_t **a = NULL; int n = 0;
    WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW(pat, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if ((fd.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM)) || n >= 200) continue;
            if (!lstrcmpiW(fd.cFileName, L"desktop.ini") || !lstrcmpiW(fd.cFileName, L"thumbs.db")) continue;
            a = (wchar_t **)Realloc(a, (n + 1) * sizeof(wchar_t *)); a[n++] = Dup(fd.cFileName);
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    for (int i = 1; i < n; i++) { wchar_t *x = a[i]; int j = i - 1; while (j >= 0 && lstrcmpiW(a[j], x) > 0) { a[j + 1] = a[j]; j--; } a[j + 1] = x; }
    *cnt = n; return a;
}
static BOOL IsScriptCmd(const wchar_t *s) {                                          // команда запускает py / python / powershell
    while (*s == L' ' || *s == L'"') s++;
    const wchar_t *e = s; while (*e && *e != L' ' && *e != L'"') e++;
    const wchar_t *b = s; for (const wchar_t *q = s; q < e; q++) if (*q == L'\\' || *q == L'/') b = q + 1;
    wchar_t nm[24]; int l = (int)(e - b); if (l > 23) return FALSE;
    memcpy(nm, b, l * sizeof(wchar_t)); nm[l] = 0;
    if (l > 4 && !lstrcmpiW(nm + l - 4, L".exe")) nm[l - 4] = 0;
    static const wchar_t *K[] = {L"py", L"pyw", L"python", L"pythonw", L"python3", L"powershell", L"pwsh"};
    for (int i = 0; i < (int)(sizeof K / sizeof K[0]); i++) if (!lstrcmpiW(nm, K[i])) return TRUE;
    return FALSE;
}
static BOOL FindTarget(const wchar_t *cmd, const wchar_t *dir, BOOL script, wchar_t *out);
static int BindRows(BOOL scripts, Row *out, int max) {                               // хоткеи ini run/admin/py -> строки (скрипты: py, run py|python|powershell; остальное - запуск)
    int n = 0;
    if (scripts) for (int i = 0; i < g_nscrIni && n < max; i++) {                      // секция [Scripts]: первыми, в порядке ini; название из ini важнее, чем строка в самом скрипте
        const ScrEnt *e = &g_scrIni[i];
        Row *r = &out[n++]; memset(r, 0, sizeof *r);
        r->act = A_PY; r->ref = -1; r->label = Dup(L""); r->hk = Dup(e->hk); r->text = Dup(e->arg); r->dir = e->dir ? Dup(e->dir) : NULL;
        wchar_t sp[MAX_PATH], nm[100]; nm[0] = 0;
        if (e->title) lstrcpynW(nm, e->title, 100);
        else if (FindTarget(e->arg, NULL, FALSE, sp) && IsMenuScript(sp)) {
            wchar_t titlePath[MAX_PATH]; FindTitleSource(sp, titlePath);
            DWORD sz = 0; BYTE *raw = ReadAll(titlePath, &sz);
            if (raw) { if (sz > 6000) sz = 6000; wchar_t *txt = FromUtf8((char *)raw, sz); ScrName(txt, nm, 100, EndsI(titlePath, L".bat") || EndsI(titlePath, L".cmd"), EndsI(titlePath, L".vbs")); Free(txt); Free(raw); }
        }
        r->title = Dup(nm[0] ? nm : e->arg);
    }
    AcquireSRWLockShared(&g_bindLock);
    for (int i = 0; i < g_nbind && n < max; i++) {
        const Bind *b = &g_bind[i];
        if ((b->act != A_RUN && b->act != A_ADMIN && b->act != A_PY) || !b->arg || !*b->arg || b->lau) continue;
        if (scripts != (b->act == A_PY || IsScriptCmd(b->arg))) continue;
        Row *r = &out[n++]; memset(r, 0, sizeof *r);
        wchar_t hk[48]; HkName(b->mods, b->key, hk);
        r->act = b->act; r->ref = -1; r->label = Dup(L""); r->hk = Dup(hk); r->text = Dup(b->arg); r->dir = b->dir ? Dup(b->dir) : NULL;
        r->title = Dup(b->act == A_ADMIN ? L"admin " : L""); { int l = lstrlenW(r->title); wchar_t *t = (wchar_t *)Alloc((l + lstrlenW(b->arg) + 1) * sizeof(wchar_t)); lstrcpyW(t, r->title); lstrcatW(t, b->arg); Free(r->title); r->title = t; }
        wchar_t sp[MAX_PATH];                                                         // скрипт: заголовок - из первой строки-комментария файла, как у файлов папки scripts
        if (scripts && FindTarget(b->arg, b->act == A_PY ? NULL : b->dir, b->act != A_PY && IsScriptCmd(b->arg), sp) && IsMenuScript(sp)) {
            wchar_t titlePath[MAX_PATH]; FindTitleSource(sp, titlePath);
            DWORD sz = 0; BYTE *raw = ReadAll(titlePath, &sz);
            if (raw) {
                if (sz > 6000) sz = 6000;
                wchar_t *txt = FromUtf8((char *)raw, sz); wchar_t nm[100];
                ScrName(txt, nm, 100, EndsI(titlePath, L".bat") || EndsI(titlePath, L".cmd"), EndsI(titlePath, L".vbs"));
                if (nm[0]) { Free(r->title); r->title = Dup(b->act == A_ADMIN ? L"admin " : L""); wchar_t *t = (wchar_t *)Alloc((lstrlenW(r->title) + lstrlenW(nm) + 1) * sizeof(wchar_t)); lstrcpyW(t, r->title); lstrcatW(t, nm); Free(r->title); r->title = t; }
                Free(txt); Free(raw);
            }
        }
    }
    ReleaseSRWLockShared(&g_bindLock);
    return n;
}
static void SplitCmd(wchar_t *s, wchar_t **file, wchar_t **par);
static const wchar_t *SkipNotify(const wchar_t *s) {                                    // слово notify перед скриптом .dpy
    while (*s == L' ') s++;
    if (lstrlenW(s) > 7 && CompareStringOrdinal(s, 6, L"notify", 6, TRUE) == CSTR_EQUAL && s[6] == L' ') { s += 7; while (*s == L' ') s++; }
    return s;
}
static wchar_t *CmdKey(const wchar_t *cmd0, const wchar_t *dir, BOOL script) {         // ключ для поиска дублей: полный путь запускаемого файла + аргументы, в нижнем регистре
    const wchar_t *cmd = SkipNotify(cmd0);
    wchar_t *s = Dup(cmd), *file, *par; SplitCmd(s, &file, &par);
    wchar_t *args = par;
    if (script) { wchar_t *q = par; while (*q) { wchar_t *f2, *p2; SplitCmd(q, &f2, &p2); if (*f2 && *f2 != L'-') { args = p2; break; } q = p2; } }
    wchar_t path[MAX_PATH]; path[0] = 0;
    if (!FindTarget(cmd, dir, script, path)) ExpandEnvironmentStringsW(file, path, MAX_PATH);
    wchar_t *k = (wchar_t *)Alloc((lstrlenW(path) + lstrlenW(args) + 2) * sizeof(wchar_t));
    lstrcpyW(k, path); lstrcatW(k, L"|"); lstrcatW(k, args);
    int l = lstrlenW(k); while (l > 0 && k[l - 1] == L' ') k[--l] = 0;
    CharLowerW(k); Free(s); return k;
}
static void DedupRows(void) {                                                         // убираем повторы: остаётся первая строка (ini и хоткеи идут раньше файлов папок)
    if (g_pmode != PM_LAUNCH && g_pmode != PM_SCRIPTS) return;
    wchar_t **keys = (wchar_t **)Alloc(sizeof(wchar_t *) * (g_nrows ? g_nrows : 1)); int m = 0;
    for (int i = 0; i < g_nrows; i++) {
        Row *r = &g_rows[i]; wchar_t *k;
        if (r->act) k = CmdKey(r->text, r->act == A_PY ? NULL : r->dir, r->act != A_PY && IsScriptCmd(r->text));
        else if (g_pmode == PM_SCRIPTS || r->ref >= g_nlaunch) {
            wchar_t p[MAX_PATH]; if (g_pmode == PM_SCRIPTS) { lstrcpynW(p, g_pyDir, MAX_PATH); Cat(p, MAX_PATH, g_scrNames[r->ref]); } else lstrcpynW(p, r->text, MAX_PATH);
            k = (wchar_t *)Alloc((lstrlenW(p) + 2) * sizeof(wchar_t)); lstrcpyW(k, p); lstrcatW(k, L"|"); CharLowerW(k);
        } else {
            Bind b; memset(&b, 0, sizeof b);
            if (ParseAction(r->text, &b) && b.arg) k = CmdKey(b.arg, b.dir, FALSE); else k = Dup(r->text);
            Free(b.arg); Free(b.dir);
        }
        BOOL dup = FALSE; for (int j = 0; j < m && !dup; j++) dup = !lstrcmpW(keys[j], k);
        if (dup) { Free(k); Free(r->label); Free(r->title); Free(r->text); Free(r->hk); Free(r->dir); continue; }
        keys[m] = k; g_rows[m] = *r; m++;
    }
    for (int j = 0; j < m; j++) Free(keys[j]);
    Free(keys); g_nrows = m;
    if (g_pmode == PM_SCRIPTS) {                                                      // метки T/1-9/0 заново: после удаления повторов в нумерации не должно быть дыр
        int k = 0;
        for (int i = 0; i < g_nrows; i++) {
            Row *r = &g_rows[i]; if (r->act) continue;
            BOOL tmp = !lstrcmpiW(g_scrNames[r->ref], L"tmp.py");
            wchar_t lb[2] = {(wchar_t)(tmp ? L'T' : k < 9 ? L'1' + k : k == 9 ? L'0' : 0), 0}; if (!tmp) k++;
            Free(r->label); r->label = Dup(lb);
        }
    }
}
static void ScrRow(Row *r, const wchar_t *file, const wchar_t *label, const wchar_t *dir) {
    wchar_t path[MAX_PATH]; lstrcpynW(path, dir, MAX_PATH); Cat(path, MAX_PATH, file);
    wchar_t titlePath[MAX_PATH]; FindTitleSource(path, titlePath);
    DWORD sz = 0; BYTE *raw = ReadAll(titlePath, &sz);
    if (sz > 6000) sz = 6000;
    wchar_t *txt = raw ? FromUtf8((char *)raw, sz) : Dup(L"");
    Free(raw);
    wchar_t nm[100]; ScrName(txt, nm, 100, EndsI(titlePath, L".bat") || EndsI(titlePath, L".cmd"), EndsI(titlePath, L".vbs"));
    r->label = Dup(label); r->title = Dup(nm[0] ? nm : file); r->text = txt;
}
/* ---------- быстрый запуск ([QuickRun]) ---------- */
static void QrNorm(const wchar_t *s, wchar_t *o, int n) {                             // для сравнения: без кавычек и крайних пробелов, без регистра
    int m = 0; while (*s == L' ') s++;
    for (; *s && m < n - 1; s++) if (*s != L'"') o[m++] = *s;
    while (m > 0 && o[m - 1] == L' ') m--;
    o[m] = 0; CharLowerW(o);
}
static wchar_t *RowLit(const Row *r) {                                                // команда строки из хоткея ini (так записывали раньше; нужна для поиска старых строк)
    Buf b = {0};
    BufAdd(&b, r->act == A_ADMIN ? L"admin " : r->act == A_PY ? L"py " : L"run "); BufAdd(&b, r->text);
    if (r->dir && *r->dir) { BufAdd(&b, L" @ "); BufAdd(&b, r->dir); }
    return b.p;
}
static wchar_t *RowSpec(const Row *r) {                                               // значение строки для [QuickRun] (NULL - добавить нельзя): ссылка на пункт списка, а у строк из хоткеев ini - сама команда
    Buf b = {0};
    if (r->act) {
        if (r->act == A_PY) for (int i = 0; i < g_nscrIni; i++) {                     // строка секции [Scripts]: ссылка на неё по названию (или по хоткею, если названия нет)
            const ScrEnt *e = &g_scrIni[i]; const wchar_t *ed = e->dir ? e->dir : L"", *rd = r->dir ? r->dir : L"";
            const wchar_t *nm = e->title && *e->title ? e->title : e->hk;
            if (*nm && !lstrcmpiW(e->arg, r->text) && !lstrcmpiW(ed, rd)) { BufAdd(&b, L"scripts:"); BufAdd(&b, nm); return b.p; }
        }
        if (r->hk && *r->hk) { BufAdd(&b, L"hotkey:"); BufAdd(&b, r->hk); return b.p; }      // хоткей из [Hotkeys]: ссылка на него
        return RowLit(r);
    }
    else if (g_pmode == PM_LAUNCH) {
        if (r->ref < g_nlaunch) { BufAdd(&b, L"launcher:"); BufAdd(&b, g_launch[r->ref].k); }        // ссылка на строку [Launcher] по названию
        else { const wchar_t *fn = r->text, *q = fn; for (; *q; q++) if (*q == L'\\') fn = q + 1; BufAdd(&b, L"run:"); BufAdd(&b, fn); }   // файл папки runs
    }
    else if (g_pmode == PM_SCRIPTS) { BufAdd(&b, L"script:"); BufAdd(&b, g_scrNames[r->ref]); }
    else if (g_pmode == PM_RECORDS) { BufAdd(&b, L"record:"); BufAdd(&b, g_scrNames[r->ref]); }
    else return NULL;
    return b.p;
}
static int QrFind(const wchar_t *spec) {
    wchar_t a[400], c[400]; QrNorm(spec, a, 400);
    for (int i = 0; i < g_nqr; i++) {
        UINT m, k; QrNorm(LauncherSplit(g_qr[i].v, &m, &k), c, 400);
        if (!lstrcmpW(a, c)) return i;
    }
    return -1;
}
static int QrFindRow(const Row *r) {                                                  // номер строки [QuickRun] для строки списка или -1
    wchar_t *sp = RowSpec(r); int i = sp ? QrFind(sp) : -1; Free(sp);
    if (i < 0 && r->act) { sp = RowLit(r); i = sp ? QrFind(sp) : -1; Free(sp); }
    return i;
}
static void BuildRows(void) {
    FreeRows();
    wchar_t **sf = NULL; int ns = 0;
    if (g_pmode == PM_SCRIPTS) { sf = ScrList(&ns, g_pyDir, 6); g_scrNames = sf; g_nscr = ns; }
    else if (g_pmode == PM_RECORDS) { sf = ScrList(&ns, g_recDir, 1); g_scrNames = sf; g_nscr = ns; }
    wchar_t **rf = NULL; int nr = 0;
    if (g_pmode == PM_LAUNCH) rf = RunList(&nr);                                       // запуск: строки из ini, затем файлы папки runs
    Row br[64]; int nb = (g_pmode == PM_LAUNCH || g_pmode == PM_SCRIPTS) ? BindRows(g_pmode == PM_SCRIPTS, br, 64) : 0;     // сначала программы из хоткеев ini
    int n = g_pmode == PM_BUF ? g_bufN[g_curBuf] : g_pmode == PM_HIST ? g_nhist : (g_pmode == PM_SCRIPTS || g_pmode == PM_RECORDS) ? nb + ns : nb + g_nlaunch + nr;
    g_rows = (Row *)Alloc(sizeof(Row) * (n ? n : 1)); g_vis = (int *)Alloc(sizeof(int) * (n ? n : 1));
    for (int i = 0; i < n; i++) {
        Row *r = &g_rows[i];
        if (i < nb) { *r = br[i]; continue; }
        int i0 = i; i -= nb;                                                          // дальше i - индекс внутри обычного списка
        r->ref = i;
        if (g_pmode == PM_BUF) {
            wchar_t l[2] = {(wchar_t)(i < 9 ? L'1' + i : L'0'), 0};
            r->label = Dup(l); r->text = Dup(g_buf[g_curBuf][i]); r->title = Collapse(r->text);
        } else if (g_pmode == PM_HIST) {
            r->label = Dup(L""); r->text = Dup(g_hist[i]); r->title = Collapse(r->text);
        } else if (g_pmode == PM_SCRIPTS || g_pmode == PM_RECORDS) {
            BOOL tmp = !lstrcmpiW(sf[i], L"tmp.py"); int k = i - (ns && !lstrcmpiW(sf[0], L"tmp.py") ? 1 : 0);
            wchar_t lb[2] = {(wchar_t)(tmp ? L'T' : k < 9 ? L'1' + k : k == 9 ? L'0' : 0), 0};     // T - tmp.py, остальные по цифрам 1-9,0
            ScrRow(r, sf[i], lb, g_pmode == PM_RECORDS ? g_recDir : g_pyDir);
        } else if (i < g_nlaunch) {
            UINT lm, lk; const wchar_t *lc = LauncherSplit(g_launch[i].v, &lm, &lk);
            r->label = Dup(L""); r->title = Dup(g_launch[i].k); r->text = Dup(lc);
            if (lk) { wchar_t hk[48]; HkName(lm, lk, hk); r->hk = Dup(hk); }
        } else {
            const wchar_t *fn = rf[i - g_nlaunch]; r->label = Dup(L"");
            r->title = Dup(fn); { int l = lstrlenW(r->title); if (EndsI(r->title, L".lnk") || EndsI(r->title, L".exe")) r->title[l - 4] = 0; }
            wchar_t path[MAX_PATH]; lstrcpynW(path, g_runDir, MAX_PATH); Cat(path, MAX_PATH, fn); r->text = Dup(path);
        }
        i = i0;
    }
    for (int i = 0; i < nr; i++) Free(rf[i]);
    Free(rf);
    g_nrows = n;
    DedupRows();
    for (int i = 0; i < g_nrows; i++) g_rows[i].fav = QrFindRow(&g_rows[i]) >= 0;     // звёздочка у пунктов из [QuickRun]
    Refilter();
}

static void PopupPaint(HWND h) {
    PAINTSTRUCT ps; HDC wdc = BeginPaint(h, &ps);
    RECT cr; GetClientRect(h, &cr);
    int W = cr.right, H = cr.bottom;
    HDC dc = CreateCompatibleDC(wdc);
    HBITMAP bmp = CreateCompatibleBitmap(wdc, W, H);
    HGDIOBJ ob = SelectObject(dc, bmp);
    const Pal &P = g_dark ? kDark : kLight;
    HBRUSH bg = CreateSolidBrush(P.bg), hb = CreateSolidBrush(P.hdr), sb = CreateSolidBrush(P.sel), bd = CreateSolidBrush(P.bd);
    FillRect(dc, &cr, bg);
    SetBkMode(dc, TRANSPARENT);
    SelectObject(dc, g_fnt);
    // header: поле поиска слева, вкладки справа
    RECT hr = {1, 1, W - 1, g_hh}; FillRect(dc, &hr, hb);
    int right = W - g_pad;
    for (int i = NTABS - 1; i >= 0; i--) {
        SetRectEmpty(&g_tabRc[i]);
        if (TabHidden(i)) continue;
        BOOL cur = i == TabOf(g_pmode, g_curBuf);
        wchar_t dg[2] = {(wchar_t)(L'1' + i), 0};
        const wchar_t *tx = i < NBUFTABS ? dg : Tr(kModeTab[ModeOfTab(i)]);
        SelectObject(dc, cur ? g_fntB : g_fnt);
        SIZE sz; GetTextExtentPoint32W(dc, tx, lstrlenW(tx), &sz);
        int tw = i < NBUFTABS ? Sc(24) : sz.cx + Sc(16);
        RECT tr = {right - tw, Sc(6), right, g_hh - Sc(6)};
        g_tabRc[i] = tr;
        if (cur) FillRect(dc, &tr, sb);
        SetTextColor(dc, cur ? P.fg : (i < 9 ? (g_bufN[i + 1] ? P.acc : P.dim) : P.dim));
        DrawTextW(dc, tx, -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        right -= tw + Sc(i < 9 ? 2 : 6);
    }
    SelectObject(dc, g_fnt);
    RECT fr = {g_pad, 0, right - Sc(8), g_hh};
    if (g_nfilt) { SetTextColor(dc, P.fg); DrawTextW(dc, g_filt, g_nfilt, &fr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS); }
    else { SetTextColor(dc, P.dim); DrawTextW(dc, Tr(L_SEARCH), -1, &fr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS); }
    // rows
    int y0 = g_hh, lw = g_pmode == PM_BUF || g_pmode == PM_SCRIPTS || g_pmode == PM_RECORDS ? Sc(28) : 0;
    for (int i = 0; i < VISROWS; i++) {
        int vi = g_top + i; if (vi >= g_nvis) break;
        Row *r = &g_rows[g_vis[vi]];
        RECT rr = {1, y0 + i * g_rh, W - 1, y0 + (i + 1) * g_rh};
        if (vi == g_sel) FillRect(dc, &rr, sb);
        if (lw) {
            RECT lr = rr; lr.left += g_pad; lr.right = lr.left + lw;
            SelectObject(dc, g_fntB); SetTextColor(dc, P.acc);
            DrawTextW(dc, r->label, -1, &lr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            SelectObject(dc, g_fnt);
        }
        RECT tr = rr; tr.left += g_pad + lw; tr.right -= g_pad + Sc(6);
        if (g_pmode == PM_LAUNCH || g_pmode == PM_SCRIPTS || g_pmode == PM_RECORDS) {      // колонка под звёздочку: пункт в быстром запуске
            if (r->fav) { RECT sr2 = {tr.left, rr.top, tr.left + Sc(16), rr.bottom}; SetTextColor(dc, P.acc); DrawTextW(dc, L"\u2605", 1, &sr2, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX); }
            tr.left += Sc(16);
        }
        if (r->hk && *r->hk) {
            SIZE hs; GetTextExtentPoint32W(dc, r->hk, lstrlenW(r->hk), &hs);
            RECT hr2 = tr; hr2.left = tr.right - hs.cx; SetTextColor(dc, P.dim);
            DrawTextW(dc, r->hk, -1, &hr2, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            tr.right -= hs.cx + Sc(14);
        }
        SetTextColor(dc, P.fg);
        DrawTextW(dc, r->title, -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    }
    if (g_nvis > VISROWS) {
        int ah = VISROWS * g_rh, bh = ah * VISROWS / g_nvis; if (bh < Sc(14)) bh = Sc(14);
        int by = y0 + (ah - bh) * g_top / (g_nvis - VISROWS);
        RECT sr = {W - Sc(5), by, W - 1, by + bh}; FillRect(dc, &sr, bd);
    }
    // preview
    int py = y0 + VISROWS * g_rh;
    RECT sep = {1, py, W - 1, py + 1}; FillRect(dc, &sep, bd);
    int H2 = H - (g_pmode == PM_BUF ? g_ih : 0);
    RECT pr = {g_pad, py + Sc(6), W - g_pad, H2 - Sc(22)};
    if (g_nvis > 0) {
        Row *r = &g_rows[g_vis[g_sel]];
        int tl = lstrlenW(r->text);
        wchar_t *tmp = DupN(r->text, tl > 1500 ? 1500 : tl);
        SetTextColor(dc, P.fg);
        DrawTextW(dc, tmp, -1, &pr, DT_LEFT | DT_TOP | DT_WORDBREAK | DT_NOPREFIX | DT_EXPANDTABS | DT_EDITCONTROL);
        Free(tmp);
        RECT ir = {g_pad, H2 - Sc(22), W - g_pad, H2 - Sc(3)};
        wchar_t info[128];
        if (g_pmode == PM_LAUNCH) lstrcpynW(info, Tr(L_INFO_LAUNCH), 128);
        else if (g_pmode == PM_SCRIPTS) lstrcpynW(info, Tr(L_INFO_SCR), 128);
        else if (g_pmode == PM_RECORDS) lstrcpynW(info, Tr(L_INFO_REC), 220);
        else if (g_pmode == PM_BUF) wsprintfW(info, Tr(L_INFO_BUF), tl);
        else wsprintfW(info, Tr(L_INFO_HIST), tl);
        SetTextColor(dc, P.dim);
        DrawTextW(dc, info, -1, &ir, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    } else {
        SetTextColor(dc, P.dim);
        wchar_t e[96];
        if (g_pmode == PM_BUF) wsprintfW(e, g_nfilt ? Tr(L_EMPTY_NF) : Tr(L_EMPTY_BUF), g_curBuf, g_curBuf);
        else lstrcpynW(e, g_nfilt ? Tr(L_EMPTY_NF) : g_pmode == PM_HIST ? Tr(L_EMPTY_HIST) : g_pmode == PM_SCRIPTS ? Tr(L_EMPTY_SCR) : g_pmode == PM_RECORDS ? Tr(L_EMPTY_REC) : Tr(L_EMPTY_NF), 96);
        DrawTextW(dc, e, -1, &pr, DT_LEFT | DT_TOP | DT_WORDBREAK | DT_NOPREFIX);
    }
    if (g_pmode == PM_BUF) {                                                              // миниатюры картинок: 10 в ряд
        int sy = H - g_ih; RECT sp = {1, sy, W - 1, sy + 1}; FillRect(dc, &sp, bd);
        int gap = Sc(4), cw = (W - 2 * g_pad - 9 * gap) / 10, ch = g_ih - Sc(12);
        HDC mdc = CreateCompatibleDC(dc); HBRUSH ab = CreateSolidBrush(P.acc);
        SetStretchBltMode(dc, HALFTONE); SetBrushOrgEx(dc, 0, 0, NULL);
        for (int i = 0; i < 10; i++) {
            RECT c = {g_pad + i * (cw + gap), sy + Sc(6), g_pad + i * (cw + gap) + cw, sy + Sc(6) + ch}; g_imgRc[i] = c;
            HBITMAP hb = ImgNs::th[i];
            if (hb) {
                int tw = ImgNs::thW[i], thh = ImgNs::thH[i], dw = cw - 2, dh = ch - 2;
                if (tw > 0 && thh > 0) {
                    if ((long long)tw * dh > (long long)thh * dw) dh = (int)((long long)thh * dw / tw); else dw = (int)((long long)tw * dh / thh);
                    if (dw < 1) dw = 1; if (dh < 1) dh = 1;
                    HGDIOBJ o2 = SelectObject(mdc, hb);
                    StretchBlt(dc, c.left + (cw - dw) / 2, c.top + (ch - dh) / 2, dw, dh, mdc, 0, 0, tw, thh, SRCCOPY);
                    SelectObject(mdc, o2);
                }
            }
            FrameRect(dc, &c, i == g_imgHot ? ab : bd);
            wchar_t lb[2] = {(wchar_t)(i < 9 ? L'1' + i : L'0'), 0};
            RECT lr = {c.left + 1, c.top + 1, c.left + Sc(14), c.top + Sc(16)};
            FillRect(dc, &lr, bg); SetTextColor(dc, hb ? P.acc : P.dim);
            DrawTextW(dc, lb, 1, &lr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        }
        DeleteObject(ab); DeleteDC(mdc);
    }
    FrameRect(dc, &cr, bd);
    BitBlt(wdc, 0, 0, W, H, dc, 0, 0, SRCCOPY);
    SelectObject(dc, ob); DeleteObject(bmp); DeleteDC(dc);
    DeleteObject(bg); DeleteObject(hb); DeleteObject(sb); DeleteObject(bd);
    EndPaint(h, &ps);
}
static int RowAt(int x, int y) {
    if (x < 0 || x >= g_pw || y < g_hh || y >= g_hh + VISROWS * g_rh) return -1;
    int vi = g_top + (y - g_hh) / g_rh;
    return vi < g_nvis ? vi : -1;
}
static LRESULT CALLBACK PopProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_PAINT: PopupPaint(h); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_MOUSEMOVE: {
        if (g_pmode == PM_BUF) {
            POINT mp = {(short)LOWORD(l), (short)HIWORD(l)}; int hot = -1;
            for (int i = 0; i < 10; i++) if (ImgNs::th[i] && PtInRect(&g_imgRc[i], mp)) hot = i;
            if (hot != g_imgHot) { g_imgHot = hot; InvalidateRect(h, NULL, FALSE); }
        }
        int vi = RowAt((short)LOWORD(l), (short)HIWORD(l));
        static LPARAM last; if (l == last) return 0; last = l;
        if (vi >= 0 && vi != g_sel) { g_sel = vi; InvalidateRect(h, NULL, FALSE); }
        return 0;
    }
    case WM_LBUTTONDOWN: {
        int x = (short)LOWORD(l), y = (short)HIWORD(l);
        for (int i = 0; i < NTABS; i++) { POINT p = {x, y}; if (PtInRect(&g_tabRc[i], p)) { PostMessageW(g_hwnd, WM_APP_PTAB, i, 0); return 0; } }
        if (g_pmode == PM_BUF) for (int i = 0; i < 10; i++) { POINT p = {x, y}; if (ImgNs::th[i] && PtInRect(&g_imgRc[i], p)) { PostMessageW(g_hwnd, WM_APP_PIMG, i + 1, 0); return 0; } }
        int vi = RowAt(x, y);
        if (vi >= 0) PostMessageW(g_hwnd, WM_APP_PCLICK, vi, 0);
        return 0;
    }
    case WM_MOUSEWHEEL: {
        int d = (short)HIWORD(w) > 0 ? -3 : 3;
        g_top += d;
        if (g_top > g_nvis - VISROWS) g_top = g_nvis - VISROWS;
        if (g_top < 0) g_top = 0;
        InvalidateRect(h, NULL, FALSE); return 0;
    }
    }
    return DefWindowProcW(h, m, w, l);
}
static void PopupClose(void) {
    if (!g_hwndPop) return;
    InterlockedExchange(&g_popup, 0);
    KillTimer(g_hwnd, TID_POPWATCH); KillTimer(g_hwnd, TID_POPFG);
    DestroyWindow(g_hwndPop); g_hwndPop = NULL;
    if (g_fnt) { DeleteObject(g_fnt); g_fnt = NULL; }
    if (g_fntB) { DeleteObject(g_fntB); g_fntB = NULL; }
    ImgNs::ThumbsFree(); g_imgHot = -1;
}
// buf: номер буфера для режима PM_BUF (0 - последний использованный)
static void PopupOpen(int mode, int buf = 0) {
    if (g_hwndPop) PopupClose();
    if (mode == PM_HIST && !g_histOn) mode = PM_BUF;
    if (buf >= 1 && buf <= 9) g_curBuf = buf;
    g_pmode = mode; g_nfilt = 0; g_filt[0] = 0; g_sel = g_top = 0;
    BuildRows();
    g_dark = IsDark();
    if (mode == PM_BUF) ImgNs::ThumbsLoad(g_curBuf, (g_dark ? kDark : kLight).bg);
    POINT pt; GetCursorPos(&pt);
    g_hwndPop = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"DKPop", L"", WS_POPUP, pt.x, pt.y, 10, 10, NULL, NULL, g_inst, NULL);
    if (!g_hwndPop) return;
    g_dpi = GetDpiForWindow(g_hwndPop);
    g_pw = Sc(620); g_rh = Sc(27); g_hh = Sc(36); g_prh = Sc(124); g_pad = Sc(12); g_ih = Sc(74);
    g_vr = mode == PM_BUF ? 10 : 10 + g_ih / g_rh;                                       // высота окна одна для всех вкладок: в буфере низ занят миниатюрами, в остальных - лишние строки списка
    g_ph = g_hh + 10 * g_rh + g_prh + g_ih;
    g_fnt = CreateFontW(-MulDiv(10, g_dpi, 72), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    g_fntB = CreateFontW(-MulDiv(10, g_dpi, 72), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    MONITORINFO mi; mi.cbSize = sizeof mi;
    GetMonitorInfoW(MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST), &mi);
    int x = pt.x + 8, y = pt.y + 8;
    if (x + g_pw > mi.rcWork.right) x = pt.x - g_pw - 8;
    if (y + g_ph > mi.rcWork.bottom) y = pt.y - g_ph - 8;
    if (x < mi.rcWork.left) x = mi.rcWork.left;
    if (y < mi.rcWork.top) y = mi.rcWork.top;
    SetWindowPos(g_hwndPop, HWND_TOPMOST, x, y, g_pw, g_ph, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    InvalidateRect(g_hwndPop, NULL, FALSE);
    InterlockedExchange(&g_popup, 1);
    SetTimer(g_hwnd, TID_POPWATCH, 60000, NULL);
    g_popFg = GetForegroundWindow(); g_popGrace = 12;
    SetTimer(g_hwnd, TID_POPFG, 40, NULL);
}
// Хуки не видят окна с более высокими правами (например, Total Commander от администратора): клик по ним и Esc до нас не доходят.
// Поэтому пока меню открыто, сами смотрим на смену активного окна и на нажатые кнопки мыши вне меню.
static void OnPopFg(void) {
    if (!g_hwndPop) return;
    HWND f = GetForegroundWindow();
    if (g_popGrace > 0) { g_popGrace--; if (f) g_popFg = f; return; }
    if (f && f != g_popFg && f != g_hwndPop) { PopupClose(); return; }
    if ((GetAsyncKeyState(VK_LBUTTON) | GetAsyncKeyState(VK_RBUTTON) | GetAsyncKeyState(VK_MBUTTON)) & 0x8000) {
        POINT p; RECT r; GetCursorPos(&p);
        if (GetWindowRect(g_hwndPop, &r) && !PtInRect(&r, p)) PopupClose();
    }
}
static void PopupRedraw(void) { if (g_hwndPop) InvalidateRect(g_hwndPop, NULL, FALSE); }
static void PopupEnsureVisible(void) {
    if (g_sel < g_top) g_top = g_sel;
    if (g_sel >= g_top + VISROWS) g_top = g_sel - VISROWS + 1;
    if (g_top < 0) g_top = 0;
}

/* ---------- edit dialog ---------- */
static HWND g_edCheck2; static BOOL *g_edCheck2Out; static const wchar_t *g_edCheck2Text; static BOOL g_edBig;   // вторая галочка (id 5) и крупный вид окна времени таймера
static HWND g_edDlg, g_edEdit, g_edCheck, g_edRadioA[5], g_edRadioB[3]; static int g_edDone; static wchar_t *g_edText; static BOOL *g_edCheckOut; static int *g_edRadioAOut, *g_edRadioBOut; static int g_edRadioAN, g_edRadioBN; static const int *g_edRadioAMap;
static BOOL g_edLine;     // однострочный режим: маленькое окно, Enter = OK
static void (*g_edCheckFn)(BOOL checked, wchar_t *text);   // вызывается при переключении галочки: может заменить текст в поле (буфер 32 символа)
static LRESULT CALLBACK EdProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_COMMAND:
        if (LOWORD(w) == 4 && HIWORD(w) == BN_CLICKED && g_edCheckFn && g_edCheck) {
            wchar_t t[32]; GetWindowTextW(g_edEdit, t, 32);
            g_edCheckFn(SendMessageW(g_edCheck, BM_GETCHECK, 0, 0) == BST_CHECKED, t);
            SetWindowTextW(g_edEdit, t); SendMessageW(g_edEdit, EM_SETSEL, 0, -1); SetFocus(g_edEdit);
            return 0;
        }
        if (g_edRadioAMap && g_edRadioBOut && LOWORD(w) >= 10 && LOWORD(w) < 10 + g_edRadioAN) {
            int i = LOWORD(w) - 10, value = g_edRadioAMap[i];
            if (value >= 0 && value < g_edRadioBN) {
                *g_edRadioBOut = value;
                CheckRadioButton(g_edDlg, 20, 20 + g_edRadioBN - 1, 20 + value);
            }
            return 0;
        }
        if (LOWORD(w) == IDOK) {
            int n = GetWindowTextLengthW(g_edEdit);
            g_edText = (wchar_t *)Alloc((n + 1) * sizeof(wchar_t));
            GetWindowTextW(g_edEdit, g_edText, n + 1);
            if (g_edCheckOut && g_edCheck) *g_edCheckOut = SendMessageW(g_edCheck, BM_GETCHECK, 0, 0) == BST_CHECKED;
            if (g_edCheck2Out && g_edCheck2) *g_edCheck2Out = SendMessageW(g_edCheck2, BM_GETCHECK, 0, 0) == BST_CHECKED;
            if (g_edRadioAOut) for (int i = 0; i < g_edRadioAN; i++) if (SendMessageW(g_edRadioA[i], BM_GETCHECK, 0, 0) == BST_CHECKED) *g_edRadioAOut = i;
            if (g_edRadioBOut) for (int i = 0; i < g_edRadioBN; i++) if (SendMessageW(g_edRadioB[i], BM_GETCHECK, 0, 0) == BST_CHECKED) *g_edRadioBOut = i;
            g_edDone = 1;
        } else if (LOWORD(w) == IDCANCEL) g_edDone = 2;
        return 0;
    case WM_SIZE: {
        int W = LOWORD(l), H = HIWORD(l), d = GetDpiForWindow(h), b = MulDiv(34, d, 96), p = MulDiv(8, d, 96);
        if (g_edBig) {                                     // крупное поле слева, две галочки справа, ряды переключателей, кнопки по центру
            int rh = MulDiv(24, d, 96), eh = MulDiv(52, d, 96), ew = MulDiv(190, d, 96);          // поле по размеру восьми знаков (чч:мм:сс)
            int rowA = 2 * p + eh, rowB = rowA + rh + p / 2, btnY = rowB + rh + p;
            int bw = MulDiv(120, d, 96), rw = MulDiv(36, d, 96), cw = MulDiv(130, d, 96), colw = MulDiv(112, d, 96);
            MoveWindow(g_edEdit, p, p, ew - p, eh, TRUE);
            int cx = (W - 2 * cw - p) / 2;                         // две галочки в ряд по центру
            MoveWindow(g_edCheck, cx, rowB, cw, rh, TRUE);
            if (g_edCheck2) MoveWindow(g_edCheck2, cx + cw + p, rowB, cw, rh, TRUE);
            for (int i = 0; i < g_edRadioAN; i++) MoveWindow(g_edRadioA[i], 2 * p + i * rw, rowA, rw, rh, TRUE), ShowWindow(g_edRadioA[i], SW_SHOW);
            static const int kOrd[3] = {1, 2, 0};                  // справа столбиком: выключить, перезагрузка, сигнал
            for (int i = 0; i < g_edRadioBN && i < 3; i++) MoveWindow(g_edRadioB[kOrd[i]], W - p - colw, p + i * (rh + p / 2), colw, rh, TRUE), ShowWindow(g_edRadioB[kOrd[i]], SW_SHOW);
            MoveWindow(GetDlgItem(h, IDOK), W / 2 - bw - p, btnY, bw, b, TRUE);
            MoveWindow(GetDlgItem(h, IDCANCEL), W / 2 + p, btnY, bw, b, TRUE);
            return 0;
        }
        int ch = g_edCheck ? MulDiv(24, d, 96) : 0;
        int rh = MulDiv(24, d, 96), rows = (g_edRadioAN > 0) + (g_edRadioBN > 0);
        MoveWindow(g_edEdit, p, p, W - 2 * p, H - b - 2 * p - ch - rows * rh, TRUE);
        int y = H - b - ch - rows * rh;
        if (g_edRadioAN) for (int i = 0; i < g_edRadioAN; i++) MoveWindow(g_edRadioA[i], p + i * (W - 2 * p) / g_edRadioAN, y, (W - 2 * p) / g_edRadioAN, rh, TRUE), ShowWindow(g_edRadioA[i], SW_SHOW);
        if (g_edRadioBN) { y += rh; for (int i = 0; i < g_edRadioBN; i++) MoveWindow(g_edRadioB[i], p + i * (W - 2 * p) / g_edRadioBN, y, (W - 2 * p) / g_edRadioBN, rh, TRUE), ShowWindow(g_edRadioB[i], SW_SHOW); }
        if (g_edCheck) MoveWindow(g_edCheck, p, H - b - ch, W - 2 * p, ch, TRUE);
        MoveWindow(GetDlgItem(h, IDOK), W - p - MulDiv(250, d, 96), H - b - p + p, MulDiv(150, d, 96), b - p, TRUE);
        MoveWindow(GetDlgItem(h, IDCANCEL), W - p - MulDiv(94, d, 96), H - b - p + p, MulDiv(94, d, 96), b - p, TRUE);
        return 0;
    }
    case WM_CLOSE: g_edDone = 2; return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
static void ForceFg(HWND h) {
    HWND fg = GetForegroundWindow();
    DWORD ft = fg ? GetWindowThreadProcessId(fg, NULL) : 0, me = GetCurrentThreadId();
    if (ft && ft != me) AttachThreadInput(me, ft, TRUE);
    SetForegroundWindow(h); BringWindowToTop(h);
    if (ft && ft != me) AttachThreadInput(me, ft, FALSE);
}
// Запуск по хоткею идёт из фонового процесса: Windows не отдаёт передний план новому окну, и оно открывается
// неактивным. Запоминаем окна до запуска, ждём появления нового (у консоли оно своё - принадлежит conhost,
// не программе) и просим главный поток активировать его.
static BOOL g_noFg;                                                                    // 1: запуск не от пользователя (расписание, событие календаря) - фокус не трогаем
#define FG_OLD_MAX 512
struct FgJob { DWORD pid; int n; HWND *old; };                                          // в куче: поток ждёт окно уже после возврата из запуска
static BOOL CALLBACK FgEnumOld(HWND h, LPARAM l) {
    FgJob *j = (FgJob *)l;
    if (j->n < FG_OLD_MAX) j->old[j->n++] = h;
    return TRUE;
}
static BOOL FgWas(HWND h, const FgJob *j) { for (int i = 0; i < j->n; i++) if (j->old[i] == h) return TRUE; return FALSE; }
static BOOL FgShellClass(const wchar_t *c) {                                            // окна оболочки - не трогаем
    static const wchar_t *const nm[] = {L"Progman", L"WorkerW", L"Shell_TrayWnd", L"Shell_SecondaryTrayWnd", L"TaskListThumbnailWnd",
        L"ForegroundStaging", L"Windows.UI.Core.CoreWindow", L"MultitaskingViewFrame"};
    for (int i = 0; i < 8; i++) if (!lstrcmpW(c, nm[i])) return TRUE;
    return FALSE;
}
struct FgPick { const FgJob *j; DWORD pid; HWND byPid, con, first; };
static BOOL CALLBACK FgEnumPick(HWND h, LPARAM l) {
    FgPick *p = (FgPick *)l;
    if (p->byPid) return FALSE;
    if (!IsWindowVisible(h) || FgWas(h, p->j) || GetWindow(h, GW_OWNER)) return TRUE;
    wchar_t c[64]; GetClassNameW(h, c, 64);
    if (FgShellClass(c)) return TRUE;
    LONG ex = GetWindowLongW(h, GWL_EXSTYLE);
    if (ex & (WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW)) return TRUE;
    DWORD pid = 0; GetWindowThreadProcessId(h, &pid);
    if (pid == GetCurrentProcessId()) return TRUE;
    if (!lstrcmpW(c, L"ConsoleWindowClass") || !lstrcmpW(c, L"PseudoConsoleWindow") || !lstrcmpW(c, L"CASCADIA_HOSTING_WINDOW_CLASS")) { if (!p->con) p->con = h; return TRUE; }
    if (p->pid && pid == p->pid) { p->byPid = h; return FALSE; }
    if (!p->pid && !p->first) p->first = h;
    return TRUE;
}
static DWORD WINAPI FgThread(void *a) {
    FgJob *j = (FgJob *)a; HWND h = NULL; FgPick p; int t = 0;
    for (; t < 40 && !h; t++) {                                                         // до 4 секунд: программа или python могут стартовать не сразу
        if (t) Sleep(100);
        memset(&p, 0, sizeof p); p.j = j; p.pid = j->pid;
        EnumWindows(FgEnumPick, (LPARAM)&p);
        h = p.byPid ? p.byPid : p.con ? p.con : (j->pid ? NULL : p.first);
    }
    if (h) PostMessageW(g_hwnd, WM_APP_FG, 0, (LPARAM)h);
    Free(j->old); Free(j);
    return 0;
}
static FgJob *FgSnap(void) {                                                            // до запуска: какие окна уже есть
    if (g_noFg) return NULL;
    FgJob *j = (FgJob *)Alloc(sizeof *j);
    j->old = (HWND *)Alloc(FG_OLD_MAX * sizeof(HWND));
    if (!j->old) { Free(j); return NULL; }
    EnumWindows(FgEnumOld, (LPARAM)j);
    return j;
}
static void FgAfter(FgJob *j, DWORD pid, BOOL started) {                                // после запуска: его окно ждём в фоне
    if (!j) return;
    if (!started) { Free(j->old); Free(j); return; }
    j->pid = pid;
    HANDLE t = CreateThread(NULL, 0, FgThread, j, 0, NULL);
    if (t) CloseHandle(t); else { Free(j->old); Free(j); }
}
// Возвращает новый текст (Alloc) или NULL, если отменено.
static wchar_t *EditDialog(const wchar_t *title, const wchar_t *text, BOOL *check = NULL, const wchar_t *checkText = NULL,
                           int *radioA = NULL, const wchar_t **radioAText = NULL, int radioAN = 0,
                           int *radioB = NULL, const wchar_t **radioBText = NULL, int radioBN = 0, const int *radioAMap = NULL) {
    POINT pt; GetCursorPos(&pt);
    MONITORINFO mi; mi.cbSize = sizeof mi;
    GetMonitorInfoW(MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST), &mi);
    g_edDone = 0; g_edText = NULL; g_edCheck = NULL; g_edCheck2 = NULL; g_edCheckOut = check; g_edRadioAOut = radioA; g_edRadioBOut = radioB; g_edRadioAN = radioAN; g_edRadioBN = radioBN; g_edRadioAMap = radioAMap;
    memset(g_edRadioA, 0, sizeof g_edRadioA); memset(g_edRadioB, 0, sizeof g_edRadioB);
    g_edDlg = CreateWindowExW(WS_EX_TOPMOST | WS_EX_DLGMODALFRAME, L"DKEdit", title, WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME,
                              0, 0, 100, 100, NULL, NULL, g_inst, NULL);
    int d = GetDpiForWindow(g_edDlg);
    HFONT f = CreateFontW(-MulDiv(10, d, 72), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    g_edEdit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VISIBLE | (g_edLine ? ES_AUTOHSCROLL : (WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN)),
                               0, 0, 10, 10, g_edDlg, (HMENU)3, g_inst, NULL);
    HWND ok = CreateWindowExW(0, L"BUTTON", g_edBig ? L"OK" : g_edLine ? L"OK  (Enter)" : L"OK  (Ctrl+Enter)", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 0, 0, 10, 10, g_edDlg, (HMENU)IDOK, g_inst, NULL);
    HWND cn = CreateWindowExW(0, L"BUTTON", Tr(L_CANCEL), WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 0, 0, 10, 10, g_edDlg, (HMENU)IDCANCEL, g_inst, NULL);
    if (checkText) g_edCheck = CreateWindowExW(0, L"BUTTON", checkText, WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX, 0, 0, 10, 10, g_edDlg, (HMENU)4, g_inst, NULL);
    if (g_edCheck) SendMessageW(g_edCheck, BM_SETCHECK, check && *check ? BST_CHECKED : BST_UNCHECKED, 0);
    if (g_edCheck2Text) g_edCheck2 = CreateWindowExW(0, L"BUTTON", g_edCheck2Text, WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX, 0, 0, 10, 10, g_edDlg, (HMENU)5, g_inst, NULL);
    if (g_edCheck2) SendMessageW(g_edCheck2, BM_SETCHECK, g_edCheck2Out && *g_edCheck2Out ? BST_CHECKED : BST_UNCHECKED, 0);
    HFONT fe = g_edBig ? CreateFontW(-MulDiv(26, d, 72), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI") : NULL;
    for (int i = 0; i < radioAN && i < 5; i++) g_edRadioA[i] = CreateWindowExW(0, L"BUTTON", radioAText[i], WS_CHILD | WS_TABSTOP | BS_AUTORADIOBUTTON | (i == 0 ? WS_GROUP : 0), 0, 0, 10, 10, g_edDlg, (HMENU)(INT_PTR)(10 + i), g_inst, NULL);
    for (int i = 0; i < radioBN && i < 3; i++) g_edRadioB[i] = CreateWindowExW(0, L"BUTTON", radioBText[i], WS_CHILD | WS_TABSTOP | BS_AUTORADIOBUTTON | (i == 0 ? WS_GROUP : 0), 0, 0, 10, 10, g_edDlg, (HMENU)(INT_PTR)(20 + i), g_inst, NULL);
    if (radioAN && radioA) CheckRadioButton(g_edDlg, 10, 10 + radioAN - 1, 10 + (*radioA >= 0 && *radioA < radioAN ? *radioA : 0));
    if (radioBN && radioB) CheckRadioButton(g_edDlg, 20, 20 + radioBN - 1, 20 + (*radioB >= 0 && *radioB < radioBN ? *radioB : 0));
    SendMessageW(g_edEdit, WM_SETFONT, (WPARAM)(fe ? fe : f), TRUE); SendMessageW(ok, WM_SETFONT, (WPARAM)f, TRUE); SendMessageW(cn, WM_SETFONT, (WPARAM)f, TRUE);
    if (g_edCheck) SendMessageW(g_edCheck, WM_SETFONT, (WPARAM)f, TRUE);
    if (g_edCheck2) SendMessageW(g_edCheck2, WM_SETFONT, (WPARAM)f, TRUE);
    for (int i = 0; i < radioAN && i < 5; i++) if (g_edRadioA[i]) SendMessageW(g_edRadioA[i], WM_SETFONT, (WPARAM)f, TRUE);
    for (int i = 0; i < radioBN && i < 3; i++) if (g_edRadioB[i]) SendMessageW(g_edRadioB[i], WM_SETFONT, (WPARAM)f, TRUE);
    SendMessageW(g_edEdit, EM_SETLIMITTEXT, 4000000, 0);
    SetWindowTextW(g_edEdit, text);
    int extraRows = (radioAN > 0) + (radioBN > 0) + (checkText != NULL);
    int W = MulDiv(radioAN ? 560 : g_edLine ? 380 : 640, d, 96), H = MulDiv((g_edLine ? 150 : 420) + extraRows * 26, d, 96);
    if (g_edBig) {                                         // клиентская область 380x170 (при 96 dpi), рамка сверху
        RECT r = {0, 0, MulDiv(380, d, 96), MulDiv(170, d, 96)};
        AdjustWindowRectExForDpi(&r, WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME, FALSE, WS_EX_TOPMOST | WS_EX_DLGMODALFRAME, d);
        W = r.right - r.left; H = r.bottom - r.top;
    }
    SetWindowPos(g_edDlg, HWND_TOPMOST, (mi.rcWork.left + mi.rcWork.right - W) / 2, (mi.rcWork.top + mi.rcWork.bottom - H) / 2, W, H, SWP_SHOWWINDOW);
    ForceFg(g_edDlg); SetFocus(g_edEdit);
    if (g_edLine) SendMessageW(g_edEdit, EM_SETSEL, 0, -1);
    InterlockedExchange(&g_modal, 1);
    MSG msg;
    while (!g_edDone && GetMessageW(&msg, NULL, 0, 0) > 0) {
        if (msg.message == WM_KEYDOWN) {
            if (msg.wParam == VK_ESCAPE) { g_edDone = 2; break; }
            if (msg.wParam == VK_RETURN && (g_edLine || (GetKeyState(VK_CONTROL) & 0x8000))) {
                if (g_edCheck2 && (GetKeyState(VK_SHIFT) & 0x8000)) SendMessageW(g_edCheck2, BM_SETCHECK, BST_CHECKED, 0);   // Shift+Enter: ещё и в избранное
                SendMessageW(g_edDlg, WM_COMMAND, IDOK, 0); continue;
            }
        }
        TranslateMessage(&msg); DispatchMessageW(&msg);
    }
    InterlockedExchange(&g_modal, 0);
    DestroyWindow(g_edDlg); DeleteObject(f); if (fe) DeleteObject(fe);
    g_edDlg = NULL; g_edCheck = NULL; g_edCheck2 = NULL; g_edCheckOut = NULL; g_edRadioAOut = g_edRadioBOut = NULL; g_edRadioAMap = NULL; g_edRadioAN = g_edRadioBN = 0;
    if (g_edDone != 1) { Free(g_edText); g_edText = NULL; }
    return g_edText;
}

// Буферы - долговременные ячейки: новое идёт в конец (нумерация не сдвигается); когда места нет, спрашиваем номер ячейки для замены (по умолчанию 1).
static int AskSlot(int n, int max) {                                                   // 0..max-1 или -1, если отменено
    wchar_t title[96]; wsprintfW(title, Tr(L_BUF_FULL), n, max);
    g_edLine = TRUE; wchar_t *s = EditDialog(title, L"1"); g_edLine = FALSE;
    int v = s ? ToInt(s) : 0; Free(s);
    return v >= 1 && v <= max ? v - 1 : -1;
}
static BOOL BufInsert(int n, wchar_t *t) {                                             // владение t переходит буферу; FALSE - не добавлено (отмена)
    wchar_t **b = g_buf[n];
    for (int i = 0; i < g_bufN[n]; i++) if (!lstrcmpW(b[i], t)) { Free(t); return TRUE; }   // такая запись уже есть - остаётся на своём месте
    if (g_bufN[n] >= g_bufMax) {
        int i = AskSlot(n, g_bufMax);
        if (i < 0) { Free(t); return FALSE; }
        if (g_bufN[n] >= g_bufMax) { Free(b[i]); b[i] = t; BufSave(n); return TRUE; }      // пока шёл диалог, место могло освободиться - тогда ниже
    }
    b[g_bufN[n]++] = t;
    BufSave(n);
    return TRUE;
}

/* ---------- actions ---------- */
static void SplitCmd(wchar_t *s, wchar_t **file, wchar_t **par) {
    while (*s == L' ') s++;
    if (*s == L'"') {
        *file = ++s; while (*s && *s != L'"') s++;
        if (*s) *s++ = 0;
    } else {
        *file = s; while (*s && *s != L' ') s++;
        if (*s) *s++ = 0;
    }
    while (*s == L' ') s++;
    *par = s;
}
static void RunPy(const wchar_t *arg, const wchar_t *dir, BOOL hold);
static BOOL HasSep(const wchar_t *s) { for (; *s; s++) if (*s == L'\\' || *s == L'/' || *s == L':') return TRUE; return FALSE; }
static BOOL ShellRunUser(const wchar_t *file, const wchar_t *args, const wchar_t *dir);
static BOOL NoAdminWord(wchar_t **file, wchar_t **par) {                             // префикс noadmin: запустить без прав администратора (если сам DKeys от админа)
    if (lstrcmpiW(*file, L"noadmin") || !**par) return FALSE;
    SplitCmd(*par, file, par); return TRUE;
}
static void RunShell(const wchar_t *spec, const wchar_t *dir, BOOL admin) {
    if (GuardBlocksRun(spec)) { Log(L"guard: run blocked: %s", spec); return; }        // ВПН нет: то, что сторож убивает, не запускать
    wchar_t *s = Dup(spec), *file, *par;
    SplitCmd(s, &file, &par);
    BOOL user = NoAdminWord(&file, &par) && g_elev;
    wchar_t rp[MAX_PATH];                                                             // имя без пути, которого нет рядом: ищем в папке runs
    if (!HasSep(file) && lstrlenW(file) + lstrlenW(g_runDir) < MAX_PATH - 1) {
        lstrcpyW(rp, g_runDir); lstrcatW(rp, file);
        if (GetFileAttributesW(rp) != INVALID_FILE_ATTRIBUTES) {
            if (EndsI(rp, L".ps1")) {                                                 // ps1 - через PowerShell, как во вкладке запуска
                wchar_t *q = (wchar_t *)Alloc((lstrlenW(rp) + lstrlenW(par) + 6) * sizeof(wchar_t));
                wsprintfW(q, L"\"%s\" %s", rp, par); RunPy(q, dir, TRUE); Free(q); Free(s); return;
            }
            file = rp;
            if (!dir || !*dir) dir = g_runDir;
        }
    }
    if (user && !admin) {
        wchar_t ex[MAX_PATH]; ExpandEnvironmentStringsW(file, ex, MAX_PATH);
        FgJob *fg = FgSnap();
        BOOL ok = ShellRunUser(ex, par, dir);
        FgAfter(fg, 0, ok);
        if (!ok) { wchar_t m[200]; wsprintfW(m, Tr(L_T_RUNFAIL), file); Toast(m); }
        Free(s); return;
    }
    SHELLEXECUTEINFOW e; memset(&e, 0, sizeof e);
    e.cbSize = sizeof e; e.fMask = SEE_MASK_DOENVSUBST | SEE_MASK_FLAG_NO_UI | SEE_MASK_NOCLOSEPROCESS;   // процесс нужен, чтобы найти его окно
    e.lpVerb = admin ? L"runas" : NULL; e.lpFile = file; e.lpParameters = *par ? par : NULL;
    e.lpDirectory = (dir && *dir) ? dir : NULL; e.nShow = SW_SHOWNORMAL;
    FgJob *fg = FgSnap();
    BOOL ok = ShellExecuteExW(&e) != FALSE; DWORD err = GetLastError();
    DWORD pid = ok && e.hProcess ? GetProcessId(e.hProcess) : 0;
    FgAfter(fg, pid, ok);
    if (!ok) {
        if (err != ERROR_CANCELLED) { wchar_t m[200]; wsprintfW(m, Tr(L_T_RUNFAIL), file); Toast(m); }
    } else if (e.hProcess) { SchWatchStart(e.hProcess); CloseHandle(e.hProcess); }
    Free(s);
}
static wchar_t *BuildEnv(const wchar_t *sel, const wchar_t *selFile) {
    wchar_t *e = GetEnvironmentStringsW(), *p = e;
    while (*p) p += lstrlenW(p) + 1;
    int n = (int)(p - e);
    wchar_t *out = (wchar_t *)Alloc((n + 40000) * sizeof(wchar_t));
    memcpy(out, e, n * sizeof(wchar_t));
    FreeEnvironmentStringsW(e);
    int o = n;
    if (selFile && *selFile) { lstrcpyW(out + o, L"DKEYS_SEL_FILE="); o += 15; int l = lstrlenW(selFile); memcpy(out + o, selFile, l * 2); o += l; out[o++] = 0; }
    if (sel && lstrlenW(sel) <= 16000) { lstrcpyW(out + o, L"DKEYS_SEL="); o += 10; int l = lstrlenW(sel); memcpy(out + o, sel, l * 2); o += l; out[o++] = 0; }
    out[o] = 0;
    return out;
}
static HANDLE g_playProc;                                                              // запущенная запись (макрос): её можно остановить хоткеем записи
static BOOL PlayStop(void) {
    if (g_playProc && WaitForSingleObject(g_playProc, 0) == WAIT_TIMEOUT) { TerminateProcess(g_playProc, 1); CloseHandle(g_playProc); g_playProc = NULL; Toast(Tr(L_M_STOPPED)); return TRUE; }
    if (g_playProc) { CloseHandle(g_playProc); g_playProc = NULL; }
    return FALSE;
}
static BOOL InDir(const wchar_t *path, const wchar_t *dir) { int n = lstrlenW(dir); return n && lstrlenW(path) > n && CompareStringOrdinal(path, n, dir, n, TRUE) == CSTR_EQUAL; }
static void RunProc(wchar_t *cmd, const wchar_t *dir, wchar_t *env, BOOL hidden = FALSE) {
    STARTUPINFOW si; PROCESS_INFORMATION pi; memset(&si, 0, sizeof si); si.cb = sizeof si;
    FgJob *fg = hidden ? NULL : FgSnap();
    if (CreateProcessW(NULL, cmd, NULL, NULL, FALSE, CREATE_UNICODE_ENVIRONMENT | (hidden ? CREATE_NO_WINDOW : 0), env, (dir && *dir) ? dir : g_pyDir, &si, &pi)) {
        CloseHandle(pi.hThread); SchWatchStart(pi.hProcess);
        FgAfter(fg, pi.dwProcessId, TRUE);
        if (hidden) { if (g_playProc) CloseHandle(g_playProc); g_playProc = pi.hProcess; } else CloseHandle(pi.hProcess);
    } else {
        FgAfter(fg, 0, FALSE);
        wchar_t m[200]; wsprintfW(m, Tr(L_T_PYFAIL), g_python); Toast(m);
    }
}
struct DpyJob { wchar_t *cmd, *dir, *cap, *yes, *no, *env; BOOL notify; };       // env - окружение на момент запуска (в нём DKEYS_EVENT_* скрипта события)
static DWORD WINAPI DpyThread(void *a) {                                              // .dpy: скрипт печатает результат в stdout, DKeys вставляет его в место курсора
    DpyJob *j = (DpyJob *)a;
    SECURITY_ATTRIBUTES sa; sa.nLength = sizeof sa; sa.lpSecurityDescriptor = NULL; sa.bInheritHandle = TRUE;
    HANDLE rd = NULL, wr = NULL;
    if (CreatePipe(&rd, &wr, &sa, 0)) {
        SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
        HANDLE nul = CreateFileW(L"NUL", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, NULL);
        STARTUPINFOW si; PROCESS_INFORMATION pi; memset(&si, 0, sizeof si); si.cb = sizeof si;
        si.dwFlags = STARTF_USESTDHANDLES; si.hStdInput = nul; si.hStdOutput = wr; si.hStdError = nul;
        if (CreateProcessW(NULL, j->cmd, NULL, NULL, TRUE, CREATE_NO_WINDOW | CREATE_UNICODE_ENVIRONMENT, j->env, (j->dir && *j->dir) ? j->dir : g_pyDir, &si, &pi)) {
            CloseHandle(wr); wr = NULL; CloseHandle(pi.hThread);
            char *buf = (char *)Alloc(1 << 20); int n = 0; DWORD t0 = GetTickCount(); BOOL done = FALSE;
            while (!done && GetTickCount() - t0 < 15000) {
                DWORD av = 0;
                if (!PeekNamedPipe(rd, NULL, 0, NULL, &av, NULL)) break;                 // труба закрыта - процесс завершился
                if (av) { DWORD got = 0; if (!ReadFile(rd, buf + n, (DWORD)((1 << 20) - 1 - n < (int)av ? (1 << 20) - 1 - n : av), &got, NULL) || !got) break; n += got; if (n >= (1 << 20) - 1) break; }
                else Sleep(10);
            }
            if (WaitForSingleObject(pi.hProcess, 200) == WAIT_TIMEOUT) TerminateProcess(pi.hProcess, 1);
            DWORD code = 0; GetExitCodeProcess(pi.hProcess, &code); CloseHandle(pi.hProcess);
            while (n > 0 && (buf[n - 1] == '\n' || buf[n - 1] == '\r')) n--;            // хвостовой перевод строки не нужен
            int o = (n >= 3 && (unsigned char)buf[0] == 0xEF && (unsigned char)buf[1] == 0xBB && (unsigned char)buf[2] == 0xBF) ? 3 : 0;
            if (code != 0) {
                wchar_t m[120]; wsprintfW(m, Tr(L_DPY_ERR), (int)code); PostMessageW(g_hwnd, WM_APP_MACRO, 0, (LPARAM)Dup(m));
            } else if (n > o && j->notify) {                                           // окно «info»: OK, либо Да/Нет, если заданы yes/no
                wchar_t *txt = FromUtf8(buf + o, n - o);
                int r = MessageBoxW(NULL, txt, j->cap, MB_ICONINFORMATION | (j->yes && j->no ? MB_YESNOCANCEL : (j->yes || j->no) ? MB_YESNO : MB_OK) | MB_SETFOREGROUND | MB_TOPMOST);
                wchar_t *act = r == IDYES ? j->yes : r == IDNO ? j->no : NULL;
                if (act && *act) PostMessageW(g_hwnd, WM_APP_SPEC, 0, (LPARAM)Dup(act));
                Free(txt);
            } else if (n > o) PostMessageW(g_hwnd, WM_APP_DPY, 0, (LPARAM)FromUtf8(buf + o, n - o));
            Free(buf);
        }
        if (wr) CloseHandle(wr);
        if (nul != INVALID_HANDLE_VALUE) CloseHandle(nul);
        CloseHandle(rd);
    }
    Free(j->cmd); Free(j->dir); Free(j->cap); Free(j->yes); Free(j->no); Free(j->env); Free(j);
    return 0;
}
static void RunDpy(const wchar_t *script, const wchar_t *par0, const wchar_t *dir, BOOL notify) {
    wchar_t *par = Dup(par0), *yes = NULL, *no = NULL;
    if (notify) {                                                                       // "аргументы yes действие no действие"
        wchar_t **cur = NULL; (void)cur;
        wchar_t *q = par;
        while (*q) {
            wchar_t *w = q; while (*q && *q != L' ') q++;
            int l = (int)(q - w);
            BOOL y = l == 3 && CompareStringOrdinal(w, 3, L"yes", 3, TRUE) == CSTR_EQUAL, nn = l == 2 && CompareStringOrdinal(w, 2, L"no", 2, TRUE) == CSTR_EQUAL;
            if (y || nn) {
                if (w > par) w[-1] = 0; else *w = 0;
                if (*q) q++;
                while (*q == L' ') q++;
                if (y) yes = q; else no = q;
            } else while (*q == L' ') q++;
        }
        for (wchar_t *a = yes; a && *a; ) { int l = lstrlenW(a); while (l > 0 && a[l - 1] == L' ') a[--l] = 0; break; }
        for (wchar_t *a = no; a && *a; ) { int l = lstrlenW(a); while (l > 0 && a[l - 1] == L' ') a[--l] = 0; break; }
    }
    SetEnvironmentVariableW(L"PYTHONIOENCODING", L"utf-8");                           // вывод python - UTF-8 независимо от кодовой страницы
    Buf c = {0};
    BufAdd(&c, L"\""); BufAdd(&c, g_python); BufAdd(&c, L"\" \""); BufAdd(&c, script); BufAdd(&c, L"\"");
    if (*par) { BufAdd(&c, L" "); BufAdd(&c, par); }
    DpyJob *j = (DpyJob *)Alloc(sizeof(DpyJob)); j->cmd = c.p; j->dir = Dup(dir ? dir : L"");
    const wchar_t *nm = script; for (const wchar_t *q = script; *q; q++) if (*q == L'\\' || *q == L'/') nm = q + 1;
    j->cap = Dup(nm); j->notify = notify; j->env = BuildEnv(NULL, NULL);
    if (yes && *yes) j->yes = Dup(yes);
    if (no && *no) j->no = Dup(no);
    Free(par);
    HANDLE h = CreateThread(NULL, 0, DpyThread, j, 0, NULL);
    if (h) CloseHandle(h); else { Free(j->cmd); Free(j->dir); Free(j->cap); Free(j->yes); Free(j->no); Free(j->env); Free(j); }
}
static void RunPy(const wchar_t *arg, const wchar_t *dir, BOOL hold = FALSE) {   // hold: окно консоли остаётся открытым (pause)
    wchar_t *s = Dup(arg), *file, *par;
    SplitCmd(s, &file, &par);
    BOOL notify = FALSE;
    BOOL user = NoAdminWord(&file, &par) && g_elev;                                     // noadmin скрипт: без прав администратора (выделенный текст не передаётся)
    if (!lstrcmpiW(file, L"notify") && *par) { notify = TRUE; SplitCmd(par, &file, &par); }   // py notify x.dpy [yes действие] [no действие]
    wchar_t script[MAX_PATH];
    if (file[1] == L':' || file[0] == L'\\') lstrcpynW(script, file, MAX_PATH);
    else {
        lstrcpynW(script, g_pyDir, MAX_PATH); Cat(script, MAX_PATH, file);
        if (GetFileAttributesW(script) == INVALID_FILE_ATTRIBUTES) { wchar_t t2[MAX_PATH]; lstrcpynW(t2, g_recDir, MAX_PATH); Cat(t2, MAX_PATH, file); if (GetFileAttributesW(t2) != INVALID_FILE_ATTRIBUTES) lstrcpyW(script, t2); }
    }
    BOOL pairedLauncher = FALSE;
    if (IsScriptSource(script)) { wchar_t launcher[MAX_PATH]; if (FindPairedLauncher(script, launcher)) { lstrcpynW(script, launcher, MAX_PATH); pairedLauncher = TRUE; } }
    else if (IsScriptLauncher(script)) { wchar_t source[MAX_PATH]; pairedLauncher = FindTitleSource(script, source); }
    if (EndsI(script, L".dpy")) { RunDpy(script, par, dir, notify); Free(s); return; }          // результат скрипта вставляется в место курсора
    BOOL mac = EndsI(script, L".py") && InDir(script, g_recDir);                       // запись (макрос): без окна консоли, чтобы фокус остался в целевом окне
    wchar_t *sel = mac ? NULL : GrabSelection();
    wchar_t tmp[MAX_PATH]; GetTempPathW(MAX_PATH, tmp); Cat(tmp, MAX_PATH, L"dkeys_sel.txt");
    if (sel) WriteText(tmp, sel);
    wchar_t *env = BuildEnv(sel, sel ? tmp : NULL);
    Buf c = {0};
    int kind = EndsI(script, L".ps1") ? 2 : (EndsI(script, L".bat") || EndsI(script, L".cmd")) ? 1 : EndsI(script, L".vbs") ? 3 : 0;      // 0 Python, 1 bat/cmd, 2 PowerShell, 3 VBScript
    BOOL pz = hold && g_pyPause && !mac && !pairedLauncher;
    if (pz || kind == 1) BufAdd(&c, L"cmd.exe /d /c \"");
    if (kind == 1) { BufAdd(&c, L"\""); BufAdd(&c, script); BufAdd(&c, L"\""); }
    else if (kind == 2) { BufAdd(&c, L"\"powershell.exe\" -NoProfile -ExecutionPolicy Bypass -File \""); BufAdd(&c, script); BufAdd(&c, L"\""); }
    else if (kind == 3) { BufAdd(&c, L"\"wscript.exe\" \""); BufAdd(&c, script); BufAdd(&c, L"\""); }
    else { BufAdd(&c, L"\""); BufAdd(&c, g_python); BufAdd(&c, L"\" \""); BufAdd(&c, script); BufAdd(&c, L"\""); }
    if (*par) { BufAdd(&c, L" "); BufAdd(&c, par); }
    if (pz) BufAdd(&c, L" & pause\""); else if (kind == 1) BufAdd(&c, L"\"");
    if (user && !mac) {                                                                // через explorer: программа - первое слово командной строки, остальное - параметры
        wchar_t *f, *a; SplitCmd(c.p, &f, &a);
        FgJob *fg = FgSnap();
        BOOL ok = ShellRunUser(f, a, (dir && *dir) ? dir : g_pyDir);
        FgAfter(fg, 0, ok);
        if (!ok) { wchar_t m[200]; wsprintfW(m, Tr(L_T_PYFAIL), g_python); Toast(m); }
    } else RunProc(c.p, dir, env, mac);
    Free(c.p); Free(env); Free(sel); Free(s);
}
static void RunPySelection(void) {
    wchar_t *sel = GrabSelection();
    if (!sel || !*sel) { Free(sel); Toast(Tr(L_T_NOSEL)); return; }
    wchar_t script[MAX_PATH]; lstrcpynW(script, g_pyDir, MAX_PATH); Cat(script, MAX_PATH, L"tmp.py");
    WriteText(script, sel); Free(sel);
    Buf c = {0};
    if (g_pyPause) {
        BufAdd(&c, L"cmd.exe /d /c \"\""); BufAdd(&c, g_python); BufAdd(&c, L"\" \""); BufAdd(&c, script); BufAdd(&c, L"\" & pause\"");
    } else {
        BufAdd(&c, L"\""); BufAdd(&c, g_python); BufAdd(&c, L"\" \""); BufAdd(&c, script); BufAdd(&c, L"\"");
    }
    RunProc(c.p, g_pyDir, NULL);
    Free(c.p);
}
static HWND TopWin(void) {
    HWND h = GetForegroundWindow();
    if (!h) return NULL;
    h = GetAncestor(h, GA_ROOT);
    if (!h || h == g_hwnd) return NULL;
    wchar_t cls[64]; GetClassNameW(h, cls, 64);
    if (!lstrcmpW(cls, L"Progman") || !lstrcmpW(cls, L"WorkerW") || !lstrcmpW(cls, L"Shell_TrayWnd") || !lstrcmpW(cls, L"Shell_SecondaryTrayWnd")) return NULL;
    return h;
}
static void ToggleTopmost(void) {
    HWND h = TopWin(); if (!h) return;
    BOOL on = !(GetWindowLongW(h, GWL_EXSTYLE) & WS_EX_TOPMOST);
    SetWindowPos(h, on ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    wchar_t t[64], m[160]; GetWindowTextW(h, t, 64);
    wsprintfW(m, on ? Tr(L_T_TOPON) : Tr(L_T_TOPOFF), t);
    Toast(m);
}
static void HideToTray(void) {
    HWND h = TopWin(); if (!h || g_nhid >= 32) return;
    wchar_t t[64], m[160]; GetWindowTextW(h, t, 64);
    ShowWindow(h, SW_HIDE); g_hid[g_nhid++] = h;
    wsprintfW(m, Tr(L_T_TOTRAY), t); Toast(m);
}
static void ShowHidden(int i) {
    HWND h = g_hid[i];
    memmove(g_hid + i, g_hid + i + 1, (g_nhid - i - 1) * sizeof(HWND)); g_nhid--;
    if (!IsWindow(h)) return;
    ShowWindow(h, IsIconic(h) ? SW_RESTORE : SW_SHOW);
    ForceFg(h);
}

// Последний набранный текст (по нажатиям клавиш, для смены раскладки): копится хуком, сбрасывается Enter/стрелками/мышью.
struct Typed { WORD vk, scan; BYTE shift, caps; };
static Typed g_typed[256]; static int g_ntyped; static HWND g_typedWnd;
static SRWLOCK g_typedLock = SRWLOCK_INIT;
static int TypedCopy(Typed *out) {
    AcquireSRWLockShared(&g_typedLock);
    int n = g_ntyped;
    if (n && g_typedWnd != GetForegroundWindow()) n = 0;
    memcpy(out, g_typed, n * sizeof(Typed));
    ReleaseSRWLockShared(&g_typedLock);
    return n;
}

// Последняя смена раскладки у выделенного текста: повторное нажатие возвращает исходный текст (и снова туда).
// Действует, пока не было ввода, клика, другого хоткея или смены окна - всё это сбрасывает g_lastValid.
static LONG g_lastValid; static wchar_t *g_lfA, *g_lfB; static HKL g_lfHA, g_lfHB; static HWND g_lfWnd;   // A - сейчас в документе, B - второй вариант
static void LastFixSet(wchar_t *orig, wchar_t *conv, HKL from, HKL to) {
    Free(g_lfA); Free(g_lfB);
    g_lfA = conv; g_lfB = orig; g_lfHA = to; g_lfHB = from; g_lfWnd = GetForegroundWindow();
    InterlockedExchange(&g_lastValid, 1);
}
static int CaretLen(const wchar_t *s) {   // сколько раз Backspace стирает текст (CRLF - один шаг)
    int n = 0;
    for (; *s; s++) if (!(*s == L'\r' && s[1] == L'\n')) n++;
    return n;
}

static HKL FindHkl(WORD primary) {
    HKL l[32]; int n = GetKeyboardLayoutList(32, l);
    for (int i = 0; i < n; i++) if (PRIMARYLANGID(LOWORD((UINT_PTR)l[i])) == primary) return l[i];
    return NULL;
}
static WCHAR KeyChar(UINT vk, UINT scan, BOOL shift, BOOL caps, HKL hkl) {
    BYTE ks[256]; memset(ks, 0, 256);
    if (shift) ks[VK_SHIFT] = ks[VK_LSHIFT] = 0x80;
    if (caps) ks[VK_CAPITAL] = 1;
    WCHAR b[8]; int r = ToUnicodeEx(vk, scan, ks, b, 8, 4, hkl);
    return r == 1 ? b[0] : 0;
}
// Символ как если бы та же клавиша была нажата в другой раскладке.
static WCHAR ConvChar(WCHAR c, HKL src, HKL dst) {
    SHORT r = VkKeyScanExW(c, src);
    if (r == -1) return c;
    UINT vk = LOBYTE(r), sh = HIBYTE(r);
    if (sh & 6) return c;
    WCHAR o = KeyChar(vk, MapVirtualKeyExW(vk, MAPVK_VK_TO_VSC, dst), sh & 1, FALSE, dst);
    return o ? o : c;
}
// Раскладку переключаем с задержкой: иначе смена может обогнать только что отправленный Ctrl+V, и вставка не сработает.
static HKL g_swHkl; static HWND g_swWnd;
static void SwitchLayout(HKL h) {
    if (!g_layoutSwitch || !h) return;
    g_swHkl = h; g_swWnd = GetForegroundWindow();
    SetTimer(g_hwnd, TID_LAYOUT, 250, NULL);
}
static void OnLayoutTimer(void) {
    KillTimer(g_hwnd, TID_LAYOUT);
    if (g_swHkl && IsWindow(g_swWnd)) PostMessageW(g_swWnd, WM_INPUTLANGCHANGEREQUEST, 0, (LPARAM)g_swHkl);
    g_swHkl = NULL;
}
// Исправить текст, набранный не в той раскладке: последний набранный, а если его нет - выделенный.
static void FixLayout(void) {
    HKL en = FindHkl(LANG_ENGLISH), ru = FindHkl(LANG_RUSSIAN);
    if (!en || !ru) { Toast(Tr(L_T_NOLAYOUT)); return; }
    static Typed t[256];
    int n = TypedCopy(t);
    HWND fg = GetForegroundWindow();
    if (n > 0) {
        HKL cur = GetKeyboardLayout(GetWindowThreadProcessId(fg, NULL));
        HKL dst = PRIMARYLANGID(LOWORD((UINT_PTR)cur)) == LANG_RUSSIAN ? en : ru;
        int s = 0;
        if (g_layoutWord) {
            int e = n; while (e > 0 && t[e - 1].vk == VK_SPACE) e--;
            s = e; while (s > 0 && t[s - 1].vk != VK_SPACE) s--;
        }
        int cnt = n - s;
        wchar_t *out = (wchar_t *)Alloc((cnt + 1) * sizeof(wchar_t));
        for (int i = 0; i < cnt; i++) {
            const Typed &k = t[s + i];
            UINT vk = k.vk;
            if (vk < VK_NUMPAD0 || vk > VK_DIVIDE) { UINT m = MapVirtualKeyExW(k.scan, MAPVK_VSC_TO_VK, dst); if (m) vk = m; }
            WCHAR c = KeyChar(vk, k.scan, k.shift, k.caps, dst);
            out[i] = c ? c : L'?';
        }
        SendKeysN(VK_BACK, cnt, FALSE);
        PasteText(out);
        SwitchLayout(dst);
        Free(out);
        return;
    }
    if (g_lastValid && g_lfA && g_lfWnd == fg) {   // сразу после смены раскладки выделенного: возвращаем как было
        SendKeysN(VK_BACK, CaretLen(g_lfA), 0);
        PasteText(g_lfB);
        SwitchLayout(g_lfHB);
        wchar_t *t2 = g_lfA; g_lfA = g_lfB; g_lfB = t2;
        HKL h = g_lfHA; g_lfHA = g_lfHB; g_lfHB = h;
        return;
    }
    BOOL line = FALSE;
    wchar_t *sel = GrabSelection(&line);
    if (line && sel) {   // выделения не было, редактор скопировал строку целиком: убираем перевод строки и выделяем строку, чтобы вставка её заменила
        int n = lstrlenW(sel);
        while (n && (sel[n - 1] == L'\n' || sel[n - 1] == L'\r')) sel[--n] = 0;
        if (n) { SendKeysN(VK_END, 1, 0); SendKeysN(VK_HOME, 2, VK_SHIFT); }
    }
    if (!sel || !*sel) { Free(sel); Toast(Tr(L_T_NOLAYTXT)); return; }
    int up = 0, letters = 0;
    for (wchar_t *p = sel; *p; p++) { if (IsCharUpperW(*p)) { up++; letters++; } else if (IsCharLowerW(*p)) letters++; }
    if (letters >= 2 && up * 2 > letters) {   // больше половины букв заглавные (CapsLock): сначала только регистр, раскладку - вторым нажатием
        CharLowerBuffW(sel, lstrlenW(sel));
        int cl = CaretLen(sel);
        PasteText(sel);
        SendKeysN(VK_LEFT, cl, VK_SHIFT);       // снова выделить, чтобы повторное нажатие поменяло раскладку
        InterlockedExchange(&g_lastValid, 0);
        Free(sel);
        return;
    }
    int cyr = 0, lat = 0;
    for (wchar_t *p = sel; *p; p++) { if (*p >= 0x400 && *p <= 0x4FF) cyr++; else if ((*p | 32) >= L'a' && (*p | 32) <= L'z') lat++; }
    HKL from = cyr > lat ? ru : en, to = cyr > lat ? en : ru;
    wchar_t *orig = Dup(sel);
    for (wchar_t *p = sel; *p; p++) *p = ConvChar(*p, from, to);
    PasteText(sel);
    SwitchLayout(to);
    if (lstrcmpW(orig, sel)) LastFixSet(orig, sel, from, to);   // владение строками переходит к LastFixSet
    else { Free(orig); Free(sel); }
}

static void CopyToBuf(int n) {
    BYTE *img = NULL; DWORD il = 0;
    wchar_t *t = GrabSelection(NULL, &img, &il);
    if ((!t || !*t) && !img) { Free(t); t = NULL; img = ImgNs::ClipPng(&il); }       // ничего не скопировалось - берём картинку, уже лежащую в буфере обмена
    if (!t || !*t) {
        Free(t);
        if (!img) { Toast(Tr(L_T_NOSEL2)); return; }
        int slot = ImgNs::FirstFree(n);
        if (!slot) { int i = AskSlot(n, 10); if (i < 0) { Free(img); return; } slot = i + 1; }
        BOOL ok = ImgNs::Put(n, slot, img, il); Free(img);
        if (ok) { g_curBuf = n; wchar_t m[64]; wsprintfW(m, Tr(L_T_TOIMG), n); Toast(m); }
        return;
    }
    Free(img);
    int len = lstrlenW(t);
    if (!BufInsert(n, t)) return;
    g_curBuf = n;
    wchar_t m[96]; wsprintfW(m, Tr(L_T_TOBUF), n, len);
    Toast(m);
}
static void PasteBuf(int n, int item) {
    if (item < 1 || item > g_bufN[n]) { wchar_t m[48]; wsprintfW(m, Tr(L_T_NOITEM), n, item); Toast(m); return; }
    PasteText(g_buf[n][item - 1]);
}
static void OpenPopup(int mode, int buf) {
    if (g_hwndPop && g_pmode == mode && (mode != PM_BUF || !buf || buf == g_curBuf)) PopupClose();
    else PopupOpen(mode, buf);
}
static void RunScriptN(int n) {                                                                // n-й скрипт папки scripts (как цифры во вкладке «Скрипты»; tmp.py не считается)
    int cnt = 0; wchar_t **a = ScrList(&cnt, g_pyDir, 6); int k = 0;
    for (int i = 0; i < cnt; i++) {
        if (!lstrcmpiW(a[i], L"tmp.py") || ++k != n) continue;
        wchar_t *q = (wchar_t *)Alloc((lstrlenW(g_pyDir) + lstrlenW(a[i]) + 3) * sizeof(wchar_t)); wsprintfW(q, L"\"%s%s\"", g_pyDir, a[i]); RunPy(q, NULL, TRUE); Free(q);
    }
    for (int i = 0; i < cnt; i++) Free(a[i]);
    Free(a);
}
static void TrayMenu(void); static BOOL g_trayOpen;
static UINT g_trayAlign;                                  // 0 - меню от курсора (клик по значку), иначе выравнивание по центру курсора (хоткей)
static void ExecBind(const Bind *b) {
    Log(L"ExecBind act=%d n=%d", b->act, b->n);
    if (b->act != A_LAYOUT) InterlockedExchange(&g_lastValid, 0);
    switch (b->act) {
    case A_COPY: CopyToBuf(b->n); break;
    case A_PASTE: PasteBuf(b->n, b->n2); break;
    case A_BUFFER: OpenPopup(PM_BUF, b->n); break;
    case A_HIST: OpenPopup(PM_HIST, 0); break;
    case A_LAUNCH: OpenPopup(PM_LAUNCH, 0); break;
    case A_SCRIPTS: OpenPopup(PM_SCRIPTS, 0); break;
    case A_RUN: RunShell(b->arg, b->dir, FALSE); break;
    case A_ADMIN: RunShell(b->arg, b->dir, TRUE); break;
    case A_PY: RunPy(b->arg, b->dir); break;
    case A_PYRUN: RunPySelection(); break;
    case A_TOPMOST: ToggleTopmost(); break;
    case A_TOTRAY: HideToTray(); break;
    case A_LAYOUT: FixLayout(); break;
    case A_WEBCAM: CamOpen(); break;
    case A_STOPWATCH: TmToggle(1); break;
    case A_TIMER: if (b->n > 0) TmStartFor(b->n); else { int saved = g_tmCurrent; g_tmCurrent = 0; TmToggle(2); g_tmCurrent = saved; } break;
    case A_DRAW: DrawOpen(); break;
    case A_PICKER: PickerOpen(); break;
    case A_RECORD: RecOpen(); break;
    case A_VOL: VolToggle(); break;
    case A_VOLSET: VolOpen(); break;
    case A_DUP: DupToggle(); break;
    case A_PHVERT: PhVertToggle(); break;
    case A_MACRO: MacroToggle(b->mods); break;
    case A_RECORDS: OpenPopup(PM_RECORDS, 0); break;
    case A_AUDIO: RecAudioOpen(); break;
    case A_CUTTER: CutOpen(b->arg[0] ? b->arg : NULL); break;
    case A_VOICE: VoiceToggle(); break;
    case A_VOICECMD: VoiceCmdToggle(); break;
    case A_CALENDAR: CalAction(b->arg); break;
    case A_TRAYMENU: if (g_trayOpen) { EndMenu(); break; } if (RecBusy()) { RecMark(); break; } g_trayAlign = TPM_CENTERALIGN | TPM_VCENTERALIGN; TrayMenu(); break;     // во время записи этот хоткей ставит метку дубля
    case A_TAKE: RecMark(); break;
    case A_EXIT: ExitTrace(L"action exit"); DestroyWindow(g_hwnd); break;
    case A_KILL: GuardKillSpec(b->arg); break;
    case A_SCRIPTN: RunScriptN(b->n); break;
    case A_SCENE: RecScene(b->n); break;
    case A_SCENEBTN: RecSceneBtn(b->n); break;
    case A_PAUSE: InterlockedExchange(&g_paused, !g_paused); Toast(g_paused ? Tr(L_T_PAUSED) : Tr(L_T_WORKING)); break;
    }
}
static void ExecSpec(const wchar_t *spec) {
    Bind b; memset(&b, 0, sizeof b);
    if (ParseAction(spec, &b)) { ExecBind(&b); }
    Free(b.arg); Free(b.dir);
}

/* ---------- расписание ---------- */
static ULONGLONG SchNow(void) {
    SYSTEMTIME st; GetLocalTime(&st); FILETIME ft; SystemTimeToFileTime(&st, &ft);
    return (((ULONGLONG)ft.dwHighDateTime << 32) | ft.dwLowDateTime) / 10000000ULL;
}
static void SchYmd(ULONGLONG day, int *y, int *m, int *dd) {
    ULONGLONG t = day * 86400ULL * 10000000ULL; FILETIME ft; ft.dwLowDateTime = (DWORD)t; ft.dwHighDateTime = (DWORD)(t >> 32);
    SYSTEMTIME st; FileTimeToSystemTime(&ft, &st); *y = st.wYear; *m = st.wMonth; *dd = st.wDay;
}
static int SchDim(int y, int m) {
    static const int D[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    return m == 2 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0) ? 29 : D[m - 1];
}
static int SchN(const wchar_t *s, int n) { int v = 0; for (int i = 0; i < n; i++) { if (s[i] < L'0' || s[i] > L'9') return -1; v = v * 10 + (s[i] - L'0'); } return v; }
static ULONGLONG SchDate(const wchar_t *s) {                                           // ГГГГ-ММ-ДД -> номер дня (0 - не дата)
    if (lstrlenW(s) != 10 || s[4] != L'-' || s[7] != L'-') return 0;
    int y = SchN(s, 4), m = SchN(s + 5, 2), dd = SchN(s + 8, 2);
    if (y < 1970 || m < 1 || m > 12 || dd < 1 || dd > SchDim(y, m)) return 0;
    SYSTEMTIME st; memset(&st, 0, sizeof st); st.wYear = (WORD)y; st.wMonth = (WORD)m; st.wDay = (WORD)dd;
    FILETIME ft; if (!SystemTimeToFileTime(&st, &ft)) return 0;
    return (((ULONGLONG)ft.dwHighDateTime << 32) | ft.dwLowDateTime) / 10000000ULL / 86400ULL;
}
static int SchTime(const wchar_t *s) {                                                 // ЧЧ:ММ -> секунды от полуночи, -1 - не время
    int h = 0, m = 0, n = 0;
    while (*s >= L'0' && *s <= L'9' && n < 2) { h = h * 10 + (*s++ - L'0'); n++; }
    if (!n || *s != L':') return -1;
    s++; n = 0;
    while (*s >= L'0' && *s <= L'9' && n < 2) { m = m * 10 + (*s++ - L'0'); n++; }
    if (n != 2 || *s || h > 23 || m > 59) return -1;
    return h * 3600 + m * 60;
}
static LONGLONG SchDur(const wchar_t *s) {                                             // 30s 5m 2h 1d 1w (без буквы - минуты) -> секунды, -1 - ошибка
    LONGLONG n = 0; int k = 0;
    while (*s >= L'0' && *s <= L'9') { n = n * 10 + (*s++ - L'0'); k++; }
    if (!k) return -1;
    if (!*s || !lstrcmpiW(s, L"m") || !lstrcmpiW(s, L"min")) return n * 60;
    if (!lstrcmpiW(s, L"s") || !lstrcmpiW(s, L"sec")) return n;
    if (!lstrcmpiW(s, L"h") || !lstrcmpiW(s, L"hr")) return n * 3600;
    if (!lstrcmpiW(s, L"d")) return n * 86400;
    if (!lstrcmpiW(s, L"w")) return n * 604800;
    return -1;
}
static int SchWd(const wchar_t *s) {
    static const wchar_t *K[7] = {L"mon", L"tue", L"wed", L"thu", L"fri", L"sat", L"sun"};
    for (int i = 0; i < 7; i++) if (!lstrcmpiW(s, K[i])) return i;
    return -1;
}
static BOOL SchDays(wchar_t *s, Sch *e) {                                              // список через запятую: дни недели, диапазоны, weekdays/weekends/daily, числа 1-31, last
    for (wchar_t *p = s; *p; ) {
        wchar_t *q = p; while (*q && *q != L',') q++;
        wchar_t sv = *q; *q = 0; BOOL ok = TRUE; int a;
        if (!lstrcmpiW(p, L"weekdays")) e->wmask |= 0x1F;
        else if (!lstrcmpiW(p, L"weekends")) e->wmask |= 0x60;
        else if (!lstrcmpiW(p, L"daily")) e->wmask |= 0x7F;
        else if (!lstrcmpiW(p, L"last")) e->dmask |= 1;
        else if (lstrlenW(p) == 7 && p[3] == L'-') {
            wchar_t x[4], y[4]; memcpy(x, p, 3 * sizeof(wchar_t)); x[3] = 0; memcpy(y, p + 4, 3 * sizeof(wchar_t)); y[3] = 0;
            int wa = SchWd(x), wb = SchWd(y);
            if (wa < 0 || wb < 0) ok = FALSE; else for (int i = wa; ; i = (i + 1) % 7) { e->wmask |= 1u << i; if (i == wb) break; }
        } else if ((a = SchWd(p)) >= 0) e->wmask |= 1u << a;
        else { int n = SchN(p, lstrlenW(p)); if (n >= 1 && n <= 31 && lstrlenW(p) <= 2) e->dmask |= 1u << n; else ok = FALSE; }
        *q = sv; if (!ok) return FALSE;
        p = *q ? q + 1 : q;
    }
    return TRUE;
}
static BOOL SchTimes(wchar_t *s, Sch *e) {
    for (wchar_t *p = s; *p; ) {
        wchar_t *q = p; while (*q && *q != L',') q++;
        wchar_t sv = *q; *q = 0; int t = SchTime(p); *q = sv;
        if (t < 0 || e->nat >= 12) return FALSE;
        e->at[e->nat++] = t; p = *q ? q + 1 : q;
    }
    return TRUE;
}
static void SchTrim(wchar_t *s) {
    int n = lstrlenW(s); while (n > 0 && (s[n - 1] == L' ' || s[n - 1] == L'\t')) s[--n] = 0;
    int k = 0; while (s[k] == L' ' || s[k] == L'\t') k++;
    if (k) memmove(s, s + k, (n - k + 1) * sizeof(wchar_t));
}
static BOOL SchParse(Sch *e) {
    wchar_t buf[256]; lstrcpynW(buf, e->when, 256);
    wchar_t *t[24]; int n = 0;
    for (wchar_t *p = buf; *p && n < 24; ) {
        while (*p == L' ' || *p == L'\t') p++;
        if (!*p) break;
        t[n++] = p; while (*p && *p != L' ' && *p != L'\t') p++;
        if (*p) *p++ = 0;
    }
    e->off = FALSE; e->ev = 0; e->kind = -1; e->N = 1; e->nat = 0; e->winFrom = e->winTo = -1; e->delay = 0; e->catchup = FALSE; e->wmask = e->dmask = 0; e->weeks = FALSE; e->step = 0; e->times = 0; e->untilT = 0; e->stopCode = -1;
    for (int i = 0; i < n; i++) {
        wchar_t *w = t[i], *nx = i + 1 < n ? t[i + 1] : NULL;
        if (!lstrcmpiW(w, L"every")) {
            if (!nx) return FALSE;
            i++;
            const wchar_t *u = nx; int c = 0, k = 0;
            while (*u >= L'0' && *u <= L'9') { c = c * 10 + (*u++ - L'0'); k++; }
            if (!k) c = 1;
            if (c < 1) return FALSE;
            e->N = c;
            if (!lstrcmpiW(u, L"s") || !lstrcmpiW(u, L"sec")) { e->kind = 0; e->step = c; }
            else if (!lstrcmpiW(u, L"m") || !lstrcmpiW(u, L"min") || !lstrcmpiW(u, L"minute")) { e->kind = 0; e->step = c * 60ULL; }
            else if (!lstrcmpiW(u, L"h") || !lstrcmpiW(u, L"hr") || !lstrcmpiW(u, L"hour")) { e->kind = 0; e->step = c * 3600ULL; }
            else if (!lstrcmpiW(u, L"d") || !lstrcmpiW(u, L"day")) { e->kind = 1; e->weeks = FALSE; }
            else if (!lstrcmpiW(u, L"w") || !lstrcmpiW(u, L"wk") || !lstrcmpiW(u, L"week")) { e->kind = 1; e->weeks = TRUE; }
            else if (!lstrcmpiW(u, L"mo") || !lstrcmpiW(u, L"month")) e->kind = 2;
            else return FALSE;
        } else if (!lstrcmpiW(w, L"daily")) { e->kind = 1; e->weeks = FALSE; e->N = 1; }
        else if (!lstrcmpiW(w, L"monthly")) { e->kind = 2; e->N = 1; }
        else if (!lstrcmpiW(w, L"once")) {
            e->kind = 3; ULONGLONG day = 0; int tod = 0;
            while (nx) {
                ULONGLONG dd = SchDate(nx); int tt = SchTime(nx);
                if (dd) day = dd; else if (tt >= 0) tod = tt; else break;
                i++; nx = i + 1 < n ? t[i + 1] : NULL;
            }
            if (!day) day = SchNow() / 86400ULL;
            e->onceT = day * 86400ULL + tod;
        } else if (!lstrcmpiW(w, L"at")) { if (!nx || !SchTimes(nx, e)) return FALSE; i++; }
        else if (!lstrcmpiW(w, L"from")) {
            if (i + 3 >= n || lstrcmpiW(t[i + 2], L"to")) return FALSE;
            e->winFrom = SchTime(nx); e->winTo = SchTime(t[i + 3]);
            if (e->winFrom < 0 || e->winTo < 0) return FALSE;
            i += 3;
        } else if (!lstrcmpiW(w, L"delay")) { LONGLONG v = nx ? SchDur(nx) : -1; if (v < 0) return FALSE; e->delay = (int)v; i++; }
        else if (!lstrcmpiW(w, L"catchup")) e->catchup = TRUE;
        else if (!lstrcmpiW(w, L"times")) { int v = nx ? SchN(nx, lstrlenW(nx)) : -1; if (v < 1) return FALSE; e->times = v; i++; }
        else if (!lstrcmpiW(w, L"until") && nx && !lstrcmpiW(nx, L"exit")) {
            int v = i + 2 < n ? SchN(t[i + 2], lstrlenW(t[i + 2])) : -1; if (v < 0) return FALSE;
            e->stopCode = v; i += 2;
        } else if (!lstrcmpiW(w, L"until")) {
            ULONGLONG dd = nx ? SchDate(nx) : 0; if (!dd) return FALSE;
            i++; int tt = i + 1 < n ? SchTime(t[i + 1]) : -1; if (tt >= 0) i++;
            e->untilT = dd * 86400ULL + (tt >= 0 ? (ULONGLONG)tt : 86399ULL);
        }
        else if (!lstrcmpiW(w, L"off")) e->off = TRUE;
        else if (!lstrcmpiW(w, L"on")) {
            if (!nx) return FALSE;
            i++;
            if (!lstrcmpiW(nx, L"start")) e->ev = SE_START;
            else if (!lstrcmpiW(nx, L"unlock")) e->ev = SE_UNLOCK;
            else if (!lstrcmpiW(nx, L"lock")) e->ev = SE_LOCK;
            else if (!lstrcmpiW(nx, L"wake")) e->ev = SE_WAKE;
            else if (!lstrcmpiW(nx, L"ac")) e->ev = SE_AC;
            else if (!lstrcmpiW(nx, L"battery")) e->ev = SE_BATT;
            else if (!lstrcmpiW(nx, L"idle")) {
                LONGLONG v = i + 1 < n ? SchDur(t[i + 1]) : -1;
                if (v < 1) return FALSE;
                e->ev = SE_IDLE; e->idleSec = (int)v; i++;
            } else if (!SchDays(nx, e)) return FALSE;
        } else {
            if (!SchDays(w, e)) return FALSE;
            if (e->kind < 0) { e->kind = 1; e->weeks = TRUE; e->N = 1; }
        }
    }
    if (!e->ev && e->kind < 0) return FALSE;
    if (!e->ev && e->kind == 0 && e->step < 5) return FALSE;
    if (!e->nat && e->kind >= 1 && e->kind <= 2) { e->at[0] = 0; e->nat = 1; }
    for (int i = 1; i < e->nat; i++) { int x = e->at[i], j = i - 1; while (j >= 0 && e->at[j] > x) { e->at[j + 1] = e->at[j]; j--; } e->at[j + 1] = x; }
    return TRUE;
}
static void SchAdd(const wchar_t *k, const wchar_t *v) {
    if (g_nsch >= SCH_MAX) return;
    Sch *e = &g_sch[g_nsch]; memset(e, 0, sizeof *e);
    lstrcpynW(e->name, k, 64);
    const wchar_t *bar = v; while (*bar && *bar != L'|') bar++;
    e->when = DupN(v, (int)(bar - v)); SchTrim(e->when);
    e->what = Dup(*bar ? bar + 1 : L""); SchTrim(e->what);
    e->ok = *e->what && SchParse(e);
    g_nsch++;
}
static void SchClear(void) {
    for (int i = 0; i < g_nsch; i++) { Free(g_sch[i].when); Free(g_sch[i].what); }
    g_nsch = 0;
}
static BOOL SchQual(const Sch *e, ULONGLONG d, ULONGLONG base) {                        // подходит ли день d (номер дня) под правило
    int wd = (int)(d % 7);                                                              // 1601-01-01 - понедельник
    if (e->kind == 1) {
        if (e->weeks) {
            LONGLONG df = (LONGLONG)(d / 7) - (LONGLONG)(base / 7);
            if (((df % e->N) + e->N) % e->N) return FALSE;
            return e->wmask ? ((e->wmask >> wd) & 1) != 0 : wd == (int)(base % 7);
        }
        LONGLONG df = (LONGLONG)d - (LONGLONG)base;
        if (((df % e->N) + e->N) % e->N) return FALSE;
        return !e->wmask || ((e->wmask >> wd) & 1);
    }
    int y, m, dd, by, bm, bd; SchYmd(d, &y, &m, &dd); SchYmd(base, &by, &bm, &bd);
    LONGLONG df = (LONGLONG)(y * 12 + m) - (LONGLONG)(by * 12 + bm);
    if (((df % e->N) + e->N) % e->N) return FALSE;
    if (e->wmask && !((e->wmask >> wd) & 1)) return FALSE;
    if (!e->dmask) return dd == 1;
    return ((e->dmask >> dd) & 1) || ((e->dmask & 1) && dd == SchDim(y, m));
}
static ULONGLONG SchClamp(const Sch *e, ULONGLONG c) {                                  // для every Nm/Nh: окно from..to и дни on
    for (int i = 0; i < 800; i++) {
        ULONGLONG d = c / 86400ULL; int tod = (int)(c % 86400ULL);
        BOOL day = !e->wmask || ((e->wmask >> (d % 7)) & 1);
        if (day && (e->winFrom < 0 || (tod >= e->winFrom && tod <= e->winTo))) return c;
        if (day && e->winFrom >= 0 && tod < e->winFrom) c = d * 86400ULL + e->winFrom;
        else c = (d + 1) * 86400ULL + (e->winFrom >= 0 ? e->winFrom : 0);
    }
    return 0;
}
static ULONGLONG SchNext(const Sch *e, ULONGLONG from) {                                // ближайший запуск строго после from (0 - больше не будет)
    if (e->ev) return 0;
    if (e->kind == 3) return e->last >= e->onceT ? 0 : e->onceT;
    if (e->kind == 0) return SchClamp(e, e->last ? e->last + e->step : from + e->step);
    ULONGLONG base = (e->last ? e->last : from) / 86400ULL, d0 = from / 86400ULL;
    for (ULONGLONG d = d0; d < d0 + 800; d++) {
        if (!SchQual(e, d, base)) continue;
        for (int k = 0; k < e->nat; k++) { ULONGLONG c = d * 86400ULL + e->at[k]; if (c > from) return c; }
    }
    return 0;
}
static ULONGLONG SchNextU(const Sch *e, ULONGLONG from) {                              // SchNext с учётом until
    ULONGLONG n = SchNext(e, from);
    return e->untilT && n > e->untilT ? 0 : n;
}
static void SchU64(ULONGLONG v, wchar_t *o) {
    wchar_t t[24]; int n = 0, k = 0;
    do { t[n++] = L'0' + (wchar_t)(v % 10); v /= 10; } while (v);
    while (n) o[k++] = t[--n];
    o[k] = 0;
}
static void SchSave(void) {                                                             // memory\schedule.state: имя, время последнего запуска
    Buf b = {0};
    for (int i = 0; i < g_nsch; i++) {
        Sch *e = &g_sch[i]; if (!e->last && !e->runs) continue;
        wchar_t num[24], rn[24]; SchU64(e->last, num); SchU64((ULONGLONG)e->runs, rn);
        BufAdd(&b, e->name); BufAdd(&b, L"\t"); BufAdd(&b, num); BufAdd(&b, L"\t"); BufAdd(&b, rn); BufAdd(&b, L"\n");
    }
    wchar_t p[MAX_PATH]; MemPath(p, L"schedule.state"); WriteText(p, b.p ? b.p : L""); Free(b.p);
}
static void SchLoad(void) {
    wchar_t p[MAX_PATH]; MemPath(p, L"schedule.state"); DWORD sz = 0; BYTE *raw = ReadAll(p, &sz);
    if (!raw) return;
    wchar_t *t = FromUtf8((char *)raw, sz); Free(raw);
    for (wchar_t *ln = t; *ln; ) {
        wchar_t *e1 = ln; while (*e1 && *e1 != L'\n') e1++;
        wchar_t sv = *e1; *e1 = 0;
        wchar_t *t1 = ln; while (*t1 && *t1 != L'\t') t1++;
        if (*t1) {
            *t1++ = 0; wchar_t *t2 = t1; while (*t2 && *t2 != L'\t') t2++;
            int r = 0; if (*t2) { *t2++ = 0; for (wchar_t *q = t2; *q >= L'0' && *q <= L'9'; q++) r = r * 10 + (*q - L'0'); }
            ULONGLONG v = 0; for (wchar_t *q = t1; *q >= L'0' && *q <= L'9'; q++) v = v * 10 + (*q - L'0');
            for (int i = 0; i < g_nsch; i++) if (!lstrcmpiW(g_sch[i].name, ln)) { g_sch[i].last = v; g_sch[i].runs = r; }
        }
        if (!sv) break;
        ln = e1 + 1;
    }
    Free(t);
}
static void SchFinish(void) {
    SchLoad();
    ULONGLONG now = SchNow(); g_schBad[0] = 0;
    for (int i = 0; i < g_nsch; i++) {
        Sch *e = &g_sch[i]; e->idleFired = FALSE; e->pend = 0; e->next = 0;
        if (!e->ok) { if (!g_schBad[0]) lstrcpynW(g_schBad, e->name, 64); continue; }
        if (!e->ev && e->kind != 3 && !e->last) e->last = now;                          // начало отсчёта (интервал и «каждые N дней» держатся и после перезапуска)
        if (!e->ev) e->next = SchNextU(e, e->last ? e->last : now);
        if (e->untilT && (e->ev ? now > e->untilT : !e->next)) e->off = TRUE;          // срок вышел (в ini слово off ставит SchStop при работе)
    }
    SchSave();
}
static void SchBadToast(void) {
    if (!g_schBad[0]) return;
    wchar_t m[160]; wsprintfW(m, Tr(L_SCH_BAD), g_schBad); g_schBad[0] = 0; Toast(m);
}
static void SchIniOff(const wchar_t *name, BOOL off);
static void SchStop(Sch *e) {                                                           // конец по times / until: выключить задание (off в ini), счётчик с нуля
    e->off = TRUE; e->runs = 0; e->next = 0; e->pend = 0;
    SchIniOff(e->name, TRUE); SchSave();
    wchar_t m[160]; wsprintfW(m, Tr(L_SCH_END), e->name); Toast(m);
}
static void SchStopByName(const wchar_t *name) {                                         // скрипт вернул код until exit
    for (int i = 0; i < g_nsch; i++) if (!g_sch[i].off && !lstrcmpiW(g_sch[i].name, name)) { SchStop(&g_sch[i]); return; }
}
static void SchRun(Sch *e, ULONGLONG now) {
    if (g_modal || g_menuOpen) { e->pend = now + 5; return; }                          // открыт диалог или меню трея: клавиши ушли бы в них - следующий такт
    e->pend = 0;
    Bind b; memset(&b, 0, sizeof b);
    if (g_locked && ParseAction(e->what, &b) && b.act == A_PY && b.arg) {               // запись (макрос) не выполнить на заблокированном экране - ждём разблокировки
        wchar_t path[MAX_PATH];
        if (FindTarget(b.arg, NULL, FALSE, path) && InDir(path, g_recDir)) { Free(b.arg); Free(b.dir); e->pend = now + 20; return; }
    }
    Free(b.arg); Free(b.dir);
    wchar_t m[160]; wsprintfW(m, Tr(L_SCH_RUN), e->name); Toast(m);
    if (e->stopCode >= 0) { lstrcpyW(g_schWatchName, e->name); g_schWatchCode = e->stopCode; }
    g_noGrab = TRUE; g_noFg = TRUE; ExecSpec(e->what); g_noFg = FALSE; g_noGrab = FALSE;
    g_schWatchName[0] = 0; g_schWatchCode = -1;
    if (e->times && e->runs >= e->times) SchStop(e);
}
static void SchTrig(Sch *e, ULONGLONG now) {
    if (e->pend) return;
    if (e->untilT && now > e->untilT) { SchStop(e); return; }
    e->last = now; e->runs++; SchSave();
    if (e->delay > 0) e->pend = now + e->delay; else SchRun(e, now);
}
static void SchEvent(int ev) {
    if (!g_schOn) return;
    ULONGLONG now = SchNow();
    for (int i = 0; i < g_nsch; i++) if (g_sch[i].ok && !g_sch[i].off && g_sch[i].ev == ev) SchTrig(&g_sch[i], now);
}
static void SchTick(void) {
    if (!g_schOn || !g_nsch) return;
    ULONGLONG now = SchNow();
    LASTINPUTINFO li; li.cbSize = sizeof li; int idle = 0;
    if (GetLastInputInfo(&li)) idle = (int)((GetTickCount() - li.dwTime) / 1000);
    for (int i = 0; i < g_nsch; i++) {
        Sch *e = &g_sch[i]; if (!e->ok || e->off) continue;
        if (e->pend) { if (now >= e->pend) SchRun(e, now); continue; }
        if (e->ev == SE_IDLE) {
            if (idle >= e->idleSec) { if (!e->idleFired) { e->idleFired = TRUE; SchTrig(e, now); } } else e->idleFired = FALSE;
        } else if (!e->ev && e->next && now >= e->next) {
            BOOL missed = now - e->next > 90;                                           // время прошло, пока компьютер спал или был выключен
            if (!missed || e->catchup) SchTrig(e, now);
            else { if (e->kind == 0 || e->kind == 3) e->last = now; SchSave(); }
            if (e->off) continue;                                                       // SchRun выключил задание по times
            e->next = SchNextU(e, now);
            if (!e->next && e->untilT) SchStop(e);
        }
    }
}
static void SchFmt(ULONGLONG s, wchar_t *o) {
    ULONGLONG t = s * 10000000ULL; FILETIME ft; ft.dwLowDateTime = (DWORD)t; ft.dwHighDateTime = (DWORD)(t >> 32);
    SYSTEMTIME st; FileTimeToSystemTime(&ft, &st);
    wsprintfW(o, L"%02d.%02d %02d:%02d", st.wDay, st.wMonth, st.wHour, st.wMinute);
}
static HMENU SchMenu(void) {                                                            // ids 899 (всё сразу) и 900.. (каждое задание)
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING | (g_schOn ? MF_CHECKED : 0), 899, Tr(L_SCH_ON));
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    if (!g_nsch) AppendMenuW(m, MF_STRING | MF_GRAYED, 0, Tr(L_SCH_NONE));
    for (int i = 0; i < g_nsch; i++) {
        Sch *e = &g_sch[i]; wchar_t t[200], inf[48];
        if (!e->ok) lstrcpyW(inf, L"?");
        else if (e->ev || !e->next) lstrcpynW(inf, e->ev ? e->when : L"-", 28);
        else SchFmt(e->next, inf);
        wsprintfW(t, L"%s\t%s", e->name, inf);
        AppendMenuW(m, MF_STRING | (e->off ? 0 : MF_CHECKED) | (e->ok ? 0 : MF_GRAYED), 900 + i, t);
    }
    return m;
}
static void SchIniOff(const wchar_t *name, BOOL off) {                                  // слово off в начале условия строки задания в ini
    DWORD sz = 0; BYTE *raw = ReadAll(g_ini, &sz); if (!raw) return;
    wchar_t *t = FromUtf8((char *)raw, sz); Free(raw);
    Buf out = {0}; BOOL inSect = FALSE; int klen = lstrlenW(name);
    wchar_t *p = t;
    while (*p) {
        wchar_t *ls = p; while (*p && *p != L'\n') p++;
        wchar_t *le = p; if (*p) p++;
        wchar_t *ce = le; if (ce > ls && ce[-1] == L'\r') ce--;
        wchar_t *a = ls; while (a < ce && (*a == L' ' || *a == L'\t')) a++;
        if (a < ce && *a == L'[') {
            wchar_t *r = a + 1, *rs = r; while (r < ce && *r != L']') r++;
            inSect = (r - rs) == 8 && CompareStringOrdinal(rs, 8, L"Schedule", 8, TRUE) == CSTR_EQUAL;
        } else if (inSect && a < ce && *a != L';' && *a != L'#') {
            wchar_t *eq = a; while (eq < ce && *eq != L'=') eq++;
            if (eq < ce) {
                wchar_t *ke = eq; while (ke > a && (ke[-1] == L' ' || ke[-1] == L'\t')) ke--;
                if ((ke - a) == klen && CompareStringOrdinal(a, klen, name, klen, TRUE) == CSTR_EQUAL) {
                    wchar_t *v = eq + 1; while (v < ce && (*v == L' ' || *v == L'\t')) v++;
                    BOOL has = ce - v >= 3 && CompareStringOrdinal(v, 3, L"off", 3, TRUE) == CSTR_EQUAL && (v + 3 == ce || v[3] == L' ' || v[3] == L'\t');
                    if (off && !has) { BufAdd(&out, ls, (int)(eq + 1 - ls)); BufAdd(&out, L"off "); BufAdd(&out, v, (int)(p - v)); continue; }
                    if (!off && has) { wchar_t *u = v + 3; while (u < ce && (*u == L' ' || *u == L'\t')) u++; BufAdd(&out, ls, (int)(eq + 1 - ls)); BufAdd(&out, u, (int)(p - u)); continue; }
                }
            }
        }
        BufAdd(&out, ls, (int)(p - ls));
    }
    if (out.p) WriteText(g_ini, out.p);
    Free(out.p); Free(t);
}
static void SchCmd(int c) {
    if (c == 899) { g_schOn = !g_schOn; IniSet(L"Schedule", L"Enabled", g_schOn ? L"1" : L"0"); return; }
    int i = c - 900; if (i < 0 || i >= g_nsch) return;
    Sch *e = &g_sch[i]; e->off = !e->off; SchIniOff(e->name, e->off);
    if (!e->off && !e->ev) { ULONGLONG now = SchNow(); if (e->kind == 0 || e->kind == 3) e->last = now; e->next = SchNextU(e, now); }
    SchSave();
}

/* ---------- popup key handling ---------- */
static void RunFile(const wchar_t *path) {                                            // файл из папки runs: стандартной программой Windows; ps1 - через PowerShell
    if (EndsI(path, L".ps1")) { wchar_t *q = (wchar_t *)Alloc((lstrlenW(path) + 3) * sizeof(wchar_t)); wsprintfW(q, L"\"%s\"", path); RunPy(q, NULL, TRUE); Free(q); return; }
    wchar_t dir[MAX_PATH]; lstrcpynW(dir, path, MAX_PATH); int l = lstrlenW(dir); while (l > 0 && dir[l - 1] != L'\\') l--; dir[l] = 0;
    if ((INT_PTR)ShellExecuteW(NULL, L"open", path, NULL, dir, SW_SHOWNORMAL) <= 32) { wchar_t m[200]; wsprintfW(m, Tr(L_T_RUNFAIL), path); Toast(m); }
}
static void PopupChoose(int vi) {
    if (vi < 0 || vi >= g_nvis) return;
    Row *r = &g_rows[g_vis[vi]];
    int mode = g_pmode; BOOL isRun = mode == PM_LAUNCH && !r->act && r->ref >= g_nlaunch;
    wchar_t *text = Dup((mode == PM_SCRIPTS || mode == PM_RECORDS) && !r->act ? g_scrNames[r->ref] : r->text);
    int bact = r->act; wchar_t *bdir = r->dir ? Dup(r->dir) : NULL;
    PopupClose();
    if (bact) { Bind b; memset(&b, 0, sizeof b); b.act = bact; b.arg = text; b.dir = bdir; ExecBind(&b); Free(bdir); Free(text); return; }
    if (isRun) RunFile(text);
    else if (mode == PM_LAUNCH) ExecSpec(text);
    else if (mode == PM_SCRIPTS) { wchar_t *q = (wchar_t *)Alloc((lstrlenW(text) + 3) * sizeof(wchar_t)); wsprintfW(q, L"\"%s\"", text); RunPy(q, NULL, TRUE); Free(q); }
    else if (mode == PM_RECORDS) { wchar_t *q = (wchar_t *)Alloc((lstrlenW(text) + lstrlenW(g_recDir) + 3) * sizeof(wchar_t)); wsprintfW(q, L"\"%s%s\"", g_recDir, text); RunPy(q, NULL, FALSE); Free(q); }
    else PasteText(text);
    Free(text);
}
static void PopupCutSelected(void) {                                                 // Ctrl+E в «Записях»: открыть запись в редакторе
    if (g_sel < 0 || g_sel >= g_nvis) return;
    Row *r = &g_rows[g_vis[g_sel]];
    if (r->act) return;
    wchar_t path[MAX_PATH]; lstrcpynW(path, g_recDir, MAX_PATH); Cat(path, MAX_PATH, g_scrNames[r->ref]);
    PopupClose(); CutOpen(path);
}
static BOOL FindTarget(const wchar_t *cmd, const wchar_t *dir, BOOL script, wchar_t *out) {   // файл, который запускает команда (для Shift+Enter)
    wchar_t *s = Dup(SkipNotify(cmd)), *file, *par; SplitCmd(s, &file, &par);
    if (script) {                                                                     // python x.py / powershell -File x.ps1: берём сам скрипт, а не интерпретатор
        wchar_t *q = par; while (*q) { wchar_t *f2, *p2; SplitCmd(q, &f2, &p2); if (*f2 && *f2 != L'-') { file = f2; break; } q = p2; }
    }
    wchar_t ex[MAX_PATH]; ExpandEnvironmentStringsW(file, ex, MAX_PATH);
    BOOL ok = FALSE, isAbs = (ex[1] == L':' || ex[0] == L'\\');
    wchar_t t[MAX_PATH];
    if (isAbs) { lstrcpynW(out, ex, MAX_PATH); ok = GetFileAttributesW(out) != INVALID_FILE_ATTRIBUTES; }
    else {
        const wchar_t *bases[4] = {dir && *dir ? dir : NULL, g_pyDir, g_runDir, g_recDir};
        for (int i = 0; i < 4 && !ok; i++) if (bases[i]) { lstrcpynW(t, bases[i], MAX_PATH); { int l = lstrlenW(t); if (l && t[l - 1] != L'\\') Cat(t, MAX_PATH, L"\\"); } Cat(t, MAX_PATH, ex); if (GetFileAttributesW(t) != INVALID_FILE_ATTRIBUTES) { lstrcpynW(out, t, MAX_PATH); ok = TRUE; } }
        if (!ok) { wchar_t *fp; if (SearchPathW(NULL, ex, L".exe", MAX_PATH, t, &fp)) { lstrcpynW(out, t, MAX_PATH); ok = TRUE; } }
    }
    Free(s);
    if (!ok && script) return FindTarget(cmd, dir, FALSE, out);                       // скрипта нет - показываем сам интерпретатор
    return ok;
}
static BOOL NppPath(wchar_t *out) {                                                   // Notepad++, если установлен
    static wchar_t cache[MAX_PATH]; static int st;                                  // 0 - не искали, 1 - нашли, 2 - нет
    if (!st) {
        st = 2; wchar_t t[MAX_PATH]; DWORD n = sizeof t;
        if (RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\App Paths\\notepad++.exe", NULL, RRF_RT_REG_SZ, NULL, t, &n) == ERROR_SUCCESS && GetFileAttributesW(t) != INVALID_FILE_ATTRIBUTES) { lstrcpynW(cache, t, MAX_PATH); st = 1; }
        static const wchar_t *kEnv[3] = {L"%ProgramFiles%\\Notepad++\\notepad++.exe", L"%ProgramFiles(x86)%\\Notepad++\\notepad++.exe", L"%LOCALAPPDATA%\\Programs\\Notepad++\\notepad++.exe"};
        for (int i = 0; i < 3 && st == 2; i++) { ExpandEnvironmentStringsW(kEnv[i], t, MAX_PATH); if (GetFileAttributesW(t) != INVALID_FILE_ATTRIBUTES) { lstrcpynW(cache, t, MAX_PATH); st = 1; } }
    }
    if (st != 1) return FALSE;
    lstrcpynW(out, cache, MAX_PATH); return TRUE;
}
static void OpenEditor(const wchar_t *path) {                                         // править файл: Notepad++, иначе Блокнот
    wchar_t np[MAX_PATH], a[MAX_PATH + 4];
    wsprintfW(a, L"\"%s\"", path);
    if (g_editor[0] && GetFileAttributesW(g_editor) != INVALID_FILE_ATTRIBUTES) ShellExecuteW(NULL, NULL, g_editor, a, NULL, SW_SHOWNORMAL);
    else if (NppPath(np)) ShellExecuteW(NULL, NULL, np, a, NULL, SW_SHOWNORMAL);
    else ShellExecuteW(NULL, NULL, L"notepad.exe", a, NULL, SW_SHOWNORMAL);
}
static BOOL RowPath(wchar_t *path) {                                                  // файл выбранной строки: скрипт, запись, файл runs или цель команды
    path[0] = 0;
    if (g_nvis <= 0 || (g_pmode != PM_LAUNCH && g_pmode != PM_SCRIPTS && g_pmode != PM_RECORDS)) return FALSE;
    Row *r = &g_rows[g_vis[g_sel]]; BOOL ok = FALSE;
    if (r->act) ok = FindTarget(r->text, r->act == A_PY ? NULL : r->dir, r->act != A_PY && IsScriptCmd(r->text), path);
    else if (g_pmode == PM_SCRIPTS || g_pmode == PM_RECORDS) { lstrcpynW(path, g_pmode == PM_RECORDS ? g_recDir : g_pyDir, MAX_PATH); Cat(path, MAX_PATH, g_scrNames[r->ref]); ok = TRUE; }
    else if (r->ref >= g_nlaunch) { lstrcpynW(path, r->text, MAX_PATH); ok = TRUE; }
    else {
        Bind b; memset(&b, 0, sizeof b);
        if (ParseAction(r->text, &b) && b.arg && (b.act == A_RUN || b.act == A_ADMIN || b.act == A_PY)) ok = FindTarget(b.arg, b.dir, b.act == A_PY || IsScriptCmd(b.arg), path);
        Free(b.arg); Free(b.dir);
    }
    return ok;
}
static void PopupReveal(void) {                                                       // Shift+Enter: показать файл программы/скрипта в проводнике
    wchar_t path[MAX_PATH]; BOOL ok = RowPath(path);
    PopupClose();
    if (!ok) { Toast(Tr(L_T_NOFILE)); return; }
    wchar_t a[MAX_PATH + 16]; wsprintfW(a, L"/select,\"%s\"", path);
    ShellExecuteW(NULL, NULL, L"explorer.exe", a, NULL, SW_SHOWNORMAL);
}
static void PopupEditFile(void) {                                                     // Ctrl+Enter: править скрипт (py, bat, cmd, ps1) или текстовый файл
    wchar_t path[MAX_PATH]; BOOL ok = RowPath(path);
    PopupClose();
    if (!ok) { Toast(Tr(L_T_NOFILE)); return; }
    if (!(EndsI(path, L".py") || EndsI(path, L".pyw") || EndsI(path, L".bat") || EndsI(path, L".cmd") || EndsI(path, L".ps1") || EndsI(path, L".dpy") || EndsI(path, L".txt") || EndsI(path, L".ini"))) { Toast(Tr(L_NOEDIT)); return; }
    OpenEditor(path);
}
static void PopupReselect(int keep) {
    BuildRows();
    g_sel = keep; if (g_sel >= g_nvis) g_sel = g_nvis - 1; if (g_sel < 0) g_sel = 0;
    PopupEnsureVisible(); PopupRedraw();
}
static void PopupDelete(void) {
    if (g_nvis <= 0) return;
    int ref = g_rows[g_vis[g_sel]].ref;
    if (g_pmode == PM_BUF) BufRemove(g_curBuf, ref);
    else if (g_pmode == PM_HIST) { HistRemove(ref); HistSave(); }
    else { if (g_pmode == PM_LAUNCH) Toast(Tr(L_T_LISTINI)); return; }
    PopupReselect(g_sel);
}
static void PopupEdit(BOOL isNew) {
    if (g_pmode == PM_LAUNCH || g_pmode == PM_SCRIPTS || g_pmode == PM_RECORDS || (!isNew && g_nvis <= 0)) return;
    int mode = g_pmode, buf = g_curBuf, ref = isNew ? -1 : g_rows[g_vis[g_sel]].ref;
    wchar_t *cur = Dup(isNew ? L"" : g_rows[g_vis[g_sel]].text);
    const wchar_t *orig = ref < 0 ? NULL : mode == PM_BUF ? g_buf[buf][ref] : g_hist[ref];
    PopupClose();
    wchar_t title[64];
    if (mode == PM_BUF) wsprintfW(title, isNew ? Tr(L_ED_NEW) : Tr(L_ED_BUF), buf, ref + 1);
    else lstrcpyW(title, Tr(L_ED_HIST));
    wchar_t *nt = EditDialog(title, cur);
    // пока диалог открыт, крутится главный цикл: копирование, расписание, пульт могли сдвинуть или вытеснить записи - номер ищем заново
    if (!isNew) ref = mode == PM_BUF ? ItemFind(g_buf[buf], g_bufN[buf], orig, cur) : ItemFind(g_hist, g_nhist, orig, cur);
    Free(cur);
    if (nt && !*nt) { Free(nt); nt = NULL; if (ref >= 0) { if (mode == PM_BUF) BufRemove(buf, ref); else { HistRemove(ref); HistSave(); } } }
    if (nt) {
        if (mode == PM_BUF) {
            if (ref < 0) BufInsert(buf, nt);
            else { Free(g_buf[buf][ref]); g_buf[buf][ref] = nt; BufSave(buf); }
        } else if (ref < 0) { if (g_histOn) HistAdd(nt); else Free(nt); }
        else { Free(g_hist[ref]); g_hist[ref] = nt; HistSave(); }
    }
    PopupOpen(mode, buf);
}
static void PopupLayout(void) {                                                       // высота окна: в буфере добавляется полоса миниатюр
    if (!g_hwndPop) return;
    g_vr = g_pmode == PM_BUF ? 10 : 10 + g_ih / g_rh;
    g_ph = g_hh + 10 * g_rh + g_prh + g_ih;
    RECT r; GetWindowRect(g_hwndPop, &r); int y = r.top;
    MONITORINFO mi; mi.cbSize = sizeof mi; GetMonitorInfoW(MonitorFromWindow(g_hwndPop, MONITOR_DEFAULTTONEAREST), &mi);
    if (y + g_ph > mi.rcWork.bottom) y = mi.rcWork.bottom - g_ph;
    if (y < mi.rcWork.top) y = mi.rcWork.top;
    SetWindowPos(g_hwndPop, HWND_TOPMOST, r.left, y, g_pw, g_ph, SWP_NOACTIVATE);
}
static void PopupSetMode(int m, int buf) {
    if (m == PM_HIST && !g_histOn) return;
    g_pmode = m; if (buf) g_curBuf = buf;
    g_nfilt = 0; g_filt[0] = 0; g_sel = g_top = 0; g_imgHot = -1;
    if (m == PM_BUF) ImgNs::ThumbsLoad(g_curBuf, (g_dark ? kDark : kLight).bg); else ImgNs::ThumbsFree();
    PopupLayout();
    BuildRows(); PopupRedraw();
}
static void PopupImg(int slot) {                                                      // вставить картинку из ячейки slot (1-10) текущего буфера
    int n = g_curBuf;
    if (!ImgNs::Has(n, slot)) { wchar_t m[64]; wsprintfW(m, Tr(L_T_NOIMG), n, slot); Toast(m); return; }
    PopupClose();
    ImgNs::Paste(n, slot);
}
static void PopupTab(int i) {
    int m = ModeOfTab(i); PopupSetMode(m, m == PM_BUF ? i + 1 : 0);
}
static void QrToggle(void) {                                                          // Num+: пункт в быстрый запуск / из него
    if (g_nvis <= 0) return;
    Row *r = &g_rows[g_vis[g_sel]];
    wchar_t *spec = RowSpec(r);
    if (!spec) { Toast(Tr(L_T_QRNO)); return; }
    int i = QrFindRow(r);
    if (i >= 0) {
        IniSet(L"QuickRun", g_qr[i].k, NULL); Free(g_qr[i].k); Free(g_qr[i].v);
        memmove(g_qr + i, g_qr + i + 1, (g_nqr - i - 1) * sizeof(KV)); g_nqr--;
        Toast(Tr(L_T_QRDEL));
    } else if (g_nqr >= 64) Toast(Tr(L_T_QRNO));
    else {
        wchar_t key[110]; const wchar_t *t = r->title;
        while (*t == L' ' || *t == L';' || *t == L'#' || *t == L'[') t++;
        int n = 0; for (; *t && n < 90; t++) key[n++] = *t == L'=' ? L'-' : *t;
        while (n > 0 && key[n - 1] == L' ') n--;
        if (!n) { lstrcpyW(key, L"item"); n = 4; }
        key[n] = 0;
        for (int dup = 2, again = 1; again; dup++) {                                  // имя уникально: по нему строку потом удаляем
            again = 0;
            for (int j = 0; j < g_nqr; j++) if (!lstrcmpiW(g_qr[j].k, key)) { again = 1; wsprintfW(key + n, L" (%d)", dup); break; }
        }
        IniSet(L"QuickRun", key, spec);
        g_qr[g_nqr].k = Dup(key); g_qr[g_nqr].v = Dup(spec); g_nqr++;
        Toast(Tr(L_T_QRADD));
    }
    Free(spec);
    PopupReselect(g_sel);
}
static void QrHk(int i, wchar_t *hk);
static HMENU QrMenu(void) {                                                           // подменю трея: команды 1000 + номер строки; справа - хоткей пункта, если он есть
    HMENU h = CreatePopupMenu();
    if (!g_nqr) AppendMenuW(h, MF_STRING | MF_GRAYED, 0, Tr(L_QR_EMPTY));
    for (int i = 0; i < g_nqr; i++) {
        wchar_t e[140]; int o = 0;
        for (const wchar_t *q = g_qr[i].k; *q && o < 130; q++) { if (*q == L'&') e[o++] = L'&'; e[o++] = *q; }
        e[o] = 0; wchar_t hk[48]; QrHk(i, hk);
        if (*hk) { lstrcatW(e, L"\t"); lstrcatW(e, hk); }
        AppendMenuW(h, MF_STRING, 1000 + i, e);
    }
    return h;
}
static BOOL QrPrefix(const wchar_t *v, const wchar_t *pre, const wchar_t **rest) {
    int n = lstrlenW(pre);
    if (CompareStringOrdinal(v, n, pre, n, TRUE) != CSTR_EQUAL) return FALSE;
    *rest = v + n; return TRUE;
}
static void QrHk(int i, wchar_t *hk) {                                               // хоткей, который уже назначен на пункт (из [Launcher], [Scripts] или [Hotkeys]); иначе пустая строка
    UINT m, k; const wchar_t *v = LauncherSplit(g_qr[i].v, &m, &k), *rest; hk[0] = 0;
    if (QrPrefix(v, L"launcher:", &rest)) {
        for (int j = 0; j < g_nlaunch; j++) if (!lstrcmpiW(g_launch[j].k, rest)) { LauncherSplit(g_launch[j].v, &m, &k); break; }
    } else if (QrPrefix(v, L"scripts:", &rest)) {
        for (int j = 0; j < g_nscrIni; j++) {
            const ScrEnt *e = &g_scrIni[j];
            if ((e->title && !lstrcmpiW(e->title, rest)) || !lstrcmpiW(e->hk, rest)) { lstrcpynW(hk, e->hk, 48); return; }
        }
        return;
    } else if (QrPrefix(v, L"hotkey:", &rest)) { if (!ParseHotkey(rest, &m, &k)) k = 0; }
    if (k) HkName(m, k, hk);
}
static int FindBind(UINT mods, UINT key);
static void QrCmd(int c) {                                                            // значение: launcher:Название | script:файл | record:файл | run:файл | либо сама команда
    int i = c - 1000; if (i < 0 || i >= g_nqr) return;
    UINT m, k; const wchar_t *v = LauncherSplit(g_qr[i].v, &m, &k), *rest;
    wchar_t *s = NULL;
    if (QrPrefix(v, L"launcher:", &rest)) {
        for (int j = 0; j < g_nlaunch && !s; j++) if (!lstrcmpiW(g_launch[j].k, rest)) s = Dup(LauncherSplit(g_launch[j].v, &m, &k));
        if (!s) { wchar_t t[200]; wsprintfW(t, Tr(L_T_QRGONE), rest); Toast(t); return; }
    } else if (QrPrefix(v, L"scripts:", &rest)) {                                       // строка [Scripts] по названию или хоткею
        for (int j = 0; j < g_nscrIni; j++) {
            const ScrEnt *e = &g_scrIni[j];
            if (!((e->title && !lstrcmpiW(e->title, rest)) || !lstrcmpiW(e->hk, rest))) continue;
            Bind b; memset(&b, 0, sizeof b); b.act = A_PY; b.arg = Dup(e->arg); b.dir = e->dir ? Dup(e->dir) : NULL;
            ExecBind(&b); Free(b.arg); Free(b.dir); return;
        }
        wchar_t t[200]; wsprintfW(t, Tr(L_T_QRGONE), rest); Toast(t); return;
    } else if (QrPrefix(v, L"hotkey:", &rest)) {                                        // действие, назначенное на хоткей в [Hotkeys]
        UINT hm, hk; int bi = ParseHotkey(rest, &hm, &hk) ? FindBind(hm, hk) : -1;
        if (bi < 0) { wchar_t t[200]; wsprintfW(t, Tr(L_T_QRGONE), rest); Toast(t); return; }
        Bind b = g_bind[bi]; ExecBind(&b); return;
    } else if (QrPrefix(v, L"script:", &rest)) { s = (wchar_t *)Alloc((lstrlenW(rest) + 8) * sizeof(wchar_t)); wsprintfW(s, L"py \"%s\"", rest); }
    else if (QrPrefix(v, L"record:", &rest)) { s = (wchar_t *)Alloc((lstrlenW(rest) + lstrlenW(g_recDir) + 8) * sizeof(wchar_t)); wsprintfW(s, L"py \"%s%s\"", g_recDir, rest); }
    else if (QrPrefix(v, L"run:", &rest)) {
        wchar_t path[MAX_PATH]; lstrcpynW(path, g_runDir, MAX_PATH); Cat(path, MAX_PATH, rest);
        if (GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES) { wchar_t t[200]; wsprintfW(t, Tr(L_T_QRGONE), rest); Toast(t); return; }
        RunFile(path); return;
    } else s = Dup(v);
    ExecSpec(s); Free(s);
}
static void PopupKey(UINT key, UINT mods, WCHAR ch) {
    Log(L"PopupKey key=%x mods=%x ch=%x", key, mods, (int)ch);
    if (!g_hwndPop) return;
    int dig = -1;
    if (key >= L'0' && key <= L'9') dig = key - L'0'; else if (key >= VK_NUMPAD0 && key <= VK_NUMPAD9) dig = key - VK_NUMPAD0;
    BOOL buf = g_pmode == PM_BUF, plain = !(mods & (DM_CTRL | DM_ALT | DM_WIN));
    if (g_pmode == PM_RECORDS && (mods & DM_CTRL) && key == L'E') { PopupCutSelected(); return; }
    switch (key) {
    case VK_ESCAPE: PopupClose(); return;
    case VK_RETURN:
        if (g_pmode == PM_LAUNCH || g_pmode == PM_SCRIPTS || g_pmode == PM_RECORDS) {
            if (mods & DM_SHIFT) { PopupReveal(); return; }
            if (mods & DM_CTRL) { PopupEditFile(); return; }
        }
        PopupChoose(g_sel); return;
    case VK_UP:
        if ((mods & DM_CTRL) && buf && !g_nfilt && g_sel > 0) { BufMove(g_curBuf, g_sel, -1); PopupReselect(g_sel - 1); return; }
        if (g_sel > 0) g_sel--; PopupEnsureVisible(); PopupRedraw(); return;
    case VK_DOWN:
        if ((mods & DM_CTRL) && buf && !g_nfilt && g_sel < g_nvis - 1) { BufMove(g_curBuf, g_sel, 1); PopupReselect(g_sel + 1); return; }
        if (g_sel < g_nvis - 1) g_sel++; PopupEnsureVisible(); PopupRedraw(); return;
    case VK_LEFT: case VK_RIGHT:
        if (!g_nfilt) {                                                            // по кругу: буферы 1-9, история (если включена), запуск, скрипты
            int i = TabOf(g_pmode, g_curBuf), dr = key == VK_RIGHT ? 1 : NTABS - 1;
            do i = (i + dr) % NTABS; while (TabHidden(i));
            PopupTab(i);
        }
        return;
    case VK_PRIOR: g_sel -= VISROWS - 1; if (g_sel < 0) g_sel = 0; PopupEnsureVisible(); PopupRedraw(); return;
    case VK_NEXT: g_sel += VISROWS - 1; if (g_sel > g_nvis - 1) g_sel = g_nvis - 1; if (g_sel < 0) g_sel = 0; PopupEnsureVisible(); PopupRedraw(); return;
    case VK_HOME: g_sel = 0; PopupEnsureVisible(); PopupRedraw(); return;
    case VK_END: g_sel = g_nvis ? g_nvis - 1 : 0; PopupEnsureVisible(); PopupRedraw(); return;
    case VK_TAB: { int m = g_pmode; do m = (m + 1) % PM_COUNT; while (m == PM_HIST && !g_histOn); PopupSetMode(m, 0); return; }
    case VK_DELETE: PopupDelete(); return;
    case VK_ADD: QrToggle(); return;
    case VK_F2: PopupEdit(FALSE); return;
    case VK_INSERT: if (buf) PopupEdit(TRUE); return;
    case VK_BACK:
        if (g_nfilt) { g_filt[--g_nfilt] = 0; g_sel = g_top = 0; Refilter(); PopupRedraw(); }
        return;
    }
    if ((mods & DM_WIN) && dig >= 1) { PopupSetMode(PM_BUF, dig); return; }
    if ((mods & DM_CTRL) && buf && dig >= 0) { PopupImg(dig ? dig : 10); return; }        // в окне буфера Ctrl+цифра - вставка картинки
    if ((mods & DM_CTRL) && dig >= 1 && g_pmode != PM_LAUNCH && g_pmode != PM_SCRIPTS && g_pmode != PM_RECORDS && g_nvis > 0) {
        wchar_t *nt = Dup(g_rows[g_vis[g_sel]].text);
        if (g_bufN[dig] >= g_bufMax) {                                                   // будет вопрос о ячейке: окно списка закрываем
            PopupClose();
            if (BufInsert(dig, nt)) { wchar_t m[64]; wsprintfW(m, Tr(L_T_TOBUF2), dig); Toast(m); }
            return;
        }
        BufInsert(dig, nt);
        wchar_t m[64]; wsprintfW(m, Tr(L_T_TOBUF2), dig); Toast(m);
        if (buf) { g_sel = 0; PopupReselect(0); }
        return;
    }
    if ((g_pmode == PM_SCRIPTS || g_pmode == PM_RECORDS) && !g_nfilt && plain && (dig >= 0 || key == L'T')) {       // T - tmp.py, цифры - остальные по порядку
        wchar_t want = key == L'T' ? L'T' : (wchar_t)(L'0' + dig);
        for (int vi = 0; vi < g_nvis; vi++) if (g_rows[g_vis[vi]].label[0] == want) { PopupChoose(vi); return; }
        return;
    }
    if (buf && !g_nfilt && plain && dig >= 0) {
        int idx = dig ? dig - 1 : 9;
        if (idx < g_nvis) PopupChoose(idx);
        return;
    }
    if (ch >= 32 && plain && g_nfilt < 62) {
        g_filt[g_nfilt++] = ch; g_filt[g_nfilt] = 0; g_sel = g_top = 0; Refilter(); PopupRedraw();
    }
}

/* ---------- keyboard / mouse hooks (отдельный поток) ---------- */
static UINT NormKey(const KBDLLHOOKSTRUCT *k) {
    UINT vk = k->vkCode; BOOL ext = (k->flags & LLKHF_EXTENDED) != 0;
    if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) return vk;
    if (!ext) {
        switch (vk) {
        case VK_INSERT: return VK_NUMPAD0; case VK_END: return VK_NUMPAD1; case VK_DOWN: return VK_NUMPAD2;
        case VK_NEXT: return VK_NUMPAD3; case VK_LEFT: return VK_NUMPAD4; case VK_CLEAR: return VK_NUMPAD5;
        case VK_RIGHT: return VK_NUMPAD6; case VK_HOME: return VK_NUMPAD7; case VK_UP: return VK_NUMPAD8;
        case VK_PRIOR: return VK_NUMPAD9; case VK_DELETE: return VK_DECIMAL;
        }
    }
    return vk;
}
static LONG ModBit(UINT vk) {
    switch (vk) {
    case VK_LCONTROL: case VK_CONTROL: return 1; case VK_RCONTROL: return 2;
    case VK_LMENU: case VK_MENU: return 4; case VK_RMENU: return 8;
    case VK_LSHIFT: case VK_SHIFT: return 16; case VK_RSHIFT: return 32;
    case VK_LWIN: return 64; case VK_RWIN: return 128;
    }
    return 0;
}
static UINT Mods(void) {
    LONG b = g_modBits;
    return ((b & 3) ? DM_CTRL : 0) | ((b & 12) ? DM_ALT : 0) | ((b & 48) ? DM_SHIFT : 0) | ((b & 192) ? DM_WIN : 0);
}
static int FindBind(UINT mods, UINT key) {
    int r = -1;
    AcquireSRWLockShared(&g_bindLock);
    for (int i = 0; i < g_nbind; i++)
        if (g_bind[i].key == key && g_bind[i].mods == mods && !(g_bind[i].act == A_HIST && !g_histOn)) { r = i; break; }
    ReleaseSRWLockShared(&g_bindLock);
    return r;
}
static void MaskStart(void) {
    INPUT in[2]; memset(in, 0, sizeof in);
    in[0].type = INPUT_KEYBOARD; in[0].ki.wVk = 0xE8; in[0].ki.dwExtraInfo = DKMARK;
    in[1] = in[0]; in[1].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(2, in, sizeof(INPUT));
}
static WCHAR TranslateChar(UINT key, const KBDLLHOOKSTRUCT *k, UINT mods) {
    if (mods & (DM_CTRL | DM_ALT | DM_WIN)) return 0;
    HWND fg = GetForegroundWindow();
    return KeyChar(key, k->scanCode, (mods & DM_SHIFT) != 0, (BOOL)g_caps, GetKeyboardLayout(fg ? GetWindowThreadProcessId(fg, NULL) : 0));
}
static void TypedClear(void) {
    InterlockedExchange(&g_lastValid, 0);
    AcquireSRWLockExclusive(&g_typedLock); g_ntyped = 0; ReleaseSRWLockExclusive(&g_typedLock);
}
static void TypedKey(const KBDLLHOOKSTRUCT *k, UINT mods) {
    UINT vk = k->vkCode;
    if (mods & (DM_CTRL | DM_ALT | DM_WIN)) { TypedClear(); return; }
    BOOL text = vk == VK_SPACE || (vk >= '0' && vk <= '9') || (vk >= 'A' && vk <= 'Z') || (vk >= VK_NUMPAD0 && vk <= VK_DIVIDE && vk != VK_SEPARATOR) ||
                (vk >= VK_OEM_1 && vk <= VK_OEM_3) || (vk >= VK_OEM_4 && vk <= VK_OEM_8) || vk == VK_OEM_102;
    if (!text && vk != VK_BACK && (vk == VK_RETURN || vk == VK_TAB || vk == VK_ESCAPE || vk == VK_DELETE || vk == VK_INSERT ||
                                   (vk >= VK_PRIOR && vk <= VK_DOWN))) { TypedClear(); return; }
    if (!text && vk != VK_BACK) return;
    InterlockedExchange(&g_lastValid, 0);
    AcquireSRWLockExclusive(&g_typedLock);
    if (vk == VK_BACK) { if (g_ntyped) g_ntyped--; }
    else {
        if (g_ntyped == 256) { memmove(g_typed, g_typed + 1, 255 * sizeof(Typed)); g_ntyped = 255; }
        Typed &t = g_typed[g_ntyped++];
        t.vk = (WORD)vk; t.scan = (WORD)k->scanCode; t.shift = (mods & DM_SHIFT) != 0; t.caps = (BYTE)g_caps;
        g_typedWnd = GetForegroundWindow();
    }
    ReleaseSRWLockExclusive(&g_typedLock);
}
static BYTE g_swallowed[256];
static HHOOK g_hkKbd, g_hkMouse;

static void MacroKey(UINT vk, BOOL down);
static void MacroMouse(WPARAM wp, const MSLLHOOKSTRUCT *m);
static LRESULT CALLBACK LLKbd(int code, WPARAM wp, LPARAM lp) {
    KBDLLHOOKSTRUCT *k = (KBDLLHOOKSTRUCT *)lp;
    if (code != HC_ACTION || k->dwExtraInfo == DKMARK) return CallNextHookEx(NULL, code, wp, lp);
    BOOL down = (wp == WM_KEYDOWN || wp == WM_SYSKEYDOWN);
    UINT vk = k->vkCode;
    { UINT sc = k->scanCode & 0xFF, ic = sc;                     // код клавиши как в input-overlay (старый формат: скан-код, E0-клавиши в старших битах)
      if (k->flags & LLKHF_EXTENDED) ic = (sc == 0x48 || sc == 0x50 || sc == 0x4B || sc == 0x4D) ? (0xE000 | sc) : (0x0E00 | sc);
      g_ioKey[ic] = down ? 1 : 0; if (down) g_ioHit[ic] = GetTickCount(); }   // g_ioHit - момент нажатия: короткое нажатие держится на видео минимум 70 мс   // бит0 - зажата, бит1 - нажималась с прошлого кадра (короткие нажатия не теряются)
    LONG mb = ModBit(vk);
    if (mb) {
        if (down) InterlockedOr(&g_modBits, mb); else InterlockedAnd(&g_modBits, ~mb);
        MacroKey(vk, down);
        return CallNextHookEx(NULL, code, wp, lp);
    }
    if (vk == VK_CAPITAL && down) g_caps ^= 1;
    BYTE &sw = g_swallowed[vk & 0xFF];
    if (!down) { if (sw) { sw = 0; return 1; } MacroKey(vk, FALSE); return CallNextHookEx(NULL, code, wp, lp); }
    if (sw) return 1;
    if (g_paused) return CallNextHookEx(NULL, code, wp, lp);
    UINT key = NormKey(k), mods = Mods();
    if (g_modal) { int mi = FindBind(mods, key); if (mi < 0 || g_bind[mi].act != A_LAYOUT) return CallNextHookEx(NULL, code, wp, lp); }   // в диалоге правки событий работает только исправление раскладки
    if (g_popup) {
        sw = 1;
        WCHAR ch = TranslateChar(vk, k, mods);
        PostMessageW(g_hwnd, WM_APP_KEY, vk, (LPARAM)(ch | (mods << 16)));
        return 1;
    }
    int i = FindBind(mods, key);
    if (i >= 0) {
        sw = 1;
        if (mods & DM_WIN) MaskStart();
        PostMessageW(g_hwnd, WM_APP_HOT, i, 0);
        return 1;
    }
    MacroKey(vk, TRUE);
    TypedKey(k, mods);
    return CallNextHookEx(NULL, code, wp, lp);
}
static int g_slowRx, g_slowRy;   // остаток движения мыши в долях при замедлении
static LRESULT CALLBACK LLMouse(int code, WPARAM wp, LPARAM lp) {
    if (code == HC_ACTION) {                                           // состояние кнопок / колеса для оверлея ввода
        MSLLHOOKSTRUCT *mm = (MSLLHOOKSTRUCT *)lp;
        switch (wp) {
        case WM_LBUTTONDOWN: { g_ioMouse[1] = 1; g_ioMHit[1] = GetTickCount(); } break; case WM_LBUTTONUP: g_ioMouse[1] = 0; g_ioMUp[1] = GetTickCount(); break;
        case WM_RBUTTONDOWN: { g_ioMouse[2] = 1; g_ioMHit[2] = GetTickCount(); } break; case WM_RBUTTONUP: g_ioMouse[2] = 0; g_ioMUp[2] = GetTickCount(); break;
        case WM_MBUTTONDOWN: { g_ioMouse[3] = 1; g_ioMHit[3] = GetTickCount(); } break; case WM_MBUTTONUP: g_ioMouse[3] = 0; break;
        case WM_XBUTTONDOWN: { int bn = HIWORD(mm->mouseData) == 1 ? 4 : 5; g_ioMouse[bn] = 1; g_ioMHit[bn] = GetTickCount(); } break;
        case WM_XBUTTONUP: g_ioMouse[HIWORD(mm->mouseData) == 1 ? 4 : 5] = 0; break;
        case WM_MOUSEWHEEL: g_ioWheelD = (short)HIWORD(mm->mouseData); g_ioWheelT = GetTickCount(); break;
        }
    }
    if (code == HC_ACTION) MacroMouse(wp, (MSLLHOOKSTRUCT *)lp);
    if (code == HC_ACTION && wp == WM_MOUSEMOVE && g_pickActive && g_mouseSlow > 1) {
        MSLLHOOKSTRUCT *m = (MSLLHOOKSTRUCT *)lp;
        if (!(m->flags & LLMHF_INJECTED) && (g_modBits & 12)) {            // Alt зажат: движение делим на g_mouseSlow
            POINT cur; GetCursorPos(&cur);
            int tx = (m->pt.x - cur.x) + g_slowRx, ty = (m->pt.y - cur.y) + g_slowRy;
            int sx = tx / g_mouseSlow, sy = ty / g_mouseSlow;
            g_slowRx = tx - sx * g_mouseSlow; g_slowRy = ty - sy * g_mouseSlow;
            if (sx || sy) SetCursorPos(cur.x + sx, cur.y + sy);
            return 1;
        }
        g_slowRx = g_slowRy = 0;
    }
    if (code == HC_ACTION && g_selCopy && (wp == WM_LBUTTONDOWN || wp == WM_LBUTTONUP) && !(((MSLLHOOKSTRUCT *)lp)->flags & LLMHF_INJECTED)) {
        POINT q = ((MSLLHOOKSTRUCT *)lp)->pt;
        if (wp == WM_LBUTTONDOWN) g_selDn = q;
        else {
            int dx = q.x - g_selDn.x, dy = q.y - g_selDn.y, ex = q.x - g_selUpP.x, ey = q.y - g_selUpP.y; DWORD now = GetTickCount();
            BOOL drag = dx * dx + dy * dy >= 36, dbl = !drag && now - g_selUpT <= GetDoubleClickTime() && ex * ex + ey * ey <= 36;
            g_selUpT = now; g_selUpP = q;
            if (drag || dbl) SetTimer(g_hwnd, TID_SELCOPY, 150, NULL);
        }
    }
    if (code == HC_ACTION && (wp == WM_LBUTTONDOWN || wp == WM_RBUTTONDOWN || wp == WM_MBUTTONDOWN || wp == WM_XBUTTONDOWN)) {
        TypedClear();
        if (g_tmClickN && wp == WM_LBUTTONDOWN) {                                       // старт секундомера по клику (клики по самому секундомеру не считаются)
            HWND wt = WindowFromPoint(((MSLLHOOKSTRUCT *)lp)->pt);
            if (!wt || wt != g_tmState[g_tmClickSlot].hwnd) {
                if (++g_tmClickCnt >= g_tmClickN) { g_tmClickN = 0; PostMessageW(g_hwnd, WM_APP_TMCLICK, 0, 0); }
            }
        }
        if (g_popup) {
            MSLLHOOKSTRUCT *m = (MSLLHOOKSTRUCT *)lp; RECT r;
            HWND p = g_hwndPop;
            if (p && GetWindowRect(p, &r) && !PtInRect(&r, m->pt)) PostMessageW(g_hwnd, WM_APP_CLOSE, 0, 0);
        }
    }
    return CallNextHookEx(NULL, code, wp, lp);
}
static void OnSelCopy(void) {                                                           // выделение закончено мышью: если курсор - текстовый, Ctrl+C
    KillTimer(g_hwnd, TID_SELCOPY);
    if (!g_selCopy || g_paused || g_popup || g_modal) return;
    CURSORINFO ci; ci.cbSize = sizeof ci;
    if (!GetCursorInfo(&ci) || ci.hCursor != LoadCursorW(NULL, (LPCWSTR)IDC_IBEAM)) return;
    HWND f = GetForegroundWindow(); wchar_t cn[40]; cn[0] = 0;
    if (!f) return;
    GetClassNameW(f, cn, 40);
    if (!lstrcmpW(cn, L"ConsoleWindowClass")) return;                                   // в консоли Ctrl+C - прерывание
    DWORD pid = 0; GetWindowThreadProcessId(f, &pid); if (pid == GetCurrentProcessId()) return;
    if (g_selIgn[0]) {                                                                  // список Ignore: имя exe окна на переднем плане
        HANDLE ph = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid); wchar_t pa[MAX_PATH]; DWORD pn = MAX_PATH; pa[0] = 0;
        if (ph) { if (!QueryFullProcessImageNameW(ph, 0, pa, &pn)) pa[0] = 0; CloseHandle(ph); }
        const wchar_t *ex = pa; for (const wchar_t *q = pa; *q; q++) if (*q == L'\\' || *q == L'/') ex = q + 1;
        int el = lstrlenW(ex); if (el > 4 && !lstrcmpiW(ex + el - 4, L".exe")) el -= 4;
        const wchar_t *q = g_selIgn;
        while (*q) {
            while (*q == L' ' || *q == L',' || *q == L';') q++;
            const wchar_t *s = q; while (*q && *q != L',' && *q != L';') q++;
            const wchar_t *e = q; while (e > s && e[-1] == L' ') e--;
            int l = (int)(e - s); if (l > 4 && CompareStringOrdinal(e - 4, 4, L".exe", 4, TRUE) == CSTR_EQUAL) l -= 4;
            if (l > 0 && l == el && CompareStringOrdinal(s, l, ex, l, TRUE) == CSTR_EQUAL) return;
        }
    }
    SendChord('C');
}
static void InstallHooks(void) {
    if (g_hkKbd) UnhookWindowsHookEx(g_hkKbd);
    if (g_hkMouse) UnhookWindowsHookEx(g_hkMouse);
    g_hkKbd = SetWindowsHookExW(WH_KEYBOARD_LL, LLKbd, g_inst, 0);
    g_hkMouse = SetWindowsHookExW(WH_MOUSE_LL, LLMouse, g_inst, 0);
    static const BYTE kMv[] = {VK_LCONTROL, VK_RCONTROL, VK_LMENU, VK_RMENU, VK_LSHIFT, VK_RSHIFT, VK_LWIN, VK_RWIN};
    LONG b = 0; for (int i = 0; i < 8; i++) if (GetAsyncKeyState(kMv[i]) & 0x8000) b |= ModBit(kMv[i]);
    InterlockedExchange(&g_modBits, b);                                     // после Win+L / сна хук не видел отпускания: модификаторы - по факту
}
static DWORD WINAPI HookThread(LPVOID ev) {
    MSG m; PeekMessageW(&m, NULL, WM_USER, WM_USER, PM_NOREMOVE);
    WNDCLASSW wc; memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = ClipProc; wc.hInstance = g_inst; wc.lpszClassName = L"DKClip";
    RegisterClassW(&wc);
    g_hwndClip = CreateWindowExW(0, L"DKClip", NULL, 0, 0, 0, 0, 0, HWND_MESSAGE, NULL, g_inst, NULL);
    InstallHooks();
    SetEvent((HANDLE)ev);
    while (GetMessageW(&m, NULL, 0, 0) > 0) {
        if (m.message == TM_REHOOK) InstallHooks();
        else DispatchMessageW(&m);
    }
    if (g_hkKbd) UnhookWindowsHookEx(g_hkKbd);
    if (g_hkMouse) UnhookWindowsHookEx(g_hkMouse);
    return 0;
}

/* ---------- tray ---------- */
static NOTIFYICONDATAW g_nid;
static void TrayAdd(void) {
    memset(&g_nid, 0, sizeof g_nid);
    g_nid.cbSize = sizeof g_nid; g_nid.hWnd = g_hwnd; g_nid.uID = 1;
    g_nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP; g_nid.uCallbackMessage = WM_TRAY; g_nid.hIcon = (g_recDot && g_iconRec) ? g_iconRec : g_icon;
    lstrcpyW(g_nid.szTip, g_elev ? Tr(L_TRAY_TIPADM) : L"DKeys");
    // при автозапуске панель задач может быть ещё не готова - повторяем, пока значок не добавится
    if (Shell_NotifyIconW(NIM_ADD, &g_nid)) KillTimer(g_hwnd, TID_TRAY);
    else SetTimer(g_hwnd, TID_TRAY, 2000, NULL);
}
static BOOL IsElevated(void) {
    HANDLE t; TOKEN_ELEVATION e; DWORD n; BOOL r = FALSE;
    if (OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &t)) {
        if (GetTokenInformation(t, TokenElevation, &e, sizeof e, &n)) r = e.TokenIsElevated != 0;
        CloseHandle(t);
    }
    return r;
}
static int RunHidden(const wchar_t *cmd) {
    STARTUPINFOW si; PROCESS_INFORMATION pi; memset(&si, 0, sizeof si);
    si.cb = sizeof si; si.dwFlags = STARTF_USESHOWWINDOW; si.wShowWindow = SW_HIDE;
    wchar_t *c = Dup(cmd); DWORD code = (DWORD)-1;
    if (CreateProcessW(NULL, c, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) {
        WaitForSingleObject(pi.hProcess, 15000); GetExitCodeProcess(pi.hProcess, &code);
        CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    }
    Free(c); return (int)code;
}
static const wchar_t *kRunKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
static BOOL AutoGet(void) {
    if (RegGetValueW(HKEY_CURRENT_USER, kRunKey, L"DKeys", RRF_RT_REG_SZ, NULL, NULL, NULL) == ERROR_SUCCESS) return TRUE;
    return RunHidden(L"schtasks.exe /Query /TN DKeys") == 0;
}
// Из-под администратора - задача планировщика (запуск с повышенными правами без UAC), иначе - ключ Run.
static void AutoSet(BOOL on) {
    HKEY k;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKey, 0, KEY_SET_VALUE, &k) == ERROR_SUCCESS) { RegDeleteValueW(k, L"DKeys"); RegCloseKey(k); }
    RunHidden(L"schtasks.exe /Delete /TN DKeys /F");
    if (!on) return;
    if (g_elev && WantAdmin()) {
        wchar_t dom[128], usr[128], user[260], tmp[MAX_PATH];
        GetEnvironmentVariableW(L"USERDOMAIN", dom, 128); GetEnvironmentVariableW(L"USERNAME", usr, 128);
        wsprintfW(user, L"%s\\%s", dom, usr);
        Buf x = {0};
        BufAdd(&x, L"\xFEFF<?xml version=\"1.0\" encoding=\"UTF-16\"?><Task version=\"1.2\" xmlns=\"http://schemas.microsoft.com/windows/2004/02/mit/task\">");
        BufAdd(&x, L"<Triggers><LogonTrigger><Enabled>true</Enabled><UserId>"); BufAdd(&x, user); BufAdd(&x, L"</UserId></LogonTrigger></Triggers>");
        BufAdd(&x, L"<Principals><Principal id=\"A\"><UserId>"); BufAdd(&x, user); BufAdd(&x, L"</UserId><LogonType>InteractiveToken</LogonType><RunLevel>HighestAvailable</RunLevel></Principal></Principals>");
        BufAdd(&x, L"<Settings><MultipleInstancesPolicy>IgnoreNew</MultipleInstancesPolicy><DisallowStartIfOnBatteries>false</DisallowStartIfOnBatteries><StopIfGoingOnBatteries>false</StopIfGoingOnBatteries><ExecutionTimeLimit>PT0S</ExecutionTimeLimit><Enabled>true</Enabled></Settings>");
        BufAdd(&x, L"<Actions Context=\"A\"><Exec><Command>"); BufAdd(&x, g_exe); BufAdd(&x, L"</Command><WorkingDirectory>"); BufAdd(&x, g_dir); BufAdd(&x, L"</WorkingDirectory></Exec></Actions></Task>");
        GetTempPathW(MAX_PATH, tmp); Cat(tmp, MAX_PATH, L"dkeys_task.xml");
        WriteAtomic(tmp, x.p, x.n * sizeof(wchar_t)); Free(x.p);
        wchar_t cmd[2 * MAX_PATH]; wsprintfW(cmd, L"schtasks.exe /Create /TN DKeys /XML \"%s\" /F", tmp);
        if (RunHidden(cmd) != 0) Toast(Tr(L_T_AUTOFAIL));
        DeleteFileW(tmp);
    } else if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKey, 0, KEY_SET_VALUE, &k) == ERROR_SUCCESS) {
        wchar_t v[MAX_PATH + 4]; v[0] = L'"'; v[1] = 0; Cat(v, MAX_PATH + 4, g_exe); Cat(v, MAX_PATH + 4, L"\"");
        RegSetValueExW(k, L"DKeys", 0, REG_SZ, (const BYTE *)v, (lstrlenW(v) + 1) * sizeof(wchar_t));
        RegCloseKey(k);
    }
}
// Запуск себя без прав администратора: просим explorer (рабочий стол, IShellDispatch2::ShellExecute) - процесс создаёт он, с его маркером и правами.
static BOOL ShellRunUser(const wchar_t *file, const wchar_t *args, const wchar_t *dir) {
    BOOL ok = FALSE; long hw = 0;
    HRESULT ci = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    IShellWindows *sw = NULL; IDispatch *dsp = NULL, *bg = NULL, *ad = NULL; IServiceProvider *sp = NULL;
    IShellBrowser *sb = NULL; IShellView *sv = NULL; IShellFolderViewDual *fv = NULL; IShellDispatch2 *sd = NULL;
    if (FAILED(CoCreateInstance(CLSID_ShellWindows, NULL, CLSCTX_LOCAL_SERVER, IID_IShellWindows, (void **)&sw))) { if (SUCCEEDED(ci)) CoUninitialize(); return FALSE; }
    VARIANT loc, none; VariantInit(&loc); VariantInit(&none); loc.vt = VT_I4; loc.lVal = CSIDL_DESKTOP;
    if (sw->FindWindowSW(&loc, &none, SWC_DESKTOP, &hw, SWFO_NEEDDISPATCH, &dsp) == S_OK && dsp
        && SUCCEEDED(dsp->QueryInterface(IID_IServiceProvider, (void **)&sp))
        && SUCCEEDED(sp->QueryService(SID_STopLevelBrowser, IID_IShellBrowser, (void **)&sb))
        && SUCCEEDED(sb->QueryActiveShellView(&sv))
        && SUCCEEDED(sv->GetItemObject(SVGIO_BACKGROUND, IID_IDispatch, (void **)&bg))
        && SUCCEEDED(bg->QueryInterface(IID_IShellFolderViewDual, (void **)&fv))
        && SUCCEEDED(fv->get_Application(&ad))
        && SUCCEEDED(ad->QueryInterface(IID_IShellDispatch2, (void **)&sd))) {
        VARIANT a, d, o, w; VariantInit(&a); VariantInit(&d); VariantInit(&o); VariantInit(&w);
        a.vt = VT_BSTR; a.bstrVal = SysAllocString(args ? args : L""); d.vt = VT_BSTR; d.bstrVal = SysAllocString(dir ? dir : L""); w.vt = VT_I4; w.lVal = SW_SHOWNORMAL;
        BSTR f = SysAllocString(file);
        ok = SUCCEEDED(sd->ShellExecute(f, a, d, o, w));
        SysFreeString(f); VariantClear(&a); VariantClear(&d);
    }
    if (sd) sd->Release(); if (ad) ad->Release(); if (fv) fv->Release(); if (bg) bg->Release(); if (sv) sv->Release();
    if (sb) sb->Release(); if (sp) sp->Release(); if (dsp) dsp->Release(); sw->Release();
    if (SUCCEEDED(ci)) CoUninitialize();
    return ok;
}
static BOOL RunUnelevated(const wchar_t *args) { return ShellRunUser(g_exe, args, g_dir); }
static void RestartUnelevated(void) {
    if (RunUnelevated(L"/wait /noadmin /deelev")) DestroyWindow(g_hwnd); else Toast(Tr(L_T_UNELEVFAIL));
}
static void RestartElevated(void) {
    SHELLEXECUTEINFOW e; memset(&e, 0, sizeof e);
    e.cbSize = sizeof e; e.fMask = SEE_MASK_FLAG_NO_UI; e.lpVerb = L"runas"; e.lpFile = g_exe; e.lpParameters = L"/wait /admin"; e.nShow = SW_SHOWNORMAL;
    if (ShellExecuteExW(&e)) DestroyWindow(g_hwnd);
}
static void Reload(void) {
    BOOL was = g_histOn;
    LoadConfig();
    if (g_histOn != was) { if (g_histOn) AddClipboardFormatListener(g_hwnd); else RemoveClipboardFormatListener(g_hwnd); }
    PostThreadMessageW(g_hookTid, TM_REHOOK, 0, 0);
    RecShowSync(); VolSync(); DupSync(); CamRecSync(); CalRefresh(); RemSync();
    Toast(Tr(L_T_RELOADED)); SchBadToast();
}
/* ---------- веб-камера (DirectShow): предпросмотр в окне ---------- */
struct CamRes { int w, h, idx; LONGLONG iv; };
#define CAMSTYLE (WS_OVERLAPPEDWINDOW & ~WS_MAXIMIZEBOX)
enum { CAM_DEV = 0x6000, CAM_RES = 0x6100, CAM_FULL = 0x6200, CAM_SET = 0x6300, CAM_REC = 0x6400, CAM_ROT = 0x6500, CAM_TOP = 0x6600 };
static HWND g_hwndCam;
static HMENU g_camMenu, g_camPopDev, g_camPopRes, g_camPopSet, g_camPopRec, g_camPopRot, g_camPopPh;
static IGraphBuilder *g_gb; static ICaptureGraphBuilder2 *g_cgb; static IBaseFilter *g_capf;
static IMediaControl *g_mc; static IVideoWindow *g_vwin;
static wchar_t g_camName[16][80];
static int g_ncam, g_curDev, g_curRes, g_nres, g_vidW, g_vidH;
static CamRes g_res[64];
static BOOL g_camFull; static RECT g_camSaved;
/* кадр с превью для регистратора: SampleGrabber в графе превью, копия кадра только по запросу (g_pvWant) */
DEFINE_GUID(CLSID_SampleGrabber, 0xC1F400A0, 0x3F08, 0x11D3, 0x9F, 0x0B, 0x00, 0x60, 0x08, 0x03, 0x9E, 0x37);
DEFINE_GUID(IID_ISampleGrabber, 0x6B652FFF, 0x11FE, 0x4FCE, 0x92, 0xAD, 0x02, 0x66, 0xB5, 0xD7, 0xC7, 0x8F);
DEFINE_GUID(IID_ISampleGrabberCB, 0x0579154A, 0x2B53, 0x4994, 0xB0, 0xD0, 0xE7, 0x73, 0x14, 0x8E, 0xFF, 0x85);
struct ISampleGrabberCB : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE SampleCB(double, IMediaSample *) = 0;
    virtual HRESULT STDMETHODCALLTYPE BufferCB(double, BYTE *, long) = 0;
};
struct ISampleGrabber : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE SetOneShot(BOOL) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetMediaType(const AM_MEDIA_TYPE *) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetConnectedMediaType(AM_MEDIA_TYPE *) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetBufferSamples(BOOL) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetCurrentBuffer(long *, long *) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetCurrentSample(IMediaSample **) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetCallback(ISampleGrabberCB *, long) = 0;
};
static ISampleGrabber *g_sg; static IBaseFilter *g_sgf; static int g_sgW, g_sgH; static BOOL g_sgTop;
static wchar_t g_camBusy[80];                          // камера (ключ), которую держит окно превью
static CRITICAL_SECTION g_pvCs; static HANDLE g_pvEv; static volatile LONG g_pvWant; static BYTE *g_pvBuf; static long g_pvCap, g_pvLen;
static void CamRecYield(const wchar_t *name);
static volatile LONG g_srcSub;                          // >0: источник кадров оверлея камеры подписан на граф окна (CamSrcNs); FrameCb отдаёт ему каждый кадр
static void CamSrcFeed(const BYTE *b, long n, int w, int h, BOOL top);
static void CamSrcYield(const wchar_t *key);
/* Поворот кадра RGB24 (строки по 4 байта) на rot*90° по часовой, без потерь: перестановка пикселей плитками 32x32.
   src - кадр w x h (top: строки сверху вниз, иначе снизу вверх, как у DIB); dst - всегда сверху вниз, размер (rot нечётный: h x w), строки по 4 байта.
   Годится и окну вебкамеры, и регистратору (и будущему оверлею камеры). */
static void RotRgb(const BYTE *src, int w, int h, BOOL top, int rot, BYTE *dst) {
    int ss = (w * 3 + 3) & ~3, nw = (rot & 1) ? h : w, ds = (nw * 3 + 3) & ~3;
    for (int by = 0; by < h; by += 32) {
        int ye = by + 32 < h ? by + 32 : h;
        for (int bx = 0; bx < w; bx += 32) {
            int xe = bx + 32 < w ? bx + 32 : w;
            for (int y = by; y < ye; y++) {
                const BYTE *sr = src + (size_t)(top ? y : h - 1 - y) * ss;
                if (rot == 1) { BYTE *d = dst + (size_t)bx * ds + (size_t)(h - 1 - y) * 3; for (int x = bx; x < xe; x++, d += ds) { const BYTE *p = sr + x * 3; d[0] = p[0]; d[1] = p[1]; d[2] = p[2]; } }
                else if (rot == 3) { BYTE *d = dst + (size_t)(w - 1 - bx) * ds + (size_t)y * 3; for (int x = bx; x < xe; x++, d -= ds) { const BYTE *p = sr + x * 3; d[0] = p[0]; d[1] = p[1]; d[2] = p[2]; } }
                else { BYTE *d = dst + (size_t)(h - 1 - y) * ds + (size_t)(w - 1 - bx) * 3; for (int x = bx; x < xe; x++, d -= 3) { const BYTE *p = sr + x * 3; d[0] = p[0]; d[1] = p[1]; d[2] = p[2]; } }
            }
        }
    }
}
/* Уменьшение кадра RGB24 в k раз по обеим сторонам усреднением блоков k x k: src как у RotRgb, dst сверху вниз (w/k x h/k), строки по 4 байта.
   Для показа повёрнутого кадра: StretchDIBits с HALFTONE из 4K не успевает за 30 fps (~40-80 мс на кадр), из уменьшенного - успевает. */
static void DownRgb(const BYTE *src, int w, int h, BOOL top, int k, BYTE *dst) {
    int ss = (w * 3 + 3) & ~3, nw = w / k, nh = h / k, ds = (nw * 3 + 3) & ~3; unsigned kk = (unsigned)(k * k);
    for (int y = 0; y < nh; y++) {
        BYTE *d = dst + (size_t)y * ds;
        for (int x = 0; x < nw; x++, d += 3) {
            unsigned s0 = 0, s1 = 0, s2 = 0;
            for (int j = 0; j < k; j++) {
                int sy = y * k + j; const BYTE *p = src + (size_t)(top ? sy : h - 1 - sy) * ss + (size_t)x * k * 3;
                for (int i = 0; i < k; i++, p += 3) { s0 += p[0]; s1 += p[1]; s2 += p[2]; }
            }
            d[0] = (BYTE)(s0 / kk); d[1] = (BYTE)(s1 / kk); d[2] = (BYTE)(s2 / kk);
        }
    }
}
static int g_camZ = 100, g_camCx = 5000, g_camCy = 5000;     // зум вида в %, центр вида в долях картинки (0..10000)
static volatile LONG g_camRot;                          // поворот картинки в окне вебкамеры (0..3); свой для каждой камеры (ini [Cam:имя] Rotate)
static BYTE *g_rotBuf; static long g_rotCap; static int g_rotW, g_rotH;     // повёрнутый кадр для показа (под g_pvCs), сверху вниз
static BYTE *g_dnBuf; static long g_dnCap;                // уменьшенный кадр перед поворотом (только поток графа)
static volatile LONG g_rotK = 1;                          // во сколько раз уменьшать кадр для показа с поворотом (CamLayout: кадр крупнее картинки на экране)
struct FrameCb : public ISampleGrabberCB {
    STDMETHODIMP QueryInterface(REFIID r, void **p) { if (IsEqualIID(r, IID_IUnknown) || IsEqualIID(r, IID_ISampleGrabberCB)) { *p = this; return S_OK; } *p = NULL; return E_NOINTERFACE; }
    STDMETHODIMP_(ULONG) AddRef() { return 2; }
    STDMETHODIMP_(ULONG) Release() { return 1; }
    STDMETHODIMP SampleCB(double, IMediaSample *) { return S_OK; }
    STDMETHODIMP BufferCB(double, BYTE *b, long n) {
        if (g_srcSub && n > 0) CamSrcFeed(b, n, g_sgW, g_sgH, g_sgTop);      // оверлей камеры в записи: кадр без поворота окна
        LONG rot = g_camRot;
        if (rot && n > 0 && g_sgW > 0 && g_sgH > 0 && (long)((g_sgW * 3 + 3) & ~3) * g_sgH <= n) {     // поворот для показа: в потоке графа, окну остаётся только вывести
            const BYTE *s = b; int sw = g_sgW, sh = g_sgH; BOOL top = g_sgTop; LONG k = g_rotK;
            if (k > 1 && sw / k > 0 && sh / k > 0) {                                 // кадр намного крупнее картинки в окне - сначала уменьшить
                long dn = (long)(((sw / k) * 3 + 3) & ~3) * (sh / k);
                if (dn > g_dnCap) { Free(g_dnBuf); g_dnBuf = (BYTE *)Alloc(dn); g_dnCap = g_dnBuf ? dn : 0; }
                if (g_dnBuf) { DownRgb(b, sw, sh, top, k, g_dnBuf); s = g_dnBuf; sw /= k; sh /= k; top = TRUE; }
            }
            long need = (long)(((((rot & 1) ? sh : sw) * 3 + 3) & ~3)) * ((rot & 1) ? sw : sh);
            EnterCriticalSection(&g_pvCs);
            if (need > g_rotCap) { Free(g_rotBuf); g_rotBuf = (BYTE *)Alloc(need); g_rotCap = g_rotBuf ? need : 0; }
            if (g_rotBuf) { RotRgb(s, sw, sh, top, rot, g_rotBuf); g_rotW = (rot & 1) ? sh : sw; g_rotH = (rot & 1) ? sw : sh; }
            LeaveCriticalSection(&g_pvCs);
            if (g_hwndCam) InvalidateRect(g_hwndCam, NULL, FALSE);
        }
        if (!g_pvWant || n <= 0) return S_OK;
        EnterCriticalSection(&g_pvCs);
        if (n > g_pvCap) { Free(g_pvBuf); g_pvBuf = (BYTE *)Alloc(n); g_pvCap = g_pvBuf ? n : 0; }
        if (g_pvBuf) { memcpy(g_pvBuf, b, n); g_pvLen = n; g_pvWant = 0; SetEvent(g_pvEv); }
        LeaveCriticalSection(&g_pvCs);
        return S_OK;
    }
};
static FrameCb g_cb;
static void CamPvInit(void) { static BOOL ok; if (ok) return; InitializeCriticalSection(&g_pvCs); g_pvEv = CreateEventW(NULL, FALSE, FALSE, NULL); ok = TRUE; }

static void FreeMT(AM_MEDIA_TYPE *mt) {
    if (mt->cbFormat) CoTaskMemFree(mt->pbFormat);
    if (mt->pUnk) mt->pUnk->Release();
    CoTaskMemFree(mt);
}
// перечисляет камеры (имена в g_camName); если bind >= 0 - отдаёт её фильтр в *pf
static int CamEnum(int bind, IBaseFilter **pf) {
    ICreateDevEnum *de; IEnumMoniker *em; int n = 0;
    if (pf) *pf = NULL;
    if (FAILED(CoCreateInstance(CLSID_SystemDeviceEnum, NULL, CLSCTX_INPROC_SERVER, IID_ICreateDevEnum, (void **)&de))) return 0;
    if (de->CreateClassEnumerator(CLSID_VideoInputDeviceCategory, &em, 0) == S_OK) {
        IMoniker *mk;
        while (n < 16 && em->Next(1, &mk, NULL) == S_OK) {
            IPropertyBag *pb; g_camName[n][0] = 0;
            if (SUCCEEDED(mk->BindToStorage(NULL, NULL, IID_IPropertyBag, (void **)&pb))) {
                VARIANT v; VariantInit(&v);
                if (SUCCEEDED(pb->Read(L"FriendlyName", &v, NULL)) && v.vt == VT_BSTR) lstrcpynW(g_camName[n], v.bstrVal, 80);
                VariantClear(&v); pb->Release();
            }
            if (!g_camName[n][0]) lstrcpyW(g_camName[n], Tr(L_CAM_NAME));
            if (n == bind && pf) mk->BindToObject(NULL, NULL, IID_IBaseFilter, (void **)pf);
            mk->Release(); n++;
        }
        em->Release();
    }
    de->Release();
    return n;
}
static void CamStop(void) {
    if (g_mc) g_mc->Stop();
    if (g_vwin) { g_vwin->put_Visible(OAFALSE); g_vwin->put_Owner(NULL); g_vwin->Release(); g_vwin = NULL; }
    if (g_mc) { g_mc->Release(); g_mc = NULL; }
    if (g_cgb) { g_cgb->Release(); g_cgb = NULL; }
    if (g_gb) { g_gb->Release(); g_gb = NULL; }
    if (g_capf) { g_capf->Release(); g_capf = NULL; }
    if (g_sg) { g_sg->SetCallback(NULL, 1); g_sg->Release(); g_sg = NULL; }
    if (g_sgf) { g_sgf->Release(); g_sgf = NULL; }
    g_pvWant = 0; g_sgW = g_sgH = 0; g_camBusy[0] = 0; g_camRot = 0; g_camZ = 100; g_camCx = g_camCy = 5000;
    g_vidW = g_vidH = 0;
}
static IAMStreamConfig *CamCfg(void) {
    IAMStreamConfig *c = NULL;
    if (FAILED(g_cgb->FindInterface(&PIN_CATEGORY_PREVIEW, &MEDIATYPE_Video, g_capf, IID_IAMStreamConfig, (void **)&c)))
        g_cgb->FindInterface(&PIN_CATEGORY_CAPTURE, &MEDIATYPE_Video, g_capf, IID_IAMStreamConfig, (void **)&c);
    return c;
}
// список разрешений: на каждый размер - режим с самой высокой частотой кадров, от большего к меньшему
static void CamLoadRes(void) {
    g_nres = 0;
    IAMStreamConfig *c = CamCfg(); if (!c) return;
    int n = 0, sz = 0; BYTE caps[512];
    c->GetNumberOfCapabilities(&n, &sz);
    if (sz > (int)sizeof caps) { c->Release(); return; }
    for (int i = 0; i < n; i++) {
        AM_MEDIA_TYPE *mt;
        if (c->GetStreamCaps(i, &mt, caps) != S_OK) continue;
        if (mt->formattype == FORMAT_VideoInfo && mt->cbFormat >= sizeof(VIDEOINFOHEADER)) {
            VIDEOINFOHEADER *vi = (VIDEOINFOHEADER *)mt->pbFormat;
            int w = vi->bmiHeader.biWidth, h = vi->bmiHeader.biHeight; if (h < 0) h = -h;
            LONGLONG iv = ((VIDEO_STREAM_CONFIG_CAPS *)caps)->MinFrameInterval, ivMax = ((VIDEO_STREAM_CONFIG_CAPS *)caps)->MaxFrameInterval;
            if (iv <= 0) iv = vi->AvgTimePerFrame;
            if (iv <= 0) iv = 1000000000;
            if (ivMax < iv) ivMax = iv;
            LONGLONG cand[3] = {iv, 166667, 333333};                          // режим камеры и, если диапазон позволяет, 60 и 30 fps
            for (int q = 0; q < 3; q++) {
                LONGLONG v = cand[q]; if (q && (v < iv || v > ivMax)) continue;
                int f = (int)((10000000 + v / 2) / v), k = 0;
                while (k < g_nres && !(g_res[k].w == w && g_res[k].h == h && (int)((10000000 + g_res[k].iv / 2) / g_res[k].iv) == f)) k++;
                if (k == g_nres && g_nres < 64 && w > 0 && h > 0) { CamRes r = {w, h, i, v}; g_res[g_nres++] = r; }
            }
        }
        FreeMT(mt);
    }
    c->Release();
    for (int i = 1; i < g_nres; i++) {            // вставками, по убыванию числа пикселей
        CamRes t = g_res[i]; int j = i - 1;
        while (j >= 0 && ((LONGLONG)g_res[j].w * g_res[j].h < (LONGLONG)t.w * t.h || ((LONGLONG)g_res[j].w * g_res[j].h == (LONGLONG)t.w * t.h && g_res[j].iv > t.iv))) { g_res[j + 1] = g_res[j]; j--; }
        g_res[j + 1] = t;
    }
}
static void CamSetFmt(int ri) {
    IAMStreamConfig *c = CamCfg(); if (!c) return;
    AM_MEDIA_TYPE *mt; BYTE caps[512];
    if (c->GetStreamCaps(g_res[ri].idx, &mt, caps) == S_OK) {
        if (mt->formattype == FORMAT_VideoInfo && mt->cbFormat >= sizeof(VIDEOINFOHEADER)) ((VIDEOINFOHEADER *)mt->pbFormat)->AvgTimePerFrame = g_res[ri].iv;
        c->SetFormat(mt); FreeMT(mt);
    }
    c->Release();
}
static int CamCW(void) {                 // ширина видимой части кадра: у «DKeys Camera» с вертикальным холстом 9:16 в горизонтальном кадре - центральная полоса без чёрных полей
    if (g_phVert && g_vidW > g_vidH && g_curDev >= 0 && g_curDev < g_ncam && CompareStringOrdinal(g_camName[g_curDev], 12, L"DKeys Camera", 12, TRUE) == CSTR_EQUAL) { int c = g_vidH * 9 / 16; if (c > 0 && c < g_vidW) return c; }
    return g_vidW;
}
static int CamVW(void) { return (g_camRot & 1) ? g_vidH : CamCW(); }     // размер картинки с учётом поворота (при 90/270 пропорции меняются) и обрезки полей
static int CamVH(void) { return (g_camRot & 1) ? CamCW() : g_vidH; }
static RECT g_camPic;                    // где в окне картинка (по пропорциям, без зума)
static RECT g_camZr;                     // то же с зумом и сдвигом (Ctrl+колесо, средняя кнопка): может выходить за окно
static POINT g_camPan, g_camPan0;         // начало сдвига: курсор и центр вида

static void CamLayout(void) {            // картинка по центру окна с сохранением пропорций, по бокам чёрное
    if (!g_vwin || g_vidW <= 0 || g_vidH <= 0) return;
    RECT c; GetClientRect(g_hwndCam, &c); 
    int vw = CamVW(), vh = CamVH(), w = c.right, h = c.bottom;
    if (MulDiv(w, vh, vw) > h) w = MulDiv(h, vw, vh); else h = MulDiv(w, vh, vw);
    g_camPic.left = (c.right - w) / 2; g_camPic.top = (c.bottom - h) / 2; g_camPic.right = g_camPic.left + w; g_camPic.bottom = g_camPic.top + h;
    if (g_camZ < 100) g_camZ = 100; if (g_camZ > 800) g_camZ = 800;
    { int lo = 500000 / g_camZ, hi = 10000 - lo; if (g_camCx < lo) g_camCx = lo; if (g_camCx > hi) g_camCx = hi; if (g_camCy < lo) g_camCy = lo; if (g_camCy > hi) g_camCy = hi; }
    long long Wc = (long long)w * g_camZ / 100, Hc = (long long)h * g_camZ / 100;
    g_camZr.left = g_camPic.left + w / 2 - (int)(g_camCx * Wc / 10000); g_camZr.top = g_camPic.top + h / 2 - (int)(g_camCy * Hc / 10000);
    g_camZr.right = g_camZr.left + (int)Wc; g_camZr.bottom = g_camZr.top + (int)Hc;
    { LONG k = 1; if (Wc > 0 && Hc > 0) { long long kx = vw / Wc, ky = vh / Hc; k = (LONG)(kx < ky ? kx : ky); } g_rotK = k < 1 ? 1 : k > 8 ? 8 : k; }     // для показа с поворотом: не крупнее картинки на экране
    if (!g_camRot) { int fw = CamCW() < g_vidW ? (int)(Wc * g_vidW / CamCW()) : (int)Wc; g_vwin->SetWindowPosition(g_camZr.left - (fw - (int)Wc) / 2, g_camZr.top, fw, (int)Hc); }       // поля обрезаются границей окна
}
static void CamViewReset(void) { g_camZ = 100; g_camCx = g_camCy = 5000; }
static void CamApplyRot(int r) {         // 0: показывает рендерер графа; иначе его окно скрыто, а повёрнутый кадр рисует само окно (WM_PAINT)
    if (!g_sg) r = 0;                    // без SampleGrabber кадров для поворота нет
    EnterCriticalSection(&g_pvCs); g_rotW = g_rotH = 0; LeaveCriticalSection(&g_pvCs);
    g_camRot = r; CamViewReset();
    if (g_vwin) g_vwin->put_Visible(r ? OAFALSE : OATRUE);
    CamLayout();
    if (g_hwndCam) InvalidateRect(g_hwndCam, NULL, TRUE);
}
static void CamPaintRot(HDC dc) {
    RECT c; GetClientRect(g_hwndCam, &c); RECT P = g_camZr, p;
    HBRUSH k = (HBRUSH)GetStockObject(BLACK_BRUSH);
    p.left = P.left > c.left ? P.left : c.left; p.top = P.top > c.top ? P.top : c.top; p.right = P.right < c.right ? P.right : c.right; p.bottom = P.bottom < c.bottom ? P.bottom : c.bottom;     // видимая часть
    if (p.right < p.left) p.right = p.left; if (p.bottom < p.top) p.bottom = p.top;
    EnterCriticalSection(&g_pvCs);
    long long Wc = P.right - P.left, Hc = P.bottom - P.top;
    if (g_rotBuf && g_rotW > 0 && g_rotH > 0 && p.right > p.left && p.bottom > p.top && Wc > 0 && Hc > 0) {
        BITMAPINFOHEADER bi; memset(&bi, 0, sizeof bi); bi.biSize = sizeof bi; bi.biWidth = g_rotW; bi.biHeight = -g_rotH; bi.biPlanes = 1; bi.biBitCount = 24;
        int sx = 0, sy = 0, sw = g_rotW, sh = g_rotH, cw = CamCW();
        if (cw < g_vidW) { if (g_camRot & 1) { sh = (int)((long long)g_rotH * cw / g_vidW); sy = (g_rotH - sh) / 2; } else { sw = (int)((long long)g_rotW * cw / g_vidW); sx = (g_rotW - sw) / 2; } }
        int x0 = sx + (int)((p.left - P.left) * sw / Wc), y0 = sy + (int)((p.top - P.top) * sh / Hc), x1 = sx + (int)((p.right - P.left) * sw / Wc), y1 = sy + (int)((p.bottom - P.top) * sh / Hc);
        if (x1 <= x0) x1 = x0 + 1; if (y1 <= y0) y1 = y0 + 1;
        SetStretchBltMode(dc, HALFTONE); SetBrushOrgEx(dc, 0, 0, NULL);
        StretchDIBits(dc, p.left, p.top, p.right - p.left, p.bottom - p.top, x0, y0, x1 - x0, y1 - y0, g_rotBuf, (const BITMAPINFO *)&bi, DIB_RGB_COLORS, SRCCOPY);
    } else FillRect(dc, &p, k);
    LeaveCriticalSection(&g_pvCs);
    RECT r = {0, 0, c.right, p.top}; FillRect(dc, &r, k);                     // поля вокруг картинки
    r.top = p.bottom; r.bottom = c.bottom; FillRect(dc, &r, k);
    r.top = p.top; r.bottom = p.bottom; r.right = p.left; FillRect(dc, &r, k);
    r.left = p.right; r.right = c.right; FillRect(dc, &r, k);
}
static void CamMenuBuild(void) {
    while (GetMenuItemCount(g_camPopDev) > 0) DeleteMenu(g_camPopDev, 0, MF_BYPOSITION);
    while (GetMenuItemCount(g_camPopRes) > 0) DeleteMenu(g_camPopRes, 0, MF_BYPOSITION);
    for (int i = 0; i < g_ncam; i++) AppendMenuW(g_camPopDev, MF_STRING, CAM_DEV + i, g_camName[i]);
    if (g_ncam) CheckMenuRadioItem(g_camPopDev, 0, g_ncam - 1, g_curDev, MF_BYPOSITION);
    for (int i = 0; i < g_nres; i++) {
        wchar_t t[48]; int fps = (int)((10000000 + g_res[i].iv / 2) / g_res[i].iv);
        wsprintfW(t, L"%d×%d  %d fps", g_res[i].w, g_res[i].h, fps);
        AppendMenuW(g_camPopRes, MF_STRING, CAM_RES + i, t);
    }
    if (g_nres) CheckMenuRadioItem(g_camPopRes, 0, g_nres - 1, g_curRes, MF_BYPOSITION);
    while (GetMenuItemCount(g_camPopSet) > 0) RemoveMenu(g_camPopSet, 0, MF_BYPOSITION);      // подменю (поворот, камера телефона) не уничтожать
    const wchar_t *sn[4] = {Tr(L_CAM_P0), Tr(L_CAM_P1), Tr(L_CAM_P2), Tr(L_CAM_P3)};
    for (int k = 0; k < 4; k++) {
        IUnknown *o = CamObj(k);
        AppendMenuW(g_camPopSet, o ? MF_STRING : MF_STRING | MF_GRAYED, CAM_SET + k, sn[k]);
        if (o) o->Release();
    }
    AppendMenuW(g_camPopSet, MF_SEPARATOR, 0, NULL);
    while (GetMenuItemCount(g_camPopRot) > 0) DeleteMenu(g_camPopRot, 0, MF_BYPOSITION);
    for (int k = 0; k < 4; k++) { wchar_t t[8]; wsprintfW(t, L"%d°", k * 90); AppendMenuW(g_camPopRot, MF_STRING | (g_sg ? 0 : MF_GRAYED), CAM_ROT + k, t); }
    CheckMenuRadioItem(g_camPopRot, 0, 3, g_camRot, MF_BYPOSITION);
    AppendMenuW(g_camPopSet, MF_POPUP, (UINT_PTR)g_camPopRot, Tr(L_CAM_ROT));
    AppendMenuW(g_camPopSet, MF_STRING | (g_phVert ? MF_CHECKED : 0), 780, Tr(L_PH_VERT));      // «Вертикально» - на уровне «Настройки», не в подменю камеры телефона
    AppendMenuW(g_camPopSet, MF_POPUP, (UINT_PTR)g_camPopPh, Tr(L_TRAY_PHONE));
    while (GetMenuItemCount(g_camPopRec) > 0) DeleteMenu(g_camPopRec, 0, MF_BYPOSITION);
    if (g_curDev < g_ncam) {
        AppendMenuW(g_camPopRec, MF_STRING | (CamRecOn(g_camName[g_curDev]) ? MF_CHECKED : 0), CAM_REC, Tr(L_CAM_RECON));
        AppendMenuW(g_camPopRec, MF_STRING, CAM_REC + 1, Tr(L_CAM_RECSET));
    }
    { wchar_t t[80] = L""; if (g_cfgCamTop) lstrcpyW(t, L"\x2713 "); Cat(t, 80, Tr(L_CAM_TOP));      // у пунктов строки меню нет галочки - знак в тексте
      ModifyMenuW(g_camMenu, CAM_TOP, MF_BYCOMMAND | MF_STRING | MF_RIGHTJUSTIFY, CAM_TOP, t); }
    DrawMenuBar(g_hwndCam);
}
static void CamQuerySize(void) {          // реальный размер картинки из графа
    IBasicVideo *bv;
    if (g_gb && SUCCEEDED(g_gb->QueryInterface(IID_IBasicVideo, (void **)&bv))) {
        long a = 0, b = 0;
        if (SUCCEEDED(bv->GetVideoSize(&a, &b)) && a > 0 && b > 0) { g_vidW = a; g_vidH = b; }
        bv->Release();
    }
}
// объекты со страницами свойств: 0 - фильтр камеры, 1 - capture-пин, 2 - preview-пин, 3 - crossbar
static IUnknown *CamObj(int k) {
    IUnknown *o = NULL;
    if (!g_cgb || !g_capf) return NULL;
    if (k == 0) { o = g_capf; o->AddRef(); }
    else if (k == 3) g_cgb->FindInterface(&LOOK_UPSTREAM_ONLY, NULL, g_capf, IID_IUnknown, (void **)&o);
    else g_cgb->FindInterface(k == 1 ? &PIN_CATEGORY_CAPTURE : &PIN_CATEGORY_PREVIEW, &MEDIATYPE_Video, g_capf, IID_IUnknown, (void **)&o);
    ISpecifyPropertyPages *sp;
    if (!o) return NULL;
    CAUUID ca; ca.cElems = 0;
    if (SUCCEEDED(o->QueryInterface(IID_ISpecifyPropertyPages, (void **)&sp))) {     // серым, если страниц свойств нет
        if (SUCCEEDED(sp->GetPages(&ca))) CoTaskMemFree(ca.pElems);
        sp->Release();
    }
    if (!ca.cElems) { o->Release(); o = NULL; }
    return o;
}
static void CamProps(int k) {
    IUnknown *o = CamObj(k); if (!o) return;
    ISpecifyPropertyPages *sp; CAUUID ca;
    if (SUCCEEDED(o->QueryInterface(IID_ISpecifyPropertyPages, (void **)&sp))) {
        if (SUCCEEDED(sp->GetPages(&ca))) {
            if (k == 1 || k == 2) g_mc->Stop();      // формат потока меняется только на остановленном графе
            OleCreatePropertyFrame(g_hwndCam, 0, 0, Tr(L_CAM_PTITLE), 1, &o, ca.cElems, ca.pElems, 0, 0, NULL);
            CoTaskMemFree(ca.pElems);
            if (k == 1 || k == 2) { g_mc->Run(); CamQuerySize(); }
        }
        sp->Release();
    }
    o->Release();
}
static BOOL CamStart(int dev, int ri) {
    CamStop();
    g_curDev = dev; g_curRes = 0;
    CamPvInit(); CamRecYield(g_camName[dev]);                    // регистратор отпускает камеру
    CamEnum(dev, &g_capf);
    BOOL ok = g_capf != NULL;
    if (ok) ok = SUCCEEDED(CoCreateInstance(CLSID_FilterGraph, NULL, CLSCTX_INPROC_SERVER, IID_IGraphBuilder, (void **)&g_gb))
              && SUCCEEDED(CoCreateInstance(CLSID_CaptureGraphBuilder2, NULL, CLSCTX_INPROC_SERVER, IID_ICaptureGraphBuilder2, (void **)&g_cgb));
    if (ok) {
        g_cgb->SetFiltergraph(g_gb); g_gb->AddFilter(g_capf, L"Cam");
        CamLoadRes();
        if (ri < 0) {                           // -1: разрешение из ini, иначе самое большое
            ri = 0;
            int fk = -1;
            for (int k = 0; k < g_nres; k++) if (g_res[k].w == g_cfgCamW && g_res[k].h == g_cfgCamH) {
                if (fk < 0) fk = k;                                                       // первый - с наибольшей частотой
                if (g_cfgCamFps > 0 && (int)((10000000 + g_res[k].iv / 2) / g_res[k].iv) == g_cfgCamFps) { fk = k; break; }
            }
            if (fk >= 0) ri = fk;
        }
        if (ri >= g_nres) ri = 0;
        if (g_nres) CamSetFmt(ri);
        g_curRes = ri;
        BOOL sgok = FALSE;                                       // превью через SampleGrabber (кадры для регистратора); не вышло - обычное превью
        if (SUCCEEDED(CoCreateInstance(CLSID_SampleGrabber, NULL, CLSCTX_INPROC_SERVER, IID_IBaseFilter, (void **)&g_sgf)) && SUCCEEDED(g_sgf->QueryInterface(IID_ISampleGrabber, (void **)&g_sg))) {
            AM_MEDIA_TYPE gmt; memset(&gmt, 0, sizeof gmt); gmt.majortype = MEDIATYPE_Video; gmt.subtype = MEDIASUBTYPE_RGB24;
            g_sg->SetMediaType(&gmt); g_sg->SetBufferSamples(FALSE); g_sg->SetCallback(&g_cb, 1);
            g_gb->AddFilter(g_sgf, L"Grab");
            sgok = SUCCEEDED(g_cgb->RenderStream(&PIN_CATEGORY_PREVIEW, &MEDIATYPE_Video, g_capf, g_sgf, NULL));
            if (sgok) {
                AM_MEDIA_TYPE cmt; memset(&cmt, 0, sizeof cmt);
                if (SUCCEEDED(g_sg->GetConnectedMediaType(&cmt)) && cmt.formattype == FORMAT_VideoInfo && cmt.cbFormat >= sizeof(VIDEOINFOHEADER)) {
                    VIDEOINFOHEADER *vi = (VIDEOINFOHEADER *)cmt.pbFormat; g_sgW = vi->bmiHeader.biWidth; g_sgH = vi->bmiHeader.biHeight; g_sgTop = g_sgH < 0; if (g_sgH < 0) g_sgH = -g_sgH;
                }
                if (cmt.cbFormat) CoTaskMemFree(cmt.pbFormat);
                if (cmt.pUnk) cmt.pUnk->Release();
            } else {
                g_sg->SetCallback(NULL, 1); g_sg->Release(); g_sg = NULL; g_gb->RemoveFilter(g_sgf); g_sgf->Release(); g_sgf = NULL;
            }
        }
        BOOL rok = sgok || SUCCEEDED(g_cgb->RenderStream(&PIN_CATEGORY_PREVIEW, &MEDIATYPE_Video, g_capf, NULL, NULL));
        ok = rok && SUCCEEDED(g_gb->QueryInterface(IID_IVideoWindow, (void **)&g_vwin))
          && SUCCEEDED(g_gb->QueryInterface(IID_IMediaControl, (void **)&g_mc));
    }
    if (!ok) { CamStop(); g_nres = 0; Toast(Tr(L_CAM_BUSY)); return FALSE; }
    g_vidW = g_nres ? g_res[ri].w : 640; g_vidH = g_nres ? g_res[ri].h : 480;
    CamQuerySize();
    g_vwin->put_Owner((OAHWND)g_hwndCam);
    g_vwin->put_MessageDrain((OAHWND)g_hwndCam);
    g_vwin->put_WindowStyle(WS_CHILD | WS_CLIPSIBLINGS | WS_CLIPCHILDREN);
    g_vwin->put_AutoShow(OAFALSE);       // иначе рендерер сам показывает окно при Run/смене состояния (и при переезде на другой монитор) - поверх повёрнутой картинки, мелькание
    CamLayout();
    g_vwin->put_Visible(OATRUE);
    { CamRec *cr = CrGet(g_camName[dev], FALSE); CamApplyRot(cr ? cr->rot : 0); }     // поворот этой камеры из ini
    g_mc->Run();
    CrKey(g_camName[dev], g_camBusy);
    wchar_t t[120]; wsprintfW(t, Tr(L_CAM_TITLE), g_camName[dev]); SetWindowTextW(g_hwndCam, t);
    return TRUE;
}
// отступы рамки окна и предельный размер клиентской области: 3/4 монитора
static void CamLimits(HMONITOR mon, int *dw, int *dh, int *mcw, int *mch) {
    MONITORINFO mi; mi.cbSize = sizeof mi; GetMonitorInfoW(mon, &mi);
    RECT r = {0, 0, 0, 0}; AdjustWindowRectEx(&r, CAMSTYLE, TRUE, 0);
    *dw = r.right - r.left; *dh = r.bottom - r.top;
    *mcw = (mi.rcMonitor.right - mi.rcMonitor.left) * 9 / 10 - *dw;
    *mch = (mi.rcMonitor.bottom - mi.rcMonitor.top) * 9 / 10 - *dh;
}
static void CamSizeWindow(BOOL center) {      // родной размер картинки, но не больше 3/4 монитора; не увеличиваем
    if (g_camFull || g_vidW <= 0) return;
    POINT pt; GetCursorPos(&pt);
    HMONITOR mon = MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST);
    if (!center) mon = MonitorFromWindow(g_hwndCam, MONITOR_DEFAULTTONEAREST);
    int dw, dh, mcw, mch; CamLimits(mon, &dw, &dh, &mcw, &mch);
    int vw = CamVW(), vh = CamVH(), cw = vw, ch = vh;
    BOOL saved = center && g_cfgWin[2] > dw;     // при открытии - размер и место из ini
    if (saved) { cw = g_cfgWin[2] - dw; ch = MulDiv(cw, vh, vw); }
    if (cw > mcw) { cw = mcw; ch = MulDiv(cw, vh, vw); }
    if (ch > mch) { ch = mch; cw = MulDiv(ch, vw, vh); }
    int W = cw + dw, H = ch + dh;
    RECT sr = {g_cfgWin[0], g_cfgWin[1], g_cfgWin[0] + W, g_cfgWin[1] + H};
    if (saved && MonitorFromRect(&sr, MONITOR_DEFAULTTONULL))
        SetWindowPos(g_hwndCam, NULL, sr.left, sr.top, W, H, SWP_NOZORDER | SWP_NOACTIVATE);
    else if (center) {
        MONITORINFO mi; mi.cbSize = sizeof mi; GetMonitorInfoW(mon, &mi);
        SetWindowPos(g_hwndCam, NULL, (mi.rcMonitor.left + mi.rcMonitor.right - W) / 2, (mi.rcMonitor.top + mi.rcMonitor.bottom - H) / 2, W, H, SWP_NOZORDER | SWP_NOACTIVATE);
    } else SetWindowPos(g_hwndCam, NULL, 0, 0, W, H, SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOMOVE);
    CamLayout();
}
static void CamPhVertChanged(void) {          // переключили «Вертикально» у камеры телефона - окно просмотра подстраивается под ориентацию видео
    if (g_hwndCam && IsWindow(g_hwndCam) && g_vidW > 0) { CamViewReset(); CamSizeWindow(FALSE); InvalidateRect(g_hwndCam, NULL, TRUE); }
}
static void CamFull(BOOL on) {
    if (on == g_camFull) return;
    if (on) {
        MONITORINFO mi; mi.cbSize = sizeof mi;
        GetMonitorInfoW(MonitorFromWindow(g_hwndCam, MONITOR_DEFAULTTONEAREST), &mi);
        GetWindowRect(g_hwndCam, &g_camSaved);
        g_camFull = TRUE;
        SetMenu(g_hwndCam, NULL);
        SetWindowLongW(g_hwndCam, GWL_STYLE, WS_POPUP | WS_VISIBLE);
        SetWindowPos(g_hwndCam, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top, SWP_FRAMECHANGED | SWP_SHOWWINDOW);
    } else {
        g_camFull = FALSE;
        SetWindowLongW(g_hwndCam, GWL_STYLE, CAMSTYLE | WS_VISIBLE);
        SetMenu(g_hwndCam, g_camMenu);
        SetWindowPos(g_hwndCam, NULL, g_camSaved.left, g_camSaved.top, g_camSaved.right - g_camSaved.left, g_camSaved.bottom - g_camSaved.top, SWP_FRAMECHANGED | SWP_NOZORDER | SWP_SHOWWINDOW);
    }
    CamLayout();
}
static void CamSave(void) {                  // запомнить в ini камеру, разрешение, положение и размер окна
    wchar_t v[64]; RECT r;
    if (g_camFull) r = g_camSaved;
    else { WINDOWPLACEMENT wp; wp.length = sizeof wp; GetWindowPlacement(g_hwndCam, &wp); r = wp.rcNormalPosition; }
    g_cfgWin[0] = r.left; g_cfgWin[1] = r.top; g_cfgWin[2] = r.right - r.left; g_cfgWin[3] = r.bottom - r.top;
    wsprintfW(v, L"%d,%d,%d,%d", g_cfgWin[0], g_cfgWin[1], g_cfgWin[2], g_cfgWin[3]);
    IniSet(L"Camera", L"Window", v);
    if (g_curDev < g_ncam) { lstrcpynW(g_cfgCamDev, g_camName[g_curDev], 80); IniSet(L"Camera", L"Device", g_cfgCamDev); }
    if (g_nres > 0) {
        g_cfgCamW = g_res[g_curRes].w; g_cfgCamH = g_res[g_curRes].h;
        g_cfgCamFps = (int)((10000000 + g_res[g_curRes].iv / 2) / g_res[g_curRes].iv);
        wsprintfW(v, L"%dx%d@%d", g_cfgCamW, g_cfgCamH, g_cfgCamFps); IniSet(L"Camera", L"Resolution", v);
    }
}
static LRESULT CALLBACK CamProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_COMMAND: {
        int id = LOWORD(w);
        if (id >= CAM_DEV && id < CAM_DEV + 16) { if (CamStart(id - CAM_DEV, 0)) CamSizeWindow(FALSE); CamMenuBuild(); }
        else if (id >= CAM_RES && id < CAM_RES + 64) { if (CamStart(g_curDev, id - CAM_RES)) CamSizeWindow(FALSE); CamMenuBuild(); }
        else if (id >= CAM_SET && id < CAM_SET + 4) { CamProps(id - CAM_SET); CamSizeWindow(FALSE); CamMenuBuild(); }
        else if (id >= CAM_ROT && id < CAM_ROT + 4 && g_curDev < g_ncam) {      // поворот: на лету, запоминается для этой камеры
            int r = id - CAM_ROT; CamRec *cr = CrGet(g_camName[g_curDev], TRUE);
            if (cr && g_sg) {
                cr->rot = r; wchar_t s[80] = L"Cam:", v[8]; Cat(s, 80, cr->name); wsprintfW(v, L"%d", r * 90); IniSet(s, L"Rotate", v);
                CamApplyRot(r); CamSizeWindow(FALSE); CamMenuBuild();
            }
        }
        else if (id >= 780 && id < 790) PhMenuCmd(id);                               // подменю «Камера телефона»
        else if (id == CAM_FULL) CamFull(!g_camFull);
        else if (id == CAM_TOP) {                                                    // поверх окон: на лету, запоминается в [Camera] OnTop
            g_cfgCamTop = !g_cfgCamTop; IniSet(L"Camera", L"OnTop", g_cfgCamTop ? L"1" : L"0");
            SetWindowPos(h, g_cfgCamTop ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE); CamMenuBuild();
        }
        else if (id == CAM_REC && g_curDev < g_ncam) { CamRecToggle(g_camName[g_curDev]); CamMenuBuild(); }
        else if (id == CAM_REC + 1 && g_curDev < g_ncam) CamRecDlg(g_camName[g_curDev]);
        return 0;
    }
    case WM_KEYDOWN:
        if (w == VK_F11) CamFull(!g_camFull); else if (w == VK_ESCAPE) CamFull(FALSE);
        return 0;
    case WM_SIZE: CamLayout(); return 0;
    case WM_MOUSEWHEEL:                                                              // Ctrl+колесо - зум вида под курсором (сообщения от окна рендерера приходят через MessageDrain)
        if (GetKeyState(VK_CONTROL) & 0x8000) {
            POINT pt; GetCursorPos(&pt); ScreenToClient(h, &pt);
            long long Wc = g_camZr.right - g_camZr.left, Hc = g_camZr.bottom - g_camZr.top, pw = g_camPic.right - g_camPic.left, ph = g_camPic.bottom - g_camPic.top; if (Wc <= 0 || Hc <= 0) return 0;
            long long fx = (pt.x - g_camZr.left) * 10000 / Wc, fy = (pt.y - g_camZr.top) * 10000 / Hc;       // доля картинки под курсором
            int z = g_camZ, z2 = (short)HIWORD(w) > 0 ? z * 115 / 100 + 1 : z * 100 / 115; if (z2 < 100) z2 = 100; if (z2 > 800) z2 = 800;
            g_camZ = z2; long long W2 = pw * z2 / 100, H2 = ph * z2 / 100; if (W2 <= 0 || H2 <= 0) return 0;
            g_camCx = (int)((g_camPic.left + pw / 2 - (pt.x - fx * W2 / 10000)) * 10000 / W2); g_camCy = (int)((g_camPic.top + ph / 2 - (pt.y - fy * H2 / 10000)) * 10000 / H2);
            CamLayout(); InvalidateRect(h, NULL, FALSE); return 0;
        }
        break;
    case WM_MBUTTONDOWN: {                                                           // средняя кнопка - тянуть картинку; двойной клик - сбросить зум
        static DWORD lt; DWORD t = GetTickCount();
        if (t - lt <= GetDoubleClickTime()) { lt = 0; CamViewReset(); CamLayout(); InvalidateRect(h, NULL, FALSE); return 0; }
        lt = t; if (g_camZ > 100) { SetCapture(h); GetCursorPos(&g_camPan); ScreenToClient(h, &g_camPan); g_camPan0.x = g_camCx; g_camPan0.y = g_camCy; }
        return 0;
    }
    case WM_MOUSEMOVE:
        if (GetCapture() == h && g_camZ > 100) {
            POINT pt; GetCursorPos(&pt); ScreenToClient(h, &pt); long long Wc = g_camZr.right - g_camZr.left, Hc = g_camZr.bottom - g_camZr.top; if (Wc <= 0 || Hc <= 0) return 0;
            g_camCx = (int)(g_camPan0.x - (pt.x - g_camPan.x) * 10000 / Wc); g_camCy = (int)(g_camPan0.y - (pt.y - g_camPan.y) * 10000 / Hc);
            CamLayout(); InvalidateRect(h, NULL, FALSE);
        }
        return 0;
    case WM_MBUTTONUP: if (GetCapture() == h) ReleaseCapture(); return 0;
    case WM_INITMENUPOPUP:
        if ((HMENU)w == g_camPopSet) CheckMenuItem(g_camPopSet, 780, MF_BYCOMMAND | (g_phVert ? MF_CHECKED : MF_UNCHECKED));      // галочка «Вертикально» актуальна и после действия phonevertical
        if ((HMENU)w == g_camPopPh) PhMenuFill(g_camPopPh);                          // статус камеры телефона - свежий при каждом открытии
        break;
    case WM_PAINT:
        if (g_camRot) { PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); CamPaintRot(dc); EndPaint(h, &ps); return 0; }
        break;
    case WM_ERASEBKGND: { RECT r; GetClientRect(h, &r); FillRect((HDC)w, &r, (HBRUSH)GetStockObject(BLACK_BRUSH)); return 1; }
    case WM_GETMINMAXINFO:
        if (!g_camFull) {
            MINMAXINFO *mm = (MINMAXINFO *)l; int dw, dh, mcw, mch;
            CamLimits(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &dw, &dh, &mcw, &mch);
            mm->ptMaxTrackSize.x = mcw + dw; mm->ptMaxTrackSize.y = mch + dh;
            mm->ptMinTrackSize.x = 220; mm->ptMinTrackSize.y = 160;       // вертикальное окно при сохранении пропорций уже не влезало в прежний минимум 480
        }
        return 0;
    case WM_SIZING:
        if (!g_camFull && g_vidW > 0) {          // тянем рамку - держим пропорции картинки
            RECT *r = (RECT *)l, wr, cr; GetWindowRect(h, &wr); GetClientRect(h, &cr);
            int dw = wr.right - wr.left - cr.right, dh = wr.bottom - wr.top - cr.bottom, a, b, mcw, mch;
            CamLimits(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &a, &b, &mcw, &mch);
            int cw = r->right - r->left - dw, ch = r->bottom - r->top - dh;
            int vw = CamVW(), vh = CamVH();
            if (w == WMSZ_TOP || w == WMSZ_BOTTOM) cw = MulDiv(ch, vw, vh); else ch = MulDiv(cw, vh, vw);
            if (cw > mcw) { cw = mcw; ch = MulDiv(cw, vh, vw); }
            if (ch > mch) { ch = mch; cw = MulDiv(ch, vw, vh); }
            if (w == WMSZ_LEFT || w == WMSZ_TOPLEFT || w == WMSZ_BOTTOMLEFT) r->left = r->right - (cw + dw); else r->right = r->left + cw + dw;
            if (w == WMSZ_TOP || w == WMSZ_TOPLEFT || w == WMSZ_TOPRIGHT) r->top = r->bottom - (ch + dh); else r->bottom = r->top + ch + dh;
            return TRUE;
        }
        break;
    case WM_CLOSE: CamSave(); DestroyWindow(h); return 0;
    case WM_DESTROY:
        CamStop();
        if (g_camFull) DestroyMenu(g_camMenu);
        g_camFull = FALSE; g_hwndCam = NULL;
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
static void CamOpen(void) {
    if (g_hwndCam) { if (IsIconic(g_hwndCam)) ShowWindow(g_hwndCam, SW_RESTORE); SetForegroundWindow(g_hwndCam); return; }
    g_ncam = CamEnum(-1, NULL);
    if (!g_ncam) { Toast(Tr(L_CAM_NONE)); return; }
    RegClass(L"DKCam", CamProc, 0);
    g_camMenu = CreateMenu(); g_camPopDev = CreatePopupMenu(); g_camPopRes = CreatePopupMenu(); g_camPopSet = CreatePopupMenu(); g_camPopRec = CreatePopupMenu(); g_camPopRot = CreatePopupMenu(); g_camPopPh = CreatePopupMenu();
    AppendMenuW(g_camMenu, MF_POPUP, (UINT_PTR)g_camPopDev, Tr(L_CAM_MCAM));
    AppendMenuW(g_camMenu, MF_POPUP, (UINT_PTR)g_camPopRes, Tr(L_CAM_MRES));
    AppendMenuW(g_camMenu, MF_POPUP, (UINT_PTR)g_camPopSet, Tr(L_CAM_MSET));
    AppendMenuW(g_camMenu, MF_POPUP, (UINT_PTR)g_camPopRec, Tr(L_CAM_MREC));
    AppendMenuW(g_camMenu, MF_STRING, CAM_FULL, Tr(L_CAM_FULL));
    AppendMenuW(g_camMenu, MF_STRING | MF_RIGHTJUSTIFY, CAM_TOP, Tr(L_CAM_TOP));      // справа; галочку в тексте ставит CamMenuBuild
    g_hwndCam = CreateWindowExW(g_cfgCamTop ? WS_EX_TOPMOST : 0, L"DKCam", Tr(L_CAM_WND), CAMSTYLE, CW_USEDEFAULT, CW_USEDEFAULT, 640, 480, NULL, g_camMenu, g_inst, NULL);
    if (!g_hwndCam) { DestroyMenu(g_camMenu); return; }
    int dev = 0;
    for (int i = 0; i < g_ncam; i++) if (!lstrcmpiW(g_camName[i], g_cfgCamDev)) dev = i;
    CamStart(dev, -1);
    CamMenuBuild();
    CamSizeWindow(TRUE);
    ShowWindow(g_hwndCam, SW_SHOW);
    SetForegroundWindow(g_hwndCam);
}

/* ---------- регистратор веб-камеры: кадр раз в N секунд в Папка\Камера\год\месяц\день\чч-мм-сс.jpg, лимит размера папки ---------- */
static HWND g_hwndRec;                                  // окно настроек регистратора (для IsDialogMessage)
namespace CamRecNs {
using namespace Gdiplus;
using namespace Gdiplus::DllExports;
static const GUID kJpg = {0x557cf401, 0x1a04, 0x11d3, {0x9a, 0x73, 0x00, 0x00, 0xf8, 0x1e, 0xf3, 0x2e}};
struct Grab { IGraphBuilder *gb; ICaptureGraphBuilder2 *cg; IBaseFilter *cap, *sgf, *nr; ISampleGrabber *sg; IMediaControl *mc; };
struct Slot { Grab g; BOOL open, scanned, armed, hasPrev; DWORD next; ULONGLONG used; BYTE prev[768]; wchar_t root[MAX_PATH]; };
static Slot sl[16]; static HANDLE th; static volatile LONG stopF; static CRITICAL_SECTION cs; static BOOL csInit;

static void Sect(const wchar_t *key, wchar_t *out) { lstrcpyW(out, L"Cam:"); Cat(out, 80, key); }
static void SaveCam(CamRec *c) {
    wchar_t s[80], v[16]; Sect(c->name, s);
    IniSet(s, L"Enabled", c->on ? L"1" : L"0");
    wsprintfW(v, L"%d", c->interval); IniSet(s, L"Interval", v);
    wsprintfW(v, L"%d", c->limitMB); IniSet(s, L"LimitMB", v);
    wsprintfW(v, L"%d", c->quality); IniSet(s, L"Quality", v);
    wsprintfW(v, L"%d", c->minFree); IniSet(s, L"MinFreeMB", v);
    wsprintfW(v, L"%d", c->hFrom); IniSet(s, L"From", v);
    wsprintfW(v, L"%d", c->hTo); IniSet(s, L"To", v);
    wsprintfW(v, L"%d", c->motion); IniSet(s, L"Motion", v);
    IniSet(s, L"SkipDark", c->dark ? L"1" : L"0"); IniSet(s, L"Stamp", c->stamp ? L"1" : L"0");
    if (c->dir[0]) IniSet(s, L"Dir", c->dir);
}
static void BaseDir(CamRec *c, wchar_t *d) {
    if (c->dir[0]) { lstrcpynW(d, c->dir, MAX_PATH); return; }
    if (SHGetFolderPathW(NULL, 0x27, NULL, 0, d) != S_OK) lstrcpynW(d, g_dir, MAX_PATH);     // CSIDL_MYPICTURES
    Cat(d, MAX_PATH, L"\\DKeys");
}
static void FsName(const wchar_t *n, wchar_t *o) {
    int i = 0; for (; n[i] && i < 62; i++) { wchar_t ch = n[i]; o[i] = (ch < 32 || ch == L'\\' || ch == L'/' || ch == L':' || ch == L'*' || ch == L'?' || ch == L'"' || ch == L'<' || ch == L'>' || ch == L'|') ? L'_' : ch; }
    while (i > 0 && (o[i - 1] == L'.' || o[i - 1] == L' ')) i--;
    if (!i) { o[0] = L'_'; i = 1; }
    o[i] = 0;
}
static void MkDirs(const wchar_t *p) {
    wchar_t t[MAX_PATH]; lstrcpynW(t, p, MAX_PATH);
    for (int i = 3; t[i]; i++) if (t[i] == L'\\') { t[i] = 0; CreateDirectoryW(t, NULL); t[i] = L'\\'; }
    CreateDirectoryW(t, NULL);
}
static ULONGLONG DirSize(const wchar_t *dir, int depth) {
    ULONGLONG s = 0; wchar_t pat[MAX_PATH]; lstrcpynW(pat, dir, MAX_PATH); Cat(pat, MAX_PATH, L"\\*");
    WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW(pat, &fd); if (h == INVALID_HANDLE_VALUE) return 0;
    do {
        if (fd.cFileName[0] == L'.') continue;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) { if (depth < 4) { wchar_t sub[MAX_PATH]; lstrcpynW(sub, dir, MAX_PATH); Cat(sub, MAX_PATH, L"\\"); Cat(sub, MAX_PATH, fd.cFileName); s += DirSize(sub, depth + 1); } }
        else s += ((ULONGLONG)fd.nFileSizeHigh << 32) | fd.nFileSizeLow;
    } while (FindNextFileW(h, &fd));
    FindClose(h); return s;
}
static BOOL Oldest(const wchar_t *dir, int depth, wchar_t *out, ULONGLONG *sz) {   // самый старый jpg: имена год/месяц/день/время сортируются как строки
    for (int tries = 0; tries < 40; tries++) {
        wchar_t best[MAX_PATH]; best[0] = 0; ULONGLONG bs = 0;
        wchar_t pat[MAX_PATH]; lstrcpynW(pat, dir, MAX_PATH); Cat(pat, MAX_PATH, L"\\*");
        WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW(pat, &fd); if (h == INVALID_HANDLE_VALUE) return FALSE;
        do {
            if (fd.cFileName[0] == L'.') continue;
            BOOL isd = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
            if (depth < 3) { if (!isd) continue; }
            else { int l = lstrlenW(fd.cFileName); if (isd || l < 5 || lstrcmpiW(fd.cFileName + l - 4, L".jpg")) continue; }
            if (!best[0] || lstrcmpiW(fd.cFileName, best) < 0) { lstrcpynW(best, fd.cFileName, MAX_PATH); bs = ((ULONGLONG)fd.nFileSizeHigh << 32) | fd.nFileSizeLow; }
        } while (FindNextFileW(h, &fd));
        FindClose(h);
        if (!best[0]) return FALSE;
        wchar_t full[MAX_PATH]; lstrcpynW(full, dir, MAX_PATH); Cat(full, MAX_PATH, L"\\"); Cat(full, MAX_PATH, best);
        if (depth == 3) { lstrcpynW(out, full, MAX_PATH); *sz = bs; return TRUE; }
        if (Oldest(full, depth + 1, out, sz)) return TRUE;
        RemoveDirectoryW(full);                                                       // пустая папка
    }
    return FALSE;
}
static void Prune(const wchar_t *root, ULONGLONG *used, ULONGLONG limit) {          // удаляет старые кадры, пока размер больше лимита (до 95 %)
    if (*used <= limit) return;
    ULONGLONG target = limit - limit / 20;
    for (int i = 0; i < 200000 && *used > target; i++) {
        wchar_t f[MAX_PATH]; ULONGLONG sz = 0;
        if (!Oldest(root, 0, f, &sz) || !DeleteFileW(f)) break;
        *used = *used > sz ? *used - sz : 0;
    }
}
static BOOL SaveJpg(const wchar_t *path, BYTE *buf, int w, int h, BOOL top, int q, const wchar_t *stamp) {
    int stride = (w * 3 + 3) & ~3; GpBitmap *bmp = NULL;
    BYTE *scan0 = top ? buf : buf + (size_t)(h - 1) * stride;
    if (GdipCreateBitmapFromScan0(w, h, top ? stride : -stride, PixelFormat24bppRGB, scan0, &bmp) != Ok || !bmp) return FALSE;
    if (stamp) {                                                                         // дата и время: белый текст с чёрной тенью внизу слева
        GpGraphics *g = NULL; GpFontFamily *ff = NULL; GpFont *fo = NULL; GpSolidFill *wb = NULL, *kb = NULL;
        if (GdipGetImageGraphicsContext((GpImage *)bmp, &g) == Ok && g) {
            float sz = (float)(h / 24 < 12 ? 12 : h / 24);
            GdipSetTextRenderingHint(g, TextRenderingHintAntiAlias);
            if (GdipCreateFontFamilyFromName(L"Segoe UI", NULL, &ff) == Ok && GdipCreateFont(ff, sz, 1, UnitPixel, &fo) == Ok) {
                GdipCreateSolidFill(0xFFFFFFFF, &wb); GdipCreateSolidFill(0xFF000000, &kb);
                RectF r1, r2; r1.X = sz * 0.5f + 1; r1.Y = (float)h - sz * 1.9f + 1; r1.Width = (float)w; r1.Height = sz * 1.6f; r2 = r1; r2.X -= 1; r2.Y -= 1;
                GdipDrawString(g, stamp, -1, fo, &r1, NULL, kb); GdipDrawString(g, stamp, -1, fo, &r2, NULL, wb);
                GdipDeleteBrush(wb); GdipDeleteBrush(kb); GdipDeleteFont(fo);
            }
            if (ff) GdipDeleteFontFamily(ff);
            GdipDeleteGraphics(g);
        }
    }
    EncoderParameters ep; ep.Count = 1; ep.Parameter[0].Guid = EncoderQuality; ep.Parameter[0].Type = EncoderParameterValueTypeLong; ep.Parameter[0].NumberOfValues = 1;
    ULONG qv = (ULONG)q; ep.Parameter[0].Value = &qv;
    BOOL ok = GdipSaveImageToFile((GpImage *)bmp, path, &kJpg, &ep) == Ok;
    GdipDisposeImage((GpImage *)bmp); return ok;
}
static void Grid(BYTE *buf, int w, int h, BYTE *out) {                                   // 32x24 точки яркости (одна на ячейку) - для тёмных кадров и движения
    int stride = (w * 3 + 3) & ~3;
    for (int gy = 0; gy < 24; gy++) for (int gx = 0; gx < 32; gx++) {
        BYTE *px = buf + (size_t)((gy * h + h / 2) / 24) * stride + (size_t)((gx * w + w / 2) / 32) * 3;
        out[gy * 32 + gx] = (BYTE)((px[0] + px[1] + px[2]) / 3);
    }
}
static BOOL InHours(CamRec *c) {
    if (c->hFrom == c->hTo || (c->hFrom == 0 && c->hTo == 24)) return TRUE;
    SYSTEMTIME st; GetLocalTime(&st); int hr = st.wHour;
    return c->hFrom < c->hTo ? (hr >= c->hFrom && hr < c->hTo) : (hr >= c->hFrom || hr < c->hTo);
}
static void CamRoot(CamRec *c, wchar_t *root) { wchar_t fs[64]; BaseDir(c, root); Cat(root, MAX_PATH, L"\\"); FsName(c->name, fs); Cat(root, MAX_PATH, fs); }
static void Shot(CamRec *c, Slot *s, BYTE *buf, int w, int h, BOOL top) {
    wchar_t root[MAX_PATH], path[MAX_PATH]; SYSTEMTIME st; GetLocalTime(&st);
    BYTE gr[768];
    if (c->dark || c->motion) {
        Grid(buf, w, h, gr);
        if (c->dark) { int sum = 0; for (int i = 0; i < 768; i++) sum += gr[i]; if (sum / 768 < 6) return; }       // почти чёрный кадр (закрытая/виртуальная камера)
        if (c->motion && s->hasPrev) { int df = 0; for (int i = 0; i < 768; i++) df += gr[i] > s->prev[i] ? gr[i] - s->prev[i] : s->prev[i] - gr[i]; if (df / 768 < c->motion) return; }
    }
    CamRoot(c, root);
    if (!s->scanned || lstrcmpiW(s->root, root)) { lstrcpynW(s->root, root, MAX_PATH); s->used = DirSize(root, 0); s->scanned = TRUE; }
    wsprintfW(path, L"%s\\%04d\\%02d\\%02d", root, st.wYear, st.wMonth, st.wDay); MkDirs(path);
    if (c->minFree > 0) { ULARGE_INTEGER fb; if (GetDiskFreeSpaceExW(path, &fb, NULL, NULL) && fb.QuadPart / 1048576 < (ULONGLONG)c->minFree) return; }     // на диске мало места
    wsprintfW(path + lstrlenW(path), L"\\%02d-%02d-%02d.jpg", st.wHour, st.wMinute, st.wSecond);
    wchar_t stp[24]; wsprintfW(stp, L"%04d-%02d-%02d %02d:%02d:%02d", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    if (SaveJpg(path, buf, w, h, top, c->quality, c->stamp ? stp : NULL)) {
        if (c->motion) { memcpy(s->prev, gr, 768); s->hasPrev = TRUE; }
        WIN32_FILE_ATTRIBUTE_DATA fa;
        if (GetFileAttributesExW(path, GetFileExInfoStandard, &fa)) s->used += ((ULONGLONG)fa.nFileSizeHigh << 32) | fa.nFileSizeLow;
        Prune(root, &s->used, (ULONGLONG)c->limitMB * 1048576);
    }
}
DEFINE_GUID(CLSID_NullRenderer, 0xC1F400A4, 0x3F08, 0x11D3, 0x9F, 0x0B, 0x00, 0x60, 0x08, 0x03, 0x9E, 0x37);
/* --- захват без окна: камера -> SampleGrabber (RGB24) -> NullRenderer --- */
static IBaseFilter *Find(const wchar_t *name) {
    ICreateDevEnum *de; IEnumMoniker *em; IBaseFilter *r = NULL;
    if (FAILED(CoCreateInstance(CLSID_SystemDeviceEnum, NULL, CLSCTX_INPROC_SERVER, IID_ICreateDevEnum, (void **)&de))) return NULL;
    if (de->CreateClassEnumerator(CLSID_VideoInputDeviceCategory, &em, 0) == S_OK) {
        IMoniker *mk;
        while (!r && em->Next(1, &mk, NULL) == S_OK) {
            IPropertyBag *pb; wchar_t nm[80] = L"";
            if (SUCCEEDED(mk->BindToStorage(NULL, NULL, IID_IPropertyBag, (void **)&pb))) {
                VARIANT v; VariantInit(&v);
                if (SUCCEEDED(pb->Read(L"FriendlyName", &v, NULL)) && v.vt == VT_BSTR) lstrcpynW(nm, v.bstrVal, 80);
                VariantClear(&v); pb->Release();
            }
            if (!nm[0]) lstrcpyW(nm, Tr(L_CAM_NAME));
            wchar_t k[64]; CrKey(nm, k);
            if (!lstrcmpiW(k, name)) mk->BindToObject(NULL, NULL, IID_IBaseFilter, (void **)&r);
            mk->Release();
        }
        em->Release();
    }
    de->Release(); return r;
}
static void MaxFmt(ICaptureGraphBuilder2 *cg, IBaseFilter *cap) {                  // самое большое разрешение камеры
    IAMStreamConfig *c = NULL;
    if (FAILED(cg->FindInterface(&PIN_CATEGORY_PREVIEW, &MEDIATYPE_Video, cap, IID_IAMStreamConfig, (void **)&c)))
        cg->FindInterface(&PIN_CATEGORY_CAPTURE, &MEDIATYPE_Video, cap, IID_IAMStreamConfig, (void **)&c);
    if (!c) return;
    int n = 0, sz = 0; BYTE caps[512]; c->GetNumberOfCapabilities(&n, &sz);
    if (sz <= (int)sizeof caps) {
        long long best = 0; int bi = -1;
        for (int i = 0; i < n; i++) {
            AM_MEDIA_TYPE *mt; if (c->GetStreamCaps(i, &mt, caps) != S_OK) continue;
            if (mt->formattype == FORMAT_VideoInfo && mt->cbFormat >= sizeof(VIDEOINFOHEADER)) {
                VIDEOINFOHEADER *vi = (VIDEOINFOHEADER *)mt->pbFormat; long long px = (long long)vi->bmiHeader.biWidth * (vi->bmiHeader.biHeight < 0 ? -vi->bmiHeader.biHeight : vi->bmiHeader.biHeight);
                if (px > best) { best = px; bi = i; }
            }
            FreeMT(mt);
        }
        AM_MEDIA_TYPE *mt;
        if (bi >= 0 && c->GetStreamCaps(bi, &mt, caps) == S_OK) { c->SetFormat(mt); FreeMT(mt); }
    }
    c->Release();
}
static void GrabClose(Grab *g) {
    if (g->mc) g->mc->Stop();
    if (g->sg) g->sg->Release(); if (g->mc) g->mc->Release(); if (g->nr) g->nr->Release(); if (g->sgf) g->sgf->Release();
    if (g->cg) g->cg->Release(); if (g->gb) g->gb->Release(); if (g->cap) g->cap->Release();
    memset(g, 0, sizeof *g);
}
static BOOL GrabOpen(const wchar_t *name, Grab *g) {
    memset(g, 0, sizeof *g);
    g->cap = Find(name); if (!g->cap) return FALSE;
    BOOL ok = SUCCEEDED(CoCreateInstance(CLSID_FilterGraph, NULL, CLSCTX_INPROC_SERVER, IID_IGraphBuilder, (void **)&g->gb))
           && SUCCEEDED(CoCreateInstance(CLSID_CaptureGraphBuilder2, NULL, CLSCTX_INPROC_SERVER, IID_ICaptureGraphBuilder2, (void **)&g->cg))
           && SUCCEEDED(CoCreateInstance(CLSID_SampleGrabber, NULL, CLSCTX_INPROC_SERVER, IID_IBaseFilter, (void **)&g->sgf))
           && SUCCEEDED(g->sgf->QueryInterface(IID_ISampleGrabber, (void **)&g->sg))
           && SUCCEEDED(CoCreateInstance(CLSID_NullRenderer, NULL, CLSCTX_INPROC_SERVER, IID_IBaseFilter, (void **)&g->nr));
    if (ok) {
        g->cg->SetFiltergraph(g->gb); g->gb->AddFilter(g->cap, L"Cam"); g->gb->AddFilter(g->sgf, L"Grab"); g->gb->AddFilter(g->nr, L"Null");
        MaxFmt(g->cg, g->cap);
        AM_MEDIA_TYPE mt; memset(&mt, 0, sizeof mt); mt.majortype = MEDIATYPE_Video; mt.subtype = MEDIASUBTYPE_RGB24;
        g->sg->SetMediaType(&mt); g->sg->SetBufferSamples(TRUE); g->sg->SetOneShot(FALSE);
        ok = SUCCEEDED(g->cg->RenderStream(&PIN_CATEGORY_PREVIEW, &MEDIATYPE_Video, g->cap, g->sgf, g->nr))
          || SUCCEEDED(g->cg->RenderStream(&PIN_CATEGORY_CAPTURE, &MEDIATYPE_Video, g->cap, g->sgf, g->nr));
    }
    ok = ok && SUCCEEDED(g->gb->QueryInterface(IID_IMediaControl, (void **)&g->mc)) && SUCCEEDED(g->mc->Run());
    if (!ok) GrabClose(g);
    return ok;
}
static BYTE *GrabFrame(Grab *g, BOOL fresh, int *w, int *h, BOOL *top) {            // кадр из открытого графа (Alloc), NULL - не получилось
    long sz = 0; DWORD t0 = GetTickCount(); BOOL got = FALSE;
    while (GetTickCount() - t0 < 8000 && !stopF) { if (g->sg->GetCurrentBuffer(&sz, NULL) == S_OK && sz > 0) { got = TRUE; break; } Sleep(50); }
    if (!got) return NULL;
    if (fresh) Sleep(1500);                                                          // автоэкспозиция: первые кадры тёмные
    if (g->sg->GetCurrentBuffer(&sz, NULL) != S_OK || sz <= 0) return NULL;
    BYTE *b = (BYTE *)Alloc(sz); if (!b) return NULL;
    if (g->sg->GetCurrentBuffer(&sz, (long *)b) != S_OK) { Free(b); return NULL; }
    AM_MEDIA_TYPE mt; memset(&mt, 0, sizeof mt); BOOL ok = FALSE;
    if (SUCCEEDED(g->sg->GetConnectedMediaType(&mt)) && mt.formattype == FORMAT_VideoInfo && mt.cbFormat >= sizeof(VIDEOINFOHEADER)) {
        VIDEOINFOHEADER *vi = (VIDEOINFOHEADER *)mt.pbFormat; *w = vi->bmiHeader.biWidth; *h = vi->bmiHeader.biHeight; *top = *h < 0; if (*h < 0) *h = -*h;
        ok = *w > 0 && *h > 0 && (long)*w * *h * 3 <= sz + 4 * *h;
    }
    if (mt.cbFormat) CoTaskMemFree(mt.pbFormat); if (mt.pUnk) mt.pUnk->Release();
    if (!ok) { Free(b); return NULL; }
    return b;
}
static BYTE *PvFrame(int *w, int *h, BOOL *top) {                                     // кадр из графа окна превью
    if (g_sgW <= 0) return NULL;
    g_pvWant = 1; ResetEvent(g_pvEv);
    BYTE *r = NULL;
    if (WaitForSingleObject(g_pvEv, 3000) == WAIT_OBJECT_0) {
        EnterCriticalSection(&g_pvCs);
        if (g_pvLen > 0 && g_sgW > 0) { r = (BYTE *)Alloc(g_pvLen); if (r) { memcpy(r, g_pvBuf, g_pvLen); *w = g_sgW; *h = g_sgH; *top = g_sgTop; } }
        LeaveCriticalSection(&g_pvCs);
    }
    g_pvWant = 0; return r;
}
static DWORD WINAPI Worker(LPVOID) {
    CoInitializeEx(NULL, COINIT_MULTITHREADED);
    ULONG_PTR gtok = 0; GdiplusStartupInput gin; BOOL gp = GdiplusStartup(&gtok, &gin, NULL) == Ok;
    while (gp && !stopF) {
        for (int i = 0; i < g_ncr && !stopF; i++) {
            EnterCriticalSection(&cs);
            CamRec *c = &g_cr[i]; Slot *s = &sl[i]; DWORD now = GetTickCount();
            BOOL pv = !lstrcmpiW(g_camBusy, c->name), due = !s->armed || (int)(now - s->next) >= 0;
            if (!c->on) { if (s->open) { GrabClose(&s->g); s->open = FALSE; } s->scanned = s->armed = s->hasPrev = FALSE; LeaveCriticalSection(&cs); continue; }
            if (!InHours(c)) { if (s->open) { GrabClose(&s->g); s->open = FALSE; } s->armed = FALSE; LeaveCriticalSection(&cs); continue; }     // вне расписания
            if (pv) { if (s->open) { GrabClose(&s->g); s->open = FALSE; } if (!due || g_sgW <= 0) { LeaveCriticalSection(&cs); continue; } }
            else if (!due) { LeaveCriticalSection(&cs); continue; }
            {
                int iv = c->interval < 2 ? 2 : c->interval; BOOL keep = iv < 10, fresh = FALSE; BYTE *b = NULL; int w = 0, h = 0; BOOL top = FALSE;
                if (pv) b = PvFrame(&w, &h, &top);
                else {
                    if (!s->open) { if (GrabOpen(c->name, &s->g)) { s->open = TRUE; fresh = TRUE; } }
                    if (s->open) { b = GrabFrame(&s->g, fresh, &w, &h, &top); if (!keep || !b) { GrabClose(&s->g); s->open = FALSE; } }
                }
                if (b && c->rot) {                                                     // поворот камеры (Rotate) - и в записанных кадрах
                    int nw = (c->rot & 1) ? h : w, nh = (c->rot & 1) ? w : h;
                    BYTE *rb = (BYTE *)Alloc((size_t)((nw * 3 + 3) & ~3) * nh);
                    if (rb) { RotRgb(b, w, h, top, c->rot, rb); Free(b); b = rb; w = nw; h = nh; top = TRUE; }
                }
                DWORD t = GetTickCount();
                s->armed = TRUE;
                if (b) { Shot(c, s, b, w, h, top); Free(b); s->next = t + (DWORD)iv * 1000; }
                else s->next = t + (iv * 1000 < 10000 ? iv * 1000 : 10000);       // не вышло (камера занята?) - повтор через <= 10 с
            }
            LeaveCriticalSection(&cs);
        }
        for (int k = 0; k < 5 && !stopF; k++) Sleep(100);
    }
    EnterCriticalSection(&cs);
    for (int i = 0; i < 16; i++) if (sl[i].open) { GrabClose(&sl[i].g); sl[i].open = FALSE; }
    LeaveCriticalSection(&cs);
    if (gp) GdiplusShutdown(gtok);
    CoUninitialize(); return 0;
}
static void Stop(void) { if (th) { stopF = 1; WaitForSingleObject(th, 20000); CloseHandle(th); th = NULL; } }
/* --- красная точка на иконке в трее --- */
static HICON MakeDot(void) {                                                          // иконка трея + красная точка справа снизу (рисуем иконку в 32-бит DIB, поверх - точка через GDI+)
    if (!g_icon) return NULL;
    int sz = GetSystemMetrics(SM_CXSMICON); if (sz < 16) sz = 16;
    BITMAPINFO bi; memset(&bi, 0, sizeof bi); bi.bmiHeader.biSize = sizeof bi.bmiHeader; bi.bmiHeader.biWidth = sz; bi.bmiHeader.biHeight = -sz; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
    void *bits = NULL; HDC dc = CreateCompatibleDC(NULL); HBITMAP dib = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    if (!dib || !bits) { DeleteDC(dc); return NULL; }
    HGDIOBJ old = SelectObject(dc, dib); memset(bits, 0, (size_t)sz * sz * 4);
    DrawIconEx(dc, 0, 0, g_icon, sz, sz, 0, NULL, DI_NORMAL); GdiFlush();
    DWORD *px = (DWORD *)bits; for (int i = 0; i < sz * sz; i++) if (!(px[i] >> 24) && (px[i] & 0xFFFFFF)) px[i] |= 0xFF000000;      // иконка без альфа-канала
    ULONG_PTR tok = 0; GdiplusStartupInput in; HICON r = NULL;
    if (GdiplusStartup(&tok, &in, NULL) == Ok) {
        GpBitmap *bmp = NULL;
        if (GdipCreateBitmapFromScan0(sz, sz, sz * 4, PixelFormat32bppPARGB, (BYTE *)bits, &bmp) == Ok && bmp) {
            GpGraphics *g = NULL;
            if (GdipGetImageGraphicsContext((GpImage *)bmp, &g) == Ok && g) {
                GdipSetSmoothingMode(g, SmoothingModeAntiAlias);
                int dd = sz * 3 / 8; if (dd < 6) dd = 6;
                int x = sz - dd - 1, y = sz - dd - 1;
                GpSolidFill *wb = NULL, *rb = NULL; GdipCreateSolidFill(0xFFFFFFFF, &wb); GdipCreateSolidFill(0xFFFF3B30, &rb);
                GdipFillEllipseI(g, wb, x - 1, y - 1, dd + 2, dd + 2); GdipFillEllipseI(g, rb, x, y, dd, dd);
                GdipDeleteBrush(wb); GdipDeleteBrush(rb); GdipDeleteGraphics(g);
            }
            GdipDisposeImage((GpImage *)bmp);
        }
        GdiplusShutdown(tok);
    }
    GdiFlush();
    HBITMAP mask = CreateBitmap(sz, sz, 1, 1, NULL);
    ICONINFO ii; memset(&ii, 0, sizeof ii); ii.fIcon = TRUE; ii.hbmMask = mask; ii.hbmColor = dib; r = CreateIconIndirect(&ii);
    DeleteObject(mask); SelectObject(dc, old); DeleteObject(dib); DeleteDC(dc);
    return r;
}
static void Sync(void) {                                                              // поток работает, пока включена хотя бы одна камера; точка на иконке - тоже
    BOOL need = FALSE; for (int i = 0; i < g_ncr; i++) if (g_cr[i].on) need = TRUE;
    if (!csInit) { InitializeCriticalSection(&cs); csInit = TRUE; }
    CamPvInit();
    if (need && !th) { stopF = 0; th = CreateThread(NULL, 0, Worker, NULL, 0, NULL); }
    else if (!need) Stop();
    g_recDot = need;
    if (need && !g_iconRec) g_iconRec = MakeDot();
    g_nid.hIcon = (need && g_iconRec) ? g_iconRec : g_icon;
    if (g_nid.hWnd) Shell_NotifyIconW(NIM_MODIFY, &g_nid);
}
static void Unhold(const wchar_t *k) {                                               // регистратор отпускает камеру (ключ k), не занимая её за кого-то
    if (!csInit) return;
    for (int i = 0; i < 40; i++) {
        if (TryEnterCriticalSection(&cs)) {
            for (int j = 0; j < g_ncr; j++) if (sl[j].open && !lstrcmpiW(g_cr[j].name, k)) { GrabClose(&sl[j].g); sl[j].open = FALSE; }
            LeaveCriticalSection(&cs); return;
        }
        Sleep(100);
    }
}
static void Give(const wchar_t *name) {                                              // окно превью берёт камеру: регистратор её отпускает
    wchar_t k[64]; CrKey(name, k); lstrcpynW(g_camBusy, k, 80); Unhold(k);
}
/* --- окно настроек --- */
static HWND eInt, eDir, eLim, eQ, eFree, eFrom, eTo, eMot, kDark, kStamp; static CamRec *dc_; static HFONT dfnt;
static HWND Mk(HWND p, const wchar_t *cls, const wchar_t *txt, DWORD st, int x, int y, int w, int h, int id) {
    int dp = GetDpiForSystem();
    HWND c = CreateWindowExW(cls[0] == L'E' ? WS_EX_CLIENTEDGE : 0, cls, txt, WS_CHILD | WS_VISIBLE | st, MulDiv(x, dp, 96), MulDiv(y, dp, 96), MulDiv(w, dp, 96), MulDiv(h, dp, 96), p, (HMENU)(UINT_PTR)id, g_inst, NULL);
    if (dfnt) SendMessageW(c, WM_SETFONT, (WPARAM)dfnt, TRUE);
    return c;
}
static int GetInt(HWND e) { wchar_t t[32]; GetWindowTextW(e, t, 32); const wchar_t *q = t; return ToInt(q); }
static LRESULT CALLBACK RecProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_COMMAND:
        if (HIWORD(w) != BN_CLICKED) return 0;                                         // уведомления полей ввода (EN_*) не команды
        if (LOWORD(w) == 3) {                                                          // обзор папки
            BROWSEINFOW bi; memset(&bi, 0, sizeof bi); bi.hwndOwner = h; bi.lpszTitle = Tr(L_CR_BROWSE); bi.ulFlags = 0x41;    // BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE
            PIDLIST_ABSOLUTE pid = SHBrowseForFolderW(&bi);
            if (pid) { wchar_t p[MAX_PATH]; if (SHGetPathFromIDListW(pid, p)) SetWindowTextW(eDir, p); CoTaskMemFree(pid); }
        } else if (LOWORD(w) == IDOK) {
            int iv = GetInt(eInt), lm = GetInt(eLim), q = GetInt(eQ), fr = GetInt(eFree), hf = GetInt(eFrom), ht = GetInt(eTo), mo = GetInt(eMot); wchar_t d[MAX_PATH], def[MAX_PATH]; GetWindowTextW(eDir, d, MAX_PATH);
            if (iv < 1 || iv > 86400 || lm < 10 || lm > 10000000 || q < 10 || q > 100 || fr < 0 || hf < 0 || hf > 24 || ht < 0 || ht > 24 || mo < 0 || mo > 50) { Toast(Tr(L_CR_BAD)); return 0; }
            dc_->minFree = fr; dc_->hFrom = hf; dc_->hTo = ht; dc_->motion = mo;
            dc_->dark = SendMessageW(kDark, BM_GETCHECK, 0, 0) == BST_CHECKED; dc_->stamp = SendMessageW(kStamp, BM_GETCHECK, 0, 0) == BST_CHECKED;
            CamRec t0; memset(&t0, 0, sizeof t0); BaseDir(&t0, def);
            dc_->interval = iv; dc_->limitMB = lm; dc_->quality = q;
            lstrcpynW(dc_->dir, lstrcmpiW(d, def) ? d : L"", MAX_PATH);
            SaveCam(dc_); { wchar_t s[80]; Sect(dc_->name, s); if (!dc_->dir[0]) IniSet(s, L"Dir", L""); }
            DestroyWindow(h);
        } else if (LOWORD(w) == 12) {                                                  // открыть папку камеры
            wchar_t r[MAX_PATH]; CamRoot(dc_, r); MkDirs(r); ShellExecuteW(h, L"open", r, NULL, NULL, SW_SHOWNORMAL);
        } else if (LOWORD(w) == IDCANCEL) DestroyWindow(h);
        return 0;
    case WM_CLOSE: DestroyWindow(h); return 0;
    case WM_DESTROY: g_hwndRec = NULL; if (dfnt) { DeleteObject(dfnt); dfnt = NULL; } return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
static void Dlg(const wchar_t *camName) {
    if (g_hwndRec) { SetForegroundWindow(g_hwndRec); return; }
    CamRec *c = CrGet(camName, TRUE); if (!c) return;
    dc_ = c;
    RegClass(L"DKCamRec", RecProc, 0);
    int dp = GetDpiForSystem(); DWORD st = WS_CAPTION | WS_SYSMENU;
    RECT r = {0, 0, MulDiv(440, dp, 96), MulDiv(350, dp, 96)}; AdjustWindowRectEx(&r, st, FALSE, 0);
    POINT pt; GetCursorPos(&pt); MONITORINFO mi; mi.cbSize = sizeof mi; GetMonitorInfoW(MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST), &mi);
    int W = r.right - r.left, H = r.bottom - r.top;
    wchar_t t[160]; wsprintfW(t, Tr(L_CR_TITLE), c->name);
    dfnt = CreateFontW(-MulDiv(14, dp, 96), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    g_hwndRec = CreateWindowExW(WS_EX_TOPMOST, L"DKCamRec", t, st, (mi.rcWork.left + mi.rcWork.right - W) / 2, (mi.rcWork.top + mi.rcWork.bottom - H) / 2, W, H, NULL, NULL, g_inst, NULL);
    if (!g_hwndRec) return;
    wchar_t v[16], dir[MAX_PATH];
    Mk(g_hwndRec, L"STATIC", Tr(L_CR_INT), 0, 14, 18, 190, 22, 0); wsprintfW(v, L"%d", c->interval); eInt = Mk(g_hwndRec, L"EDIT", v, WS_TABSTOP | ES_NUMBER, 210, 14, 100, 24, 21);
    Mk(g_hwndRec, L"STATIC", Tr(L_CR_DIR), 0, 14, 52, 190, 22, 0); BaseDir(c, dir); eDir = Mk(g_hwndRec, L"EDIT", dir, WS_TABSTOP | ES_AUTOHSCROLL, 14, 74, 372, 24, 2);
    Mk(g_hwndRec, L"BUTTON", L"…", WS_TABSTOP, 392, 74, 34, 24, 3);
    Mk(g_hwndRec, L"STATIC", Tr(L_CR_LIM), 0, 14, 112, 190, 22, 0); wsprintfW(v, L"%d", c->limitMB); eLim = Mk(g_hwndRec, L"EDIT", v, WS_TABSTOP | ES_NUMBER, 210, 108, 100, 24, 4);
    Mk(g_hwndRec, L"STATIC", Tr(L_CR_Q), 0, 14, 146, 190, 22, 0); wsprintfW(v, L"%d", c->quality); eQ = Mk(g_hwndRec, L"EDIT", v, WS_TABSTOP | ES_NUMBER, 210, 142, 100, 24, 5);
    Mk(g_hwndRec, L"STATIC", Tr(L_CR_FREE), 0, 14, 180, 290, 22, 0); wsprintfW(v, L"%d", c->minFree); eFree = Mk(g_hwndRec, L"EDIT", v, WS_TABSTOP | ES_NUMBER, 320, 176, 100, 24, 6);
    Mk(g_hwndRec, L"STATIC", Tr(L_CR_HRS), 0, 14, 214, 190, 22, 0); wsprintfW(v, L"%d", c->hFrom); eFrom = Mk(g_hwndRec, L"EDIT", v, WS_TABSTOP | ES_NUMBER, 210, 210, 50, 24, 7);
    wsprintfW(v, L"%d", c->hTo); eTo = Mk(g_hwndRec, L"EDIT", v, WS_TABSTOP | ES_NUMBER, 270, 210, 50, 24, 8);
    Mk(g_hwndRec, L"STATIC", Tr(L_CR_MOT), 0, 14, 248, 290, 22, 0); wsprintfW(v, L"%d", c->motion); eMot = Mk(g_hwndRec, L"EDIT", v, WS_TABSTOP | ES_NUMBER, 320, 244, 100, 24, 9);
    kDark = Mk(g_hwndRec, L"BUTTON", Tr(L_CR_DARK), WS_TABSTOP | BS_AUTOCHECKBOX, 14, 280, 200, 22, 10); SendMessageW(kDark, BM_SETCHECK, c->dark ? BST_CHECKED : BST_UNCHECKED, 0);
    kStamp = Mk(g_hwndRec, L"BUTTON", Tr(L_CR_STAMP), WS_TABSTOP | BS_AUTOCHECKBOX, 220, 280, 206, 22, 11); SendMessageW(kStamp, BM_SETCHECK, c->stamp ? BST_CHECKED : BST_UNCHECKED, 0);
    Mk(g_hwndRec, L"BUTTON", Tr(L_CR_OPEN), WS_TABSTOP, 14, 312, 150, 28, 12);
    Mk(g_hwndRec, L"BUTTON", L"OK", WS_TABSTOP | BS_DEFPUSHBUTTON, 330, 312, 96, 28, IDOK);
    ShowWindow(g_hwndRec, SW_SHOW); SetForegroundWindow(g_hwndRec); SetFocus(eInt);
}
static void Toggle(const wchar_t *camName) {
    CamRec *c = CrGet(camName, TRUE); if (!c) return;
    c->on = !c->on; SaveCam(c); Sync();
}
static BOOL On(const wchar_t *camName) { CamRec *c = CrGet(camName, FALSE); return c && c->on; }
}   // namespace CamRecNs
static void CamRecYield(const wchar_t *name) { CamRecNs::Give(name); wchar_t k[64]; CrKey(name, k); CamSrcYield(k); }       // окно «Вебкамера» берёт камеру: регистратор и оверлей камеры её отпускают
static void CamRecSync(void) { CamRecNs::Sync(); }
static void CamRecToggle(const wchar_t *n) { CamRecNs::Toggle(n); }
static void CamRecDlg(const wchar_t *n) { CamRecNs::Dlg(n); }
static BOOL CamRecOn(const wchar_t *n) { return CamRecNs::On(n); }

/* ---------- источник кадров для оверлея камеры (plan_cam_overlay.md, этап 4) ----------
   Один источник на камеру (ключ CrKey), общий для всех пресетов этой камеры; счётчик ссылок (Acq/Rel). Свой поток (CamSrcNs::Mgr) открывает и закрывает граф:
   камера -> SampleGrabber RGB24 (callback BufferCB копирует последний кадр) -> NullRenderer. Если камеру держит окно «Вебкамера» (g_camBusy), своего графа нет:
   кадры приходят из FrameCb окна (CamSrcFeed). Регистратор камеры отпускает её сам (CamRecNs::Yield). Нет ссылок - граф закрывается через LINGER мс (частые ShowSync не открывают камеру заново).
   Потребитель берёт кадр функцией Pull (масштабирует cover прямо в буфер оверлея); камера занята / не открылась / кадры не идут - Pull возвращает -1, рисуется заглушка. */
struct CamPrm { int rot, mirror, crop[4], cropPct[4], fit, zoom, shx, shy; };       // rotate (0..3 x 90° по часовой), mirror, crop (top,right,bottom,left; px или % по cropPct), fit (0 cover, 1 contain)
namespace CamSrcNs {
#define SRC_N 6
#define SRC_LINGER 2500
struct Src;
static void CbPut(int i, const BYTE *b, long n);
template<int I> struct Cb : public ISampleGrabberCB {            // без полей (статическая инициализация без CRT): номер источника - параметр шаблона
    STDMETHODIMP QueryInterface(REFIID r, void **p) { if (IsEqualIID(r, IID_IUnknown) || IsEqualIID(r, IID_ISampleGrabberCB)) { *p = this; return S_OK; } *p = NULL; return E_NOINTERFACE; }
    STDMETHODIMP_(ULONG) AddRef() { return 2; }
    STDMETHODIMP_(ULONG) Release() { return 1; }
    STDMETHODIMP SampleCB(double, IMediaSample *) { return S_OK; }
    STDMETHODIMP BufferCB(double, BYTE *b, long n) { CbPut(I, b, n); return S_OK; }
};
struct Src {
    int ref; wchar_t key[64], dev[80]; int wantW, wantH, resW, resH;
    BOOL own, win; DWORD idle0, nextTry;                       // own: свой граф открыт; win: кадры из графа окна
    IGraphBuilder *gb; ICaptureGraphBuilder2 *cg; IBaseFilter *cap, *sgf, *nr; ISampleGrabber *sg; IMediaControl *mc;
    int gw, gh; BOOL gtop;                                     // формат своего графа
    CRITICAL_SECTION fcs; BYTE *buf; long bcap; int w, h; BOOL top; DWORD frame, lastT;     // последний кадр (под fcs)
};
static Src sr[SRC_N]; static CRITICAL_SECTION tcs, ocs; static HANDLE th, wake, fev; static volatile LONG stopF, st;     // tcs - таблица, ocs - открытие/закрытие графов
static void Init(void) {
    if (InterlockedCompareExchange(&st, 1, 0) == 0) {
        InitializeCriticalSection(&tcs); InitializeCriticalSection(&ocs); wake = CreateEventW(NULL, FALSE, FALSE, NULL); fev = CreateEventW(NULL, FALSE, FALSE, NULL);
        for (int i = 0; i < SRC_N; i++) { InitializeCriticalSection(&sr[i].fcs); }
        st = 2;
    } else while (st != 2) Sleep(0);
}
static void Put(Src *q, const BYTE *b, long n, int w, int h, BOOL top) {
    long need = (long)((w * 3 + 3) & ~3) * h; if (w <= 0 || h <= 0 || n < need) return;
    EnterCriticalSection(&q->fcs);
    if (need > q->bcap) { Free(q->buf); q->buf = (BYTE *)Alloc(need); q->bcap = q->buf ? need : 0; }
    if (q->buf) { memcpy(q->buf, b, need); q->w = w; q->h = h; q->top = top; q->frame++; q->lastT = GetTickCount(); }
    LeaveCriticalSection(&q->fcs);
    SetEvent(fev);
}
static void CbPut(int i, const BYTE *b, long n) { Src *s = &sr[i]; if (n > 0 && s->gw > 0) Put(s, b, n, s->gw, s->gh, s->gtop); }
static Cb<0> cb0; static Cb<1> cb1; static Cb<2> cb2; static Cb<3> cb3; static Cb<4> cb4; static Cb<5> cb5;
static ISampleGrabberCB *const cbs[SRC_N] = { &cb0, &cb1, &cb2, &cb3, &cb4, &cb5 };
static void Feed(const BYTE *b, long n, int w, int h, BOOL top) { if (st == 2) for (int i = 0; i < SRC_N; i++) if (sr[i].win) Put(&sr[i], b, n, w, h, top); }
static void Close(Src *s) {                                    // под ocs
    if (s->own) Log(L"cam src %s: close", s->key);
    if (s->mc) s->mc->Stop();
    if (s->sg) s->sg->SetCallback(NULL, 1);
    if (s->sg) s->sg->Release(); if (s->mc) s->mc->Release(); if (s->nr) s->nr->Release(); if (s->sgf) s->sgf->Release();
    if (s->cg) s->cg->Release(); if (s->gb) s->gb->Release(); if (s->cap) s->cap->Release();
    s->sg = NULL; s->mc = NULL; s->nr = s->sgf = s->cap = NULL; s->cg = NULL; s->gb = NULL; s->own = FALSE; s->gw = s->gh = 0;
    EnterCriticalSection(&s->fcs); Free(s->buf); s->buf = NULL; s->bcap = 0; s->lastT = 0; LeaveCriticalSection(&s->fcs);
}
static BOOL CapInfo(IAMStreamConfig *c, int i, BYTE *caps, int *w, int *h, LONGLONG *iv) {
    AM_MEDIA_TYPE *mt; if (c->GetStreamCaps(i, &mt, caps) != S_OK) return FALSE;
    BOOL ok = FALSE;
    if (mt->formattype == FORMAT_VideoInfo && mt->cbFormat >= sizeof(VIDEOINFOHEADER)) {
        VIDEOINFOHEADER *vi = (VIDEOINFOHEADER *)mt->pbFormat; *w = vi->bmiHeader.biWidth; *h = vi->bmiHeader.biHeight; if (*h < 0) *h = -*h;
        *iv = ((VIDEO_STREAM_CONFIG_CAPS *)caps)->MinFrameInterval; if (*iv <= 0) *iv = vi->AvgTimePerFrame; if (*iv <= 0) *iv = 333333;
        ok = *w > 0 && *h > 0;
    }
    FreeMT(mt); return ok;
}
static void PickFmt(ICaptureGraphBuilder2 *cg, IBaseFilter *cap, Src *s) {      // resolution из пресета; иначе наименьшее, не меньше нужного размера; иначе самое большое. Из режимов размера - с самой высокой частотой
    IAMStreamConfig *c = NULL;
    if (FAILED(cg->FindInterface(&PIN_CATEGORY_PREVIEW, &MEDIATYPE_Video, cap, IID_IAMStreamConfig, (void **)&c))) cg->FindInterface(&PIN_CATEGORY_CAPTURE, &MEDIATYPE_Video, cap, IID_IAMStreamConfig, (void **)&c);
    if (!c) return;
    int n = 0, sz = 0; BYTE caps[512]; c->GetNumberOfCapabilities(&n, &sz);
    if (sz <= (int)sizeof caps) {
        int w, h, bi = -1; LONGLONG iv, biv = 0; long long barea = 0, rank = 0; BOOL exact = FALSE;
        if (s->resW > 0) for (int i = 0; i < n && !exact; i++) if (CapInfo(c, i, caps, &w, &h, &iv) && w == s->resW && h == s->resH) exact = TRUE;
        if (s->resW > 0 && !exact) Log(L"cam src %s: resolution %dx%d not offered - auto", s->key, s->resW, s->resH);
        for (int i = 0; i < n; i++) {
            if (!CapInfo(c, i, caps, &w, &h, &iv)) continue;
            long long area = (long long)w * h, rk; BOOL better;
            if (exact) { if (w != s->resW || h != s->resH) continue; rk = 3; }
            else rk = (w >= s->wantW && h >= s->wantH) ? 2 : 1;
            if (bi < 0 || rk > rank) better = TRUE;
            else if (rk < rank) better = FALSE;
            else if (rk == 2 && area != barea) better = area < barea;
            else if (rk == 1 && area != barea) better = area > barea;
            else better = iv < biv;
            if (better) { bi = i; rank = rk; barea = area; biv = iv; }
        }
        AM_MEDIA_TYPE *mt;
        if (bi >= 0 && c->GetStreamCaps(bi, &mt, caps) == S_OK) {
            if (mt->formattype == FORMAT_VideoInfo && mt->cbFormat >= sizeof(VIDEOINFOHEADER)) ((VIDEOINFOHEADER *)mt->pbFormat)->AvgTimePerFrame = biv;
            c->SetFormat(mt); FreeMT(mt);
        }
    }
    c->Release();
}
static BOOL Open(Src *s) {                                     // под ocs; не вышло - граф закрыт
    CamRecNs::Unhold(s->key);                                   // регистратор камеры (если держит) отпускает её
    s->cap = CamRecNs::Find(s->key); if (!s->cap) return FALSE;
    BOOL ok = SUCCEEDED(CoCreateInstance(CLSID_FilterGraph, NULL, CLSCTX_INPROC_SERVER, IID_IGraphBuilder, (void **)&s->gb))
           && SUCCEEDED(CoCreateInstance(CLSID_CaptureGraphBuilder2, NULL, CLSCTX_INPROC_SERVER, IID_ICaptureGraphBuilder2, (void **)&s->cg))
           && SUCCEEDED(CoCreateInstance(CLSID_SampleGrabber, NULL, CLSCTX_INPROC_SERVER, IID_IBaseFilter, (void **)&s->sgf))
           && SUCCEEDED(s->sgf->QueryInterface(IID_ISampleGrabber, (void **)&s->sg))
           && SUCCEEDED(CoCreateInstance(CamRecNs::CLSID_NullRenderer, NULL, CLSCTX_INPROC_SERVER, IID_IBaseFilter, (void **)&s->nr));
    if (ok) {
        s->cg->SetFiltergraph(s->gb); s->gb->AddFilter(s->cap, L"Cam"); s->gb->AddFilter(s->sgf, L"Grab"); s->gb->AddFilter(s->nr, L"Null");
        PickFmt(s->cg, s->cap, s);
        AM_MEDIA_TYPE mt; memset(&mt, 0, sizeof mt); mt.majortype = MEDIATYPE_Video; mt.subtype = MEDIASUBTYPE_RGB24;
        s->sg->SetMediaType(&mt); s->sg->SetBufferSamples(FALSE); s->sg->SetOneShot(FALSE); s->sg->SetCallback(cbs[s - sr], 1);
        ok = SUCCEEDED(s->cg->RenderStream(&PIN_CATEGORY_PREVIEW, &MEDIATYPE_Video, s->cap, s->sgf, s->nr))
          || SUCCEEDED(s->cg->RenderStream(&PIN_CATEGORY_CAPTURE, &MEDIATYPE_Video, s->cap, s->sgf, s->nr));
    }
    if (ok) {
        AM_MEDIA_TYPE cmt; memset(&cmt, 0, sizeof cmt); ok = FALSE;
        if (SUCCEEDED(s->sg->GetConnectedMediaType(&cmt)) && cmt.formattype == FORMAT_VideoInfo && cmt.cbFormat >= sizeof(VIDEOINFOHEADER)) {
            VIDEOINFOHEADER *vi = (VIDEOINFOHEADER *)cmt.pbFormat; s->gw = vi->bmiHeader.biWidth; s->gh = vi->bmiHeader.biHeight; s->gtop = s->gh < 0; if (s->gh < 0) s->gh = -s->gh;
            ok = s->gw > 0 && s->gh > 0;
        }
        if (cmt.cbFormat) CoTaskMemFree(cmt.pbFormat);
        if (cmt.pUnk) cmt.pUnk->Release();
    }
    if (ok) ok = SUCCEEDED(s->gb->QueryInterface(IID_IMediaControl, (void **)&s->mc)) && SUCCEEDED(s->mc->Run());
    if (!ok) { Close(s); return FALSE; }
    s->own = TRUE; Log(L"cam src %s: open %dx%d", s->key, s->gw, s->gh);
    return TRUE;
}
static DWORD WINAPI Mgr(LPVOID) {
    CoInitializeEx(NULL, COINIT_MULTITHREADED);
    while (!stopF) {
        BOOL active = FALSE; LONG nsub = 0; DWORD now = GetTickCount();
        for (int i = 0; i < SRC_N && !stopF; i++) {
            Src *s = &sr[i]; wchar_t key[64];
            EnterCriticalSection(&tcs);
            int ref = s->ref; BOOL own = s->own; lstrcpynW(key, s->key, 64);
            BOOL busy = key[0] && !lstrcmpiW(g_camBusy, key);                  // окно «Вебкамера» держит эту камеру
            s->win = ref > 0 && busy;
            BOOL stay = ref > 0 || (own && (int)(now - s->idle0) < SRC_LINGER);
            LeaveCriticalSection(&tcs);
            if (s->win) nsub++;
            if (own && (busy || !stay)) { EnterCriticalSection(&ocs); if (s->own) Close(s); LeaveCriticalSection(&ocs); own = FALSE; }
            else if (!own && ref > 0 && !busy && (int)(now - s->nextTry) >= 0) {
                EnterCriticalSection(&ocs);
                if (!s->own && lstrcmpiW(g_camBusy, key)) { if (Open(s)) own = TRUE; else { s->nextTry = GetTickCount() + 4000; Log(L"cam src %s: not opened (busy?) - placeholder", key); } }
                LeaveCriticalSection(&ocs);
            }
            if (ref > 0 || own) active = TRUE;
        }
        g_srcSub = nsub;
        WaitForSingleObject(wake, active ? 100 : INFINITE);
    }
    EnterCriticalSection(&ocs); for (int i = 0; i < SRC_N; i++) if (sr[i].own) Close(&sr[i]); LeaveCriticalSection(&ocs);
    g_srcSub = 0; CoUninitialize(); return 0;
}
static void FirstKey(wchar_t *key) {                           // ключ первой камеры системы
    ICreateDevEnum *de; IEnumMoniker *em; key[0] = 0;
    if (FAILED(CoCreateInstance(CLSID_SystemDeviceEnum, NULL, CLSCTX_INPROC_SERVER, IID_ICreateDevEnum, (void **)&de))) return;
    if (de->CreateClassEnumerator(CLSID_VideoInputDeviceCategory, &em, 0) == S_OK) {
        IMoniker *mk;
        if (em->Next(1, &mk, NULL) == S_OK) {
            IPropertyBag *pb; wchar_t nm[80] = L"";
            if (SUCCEEDED(mk->BindToStorage(NULL, NULL, IID_IPropertyBag, (void **)&pb))) {
                VARIANT v; VariantInit(&v);
                if (SUCCEEDED(pb->Read(L"FriendlyName", &v, NULL)) && v.vt == VT_BSTR) lstrcpynW(nm, v.bstrVal, 80);
                VariantClear(&v); pb->Release();
            }
            if (!nm[0]) lstrcpyW(nm, Tr(L_CAM_NAME));
            CrKey(nm, key); mk->Release();
        }
        em->Release();
    }
    de->Release();
}
/* взять источник камеры dev ("" - [Camera] Device, потом первая камера); want - нужный размер на экране, res - разрешение из пресета (0 - авто). Возврат: номер (>0) или 0 - камеры нет */
static int Acq(const wchar_t *dev, int wantW, int wantH, int resW, int resH) {
    Init();
    wchar_t key[64]; key[0] = 0;
    if (dev[0]) CrKey(dev, key); else if (g_cfgCamDev[0]) CrKey(g_cfgCamDev, key); else FirstKey(key);
    if (!key[0]) { Log(L"cam src: no camera"); return 0; }
    EnterCriticalSection(&tcs);
    int id = -1;
    for (int i = 0; i < SRC_N; i++) if ((sr[i].ref > 0 || sr[i].own) && !lstrcmpiW(sr[i].key, key)) { id = i; break; }
    if (id < 0) for (int i = 0; i < SRC_N; i++) if (!sr[i].ref && !sr[i].own) {
        id = i; Src *s = &sr[i]; lstrcpynW(s->key, key, 64); lstrcpynW(s->dev, dev, 80); s->wantW = s->wantH = s->resW = s->resH = 0; s->win = FALSE; s->nextTry = 0; break;
    }
    if (id >= 0) {
        Src *s = &sr[id]; s->ref++;
        if (wantW > s->wantW) s->wantW = wantW; if (wantH > s->wantH) s->wantH = wantH;
        if (resW > 0 && resH > 0 && !s->resW) { s->resW = resW; s->resH = resH; }
        if (!th) { stopF = 0; th = CreateThread(NULL, 0, Mgr, NULL, 0, NULL); }
    }
    LeaveCriticalSection(&tcs);
    if (id >= 0) SetEvent(wake);
    return id + 1;
}
static void Rel(int id) {
    if (id <= 0 || st != 2) return;
    EnterCriticalSection(&tcs);
    if (sr[id - 1].ref > 0 && --sr[id - 1].ref == 0) sr[id - 1].idle0 = GetTickCount();
    LeaveCriticalSection(&tcs);
    SetEvent(wake);
}
static void Drop(const wchar_t *key) {                         // окно «Вебкамера» берёт камеру: свой граф закрывается (подписка на кадры окна включит менеджер)
    if (st != 2) return;
    EnterCriticalSection(&ocs);
    for (int i = 0; i < SRC_N; i++) if (sr[i].own && !lstrcmpiW(sr[i].key, key)) Close(&sr[i]);
    LeaveCriticalSection(&ocs);
}
static void Stop(void) { if (th) { stopF = 1; SetEvent(wake); WaitForSingleObject(th, 10000); CloseHandle(th); th = NULL; } }
static void MapF(int rot, int mir, int w, int h, int rw, long long cl, long long ct, long long u, long long v, int *sx, int *sy) {   // точка вида (после rotate, mirror, crop; 16.16) -> точка исходного кадра (16.16)
    long long xx = u + cl, yy = v + ct, W16 = (long long)w << 16, H16 = (long long)h << 16, x, y;
    if (mir) xx = ((long long)rw << 16) - xx;
    if (rot == 1) { x = yy; y = H16 - xx; } else if (rot == 2) { x = W16 - xx; y = H16 - yy; } else if (rot == 3) { x = W16 - yy; y = xx; } else { x = xx; y = yy; }
    *sx = (int)x; *sy = (int)y;
}
/* rotate -> mirror -> crop -> fit одним отображением координат из исходного кадра (без промежуточных копий). Под fcs.
   cover: центр с обрезкой; contain: вписать, поля - альфа 0. Увеличение и уменьшение до 1.75× - билинейно; сильнее - среднее 4 ближайших точек. */
static BOOL Scale(Src *s, DWORD *dst, int W, int H, const CamPrm *p) {
    int w = s->w, h = s->h, ss = (w * 3 + 3) & ~3, rot = p->rot & 3, rw = (rot & 1) ? h : w, rh = (rot & 1) ? w : h, cr[4];
    for (int i = 0; i < 4; i++) cr[i] = p->cropPct[i] ? (int)((long long)p->crop[i] * ((i & 1) ? rw : rh) / 100) : p->crop[i];       // top, right, bottom, left
    if (cr[1] + cr[3] >= rw || cr[0] + cr[2] >= rh) {
        static DWORD lg; if ((cr[0] | cr[1] | cr[2] | cr[3]) && GetTickCount() - lg > 5000) { lg = GetTickCount(); Log(L"cam src %s: crop larger than frame - ignored", s->key); }
        cr[0] = cr[1] = cr[2] = cr[3] = 0;
    }
    int vw = rw - cr[1] - cr[3], vh = rh - cr[0] - cr[2];
    long long VW = (long long)vw << 16, VH = (long long)vh << 16, cl = (long long)cr[3] << 16, ct = (long long)cr[0] << 16;
    if (p->zoom > 100) { long long nw = VW * 100 / p->zoom, nh = VH * 100 / p->zoom; cl += (VW - nw) / 2; ct += (VH - nh) / 2; VW = nw; VH = nh; }       // zoom: центральная часть видимого после crop
    long long sA = VW / W, sB = VH / H, su = p->fit ? (sA > sB ? sA : sB) : (sA < sB ? sA : sB);
    if (su < 1) su = 1;
    long long u0 = (VW - W * su) / 2, v0 = (VH - H * su) / 2;
    int n = su >= 114688 ? 2 : 1, xa = 0, xb = W, ya = 0, yb = H; long long mg = n == 2 ? su / 4 : 0;       // область, где есть кадр (cover - всё; contain - без полей); у n=2 - с запасом на смещения точек (без проверок границ)
    while (xa < W && u0 + xa * su + su / 2 < mg) xa++;
    while (xb > xa && u0 + (xb - 1) * su + su / 2 >= VW - mg) xb--;
    while (ya < H && v0 + ya * su + su / 2 < mg) ya++;
    while (yb > ya && v0 + (yb - 1) * su + su / 2 >= VH - mg) yb--;
    if (xa > 0 || xb < W || ya > 0 || yb < H) memset(dst, 0, (size_t)W * H * 4);
    {                                                          // shift: сдвиг картинки; ±100 - до края кадра (в пределах crop)
        long long ax = cl + u0, bx = ax + W * su, ay = ct + v0, by = ay + H * su, lx = (long long)cr[3] << 16, hx = (long long)(rw - cr[1]) << 16, ly = (long long)cr[0] << 16, hy = (long long)(rh - cr[2]) << 16, r;
        if (p->shx > 0) { r = hx - bx; if (r > 0) cl += r * p->shx / 100; } else if (p->shx < 0) { r = ax - lx; if (r > 0) cl -= r * -p->shx / 100; }
        if (p->shy > 0) { r = hy - by; if (r > 0) ct += r * p->shy / 100; } else if (p->shy < 0) { r = ay - ly; if (r > 0) ct -= r * -p->shy / 100; }
    }
    int ux = (int)(u0 + su / 2), vy = (int)(v0 + su / 2), a0x, a0y, a1x, a1y, a2x, a2y;
    MapF(rot, p->mirror, w, h, rw, cl, ct, ux, vy, &a0x, &a0y);
    MapF(rot, p->mirror, w, h, rw, cl, ct, ux + su, vy, &a1x, &a1y);
    MapF(rot, p->mirror, w, h, rw, cl, ct, ux, vy + su, &a2x, &a2y);
    int dxx = a1x - a0x, dxy = a1y - a0y, dyx = a2x - a0x, dyy = a2y - a0y;
    int ox[4], oy[4];                                          // n=2: смещения 4 точек (±1/4 шага)
    for (int k = 0; k < 4; k++) { int i = (k & 1) ? 1 : -1, j = (k & 2) ? 1 : -1; ox[k] = (i * dxx + j * dyx) / 4; oy[k] = (i * dxy + j * dyy) / 4; }
    int mx = (w - 1) << 16, my = (h - 1) << 16, *ro = (int *)Alloc((size_t)h * sizeof(int));      // ro: смещение строки iy (с учётом top)
    if (!ro) return FALSE;
    for (int i = 0; i < h; i++) ro[i] = (s->top ? i : h - 1 - i) * ss;
    for (int Y = ya; Y < yb; Y++) {
        DWORD *d = dst + (size_t)Y * W;
        long long bx = (long long)a0x + (long long)xa * dxx + (long long)Y * dyx, by = (long long)a0y + (long long)xa * dxy + (long long)Y * dyy;
        int px = (int)bx, py = (int)by;
        for (int X = xa; X < xb; X++, px += dxx, py += dxy) {
            int bl, gr, rd;
            if (n == 1) {
                int sx = px - 32768, sy = py - 32768;
                if (sx < 0) sx = 0; if (sx > mx) sx = mx; if (sy < 0) sy = 0; if (sy > my) sy = my;
                int ix = sx >> 16, iy = sy >> 16, ix1 = ix + 1 < w ? ix + 1 : ix, iy1 = iy + 1 < h ? iy + 1 : iy, fx = (sx >> 8) & 255, fy = (sy >> 8) & 255, f0 = 256 - fx;
                const BYTE *r0 = s->buf + ro[iy], *r1 = s->buf + ro[iy1];
                const BYTE *a0 = r0 + ix * 3, *a1 = r0 + ix1 * 3, *c0 = r1 + ix * 3, *c1 = r1 + ix1 * 3;
                bl = ((a0[0] * f0 + a1[0] * fx) * (256 - fy) + (c0[0] * f0 + c1[0] * fx) * fy) >> 16;
                gr = ((a0[1] * f0 + a1[1] * fx) * (256 - fy) + (c0[1] * f0 + c1[1] * fx) * fy) >> 16;
                rd = ((a0[2] * f0 + a1[2] * fx) * (256 - fy) + (c0[2] * f0 + c1[2] * fx) * fy) >> 16;
            } else {
                const BYTE *q0 = s->buf + ro[(py + oy[0]) >> 16] + ((px + ox[0]) >> 16) * 3, *q1 = s->buf + ro[(py + oy[1]) >> 16] + ((px + ox[1]) >> 16) * 3;
                const BYTE *q2 = s->buf + ro[(py + oy[2]) >> 16] + ((px + ox[2]) >> 16) * 3, *q3 = s->buf + ro[(py + oy[3]) >> 16] + ((px + ox[3]) >> 16) * 3;
                bl = (q0[0] + q1[0] + q2[0] + q3[0]) >> 2; gr = (q0[1] + q1[1] + q2[1] + q3[1]) >> 2; rd = (q0[2] + q1[2] + q2[2] + q3[2]) >> 2;
            }
            d[X] = 0xFF000000 | ((DWORD)rd << 16) | ((DWORD)gr << 8) | (DWORD)bl;       // кадр RGB24 хранится как B,G,R
        }
    }
    Free(ro); return TRUE;
}
/* новый кадр -> dst (PARGB W×H; непрозрачный, у contain поля 0). Возврат: 1 - записан; 0 - кадр тот же (*frame); -1 - кадров нет / камера занята / застыла (заглушка) */
static int Pull(int id, DWORD *dst, int W, int H, DWORD *frame, const CamPrm *p) {
    if (id <= 0 || st != 2) return -1;
    Src *s = &sr[id - 1]; int r = -1;
    EnterCriticalSection(&s->fcs);
    if (s->buf && s->w > 0 && s->frame && (int)(GetTickCount() - s->lastT) < 2500) {
        if (s->frame == *frame) r = 0; else if (Scale(s, dst, W, H, p)) { *frame = s->frame; r = 1; }
    }
    LeaveCriticalSection(&s->fcs);
    return r;
}
}   // namespace CamSrcNs
static void CamSrcFeed(const BYTE *b, long n, int w, int h, BOOL top) { CamSrcNs::Feed(b, n, w, h, top); }
static void CamSrcYield(const wchar_t *key) { CamSrcNs::Drop(key); }

/* ---------- секундомер и таймер: только цифры на экране, окно без рамки ---------- */
#define TM_ID 0x7000
static BOOL g_shutPend;

static ULONGLONG TmElapsed(void) { return g_tmAcc + (g_tmRun ? GetTickCount64() - g_tmStart : 0); }
static void TmText(wchar_t *b) {
    ULONGLONG ms = TmElapsed(), t;
    if (g_tmMode == 2) t = ms >= g_tmTarget ? 0 : (g_tmTarget - ms + 999) / 1000; else t = ms / 1000;
    int h = (int)(t / 3600), m = (int)(t / 60 % 60), s = (int)(t % 60);
    if (h) wsprintfW(b, L"%d:%02d:%02d", h, m, s); else wsprintfW(b, L"%02d:%02d", m, s);
    if (g_tmMode == 1) wsprintfW(b + lstrlenW(b), L".%d", (int)(ms / 100 % 10));       // у секундомера - десятые доли
}
static void TmSave(void) {
    wchar_t v[32], key[24];
    wsprintfW(v, L"%02X%02X%02X", GetRValue(g_tmFg), GetGValue(g_tmFg), GetBValue(g_tmFg)); IniSet(L"Timer", L"FontColor", v);
    wsprintfW(v, L"%02X%02X%02X", GetRValue(g_tmBg), GetGValue(g_tmBg), GetBValue(g_tmBg)); IniSet(L"Timer", L"BgColor", v);
    wsprintfW(v, L"%d", g_tmAlpha); IniSet(L"Timer", L"BgAlpha", v);
    wsprintfW(v, L"%d", g_tmSize); IniSet(L"Timer", L"Size", v);
    wsprintfW(key, g_tmCurrent ? L"EndAction%d" : L"EndAction", g_tmCurrent + 1);
    wsprintfW(v, L"%d", g_tmEnd); IniSet(L"Timer", key, v);
    wsprintfW(key, g_tmCurrent ? L"Pos%d" : L"Pos", g_tmCurrent + 1);
    wsprintfW(v, L"%d,%d", g_tmPos[0], g_tmPos[1]); IniSet(L"Timer", key, v);
    wchar_t f[128]; int o = 0; f[0] = 0;
    for (int i = 0; i < g_tmNFav; i++) o += wsprintfW(f + o, i ? L",%d" : L"%d", g_tmFav[i]);
    IniSet(L"Timer", L"Favorites", f);
}
static ULONGLONG TmNowFileTime(void) {
    FILETIME ft; GetSystemTimeAsFileTime(&ft);
    return ((ULONGLONG)ft.dwHighDateTime << 32) | ft.dwLowDateTime;
}
static void TmDeadlineClear(void) {
    g_tmDeadline = 0;
    wchar_t key[24]; wsprintfW(key, g_tmCurrent ? L"Deadline%d" : L"Deadline", g_tmCurrent + 1);
    IniSet(L"Timer", key, L"");
}
static void TmDeadlineSet(int sec) {
    g_tmDeadline = TmNowFileTime() + (ULONGLONG)sec * 10000000ULL;
    wchar_t v[17], key[24]; wsprintfW(v, L"%08X%08X", (DWORD)(g_tmDeadline >> 32), (DWORD)g_tmDeadline);
    wsprintfW(key, g_tmCurrent ? L"Deadline%d" : L"Deadline", g_tmCurrent + 1);
    IniSet(L"Timer", key, v);
}
static void TmFmt(int sec, wchar_t *b) {
    if (sec >= 3600) wsprintfW(b, L"%d:%02d:%02d", sec / 3600, sec / 60 % 60, sec % 60); else wsprintfW(b, L"%d:%02d", sec / 60, sec % 60);
}
static int ParseTime(const wchar_t *s) {       // секунды: "5" - минуты, "1:30" - м:с, "1:02:03" или "1 2 3" - ч:м:с
    int v[3], n = 0, len0 = 0;
    while (*s && n < 3) {
        while (*s && (*s < L'0' || *s > L'9')) s++;
        if (!*s) break;
        v[n] = ToInt(s); if (v[n] > 99999) v[n] = 99999; n++;
        while (*s >= L'0' && *s <= L'9') { s++; if (n == 1) len0++; }
    }
    if (n == 1 && len0 >= 4) {                    // "4000" без разделителей - 40:00, "13045" - 1:30:45 (справа: сс, мм, ч)
        int x = v[0]; v[2] = x % 100; v[1] = x / 100 % 100; v[0] = x / 10000; n = 3;
    }
    int t = n == 1 ? v[0] * 60 : n == 2 ? v[0] * 60 + v[1] : n == 3 ? v[0] * 3600 + v[1] * 60 + v[2] : 0;
    return t > 359999 ? 359999 : t;
}
static BOOL ParseClockTime(const wchar_t *s, int *seconds) {
    int v[3] = {0, 0, 0}, n = 0;
    while (*s) {
        if (n == 3 || *s < L'0' || *s > L'9') return FALSE;
        int digits = 0;
        while (*s >= L'0' && *s <= L'9') {
            if (++digits > 2) return FALSE;
            v[n] = v[n] * 10 + (*s++ - L'0');
        }
        n++;
        if (!*s) break;
        if (*s++ != L':' || !*s) return FALSE;
    }
    if (n < 2 || v[0] > 23 || v[1] > 59 || (n == 3 && v[2] > 59)) return FALSE;
    *seconds = v[0] * 3600 + v[1] * 60 + v[2];
    return TRUE;
}
static int TmSecondsUntil(int clockTime) {
    SYSTEMTIME now; GetLocalTime(&now);
    int current = now.wHour * 3600 + now.wMinute * 60 + now.wSecond;
    int delta = clockTime - current;
    return delta > 0 ? delta : delta + 24 * 3600;
}
// рисуем цифры в слое с попиксельной прозрачностью: фон - цвет с заданной прозрачностью, цифры - непрозрачные
static void TmPaint(void) {
    if (!g_hwndTm) return;
    wchar_t txt[16]; TmText(txt); int n = lstrlenW(txt);
    lstrcpyW(g_tmLast, txt);
    HDC sdc = GetDC(NULL), dc = CreateCompatibleDC(sdc);
    HFONT f = CreateFontW(-g_tmSize, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, FIXED_PITCH | FF_MODERN, L"Consolas");
    HGDIOBJ of = SelectObject(dc, f);
    SIZE sz; GetTextExtentPoint32W(dc, txt, n, &sz);
    int pad = g_tmSize / 4, w = sz.cx + 2 * pad, h = sz.cy + pad;
    BITMAPINFO bi; memset(&bi, 0, sizeof bi);
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER); bi.bmiHeader.biWidth = w; bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
    DWORD *px = NULL; HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void **)&px, NULL, 0);
    if (px) {
        HGDIOBJ ob = SelectObject(dc, bmp);
        memset(px, 0, (size_t)w * h * 4);
        SetBkMode(dc, TRANSPARENT); SetTextColor(dc, RGB(255, 255, 255));
        RECT r = {0, 0, w, h}; DrawTextW(dc, txt, n, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        GdiFlush();
        int bgA = g_tmAlpha * 255 / 100; if (bgA < 1) bgA = 1;
        int fr = GetRValue(g_tmFg), fg = GetGValue(g_tmFg), fb = GetBValue(g_tmFg);
        int br = g_tmBlinkLeft && !g_tmBlinkOff ? 57 : GetRValue(g_tmBg);
        int bg = g_tmBlinkLeft && !g_tmBlinkOff ? 255 : GetGValue(g_tmBg);
        int bb = g_tmBlinkLeft && !g_tmBlinkOff ? 20 : GetBValue(g_tmBg);
        for (int i = 0; i < w * h; i++) {
            int cov = (px[i] >> 8) & 255, A = bgA + (255 - bgA) * cov / 255;
            int R = (br * (255 - cov) + fr * cov) / 255, G = (bg * (255 - cov) + fg * cov) / 255, B = (bb * (255 - cov) + fb * cov) / 255;
            px[i] = ((DWORD)A << 24) | ((DWORD)(R * A / 255) << 16) | ((DWORD)(G * A / 255) << 8) | (DWORD)(B * A / 255);
        }
        POINT src = {0, 0}, pos; SIZE ws = {w, h}; RECT wr; GetWindowRect(g_hwndTm, &wr); pos.x = wr.left; pos.y = wr.top;
        BLENDFUNCTION bf; bf.BlendOp = AC_SRC_OVER; bf.BlendFlags = 0; bf.SourceConstantAlpha = 255; bf.AlphaFormat = AC_SRC_ALPHA;
        UpdateLayeredWindow(g_hwndTm, sdc, &pos, &ws, dc, &src, 0, &bf, ULW_ALPHA);
        SelectObject(dc, ob);
    }
    SelectObject(dc, of); DeleteObject(f); if (bmp) DeleteObject(bmp);
    DeleteDC(dc); ReleaseDC(NULL, sdc);
}
#pragma comment(lib, "winmm.lib")
static int TmSin(int deg) {                              // sin*1000, целые числа (приближение Бхаскары)
    int sg = 1; deg %= 360;
    if (deg >= 180) { deg -= 180; sg = -1; }
    int p = deg * (180 - deg);
    return sg * (4000 * p / (40500 - p));
}
static DWORD WINAPI TmAlarm(void *rounds) {              // будильник: серии по 4 коротких писка, 3 раза (напоминание календаря - одна серия)
    const int rate = 22050, beep = rate * 80 / 1000, gap = rate * 70 / 1000, pause = rate * 450 / 1000, rn = rounds ? (int)(INT_PTR)rounds : 3;
    const int n = rn * (4 * (beep + gap) + pause);
    BYTE *w = (BYTE *)VirtualAlloc(NULL, 44 + n * 2, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!w) { Beep(1760, 100); Sleep(80); Beep(1760, 100); Sleep(80); Beep(1760, 100); return 0; }
    DWORD h[11] = {0x46464952, (DWORD)(36 + n * 2), 0x45564157, 0x20746D66, 16, 0x00010001, (DWORD)rate, (DWORD)(rate * 2), 0x00100002, 0x61746164, (DWORD)(n * 2)};
    memcpy(w, h, 44);
    short *s = (short *)(w + 44);
    int pos = 0;
    for (int r = 0; r < rn; r++) {
        for (int b = 0; b < 4; b++) {
            for (int i = 0; i < beep; i++) {
                int deg = (int)((ULONGLONG)i * 1760 * 360 / rate % 360), deg2 = (int)((ULONGLONG)i * 3520 * 360 / rate % 360);
                int v = (TmSin(deg) * 3 + TmSin(deg2)) / 4;            // основной тон + октава
                int env = 1000;                                        // плавные края 6 мс против щелчков
                if (i < 130) env = i * 1000 / 130; else if (beep - i < 130) env = (beep - i) * 1000 / 130;
                s[pos + i] = (short)(v * env / 1000 * 24);             // ±24000
            }
            pos += beep + gap;
        }
        pos += pause;
    }
    PlaySoundW((LPCWSTR)w, NULL, 4 | 2);                 // SND_MEMORY | SND_NODEFAULT, синхронно
    VirtualFree(w, 0, MEM_RELEASE);
    return 0;
}
static void TmAlarmPlay(int rounds = 3) {
    HANDLE sound = CreateThread(NULL, 0, TmAlarm, (void *)(INT_PTR)rounds, 0, NULL);
    if (sound) CloseHandle(sound); else TmAlarm((void *)(INT_PTR)rounds);
}
static void TmFinish(void) {
    g_tmAcc = g_tmTarget; g_tmRun = FALSE;
    TmDeadlineClear();
    g_tmBlinkOff = FALSE; g_tmBlinkLeft = 10; g_tmBlinkRound = 1;
    g_tmBlinkNext = GetTickCount64(); g_tmBlinkAgainAt = g_tmBlinkNext + 5000;
    TmPaint();
    TmAlarmPlay();
    Toast(Tr(L_TM_DONE));
    if (g_tmEnd) {
        wchar_t note[80], cmd[160]; int o = 0; for (const wchar_t *q = Tr(L_TM_SHUTMSG); *q && o < 79; q++) if (*q != L'"') note[o++] = *q; note[o] = 0;
        wsprintfW(cmd, L"shutdown.exe /%c /t 30 /c \"%s\"", g_tmEnd == 1 ? L's' : L'r', note);
        RunHidden(cmd);
        g_shutPend = TRUE;
    }
}
static void TmBlinkTick(void) {
    ULONGLONG now = GetTickCount64();
    if (g_tmBlinkLeft) {
        if (now < g_tmBlinkNext) return;
        g_tmBlinkOff = !g_tmBlinkOff;
        g_tmBlinkLeft--;
        g_tmBlinkNext = now + 250;
        if (!g_tmBlinkLeft) {
            if (g_tmBlinkRound == 2) { g_tmBlinkRound = 0; g_tmBlinkAgainAt = 0; }
            g_tmBlinkOff = TRUE;
        }
        TmPaint();
    } else if (g_tmBlinkRound == 1 && now >= g_tmBlinkAgainAt) {
        g_tmBlinkRound = 2; g_tmBlinkLeft = 10; g_tmBlinkOff = TRUE; g_tmBlinkNext = now;
        TmAlarmPlay();
    }
}
static void TmBlinkCancel(void) {
    BOOL redraw = g_tmBlinkLeft && !g_tmBlinkOff;
    g_tmBlinkOff = TRUE; g_tmBlinkLeft = g_tmBlinkRound = 0;
    g_tmBlinkNext = g_tmBlinkAgainAt = 0;
    if (redraw) TmPaint();
}
static LRESULT CALLBACK TmProc(HWND h, UINT m, WPARAM w, LPARAM l);
static void TmMenuPopup(void);
static void TmEnsure(int mode) {
    if (g_tmMode != mode) { if (g_tmMode == 2) TmDeadlineClear(); g_tmMode = mode; g_tmRun = FALSE; g_tmAcc = 0; }
    if (g_hwndTm) return;
    RegClass(L"DKTimer", TmProc, 0);
    POINT p = {g_tmPos[0], g_tmPos[1]};
    if (!MonitorFromPoint(p, MONITOR_DEFAULTTONULL)) { p.x = 80; p.y = 80; }
    g_hwndTm = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"DKTimer", L"", WS_POPUP, p.x, p.y, 10, 10, NULL, NULL, g_inst, NULL);
    if (!g_hwndTm) { g_tmMode = 0; return; }
    SetTimer(g_hwndTm, 1, 50, NULL);
    TmPaint();
    ShowWindow(g_hwndTm, SW_SHOWNA);
}
static void TmClose(void) { TmBlinkCancel(); g_tmMode = 0; g_tmRun = FALSE; TmDeadlineClear(); if (g_hwndTm) DestroyWindow(g_hwndTm); }
static void TmToggle(int mode) {
    TmEnsure(mode); if (!g_hwndTm) return;
    if (mode == 2 && g_tmTarget == 0) { Toast(Tr(L_TM_NEEDTIME)); return; }
    TmBlinkCancel();
    if (g_tmRun) { g_tmAcc = TmElapsed(); g_tmRun = FALSE; if (mode == 2) TmDeadlineClear(); }
    else {
        ULONGLONG elapsed = TmElapsed();
        if (mode == 2) {
            if (elapsed >= g_tmTarget) { g_tmAcc = 0; elapsed = 0; }
            TmDeadlineSet((int)((g_tmTarget - elapsed + 999) / 1000));
        }
        g_tmStart = GetTickCount64(); g_tmRun = TRUE;
    }
    TmPaint();
}
static void TmStartSelectedFor(int sec) {
    if (sec <= 0) return;
    TmEnsure(2); if (!g_hwndTm) return;
    TmBlinkCancel();
    g_tmTarget = (ULONGLONG)sec * 1000; g_tmAcc = 0; g_tmStart = GetTickCount64(); g_tmRun = TRUE;
    TmDeadlineSet(sec);
    TmPaint();
}
static void TmStartFor(int sec) {
    int saved = g_tmCurrent; g_tmCurrent = 0; TmStartSelectedFor(sec); g_tmCurrent = saved;
}
static void TmReset(int mode) { TmEnsure(mode); TmBlinkCancel(); g_tmAcc = 0; g_tmRun = FALSE; if (mode == 2) TmDeadlineClear(); TmPaint(); }
static void TmResumeSaved(void) {
    int saved = g_tmCurrent;
    for (g_tmCurrent = 0; g_tmCurrent < 5; g_tmCurrent++) {
        if (!g_tmDeadline) continue;
        ULONGLONG now = TmNowFileTime();
        if (g_tmDeadline <= now) { TmDeadlineClear(); continue; }
        ULONGLONG ms = (g_tmDeadline - now + 9999) / 10000;
        if (ms > 7ULL * 24 * 3600 * 1000) { TmDeadlineClear(); continue; }
        TmEnsure(2); if (!g_hwndTm) continue;
        g_tmTarget = ms; g_tmAcc = 0; g_tmStart = GetTickCount64(); g_tmRun = TRUE;
        TmPaint();
    }
    g_tmCurrent = saved;
}
static void TmPick(BOOL font) {
    static COLORREF cust[16];
    CHOOSECOLORW cc; memset(&cc, 0, sizeof cc);
    cc.lStructSize = sizeof cc; cc.hwndOwner = g_hwndTm; cc.rgbResult = font ? g_tmFg : g_tmBg;
    cc.lpCustColors = cust; cc.Flags = CC_RGBINIT | CC_FULLOPEN;
    if (ChooseColorW(&cc)) { if (font) g_tmFg = cc.rgbResult; else g_tmBg = cc.rgbResult; TmSave(); TmPaint(); }
}
static const int kTmSize[5] = {24, 36, 48, 72, 120};
static int TmHeldSlot(void) {
    for (int i = 0; i < 5; i++)
        if ((GetAsyncKeyState('1' + i) | GetAsyncKeyState(VK_NUMPAD1 + i)) & 0x8000) return i;
    return -1;
}
static BOOL TmAnyActive(void) {
    for (int i = 0; i < 5; i++) if (g_tmState[i].mode) return TRUE;
    return FALSE;
}
static void TmCheckConv(BOOL byTime, wchar_t *t) {       // галочка «По времени»: длительность <-> время суток
    if (byTime) {                                          // длительность -> во сколько сработает
        int d = ParseTime(t); if (d <= 0) return;
        SYSTEMTIME now; GetLocalTime(&now);
        int c = (now.wHour * 3600 + now.wMinute * 60 + now.wSecond + d) % 86400;
        if (c % 60) wsprintfW(t, L"%d:%02d:%02d", c / 3600, c / 60 % 60, c % 60); else wsprintfW(t, L"%d:%02d", c / 3600, c / 60 % 60);
    } else {                                               // время суток -> сколько осталось
        int c; if (!ParseClockTime(t, &c)) return;
        TmFmt(TmSecondsUntil(c), t);
    }
}
static void TmCommand(int id) {
    int saved = g_tmCurrent, held = TmHeldSlot();
    g_tmCurrent = held >= 0 ? held : g_tmMenuSlot;
    int k = id - TM_ID;
    if (k == 1) TmToggle(1);
    else if (k == 2) TmReset(1);
    else if (k == 3) TmToggle(2);
    else if (k == 4) TmReset(2);
    else if (k == 5) {                                   // ввести время и сразу запустить
        wchar_t cur[16] = L"";
        if (g_tmTarget) {                                // у идущего/на паузе таймера - сколько осталось
            ULONGLONG left = g_tmMode == 2 ? (TmElapsed() < g_tmTarget ? g_tmTarget - TmElapsed() : 0) : 0;
            TmFmt((int)((left ? left + 999 : g_tmTarget) / 1000), cur);
        }
        BOOL byTime = FALSE;
        int slot = g_tmCurrent, endAction = g_tmEnd;
        int slotEndActions[5]; for (int i = 0; i < 5; i++) slotEndActions[i] = g_tmState[i].end;
        wchar_t slotText[5][24]; const wchar_t *slotLabels[5];
        for (int i = 0; i < 5; i++) { wsprintfW(slotText[i], Tr(L_TM_SLOT), i + 1); slotLabels[i] = slotText[i]; }
        const wchar_t *endLabels[3] = {Tr(L_TM_E0), Tr(L_TM_E1), Tr(L_TM_E2)};
        BOOL fav = FALSE;
        g_edLine = TRUE; g_edBig = TRUE; g_edCheckFn = TmCheckConv; g_edCheck2Text = Tr(L_TM_FAVCHK); g_edCheck2Out = &fav;
        wchar_t *s = EditDialog(Tr(L_TM_INPUT), cur, &byTime, Tr(L_TM_BYTIME), &slot, slotLabels, 5, &endAction, endLabels, 3, slotEndActions);
        g_edLine = FALSE; g_edBig = FALSE; g_edCheckFn = NULL; g_edCheck2Text = NULL; g_edCheck2Out = NULL;
        if (s) {
            g_tmCurrent = slot >= 0 && slot < 5 ? slot : 0;
            g_tmEnd = endAction; TmSave();
            int t, sec = 0;
            if (byTime) {
                if (ParseClockTime(s, &t)) sec = TmSecondsUntil(t);
                else Toast(Tr(L_TM_BADTIME));
            } else sec = ParseTime(s);
            if (sec > 0) {
                TmStartSelectedFor(sec);
                if (fav) { int i = 0; while (i < g_tmNFav && g_tmFav[i] != sec) i++; if (i == g_tmNFav && g_tmNFav < 10) { g_tmFav[g_tmNFav++] = sec; TmSave(); } }
            }
            Free(s);
        }
    }
    else if (k == 6) {                                   // текущее время таймера - в избранное
        int t = (int)(g_tmTarget / 1000), i = 0;
        while (i < g_tmNFav && g_tmFav[i] != t) i++;
        if (t > 0 && i == g_tmNFav && g_tmNFav < 10) { g_tmFav[g_tmNFav++] = t; TmSave(); }
    }
    else if (k >= 50 && k < 50 + g_tmNFav) TmStartSelectedFor(g_tmFav[k - 50]);
    else if (k >= 60 && k < 60 + g_tmNFav) {
        memmove(g_tmFav + k - 60, g_tmFav + k - 59, (g_tmNFav - (k - 60) - 1) * sizeof(int)); g_tmNFav--; TmSave();
    }
    else if (k == 15 || k == 16) { TmEnsure(g_tmMode ? g_tmMode : 1); if (g_hwndTm) TmPick(k == 15); }
    else if (k >= 20 && k <= 24) { TmEnsure(g_tmMode ? g_tmMode : 1); g_tmAlpha = (k - 20) * 25; TmSave(); TmPaint(); }
    else if (k >= 30 && k <= 34) { TmEnsure(g_tmMode ? g_tmMode : 1); g_tmSize = kTmSize[k - 30]; TmSave(); TmPaint(); }
    else if (k == 7) TmEnsure(1);                        // открыть секундомер без запуска
    else if (k >= 70 && k <= 74) {                       // старт по клику: тот же пункт ещё раз - отмена
        int n = k - 69;
        if (g_tmClickN == n) g_tmClickN = 0;
        else {
            TmEnsure(1); if (g_hwndTm) {
                TmBlinkCancel(); g_tmAcc = 0; g_tmRun = FALSE; TmPaint();
                g_tmClickSlot = g_tmCurrent; g_tmClickCnt = 0; g_tmClickN = n;
            }
        }
    }
    else if (k == 40) { if (g_tmClickN && g_tmClickSlot == g_tmCurrent) g_tmClickN = 0; TmClose(); }
    else if (k == 41) { RunHidden(L"shutdown.exe /a"); g_shutPend = FALSE; Toast(Tr(L_TM_CANCELED)); }
    g_tmCurrent = saved;
}
static HMENU TmMenu(int slot) {
    g_tmCurrent = g_tmMenuSlot = slot;
    HMENU m = CreatePopupMenu(), add = CreatePopupMenu(), view = CreatePopupMenu(), al = CreatePopupMenu(), sz = CreatePopupMenu();
    AppendMenuW(m, MF_STRING, TM_ID + 7, Tr(L_TM_SWOPEN));
    AddHk(m, MF_STRING, TM_ID + 1, g_tmMode == 1 && g_tmRun ? Tr(L_TM_SWPAUSE) : Tr(L_TM_SWSTART), A_STOPWATCH);
    AppendMenuW(m, MF_STRING, TM_ID + 2, Tr(L_TM_SWRESET));
    HMENU ck = CreatePopupMenu();
    for (int i = 1; i <= 5; i++) {
        wchar_t t[40]; wsprintfW(t, Tr(i == 1 ? L_TM_CLICK1 : i < 5 ? L_TM_CLICK2 : L_TM_CLICK5), i);
        AppendMenuW(ck, MF_STRING | (g_tmClickN == i && g_tmClickSlot == slot ? MF_CHECKED : 0), TM_ID + 69 + i, t);
    }
    AppendMenuW(m, MF_POPUP, (UINT_PTR)ck, Tr(L_TM_CLICKST));
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING, TM_ID + 5, Tr(L_TM_ENTER));
    HMENU rm = CreatePopupMenu();
    for (int i = 0; i < g_tmNFav; i++) {
        wchar_t t[16]; TmFmt(g_tmFav[i], t);
        AppendMenuW(add, MF_STRING, TM_ID + 50 + i, t); AppendMenuW(rm, MF_STRING, TM_ID + 60 + i, t);
    }
    if (g_tmNFav) AppendMenuW(add, MF_SEPARATOR, 0, NULL);
    int cur = (int)(g_tmTarget / 1000), ci = 0; while (ci < g_tmNFav && g_tmFav[ci] != cur) ci++;
    AppendMenuW(add, MF_STRING | (cur > 0 && ci == g_tmNFav && g_tmNFav < 10 ? 0 : MF_GRAYED), TM_ID + 6, Tr(L_TM_FAVADD));
    if (g_tmNFav) AppendMenuW(add, MF_POPUP, (UINT_PTR)rm, Tr(L_TM_FAVDEL)); else DestroyMenu(rm);
    AppendMenuW(m, MF_POPUP, (UINT_PTR)add, Tr(L_TM_TIME));
    AddHk(m, MF_STRING, TM_ID + 3, g_tmMode == 2 && g_tmRun ? Tr(L_TM_TPAUSE) : Tr(L_TM_TSTART), A_TIMER);
    AppendMenuW(m, MF_STRING, TM_ID + 4, Tr(L_TM_TRESET));
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(view, MF_STRING, TM_ID + 15, Tr(L_TM_FG));
    AppendMenuW(view, MF_STRING, TM_ID + 16, Tr(L_TM_BG));
    for (int i = 0; i < 5; i++) { wchar_t t[16]; wsprintfW(t, L"%d%%", i * 25); AppendMenuW(al, MF_STRING | (g_tmAlpha == i * 25 ? MF_CHECKED : 0), TM_ID + 20 + i, t); }
    AppendMenuW(view, MF_POPUP, (UINT_PTR)al, Tr(L_TM_ALPHA));
    for (int i = 0; i < 5; i++) { wchar_t t[16]; wsprintfW(t, L"%d", kTmSize[i]); AppendMenuW(sz, MF_STRING | (g_tmSize == kTmSize[i] ? MF_CHECKED : 0), TM_ID + 30 + i, t); }
    AppendMenuW(view, MF_POPUP, (UINT_PTR)sz, Tr(L_TM_SIZE));
    AppendMenuW(m, MF_POPUP, (UINT_PTR)view, Tr(L_TM_VIEW));
    if (g_shutPend) AppendMenuW(m, MF_STRING, TM_ID + 41, Tr(L_TM_CANCEL));
    if (g_tmMode) AppendMenuW(m, MF_STRING, TM_ID + 40, Tr(L_TM_CLOSE));
    return m;
}
static void TmMenuPopup(void) {
    POINT pt; GetCursorPos(&pt);
    int slot = g_tmCurrent;
    HMENU m = TmMenu(slot);
    SetForegroundWindow(g_hwndTm);
    int c = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, 0, g_hwndTm, NULL);
    PostMessageW(g_hwndTm, WM_NULL, 0, 0);
    DestroyMenu(m);
    g_tmCurrent = slot;
    if (c) TmCommand(c);
}
static LRESULT CALLBACK TmProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    int old = g_tmCurrent;
    for (g_tmCurrent = 0; g_tmCurrent < 5 && g_tmState[g_tmCurrent].hwnd != h; g_tmCurrent++);
    if (g_tmCurrent >= 5) { g_tmCurrent = old; return DefWindowProcW(h, m, w, l); }
    switch (m) {
    case WM_NCHITTEST: g_tmCurrent = old; return HTCAPTION;             // перетаскивание за любое место
    case WM_MOUSEACTIVATE: g_tmCurrent = old; return MA_NOACTIVATE;
    case WM_NCLBUTTONDBLCLK: TmToggle(g_tmMode ? g_tmMode : 1); g_tmCurrent = old; return 0;
    case WM_NCRBUTTONUP: TmMenuPopup(); g_tmCurrent = old; return 0;
    case WM_EXITSIZEMOVE: { RECT r; GetWindowRect(h, &r); g_tmPos[0] = r.left; g_tmPos[1] = r.top; TmSave(); g_tmCurrent = old; return 0; }
    case WM_TIMER: {
        if (g_tmMode == 2 && g_tmRun && TmElapsed() >= g_tmTarget) { TmFinish(); g_tmCurrent = old; return 0; }
        TmBlinkTick();
        wchar_t t[16]; TmText(t); if (lstrcmpW(t, g_tmLast)) TmPaint();
        g_tmCurrent = old; return 0;
    }
    case WM_DESTROY: KillTimer(h, 1); g_hwndTm = NULL; break;
    }
    LRESULT r = DefWindowProcW(h, m, w, l);
    g_tmCurrent = old;
    return r;
}

/* ---------- рисовалка на экране (GDI+ flat API) ----------
   Один слоистый (UpdateLayeredWindow) оверлей на весь монитор под курсором.
   Статика: фон - снимок экрана. Живой режим: фон прозрачный (alpha=1, чтобы ловить мышь), под ним настоящий экран.
   Фигуры хранятся списком (undo/redo = счётчик), стирание - отдельная фигура S_DEL со ссылкой. */
namespace DrawNs {
using namespace Gdiplus;
using namespace Gdiplus::DllExports;

enum { T_PEN, T_MARK, T_ARROW, T_LINE, T_RECT, T_ELL, T_TEXT, T_NUM, T_BLUR, T_ERASE, T_SPOT, T_CROP, T_LOUPE, NTOOL, S_DEL = 20, S_XF };
// кнопки панели: 0..NTOOL-1 инструменты, дальше действия, цвета, толщины, подсветка мыши
enum { B_UNDO = NTOOL, B_REDO, B_MODE, B_MON, B_COPY, B_SAVE, B_CLOSE, B_COL, B_WID = B_COL + 8, B_HALO = B_WID + 3, NIT };
struct Shp { int t; unsigned col; float w, x1, y1, x2, y2; PointF *pts; int n, cap; wchar_t *txt; int num, ref; BOOL hid; float rc, rs; struct Shp *alt; };   // rc,rs: поворот (cos,sin) прямоугольника/овала; alt: запасная копия для S_XF
struct Surf { HBITMAP hb; DWORD *bits; HDC dc; GpBitmap *bmp; GpGraphics *g; };
struct FR { float x, y, w, h; };
static const unsigned kCol[8] = {0xFFFF3B30, 0xFFFF9500, 0xFFFFD60A, 0xFF34C759, 0xFF0A84FF, 0xFFAF52DE, 0xFFFFFFFF, 0xFF000000};
static const float kWid[3] = {3, 6, 12};
static const GUID kPng = {0x557cf406, 0x1a04, 0x11d3, {0x9a, 0x73, 0x00, 0x00, 0xf8, 0x1e, 0xf3, 0x2e}};

static Surf bg, base, back;
static int W, H, OX, OY, tool, nextNum;
static float sc, tbX, tbY, tbW, tbH, tbDX, tbDY;
static HWND hw;
static ULONG_PTR gdiTok;
static Shp **shp; static int shN, shTot, shCap;
static Shp *act;
static BOOL typing, drag, tbDrag, halo;
static FR ir[NIT];

static float Sqrt(float v) { return _mm_cvtss_f32(_mm_sqrt_ss(_mm_set_ss(v))); }
static float SegD(float px, float py, float ax, float ay, float bx, float by) {
    float dx = bx - ax, dy = by - ay, l2 = dx * dx + dy * dy, t = l2 > 0 ? ((px - ax) * dx + (py - ay) * dy) / l2 : 0;
    if (t < 0) t = 0; else if (t > 1) t = 1;
    float qx = ax + t * dx - px, qy = ay + t * dy - py;
    return Sqrt(qx * qx + qy * qy);
}

/* --- поверхности --- */
static BOOL SurfNew(Surf *s) {
    BITMAPINFO bi; memset(&bi, 0, sizeof bi);
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER); bi.bmiHeader.biWidth = W; bi.bmiHeader.biHeight = -H;
    bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
    s->hb = CreateDIBSection(NULL, &bi, DIB_RGB_COLORS, (void **)&s->bits, NULL, 0);
    if (!s->hb) return FALSE;
    s->dc = CreateCompatibleDC(NULL); SelectObject(s->dc, s->hb);
    GdipCreateBitmapFromScan0(W, H, W * 4, PixelFormat32bppPARGB, (BYTE *)s->bits, &s->bmp);
    if (!s->bmp) return FALSE;
    GdipGetImageGraphicsContext((GpImage *)s->bmp, &s->g);
    if (!s->g) return FALSE;
    GdipSetSmoothingMode(s->g, SmoothingModeAntiAlias);
    GdipSetTextRenderingHint(s->g, TextRenderingHintAntiAlias);
    return TRUE;
}
static void SurfFree(Surf *s) {
    if (s->g) GdipDeleteGraphics(s->g);
    if (s->bmp) GdipDisposeImage((GpImage *)s->bmp);
    if (s->dc) DeleteDC(s->dc);
    if (s->hb) DeleteObject(s->hb);
    memset(s, 0, sizeof *s);
}
static void Capture(void) {
    HDC sdc = GetDC(NULL);
    BitBlt(bg.dc, 0, 0, W, H, sdc, OX, OY, SRCCOPY | CAPTUREBLT);
    ReleaseDC(NULL, sdc);
    DWORD *p = bg.bits; for (int i = W * H; i > 0; i--, p++) *p |= 0xFF000000;
}

/* --- примитивы GDI+ --- */
static GpBrush *MkBr(unsigned col) { GpSolidFill *b = NULL; GdipCreateSolidFill(col, &b); return (GpBrush *)b; }
static GpPen *MkPen(unsigned col, float w, int cap) {
    GpPen *p = NULL; GdipCreatePen1(col, w, UnitPixel, &p);
    GdipSetPenStartCap(p, (LineCap)cap); GdipSetPenEndCap(p, (LineCap)cap); GdipSetPenLineJoin(p, LineJoinRound);
    return p;
}
static GpPath *RPath(float x, float y, float w, float h, float r) {
    GpPath *p = NULL; GdipCreatePath(FillModeAlternate, &p); float d = r * 2;
    GdipAddPathArc(p, x, y, d, d, 180, 90); GdipAddPathArc(p, x + w - d, y, d, d, 270, 90);
    GdipAddPathArc(p, x + w - d, y + h - d, d, d, 0, 90); GdipAddPathArc(p, x, y + h - d, d, d, 90, 90);
    GdipClosePathFigure(p); return p;
}
static void FillRR(GpGraphics *g, unsigned col, float x, float y, float w, float h, float r) {
    GpPath *p = RPath(x, y, w, h, r); GpBrush *b = MkBr(col);
    GdipFillPath(g, b, p); GdipDeleteBrush(b); GdipDeletePath(p);
}
// style: 0 обычный, 1 жирный. centered: по центру прямоугольника, иначе от левого верха (x, y)
static void Text(GpGraphics *g, const wchar_t *t, float x, float y, float w, float h, float px, int style, unsigned col, BOOL centered, const wchar_t *fam) {
    GpFontFamily *ff = NULL; GpFont *f = NULL; GpStringFormat *sf = NULL;
    GdipCreateFontFamilyFromName(fam, NULL, &ff);
    if (!ff) return;
    GdipCreateFont(ff, px, style, UnitPixel, &f);
    if (centered) {
        GdipCreateStringFormat(0, 0, &sf);
        GdipSetStringFormatAlign(sf, StringAlignmentCenter); GdipSetStringFormatLineAlign(sf, StringAlignmentCenter);
    }
    RectF r(x, y, w, h); GpBrush *b = MkBr(col);
    if (f) GdipDrawString(g, t, -1, f, &r, sf, b);
    GdipDeleteBrush(b); if (sf) GdipDeleteStringFormat(sf); if (f) GdipDeleteFont(f); GdipDeleteFontFamily(ff);
}
static void Arrow(GpGraphics *g, unsigned col, float w, float x1, float y1, float x2, float y2) {
    float dx = x2 - x1, dy = y2 - y1, len = Sqrt(dx * dx + dy * dy);
    if (len < 2) return;
    float ux = dx / len, uy = dy / len, hl = w * 4 + 10, hw2;
    if (hl > len * 0.9f) hl = len * 0.9f;
    hw2 = hl * 0.45f;
    float bx = x2 - ux * hl, by = y2 - uy * hl;
    GpPen *p = MkPen(col, w, 2); GdipDrawLine(g, p, x1, y1, x2 - ux * hl * 0.8f, y2 - uy * hl * 0.8f); GdipDeletePen(p);
    PointF tri[3]; tri[0].X = x2; tri[0].Y = y2;
    tri[1].X = bx - uy * hw2; tri[1].Y = by + ux * hw2; tri[2].X = bx + uy * hw2; tri[2].Y = by - ux * hw2;
    GpBrush *b = MkBr(col); GdipFillPolygon2(g, b, tri, 3); GdipDeleteBrush(b);
}
static float LensR(Shp *s) { float dx = s->x2 - s->x1, dy = s->y2 - s->y1; return Sqrt(dx * dx + dy * dy); }
static float TxtPx(float w) { return w < 4 ? 20.f : w < 8 ? 30.f : 46.f; }
static float NumR(float w) { return w < 4 ? 13.f : w < 8 ? 18.f : 26.f; }

// Поворот прямоугольника/овала вокруг центра: матрица мира GDI+ из (cos, sin), без тригонометрии CRT.
static BOOL RotOn(GpGraphics *g, Shp *s, float cx, float cy) {
    if ((s->rc == 0 && s->rs == 0) || (s->rc == 1 && s->rs == 0)) return FALSE;
    GpMatrix *m = NULL; GdipCreateMatrix2(s->rc, s->rs, -s->rs, s->rc, cx - s->rc * cx + s->rs * cy, cy - s->rs * cx - s->rc * cy, &m);
    if (!m) return FALSE;
    GdipSetWorldTransform(g, m); GdipDeleteMatrix(m); return TRUE;
}
static void DrawShape(GpGraphics *g, Shp *s) {
    float x = s->x1 < s->x2 ? s->x1 : s->x2, y = s->y1 < s->y2 ? s->y1 : s->y2;
    float w = s->x1 < s->x2 ? s->x2 - s->x1 : s->x1 - s->x2, h = s->y1 < s->y2 ? s->y2 - s->y1 : s->y1 - s->y2;
    switch (s->t) {
    case T_PEN: case T_MARK: {
        float lw = s->t == T_MARK ? s->w * 3.5f : s->w;
        if (s->n == 1) { GpBrush *b = MkBr(s->col); GdipFillEllipse(g, b, s->pts[0].X - lw / 2, s->pts[0].Y - lw / 2, lw, lw); GdipDeleteBrush(b); }
        else if (s->n > 1) { GpPen *p = MkPen(s->col, lw, s->t == T_MARK ? 0 : 2); GdipDrawCurve2(g, p, s->pts, s->n, 0.5f); GdipDeletePen(p); }
        break;
    }
    case T_ARROW: Arrow(g, s->col, s->w, s->x1, s->y1, s->x2, s->y2); break;
    case T_LINE: { GpPen *p = MkPen(s->col, s->w, 2); GdipDrawLine(g, p, s->x1, s->y1, s->x2, s->y2); GdipDeletePen(p); break; }
    case T_RECT: { BOOL r = RotOn(g, s, x + w / 2, y + h / 2); GpPen *p = MkPen(s->col, s->w, 2); GdipDrawRectangle(g, p, x, y, w, h); GdipDeletePen(p); if (r) GdipResetWorldTransform(g); break; }
    case T_ELL: { BOOL r = RotOn(g, s, x + w / 2, y + h / 2); GpPen *p = MkPen(s->col, s->w, 2); GdipDrawEllipse(g, p, x, y, w, h); GdipDeletePen(p); if (r) GdipResetWorldTransform(g); break; }
    case T_TEXT: {
        wchar_t t[520]; lstrcpynW(t, s->txt, 512);
        if (s == act && typing) Cat(t, 520, L"|");
        float px = TxtPx(s->w);
        Text(g, t, s->x1 + 1.5f, s->y1 + 1.5f, 4000, 4000, px, 1, (s->col & 0xFFFFFF) ? 0x99000000 : 0x99FFFFFF, FALSE, L"Segoe UI");
        Text(g, t, s->x1, s->y1, 4000, 4000, px, 1, s->col, FALSE, L"Segoe UI");
        break;
    }
    case T_NUM: {
        float r = NumR(s->w); wchar_t t[12]; wsprintfW(t, L"%d", s->num);
        GpBrush *b = MkBr(s->col); GdipFillEllipse(g, b, s->x1 - r, s->y1 - r, r * 2, r * 2); GdipDeleteBrush(b);
        GpPen *p = MkPen(0xCCFFFFFF, 1.5f, 2); GdipDrawEllipse(g, p, s->x1 - r, s->y1 - r, r * 2, r * 2); GdipDeletePen(p);
        unsigned c = s->col & 0xFFFFFF; BOOL light = c == 0xFFD60A || c == 0xFFFFFF || c == 0x34C759 || c == 0xFF9500;
        Text(g, t, s->x1 - r, s->y1 - r, r * 2, r * 2, r * 1.15f, 1, light ? 0xFF000000 : 0xFFFFFFFF, TRUE, L"Segoe UI");
        break;
    }
    case T_LOUPE: {                                           // только кольцо: содержимое линзы строит Lens()
        float r = LensR(s); if (r < 2) break;
        GpPen *p0 = MkPen(0x66000000, 4, 2); GdipDrawEllipse(g, p0, s->x1 - r, s->y1 - r, r * 2, r * 2); GdipDeletePen(p0);
        GpPen *p1 = MkPen(0xFFFFFFFF, 2, 2); GdipDrawEllipse(g, p1, s->x1 - r, s->y1 - r, r * 2, r * 2); GdipDeletePen(p1);
        break;
    }
    }
}
static int LensZ(Shp *s) { return s->w < 4 ? 2 : s->w < 8 ? 3 : 4; }
// Линза: содержимое круга (центр x1,y1; радиус до x2,y2) увеличено в LensZ раз из снимка bg.
static void Lens(Surf *d, Shp *s) {
    int r = (int)LensR(s), z = LensZ(s), cx = (int)s->x1, cy = (int)s->y1;
    if (r < 2) return;
    for (int y = cy - r; y <= cy + r; y++) {
        if (y < 0 || y >= H) continue;
        for (int x = cx - r; x <= cx + r; x++) {
            if (x < 0 || x >= W) continue;
            int dx = x - cx, dy = y - cy;
            if (dx * dx + dy * dy > r * r) continue;
            int sx = cx + dx / z, sy = cy + dy / z;
            d->bits[(size_t)y * W + x] = bg.bits[(size_t)sy * W + sx];
        }
    }
}
// Затемнение всего, кроме видимых T_SPOT. Снимок (alpha=255) умножается на 0.4, прозрачный живой фон получает чёрный alpha 0x99.
static void Dim(Surf *d) {
    int hx0[16], hx1[16], hy0[16], hy1[16], nh = 0;
    for (int i = 0; i < shN && nh < 16; i++) {
        Shp *s = shp[i]; if (s->t != T_SPOT || s->hid) continue;
        int x0 = (int)(s->x1 < s->x2 ? s->x1 : s->x2), x1 = (int)(s->x1 < s->x2 ? s->x2 : s->x1);
        int y0 = (int)(s->y1 < s->y2 ? s->y1 : s->y2), y1 = (int)(s->y1 < s->y2 ? s->y2 : s->y1);
        hx0[nh] = x0; hx1[nh] = x1; hy0[nh] = y0; hy1[nh] = y1; nh++;
    }
    if (!nh) return;
    for (int y = 0; y < H; y++) {
        DWORD *row = d->bits + (size_t)y * W; int a[16], b[16], k = 0;
        for (int j = 0; j < nh; j++) if (y >= hy0[j] && y < hy1[j]) { a[k] = hx0[j]; b[k] = hx1[j]; k++; }
        for (int x = 0; x < W; x++) {
            BOOL in = FALSE; for (int j = 0; j < k; j++) if (x >= a[j] && x < b[j]) { in = TRUE; break; }
            if (in) continue;
            DWORD c = row[x];
            if ((c >> 24) == 0xFF) row[x] = 0xFF000000 | ((((c >> 16) & 255) * 102 >> 8) << 16) | ((((c >> 8) & 255) * 102 >> 8) << 8) | ((c & 255) * 102 >> 8);
            else row[x] = 0x99000000;
        }
    }
}
static void Pixelate(Surf *d, Shp *s) {
    int x0 = (int)(s->x1 < s->x2 ? s->x1 : s->x2), x1 = (int)(s->x1 < s->x2 ? s->x2 : s->x1);
    int y0 = (int)(s->y1 < s->y2 ? s->y1 : s->y2), y1 = (int)(s->y1 < s->y2 ? s->y2 : s->y1);
    if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0; if (x1 > W) x1 = W; if (y1 > H) y1 = H;
    int B = s->w < 4 ? 8 : s->w < 8 ? 14 : 22;
    for (int by = y0; by < y1; by += B) for (int bx = x0; bx < x1; bx += B) {
        int ex = bx + B < x1 ? bx + B : x1, ey = by + B < y1 ? by + B : y1, n = (ex - bx) * (ey - by);
        unsigned r = 0, gg = 0, b = 0;
        for (int yy = by; yy < ey; yy++) for (int xx = bx; xx < ex; xx++) {
            DWORD c = bg.bits[(size_t)yy * W + xx]; r += (c >> 16) & 255; gg += (c >> 8) & 255; b += c & 255;
        }
        DWORD c = 0xFF000000 | ((r / n) << 16) | ((gg / n) << 8) | (b / n);
        for (int yy = by; yy < ey; yy++) for (int xx = bx; xx < ex; xx++) d->bits[(size_t)yy * W + xx] = c;
    }
}
// Собрать слой "фон + готовые фигуры" (без панели и без текущей фигуры).
static void Rebuild(BOOL withBg) {
    for (int i = 0; i < shTot; i++) shp[i]->hid = FALSE;
    nextNum = 1;
    for (int i = 0; i < shN; i++) if (shp[i]->t == S_DEL) shp[shp[i]->ref]->hid = TRUE;
    for (int i = 0; i < shN; i++) if (shp[i]->t == T_NUM && !shp[i]->hid && shp[i]->num >= nextNum) nextNum = shp[i]->num + 1;
    if (!g_dLive || withBg) memcpy(base.bits, bg.bits, (size_t)W * H * 4);
    else { DWORD *p = base.bits; for (int i = W * H; i > 0; i--) *p++ = 0x01000000; }
    for (int i = 0; i < shN; i++) if (shp[i]->t == T_BLUR && !shp[i]->hid) Pixelate(&base, shp[i]);
    for (int i = 0; i < shN; i++) if (shp[i]->t == T_LOUPE && !shp[i]->hid) Lens(&base, shp[i]);
    Dim(&base);
    for (int i = 0; i < shN; i++) if (!shp[i]->hid && shp[i]->t != T_BLUR && shp[i]->t != S_DEL && shp[i]->t != T_SPOT && shp[i]->t != T_CROP && shp[i]->t != S_XF) DrawShape(base.g, shp[i]);
}

/* --- панель --- */
static void SetR(int i, float x, float y, float w, float h) { ir[i].x = x; ir[i].y = y; ir[i].w = w; ir[i].h = h; }
static void TbLayout(void) {
    float B = 36 * sc, gp = 4 * sc, pd = 8 * sc, sp = 10 * sc, x = tbX + pd, y = tbY + pd;
    for (int i = 0; i < B_COL; i++) { if (i == B_UNDO || i == B_MODE) x += sp; SetR(i, x, y, B, B); x += B + gp; }
    tbW = x - gp + pd - tbX;
    float cb = B * 0.8f; x = tbX + pd; y += B + gp;
    for (int i = 0; i < 8; i++) { SetR(B_COL + i, x, y, cb, cb); x += cb + gp; }
    x += sp;
    for (int i = 0; i < 3; i++) { SetR(B_WID + i, x, y, cb * 1.5f, cb); x += cb * 1.5f + gp; }
    x += sp; SetR(B_HALO, x, y, cb * 1.5f, cb);
    tbH = pd * 2 + B + gp + cb;
}
static int HitTb(int x, int y) {
    if (x < tbX || y < tbY || x >= tbX + tbW || y >= tbY + tbH) return -1;
    for (int i = 0; i < NIT; i++) if (x >= ir[i].x && x < ir[i].x + ir[i].w && y >= ir[i].y && y < ir[i].y + ir[i].h) return i;
    return 99;
}
#define PX(a) (r->x + r->w * (a))
#define PY(b) (r->y + r->h * (b))
static void Icon(GpGraphics *g, int i, FR *r, unsigned ic) {
    GpPen *p = MkPen(ic, 2.2f * sc, 2); GpBrush *b = MkBr(ic);
    switch (i) {
    case 0: { PointF q[4]; q[0].X = PX(.22f); q[0].Y = PY(.7f); q[1].X = PX(.4f); q[1].Y = PY(.32f); q[2].X = PX(.58f); q[2].Y = PY(.68f); q[3].X = PX(.78f); q[3].Y = PY(.3f); GdipDrawCurve2(g, p, q, 4, 0.5f); break; }
    case 1: { GpPen *m = MkPen((ic & 0xFF000000) ? 0xB0FFD60A : 0x40FFD60A, r->w * 0.2f, 0); GdipDrawLine(g, m, PX(.24f), PY(.68f), PX(.76f), PY(.34f)); GdipDeletePen(m); break; }
    case 2: Arrow(g, ic, 2.2f * sc, PX(.24f), PY(.76f), PX(.76f), PY(.24f)); break;
    case 3: GdipDrawLine(g, p, PX(.25f), PY(.75f), PX(.75f), PY(.25f)); break;
    case 4: GdipDrawRectangle(g, p, PX(.24f), PY(.3f), r->w * .52f, r->h * .4f); break;
    case 5: GdipDrawEllipse(g, p, PX(.22f), PY(.26f), r->w * .56f, r->h * .48f); break;
    case 6: Text(g, L"T", r->x, r->y, r->w, r->h, r->h * .56f, 1, ic, TRUE, L"Segoe UI"); break;
    case 7: GdipFillEllipse(g, b, PX(.2f), PY(.2f), r->w * .6f, r->h * .6f); Text(g, L"1", r->x, r->y, r->w, r->h, r->h * .38f, 1, 0xFF202124, TRUE, L"Segoe UI"); break;
    case 8: for (int a = 0; a < 3; a++) for (int c = 0; c < 3; c++) {
                GpBrush *q = MkBr(((a + c) & 1) ? (ic & 0x66FFFFFF) : ic);
                GdipFillRectangle(g, q, PX(.2f + c * .2f), PY(.2f + a * .2f), r->w * .18f, r->h * .18f); GdipDeleteBrush(q);
            } break;
    case 9: { PointF q[4]; q[0].X = PX(.26f); q[0].Y = PY(.62f); q[1].X = PX(.5f); q[1].Y = PY(.28f); q[2].X = PX(.78f); q[2].Y = PY(.46f); q[3].X = PX(.54f); q[3].Y = PY(.8f); GdipDrawPolygon(g, p, q, 4); GdipDrawLine(g, p, PX(.38f), PY(.45f), PX(.66f), PY(.63f)); break; }
    case T_SPOT: { GpBrush *q = MkBr(ic & 0x66FFFFFF); GdipFillRectangle(g, q, PX(.2f), PY(.22f), r->w * .6f, r->h * .56f); GdipDeleteBrush(q);
                   GdipDrawRectangle(g, p, PX(.34f), PY(.36f), r->w * .32f, r->h * .28f); break; }
    case T_CROP: { PointF a[3], c[3]; a[0].X = PX(.3f); a[0].Y = PY(.18f); a[1].X = PX(.3f); a[1].Y = PY(.7f); a[2].X = PX(.82f); a[2].Y = PY(.7f);
                   c[0].X = PX(.18f); c[0].Y = PY(.3f); c[1].X = PX(.7f); c[1].Y = PY(.3f); c[2].X = PX(.7f); c[2].Y = PY(.82f);
                   GdipDrawLines(g, p, a, 3); GdipDrawLines(g, p, c, 3); break; }
    case T_LOUPE: GdipDrawEllipse(g, p, PX(.18f), PY(.18f), r->w * .44f, r->h * .44f); GdipDrawLine(g, p, PX(.58f), PY(.58f), PX(.8f), PY(.8f)); break;
    case B_MON: GdipDrawRectangle(g, p, PX(.14f), PY(.26f), r->w * .44f, r->h * .34f); GdipDrawRectangle(g, p, PX(.46f), PY(.42f), r->w * .4f, r->h * .34f); break;
    case B_UNDO: Text(g, L"\x21B6", r->x, r->y, r->w, r->h, r->h * .62f, 0, ic, TRUE, L"Segoe UI Symbol"); break;
    case B_REDO: Text(g, L"\x21B7", r->x, r->y, r->w, r->h, r->h * .62f, 0, ic, TRUE, L"Segoe UI Symbol"); break;
    case B_MODE: Text(g, g_dLive ? L"LIVE" : Tr(L_D_STATIC), r->x, r->y, r->w, r->h, r->h * .3f, 1, ic, TRUE, L"Segoe UI"); break;
    case B_COPY: GdipDrawRectangle(g, p, PX(.26f), PY(.2f), r->w * .34f, r->h * .4f); GdipDrawRectangle(g, p, PX(.4f), PY(.4f), r->w * .34f, r->h * .4f); break;
    case B_SAVE: GdipDrawLine(g, p, PX(.5f), PY(.2f), PX(.5f), PY(.62f)); GdipDrawLine(g, p, PX(.33f), PY(.46f), PX(.5f), PY(.64f)); GdipDrawLine(g, p, PX(.67f), PY(.46f), PX(.5f), PY(.64f));
            GdipDrawLine(g, p, PX(.27f), PY(.78f), PX(.73f), PY(.78f)); break;
    case B_CLOSE: GdipDrawLine(g, p, PX(.3f), PY(.3f), PX(.7f), PY(.7f)); GdipDrawLine(g, p, PX(.7f), PY(.3f), PX(.3f), PY(.7f)); break;
    case B_HALO: { float d = r->h * .62f, cx = r->x + r->w / 2 - d / 2, cy = r->y + r->h / 2 - d / 2;
                   GpBrush *q = MkBr(0x99FFD60A); GdipFillEllipse(g, q, cx, cy, d, d); GdipDeleteBrush(q); GdipDrawEllipse(g, p, cx, cy, d, d); break; }
    }
    GdipDeletePen(p); GdipDeleteBrush(b);
}
static void DrawToolbar(GpGraphics *g) {
    GpPath *pa = RPath(tbX, tbY, tbW, tbH, 14 * sc); GpBrush *b = MkBr(0xF2202124);
    GdipFillPath(g, b, pa); GdipDeleteBrush(b);
    GpPen *pn = MkPen(0x40FFFFFF, 1, 0); GdipDrawPath(g, pn, pa); GdipDeletePen(pn); GdipDeletePath(pa);
    for (int i = 0; i < NIT; i++) {
        FR *r = &ir[i];
        BOOL sel = (i < NTOOL && i == tool) || (i >= B_COL && i < B_WID && i - B_COL == g_dCol) || (i >= B_WID && i < B_HALO && i - B_WID == g_dWid) || (i == B_HALO && halo);
        if (i < B_COL || i == B_HALO) {
            if (sel) FillRR(g, 0xFF0A84FF, r->x, r->y, r->w, r->h, 8 * sc);
            BOOL off = (i == B_UNDO && !shN && !typing) || (i == B_REDO && shN >= shTot);
            Icon(g, i, r, off ? 0x55FFFFFF : 0xFFFFFFFF);
        } else if (i < B_WID) {
            float d = r->w * 0.74f, cx = r->x + r->w / 2 - d / 2, cy = r->y + r->h / 2 - d / 2;
            GpBrush *c = MkBr(kCol[i - B_COL]); GdipFillEllipse(g, c, cx, cy, d, d); GdipDeleteBrush(c);
            GpPen *q = MkPen(sel ? 0xFFFFFFFF : 0x66FFFFFF, sel ? 2.5f * sc : 1, 2); GdipDrawEllipse(g, q, sel ? cx - 3 * sc : cx, sel ? cy - 3 * sc : cy, sel ? d + 6 * sc : d, sel ? d + 6 * sc : d); GdipDeletePen(q);
        } else {
            if (sel) FillRR(g, 0xFF0A84FF, r->x, r->y, r->w, r->h, 8 * sc);
            GpPen *q = MkPen(0xFFFFFFFF, kWid[i - B_WID] * 0.7f + 1, 2); GdipDrawLine(g, q, r->x + r->w * .25f, r->y + r->h / 2, r->x + r->w * .75f, r->y + r->h / 2); GdipDeletePen(q);
        }
    }
}

/* --- подсказка над кнопкой панели --- */
static int hov = -1; static DWORD hovTick; static BOOL tipOn;
static const wchar_t *const kTipKey[NIT] = {L"P", L"M", L"A", L"L", L"R", L"O", L"T", L"N", L"B", L"E", L"S", L"C", L"Z", L"Ctrl+Z", L"Ctrl+Y", L"Tab", L"D / Shift+D",
    L"Enter / Ctrl+C", L"Ctrl+S", L"Esc", NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, L"1", L"2", L"3", L"H"};
static float MeasureW(GpGraphics *g, const wchar_t *t, float px) {
    GpFontFamily *ff = NULL; GpFont *f = NULL; float w = 0;
    GdipCreateFontFamilyFromName(L"Segoe UI", NULL, &ff);
    if (!ff) return 0;
    GdipCreateFont(ff, px, 0, UnitPixel, &f);
    if (f) { RectF lay(0, 0, 4000, 200), bb; GdipMeasureString(g, t, -1, f, &lay, NULL, &bb, NULL, NULL); w = bb.Width; GdipDeleteFont(f); }
    GdipDeleteFontFamily(ff); return w;
}
static BOOL TipVisible(void) { return hov >= 0 && !drag && !tbDrag && GetTickCount() - hovTick >= 350; }
static void DrawTip(GpGraphics *g) {
    int i = hov; wchar_t t[220];
    lstrcpynW(t, Tr(i < B_COL ? L_D_TT0 + i : i < B_WID ? L_D_TTCOL : i < B_HALO ? L_D_TTWID : L_D_TTHALO), 170);
    if (kTipKey[i]) { Cat(t, 220, L"   ["); Cat(t, 220, kTipKey[i]); Cat(t, 220, L"]"); }
    float px = 14 * sc, tw = MeasureW(g, t, px), bw = tw + 18 * sc, bh = px * 1.9f;
    FR *r = &ir[i];
    float x = r->x + r->w / 2 - bw / 2, y = r->y + r->h + 8 * sc;
    if (x > W - bw - 4) x = W - bw - 4; if (x < 4) x = 4;
    if (y + bh > H) y = r->y - bh - 8 * sc;
    FillRR(g, 0xF2101114, x, y, bw, bh, 7 * sc);
    Text(g, t, x, y, bw, bh, px, 0, 0xFFFFFFFF, TRUE, L"Segoe UI");
}

// Область сохранения: текущая рисуемая T_CROP или последняя видимая (границы по экрану).
static BOOL CropRect(int *x, int *y, int *w, int *h) {
    Shp *s = NULL;
    if (act && act->t == T_CROP) s = act;
    else for (int i = shN - 1; i >= 0; i--) if (shp[i]->t == T_CROP && !shp[i]->hid) { s = shp[i]; break; }
    if (!s) return FALSE;
    int x0 = (int)(s->x1 < s->x2 ? s->x1 : s->x2), x1 = (int)(s->x1 < s->x2 ? s->x2 : s->x1);
    int y0 = (int)(s->y1 < s->y2 ? s->y1 : s->y2), y1 = (int)(s->y1 < s->y2 ? s->y2 : s->y1);
    if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0; if (x1 > W) x1 = W; if (y1 > H) y1 = H;
    if (x1 - x0 < 4 || y1 - y0 < 4) return FALSE;
    *x = x0; *y = y0; *w = x1 - x0; *h = y1 - y0; return TRUE;
}

/* --- выделение с Ctrl: рамка, 8 маркеров размера, маркер поворота --- */
enum { XM_NONE, XM_MOVE, XM_SCALE, XM_ROT };
struct Xf { float cx, cy, hx, hy, rc, rs; BOOL scl, rot; };           // рамка: центр, полуразмеры, поворот
static int xsel = -1, xmode, xh; static BOOL xdrag, xchg; static Shp *xo; static float xmx, xmy; static Xf xf0;
static const int kGX[8] = {-1, 0, 1, 1, 1, 0, -1, -1}, kGY[8] = {-1, -1, -1, 0, 1, 1, 1, 0};
static void FrameOf(Shp *s, Xf *f) {
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f, pad = 0;
    f->rc = 1; f->rs = 0; f->scl = TRUE; f->rot = FALSE;
    switch (s->t) {
    case T_PEN: case T_MARK:
        for (int i = 0; i < s->n; i++) {
            PointF *p = &s->pts[i];
            if (p->X < x0) x0 = p->X; if (p->X > x1) x1 = p->X; if (p->Y < y0) y0 = p->Y; if (p->Y > y1) y1 = p->Y;
        }
        pad = (s->t == T_MARK ? s->w * 1.75f : s->w / 2) + 5 * sc; f->rot = TRUE; break;
    case T_ARROW: case T_LINE:
        x0 = s->x1 < s->x2 ? s->x1 : s->x2; x1 = s->x1 < s->x2 ? s->x2 : s->x1; y0 = s->y1 < s->y2 ? s->y1 : s->y2; y1 = s->y1 < s->y2 ? s->y2 : s->y1;
        pad = s->w * 2 + 5 * sc; f->rot = TRUE; break;
    case T_RECT: case T_ELL: case T_BLUR: case T_SPOT: case T_CROP:
        x0 = s->x1 < s->x2 ? s->x1 : s->x2; x1 = s->x1 < s->x2 ? s->x2 : s->x1; y0 = s->y1 < s->y2 ? s->y1 : s->y2; y1 = s->y1 < s->y2 ? s->y2 : s->y1;
        if (s->t == T_RECT || s->t == T_ELL) { f->rot = TRUE; if (s->rc || s->rs) { f->rc = s->rc; f->rs = s->rs; } }
        break;
    case T_LOUPE: { float r = LensR(s); x0 = s->x1 - r; x1 = s->x1 + r; y0 = s->y1 - r; y1 = s->y1 + r; f->scl = FALSE; break; }
    case T_NUM: { float r = NumR(s->w) + 2; x0 = s->x1 - r; x1 = s->x1 + r; y0 = s->y1 - r; y1 = s->y1 + r; f->scl = FALSE; break; }
    case T_TEXT: {
        float sz = TxtPx(s->w); int lines = 1, cur = 0, mx = 0;
        for (const wchar_t *c = s->txt; *c; c++) { if (*c == L'\n') { lines++; cur = 0; } else if (++cur > mx) mx = cur; }
        x0 = s->x1 - 4; x1 = s->x1 + mx * sz * 0.6f + 4; y0 = s->y1 - 4; y1 = s->y1 + lines * sz * 1.3f + 4; f->scl = FALSE; break;
    }
    }
    x0 -= pad; x1 += pad; y0 -= pad; y1 += pad;
    f->cx = (x0 + x1) / 2; f->cy = (y0 + y1) / 2; f->hx = (x1 - x0) / 2; f->hy = (y1 - y0) / 2;
}
static void XW(const Xf *f, float ox, float oy, float *x, float *y) { *x = f->cx + f->rc * ox - f->rs * oy; *y = f->cy + f->rs * ox + f->rc * oy; }
static void DrawSel(GpGraphics *g, Shp *s) {
    Xf f; FrameOf(s, &f);
    static const float cx4[4] = {-1, 1, 1, -1}, cy4[4] = {-1, -1, 1, 1};
    PointF q[4]; for (int k = 0; k < 4; k++) XW(&f, cx4[k] * f.hx, cy4[k] * f.hy, &q[k].X, &q[k].Y);
    GpPen *pw = MkPen(0xCCFFFFFF, 3.5f * sc, 0), *pb = MkPen(0xFF0A84FF, 1.3f * sc, 0);
    GdipDrawPolygon(g, pw, q, 4); GdipDrawPolygon(g, pb, q, 4);
    GpBrush *bw = MkBr(0xFFFFFFFF), *bb = MkBr(0xFF0A84FF); float hs = 9 * sc;
    if (f.rot) {
        float tx, ty, rx, ry; XW(&f, 0, -f.hy, &tx, &ty); XW(&f, 0, -f.hy - 28 * sc, &rx, &ry);
        GdipDrawLine(g, pw, tx, ty, rx, ry); GdipDrawLine(g, pb, tx, ty, rx, ry);
        GdipFillEllipse(g, bb, rx - hs * .6f, ry - hs * .6f, hs * 1.2f, hs * 1.2f);
        GpPen *p2 = MkPen(0xFFFFFFFF, 1.6f * sc, 0); GdipDrawEllipse(g, p2, rx - hs * .6f, ry - hs * .6f, hs * 1.2f, hs * 1.2f); GdipDeletePen(p2);
    }
    if (f.scl) for (int i = 0; i < 8; i++) {
        float px, py; XW(&f, kGX[i] * f.hx, kGY[i] * f.hy, &px, &py);
        GdipFillRectangle(g, bw, px - hs / 2, py - hs / 2, hs, hs); GdipDrawRectangle(g, pb, px - hs / 2, py - hs / 2, hs, hs);
    }
    GdipDeleteBrush(bw); GdipDeleteBrush(bb); GdipDeletePen(pw); GdipDeletePen(pb);
}

/* --- вывод на экран --- */
static void Present(void) {
    memcpy(back.bits, base.bits, (size_t)W * H * 4);
    if (act) {
        if (act->t == T_BLUR) Pixelate(&back, act);
        else if (act->t == T_LOUPE) Lens(&back, act);
        if (act->t == T_BLUR || act->t == T_SPOT || act->t == T_CROP) {
            GpPen *p = MkPen(0xCCFFFFFF, 1, 0); float x = act->x1 < act->x2 ? act->x1 : act->x2, y = act->y1 < act->y2 ? act->y1 : act->y2;
            GdipDrawRectangle(back.g, p, x, y, act->x1 < act->x2 ? act->x2 - act->x1 : act->x1 - act->x2, act->y1 < act->y2 ? act->y2 - act->y1 : act->y1 - act->y2); GdipDeletePen(p);
        } else DrawShape(back.g, act);
    }
    int kx, ky, kw, kh;
    if (CropRect(&kx, &ky, &kw, &kh)) {                          // область сохранения: снаружи затемнено, рамка
        GpBrush *b = MkBr(0x88000000);
        GdipFillRectangleI(back.g, b, 0, 0, W, ky); GdipFillRectangleI(back.g, b, 0, ky + kh, W, H - ky - kh);
        GdipFillRectangleI(back.g, b, 0, ky, kx, kh); GdipFillRectangleI(back.g, b, kx + kw, ky, W - kx - kw, kh);
        GdipDeleteBrush(b);
        GpPen *p0 = MkPen(0xFF000000, 3, 0), *p1 = MkPen(0xFFFFFFFF, 1, 0);
        GdipDrawRectangleI(back.g, p0, kx, ky, kw, kh); GdipDrawRectangleI(back.g, p1, kx, ky, kw, kh);
        GdipDeletePen(p0); GdipDeletePen(p1);
    }
    if (halo) {                                                  // подсветка курсора (только на экране, в результат не попадает)
        POINT hp; GetCursorPos(&hp); float hx = (float)(hp.x - OX), hy = (float)(hp.y - OY), hr = 26 * sc;
        GpBrush *b = MkBr(0x55FFD60A); GdipFillEllipse(back.g, b, hx - hr, hy - hr, hr * 2, hr * 2); GdipDeleteBrush(b);
        GpPen *p = MkPen(0xCCFFD60A, 2, 2); GdipDrawEllipse(back.g, p, hx - hr, hy - hr, hr * 2, hr * 2); GdipDeletePen(p);
    }
    if (xsel >= 0 && xsel < shN && !shp[xsel]->hid) DrawSel(back.g, shp[xsel]);
    DrawToolbar(back.g);
    if (TipVisible()) DrawTip(back.g);
    POINT pd = {OX, OY}, ps = {0, 0}; SIZE sz = {W, H};
    BLENDFUNCTION bf = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    UpdateLayeredWindow(hw, NULL, &pd, &sz, back.dc, &ps, 0, &bf, ULW_ALPHA);
}

/* --- фигуры --- */
static Shp *NewShp(int t) {
    Shp *s = (Shp *)Alloc(sizeof(Shp)); s->t = t; s->col = kCol[g_dCol]; s->w = kWid[g_dWid];
    if (t == T_MARK) s->col = (s->col & 0xFFFFFF) | 0x73000000;
    if (t == T_TEXT) s->txt = (wchar_t *)Alloc(520 * sizeof(wchar_t));
    s->rc = 1; s->rs = 0;
    return s;
}
static void FreeShp(Shp *s) { if (!s) return; FreeShp(s->alt); Free(s->pts); Free(s->txt); Free(s); }
static Shp *CloneShp(Shp *s) {
    Shp *n = (Shp *)Alloc(sizeof(Shp)); memcpy(n, s, sizeof(Shp)); n->alt = NULL; n->pts = NULL; n->txt = NULL; n->cap = 0;
    if (s->n) { n->pts = (PointF *)Alloc(s->n * sizeof(PointF)); memcpy(n->pts, s->pts, s->n * sizeof(PointF)); n->cap = s->n; }
    if (s->txt) { n->txt = (wchar_t *)Alloc(520 * sizeof(wchar_t)); memcpy(n->txt, s->txt, 520 * sizeof(wchar_t)); }
    return n;
}
static void AddShp(Shp *s) {
    for (int i = shN; i < shTot; i++) FreeShp(shp[i]);
    shTot = shN;
    if (shN == shCap) { shCap = shCap ? shCap * 2 : 64; shp = (Shp **)Realloc(shp, shCap * sizeof(Shp *)); }
    shp[shN++] = s; shTot = shN;
}
static void AddPt(Shp *s, int x, int y) {
    if (s->n == s->cap) { s->cap = s->cap ? s->cap * 2 : 64; s->pts = (PointF *)Realloc(s->pts, s->cap * sizeof(PointF)); }
    s->pts[s->n].X = (float)x; s->pts[s->n].Y = (float)y; s->n++;
}
static void CommitText(void) {
    if (!typing) return;
    typing = FALSE;
    if (act && act->txt[0]) AddShp(act); else FreeShp(act);
    act = NULL; Rebuild(FALSE); Present();
}
static BOOL HitShp(Shp *s, float px, float py) {
    float tol = 8 + s->w / 2;
    if ((s->t == T_RECT || s->t == T_ELL) && (s->rc || s->rs)) {          // повёрнутая фигура: точку в её систему координат
        float cx = (s->x1 + s->x2) / 2, cy = (s->y1 + s->y2) / 2, dx = px - cx, dy = py - cy;
        px = cx + s->rc * dx + s->rs * dy; py = cy - s->rs * dx + s->rc * dy;
    }
    float x0 = s->x1 < s->x2 ? s->x1 : s->x2, x1 = s->x1 < s->x2 ? s->x2 : s->x1, y0 = s->y1 < s->y2 ? s->y1 : s->y2, y1 = s->y1 < s->y2 ? s->y2 : s->y1;
    switch (s->t) {
    case T_PEN: case T_MARK: {
        if (s->t == T_MARK) tol = 8 + s->w * 1.75f;
        if (s->n == 1) return SegD(px, py, s->pts[0].X, s->pts[0].Y, s->pts[0].X, s->pts[0].Y) < tol;
        for (int i = 1; i < s->n; i++) if (SegD(px, py, s->pts[i - 1].X, s->pts[i - 1].Y, s->pts[i].X, s->pts[i].Y) < tol) return TRUE;
        return FALSE;
    }
    case T_ARROW: case T_LINE: return SegD(px, py, s->x1, s->y1, s->x2, s->y2) < tol;
    case T_LOUPE: { float r = LensR(s) + 6, dx = px - s->x1, dy = py - s->y1; return dx * dx + dy * dy <= r * r; }
    case T_RECT: case T_ELL: case T_CROP: {
        BOOL out = px >= x0 - tol && px <= x1 + tol && py >= y0 - tol && py <= y1 + tol;
        BOOL in = px > x0 + tol && px < x1 - tol && py > y0 + tol && py < y1 - tol;
        return out && !in;
    }
    case T_BLUR: case T_SPOT: return px >= x0 && px <= x1 && py >= y0 && py <= y1;
    case T_NUM: { float r = NumR(s->w) + 4, dx = px - s->x1, dy = py - s->y1; return dx * dx + dy * dy <= r * r; }
    case T_TEXT: {
        float sz = TxtPx(s->w); int lines = 1, cur = 0, mx = 0;
        for (const wchar_t *c = s->txt; *c; c++) { if (*c == L'\n') { lines++; cur = 0; } else if (++cur > mx) mx = cur; }
        return px >= s->x1 - 4 && px <= s->x1 + mx * sz * 0.6f + 4 && py >= s->y1 - 4 && py <= s->y1 + lines * sz * 1.3f + 4;
    }
    }
    return FALSE;
}
static void EraseAt(int x, int y) {
    for (int i = shN - 1; i >= 0; i--) {
        if (shp[i]->hid || shp[i]->t == S_DEL || !HitShp(shp[i], (float)x, (float)y)) continue;
        Shp *d = (Shp *)Alloc(sizeof(Shp)); d->t = S_DEL; d->ref = i; AddShp(d);
        Rebuild(FALSE); Present(); return;
    }
}

static int TopAt(int x, int y) {
    for (int i = shN - 1; i >= 0; i--)
        if (!shp[i]->hid && shp[i]->t != S_DEL && shp[i]->t != S_XF && HitShp(shp[i], (float)x, (float)y)) return i;
    return -1;
}
/* --- Ctrl: выделение и преобразование готовых фигур --- */
static int XHandle(int x, int y, int *idx) {
    if (xsel < 0 || xsel >= shN) return XM_NONE;
    Xf f; FrameOf(shp[xsel], &f); float hr = 9 * sc, px, py;
    if (f.rot) { XW(&f, 0, -f.hy - 28 * sc, &px, &py); if ((x - px) * (x - px) + (y - py) * (y - py) <= hr * hr) return XM_ROT; }
    if (f.scl) for (int i = 0; i < 8; i++) {
        XW(&f, kGX[i] * f.hx, kGY[i] * f.hy, &px, &py);
        if (x - px <= hr && px - x <= hr && y - py <= hr && py - y <= hr) { *idx = i; return XM_SCALE; }
    }
    return XM_NONE;
}
static BOOL XInside(int x, int y, int i) {
    if (i < 0 || i >= shN) return FALSE;
    Xf f; FrameOf(shp[i], &f); float dx = x - f.cx, dy = y - f.cy, lx = f.rc * dx + f.rs * dy, ly = -f.rs * dx + f.rc * dy, m = 6 * sc;
    return lx >= -f.hx - m && lx <= f.hx + m && ly >= -f.hy - m && ly <= f.hy + m;
}
// Выбор фигуры под курсором, пока зажат Ctrl; без Ctrl выделение снимается.
static void XSync(int x, int y) {
    if (xdrag) return;
    int old = xsel, hi = 0;
    if (!(GetKeyState(VK_CONTROL) & 0x8000) || typing || tbDrag || HitTb(x, y) >= 0) xsel = -1;
    else if (xsel >= 0 && XHandle(x, y, &hi) != XM_NONE) {}
    else {
        int t = TopAt(x, y);
        if (t < 0 && XInside(x, y, xsel)) t = xsel;                 // внутри рамки уже выбранной фигуры
        if (t < 0) for (int i = shN - 1; i >= 0; i--)               // иначе - верхняя фигура, в рамке которой курсор (внутренность пустого прямоугольника)
            if (!shp[i]->hid && shp[i]->t != S_DEL && shp[i]->t != S_XF && XInside(x, y, i)) { t = i; break; }
        if (t >= 0) xsel = t;                                       // пока Ctrl зажат, выбор не слетает - до маркеров можно дотянуться снаружи
    }
    if (xsel != old) Present();
}
static void XSyncCur(void) { POINT p; GetCursorPos(&p); ScreenToClient(hw, &p); XSync(p.x, p.y); }
static void ApplyAff(Shp *c, Shp *o, float a, float b, float cc, float d, float e, float f) {
    c->x1 = a * o->x1 + cc * o->y1 + e; c->y1 = b * o->x1 + d * o->y1 + f;
    c->x2 = a * o->x2 + cc * o->y2 + e; c->y2 = b * o->x2 + d * o->y2 + f;
    for (int i = 0; i < o->n; i++) { c->pts[i].X = a * o->pts[i].X + cc * o->pts[i].Y + e; c->pts[i].Y = b * o->pts[i].X + d * o->pts[i].Y + f; }
}
// Пересчёт фигуры из исходной копии xo по текущему положению мыши (перенос / размер / поворот).
static void XApply(int x, int y) {
    Shp *c = shp[xsel], *o = xo; Xf f = xf0; float mx = (float)x, my = (float)y;
    float a = 1, b = 0, cc = 0, d = 1, e = 0, ff = 0; BOOL aff = TRUE;
    BOOL rl = o->t == T_RECT || o->t == T_ELL || o->t == T_BLUR || o->t == T_SPOT || o->t == T_CROP;
    c->rc = o->rc; c->rs = o->rs;
    if (xmode == XM_MOVE) { e = mx - xmx; ff = my - xmy; }
    else if (xmode == XM_ROT) {
        float ux = xmx - f.cx, uy = xmy - f.cy, vx = mx - f.cx, vy = my - f.cy, lu = Sqrt(ux * ux + uy * uy), lv = Sqrt(vx * vx + vy * vy);
        if (lu < 1 || lv < 1) return;
        ux /= lu; uy /= lu; vx /= lv; vy /= lv;
        float dc = vx * ux + vy * uy, ds = vy * ux - vx * uy;
        if (o->t == T_RECT || o->t == T_ELL) { c->rc = f.rc * dc - f.rs * ds; c->rs = f.rs * dc + f.rc * ds; }
        else { a = dc; b = ds; cc = -ds; d = dc; e = f.cx - dc * f.cx + ds * f.cy; ff = f.cy - ds * f.cx - dc * f.cy; }
    } else {
        float gx = (float)kGX[xh], gy = (float)kGY[xh], dx = mx - f.cx, dy = my - f.cy;
        if (rl) {                                                  // в осях фигуры: противоположная грань неподвижна
            float lx = f.rc * dx + f.rs * dy, ly = -f.rs * dx + f.rc * dy, xa = -f.hx, xb = f.hx, ya = -f.hy, yb = f.hy;
            if (gx) { float ox = -gx * f.hx; xa = ox < lx ? ox : lx; xb = ox < lx ? lx : ox; }
            if (gy) { float oy = -gy * f.hy; ya = oy < ly ? oy : ly; yb = oy < ly ? ly : oy; }
            float ncx = (xa + xb) / 2, ncy = (ya + yb) / 2, nhx = (xb - xa) / 2, nhy = (yb - ya) / 2;
            float wx = f.cx + f.rc * ncx - f.rs * ncy, wy = f.cy + f.rs * ncx + f.rc * ncy;
            c->x1 = wx - nhx; c->x2 = wx + nhx; c->y1 = wy - nhy; c->y2 = wy + nhy; aff = FALSE;
        } else {                                                   // точки: масштаб относительно противоположного маркера
            float ax = f.cx - gx * f.hx, ay = f.cy - gy * f.hy, sx = 1, sy = 1;
            if (gx) { sx = (mx - ax) / (2 * gx * f.hx); if (sx > -0.02f && sx < 0.02f) sx = sx < 0 ? -0.02f : 0.02f; }
            if (gy) { sy = (my - ay) / (2 * gy * f.hy); if (sy > -0.02f && sy < 0.02f) sy = sy < 0 ? -0.02f : 0.02f; }
            a = sx; d = sy; e = ax * (1 - sx); ff = ay * (1 - sy);
        }
    }
    if (aff) ApplyAff(c, o, a, b, cc, d, e, ff);
    if (mx != xmx || my != xmy) xchg = TRUE;
    Rebuild(FALSE); Present();
}
// Распознавание: штрих пера, на конце которого задержали мышь, превращается в линию / прямоугольник / овал.
static void Recognize(Shp *s) {
    int n = s->n; if (n < 8) return;
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    for (int i = 0; i < n; i++) {
        float px = s->pts[i].X, py = s->pts[i].Y;
        if (px < x0) x0 = px; if (px > x1) x1 = px; if (py < y0) y0 = py; if (py > y1) y1 = py;
    }
    float w = x1 - x0, h = y1 - y0, ax = s->pts[0].X, ay = s->pts[0].Y, bx = s->pts[n - 1].X, by = s->pts[n - 1].Y;
    float de = Sqrt((bx - ax) * (bx - ax) + (by - ay) * (by - ay)), big = w > h ? w : h;
    if (de > 25) {
        float dev = 0;
        for (int i = 0; i < n; i++) { float d = SegD(s->pts[i].X, s->pts[i].Y, ax, ay, bx, by); if (d > dev) dev = d; }
        if (dev < 8 + 0.06f * de) {
            s->t = T_LINE; s->x1 = ax; s->y1 = ay; s->x2 = bx; s->y2 = by; Free(s->pts); s->pts = NULL; s->n = s->cap = 0; return;
        }
    }
    if (w < 20 || h < 20 || de > 0.35f * big) return;                 // незамкнутая линия - оставляем пером
    float a = w / 2, b = h / 2, cx = x0 + a, cy = y0 + b, ee = 0, er = 0;
    for (int i = 0; i < n; i++) {
        float px = s->pts[i].X, py = s->pts[i].Y, nx = (px - cx) / a, ny = (py - cy) / b, r = Sqrt(nx * nx + ny * ny);
        ee += r > 1 ? r - 1 : 1 - r;
        float d = px - x0; if (x1 - px < d) d = x1 - px; if (py - y0 < d) d = py - y0; if (y1 - py < d) d = y1 - py;
        er += d;
    }
    ee = ee / n * (a + b) / 2; er = er / n;
    if ((ee < er ? ee : er) > 0.14f * big) return;
    s->t = ee < er ? T_ELL : T_RECT; s->x1 = x0; s->y1 = y0; s->x2 = x1; s->y2 = y1;
    Free(s->pts); s->pts = NULL; s->n = s->cap = 0;
}

/* --- результат --- */
static void Close(void) { if (hw) DestroyWindow(hw); }
static void PrepExport(void) {
    CommitText();
    if (g_dLive) { ShowWindow(hw, SW_HIDE); Sleep(150); Capture(); }     // живой режим: заново снять настоящий экран
    Rebuild(TRUE);
}
static void DoCopy(void) {
    PrepExport();
    int cx = 0, cy = 0, cw = W, ch = H; CropRect(&cx, &cy, &cw, &ch);
    SIZE_T bytes = (SIZE_T)cw * ch * 4;
    HGLOBAL hg = GlobalAlloc(GMEM_MOVEABLE, sizeof(BITMAPINFOHEADER) + bytes);
    BOOL ok = FALSE;
    if (hg) {
        BYTE *p = (BYTE *)GlobalLock(hg);
        BITMAPINFOHEADER *bh = (BITMAPINFOHEADER *)p; memset(bh, 0, sizeof *bh);
        bh->biSize = sizeof *bh; bh->biWidth = cw; bh->biHeight = ch; bh->biPlanes = 1; bh->biBitCount = 32; bh->biSizeImage = (DWORD)bytes;
        BYTE *d = p + sizeof *bh;
        for (int y = 0; y < ch; y++) memcpy(d + (size_t)y * cw * 4, base.bits + (size_t)(cy + ch - 1 - y) * W + cx, (size_t)cw * 4);
        GlobalUnlock(hg);
        ok = ClipSet(CF_DIB, hg);
    }
    Close();
    Toast(ok ? Tr(L_D_COPIED) : Tr(L_D_COPYFAIL));
}
static void DoSave(void) {
    PrepExport();
    wchar_t dir[MAX_PATH], path[MAX_PATH + 48], nm[48];
    if (g_dSaveDir[0]) lstrcpynW(dir, g_dSaveDir, MAX_PATH); else { lstrcpynW(dir, g_dir, MAX_PATH); Cat(dir, MAX_PATH, L"\\shots"); }
    CreateDirectoryW(dir, NULL);
    SYSTEMTIME st; GetLocalTime(&st);
    wsprintfW(nm, L"Screen_%04d-%02d-%02d_%02d-%02d-%02d.png", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    lstrcpynW(path, dir, MAX_PATH); Cat(path, MAX_PATH + 48, L"\\"); Cat(path, MAX_PATH + 48, nm);
    int cx = 0, cy = 0, cw = W, ch = H; CropRect(&cx, &cy, &cw, &ch);
    Status s;
    if (cw != W || ch != H) {
        GpBitmap *cl = NULL; s = GdipCloneBitmapAreaI(cx, cy, cw, ch, PixelFormat32bppPARGB, base.bmp, &cl);
        if (s == Ok) { s = GdipSaveImageToFile((GpImage *)cl, path, &kPng, NULL); GdipDisposeImage((GpImage *)cl); }
    } else s = GdipSaveImageToFile((GpImage *)base.bmp, path, &kPng, NULL);
    Close();
    wchar_t msg[160]; wsprintfW(msg, Tr(L_D_SAVED), nm);
    Toast(s == Ok ? msg : Tr(L_D_SAVEFAIL));
}
static void XSwap(Shp *r) { Shp *t = shp[r->ref]; shp[r->ref] = r->alt; r->alt = t; }   // S_XF: поменять фигуру в слоте и копию в записи
static void Undo(void) {
    if (typing) { typing = FALSE; FreeShp(act); act = NULL; }
    else if (shN > 0) { shN--; if (shp[shN]->t == S_XF) XSwap(shp[shN]); }
    xsel = -1; Rebuild(FALSE); Present();
}
static void Redo(void) {
    CommitText();
    if (shN < shTot) { if (shp[shN]->t == S_XF) XSwap(shp[shN]); shN++; }
    xsel = -1; Rebuild(FALSE); Present();
}
static BOOL CALLBACK MonEnum(HMONITOR, HDC, LPRECT r, LPARAM l) {
    RECT *a = (RECT *)l; for (int i = 0; i < 8; i++) if (a[i].right == a[i].left) { a[i] = *r; break; }
    return TRUE;
}
// Следующий монитор: снимок заново, рисунки очищаются (координаты старого экрана).
static void NextMonitor(int dir) {
    RECT m[8]; memset(m, 0, sizeof m); EnumDisplayMonitors(NULL, NULL, MonEnum, (LPARAM)m);
    int n = 0, cur = 0; while (n < 8 && m[n].right != m[n].left) { if (m[n].left == OX && m[n].top == OY) cur = n; n++; }
    if (n < 2) return;
    CommitText();
    RECT nr = m[(cur + n + dir) % n];
    ShowWindow(hw, SW_HIDE); Sleep(150);
    FreeShp(act); act = NULL; xsel = -1;
    for (int i = 0; i < shTot; i++) FreeShp(shp[i]);
    shN = shTot = 0;
    SurfFree(&bg); SurfFree(&base); SurfFree(&back);
    OX = nr.left; OY = nr.top; W = nr.right - nr.left; H = nr.bottom - nr.top;
    if (!SurfNew(&bg) || !SurfNew(&base) || !SurfNew(&back)) { Close(); return; }
    Capture();
    SetWindowPos(hw, HWND_TOPMOST, OX, OY, W, H, SWP_NOACTIVATE);
    sc = GetDpiForWindow(hw) / 96.0f;
    tbX = 0; tbY = 0; TbLayout(); tbX = (W - tbW) / 2; tbY = 16 * sc; TbLayout();
    Rebuild(FALSE); Present();
    ShowWindow(hw, SW_SHOW); ForceFg(hw);
}
static void ToggleLive(void) {
    CommitText();
    if (g_dLive) {                                         // живой -> статика: снять экран без оверлея
        ShowWindow(hw, SW_HIDE); Sleep(150); g_dLive = FALSE; Capture();
        ShowWindow(hw, SW_SHOW); ForceFg(hw);
    } else g_dLive = TRUE;
    Rebuild(FALSE); Present();
}
static void TbClick(int hit) {
    CommitText();
    if (hit < NTOOL) tool = hit;
    else if (hit == B_UNDO) { Undo(); return; }
    else if (hit == B_REDO) { Redo(); return; }
    else if (hit == B_MODE) { ToggleLive(); return; }
    else if (hit == B_MON) { NextMonitor((GetKeyState(VK_SHIFT) & 0x8000) ? -1 : 1); return; }
    else if (hit == B_COPY) { DoCopy(); return; }
    else if (hit == B_SAVE) { DoSave(); return; }
    else if (hit == B_CLOSE) { Close(); return; }
    else if (hit == B_HALO) halo = !halo;
    else if (hit < B_WID) g_dCol = hit - B_COL;
    else g_dWid = hit - B_WID;
    Present();
}

/* --- ввод --- */
static DWORD lastMove;
static void OnDown(int x, int y) {
    int hit = HitTb(x, y); hov = -1;
    if (hit == 99) { tbDrag = TRUE; tbDX = x - tbX; tbDY = y - tbY; SetCapture(hw); return; }
    if (hit >= 0) { TbClick(hit); return; }
    CommitText();
    if (GetKeyState(VK_CONTROL) & 0x8000) {                      // Ctrl: двигать / менять размер / поворачивать готовую фигуру
        XSync(x, y); if (xsel < 0) return;
        int hi = 0; xmode = XHandle(x, y, &hi); xh = hi;
        if (xmode == XM_NONE) { if (!XInside(x, y, xsel) && TopAt(x, y) != xsel) return; xmode = XM_MOVE; }
        xo = CloneShp(shp[xsel]); FrameOf(xo, &xf0); xmx = (float)x; xmy = (float)y; xchg = FALSE; xdrag = TRUE; SetCapture(hw); return;
    }
    if (tool == T_ERASE) { drag = TRUE; SetCapture(hw); EraseAt(x, y); return; }
    if (tool == T_NUM) { Shp *s = NewShp(T_NUM); s->x1 = (float)x; s->y1 = (float)y; s->num = nextNum; AddShp(s); Rebuild(FALSE); Present(); return; }
    Shp *s = NewShp(tool); s->x1 = s->x2 = (float)x; s->y1 = s->y2 = (float)y;
    if (tool == T_PEN || tool == T_MARK) AddPt(s, x, y);
    lastMove = GetTickCount();
    act = s;
    if (tool == T_TEXT) { typing = TRUE; s->y1 = y - TxtPx(s->w) / 2; }
    else { drag = TRUE; SetCapture(hw); }
    Present();
}
static void OnMove(int x, int y) {
    if (tbDrag) {
        tbX = x - tbDX; tbY = y - tbDY;
        if (tbX < 0) tbX = 0; if (tbY < 0) tbY = 0; if (tbX > W - tbW) tbX = W - tbW; if (tbY > H - tbH) tbY = H - tbH;
        TbLayout(); Present(); return;
    }
    if (xdrag) { XApply(x, y); return; }
    if (!drag) {
        XSync(x, y);
        int hit = HitTb(x, y); if (hit < 0 || hit >= NIT) hit = -1;
        if (hit != hov) { hov = hit; hovTick = GetTickCount(); Present(); }
        else if (halo) Present();
        return;
    }
    if (tool == T_ERASE) { EraseAt(x, y); return; }
    if (!act) return;
    BOOL shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
    if (act->t == T_PEN || act->t == T_MARK) {
        if (shift) act->n = 1;                                   // Shift: прямая линия от начала штриха
        PointF *l = &act->pts[act->n - 1]; float dx = x - l->X, dy = y - l->Y;
        if (dx * dx + dy * dy < 4) return;
        AddPt(act, x, y); lastMove = GetTickCount();
    } else {
        float dx = x - act->x1, dy = y - act->y1, ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;
        if (shift && (act->t == T_RECT || act->t == T_ELL)) { float m = ax > ay ? ax : ay; dx = dx < 0 ? -m : m; dy = dy < 0 ? -m : m; }   // квадрат / круг
        else if (shift && (act->t == T_LINE || act->t == T_ARROW)) {                                                                   // углы кратны 45°
            if (ay < ax * 0.414f) dy = 0; else if (ax < ay * 0.414f) dx = 0; else { float m = (ax + ay) / 2; dx = dx < 0 ? -m : m; dy = dy < 0 ? -m : m; }
        }
        act->x2 = act->x1 + dx; act->y2 = act->y1 + dy;
    }
    Present();
}
static void OnUp(void) {
    if (tbDrag) { tbDrag = FALSE; ReleaseCapture(); return; }
    if (xdrag) {
        xdrag = FALSE; ReleaseCapture();
        if (xchg) { Shp *r = (Shp *)Alloc(sizeof(Shp)); r->t = S_XF; r->ref = xsel; r->alt = xo; AddShp(r); }   // запись хранит исходную копию
        else FreeShp(xo);
        xo = NULL; Rebuild(FALSE); XSyncCur(); Present(); return;
    }
    if (!drag) return;
    drag = FALSE; ReleaseCapture();
    if (act) {
        float dx = act->x2 - act->x1, dy = act->y2 - act->y1;
        BOOL tiny = (dx < 3 && dx > -3 && dy < 3 && dy > -3) && act->t != T_PEN && act->t != T_MARK;
        BOOL crop = !tiny && act->t == T_CROP;
        if (tiny) FreeShp(act); else AddShp(act);
        act = NULL; Rebuild(FALSE);
        if (crop) { DoCopy(); return; }                          // область выбрана - сразу в буфер, без Ctrl+C
    }
    Present();
}
static void OnKey(WPARAM k) {
    BOOL ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0, shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
    if (k == VK_ESCAPE) { if (typing) Undo(); else Close(); return; }
    if (k == VK_RETURN) {
        if (typing) { if (shift) { int n = lstrlenW(act->txt); if (n < 510) { act->txt[n] = L'\n'; Present(); } } else CommitText(); }
        else DoCopy();
        return;
    }
    if (ctrl) {
        if (k == 'C') DoCopy(); else if (k == 'S') DoSave();
        else if (k == 'Z') { if (shift) Redo(); else Undo(); }
        else if (k == 'Y') Redo();
        return;
    }
    if (typing) return;
    if (k == 'D') { NextMonitor(shift ? -1 : 1); return; }
    static const char keys[] = "PMALROTNBESCZ";
    for (int i = 0; i < NTOOL; i++) if (k == (WPARAM)keys[i]) { tool = i; Present(); return; }
    if (k == 'H') { halo = !halo; Present(); }
    else if (k >= '1' && k <= '3') { g_dWid = (int)k - '1'; Present(); }
    else if (k == VK_TAB) ToggleLive();
}
static LRESULT CALLBACK Proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_ERASEBKGND: return 1;
    case WM_SETCURSOR: {
        POINT p; GetCursorPos(&p); ScreenToClient(h, &p);
        LPCWSTR cu = IDC_CROSS; int hi = 0;
        if (HitTb(p.x, p.y) >= 0) cu = IDC_ARROW;
        else if (xdrag || xsel >= 0) {
            int m = xdrag ? xmode : XHandle(p.x, p.y, &hi); if (xdrag) hi = xh;
            cu = m == XM_ROT ? IDC_HAND : m == XM_SCALE ? ((hi & 1) ? (hi == 1 || hi == 5 ? IDC_SIZENS : IDC_SIZEWE) : (hi == 0 || hi == 4 ? IDC_SIZENWSE : IDC_SIZENESW)) : IDC_SIZEALL;
        }
        else if (GetKeyState(VK_CONTROL) & 0x8000) cu = IDC_ARROW;
        else if (tool == T_TEXT) cu = IDC_IBEAM;
        SetCursor(LoadCursorW(NULL, cu));
        return TRUE;
    }
    case WM_TIMER: {
        if (!drag && !xdrag && !tbDrag) XSyncCur();
        if (drag && act && act->t == T_PEN && act->n >= 8 && GetTickCount() - lastMove >= 500) { Recognize(act); if (act->t != T_PEN) Present(); }
        BOOL v = TipVisible(); if (v != tipOn) { tipOn = v; Present(); } return 0; }
    case WM_LBUTTONDOWN: OnDown((short)LOWORD(l), (short)HIWORD(l)); return 0;
    case WM_MOUSEMOVE: OnMove((short)LOWORD(l), (short)HIWORD(l)); return 0;
    case WM_LBUTTONUP: OnUp(); return 0;
    case WM_KEYDOWN: if (w == VK_CONTROL) XSyncCur(); else OnKey(w); return 0;
    case WM_KEYUP: if (w == VK_CONTROL) XSyncCur(); return 0;
    case WM_CHAR:
        if (typing && act) {
            int n = lstrlenW(act->txt);
            if (w == 8) { if (n) act->txt[n - 1] = 0; Present(); }
            else if (w >= 32 && n < 510) { act->txt[n] = (wchar_t)w; Present(); }
        }
        return 0;
    case WM_DESTROY: {
        wchar_t t[8];
        IniSet(L"Draw", L"Mode", g_dLive ? L"live" : L"static");
        wsprintfW(t, L"%d", g_dCol); IniSet(L"Draw", L"Color", t);
        wsprintfW(t, L"%d", g_dWid); IniSet(L"Draw", L"Width", t);
        FreeShp(act); act = NULL;
        for (int i = 0; i < shTot; i++) FreeShp(shp[i]);
        Free(shp); shp = NULL; shN = shTot = shCap = 0;
        SurfFree(&bg); SurfFree(&base); SurfFree(&back);
        GdiplusShutdown(gdiTok);
        KillTimer(h, 1); FreeShp(xo); xo = NULL; xsel = -1; typing = drag = tbDrag = xdrag = tipOn = FALSE; hov = -1; hw = NULL;
        return 0;
    }
    }
    return DefWindowProcW(h, m, w, l);
}
static void Open(void) {
    if (hw) { DestroyWindow(hw); return; }
    POINT pt; GetCursorPos(&pt);
    MONITORINFO mi; mi.cbSize = sizeof mi;
    GetMonitorInfoW(MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST), &mi);
    OX = mi.rcMonitor.left; OY = mi.rcMonitor.top; W = mi.rcMonitor.right - OX; H = mi.rcMonitor.bottom - OY;
    GdiplusStartupInput in;
    if (GdiplusStartup(&gdiTok, &in, NULL) != Ok) { Toast(Tr(L_D_GDIFAIL)); return; }
    if (!SurfNew(&bg) || !SurfNew(&base) || !SurfNew(&back)) {
        SurfFree(&bg); SurfFree(&base); SurfFree(&back); GdiplusShutdown(gdiTok); Toast(Tr(L_D_MEMFAIL)); return;
    }
    Capture();
    RegClass(L"DKDraw", Proc, 0);
    hw = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"DKDraw", L"", WS_POPUP, OX, OY, W, H, NULL, NULL, g_inst, NULL);
    if (!hw) { SurfFree(&bg); SurfFree(&base); SurfFree(&back); GdiplusShutdown(gdiTok); return; }
    sc = GetDpiForWindow(hw) / 96.0f;
    tool = T_PEN; tbX = 0; tbY = 0; TbLayout();
    tbX = (W - tbW) / 2; tbY = 16 * sc; TbLayout();
    hov = -1; tipOn = FALSE; SetTimer(hw, 1, 150, NULL);
    Rebuild(FALSE); Present();
    ShowWindow(hw, SW_SHOW); ForceFg(hw); SetFocus(hw);
}
}   // namespace DrawNs
static void DrawOpen(void) { DrawNs::Open(); }

/* ---------- пипетка: снимок виртуального экрана на весь экран + круглая лупа 4x (11x11 пикселей) у курсора ---------- */
namespace PickNs {
enum { SRC = 13, ZOOM = 4, LD = SRC * ZOOM, LABW = 96, LABH = 24 };   // круг 52 px (~50), 13x13 пикселей источника, центр - курсор
static HWND hw; static HDC mdc; static HBITMAP hb, hbOld; static DWORD *bits; static HFONT font;
static int VX, VY, VW, VH; static RECT prev; static BOOL havePrev;

static void Close(void) { if (hw) DestroyWindow(hw); }
static void Cur(POINT *c) {
    GetCursorPos(c); c->x -= VX; c->y -= VY;
    if (c->x < 0) c->x = 0; if (c->y < 0) c->y = 0; if (c->x >= VW) c->x = VW - 1; if (c->y >= VH) c->y = VH - 1;
}
static void Update(void) {
    POINT c; Cur(&c);
    HDC dc = GetDC(hw);
    if (havePrev) BitBlt(dc, prev.left, prev.top, prev.right - prev.left, prev.bottom - prev.top, mdc, prev.left, prev.top, SRCCOPY);
    int tw = LABW, lx = c.x - LD / 2, ly = c.y - LD / 2, bx = c.x - tw / 2;
    int ty = ly + LD + 4;                                   // плашка под кругом, а у нижнего края - над ним
    if (ty + LABH > VH) ty = ly - 4 - LABH;
    if (bx < 0) bx = 0; if (bx + tw > VW) bx = VW - tw;
    HRGN rg = CreateEllipticRgn(lx, ly, lx + LD + 1, ly + LD + 1);
    SelectClipRgn(dc, rg);
    SetStretchBltMode(dc, COLORONCOLOR);
    StretchBlt(dc, lx, ly, LD, LD, mdc, c.x - SRC / 2, c.y - SRC / 2, SRC, SRC, SRCCOPY);
    SelectClipRgn(dc, NULL); DeleteObject(rg);
    HPEN pw = CreatePen(PS_SOLID, 1, RGB(255, 255, 255)), pk = CreatePen(PS_SOLID, 1, RGB(0, 0, 0));
    HGDIOBJ ob = SelectObject(dc, GetStockObject(NULL_BRUSH)), op = SelectObject(dc, pw);
    Ellipse(dc, lx, ly, lx + LD, ly + LD);                  // тонкая обводка 1 px
    int cx = lx + (SRC / 2) * ZOOM, cy = ly + (SRC / 2) * ZOOM;       // клетка под курсором
    SelectObject(dc, pk); Rectangle(dc, cx - 1, cy - 1, cx + ZOOM + 1, cy + ZOOM + 1);
    SelectObject(dc, pw); Rectangle(dc, cx, cy, cx + ZOOM, cy + ZOOM);
    DWORD v = bits[(size_t)c.y * VW + c.x] & 0xFFFFFF;
    COLORREF col = RGB((v >> 16) & 255, (v >> 8) & 255, v & 255);
    HBRUSH bl = CreateSolidBrush(RGB(32, 33, 36)), bs = CreateSolidBrush(col);
    SelectObject(dc, pk); SelectObject(dc, bl); RoundRect(dc, bx, ty, bx + tw, ty + LABH, 8, 8);
    SelectObject(dc, pw); SelectObject(dc, bs); Rectangle(dc, bx + 6, ty + 5, bx + 20, ty + LABH - 5);
    wchar_t t[16]; wsprintfW(t, L"#%06X", v);
    RECT tr = {bx + 26, ty, bx + tw - 4, ty + LABH};
    SetBkMode(dc, TRANSPARENT); SetTextColor(dc, RGB(255, 255, 255));
    HGDIOBJ of = SelectObject(dc, font);
    DrawTextW(dc, t, -1, &tr, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
    SelectObject(dc, of); SelectObject(dc, op); SelectObject(dc, ob);
    DeleteObject(pw); DeleteObject(pk); DeleteObject(bl); DeleteObject(bs);
    ReleaseDC(hw, dc);
    prev.left = (lx < bx ? lx : bx) - 3; prev.right = (lx + LD > bx + tw ? lx + LD : bx + tw) + 3;
    prev.top = (ty < ly ? ty : ly) - 3; prev.bottom = (ty + LABH > ly + LD ? ty + LABH : ly + LD) + 3; havePrev = TRUE;
}
static void Pick(void) {
    POINT c; Cur(&c);
    DWORD v = bits[(size_t)c.y * VW + c.x] & 0xFFFFFF;
    wchar_t t[16]; wsprintfW(t, L"#%06X", v);
    HGLOBAL hg = GlobalAlloc(GMEM_MOVEABLE, sizeof t);
    BOOL ok = FALSE;
    if (hg) {
        memcpy(GlobalLock(hg), t, sizeof t); GlobalUnlock(hg);
        ok = ClipSet(CF_UNICODETEXT, hg);
    }
    Close();
    if (ok) { wchar_t m[80]; wsprintfW(m, Tr(L_PK_COPIED), t); Toast(m); }
}
static LRESULT CALLBACK Proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps);
        BitBlt(dc, 0, 0, VW, VH, mdc, 0, 0, SRCCOPY);
        EndPaint(h, &ps); havePrev = FALSE; Update(); return 0;
    }
    case WM_SETCURSOR: SetCursor(NULL); return TRUE;           // курсор скрыт: его место занимает центр лупы
    case WM_MOUSEMOVE: Update(); return 0;
    case WM_LBUTTONDOWN: Pick(); return 0;
    case WM_MBUTTONDOWN: Close(); return 0;                                             // закрыть - средняя кнопка (правая - меню/настройки)
    case WM_KEYDOWN: {
        if (w == VK_ESCAPE) { Close(); return 0; }
        if (w == VK_RETURN) { Pick(); return 0; }
        int dx = w == VK_LEFT ? -1 : w == VK_RIGHT ? 1 : 0, dy = w == VK_UP ? -1 : w == VK_DOWN ? 1 : 0;
        if (dx || dy) { POINT p; GetCursorPos(&p); SetCursorPos(p.x + dx, p.y + dy); Update(); }
        return 0;
    }
    case WM_DESTROY:
        if (mdc) { SelectObject(mdc, hbOld); DeleteDC(mdc); mdc = NULL; }
        if (hb) { DeleteObject(hb); hb = NULL; }
        if (font) { DeleteObject(font); font = NULL; }
        InterlockedExchange(&g_pickActive, 0); hw = NULL; return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
static void Open(void) {
    if (hw) { DestroyWindow(hw); return; }
    VX = GetSystemMetrics(SM_XVIRTUALSCREEN); VY = GetSystemMetrics(SM_YVIRTUALSCREEN);
    VW = GetSystemMetrics(SM_CXVIRTUALSCREEN); VH = GetSystemMetrics(SM_CYVIRTUALSCREEN);
    BITMAPINFO bi; memset(&bi, 0, sizeof bi);
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER); bi.bmiHeader.biWidth = VW; bi.bmiHeader.biHeight = -VH;
    bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
    hb = CreateDIBSection(NULL, &bi, DIB_RGB_COLORS, (void **)&bits, NULL, 0);
    if (!hb) return;
    mdc = CreateCompatibleDC(NULL); hbOld = (HBITMAP)SelectObject(mdc, hb);
    HDC sdc = GetDC(NULL); BitBlt(mdc, 0, 0, VW, VH, sdc, VX, VY, SRCCOPY | CAPTUREBLT); ReleaseDC(NULL, sdc);
    font = CreateFontW(-MulDiv(10, GetDpiForSystem(), 72), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    RegClass(L"DKPick", Proc, 0);
    hw = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"DKPick", L"", WS_POPUP, VX, VY, VW, VH, NULL, NULL, g_inst, NULL);
    if (!hw) { SelectObject(mdc, hbOld); DeleteDC(mdc); mdc = NULL; DeleteObject(hb); hb = NULL; DeleteObject(font); font = NULL; return; }
    havePrev = FALSE;
    ShowWindow(hw, SW_SHOW); ForceFg(hw); SetFocus(hw);
    InterlockedExchange(&g_pickActive, 1);
}
}   // namespace PickNs
static void PickerOpen(void) { PickNs::Open(); }

/* ---------- запись экрана: монитор -> H.264 mp4 (Media Foundation), кнопка-кружок скрыта из кадра ---------- */
static void OvCfgSave(OvCfg *c) { wchar_t v[48]; wsprintfW(v, L"%d,%d,%d,%d", c->mode, c->x, c->y, c->sc); IniSet(L"Overlay", c->stem, v); }
static void BtnGlyph(HDC dc, int S, int kind) {                                     // значок на кнопке записи: 0 видеокамера, 1 курсор мыши, 2 звук (динамик)
    int g = S * 34 / 100, cx = S / 2, cy = S / 2;
    HBRUSH wb = CreateSolidBrush(RGB(255, 255, 255)), rb = CreateSolidBrush(RGB(255, 59, 48));
    HPEN wp = CreatePen(PS_SOLID, S / 24 + 1, RGB(255, 255, 255));
    HGDIOBJ op = SelectObject(dc, GetStockObject(NULL_PEN)), ob = SelectObject(dc, wb);
    if (kind == 0) {
        int x0 = cx - g / 2;
        RoundRect(dc, x0, cy - g * 30 / 100, x0 + g * 66 / 100, cy + g * 30 / 100 + 1, g / 6, g / 6);
        POINT pt[3] = {{x0 + g * 72 / 100, cy}, {cx + g / 2, cy - g * 26 / 100}, {cx + g / 2, cy + g * 26 / 100}};
        Polygon(dc, pt, 3);
    } else if (kind == 1) {                                                           // курсор мыши (стрелка)
        static const POINT a[7] = {{0, 0}, {0, 16}, {4, 12}, {7, 19}, {9, 18}, {6, 11}, {11, 11}};
        POINT pt[7]; for (int i = 0; i < 7; i++) { pt[i].x = cx - g * 29 / 100 + a[i].x * g / 19; pt[i].y = cy - g / 2 + a[i].y * g / 19; }
        Polygon(dc, pt, 7);
    } else {                                                                          // динамик
        int ox = cx + g / 10;
        RoundRect(dc, ox - g * 60 / 100, cy - g * 20 / 100, ox - g * 30 / 100, cy + g * 20 / 100 + 1, g * 10 / 100, g * 10 / 100);
        POINT pt[4] = {{ox - g * 18 / 100, cy - g * 20 / 100}, {ox + g * 20 / 100, cy - g * 50 / 100}, {ox + g * 20 / 100, cy + g * 50 / 100}, {ox - g * 18 / 100, cy + g * 20 / 100}};
        Polygon(dc, pt, 4);
    }
    SelectObject(dc, op); SelectObject(dc, ob); DeleteObject(wb); DeleteObject(rb); DeleteObject(wp);
}
namespace RecNs {
using namespace Gdiplus;
using namespace Gdiplus::DllExports;
static HWND hw; static HANDLE th, ev; static volatile LONG stopF, okF; static BOOL recording, moved;
static RECT cr; static wchar_t path[MAX_PATH], fname[64]; static int fps; static POINT dn, wp; static BOOL areaOn; static RECT area; static HWND selw; static POINT selA; static RECT selR; static BOOL selHas; static RECT selMon;

static void Dir(wchar_t *d) {
    if (g_rDir[0]) { lstrcpynW(d, g_rDir, MAX_PATH); return; }
    if (SHGetFolderPathW(NULL, 0x000e, NULL, 0, d) != S_OK) { lstrcpynW(d, g_dir, MAX_PATH); Cat(d, MAX_PATH, L"\\videos"); }   // CSIDL_MYVIDEO
}
/* --- оверлей ввода: пресеты input-overlay (json + png-атлас) --- */
static BOOL KeyOn(int c) { return g_ioKey[c] || GetTickCount() - g_ioHit[c] < 70; }
static BOOL MouseOn(int c) { return g_ioMouse[c] || GetTickCount() - g_ioMHit[c] < 70; }
struct OvPre { wchar_t grp[48], stem[64], json[MAX_PATH], png[MAX_PATH]; BOOL cam; };       // cam: пресет веб-камеры (json с ключом dkeys_camera, без png)
struct OvEl { int t, code, px, py, mx, my, mw, mh; };
struct OvCam {                                                       // параметры пресета камеры (plan_cam_overlay.md, раздел 2); размеры в px при масштабе 100%
    wchar_t dev[80], mask[64];                                       // dev: имя камеры (пусто - из [Camera] / первая); mask: имя svg/png рядом с пресетом
    int w, h, rotate, mirror;                                        // rotate: 0/90/180/270
    int crop[4], cropPct[4];                                         // top,right,bottom,left; cropPct: значение в % кадра, иначе px исходного кадра
    int bri, con, sat, gam;                                          // adjust
    int chKey, chTol, chSoft;                                        // chroma: ключ 0xRRGGBB, -1 - выкл
    int fit, shape, radius;                                          // fit: 0 cover, 1 contain; shape: 0 rect, 1 round, 2 circle
    int bw, bcol, bop;                                               // border: толщина, цвет 0xRRGGBB, непрозрачность %
    int shSize, shOp, shX, shY;                                      // shadow
    int opacity, angle, fps, resW, resH;                             // resolution ШxВ (0 - авто)
    int shx, shy;                                                    // shift -100..100 %: сдвиг картинки (±100 - до края кадра)
    int zoom;                                                        // 100..1000 %: приближение к центру (после crop)
    int src;                                                         // источник кадров CamSrcNs (номер, 0 - нет); берётся в OvLoad, отпускается в OvFree
};
struct Ov { OvPre *pr; OvCfg *c; int cw, ch, n; OvEl *el; GpImage *img; OvCam *cam; };
#define NOVL 6                                                       // сколько оверлеев одновременно
static OvPre pre[24]; static int npre;

static const char *JFind(const char *s, const char *e, const char *key) {      // значение по ключу "key": -> указатель после ':'
    int kl = lstrlenA(key);
    for (const char *p = s; p + kl + 2 < e; p++) {
        if (*p != '"' || p[kl + 1] != '"' || memcmp(p + 1, key, kl)) continue;
        const char *q = p + kl + 2; while (q < e && (*q == ' ' || *q == '\t' || *q == '\r' || *q == '\n')) q++;
        if (q < e && *q == ':') { q++; while (q < e && (*q == ' ' || *q == '\t' || *q == '\r' || *q == '\n')) q++; return q; }
    }
    return NULL;
}
static int JInt(const char *&q, const char *e) {                              // число (в кавычках тоже), дробная часть отбрасывается
    while (q < e && !((*q >= '0' && *q <= '9') || *q == '-')) q++;
    int neg = 0, v = 0; if (q < e && *q == '-') { neg = 1; q++; }
    while (q < e && *q >= '0' && *q <= '9') v = v * 10 + (*q++ - '0');
    if (q < e && *q == '.') { q++; while (q < e && *q >= '0' && *q <= '9') q++; }
    return neg ? -v : v;
}
static const char *JTop(const char *s, const char *e, const char *key) {     // как JFind, но только ключи верхнего уровня (вложенные {...} и [...] пропускаются, строки учитываются)
    int kl = lstrlenA(key), dp = 0;
    for (const char *p = s; p < e; p++) {
        if (*p == '{' || *p == '[') dp++;
        else if (*p == '}' || *p == ']') dp--;
        else if (*p == '"') {
            const char *b = ++p; while (p < e && *p != '"') { if (*p == '\\') p++; p++; }
            if (dp == 1 && p - b == kl && !memcmp(b, key, kl)) {
                const char *q = p + 1; while (q < e && (*q == ' ' || *q == '\t' || *q == '\r' || *q == '\n')) q++;
                if (q < e && *q == ':') { q++; while (q < e && (*q == ' ' || *q == '\t' || *q == '\r' || *q == '\n')) q++; return q; }
            }
        }
    }
    return NULL;
}
static int JClamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static const char *JObj(const char *s, const char *e, const char *key, const char **oe) {   // вложенный объект "key": {...} -> внутренность (без вложенности), иначе NULL
    const char *q = JTop(s, e, key); if (!q || q >= e || *q != '{') return NULL;
    const char *d = q; while (d < e && *d != '}') d++;
    *oe = d; return q + 1;
}
static BOOL JStr(const char *s, const char *e, const char *key, wchar_t *out, int n) {   // строка (UTF-8, без экранирования) -> out
    const char *q = JTop(s, e, key); out[0] = 0;
    if (!q || q >= e || *q != '"') return FALSE;
    const char *d = ++q; while (d < e && *d != '"') d++;
    int l = MultiByteToWideChar(CP_UTF8, 0, q, (int)(d - q), out, n - 1); out[l > 0 ? l : 0] = 0; return TRUE;
}
static int JBool(const char *s, const char *e, const char *key, int def) {
    const char *q = JTop(s, e, key); if (!q || q >= e) return def;
    if (e - q >= 4 && !memcmp(q, "true", 4)) return 1;
    if (e - q >= 5 && !memcmp(q, "false", 5)) return 0;
    if (*q == '1') return 1; if (*q == '0') return 0; return def;
}
static int JCol(const char *s, const char *e, const char *key, int def) {         // RRGGBB с # или без; пусто / не цвет -> def
    const char *q = JFind(s, e, key); if (!q || q >= e || *q != '"') return def;
    q++; if (q < e && *q == '#') q++;
    int v = 0, n = 0;
    for (; q < e && n < 6; q++, n++) { int d = *q >= '0' && *q <= '9' ? *q - '0' : *q >= 'a' && *q <= 'f' ? *q - 'a' + 10 : *q >= 'A' && *q <= 'F' ? *q - 'A' + 10 : -1; if (d < 0) break; v = v * 16 + d; }
    return n == 6 ? v : def;
}
static void JCrop(const char *b, const char *d, const char *key, int *v, int *pct) {   // число (px) или "N%"
    *v = 0; *pct = 0; const char *q = JFind(b, d, key); if (!q || q >= d) return;
    *v = JClamp(JInt(q, d), 0, 100000);
    if (q < d && *q == '%') { *pct = 1; if (*v > 100) *v = 100; }
}
static void CamParse(const char *s, const char *e, OvCam *c) {
    const char *q, *b, *d;
    c->w = 320; c->h = 240; c->gam = 100; c->chKey = -1; c->chTol = 30; c->chSoft = 10; c->bcol = 0xFFFFFF; c->bop = 100; c->shOp = 40; c->opacity = 100; c->zoom = 100;
    JStr(s, e, "dkeys_camera", c->dev, 80); JStr(s, e, "mask", c->mask, 64);
    if ((q = JTop(s, e, "width"))) c->w = JClamp(JInt(q, e), 16, 4000);
    if ((q = JTop(s, e, "height"))) c->h = JClamp(JInt(q, e), 16, 4000);
    if ((q = JTop(s, e, "rotate"))) { int r = ((JInt(q, e) % 360) + 360) % 360; c->rotate = r == 90 || r == 180 || r == 270 ? r : 0; }
    c->mirror = JBool(s, e, "mirror", 0);
    if ((q = JTop(s, e, "zoom"))) c->zoom = JClamp(JInt(q, e), 100, 1000);
    if ((b = JObj(s, e, "shift", &d))) {
        if ((q = JFind(b, d, "x"))) c->shx = JClamp(JInt(q, d), -100, 100);
        if ((q = JFind(b, d, "y"))) c->shy = JClamp(JInt(q, d), -100, 100);
    }
    if ((b = JObj(s, e, "crop", &d))) { JCrop(b, d, "top", &c->crop[0], &c->cropPct[0]); JCrop(b, d, "right", &c->crop[1], &c->cropPct[1]); JCrop(b, d, "bottom", &c->crop[2], &c->cropPct[2]); JCrop(b, d, "left", &c->crop[3], &c->cropPct[3]); }
    if ((b = JObj(s, e, "adjust", &d))) {
        if ((q = JFind(b, d, "brightness"))) c->bri = JClamp(JInt(q, d), -100, 100);
        if ((q = JFind(b, d, "contrast"))) c->con = JClamp(JInt(q, d), -100, 100);
        if ((q = JFind(b, d, "saturation"))) c->sat = JClamp(JInt(q, d), -100, 100);
        if ((q = JFind(b, d, "gamma"))) c->gam = JClamp(JInt(q, d), 10, 300);
    }
    if ((b = JObj(s, e, "chroma", &d))) {
        c->chKey = JCol(b, d, "color", -1);
        if ((q = JFind(b, d, "tolerance"))) c->chTol = JClamp(JInt(q, d), 0, 100);
        if ((q = JFind(b, d, "soft"))) c->chSoft = JClamp(JInt(q, d), 0, 100);
    }
    wchar_t t[16];
    if (JStr(s, e, "fit", t, 16)) c->fit = !lstrcmpiW(t, L"contain");
    if (JStr(s, e, "shape", t, 16)) c->shape = !lstrcmpiW(t, L"round") ? 1 : !lstrcmpiW(t, L"circle") ? 2 : 0;
    if ((q = JTop(s, e, "radius"))) c->radius = JClamp(JInt(q, e), 0, 4000);
    if ((b = JObj(s, e, "border", &d))) {
        if ((q = JFind(b, d, "width"))) c->bw = JClamp(JInt(q, d), 0, 500);
        c->bcol = JCol(b, d, "color", 0xFFFFFF);
        if ((q = JFind(b, d, "opacity"))) c->bop = JClamp(JInt(q, d), 0, 100);
    }
    if ((b = JObj(s, e, "shadow", &d))) {
        if ((q = JFind(b, d, "size"))) c->shSize = JClamp(JInt(q, d), 0, 500);
        if ((q = JFind(b, d, "opacity"))) c->shOp = JClamp(JInt(q, d), 0, 100);
        if ((q = JFind(b, d, "x"))) c->shX = JClamp(JInt(q, d), -500, 500);
        if ((q = JFind(b, d, "y"))) c->shY = JClamp(JInt(q, d), -500, 500);
    }
    if ((q = JTop(s, e, "opacity"))) c->opacity = JClamp(JInt(q, e), 0, 100);
    if ((q = JTop(s, e, "angle"))) c->angle = JClamp(JInt(q, e), -45, 45);
    if ((q = JTop(s, e, "fps"))) c->fps = JClamp(JInt(q, e), 0, 240);
    if (JStr(s, e, "resolution", t, 16)) { const wchar_t *x = t; int a = 0, bb = 0; while (*x >= L'0' && *x <= L'9') a = a * 10 + *x++ - L'0'; if (*x == L'x' || *x == L'X' || *x == 0xD7) { x++; while (*x >= L'0' && *x <= L'9') bb = bb * 10 + *x++ - L'0'; if (a > 0 && bb > 0) { c->resW = a; c->resH = bb; } } }
}
static void CamInvalidate(const wchar_t *stem);
static int ovLoadSc;                                                 // не 0: масштаб для выбора разрешения камеры в OvLoad (поток записи)
static BOOL OvLoad(OvPre *p, OvCfg *c, Ov *o) {
    memset(o, 0, sizeof *o); o->pr = p; o->c = c;
    HANDLE f = CreateFileW(p->json, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return FALSE;
    DWORD sz = GetFileSize(f, NULL), rd = 0;
    if (!sz || sz > 4000000) { CloseHandle(f); return FALSE; }
    char *s = (char *)Alloc(sz + 1); ReadFile(f, s, sz, &rd, NULL); CloseHandle(f); s[rd] = 0;
    const char *e = s + rd, *q;
    if (p->cam) {                                                    // камера: рисовать пока нечего (этап 1), только размер
        OvCam *cm = (OvCam *)Alloc(sizeof(OvCam)); if (!cm) { Free(s); return FALSE; }
        CamParse(s, e, cm); Free(s);
        o->cam = cm; o->cw = cm->w; o->ch = cm->h; CamInvalidate(p->stem);
        int ls = ovLoadSc > 0 ? ovLoadSc : c->sc;                    // запись со сценами: наибольший масштаб пресета по всем сценам
        if (g_rOvOn) cm->src = CamSrcNs::Acq(cm->dev, (int)(cm->w * ls / 100.f + 0.5f), (int)(cm->h * ls / 100.f + 0.5f), cm->resW, cm->resH);     // камера открывается, пока пресет виден; Record=0 - заглушка
        return TRUE;
    }
    if ((q = JFind(s, e, "overlay_width"))) o->cw = JInt(q, e);
    if ((q = JFind(s, e, "overlay_height"))) o->ch = JInt(q, e);
    const char *el = JFind(s, e, "elements"); int n = 0;
    if (el) for (const char *x = el; x < e; x++) if (*x == '{') n++;
    if (el && n && o->cw > 0 && o->ch > 0) {
        o->el = (OvEl *)Alloc(n * sizeof(OvEl));
        const char *x = el;
        while (x < e && o->n < n) {
            const char *b = x; while (b < e && *b != '{') b++;
            const char *d = b; while (d < e && *d != '}') d++;
            if (b >= e || d >= e) break;
            x = d + 1;
            OvEl *z = &o->el[o->n];
            const char *v = JFind(b, d, "type"); if (!v) continue;
            z->t = JInt(v, d);
            if (z->t != 0 && z->t != 1 && z->t != 3 && z->t != 4) continue;           // остальные типы (геймпад, движение мыши) не поддерживаются
            if ((v = JFind(b, d, "code"))) z->code = JInt(v, d);
            if (!(v = JFind(b, d, "pos"))) continue;
            z->px = JInt(v, d); z->py = JInt(v, d);
            v = JFind(b, d, "mapping"); if (!v) continue;
            z->mx = JInt(v, d); z->my = JInt(v, d); z->mw = JInt(v, d); z->mh = JInt(v, d);
            if (z->mw > 0 && z->mh > 0) o->n++;
        }
    }
    Free(s);
    if (o->n) {
        GpImage *im = NULL; GdipLoadImageFromFile(p->png, &im);
        if (im) {                                                    // атлас в предумноженный ARGB: рисуется в разы быстрее исходного PNG
            UINT iw = 0, ih = 0; GdipGetImageWidth(im, &iw); GdipGetImageHeight(im, &ih);
            GpBitmap *cl = NULL; GdipCloneBitmapAreaI(0, 0, iw, ih, PixelFormat32bppPARGB, (GpBitmap *)im, &cl);
            if (cl) { GdipDisposeImage(im); o->img = (GpImage *)cl; } else o->img = im;
        }
    }
    if (!o->n || !o->img) { Free(o->el); o->el = NULL; if (o->img) GdipDisposeImage(o->img); o->img = NULL; return FALSE; }
    return TRUE;
}
static void OvFree(Ov *o) { if (o->cam) CamSrcNs::Rel(o->cam->src); Free(o->cam); o->cam = NULL; Free(o->el); o->el = NULL; if (o->img) GdipDisposeImage(o->img); o->img = NULL; }
/* --- камера: готовый буфер оверлея (общий кэш для потока записи, экранных окон и редактора) ---
   Один слот на пресет (по имени). Слои размера «изображение W×H»: mask (альфа маски, 8 бит), img (PARGB: заглушка, на этапе 5 - живой кадр; всегда уже × маска).
   Слои размера «с полями LW×LH» (рамка и тень выходят за изображение): sr (готовые тень + рамка, PARGB) и px (итог: sr, поверх img, × opacity).
   Точка привязки (x,y из ini) и cw/ch остаются у самого изображения W×H; слой рисуется со сдвигом -(pl,pt) (поля слева/сверху). Размер с полями и сдвиг даёт OvDim.
   Пересчёт - при смене размера «пресет × масштаб», параметров, и после OvLoad (CamInvalidate: файл маски или json могли измениться). */
struct CamBuf { wchar_t stem[64], mfile[64]; int key[13]; int W, H, LW, LH, pl, pt; BYTE *mask; DWORD *img, *sr, *px, *ph; DWORD frame, lastT; BOOL live; BYTE tab[256]; int tk[4]; BOOL adj; DWORD *wpx, lastDraw; OvCam sc; int src; volatile BOOL busy; DWORD *rot, *wrot; int ang, RW, RH, rdx, rdy; };   // rot/wrot - повёрнутый итог (при angle≠0, размер RW×RH окна, rdx/rdy - привязка в нём; двойная буферизация), wpx - рабочий итог (двойная буферизация с px), sc/src - снимок параметров для фонового потока, lastDraw - когда рисовали в последний раз, busy - поток обрабатывает слот (пересборка ждёт)   // tab/tk/adj - таблица adjust (яркость, контраст, гамма) и её параметры; ph - заглушка (img до живого кадра); frame - номер последнего взятого кадра источника, live - в img живой кадр, lastT - когда (fps)
static CamBuf camBuf[8]; static CRITICAL_SECTION camCs; static volatile LONG camSt;
static void CamLock(void) {
    if (InterlockedCompareExchange(&camSt, 1, 0) == 0) { InitializeCriticalSection(&camCs); camSt = 2; }
    else while (camSt != 2) Sleep(0);
    EnterCriticalSection(&camCs);
}
static void CamInvalidate(const wchar_t *stem) {
    CamLock();
    for (int i = 0; i < 8; i++) if (!lstrcmpiW(camBuf[i].stem, stem)) camBuf[i].key[0] = 0;
    LeaveCriticalSection(&camCs);
}
struct CamGeo { int W, H, r, bw, sh, br, sx, sy, pl, pt, pr, pb, LW, LH; };   // размеры «пресет × масштаб»; bw/sh/br/sx/sy - рамка, радиус тени, радиус одного box-прохода, смещение тени
static int CamRound(float v) { return (int)(v + (v < 0 ? -0.5f : 0.5f)); }
static void CamGeoGet(const OvCam *c, float s, CamGeo *g) {
    memset(g, 0, sizeof *g);
    g->W = (int)(c->w * s + 0.5f); g->H = (int)(c->h * s + 0.5f); g->r = (int)(c->radius * s + 0.5f);
    if (g->r > g->W / 2) g->r = g->W / 2; if (g->r > g->H / 2) g->r = g->H / 2;
    if (c->bw > 0) { g->bw = (int)(c->bw * s + 0.5f); if (g->bw < 1) g->bw = 1; }
    if (c->shSize > 0 && c->shOp > 0) {
        g->sh = (int)(c->shSize * s + 0.5f); if (g->sh < 1) g->sh = 1;
        g->br = (g->sh + 2) / 3; g->sx = CamRound(c->shX * s); g->sy = CamRound(c->shY * s);
    }
    int ext = 3 * g->br; g->pl = g->pr = g->pt = g->pb = g->bw;
    if (g->sh) {
        if (g->bw + ext - g->sx > g->pl) g->pl = g->bw + ext - g->sx;
        if (g->bw + ext + g->sx > g->pr) g->pr = g->bw + ext + g->sx;
        if (g->bw + ext - g->sy > g->pt) g->pt = g->bw + ext - g->sy;
        if (g->bw + ext + g->sy > g->pb) g->pb = g->bw + ext + g->sy;
    }
    g->LW = g->W + g->pl + g->pr; g->LH = g->H + g->pt + g->pb;
}
static void CamSinCos(int deg, double *sn, double *cs) {                  // sin/cos целого угла -45..45 градусов без CRT: ряд Тейлора
    double x = deg * 0.017453292519943295, x2 = x * x, t = x, s = 0, c = 0, u = 1;
    for (int i = 1; i < 16; i += 2) { s += t; t *= -x2 / ((i + 1) * (i + 2)); }
    for (int i = 0; i < 16; i += 2) { c += u; u *= -x2 / ((i + 1) * (i + 2)); }
    *sn = s; *cs = c;
}
/* angle: изображение W×H поворачивается вокруг СВОЕГО центра, центр остаётся на месте (привязка x,y - левый верхний угол неповёрнутого изображения, т.е. центр = привязка + W/2, H/2).
   Окно = bbox повёрнутого слоя с полями (+1 px запаса с каждой стороны на сглаживание и округление), dx/dy - привязка внутри окна: центр изображения в окне = dx + W/2, dy + H/2.
   При angle 0 - прежние размер и сдвиг (LW×LH, pl, pt). */
static void CamWin(const CamGeo *g, int angle, int *W, int *H, int *dx, int *dy) {
    if (!angle) { *W = g->LW; *H = g->LH; *dx = g->pl; *dy = g->pt; return; }
    double sn, cs; CamSinCos(angle, &sn, &cs);
    double hw = g->W / 2.0, hh = g->H / 2.0, xs[2] = { -(hw + g->pl), hw + g->pr }, ys[2] = { -(hh + g->pt), hh + g->pb }, x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9;
    for (int i = 0; i < 4; i++) {
        double x = xs[i & 1], y = ys[i >> 1], rx = x * cs - y * sn, ry = x * sn + y * cs;
        if (rx < x0) x0 = rx; if (rx > x1) x1 = rx; if (ry < y0) y0 = ry; if (ry > y1) y1 = ry;
    }
    int ex0 = (int)x0 - (x0 < 0 ? 1 : 0) - 1, ex1 = (int)x1 + (x1 > 0 ? 1 : 0) + 1, ey0 = (int)y0 - (y0 < 0 ? 1 : 0) - 1, ey1 = (int)y1 + (y1 > 0 ? 1 : 0) + 1;   // floor/ceil + запас
    *W = ex1 - ex0; *H = ey1 - ey0; *dx = -ex0 - g->W / 2; *dy = -ey0 - g->H / 2;
}
static void OvDim(Ov *o, float s, int *W, int *H, int *dx, int *dy) {         // размер оверлея на экране (камера - с полями под рамку и тень, и под наклон angle) и сдвиг точки привязки внутри него
    if (o->cam) { CamGeo g; CamGeoGet(o->cam, s, &g); CamWin(&g, o->cam->angle, W, H, dx, dy); return; }
    *W = (int)(o->cw * s + 0.5f); *H = (int)(o->ch * s + 0.5f); *dx = *dy = 0;
}
static void CamShapePath(GpPath *p, int shape, int W, int H, int r) {   // контур формы (rect / round / circle - эллипс по W×H)
    if (shape == 2) { GdipAddPathEllipse(p, 0, 0, (REAL)W, (REAL)H); return; }
    if (shape == 1 && r > 0) {
        float d = (float)r * 2;
        GdipAddPathArc(p, 0, 0, d, d, 180, 90); GdipAddPathArc(p, W - d, 0, d, d, 270, 90);
        GdipAddPathArc(p, W - d, H - d, d, d, 0, 90); GdipAddPathArc(p, 0, H - d, d, d, 90, 90);
        GdipClosePathFigure(p); return;
    }
    GdipAddPathRectangle(p, 0, 0, (REAL)W, (REAL)H);
}
static BOOL CamSvg(const wchar_t *path, int W, int H, DWORD *out) {      // svg -> PARGB W×H (viewBox растягивается на W×H); Direct2D, Win10 1703+
    HMODULE dll = LoadLibraryExW(L"d2d1.dll", NULL, 0x800);              // LOAD_LIBRARY_SEARCH_SYSTEM32
    if (!dll) return FALSE;
    typedef HRESULT (WINAPI *PCF)(D2D1_FACTORY_TYPE, REFIID, const D2D1_FACTORY_OPTIONS *, void **);
    PCF cf = (PCF)GetProcAddress(dll, "D2D1CreateFactory"); BOOL ok = FALSE;
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    DWORD sz = f != INVALID_HANDLE_VALUE ? GetFileSize(f, NULL) : 0, rd = 0;
    IStream *st = NULL; IWICImagingFactory *wf = NULL; IWICBitmap *wb = NULL; ID2D1Factory *df = NULL; ID2D1RenderTarget *rt = NULL;
    ID2D1DeviceContext5 *dc = NULL; ID2D1SvgDocument *sv = NULL; ID2D1SvgElement *root = NULL; IWICBitmapLock *lk = NULL;
    if (cf && sz && sz <= 4000000 && SUCCEEDED(CreateStreamOnHGlobal(NULL, TRUE, &st))) {
        char *buf = (char *)Alloc(sz); ULONG wr = 0;
        if (buf) { ReadFile(f, buf, sz, &rd, NULL); st->Write(buf, rd, &wr); Free(buf); }
        LARGE_INTEGER z; z.QuadPart = 0; st->Seek(z, STREAM_SEEK_SET, NULL);
        D2D1_RENDER_TARGET_PROPERTIES rp; memset(&rp, 0, sizeof rp);
        rp.type = D2D1_RENDER_TARGET_TYPE_SOFTWARE; rp.pixelFormat.format = DXGI_FORMAT_B8G8R8A8_UNORM; rp.pixelFormat.alphaMode = D2D1_ALPHA_MODE_PREMULTIPLIED;
        D2D1_SIZE_F vp = { (FLOAT)W, (FLOAT)H };
        if (rd && SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER, __uuidof(IWICImagingFactory), (void **)&wf))
            && SUCCEEDED(wf->CreateBitmap(W, H, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &wb))
            && SUCCEEDED(cf(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory), NULL, (void **)&df))
            && SUCCEEDED(df->CreateWicBitmapRenderTarget(wb, rp, &rt))
            && SUCCEEDED(rt->QueryInterface(__uuidof(ID2D1DeviceContext5), (void **)&dc))
            && SUCCEEDED(dc->CreateSvgDocument(st, vp, &sv))) {
            sv->GetRoot(&root);
            if (root) {
                D2D1_SVG_LENGTH wl = { (FLOAT)W, D2D1_SVG_LENGTH_UNITS_NUMBER }, hl = { (FLOAT)H, D2D1_SVG_LENGTH_UNITS_NUMBER };
                D2D1_SVG_PRESERVE_ASPECT_RATIO par; par.defer = FALSE; par.align = D2D1_SVG_ASPECT_ALIGN_NONE; par.meetOrSlice = D2D1_SVG_ASPECT_SCALING_MEET;
                root->SetAttributeValue(L"width", D2D1_SVG_ATTRIBUTE_POD_TYPE_LENGTH, &wl, sizeof wl);
                root->SetAttributeValue(L"height", D2D1_SVG_ATTRIBUTE_POD_TYPE_LENGTH, &hl, sizeof hl);
                root->SetAttributeValue(L"preserveAspectRatio", D2D1_SVG_ATTRIBUTE_POD_TYPE_PRESERVE_ASPECT_RATIO, &par, sizeof par);
            }
            dc->BeginDraw(); D2D1_COLOR_F clr = { 0, 0, 0, 0 }; dc->Clear(&clr); dc->DrawSvgDocument(sv);
            if (SUCCEEDED(dc->EndDraw()) && SUCCEEDED(wb->Lock(NULL, WICBitmapLockRead, &lk))) {
                UINT stride = 0, n = 0; BYTE *p = NULL; lk->GetStride(&stride); lk->GetDataPointer(&n, &p);
                if (p && stride >= (UINT)W * 4) { for (int y = 0; y < H; y++) memcpy(out + (SIZE_T)y * W, p + (SIZE_T)y * stride, (SIZE_T)W * 4); ok = TRUE; }
            }
        }
    }
    if (lk) lk->Release(); if (root) root->Release(); if (sv) sv->Release(); if (dc) dc->Release(); if (rt) rt->Release();
    if (df) df->Release(); if (wb) wb->Release(); if (wf) wf->Release(); if (st) st->Release();
    if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
    FreeLibrary(dll); return ok;
}
static BOOL CamMaskFile(Ov *o, int W, int H, DWORD *img) {              // маска из файла рядом с json пресета -> img (PARGB W×H, обнулён); FALSE - нет файла / ошибка (берётся shape)
    const wchar_t *m = o->cam->mask; if (!m[0]) return FALSE;
    for (const wchar_t *p = m; *p; p++) if (*p == L'\\' || *p == L'/' || *p == L':') { Log(L"cam %s: mask name with a path - ignored", o->pr->stem); return FALSE; }
    wchar_t path[MAX_PATH]; lstrcpynW(path, o->pr->json, MAX_PATH);
    int n = lstrlenW(path); while (n > 0 && path[n - 1] != L'\\') n--;
    path[n] = 0; Cat(path, MAX_PATH, m);
    int ml = lstrlenW(m); BOOL ok = FALSE;
    if (ml > 4 && !lstrcmpiW(m + ml - 4, L".svg")) ok = CamSvg(path, W, H, img);
    else {
        GpImage *im = NULL; GdipLoadImageFromFile(path, &im);
        if (im) {
            GpBitmap *bm = NULL; GpGraphics *g = NULL; GdipCreateBitmapFromScan0(W, H, W * 4, PixelFormat32bppPARGB, (BYTE *)img, &bm);
            if (bm) GdipGetImageGraphicsContext((GpImage *)bm, &g);
            if (g) {
                GdipSetInterpolationMode(g, InterpolationModeHighQualityBicubic); GdipSetPixelOffsetMode(g, PixelOffsetModeHalf);
                GpImageAttributes *ia = NULL; GdipCreateImageAttributes(&ia); if (ia) GdipSetImageAttributesWrapMode(ia, WrapModeTileFlipXY, 0, FALSE);
                UINT iw = 0, ih = 0; GdipGetImageWidth(im, &iw); GdipGetImageHeight(im, &ih);
                ok = GdipDrawImageRectRectI(g, im, 0, 0, W, H, 0, 0, (INT)iw, (INT)ih, UnitPixel, ia, NULL, NULL) == Ok;
                GdipFlush(g, FlushIntentionSync); if (ia) GdipDisposeImageAttributes(ia); GdipDeleteGraphics(g);
            }
            if (bm) GdipDisposeImage((GpImage *)bm);
            GdipDisposeImage(im);
        }
    }
    if (!ok) { Log(L"cam %s: mask %s not loaded - using shape", o->pr->stem, m); memset(img, 0, (SIZE_T)W * H * 4); }
    return ok;
}
static DWORD PxOver(DWORD t, DWORD bt) {                                  // t поверх bt, оба PARGB
    DWORD inv = 255 - (t >> 24); if (!inv) return t;
    DWORD r = 0;
    for (int sh = 0; sh < 32; sh += 8) { DWORD x = ((bt >> sh) & 255) * inv + 128; x = (x + (x >> 8)) >> 8; DWORD y = ((t >> sh) & 255) + x; if (y > 255) y = 255; r |= y << sh; }
    return r;
}
static void CamBoxH(const BYTE *s, BYTE *d, int W, int H, int r) {        // box blur по строкам, радиус r, за краем - 0
    int div = 2 * r + 1;
    for (int y = 0; y < H; y++) {
        const BYTE *a = s + (SIZE_T)y * W; BYTE *b = d + (SIZE_T)y * W; int sum = 0;
        for (int x = 0; x <= r && x < W; x++) sum += a[x];
        for (int x = 0; x < W; x++) { b[x] = (BYTE)(sum / div); if (x + r + 1 < W) sum += a[x + r + 1]; if (x - r >= 0) sum -= a[x - r]; }
    }
}
static void CamBoxV(const BYTE *s, BYTE *d, int W, int H, int r) {        // то же по столбцам
    int div = 2 * r + 1;
    for (int x = 0; x < W; x++) {
        int sum = 0;
        for (int y = 0; y <= r && y < H; y++) sum += s[(SIZE_T)y * W + x];
        for (int y = 0; y < H; y++) { d[(SIZE_T)y * W + x] = (BYTE)(sum / div); if (y + r + 1 < H) sum += s[(SIZE_T)(y + r + 1) * W + x]; if (y - r >= 0) sum -= s[(SIZE_T)(y - r) * W + x]; }
    }
}
static void CamFx(CamBuf *b, const CamGeo *G, const OvCam *c) {          // sr: тень и рамка по контуру маски (рамка - расширение маски минус маска; тень - размытая альфа маски ∪ рамки)
    int LW = G->LW, LH = G->LH, W = G->W, H = G->H, bw = G->bw; SIZE_T n = (SIZE_T)LW * LH;
    BYTE *a = (BYTE *)Alloc(n), *ring = bw ? (BYTE *)Alloc(n) : NULL;
    if (!a || (bw && !ring)) { Free(a); Free(ring); return; }
    for (int y = 0; y < H; y++) memcpy(a + (SIZE_T)(y + G->pt) * LW + G->pl, b->mask + (SIZE_T)y * W, W);
    if (bw) {
        unsigned short *d = (unsigned short *)Alloc(n * 2);
        if (d) {                                                         // расстояние до маски (≥128), chamfer 3-4 (в 1/3 px), два прохода
            for (SIZE_T i = 0; i < n; i++) d[i] = a[i] >= 128 ? 0 : 30000;
            for (int y = 0; y < LH; y++) for (int x = 0; x < LW; x++) {
                SIZE_T i = (SIZE_T)y * LW + x; int v = d[i], t;
                if (x > 0 && (t = d[i - 1] + 3) < v) v = t;
                if (y > 0) {
                    if ((t = d[i - LW] + 3) < v) v = t;
                    if (x > 0 && (t = d[i - LW - 1] + 4) < v) v = t;
                    if (x < LW - 1 && (t = d[i - LW + 1] + 4) < v) v = t;
                }
                d[i] = (unsigned short)v;
            }
            for (int y = LH - 1; y >= 0; y--) for (int x = LW - 1; x >= 0; x--) {
                SIZE_T i = (SIZE_T)y * LW + x; int v = d[i], t;
                if (x < LW - 1 && (t = d[i + 1] + 3) < v) v = t;
                if (y < LH - 1) {
                    if ((t = d[i + LW] + 3) < v) v = t;
                    if (x < LW - 1 && (t = d[i + LW + 1] + 4) < v) v = t;
                    if (x > 0 && (t = d[i + LW - 1] + 4) < v) v = t;
                }
                d[i] = (unsigned short)v;
            }
            int lim = bw * 3 + 2;
            for (SIZE_T i = 0; i < n; i++) {
                int e = (lim - d[i]) * 85; if (e < 0) e = 0; if (e > 255) e = 255;
                ring[i] = (BYTE)(e > a[i] ? e - a[i] : 0); if (e > a[i]) a[i] = (BYTE)e;     // a: маска ∪ рамка
            }
            Free(d);
        }
    }
    BYTE *s0 = NULL, *s1 = NULL;
    if (G->sh) {
        s0 = (BYTE *)Alloc(n); s1 = (BYTE *)Alloc(n);
        if (s0 && s1) {
            for (int y = 0; y < LH; y++) { int yy = y - G->sy; if (yy < 0 || yy >= LH) continue; for (int x = 0; x < LW; x++) { int xx = x - G->sx; if (xx >= 0 && xx < LW) s0[(SIZE_T)y * LW + x] = a[(SIZE_T)yy * LW + xx]; } }
            for (int k = 0; k < 3; k++) { CamBoxH(s0, s1, LW, LH, G->br); CamBoxV(s1, s0, LW, LH, G->br); }
        } else { Free(s0); Free(s1); s0 = s1 = NULL; }
    }
    DWORD R = (c->bcol >> 16) & 255, Gc = (c->bcol >> 8) & 255, B = c->bcol & 255;
    for (SIZE_T i = 0; i < n; i++) {
        DWORD px = 0;
        if (s0) px = ((DWORD)s0[i] * c->shOp / 100) << 24;                // тень чёрная: PARGB = только альфа
        if (ring && ring[i]) {
            DWORD ra = (DWORD)ring[i] * c->bop / 100;
            if (ra) px = PxOver((ra << 24) | ((R * ra + 127) / 255 << 16) | ((Gc * ra + 127) / 255 << 8) | ((B * ra + 127) / 255), px);
        }
        b->sr[i] = px;
    }
    Free(a); Free(ring); Free(s0); Free(s1);
}
static void CamCompose(CamBuf *b, DWORD *px, int opacity) {               // px = sr, поверх img (кадр × маска), всё × opacity
    int W = b->W, H = b->H, LW = b->LW, LH = b->LH; SIZE_T n = (SIZE_T)LW * LH;
    if (b->sr) memcpy(px, b->sr, n * 4); else memset(px, 0, n * 4);
    for (int y = 0; y < H; y++) {
        DWORD *d = px + (SIZE_T)(y + b->pt) * LW + b->pl; const DWORD *s = b->img + (SIZE_T)y * W;
        for (int x = 0; x < W; x++) if (s[x]) d[x] = PxOver(s[x], d[x]);
    }
    if (opacity < 100) {
        DWORD o = (DWORD)opacity * 255 / 100;
        for (SIZE_T i = 0; i < n; i++) {
            DWORD p = px[i]; if (!p) continue; DWORD r = 0;
            for (int sh = 0; sh < 32; sh += 8) { DWORD x = ((p >> sh) & 255) * o + 128; r |= ((x + (x >> 8)) >> 8) << sh; }
            px[i] = r;
        }
    }
}
static void CamMulMask(DWORD *img, const BYTE *mask, SIZE_T n) {          // img (PARGB, непрозрачный) × альфа маски
    for (SIZE_T i = 0; i < n; i++) {
        DWORD m = mask[i], p = img[i]; if (m == 255) continue; if (!m) { img[i] = 0; continue; }
        DWORD r = 0; for (int sh = 0; sh < 32; sh += 8) { DWORD x = ((p >> sh) & 255) * m + 128; r |= ((x + (x >> 8)) >> 8) << sh; }
        img[i] = r;
    }
}
static double CamLn(double x) {                                          // ln для x>0 без CRT
    int k = 0; while (x < 0.5) { x *= 2; k--; } while (x > 1.0) { x *= 0.5; k++; }
    double y = (x - 1) / (x + 1), y2 = y * y, t = y, s = 0; for (int i = 1; i < 24; i += 2) { s += t / i; t *= y2; }
    return 2 * s + k * 0.6931471805599453;
}
static double CamExp(double t) {                                          // exp без CRT
    int n = (int)(t / 0.6931471805599453 + (t < 0 ? -0.5 : 0.5)); double r = t - n * 0.6931471805599453, s = 1, term = 1;
    for (int i = 1; i < 14; i++) { term *= r / i; s += term; }
    while (n > 0) { s *= 2; n--; } while (n < 0) { s *= 0.5; n++; }
    return s;
}
static void CamAdjTab(CamBuf *b, const OvCam *c) {                        // таблица на канал: гамма -> контраст -> яркость; пересчёт только при смене параметров
    int k[4] = { c->bri, c->con, c->sat, c->gam };
    if (!memcmp(b->tk, k, sizeof k)) return;
    memcpy(b->tk, k, sizeof k); b->adj = c->bri || c->con || c->sat || c->gam != 100;
    double ge = 100.0 / c->gam, f = c->con >= 0 ? 1.0 + c->con / 50.0 : (100 + c->con) / 100.0;
    for (int i = 0; i < 256; i++) {
        double v = i / 255.0;
        if (c->gam != 100) v = i ? CamExp(CamLn(v) * ge) : 0;
        v = v * 255.0; v = (v - 128.0) * f + 128.0 + c->bri * 2.55;
        int r = (int)(v + 0.5); b->tab[i] = (BYTE)(r < 0 ? 0 : r > 255 ? 255 : r);
    }
}
static void CamAdjust(CamBuf *b, const OvCam *c, DWORD *img, SIZE_T n) {  // img: PARGB, непрозрачные пиксели (поля contain с альфой 0 не трогаем)
    int sf = (100 + c->sat) * 256 / 100;
    for (SIZE_T i = 0; i < n; i++) {
        DWORD p = img[i]; if ((p >> 24) != 255) continue;
        int r = b->tab[(p >> 16) & 255], g = b->tab[(p >> 8) & 255], bl = b->tab[p & 255];
        if (c->sat) {
            int L = (77 * r + 150 * g + 29 * bl) >> 8;
            r = L + (((r - L) * sf) >> 8); g = L + (((g - L) * sf) >> 8); bl = L + (((bl - L) * sf) >> 8);
            if (r < 0) r = 0; if (r > 255) r = 255; if (g < 0) g = 0; if (g > 255) g = 255; if (bl < 0) bl = 0; if (bl > 255) bl = 255;
        }
        img[i] = 0xFF000000 | ((DWORD)r << 16) | ((DWORD)g << 8) | (DWORD)bl;
    }
}
static void CamChroma(const OvCam *c, DWORD *img, SIZE_T n) {              // хромакей: расстояние в CbCr до цвета ключа; внутри tolerance - прозрачно, дальше мягкий край soft; альфа premultiplied
    int kr = (c->chKey >> 16) & 255, kg = (c->chKey >> 8) & 255, kb = c->chKey & 255;
    int kcb = (-43 * kr - 85 * kg + 128 * kb) >> 8, kcr = (128 * kr - 107 * kg - 21 * kb) >> 8;
    int T = c->chTol * 181 / 100, S = c->chSoft * 181 / 100, T2 = T * T, B = T + S, B2 = B * B;
    for (SIZE_T i = 0; i < n; i++) {
        DWORD p = img[i]; if ((p >> 24) != 255) continue;
        int r = (p >> 16) & 255, g = (p >> 8) & 255, bl = p & 255;
        int dcb = ((-43 * r - 85 * g + 128 * bl) >> 8) - kcb, dcr = ((128 * r - 107 * g - 21 * bl) >> 8) - kcr, d2 = dcb * dcb + dcr * dcr;
        if (d2 <= T2) img[i] = 0;
        else if (S > 0 && d2 < B2) {
            int d = 0; for (int bit = 256; bit; bit >>= 1) if ((d + bit) * (d + bit) <= d2) d += bit;
            DWORD a = (DWORD)((d - T) * 255 / S); if (a > 255) a = 255;
            img[i] = (a << 24) | (((r * a + 127) / 255) << 16) | (((g * a + 127) / 255) << 8) | ((bl * a + 127) / 255);
        }
    }
}
static void CamRotate(const CamBuf *b, const DWORD *src, DWORD *dst) {                      // px (LW×LH с полями) -> dst (RW×RH) с наклоном b->ang вокруг центра изображения; билинейно, вне слоя - прозрачно (края сглаживаются сами)
    double sn, cs; CamSinCos(b->ang, &sn, &cs); int LW = b->LW, LH = b->LH, RW = b->RW, RH = b->RH;
    long dux = (long)(cs * 65536 + (cs < 0 ? -0.5 : 0.5)), dvx = (long)(-sn * 65536 + (-sn < 0 ? -0.5 : 0.5));
    double cx = b->rdx + b->W / 2.0, cy = b->rdy + b->H / 2.0, scx = b->pl + b->W / 2.0, scy = b->pt + b->H / 2.0;
    for (int y = 0; y < RH; y++) {
        double vx = 0.5 - cx, vy = y + 0.5 - cy;
        long u, v;
        u = (long)((scx + vx * cs + vy * sn - 0.5 + 4096) * 65536); v = (long)((scy - vx * sn + vy * cs - 0.5 + 4096) * 65536);   // +4096: чтобы >>16 не давал отрицательных (сдвиг убираем ниже)
        DWORD *d = dst + (SIZE_T)y * RW;
        for (int x = 0; x < RW; x++, u += dux, v += dvx) {
            int iu = (int)(u >> 16) - 4096, iv = (int)(v >> 16) - 4096; DWORD fx = (u >> 8) & 255, fy = (v >> 8) & 255;
            if (iu < -1 || iv < -1 || iu >= LW || iv >= LH) { d[x] = 0; continue; }
            DWORD p00 = 0, p10 = 0, p01 = 0, p11 = 0;
            if (iu >= 0 && iv >= 0 && iu + 1 < LW && iv + 1 < LH) { const DWORD *r = src + (SIZE_T)iv * LW + iu; p00 = r[0]; p10 = r[1]; p01 = r[LW]; p11 = r[LW + 1]; }
            else {
                if (iv >= 0 && iv < LH) { if (iu >= 0) p00 = src[(SIZE_T)iv * LW + iu]; if (iu + 1 < LW) p10 = src[(SIZE_T)iv * LW + iu + 1]; }
                if (iv + 1 >= 0 && iv + 1 < LH) { if (iu >= 0) p01 = src[(SIZE_T)(iv + 1) * LW + iu]; if (iu + 1 < LW) p11 = src[(SIZE_T)(iv + 1) * LW + iu + 1]; }
            }
            DWORD a0 = ((p00 & 0xFF00FF) * (256 - fx) + (p10 & 0xFF00FF) * fx) >> 8 & 0xFF00FF, a1 = ((p01 & 0xFF00FF) * (256 - fx) + (p11 & 0xFF00FF) * fx) >> 8 & 0xFF00FF;
            DWORD b0 = (((p00 >> 8) & 0xFF00FF) * (256 - fx) + ((p10 >> 8) & 0xFF00FF) * fx) >> 8 & 0xFF00FF, b1 = (((p01 >> 8) & 0xFF00FF) * (256 - fx) + ((p11 >> 8) & 0xFF00FF) * fx) >> 8 & 0xFF00FF;
            DWORD ra = ((a0 * (256 - fy) + a1 * fy) >> 8) & 0xFF00FF, rb = ((b0 * (256 - fy) + b1 * fy) >> 8) & 0xFF00FF;
            d[x] = ra | (rb << 8);
        }
    }
}
static void CamBuild(CamBuf *b, Ov *o, const CamGeo *G) {               // маска (файл или shape) + заглушка (серый × маска, по центру логотип DK) + тень/рамка + итог
    OvCam *c = o->cam; int W = G->W, H = G->H, LW = G->LW, LH = G->LH; SIZE_T n = (SIZE_T)W * H;
    Free(b->mask); Free(b->img); Free(b->sr); Free(b->px); Free(b->wpx); Free(b->ph); Free(b->rot); Free(b->wrot); b->mask = NULL; b->img = b->sr = b->px = b->wpx = b->ph = b->rot = b->wrot = NULL; b->frame = b->lastT = 0; b->live = FALSE; b->ang = 0;
    b->W = W; b->H = H; b->LW = LW; b->LH = LH; b->pl = G->pl; b->pt = G->pt; b->key[0] = 0;
    b->mask = (BYTE *)Alloc(n); b->img = (DWORD *)Alloc(n * 4); b->px = (DWORD *)Alloc((SIZE_T)LW * LH * 4); b->wpx = (DWORD *)Alloc((SIZE_T)LW * LH * 4);
    if (G->bw || G->sh) b->sr = (DWORD *)Alloc((SIZE_T)LW * LH * 4);
    if (c->angle) {                                                      // наклон: окно по повёрнутому слою, итог поворачивается в rot (при сбое - без наклона)
        CamWin(G, c->angle, &b->RW, &b->RH, &b->rdx, &b->rdy); b->rot = (DWORD *)Alloc((SIZE_T)b->RW * b->RH * 4); b->wrot = (DWORD *)Alloc((SIZE_T)b->RW * b->RH * 4);
        if (b->rot && b->wrot) b->ang = c->angle; else { Free(b->rot); Free(b->wrot); b->rot = b->wrot = NULL; }
    }
    if (!b->mask || !b->img || !b->px || !b->wpx || ((G->bw || G->sh) && !b->sr)) { Free(b->mask); Free(b->img); Free(b->sr); Free(b->px); Free(b->wpx); b->mask = NULL; b->img = b->sr = b->px = b->wpx = NULL; return; }
    BOOL fromFile = CamMaskFile(o, W, H, b->img);
    GpBitmap *bm = NULL; GpGraphics *g = NULL; GdipCreateBitmapFromScan0(W, H, W * 4, PixelFormat32bppPARGB, (BYTE *)b->img, &bm);
    if (bm) GdipGetImageGraphicsContext((GpImage *)bm, &g);
    if (g && !fromFile) {                                                // форма из shape: белая заливка с AA
        GpPath *p = NULL; GpSolidFill *br = NULL; GdipCreatePath(FillModeAlternate, &p); GdipCreateSolidFill(0xFFFFFFFF, &br);
        GdipSetSmoothingMode(g, SmoothingModeAntiAlias); GdipSetPixelOffsetMode(g, PixelOffsetModeHalf);
        if (p && br) { CamShapePath(p, c->shape, W, H, G->r); GdipFillPath(g, br, p); GdipFlush(g, FlushIntentionSync); }
        if (br) GdipDeleteBrush(br); if (p) GdipDeletePath(p);
    }
    for (SIZE_T i = 0; i < n; i++) { b->mask[i] = (BYTE)(b->img[i] >> 24); b->img[i] = 0xFF808080; }   // альфа маски отдельно; заглушка: #808080
    int sz = (W < H ? W : H) / 4;
    if (g && sz >= 8) {
        HICON ic = (HICON)LoadImageW(g_inst, MAKEINTRESOURCEW(1), IMAGE_ICON, 256, 256, LR_DEFAULTCOLOR); GpBitmap *ib = NULL;     // крупный значок, уменьшаем сами (иначе рваные края)
        if (ic) { GdipCreateBitmapFromHICON(ic, &ib); DestroyIcon(ic); }
        if (ib) {
            UINT iw = 0, ih = 0; GdipGetImageWidth((GpImage *)ib, &iw); GdipGetImageHeight((GpImage *)ib, &ih);
            GpImageAttributes *ia = NULL; GdipCreateImageAttributes(&ia); if (ia) GdipSetImageAttributesWrapMode(ia, WrapModeTileFlipXY, 0, FALSE);     // без каймы на краях
            GdipSetInterpolationMode(g, InterpolationModeHighQualityBicubic); GdipSetPixelOffsetMode(g, PixelOffsetModeHighQuality); GdipSetSmoothingMode(g, SmoothingModeHighQuality);
            GdipDrawImageRectRectI(g, (GpImage *)ib, (W - sz) / 2, (H - sz) / 2, sz, sz, 0, 0, (INT)iw, (INT)ih, UnitPixel, ia, NULL, NULL);
            if (ia) GdipDisposeImageAttributes(ia); GdipDisposeImage((GpImage *)ib);
        }
        GdipFlush(g, FlushIntentionSync);
    }
    if (g) GdipDeleteGraphics(g); if (bm) GdipDisposeImage((GpImage *)bm);
    CamMulMask(b->img, b->mask, n);
    b->ph = (DWORD *)Alloc(n * 4); if (b->ph) memcpy(b->ph, b->img, n * 4);
    if (b->sr) CamFx(b, G, c);
    CamCompose(b, b->px, c->opacity); if (b->ang) CamRotate(b, b->px, b->rot);
}
static volatile LONG camWkStopF; static HANDLE camWkTh;
static DWORD WINAPI CamWorker(LPVOID) {                                    // фоновая обработка кадров: Pull -> adjust -> chroma -> маска -> compose в wpx, затем под коротким замком px<->wpx
    while (!camWkStopF) {
        for (int i = 0; i < 8 && !camWkStopF; i++) {
            CamBuf *b = &camBuf[i]; OvCam lc; int src = 0, W = 0, H = 0; DWORD now = GetTickCount(); BOOL go;
            CamLock();
            go = b->px && b->wpx && b->src && b->lastDraw && (int)(now - b->lastDraw) < 1500 && (!b->sc.fps || (int)(now - b->lastT) >= 1000 / b->sc.fps);
            if (go) { lc = b->sc; src = b->src; W = b->W; H = b->H; b->busy = TRUE; }
            LeaveCriticalSection(&camCs);
            if (!go) continue;
            CamPrm pm; pm.rot = lc.rotate / 90; pm.mirror = lc.mirror; pm.fit = lc.fit; pm.zoom = lc.zoom; pm.shx = lc.shx; pm.shy = lc.shy;
            for (int k = 0; k < 4; k++) { pm.crop[k] = lc.crop[k]; pm.cropPct[k] = lc.cropPct[k]; }
            SIZE_T n = (SIZE_T)W * H; BOOL pub = FALSE, live = b->live;
#ifdef DKDEBUG
            LARGE_INTEGER t0, t1, fq; QueryPerformanceCounter(&t0);
#endif
            int r = CamSrcNs::Pull(src, b->img, W, H, &b->frame, &pm);   // rotate -> mirror -> crop -> fit одним проходом
            if (r > 0) {
                CamAdjTab(b, &lc); if (b->adj) CamAdjust(b, &lc, b->img, n); if (lc.chKey >= 0) CamChroma(&lc, b->img, n);
                CamMulMask(b->img, b->mask, n); CamCompose(b, b->wpx, lc.opacity); pub = TRUE; live = TRUE;
            } else if (r < 0 && live) {                                  // камера пропала / застыла - заглушка
                if (b->ph) memcpy(b->img, b->ph, n * 4);
                CamCompose(b, b->wpx, lc.opacity); pub = TRUE; live = FALSE; b->frame = 0;
            }
            if (pub && b->ang) CamRotate(b, b->wpx, b->wrot);                 // повернуть свежий итог (wpx) в wrot; px/rot читает CamDraw
#ifdef DKDEBUG
            if (pub) { static LONGLONG aT, aM; static int aN; QueryPerformanceCounter(&t1); QueryPerformanceFrequency(&fq); LONGLONG us = (t1.QuadPart - t0.QuadPart) * 1000000 / fq.QuadPart; aT += us; if (us > aM) aM = us; if (++aN == 120) { Log(L"cam worker %dx%d: %d us per frame (max %d)", W, H, (int)(aT / aN), (int)aM); aT = aM = 0; aN = 0; } }
#endif
            CamLock();
            if (pub) { DWORD *t = b->px; b->px = b->wpx; b->wpx = t; t = b->rot; b->rot = b->wrot; b->wrot = t; b->live = live; b->lastT = GetTickCount(); }
            b->busy = FALSE;
            LeaveCriticalSection(&camCs);
        }
        WaitForSingleObject(CamSrcNs::fev, 40);
    }
    return 0;
}
static void CamWkStart(void) { if (!camWkTh) { camWkStopF = 0; camWkTh = CreateThread(NULL, 0, CamWorker, NULL, 0, NULL); } }     // под CamLock
static void CamWkStop(void) { if (camWkTh) { camWkStopF = 1; SetEvent(CamSrcNs::fev); WaitForSingleObject(camWkTh, 10000); CloseHandle(camWkTh); camWkTh = NULL; } }
static void CamDraw(GpGraphics *g, Ov *o, float ox, float oy, float s) {  // ox, oy - точка привязки (левый верхний угол самого изображения, не полей)
    OvCam *c = o->cam; CamGeo G; CamGeoGet(c, s, &G);
    if (G.W < 1 || G.H < 1 || G.LW > 4096 || G.LH > 4096) return;
#ifdef DKDEBUG
    LARGE_INTEGER d0; QueryPerformanceCounter(&d0);
#endif
    int key[13] = { G.W, G.H, c->shape, G.r, G.bw, c->bcol, c->bop, G.sh, c->shOp, G.sx, G.sy, c->opacity, c->angle };
    CamLock();
    CamBuf *b = NULL, *old = &camBuf[0];
    for (int i = 0; i < 8 && !b; i++) if (!lstrcmpiW(camBuf[i].stem, o->pr->stem)) b = &camBuf[i];
    if (!b) { for (int i = 0; i < 8; i++) if (!camBuf[i].px) { old = &camBuf[i]; break; } b = old; lstrcpynW(b->stem, o->pr->stem, 64); b->key[0] = 0; }   // нет слота - занять первый (не больше 6 камер, NOVL)
    for (;;) {                                                           // пересборка статических слоёв (смена размера/параметров; в записи не бывает) - синхронно, но не во время обработки кадра в фоне
        if (b->px && !memcmp(b->key, key, sizeof key) && !lstrcmpW(b->mfile, c->mask)) break;
        if (!b->busy) { CamBuild(b, o, &G); memcpy(b->key, key, sizeof key); lstrcpynW(b->mfile, c->mask, 64); break; }
        LeaveCriticalSection(&camCs); Sleep(1); CamLock();
    }
    if (b->px && memcmp(&b->sc, c, sizeof(OvCam) - sizeof(int))) b->frame = 0;      // параметры кадра сменились (настройка вживую) - пересчитать и застывший кадр
    if (b->px && c->src) { b->sc = *c; b->src = c->src; b->lastDraw = GetTickCount() | 1; CamWkStart(); }     // снимок параметров для фонового потока; сам кадр готовит он
    if (b->px) {
        GpBitmap *bm = NULL; int dw = b->ang ? b->RW : b->LW, dh = b->ang ? b->RH : b->LH, ddx = b->ang ? b->rdx : b->pl, ddy = b->ang ? b->rdy : b->pt;      // с наклоном - готовый повёрнутый слой rot
        GdipCreateBitmapFromScan0(dw, dh, dw * 4, PixelFormat32bppPARGB, (BYTE *)(b->ang ? b->rot : b->px), &bm);
        if (bm) {
            GdipSetInterpolationMode(g, InterpolationModeNearestNeighbor); GdipSetPixelOffsetMode(g, PixelOffsetModeHalf);
            GdipDrawImageRectRectI(g, (GpImage *)bm, (int)ox - ddx, (int)oy - ddy, dw, dh, 0, 0, dw, dh, UnitPixel, NULL, NULL, NULL);
            GdipFlush(g, FlushIntentionSync); GdipDisposeImage((GpImage *)bm);          // пока буфер под замком
        }
    }
    LeaveCriticalSection(&camCs);
#ifdef DKDEBUG
    { static LONGLONG aT, aM; static int aN; LARGE_INTEGER d1, fq; QueryPerformanceCounter(&d1); QueryPerformanceFrequency(&fq); LONGLONG us = (d1.QuadPart - d0.QuadPart) * 1000000 / fq.QuadPart; aT += us; if (us > aM) aM = us; if (++aN == 300) { Log(L"cam draw %dx%d: %d us avg (max %d)", G.W, G.H, (int)(aT / aN), (int)aM); aT = aM = 0; aN = 0; } }
#endif
}
// Отрисовка пресета в точку (ox, oy) с масштабом s. Нажатая версия спрайта лежит в атласе на 2 px ниже обычной.
static void DrawOv(GpGraphics *g, Ov *o, float ox, float oy, float s, int fl) {   // fl: 1 - не показывать клавиши (поле пароля), 2 - показать всё нажатым (настройка)
    if (o->cam) { CamDraw(g, o, ox, oy, s); return; }
    DWORD now = GetTickCount();
    GdipSetInterpolationMode(g, s == 1.f ? InterpolationModeNearestNeighbor : InterpolationModeHighQualityBilinear);
    GdipSetPixelOffsetMode(g, PixelOffsetModeHalf);
    for (int i = 0; i < o->n; i++) {
        OvEl *e = &o->el[i]; int sx = e->mx, sy = e->my, sw = e->mw, sh = e->mh, dx = (int)(ox + e->px * s), dy = (int)(oy + e->py * s), dw = (int)(sw * s + 0.5f), dh = (int)(sh * s + 0.5f);
        if (e->t == 1) { if (!(fl & 1) && ((fl & 2) || KeyOn(e->code & 0xFFFF))) sy += sh + 2; }
        else if (e->t == 3) { if ((fl & 2) || (!(fl & 1) && MouseOn(e->code & 7))) sy += sh + 2; }
        else if (e->t == 4) { if ((fl & 2) || (!(fl & 1) && MouseOn(3))) sx += sw + 2; }          // колесо: нажатая средняя кнопка
        if (e->t == 1 && (fl & 1)) continue;
        GdipDrawImageRectRectI(g, o->img, dx, dy, dw, dh, sx, sy, sw, sh, UnitPixel, NULL, NULL, NULL);
        if (e->t == 4 && !(fl & 1) && (fl & 2 || now - g_ioWheelT < 150)) {                               // и стрелка прокрутки вверх / вниз
            int k = (fl & 2) || g_ioWheelD > 0 ? 2 : 3;
            GdipDrawImageRectRectI(g, o->img, dx, dy, dw, dh, e->mx + k * (sw + 2), e->my, sw, sh, UnitPixel, NULL, NULL, NULL);
        }
    }
}
static DWORD fxHit[3]; static POINT fxPos[3];
static void FxHalo(GpGraphics *g, int cx, int cy, BOOL down) {     // подсветка вокруг курсора (при зажатой кнопке ярче)
    GpSolidFill *b = NULL; int a = g_hlA * 255 / 100; if (down) a = a * 19 / 10; if (a > 255) a = 255;
    GdipSetSmoothingMode(g, SmoothingModeAntiAlias);
    GdipCreateSolidFill(((DWORD)a << 24) | g_hlCol, &b);
    if (b) { GdipFillEllipseI(g, b, cx - g_hlR, cy - g_hlR, 2 * g_hlR, 2 * g_hlR); GdipDeleteBrush(b); }
}
static void FxRing(GpGraphics *g, int x, int y, int k, DWORD age) {   // расходящееся кольцо клика (1 - левая, 2 - правая)
    if (age >= (DWORD)g_ringMs) return;
    float t = (float)age / g_ringMs; int r = (int)(10 + g_ringSz * t), a = (int)(220 * (1.f - t)); GpPen *p = NULL;
    GdipSetSmoothingMode(g, SmoothingModeAntiAlias);
    GdipCreatePen1(((DWORD)a << 24) | (k == 1 ? g_clL : g_clR), 3, UnitPixel, &p);
    if (p) { GdipDrawEllipseI(g, p, x - r, y - r, 2 * r, 2 * r); GdipDeletePen(p); }
}
static void FxRelease(GpGraphics *g, int x, int y, int k, DWORD age) { FxRing(g, x, y, k, (DWORD)g_ringMs * 3 / 4 + age); }   // отпускание: последняя четверть кольца
static DWORD fxUp[3]; static POINT fxUpPos[3];
static void DrawFx(GpGraphics *g, int cx, int cy) {                // курсор в кадре записи: подсветка и кольца
    DWORD now = GetTickCount();
    if (FX_HALO) FxHalo(g, cx, cy, g_ioMouse[1] || g_ioMouse[2]);
    for (int k = 1; k <= 2; k++) {
        DWORD h = g_ioMHit[k], u = g_ioMUp[k];
        if (h != fxHit[k]) { fxHit[k] = h; fxPos[k].x = cx; fxPos[k].y = cy; }
        if (u != fxUp[k]) { fxUp[k] = u; fxUpPos[k].x = cx; fxUpPos[k].y = cy; }
        if (FX_RING && h) FxRing(g, fxPos[k].x, fxPos[k].y, k, now - h);
        if (FX_UP && u) FxRelease(g, fxUpPos[k].x, fxUpPos[k].y, k, now - u);
    }
}
static BOOL PreFits(const wchar_t *png, const wchar_t *stem, int *len) {        // имя png (без .png) - начало имени json
    int l = lstrlenW(png) - 4; if (l <= 0 || l > lstrlenW(stem)) return FALSE;
    if (CompareStringOrdinal(png, l, stem, l, TRUE) != CSTR_EQUAL) return FALSE;
    *len = l; return TRUE;
}
static BOOL JsonIsCam(const wchar_t *path) {                         // в json есть ключ dkeys_camera
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return FALSE;
    DWORD sz = GetFileSize(f, NULL), rd = 0; BOOL r = FALSE;
    if (sz && sz <= 200000) { char *s = (char *)Alloc(sz + 1); ReadFile(f, s, sz, &rd, NULL); r = JFind(s, s + rd, "dkeys_camera") != NULL; Free(s); }
    CloseHandle(f); return r;
}
static void ScanDir(const wchar_t *dir, int depth, const wchar_t *grp) {
    wchar_t pat[MAX_PATH]; lstrcpynW(pat, dir, MAX_PATH); Cat(pat, MAX_PATH, L"\\*");
    WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (fd.cFileName[0] == L'.') continue;
        wchar_t full[MAX_PATH]; lstrcpynW(full, dir, MAX_PATH); Cat(full, MAX_PATH, L"\\"); Cat(full, MAX_PATH, fd.cFileName);
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) { if (depth == 0 && !lstrcmpiW(fd.cFileName, L"scenes")) continue; if (depth < 2) ScanDir(full, depth + 1, depth == 0 ? fd.cFileName : grp); continue; }
        int l = lstrlenW(fd.cFileName); if (l < 6 || lstrcmpiW(fd.cFileName + l - 5, L".json") || npre >= 24) continue;
        OvPre *p = &pre[npre]; memset(p, 0, sizeof *p); lstrcpynW(p->grp, grp, 48); lstrcpynW(p->stem, fd.cFileName, l - 4 < 64 ? l - 4 : 64); lstrcpynW(p->json, full, MAX_PATH);
        if (JsonIsCam(full)) { p->cam = TRUE; npre++; continue; }        // камера: парный png не нужен
        wchar_t pp[MAX_PATH]; lstrcpynW(pp, dir, MAX_PATH); Cat(pp, MAX_PATH, L"\\*.png");
        WIN32_FIND_DATAW f2; HANDLE h2 = FindFirstFileW(pp, &f2); int best = 0;
        if (h2 != INVALID_HANDLE_VALUE) {
            do { int pl; if (PreFits(f2.cFileName, p->stem, &pl) && pl > best) { best = pl; lstrcpynW(p->png, dir, MAX_PATH); Cat(p->png, MAX_PATH, L"\\"); Cat(p->png, MAX_PATH, f2.cFileName); } }
            while (FindNextFileW(h2, &f2));
            FindClose(h2);
        }
        if (best) npre++;
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}
static void ScanOv(void) { npre = 0; wchar_t d[MAX_PATH]; lstrcpynW(d, g_dir, MAX_PATH); Cat(d, MAX_PATH, L"\\overlays"); ScanDir(d, 0, L""); }

/* --- поля пароля: UI Automation, пока фокус в таком поле - клавиши в оверлее не показываются --- */
static volatile LONG pwdNow, pwdStop;
static DWORD WINAPI PwdWorker(LPVOID) {
    CoInitializeEx(NULL, COINIT_MULTITHREADED);
    IUIAutomation *ua = NULL;
    if (SUCCEEDED(CoCreateInstance(__uuidof(CUIAutomation), NULL, CLSCTX_INPROC_SERVER, __uuidof(IUIAutomation), (void **)&ua)) && ua) {
        while (!pwdStop) {
            IUIAutomationElement *el = NULL; BOOL p = FALSE;
            if (SUCCEEDED(ua->GetFocusedElement(&el)) && el) { el->get_CurrentIsPassword(&p); el->Release(); }
            pwdNow = p ? 1 : 0; Sleep(150);
        }
        ua->Release();
    }
    pwdNow = 0; CoUninitialize(); return 0;
}

static const PROPERTYKEY kFriendly = {{0xa45c254e, 0xdf1c, 0x4efd, {0x80, 0x20, 0x67, 0xd1, 0x46, 0xa8, 0x50, 0xe0}}, 14};   // PKEY_Device_FriendlyName
static CRITICAL_SECTION cs; static LARGE_INTEGER fq, t0; static volatile LONG paused; static volatile long long pauseAcc, pauseStart;
static IAudioClient *aclient; static IAudioCaptureClient *aclip; static IMFSinkWriter *swr; static int aStream = -1;

static long long ToU(long long ticks) { return ticks / fq.QuadPart * 10000000LL + ticks % fq.QuadPart * 10000000LL / fq.QuadPart; }   // тики QPC -> 100 нс без переполнения
static long long Now(void) { LARGE_INTEGER t; QueryPerformanceCounter(&t); return t.QuadPart; }
static void WriteBuf(IMFSinkWriter *wr, int stream, const void *data, DWORD bytes, long long ts, long long dur) {
    IMFMediaBuffer *mb = NULL; IMFSample *sm = NULL;
    if (ts < 0) ts = 0;
    if (FAILED(MFCreateMemoryBuffer(bytes, &mb))) return;
    BYTE *p = NULL; if (SUCCEEDED(mb->Lock(&p, NULL, NULL))) { if (data) memcpy(p, data, bytes); else memset(p, 0, bytes); mb->Unlock(); }
    mb->SetCurrentLength(bytes);
    if (SUCCEEDED(MFCreateSample(&sm))) {
        sm->AddBuffer(mb); sm->SetSampleTime(ts); sm->SetSampleDuration(dur);
        EnterCriticalSection(&cs); wr->WriteSample(stream, sm); LeaveCriticalSection(&cs);
        sm->Release();
    }
    mb->Release();
}
// Микрофон (WASAPI, общий режим, 16 бит 48 кГц стерео с автопреобразованием). Имя пустое - по умолчанию, "-" - без звука.
static BOOL AudioInit(BOOL force = FALSE) {                                              // force (диктофон): микрофон нужен всегда, «без звука» не учитывается
    if (!force && g_rMic[0] == L'-' && !g_rMic[1]) return FALSE;
    BOOL ok = FALSE; IMMDeviceEnumerator *en = NULL; IMMDevice *dev = NULL;
    if (FAILED(CoCreateInstance(CLSID_MMDeviceEnumerator, NULL, CLSCTX_ALL, IID_IMMDeviceEnumerator, (void **)&en))) return FALSE;
    if (g_rMic[0]) {
        IMMDeviceCollection *col = NULL; UINT n = 0;
        if (SUCCEEDED(en->EnumAudioEndpoints(eCapture, DEVICE_STATE_ACTIVE, &col))) {
            col->GetCount(&n);
            for (UINT i = 0; i < n && !dev; i++) {
                IMMDevice *d = NULL; IPropertyStore *ps = NULL; PROPVARIANT pv; PropVariantInit(&pv);
                if (SUCCEEDED(col->Item(i, &d)) && SUCCEEDED(d->OpenPropertyStore(STGM_READ, &ps)) && SUCCEEDED(ps->GetValue(kFriendly, &pv)) && pv.vt == VT_LPWSTR && !lstrcmpW(pv.pwszVal, g_rMic)) { dev = d; d = NULL; }
                PropVariantClear(&pv); if (ps) ps->Release(); if (d) d->Release();
            }
            col->Release();
        }
    }
    if (!dev) en->GetDefaultAudioEndpoint(eCapture, eConsole, &dev);
    if (dev) {
        WAVEFORMATEX wf; memset(&wf, 0, sizeof wf); wf.wFormatTag = WAVE_FORMAT_PCM; wf.nChannels = 2; wf.nSamplesPerSec = 48000; wf.wBitsPerSample = 16; wf.nBlockAlign = 4; wf.nAvgBytesPerSec = 192000;
        if (SUCCEEDED(dev->Activate(IID_IAudioClient, CLSCTX_ALL, NULL, (void **)&aclient))
            && SUCCEEDED(aclient->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY, 10000000, 0, &wf, NULL))
            && SUCCEEDED(aclient->GetService(IID_IAudioCaptureClient, (void **)&aclip))) ok = TRUE;
        dev->Release();
    }
    en->Release();
    if (!ok) { if (aclip) { aclip->Release(); aclip = NULL; } if (aclient) { aclient->Release(); aclient = NULL; } }
    return ok;
}
/* --- несколько дорожек звука: [0] основной микрофон, [1..3] Track2..4 (системный звук / другие устройства); метки дублей --- */
struct ASrc { IAudioClient *cl; IAudioCaptureClient *cap; int stream; BOOL loop; long long lastEnd; int bpos; LONG seen; };
static ASrc asr[4]; static volatile LONG markSeq; static int markN;
static IMMDevice *FindDev(IMMDeviceEnumerator *en, EDataFlow fl, const wchar_t *name) {
    IMMDevice *dev = NULL;
    if (name && name[0]) {
        IMMDeviceCollection *col = NULL; UINT n = 0;
        if (SUCCEEDED(en->EnumAudioEndpoints(fl, DEVICE_STATE_ACTIVE, &col))) {
            col->GetCount(&n);
            for (UINT i = 0; i < n && !dev; i++) {
                IMMDevice *d = NULL; IPropertyStore *ps = NULL; PROPVARIANT pv; PropVariantInit(&pv);
                if (SUCCEEDED(col->Item(i, &d)) && SUCCEEDED(d->OpenPropertyStore(STGM_READ, &ps)) && SUCCEEDED(ps->GetValue(kFriendly, &pv)) && pv.vt == VT_LPWSTR && !lstrcmpW(pv.pwszVal, name)) { dev = d; d = NULL; }
                PropVariantClear(&pv); if (ps) ps->Release(); if (d) d->Release();
            }
            col->Release();
        }
    }
    if (!dev) en->GetDefaultAudioEndpoint(fl, eConsole, &dev);
    return dev;
}
static BOOL InitExtra(ASrc *s, const wchar_t *spec) {          // spec: sys | sys:имя | mic | mic:имя
    BOOL sys = spec[0] == L's' && spec[1] == L'y' && spec[2] == L's', ok = FALSE;
    const wchar_t *name = spec; while (*name && *name != L':') name++; if (*name == L':') name++;
    IMMDeviceEnumerator *en = NULL;
    if (FAILED(CoCreateInstance(CLSID_MMDeviceEnumerator, NULL, CLSCTX_ALL, IID_IMMDeviceEnumerator, (void **)&en))) return FALSE;
    IMMDevice *dev = FindDev(en, sys ? eRender : eCapture, name);
    if (dev) {
        WAVEFORMATEX wf; memset(&wf, 0, sizeof wf); wf.wFormatTag = WAVE_FORMAT_PCM; wf.nChannels = 2; wf.nSamplesPerSec = 48000; wf.wBitsPerSample = 16; wf.nBlockAlign = 4; wf.nAvgBytesPerSec = 192000;
        if (SUCCEEDED(dev->Activate(IID_IAudioClient, CLSCTX_ALL, NULL, (void **)&s->cl))
            && SUCCEEDED(s->cl->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY | (sys ? AUDCLNT_STREAMFLAGS_LOOPBACK : 0), 10000000, 0, &wf, NULL))
            && SUCCEEDED(s->cl->GetService(IID_IAudioCaptureClient, (void **)&s->cap))) { ok = TRUE; s->loop = sys; }
        dev->Release();
    }
    en->Release();
    if (!ok) { if (s->cap) { s->cap->Release(); s->cap = NULL; } if (s->cl) { s->cl->Release(); s->cl = NULL; } }
    return ok;
}
static BOOL AudSetup(BOOL mic) {                              // собрать источники: микрофон (уже открыт AudioInit) и Track2..4; TRUE - есть хоть один
    memset(asr, 0, sizeof asr); BOOL any = FALSE;
    for (int i = 0; i < 4; i++) { asr[i].stream = -1; asr[i].bpos = -1; }
    if (mic && aclient && aclip) { asr[0].cl = aclient; asr[0].cap = aclip; any = TRUE; }
    for (int i = 0; i < 3; i++) if (g_rTrk[i][0] && InitExtra(&asr[i + 1], g_rTrk[i])) any = TRUE;
    return any;
}
static void AudFree(void) {
    for (int i = 1; i < 4; i++) { if (asr[i].cap) { asr[i].cap->Release(); asr[i].cap = NULL; } if (asr[i].cl) { asr[i].cl->Release(); asr[i].cl = NULL; } }
}
static BOOL AudAny(void) { for (int i = 0; i < 4; i++) if (asr[i].stream >= 0) return TRUE; return FALSE; }
static BOOL AddAac(int bps, int *stream) {                    // дорожка AAC (вход PCM 48 кГц, 16 бит, стерео) в писателе swr
    IMFMediaType *ao = NULL, *ai = NULL; DWORD sa = 0; BOOL ok = FALSE;
    if (SUCCEEDED(MFCreateMediaType(&ao)) && SUCCEEDED(MFCreateMediaType(&ai))) {
        ao->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio); ao->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_AAC);
        ao->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16); ao->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, 48000); ao->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, 2);
        ao->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, bps); ao->SetUINT32(MF_MT_AAC_PAYLOAD_TYPE, 0);
        ai->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio); ai->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM);
        ai->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16); ai->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, 48000); ai->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, 2);
        ai->SetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT, 4); ai->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, 192000);
        if (SUCCEEDED(swr->AddStream(ao, &sa)) && SUCCEEDED(swr->SetInputMediaType(sa, ai, NULL))) { *stream = (int)sa; ok = TRUE; }
    }
    if (ao) ao->Release(); if (ai) ai->Release();
    return ok;
}
static void AudStreams(int bps) {                             // по дорожке на каждый источник (первый - основной микрофон); не добавилась - источник отключается
    for (int i = 3; i >= 0; i--) {                                // микрофон добавляем последним: проигрыватель Windows (Media Foundation) по умолчанию берёт последнюю дорожку звука
        if (!asr[i].cap) continue;
        if (!AddAac(bps, &asr[i].stream)) {
            if (i) { asr[i].cap->Release(); asr[i].cap = NULL; asr[i].cl->Release(); asr[i].cl = NULL; } else asr[i].cap = NULL;
        }
    }
    aStream = asr[0].stream;
}
static double SinD(double x) {                                // sin без CRT: приведение к [-pi/2, pi/2] и ряд Тейлора
    const double PI = 3.141592653589793, TP = 6.283185307179586;
    x -= TP * (double)(long long)(x / TP); if (x > PI) x -= TP; else if (x < -PI) x += TP;
    if (x > PI / 2) x = PI - x; else if (x < -PI / 2) x = -PI - x;
    double x2 = x * x; return x * (1 - x2 / 6 * (1 - x2 / 20 * (1 - x2 / 42 * (1 - x2 / 72 * (1 - x2 / 110)))));
}
#define BEEPN 5760                                            // длина сигнала: 120 мс при 48 кГц (накладывается на звук, запись не удлиняет)
static void AEmit(ASrc *s, const BYTE *d, UINT32 fr, long long ts) {
    static short tmp[4800 * 2];
    while (fr) {
        UINT32 c = fr > 4800 ? 4800 : fr; const void *src = d;
        if (markSeq != s->seen) { s->seen = markSeq; s->bpos = 0; }
        if (s->bpos >= 0 && g_rBeep) {
            if (d) memcpy(tmp, d, c * 4); else memset(tmp, 0, c * 4);
            double w = 6.283185307179586 * g_rBeepHz / 48000.0;
            for (UINT32 i = 0; i < c && s->bpos + (int)i < BEEPN; i++) {
                int p = s->bpos + (int)i, rem = BEEPN - p; double env = p < 240 ? p / 240.0 : rem < 240 ? rem / 240.0 : 1.0;   // плавные края - без щелчков
                int v = (int)(3000 * env * SinD(w * p));
                for (int ch = 0; ch < 2; ch++) { int x = tmp[2 * i + ch] + v; tmp[2 * i + ch] = (short)(x > 32767 ? 32767 : x < -32768 ? -32768 : x); }
            }
            s->bpos += (int)c; if (s->bpos >= BEEPN) s->bpos = -1;
            src = tmp;
        } else if (s->bpos >= 0) s->bpos = -1;
        long long dur = (long long)c * 10000000LL / 48000;
        WriteBuf(swr, s->stream, src, c * 4, ts, dur);
        s->lastEnd = ts + dur; ts += dur; fr -= c; if (d) d += c * 4;
    }
}
static DWORD WINAPI AudioWorker(LPVOID) {
    CoInitializeEx(NULL, COINIT_MULTITHREADED);
    long long t0u = ToU(t0.QuadPart);
    for (int i = 0; i < 4; i++) { asr[i].seen = markSeq; asr[i].bpos = -1; asr[i].lastEnd = 0; if (asr[i].stream >= 0 && asr[i].cl) asr[i].cl->Start(); }
    while (!stopF) {
        Sleep(10);
        for (int i = 0; i < 4; i++) {
            ASrc *s = &asr[i]; if (s->stream < 0 || !s->cap) continue;
            UINT32 n = 0;
            while (SUCCEEDED(s->cap->GetNextPacketSize(&n)) && n) {
                BYTE *d = NULL; UINT32 fr = 0; DWORD fl = 0; UINT64 dpos = 0, qpc = 0;
                if (FAILED(s->cap->GetBuffer(&d, &fr, &fl, &dpos, &qpc))) break;
                if (!paused && fr) AEmit(s, (fl & AUDCLNT_BUFFERFLAGS_SILENT) ? NULL : d, fr, (long long)qpc - t0u - ToU(pauseAcc));
                s->cap->ReleaseBuffer(fr);
            }
            if (s->loop && !paused) {                              // системный звук молчит - пакетов нет: заполняем тишиной, чтобы дорожка шла по времени
                long long cur = ToU(Now() - t0.QuadPart) - ToU(pauseAcc);
                if (cur - s->lastEnd > 1500000) { long long fr = (cur - 500000 - s->lastEnd) * 48000 / 10000000; if (fr > 0) AEmit(s, NULL, (UINT32)fr, s->lastEnd); }
            }
        }
    }
    for (int i = 0; i < 4; i++) if (asr[i].stream >= 0 && asr[i].cl) asr[i].cl->Stop();
    CoUninitialize(); return 0;
}
static void MkLine(char *b, int *n, int take, int ms) {
    *n += wsprintfA(b + *n, "%d\t%02d:%02d:%02d.%03d\r\n", take, ms / 3600000, ms / 60000 % 60, ms / 1000 % 60, ms % 1000);
}
static void Mark(void) {                                      // метка дубля: строка в одноимённом .txt и сигнал на дорожках (на паузе - в начале следующего куска)
    if (!recording) return;
    long long tu = paused ? ToU(pauseStart - t0.QuadPart - pauseAcc) : ToU(Now() - t0.QuadPart - pauseAcc);
    int ms = tu < 0 ? 0 : (int)(tu / 10000);
    wchar_t p2[MAX_PATH]; lstrcpynW(p2, path, MAX_PATH); p2[lstrlenW(p2) - 4] = 0; Cat(p2, MAX_PATH, L".txt");
    HANDLE f = CreateFileW(p2, GENERIC_WRITE, FILE_SHARE_READ, NULL, OPEN_ALWAYS, 0, NULL);
    if (f != INVALID_HANDLE_VALUE) {
        char b[96]; int n = 0; SetFilePointer(f, 0, NULL, FILE_END);
        if (!markN) MkLine(b, &n, 1, 0);
        MkLine(b, &n, markN + 2, ms); DWORD wr = 0; WriteFile(f, b, n, &wr, NULL); CloseHandle(f);
    }
    markN++; InterlockedIncrement(&markSeq);
    wchar_t m[48]; wsprintfW(m, Tr(L_REC_TAKE), markN + 1); Toast(m);
}
// Видеодорожка H.264 в писателе: вход RGB32 (снизу вверх), выход H.264
static BOOL AddVid(IMFSinkWriter *wr, int w, int h, DWORD *si) {
    IMFMediaType *mo = NULL, *mi = NULL; BOOL ok = FALSE;
    if (SUCCEEDED(MFCreateMediaType(&mo)) && SUCCEEDED(MFCreateMediaType(&mi))) {
        unsigned long long br = (unsigned long long)w * h * fps / 10; if (br < 2000000) br = 2000000; if (br > 40000000) br = 40000000;
        mo->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video); mo->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_H264); mo->SetUINT32(MF_MT_AVG_BITRATE, (UINT32)br);
        mi->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video); mi->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB32);
        IMFMediaType *ts[2] = {mo, mi};
        for (int i = 0; i < 2; i++) {
            ts[i]->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
            MFSetAttributeSize(ts[i], MF_MT_FRAME_SIZE, w, h); MFSetAttributeRatio(ts[i], MF_MT_FRAME_RATE, fps, 1); MFSetAttributeRatio(ts[i], MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
        }
        ok = SUCCEEDED(wr->AddStream(mo, si)) && SUCCEEDED(wr->SetInputMediaType(*si, mi, NULL));
    }
    if (mo) mo->Release(); if (mi) mi->Release();
    return ok;
}
static BOOL MkDib(HDC ref, int w, int h, HDC *dc, HBITMAP *hb, void **bits) {
    BITMAPINFO bi; memset(&bi, 0, sizeof bi);
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER); bi.bmiHeader.biWidth = w; bi.bmiHeader.biHeight = h;     // снизу вверх - как RGB32 в Media Foundation
    bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
    *bits = NULL; *hb = CreateDIBSection(ref, &bi, DIB_RGB_COLORS, bits, NULL, 0);
    if (!*hb) return FALSE;
    *dc = CreateCompatibleDC(ref); SelectObject(*dc, *hb); return TRUE;
}
static BOOL MkGp(void *bits, int w, int h, PixelFormat fmt, GpBitmap **bmp, GpGraphics **g) {  // GDI+ поверх DIB снизу вверх (отрицательный шаг строки)
    *bmp = NULL; *g = NULL;
    GdipCreateBitmapFromScan0(w, h, -w * 4, fmt,(BYTE *)bits + (size_t)(h - 1) * w * 4, bmp);
    if (!*bmp) return FALSE;
    GdipGetImageGraphicsContext((GpImage *)*bmp, g);
    if (!*g) return FALSE;
    GdipSetInterpolationMode(*g, InterpolationModeHighQualityBicubic); return TRUE;
}
struct OvOut { IMFSinkWriter *wr; HDC dc; HBITMAP hb; void *bits; GpBitmap *bmp; GpGraphics *g; int w, h, dx, dy; DWORD bytes; BOOL m2; int sc2; };   // m2: пресет в режиме 2 сейчас или хоть в одной сцене; sc2 - наибольший масштаб в режиме 2 (по нему размер файла)
struct UItem { wchar_t stem[64]; BOOL m2; int scAll, sc2; };       // пресет объединения «текущая раскладка + все сцены»: scAll - наибольший масштаб в любом режиме
#define RMAX 12                                                      // сколько оверлеев в записи (объединение со сценами): текущие первыми, потом из сцен по номерам; камер не больше 6 (источники CamSrcNs, слоты camBuf)
namespace ScNs { static int Collect(UItem *u, int cap); }

static DWORD WINAPI Worker(LPVOID) {
    CoInitializeEx(NULL, COINIT_MULTITHREADED);
    ULONG_PTR gtok = 0; GdiplusStartupInput gin; BOOL gp = GdiplusStartup(&gtok, &gin, NULL) == Ok;
    BOOL started = FALSE, mf = SUCCEEDED(MFStartup(MF_VERSION, MFSTARTUP_LITE)), audio = FALSE; HANDLE ath = NULL, pth = NULL;
    int w = cr.right - cr.left, h = cr.bottom - cr.top;
    Ov *ov = (Ov *)Alloc(sizeof(Ov) * RMAX); OvOut *oo = (OvOut *)Alloc(sizeof(OvOut) * RMAX); OvPre *wp = (OvPre *)Alloc(sizeof(OvPre) * RMAX); UItem *ui = (UItem *)Alloc(sizeof(UItem) * RMAX); int nov = 0;   // wp: своя копия записей pre[] (ShowSync во время записи перечитывает pre[])
    HDC sdc = GetDC(NULL);
    swr = NULL; aStream = -1; markN = 0;
    if (mf) {
        DWORD si = 0;
        audio = AudSetup(AudioInit());
        if (gp) {                                                    // объединение: текущая раскладка + все сцены; выключенные сейчас тоже грузятся (камеры держат источник открытым)
            int nu = ScNs::Collect(ui, RMAX), ncam = 0;              // главный поток ждёт событие старта - g_ovc никто больше не меняет
            for (int i = 0; i < nu && nov < RMAX; i++) {
                int pi = -1; for (int j = 0; j < npre; j++) if (!lstrcmpiW(pre[j].stem, ui[i].stem)) { pi = j; break; }
                if (pi < 0 || (pre[pi].cam && ncam >= 6)) continue;
                OvCfg *c = OvCfgGet(ui[i].stem, TRUE); if (!c) continue;
                wp[nov] = pre[pi]; ovLoadSc = ui[i].scAll;
                BOOL ok = OvLoad(&wp[nov], c, &ov[nov]); ovLoadSc = 0;
                if (ok) { oo[nov].m2 = ui[i].m2; oo[nov].sc2 = ui[i].sc2 > c->sc ? ui[i].sc2 : c->sc; if (wp[nov].cam) ncam++; nov++; }
            }
        }
        if (SUCCEEDED(MFCreateSinkWriterFromURL(path, NULL, NULL, &swr)) && AddVid(swr, w, h, &si)) {
            started = TRUE;
            if (audio) AudStreams(16000);                                // звук - дорожки AAC (микрофон и доп. источники); не получилось - пишем без звука
            started = SUCCEEDED(swr->BeginWriting());
        }
        for (int k = 0; started && g_rOvOn && k < nov; k++) if (oo[k].m2) {   // оверлей отдельным файлом на зелёном фоне (хромакей); при выключенном общем выключателе файлов нет. Файл есть, если пресет в режиме 2 сейчас или в какой-то сцене; размер - по наибольшему масштабу
            OvOut *o = &oo[k]; float s = o->sc2 / 100.f;
            OvDim(&ov[k], s, &o->w, &o->h, &o->dx, &o->dy); o->w &= ~1; o->h &= ~1; if (o->w < 16) o->w = 16; if (o->h < 16) o->h = 16;
            wchar_t p2[MAX_PATH]; lstrcpynW(p2, path, MAX_PATH); p2[lstrlenW(p2) - 4] = 0; Cat(p2, MAX_PATH, L"_"); Cat(p2, MAX_PATH, ov[k].pr->stem); Cat(p2, MAX_PATH, L".mp4");
            DWORD s2 = 0;
            if (SUCCEEDED(MFCreateSinkWriterFromURL(p2, NULL, NULL, &o->wr)) && AddVid(o->wr, o->w, o->h, &s2) && SUCCEEDED(o->wr->BeginWriting())
                && MkDib(sdc, o->w, o->h, &o->dc, &o->hb, &o->bits) && MkGp(o->bits, o->w, o->h, PixelFormat32bppRGB, &o->bmp, &o->g)) o->bytes = (DWORD)o->w * o->h * 4;
            else { if (o->wr) { o->wr->Release(); o->wr = NULL; } DeleteFileW(p2); }
        }
    }
    okF = started; SetEvent(ev);
    if (started) {
        HDC mdc = NULL; HBITMAP hb = NULL; void *bits = NULL; GpBitmap *fb = NULL; GpGraphics *fg = NULL;
        if (MkDib(sdc, w, h, &mdc, &hb, &bits)) {
            if (nov || FX_HALO || FX_RING) MkGp(bits, w, h, PixelFormat32bppRGB, &fb, &fg);
            DWORD bytes = (DWORD)w * h * 4;
            QueryPerformanceFrequency(&fq); QueryPerformanceCounter(&t0); pauseAcc = 0; paused = 0; pwdStop = 0; pwdNow = 0;
            if (AudAny()) ath = CreateThread(NULL, 0, AudioWorker, NULL, 0, NULL);
            if (nov && g_rPwd) pth = CreateThread(NULL, 0, PwdWorker, NULL, 0, NULL);
            long long interval = fq.QuadPart / fps, next = t0.QuadPart, dur = 10000000LL / fps;
            timeBeginPeriod(1);
            while (!stopF) {
                if (paused) { Sleep(20); next = Now(); continue; }
                long long tn = Now();
                BitBlt(mdc, 0, 0, w, h, sdc, cr.left, cr.top, SRCCOPY | CAPTUREBLT);
                if (fg && (FX_HALO || FX_RING)) {
                    POINT cp; GetCursorPos(&cp); GdiFlush();
                    DrawFx(fg, cp.x - cr.left, cp.y - cr.top); GdipFlush(fg, FlushIntentionSync);
                }
                if (g_rCur) {
                    CURSORINFO ci; ci.cbSize = sizeof ci; ICONINFO ii;
                    if (GetCursorInfo(&ci) && (ci.flags & CURSOR_SHOWING) && GetIconInfo(ci.hCursor, &ii)) {
                        DrawIconEx(mdc, ci.ptScreenPos.x - (int)ii.xHotspot - cr.left, ci.ptScreenPos.y - (int)ii.yHotspot - cr.top, ci.hCursor, 0, 0, 0, NULL, DI_NORMAL);
                        if (ii.hbmMask) DeleteObject(ii.hbmMask); if (ii.hbmColor) DeleteObject(ii.hbmColor);
                    }
                }
                long long ts = ToU(tn - t0.QuadPart - pauseAcc); int hk = pwdNow && g_rPwd ? 1 : 0;
                GdiFlush();
                if (fg && g_rOvOn) {
                    for (int k = 0; k < nov; k++) { OvCfg *c = ov[k].c; int md = c->mode, cx = c->x, cy = c->y, cs = c->sc;   // значения читаются один раз: сцена может сменить их из главного потока
                        if (md & 1) DrawOv(fg, &ov[k], w * cx / 1000.f, h * cy / 1000.f, cs / 100.f, hk); }
                    GdipFlush(fg, FlushIntentionSync);
                }
                WriteBuf(swr, 0, bits, bytes, ts, dur);
                for (int k = 0; k < nov; k++) if (oo[k].wr) {
                    for (DWORD *px = (DWORD *)oo[k].bits, n = (DWORD)oo[k].w * oo[k].h; n; n--) *px++ = 0xFF00FF00;     // чистый зелёный
                    if (ov[k].c->mode & 2) { DrawOv(oo[k].g, &ov[k], (float)oo[k].dx, (float)oo[k].dy, ov[k].c->sc / 100.f, hk); GdipFlush(oo[k].g, FlushIntentionSync); }   // не в режиме 2 (сейчас другая сцена) - остаётся чистый зелёный
                    WriteBuf(oo[k].wr, 0, oo[k].bits, oo[k].bytes, ts, dur);
                }
                next += interval; tn = Now();
                long long wait = (next - tn) * 1000 / fq.QuadPart;
                if (wait > 0) Sleep((DWORD)wait); else next = tn;        // отстали - долг не копим
            }
            timeEndPeriod(1);
            if (ath) { WaitForSingleObject(ath, 5000); CloseHandle(ath); ath = NULL; }
            if (pth) { pwdStop = 1; WaitForSingleObject(pth, 3000); CloseHandle(pth); pth = NULL; }
            if (fg) GdipDeleteGraphics(fg); if (fb) GdipDisposeImage((GpImage *)fb);
            DeleteDC(mdc); DeleteObject(hb);
        }
    }
    for (int k = 0; k < RMAX; k++) {
        if (oo[k].wr) { if (started) oo[k].wr->Finalize(); oo[k].wr->Release(); }
        if (oo[k].g) GdipDeleteGraphics(oo[k].g); if (oo[k].bmp) GdipDisposeImage((GpImage *)oo[k].bmp);
        if (oo[k].dc) DeleteDC(oo[k].dc); if (oo[k].hb) DeleteObject(oo[k].hb);
    }
    for (int k = 0; k < nov; k++) OvFree(&ov[k]);
    Free(ov); Free(oo); Free(wp); Free(ui);
    if (sdc) ReleaseDC(NULL, sdc);
    if (swr) { if (started) swr->Finalize(); swr->Release(); swr = NULL; }
    if (aclip) { aclip->Release(); aclip = NULL; } if (aclient) { aclient->Release(); aclient = NULL; } AudFree();
    if (gp) GdiplusShutdown(gtok);
    if (mf) MFShutdown();
    CoUninitialize(); return 0;
}
static void Repaint(void) { if (hw) InvalidateRect(hw, NULL, FALSE); }
static BOOL CALLBACK MonCb(HMONITOR m, HDC, LPRECT, LPARAM l) { HMONITOR *a = (HMONITOR *)l; for (int i = 0; i < 8; i++) if (!a[i]) { a[i] = m; break; } return TRUE; }
static int Mons(HMONITOR *hm) { memset(hm, 0, 8 * sizeof(HMONITOR)); EnumDisplayMonitors(NULL, NULL, MonCb, (LPARAM)hm); int n = 0; while (n < 8 && hm[n]) n++; return n; }
static HWND ow; static BOOL ovBusy(void) { return ow != NULL; }
static void CalcCr(RECT *r) {                                // что будет снято: монитор / рабочая область / все экраны / выбранная область
    POINT pt; GetCursorPos(&pt);
    MONITORINFO mi; mi.cbSize = sizeof mi; GetMonitorInfoW(hw ? MonitorFromWindow(hw, MONITOR_DEFAULTTONEAREST) : MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST), &mi);
    *r = g_rNoTb ? mi.rcWork : mi.rcMonitor;                 // рабочая область = без панели задач
    if (g_rScr < 0) { r->left = GetSystemMetrics(SM_XVIRTUALSCREEN); r->top = GetSystemMetrics(SM_YVIRTUALSCREEN); r->right = r->left + GetSystemMetrics(SM_CXVIRTUALSCREEN); r->bottom = r->top + GetSystemMetrics(SM_CYVIRTUALSCREEN); }
    else if (g_rScr > 0) { HMONITOR hm[8]; int n = Mons(hm); if (g_rScr <= n) { MONITORINFO m2; m2.cbSize = sizeof m2; if (GetMonitorInfoW(hm[g_rScr - 1], &m2)) *r = g_rNoTb ? m2.rcWork : m2.rcMonitor; } }
    if (areaOn) *r = area;                                    // выбранная область важнее настроек монитора
}
static void MonKey(wchar_t *k) {                             // ключ монитора, который будет снят (как в CalcCr): DISPLAYn или "all"
    HMONITOR m = NULL;
    if (areaOn) m = MonitorFromRect(&area, MONITOR_DEFAULTTONEAREST);          // у области свой монитор - он важнее выбора в меню и кнопки
    else if (g_rScr < 0) { lstrcpyW(k, L"all"); return; }
    else if (g_rScr > 0) { HMONITOR hm[8]; int n = Mons(hm); if (g_rScr <= n) m = hm[g_rScr - 1]; }
    if (!m) { POINT pt; GetCursorPos(&pt); m = hw ? MonitorFromWindow(hw, MONITOR_DEFAULTTONEAREST) : MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST); }
    MONITORINFOEXW mi; mi.cbSize = sizeof mi; k[0] = 0;
    if (GetMonitorInfoW(m, (MONITORINFO *)&mi)) { const wchar_t *d = mi.szDevice; if (d[0] == L'\\' && d[1] == L'\\' && d[2] == L'.' && d[3] == L'\\') d += 4; lstrcpynW(k, d, 24); }
    if (!k[0]) lstrcpyW(k, L"main");
}
static int MonIdx(HMONITOR m) { HMONITOR hm[8]; int n = Mons(hm); for (int i = 0; i < n; i++) if (hm[i] == m) return i + 1; return 0; }
static int AreaMon(void) { return areaOn && area.right > area.left ? MonIdx(MonitorFromRect(&area, MONITOR_DEFAULTTONEAREST)) : 0; }
static wchar_t ocKey[24];
static void OvApplyMon(void) { wchar_t k[24]; MonKey(k); OvPosApply(k); }
static BOOL aud, csOk;                                                                  // aud: кнопка работает как диктофон (запись звука в .m4a)
static DWORD WINAPI AudRec(LPVOID) {
    CoInitializeEx(NULL, COINIT_MULTITHREADED);
    BOOL mf = SUCCEEDED(MFStartup(MF_VERSION, MFSTARTUP_LITE)), started = FALSE;
    swr = NULL; aStream = -1; markN = 0;
    if (mf && AudSetup(AudioInit(TRUE))) {
        IMFAttributes *at = NULL; MFCreateAttributes(&at, 1);
        if (at) at->SetGUID(MF_TRANSCODE_CONTAINERTYPE, MFTranscodeContainerType_MPEG4);
        if (SUCCEEDED(MFCreateSinkWriterFromURL(path, NULL, at, &swr))) {
            AudStreams(g_rAk * 125);
            started = AudAny() && SUCCEEDED(swr->BeginWriting());
        }
        if (at) at->Release();
    }
    if (started) { QueryPerformanceFrequency(&fq); QueryPerformanceCounter(&t0); pauseAcc = 0; paused = 0; }
    okF = started; SetEvent(ev);
    if (started) AudioWorker(NULL);                                                     // пишет, пока не поднят stopF
    if (swr) { if (started) swr->Finalize(); swr->Release(); swr = NULL; }
    if (aclip) { aclip->Release(); aclip = NULL; } if (aclient) { aclient->Release(); aclient = NULL; } AudFree();
    if (mf) MFShutdown();
    CoUninitialize(); return 0;
}
static void StartAud(void) {
    if (!csOk) { InitializeCriticalSection(&cs); csOk = TRUE; }
    wchar_t d[MAX_PATH]; Dir(d); CreateDirectoryW(d, NULL);
    SYSTEMTIME st; GetLocalTime(&st);
    wsprintfW(fname, L"Audio_%04d-%02d-%02d_%02d-%02d-%02d.m4a", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    lstrcpynW(path, d, MAX_PATH); Cat(path, MAX_PATH, L"\\"); Cat(path, MAX_PATH, fname);
    stopF = 0; okF = 0; ev = CreateEventW(NULL, TRUE, FALSE, NULL);
    th = CreateThread(NULL, 0, AudRec, NULL, 0, NULL);
    if (th) WaitForSingleObject(ev, 8000);
    CloseHandle(ev); ev = NULL;
    if (!th || !okF) {
        if (th) { stopF = 1; WaitForSingleObject(th, 5000); CloseHandle(th); th = NULL; }
        DeleteFileW(path); Toast(Tr(L_REC_FAIL)); return;
    }
    recording = TRUE; Repaint();
}
/* --- маска на время записи области: всё вне области затемнено на ~10%; клики насквозь, в видео не попадает --- */
static HWND dimw; static RECT dimHole;
static LRESULT CALLBACK DimProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_ERASEBKGND: {
        HDC dc = (HDC)w; RECT all; GetClientRect(h, &all);
        HBRUSH bk = CreateSolidBrush(RGB(0, 0, 0)); FillRect(dc, &all, bk); DeleteObject(bk);
        HBRUSH key = CreateSolidBrush(RGB(255, 0, 255)); FillRect(dc, &dimHole, key); DeleteObject(key);        // "дырка" - прозрачный цвет окна
        return 1;
    }
    case WM_NCHITTEST: return HTTRANSPARENT;
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    }
    return DefWindowProcW(h, m, w, l);
}
static void DimStop(void) { if (dimw) { HWND h = dimw; dimw = NULL; DestroyWindow(h); } }
static void DimStart(const RECT *a) {
    DimStop();
    MONITORINFO mi; mi.cbSize = sizeof mi; if (!GetMonitorInfoW(MonitorFromRect(a, MONITOR_DEFAULTTONEAREST), &mi)) return;
    dimHole = *a; OffsetRect(&dimHole, -mi.rcMonitor.left, -mi.rcMonitor.top);
    RegClass(L"DKRecDim", DimProc, 0);
    dimw = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"DKRecDim", L"", WS_POPUP,
        mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top, NULL, NULL, g_inst, NULL);
    if (!dimw) return;
    SetWindowDisplayAffinity(dimw, 0x11);                          // WDA_EXCLUDEFROMCAPTURE: маска в видео не попадает
    SetLayeredWindowAttributes(dimw, RGB(255, 0, 255), 26, LWA_COLORKEY | LWA_ALPHA);     // 26/255 ~ 10%
    ShowWindow(dimw, SW_SHOWNOACTIVATE);
    if (hw) SetWindowPos(dimw, hw, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);   // маска под кнопкой записи
}
static void DimSync(void) { if (hw && !aud && areaOn) DimStart(&area); else DimStop(); }     // маска видна, пока есть кнопка записи и выбрана область
static void Start(void) {
    if (recording || !hw || ovBusy() || g_voiceSt) return;
    if (aud) { StartAud(); return; }
    CalcCr(&cr); ScanOv(); OvApplyMon();
    if (!csOk) { InitializeCriticalSection(&cs); csOk = TRUE; }
    paused = 0;
    cr.right -= (cr.right - cr.left) & 1; cr.bottom -= (cr.bottom - cr.top) & 1;     // H.264: чётные размеры
    wchar_t d[MAX_PATH]; Dir(d); CreateDirectoryW(d, NULL);
    SYSTEMTIME st; GetLocalTime(&st);
    wsprintfW(fname, L"Rec_%04d-%02d-%02d_%02d-%02d-%02d.mp4", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    lstrcpynW(path, d, MAX_PATH); Cat(path, MAX_PATH, L"\\"); Cat(path, MAX_PATH, fname);
    fps = g_rFps; stopF = 0; okF = 0; ev = CreateEventW(NULL, TRUE, FALSE, NULL);
    th = CreateThread(NULL, 0, Worker, NULL, 0, NULL);
    if (th) WaitForSingleObject(ev, 8000);
    CloseHandle(ev); ev = NULL;
    if (!th || !okF) {
        if (th) { stopF = 1; WaitForSingleObject(th, 5000); CloseHandle(th); th = NULL; }
        DeleteFileW(path); Toast(Tr(L_REC_FAIL)); return;
    }
    recording = TRUE; Repaint();
}
static void Pause(void) {
    if (!recording) return;
    if (!paused) { pauseStart = Now(); paused = 1; Mark(); }
    else { pauseAcc += Now() - pauseStart; paused = 0; }
    Repaint();
}
static void Stop(void) {
    if (!recording) return;
    if (paused) { pauseAcc += Now() - pauseStart; paused = 0; }
    stopF = 1; WaitForSingleObject(th, 20000); CloseHandle(th); th = NULL; recording = FALSE; Repaint();
    wchar_t m[160]; wsprintfW(m, Tr(aud ? L_REC_AUDSAVED : L_REC_SAVED), fname); Toast(m);
}
static void ShowSync(void);
static void MiniSync(void);
/* --- выбор области записи: затемнение монитора, рамка мышью, Shift - пропорции экрана --- */
static LRESULT CALLBACK SelProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    int W = selMon.right - selMon.left, H = selMon.bottom - selMon.top;
    switch (m) {
    case WM_ERASEBKGND: return 1;
    case WM_SETCURSOR: SetCursor(LoadCursorW(NULL, IDC_CROSS)); return TRUE;
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps);
        HDC md = CreateCompatibleDC(dc); HBITMAP hb = CreateCompatibleBitmap(dc, W, H); HGDIOBJ ob = SelectObject(md, hb);
        RECT all = {0, 0, W, H}; HBRUSH bk = CreateSolidBrush(RGB(0, 0, 0)); FillRect(md, &all, bk); DeleteObject(bk);
        if (selHas) {
            HBRUSH key = CreateSolidBrush(RGB(255, 0, 255)); FillRect(md, &selR, key); DeleteObject(key);     // "дырка" - прозрачный цвет окна
            HPEN pw = CreatePen(PS_INSIDEFRAME, 2, RGB(255, 255, 255)); HGDIOBJ op = SelectObject(md, pw), obr = SelectObject(md, GetStockObject(NULL_BRUSH));
            Rectangle(md, selR.left - 2, selR.top - 2, selR.right + 2, selR.bottom + 2); SelectObject(md, op); SelectObject(md, obr); DeleteObject(pw);
            wchar_t t[32]; wsprintfW(t, L"%d x %d", selR.right - selR.left, selR.bottom - selR.top);
            SetBkMode(md, TRANSPARENT); SetTextColor(md, RGB(255, 255, 255)); TextOutW(md, selR.left, selR.top > 20 ? selR.top - 20 : selR.bottom + 4, t, lstrlenW(t));
        }
        BitBlt(dc, 0, 0, W, H, md, 0, 0, SRCCOPY);
        SelectObject(md, ob); DeleteObject(hb); DeleteDC(md); EndPaint(h, &ps); return 0;
    }
    case WM_LBUTTONDOWN: selA.x = (short)LOWORD(l); selA.y = (short)HIWORD(l); selHas = FALSE; SetCapture(h); return 0;
    case WM_MOUSEMOVE:
        if (GetCapture() == h) {
            int x = (short)LOWORD(l), y = (short)HIWORD(l);
            if (x < 0) x = 0; if (y < 0) y = 0; if (x > W) x = W; if (y > H) y = H;
            int dx = x - selA.x, dy = y - selA.y, ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;
            if (w & MK_SHIFT) {                                          // пропорционально экрану: ширина/высота как у монитора
                int mw = ax, mh = ay; float asp = (float)W / H;
                if (ax < ay * asp) mw = (int)(ay * asp); else mh = (int)(ax / asp);
                int mxw = dx < 0 ? selA.x : W - selA.x, mxh = dy < 0 ? selA.y : H - selA.y;
                if (mw > mxw) { mw = mxw; mh = (int)(mw / asp); } if (mh > mxh) { mh = mxh; mw = (int)(mh * asp); }
                ax = mw; ay = mh; dx = dx < 0 ? -ax : ax; dy = dy < 0 ? -ay : ay;
            }
            selR.left = dx < 0 ? selA.x + dx : selA.x; selR.right = selR.left + ax; selR.top = dy < 0 ? selA.y + dy : selA.y; selR.bottom = selR.top + ay;
            selHas = TRUE; InvalidateRect(h, NULL, FALSE);
        }
        return 0;
    case WM_LBUTTONUP:
        if (GetCapture() == h) {
            ReleaseCapture();
            if (selHas && selR.right - selR.left >= 32 && selR.bottom - selR.top >= 32) {
                area = selR; OffsetRect(&area, selMon.left, selMon.top); areaOn = TRUE;
            } else areaOn = FALSE;                                       // простой клик без рамки - сбросить область
            DestroyWindow(h);
        }
        return 0;
    case WM_KEYDOWN: if (w == VK_ESCAPE) DestroyWindow(h); return 0;
    case WM_MBUTTONUP: DestroyWindow(h); return 0;                    // отмена выбора области - средняя кнопка
    case WM_DESTROY: selw = NULL; if (hw) { ShowWindow(hw, SW_SHOWNOACTIVATE); Repaint(); } MiniSync(); ShowSync(); return 0;     // область выбрана/сброшена - оверлеи пересчитываются
    }
    return DefWindowProcW(h, m, w, l);
}
static void SelectArea(void) {
    if (selw || recording || !hw) return;
    HMONITOR sm = NULL;                                                  // рамка рисуется на выбранном мониторе, иначе на мониторе кнопки
    if (g_rScr > 0) { HMONITOR hm[8]; int n = Mons(hm); if (g_rScr <= n) sm = hm[g_rScr - 1]; }
    if (!sm) sm = MonitorFromWindow(hw, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi; mi.cbSize = sizeof mi; GetMonitorInfoW(sm, &mi);
    selMon = mi.rcMonitor; selHas = FALSE;
    RegClass(L"DKRecSel", SelProc, 0);
    selw = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"DKRecSel", L"", WS_POPUP, selMon.left, selMon.top, selMon.right - selMon.left, selMon.bottom - selMon.top, NULL, NULL, g_inst, NULL);
    if (!selw) return;
    SetLayeredWindowAttributes(selw, RGB(255, 0, 255), 130, LWA_COLORKEY | LWA_ALPHA);
    ShowWindow(hw, SW_HIDE); MiniSync(); ShowWindow(selw, SW_SHOW); ForceFg(selw); SetFocus(selw);
}
/* --- оверлеи на экране ("Показывать на экране"): не попадают в запись, клики проходят насквозь --- */
/* --- подсветка курсора и кликов на экране, пока есть кнопка записи: окно идёт за курсором, клики проходят насквозь, в запись не попадает --- */
static HWND lw; static HDC ldc; static HBITMAP lhb; static void *lbits; static GpBitmap *lbmp; static GpGraphics *lg; static int LS; static ULONG_PTR ltok; static BOOL ltokOn;
static DWORD lvHit[3], lvUp[3]; static POINT lvPos[3], lvUpPos[3];
static void LivePaint(void) {
    if (!lg) return;
    POINT cp; GetCursorPos(&cp); int c = LS / 2; DWORD now = GetTickCount();
    GdipGraphicsClear(lg, 0);
    if (FX_HALO) FxHalo(lg, c, c, g_ioMouse[1] || g_ioMouse[2]);
    for (int k = 1; k <= 2; k++) {
        DWORD h = g_ioMHit[k], u = g_ioMUp[k];
        if (h != lvHit[k]) { lvHit[k] = h; lvPos[k] = cp; }
        if (u != lvUp[k]) { lvUp[k] = u; lvUpPos[k] = cp; }
        if (FX_RING && h) FxRing(lg, lvPos[k].x - cp.x + c, lvPos[k].y - cp.y + c, k, now - h);
        if (FX_UP && u) FxRelease(lg, lvUpPos[k].x - cp.x + c, lvUpPos[k].y - cp.y + c, k, now - u);
    }
    GdipFlush(lg, FlushIntentionSync);
    POINT pt = {cp.x - c, cp.y - c}, p0 = {0, 0}; SIZE sz = {LS, LS}; BLENDFUNCTION bf = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    UpdateLayeredWindow(lw, NULL, &pt, &sz, ldc, &p0, 0, &bf, ULW_ALPHA);
}
static LRESULT CALLBACK LiveProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_TIMER) { LivePaint(); return 0; }
    if (m == WM_NCHITTEST) return HTTRANSPARENT;
    if (m == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    return DefWindowProcW(h, m, w, l);
}
static void LiveStop(void) {
    if (lw) { HWND h = lw; lw = NULL; KillTimer(h, 1); DestroyWindow(h); }
    if (lg) { GdipDeleteGraphics(lg); lg = NULL; } if (lbmp) { GdipDisposeImage((GpImage *)lbmp); lbmp = NULL; }
    if (ldc) { DeleteDC(ldc); ldc = NULL; } if (lhb) { DeleteObject(lhb); lhb = NULL; }
    if (ltokOn) { GdiplusShutdown(ltok); ltokOn = FALSE; }
}
static void LiveStart(void) {
    LiveStop();
    if (!hw || aud || (!FX_HALO && !FX_RING)) return;
    GdiplusStartupInput in; if (GdiplusStartup(&ltok, &in, NULL) != Ok) return;
    ltokOn = TRUE;
    int R = (g_hlR > 10 + g_ringSz ? g_hlR : 10 + g_ringSz) + 8; LS = 2 * R;
    HDC sd = GetDC(NULL); BOOL ok = MkDib(sd, LS, LS, &ldc, &lhb, &lbits) && MkGp(lbits, LS, LS, PixelFormat32bppPARGB, &lbmp, &lg); ReleaseDC(NULL, sd);
    if (!ok) { LiveStop(); return; }
    RegClass(L"DKRecLive", LiveProc, 0);
    lw = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"DKRecLive", L"", WS_POPUP, 0, 0, LS, LS, NULL, NULL, g_inst, NULL);
    if (!lw) { LiveStop(); return; }
    SetWindowDisplayAffinity(lw, 0x11);                            // WDA_EXCLUDEFROMCAPTURE
    lvHit[1] = g_ioMHit[1]; lvHit[2] = g_ioMHit[2]; lvUp[1] = g_ioMUp[1]; lvUp[2] = g_ioMUp[2];
    LivePaint(); ShowWindow(lw, SW_SHOWNOACTIVATE); SetTimer(lw, 1, 15, NULL);
}
struct ShowW { HWND h; Ov o; HDC dc; HBITMAP hb; void *bits; GpBitmap *bmp; GpGraphics *g; int W, H, X, Y, dx, dy; };   // X,Y - точка привязки, dx,dy - поля камеры слева/сверху (окно больше изображения)
static ShowW sw[NOVL]; static int nsw; static ULONG_PTR stok; static BOOL stokOn;
static void ShowFree(void) {
    LiveStop(); DimStop();
    for (int i = 0; i < nsw; i++) {
        ShowW *s = &sw[i]; HWND h = s->h; s->h = NULL; if (h) DestroyWindow(h);
        if (s->g) GdipDeleteGraphics(s->g); if (s->bmp) GdipDisposeImage((GpImage *)s->bmp);
        if (s->dc) DeleteDC(s->dc); if (s->hb) DeleteObject(s->hb);
        OvFree(&s->o);
    }
    memset(sw, 0, sizeof sw); nsw = 0;
    if (stokOn) { GdiplusShutdown(stok); stokOn = FALSE; }
}
static void ShowPaint(ShowW *s) {
    GdipGraphicsClear(s->g, 0);
    DrawOv(s->g, &s->o, (float)s->dx, (float)s->dy, s->o.c->sc / 100.f, 0); GdipFlush(s->g, FlushIntentionSync);
    POINT pt = {s->X - s->dx, s->Y - s->dy}, p0 = {0, 0}; SIZE sz = {s->W, s->H}; BLENDFUNCTION bf = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    UpdateLayeredWindow(s->h, NULL, &pt, &sz, s->dc, &p0, 0, &bf, ULW_ALPHA);
}
static LRESULT CALLBACK ShowProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_TIMER) { for (int i = 0; i < nsw; i++) if (sw[i].h == h && sw[i].g) { ShowPaint(&sw[i]); break; } return 0; }
    if (m == WM_NCHITTEST) return HTTRANSPARENT;
    if (m == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    return DefWindowProcW(h, m, w, l);
}
static void ShowSync(void) {                                  // пересоздаёт окна по текущим настройкам (включены только режимом "на видео")
    ShowFree(); DimSync();
    if (ow || !hw) return;                                    // только пока кнопка записи на экране
    LiveStart();
    if (!g_rOvOn || !g_rShow) return;
    ScanOv();
    GdiplusStartupInput in; if (GdiplusStartup(&stok, &in, NULL) != Ok) return;
    stokOn = TRUE;
    RECT r; CalcCr(&r); OvApplyMon();
    RegClass(L"DKRecShow", ShowProc, 0);
    HDC sd = GetDC(NULL);
    for (int i = 0; i < npre && nsw < NOVL; i++) {
        OvCfg *c = OvCfgGet(pre[i].stem, FALSE); if (!c || c->mode != 1) continue;
        ShowW *s = &sw[nsw]; memset(s, 0, sizeof *s);
        if (!OvLoad(&pre[i], c, &s->o)) continue;
        OvDim(&s->o, c->sc / 100.f, &s->W, &s->H, &s->dx, &s->dy); if (s->W < 8) s->W = 8; if (s->H < 8) s->H = 8;
        s->X = r.left + MulDiv(r.right - r.left, c->x, 1000); s->Y = r.top + MulDiv(r.bottom - r.top, c->y, 1000);
        if (!MkDib(sd, s->W, s->H, &s->dc, &s->hb, &s->bits) || !MkGp(s->bits, s->W, s->H, PixelFormat32bppPARGB, &s->bmp, &s->g)) { nsw++; continue; }
        s->h = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"DKRecShow", L"", WS_POPUP, s->X - s->dx, s->Y - s->dy, s->W, s->H, NULL, NULL, g_inst, NULL);
        nsw++;
        if (!s->h) continue;
        SetWindowDisplayAffinity(s->h, 0x11);                  // WDA_EXCLUDEFROMCAPTURE: экранная копия в видео не попадает
        ShowPaint(s); ShowWindow(s->h, SW_SHOWNOACTIVATE); SetTimer(s->h, 1, 33, NULL);
    }
    ReleaseDC(NULL, sd);
}
/* --- настройка положения и масштаба: все включённые оверлеи сразу, у каждого своё окно; тянуть - перенос, углы / колесо - масштаб --- */
struct OvWin { HWND h; Ov o; OvCfg *c; int x, y; float sc; };         // x,y - левый верхний угол окна (у камеры окно шире изображения на поля под рамку и тень)
static OvCam ccLiveCam; static BOOL ccLiveOn; static wchar_t ccLiveStem[64];     // параметры, которые сейчас правятся в окне настройки камеры (редактор положения берёт их вживую)
static OvWin ocw[NOVL]; static int ncw; static RECT ocr; static ULONG_PTR otok; static int ocorner; static POINT odn; static RECT orc0, oirc;
static void OvPaint(int i) {
    OvWin *z = &ocw[i];
    int W, H, dx, dy; OvDim(&z->o, z->sc, &W, &H, &dx, &dy); if (W < 40) W = 40; if (H < 40) H = 40;
    HDC sd = GetDC(NULL), md = NULL; HBITMAP hb = NULL; void *bits = NULL; GpBitmap *bmp = NULL; GpGraphics *g = NULL;
    if (MkDib(sd, W, H, &md, &hb, &bits) && MkGp(bits, W, H, PixelFormat32bppPARGB, &bmp, &g)) {
        GdipGraphicsClear(g, 0x70101820);                                    // полупрозрачная подложка: за неё можно схватить
        DrawOv(g, &z->o, (float)dx, (float)dy, z->sc, 2);                                    // все клавиши показаны нажатыми - видна вся раскладка
        GpPen *pen = NULL; GpSolidFill *br = NULL, *tb = NULL, *lb = NULL;
        GdipCreatePen1(z->c->mode == 2 ? 0xFF34C759 : 0xFFFFFFFF, 2, UnitPixel, &pen); GdipCreateSolidFill(0xFFFF3B30, &br);
        GdipDrawRectangleI(g, pen, 1, 1, W - 3, H - 3);
        GdipFillRectangleI(g, br, 0, 0, 12, 12); GdipFillRectangleI(g, br, W - 12, 0, 12, 12); GdipFillRectangleI(g, br, 0, H - 12, 12, 12); GdipFillRectangleI(g, br, W - 12, H - 12, 12, 12);
        wchar_t nm[100]; if (z->c->mode == 2) wsprintfW(nm, L"%s [%s]", z->c->stem, Tr(L_REC_OV_TAG)); else lstrcpynW(nm, z->c->stem, 100);     // подпись: чей это оверлей
        GpFontFamily *ff = NULL; GpFont *f = NULL;
        GdipCreateFontFamilyFromName(L"Segoe UI", NULL, &ff);
        if (ff) GdipCreateFont(ff, 14, 1, UnitPixel, &f);
        if (f) {
            GdipCreateSolidFill(0xFFFFFFFF, &tb); GdipCreateSolidFill(0xD0101820, &lb);
            RectF lay(0, 0, 4000, 200), bb; GdipMeasureString(g, nm, -1, f, &lay, NULL, &bb, NULL, NULL);
            GdipFillRectangleI(g, lb, 16, 14, (int)bb.Width + 6, (int)bb.Height + 2);
            RectF tr(19, 15, bb.Width + 4, bb.Height); GdipDrawString(g, nm, -1, f, &tr, NULL, tb);
            GdipDeleteFont(f);
        }
        if (ff) GdipDeleteFontFamily(ff);
        if (tb) GdipDeleteBrush(tb); if (lb) GdipDeleteBrush(lb);
        GdipDeletePen(pen); GdipDeleteBrush(br); GdipFlush(g, FlushIntentionSync);
        POINT pt = {z->x, z->y}, ps0 = {0, 0}; SIZE sz = {W, H}; BLENDFUNCTION bf = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        UpdateLayeredWindow(z->h, sd, &pt, &sz, md, &ps0, 0, &bf, ULW_ALPHA);
    }
    if (g) GdipDeleteGraphics(g); if (bmp) GdipDisposeImage((GpImage *)bmp);
    if (md) DeleteDC(md); if (hb) DeleteObject(hb); ReleaseDC(NULL, sd);
}
static void OvSave(void) {
    int W = ocr.right - ocr.left, H = ocr.bottom - ocr.top; if (W < 1 || H < 1) return;
    for (int i = 0; i < ncw; i++) {
        OvWin *z = &ocw[i];
        int fw, fh, dx, dy; OvDim(&z->o, z->sc, &fw, &fh, &dx, &dy);       // в ini - точка привязки (само изображение), без полей
        z->c->x = MulDiv(z->x + dx - ocr.left, 1000, W); z->c->y = MulDiv(z->y + dy - ocr.top, 1000, H); z->c->sc = (int)(z->sc * 100 + 0.5f);
        OvCfgSave(z->c);
        OvPos *p = OvPosGet(z->c->stem, ocKey, TRUE);                       // и для этого монитора отдельно
        if (p) { p->x = z->c->x; p->y = z->c->y; p->sc = z->c->sc; wchar_t kk[100], vv[48]; wsprintfW(kk, L"%s|%s", z->c->stem, ocKey); wsprintfW(vv, L"%d,%d,%d", p->x, p->y, p->sc); IniSet(L"OverlayPos", kk, vv); }
    }
}
static void OvClose(void) {
    for (int i = 0; i < ncw; i++) { HWND h = ocw[i].h; ocw[i].h = NULL; if (h) DestroyWindow(h); OvFree(&ocw[i].o); }
    ncw = 0; ow = NULL; GdiplusShutdown(otok);
    if (hw) { ShowWindow(hw, SW_SHOWNOACTIVATE); Repaint(); MiniSync(); }
    ShowSync();
}
static LRESULT CALLBACK OvProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    int i = (int)GetWindowLongPtrW(h, GWLP_USERDATA) - 1;
    if (i < 0 || i >= ncw || ocw[i].h != h) return DefWindowProcW(h, m, w, l);
    OvWin *z = &ocw[i];
    switch (m) {
    case WM_ERASEBKGND: return 1;
    case WM_TIMER:                                                                   // живая камера в редакторе
        if (z->o.cam && ccLiveOn && GetCapture() != h && !lstrcmpiW(z->c->stem, ccLiveStem) && memcmp(z->o.cam, &ccLiveCam, sizeof(OvCam) - sizeof(int))) {     // этот пресет сейчас правится в окне настройки
            OvCam *c = z->o.cam; int fw, fh, dx, dy; OvDim(&z->o, z->sc, &fw, &fh, &dx, &dy); int ax = z->x + dx, ay = z->y + dy, src = c->src;     // привязка остаётся на месте
            if (lstrcmpW(c->dev, ccLiveCam.dev) || c->resW != ccLiveCam.resW || c->resH != ccLiveCam.resH) { CamSrcNs::Rel(src); src = CamSrcNs::Acq(ccLiveCam.dev, ccLiveCam.w, ccLiveCam.h, ccLiveCam.resW, ccLiveCam.resH); }
            *c = ccLiveCam; c->src = src; z->o.cw = c->w; z->o.ch = c->h;
            OvDim(&z->o, z->sc, &fw, &fh, &dx, &dy); z->x = ax - dx; z->y = ay - dy;
        }
        if (z->o.cam && GetCapture() != h) OvPaint(i);
        return 0;
    case WM_LBUTTONDOWN: {
        RECT r; GetClientRect(h, &r); int x = (short)LOWORD(l), y = (short)HIWORD(l), W = r.right, H = r.bottom;
        ocorner = 0;
        if (x < 16 && y < 16) ocorner = 1; else if (x > W - 16 && y < 16) ocorner = 2; else if (x < 16 && y > H - 16) ocorner = 3; else if (x > W - 16 && y > H - 16) ocorner = 4;
        SetWindowPos(h, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);     // выбранный оверлей наверх - видно, что кого перекрывает
        GetCursorPos(&odn); GetWindowRect(h, &orc0); oirc = orc0;
        if (z->o.cam) { int fw, fh, dx, dy; OvDim(&z->o, z->sc, &fw, &fh, &dx, &dy); oirc.left = orc0.left + dx; oirc.top = orc0.top + dy; oirc.right = oirc.left + (int)(z->o.cw * z->sc + 0.5f); oirc.bottom = oirc.top + (int)(z->o.ch * z->sc + 0.5f); }   // масштаб - по самому изображению, без полей
        SetCapture(h); return 0;
    }
    case WM_MOUSEMOVE:
        if (GetCapture() == h) {
            POINT p; GetCursorPos(&p);
            if (!ocorner) { z->x = orc0.left + p.x - odn.x; z->y = orc0.top + p.y - odn.y; SetWindowPos(h, NULL, z->x, z->y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE); }
            else {
                BOOL lf = ocorner == 1 || ocorner == 3, tp = ocorner == 1 || ocorner == 2;
                int ax = lf ? oirc.right : oirc.left, ay = tp ? oirc.bottom : oirc.top;
                int dx = p.x > ax ? p.x - ax : ax - p.x, dy = p.y > ay ? p.y - ay : ay - p.y;
                float s1 = (float)dx / z->o.cw, s2 = (float)dy / z->o.ch, s = s1 > s2 ? s1 : s2;
                if (s < 0.2f) s = 0.2f; if (s > 6.f) s = 6.f;
                z->sc = s; int W = (int)(z->o.cw * s + 0.5f), H = (int)(z->o.ch * s + 0.5f), fw, fh, px, py; OvDim(&z->o, s, &fw, &fh, &px, &py);
                z->x = (lf ? ax - W : ax) - px; z->y = (tp ? ay - H : ay) - py; OvPaint(i);
            }
        }
        return 0;
    case WM_LBUTTONUP: if (GetCapture() == h) ReleaseCapture(); return 0;
    case WM_MOUSEWHEEL: {                                                     // колесо приходит окну в фокусе - берём то, что под курсором
        POINT p; GetCursorPos(&p); HWND uh = WindowFromPoint(p); int j = i;
        for (int k = 0; k < ncw; k++) if (ocw[k].h == uh) j = k;
        OvWin *q = &ocw[j]; int fw, fh, dx, dy; OvDim(&q->o, q->sc, &fw, &fh, &dx, &dy); int ax = q->x + dx, ay = q->y + dy;    // точка привязки остаётся на месте
        q->sc *= (short)HIWORD(w) > 0 ? 1.05f : 1.f / 1.05f; if (q->sc < 0.2f) q->sc = 0.2f; if (q->sc > 6.f) q->sc = 6.f;
        OvDim(&q->o, q->sc, &fw, &fh, &dx, &dy); q->x = ax - dx; q->y = ay - dy; OvPaint(j); return 0;
    }
    case WM_MBUTTONUP: OvSave(); OvClose(); return 0;                    // готово - средняя кнопка (или Enter)
    case WM_KEYDOWN: if (w == VK_RETURN) { OvSave(); OvClose(); } else if (w == VK_ESCAPE) OvClose(); return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
static void OvConfig(const wchar_t *force = NULL) {      // force - пресет, который включить в редактор, даже если он выключен (настройка камеры)
    if (ow || recording) return;
    ScanOv();
    GdiplusStartupInput in;
    if (GdiplusStartup(&otok, &in, NULL) != Ok) { Toast(Tr(L_D_GDIFAIL)); return; }
    ShowFree(); CalcCr(&ocr); OvApplyMon(); MonKey(ocKey); ncw = 0; memset(ocw, 0, sizeof ocw);
    RegClass(L"DKRecOv", OvProc, 0);
    for (int i = 0; i < npre && ncw < NOVL; i++) {
        OvCfg *c = OvCfgGet(pre[i].stem, FALSE); BOOL fc = force && !lstrcmpiW(force, pre[i].stem); if (fc && !c) c = OvCfgGet(pre[i].stem, TRUE);
        if (!c || (!c->mode && !fc)) continue;
        OvWin *z = &ocw[ncw];
        if (!OvLoad(&pre[i], c, &z->o)) continue;
        z->c = c; z->sc = c->sc / 100.f; { int fw, fh, dx, dy; OvDim(&z->o, z->sc, &fw, &fh, &dx, &dy); z->x = ocr.left + MulDiv(ocr.right - ocr.left, c->x, 1000) - dx; z->y = ocr.top + MulDiv(ocr.bottom - ocr.top, c->y, 1000) - dy; }
        z->h = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"DKRecOv", L"", WS_POPUP, z->x, z->y, 100, 100, NULL, NULL, g_inst, NULL);
        if (!z->h) { OvFree(&z->o); continue; }
        SetWindowLongPtrW(z->h, GWLP_USERDATA, ncw + 1); ncw++;
    }
    if (!ncw) { GdiplusShutdown(otok); ShowSync(); Toast(Tr(L_REC_OV_NOSEL)); return; }
    ow = ocw[0].h;
    if (hw) { ShowWindow(hw, SW_HIDE); MiniSync(); }
    for (int i = 0; i < ncw; i++) { OvPaint(i); ShowWindow(ocw[i].h, SW_SHOW); if (ocw[i].o.cam) SetTimer(ocw[i].h, 1, 100, NULL); }
    ForceFg(ocw[ncw - 1].h); SetFocus(ocw[ncw - 1].h); Toast(Tr(L_REC_OV_HINT));
}
static HMONITOR dragMon;
static HMENU Menu(void); static void Cmd(int c); static void LvSync(void); static void MiniSync(void); static void PopupMenu(HWND h); static void ScbSync(void); static void ScbRefresh(void);
static HWND gwh, xwh; static int bSide = 1, mGS, mXS, bGX, bGY;      // шестерёнка (настройки) и крестик (выход) рядом с кнопкой записи
static void SavePos(void) {
    RECT r; if (!hw || !GetWindowRect(hw, &r)) return;
    wchar_t v[32]; wsprintfW(v, L"%d,%d", r.left, r.top); IniSet(L"Record", L"Pos", v); g_rPos[0] = r.left; g_rPos[1] = r.top;
}
static LRESULT CALLBACK Proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); RECT r; GetClientRect(h, &r); int S = r.right;
        HBRUSH bg = CreateSolidBrush(RGB(32, 33, 36)); FillRect(dc, &r, bg); DeleteObject(bg);
        HPEN pw = CreatePen(PS_SOLID, 2, RGB(255, 255, 255)); HBRUSH red = CreateSolidBrush(RGB(255, 59, 48));
        HGDIOBJ op = SelectObject(dc, pw), ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
        Ellipse(dc, 2, 2, S - 2, S - 2);
        SelectObject(dc, GetStockObject(NULL_PEN)); SelectObject(dc, red);
        if (recording && paused) { RoundRect(dc, S * 32 / 100, S * 30 / 100, S * 45 / 100, S * 70 / 100 + 1, 3, 3); RoundRect(dc, S * 55 / 100, S * 30 / 100, S * 68 / 100 + 1, S * 70 / 100 + 1, 3, 3); }
        else if (recording) { RoundRect(dc, S * 28 / 100, S * 28 / 100, S * 72 / 100 + 1, S * 72 / 100 + 1, S / 10, S / 10); BtnGlyph(dc, S, aud ? 2 : 0); }
        else { Ellipse(dc, S * 24 / 100, S * 24 / 100, S * 76 / 100 + 1, S * 76 / 100 + 1); BtnGlyph(dc, S, aud ? 2 : 0); }
        SelectObject(dc, op); SelectObject(dc, ob); DeleteObject(pw); DeleteObject(red);
        if (areaOn && !recording && !aud) { HPEN pa = CreatePen(PS_SOLID, 1, RGB(255, 255, 255)); HGDIOBJ o1 = SelectObject(dc, pa), o2 = SelectObject(dc, GetStockObject(NULL_BRUSH)); Rectangle(dc, S * 62 / 100, S * 62 / 100, S * 86 / 100, S * 82 / 100); SelectObject(dc, o1); SelectObject(dc, o2); DeleteObject(pa); }
        EndPaint(h, &ps); return 0;
    }
    case WM_LBUTTONDOWN: { GetCursorPos(&dn); RECT r; GetWindowRect(h, &r); wp.x = r.left; wp.y = r.top; moved = FALSE; dragMon = MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST); SetCapture(h); return 0; }
    case WM_MOUSEMOVE:
        if (GetCapture() == h) {
            POINT p; GetCursorPos(&p);
            if (!moved && (p.x - dn.x) * (p.x - dn.x) + (p.y - dn.y) * (p.y - dn.y) > 36) moved = TRUE;
            if (moved) {
                SetWindowPos(h, NULL, wp.x + p.x - dn.x, wp.y + p.y - dn.y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE); LvSync();
                HMONITOR cm = MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST);
                if (cm != dragMon) { dragMon = cm; if (!recording && g_rScr == 0 && g_rShow && !aud) ShowSync(); }     // оверлеи на экране прыгают за кнопкой на другой монитор
            }
        }
        return 0;
    case WM_LBUTTONUP:
        if (GetCapture() == h) {
            ReleaseCapture();
            if (moved) SavePos(); else if (recording) { BOOL c = (w & MK_CONTROL) != 0; if (paused ? c : !c) Stop(); else Pause(); }
            else if ((w & MK_SHIFT) && !aud) SelectArea(); else Start();
        }
        return 0;
    case WM_RBUTTONUP: PopupMenu(h); return 0;                       // правый клик - меню настроек записи
    case WM_MBUTTONUP: DestroyWindow(h); return 0;                   // средний клик - закрыть (стоп и выход)
    case WM_DESTROY: Stop(); aud = FALSE; SavePos(); hw = NULL; LvSync(); ShowFree(); return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
static void PopupMenu(HWND h) {                                       // меню настроек записи: правый клик и шестерёнка
    POINT p; GetCursorPos(&p); ForceFg(h);
    HMENU mn = Menu(); int c = (int)TrackPopupMenu(mn, TPM_RETURNCMD | TPM_RIGHTBUTTON, p.x, p.y, 0, h, NULL);
    DestroyMenu(mn); PostMessageW(h, WM_NULL, 0, 0); if (c) Cmd(c);
}
/* --- уровни звука справа от кнопки: по столбику на дорожку (микрофон и Track2..4), пока кнопка на экране; меряем пик устройства, запись не нужна --- */
struct LvSrc { IAudioMeterInformation *mt; IAudioClient *cl; float v; };
static HWND lvw; static LvSrc lvs[4]; static int lvn, lvTick; static wchar_t lvSig[420];
static void LvFree(void) {
    for (int i = 0; i < lvn; i++) { if (lvs[i].cl) { lvs[i].cl->Stop(); lvs[i].cl->Release(); } if (lvs[i].mt) lvs[i].mt->Release(); }
    memset(lvs, 0, sizeof lvs); lvn = 0; lvSig[0] = 0;
}
static LRESULT CALLBACK LvProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_ERASEBKGND: return 1;
    case WM_NCHITTEST: return HTTRANSPARENT;
    case WM_TIMER: {
        BOOL ch = FALSE;
        for (int i = 0; i < lvn; i++) {
            float p = 0, q, v, o = lvs[i].v; if (lvs[i].mt) lvs[i].mt->GetPeakValue(&p);
            q = 1.f - p; q *= q; v = 1.f - q * q;                   // пик речи мал - чуть растягиваем шкалу
            lvs[i].v = v > o ? v : o * 0.86f; if ((int)(lvs[i].v * 60) != (int)(o * 60)) ch = TRUE;
        }
        if (ch) InvalidateRect(h, NULL, FALSE);
        if (++lvTick >= 10) { lvTick = 0; LvSync(); }               // подхватить смену настроек и показ кнопки
        return 0;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); RECT r; GetClientRect(h, &r); int W = r.right, H = r.bottom;
        HBRUSH bg = CreateSolidBrush(RGB(32, 33, 36)), tr = CreateSolidBrush(RGB(58, 59, 63)), gr = CreateSolidBrush(RGB(52, 199, 89)), ye = CreateSolidBrush(RGB(255, 204, 0)), rd = CreateSolidBrush(RGB(255, 59, 48));
        FillRect(dc, &r, bg);
        int gap = H / 16 < 2 ? 2 : H / 16, pad = gap + 1, n = lvn ? lvn : 1, bw = (W - 2 * pad - (n - 1) * gap) / n, top = pad + 1, ht = H - 2 * top;
        for (int i = 0; i < lvn; i++) {
            int x = pad + i * (bw + gap), fh = (int)(lvs[i].v * ht); RECT s = {x, top, x + bw, top + ht}; FillRect(dc, &s, tr);
            for (int y = 0; y < fh; y++) {                          // зелёный до 70 %, жёлтый до 90 %, дальше красный
                int pc = y * 100 / ht; RECT t = {x, top + ht - 1 - y, x + bw, top + ht - y}; FillRect(dc, &t, pc < 70 ? gr : pc < 90 ? ye : rd);
            }
        }
        DeleteObject(bg); DeleteObject(tr); DeleteObject(gr); DeleteObject(ye); DeleteObject(rd);
        EndPaint(h, &ps); return 0;
    }
    case WM_DESTROY: KillTimer(h, 1); LvFree(); lvw = NULL; return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
static void LvSync(void) {
    if (!hw) { if (lvw) DestroyWindow(lvw); MiniSync(); return; }
    wchar_t sp[4][100], sig[420]; int n = 0; sig[0] = 0;
    BOOL off = g_rMic[0] == L'-' && !g_rMic[1];
    if (g_rLvl) {
        if (aud || !off) { lstrcpyW(sp[n], L"mic:"); if (!off) Cat(sp[n], 100, g_rMic); n++; }
        for (int i = 0; i < 3; i++) if (g_rTrk[i][0]) lstrcpynW(sp[n++], g_rTrk[i], 100);
        for (int i = 0; i < n; i++) { Cat(sig, 420, sp[i]); Cat(sig, 420, L"|"); }
    }
    RECT r; GetWindowRect(hw, &r); int S = r.bottom - r.top, gap = S / 16 < 2 ? 2 : S / 16, bw = S / 7 < 6 ? 6 : S / 7;
    int W = n ? 2 * (gap + 1) + n * bw + (n - 1) * gap : 0;
    int GS = S * 72 / 100; if (GS < 32) GS = 32;
    int XS = S * 34 / 100; if (XS < 12) XS = 12;
    MONITORINFO mi; mi.cbSize = sizeof mi; GetMonitorInfoW(MonitorFromWindow(hw, MONITOR_DEFAULTTONEAREST), &mi);
    int need = r.right + gap + W + (W ? gap : 0) + GS;                                   // справа: кнопка, столбики, шестерёнка
    bSide = need > mi.rcMonitor.right ? -1 : 1;                                          // не влезает - всё левее кнопки (шестерёнка дальше всех)
    bGX = bSide > 0 ? r.right + gap + (W ? W + gap : 0) : r.left - gap - GS;
    bGY = r.top + S / 2 - (GS - XS) / 2;                                                 // шестерёнка с крестиком над ней по центру кнопки записи
    if (!n) { if (lvw) DestroyWindow(lvw); MiniSync(); return; }
    if (lstrcmpW(sig, lvSig)) {
        LvFree(); lstrcpyW(lvSig, sig);
        IMMDeviceEnumerator *en = NULL;
        if (SUCCEEDED(CoCreateInstance(CLSID_MMDeviceEnumerator, NULL, CLSCTX_ALL, IID_IMMDeviceEnumerator, (void **)&en))) {
            for (int i = 0; i < n; i++) {
                BOOL sys = sp[i][0] == L's'; const wchar_t *name = sp[i]; while (*name && *name != L':') name++; if (*name == L':') name++;
                IMMDevice *d = FindDev(en, sys ? eRender : eCapture, name); LvSrc *s = &lvs[lvn++];
                if (!d) continue;
                d->Activate(IID_IAudioMeterInformation, CLSCTX_ALL, NULL, (void **)&s->mt);
                if (!sys && SUCCEEDED(d->Activate(IID_IAudioClient, CLSCTX_ALL, NULL, (void **)&s->cl))) {   // у микрофона пик есть, только пока из него кто-то читает
                    WAVEFORMATEX *wf = NULL;
                    if (FAILED(s->cl->GetMixFormat(&wf)) || FAILED(s->cl->Initialize(AUDCLNT_SHAREMODE_SHARED, 0, 10000000, 0, wf, NULL)) || FAILED(s->cl->Start())) { s->cl->Release(); s->cl = NULL; }
                    if (wf) CoTaskMemFree(wf);
                }
                d->Release();
            }
            en->Release();
        }
    }
    int x = bSide > 0 ? r.right + gap : bGX - gap - W;                                  // столбики сразу у кнопки, шестерёнка дальше
    if (!IsWindowVisible(hw)) { if (lvw) ShowWindow(lvw, SW_HIDE); MiniSync(); return; }
    BOOL fresh = !lvw;
    if (fresh) {
        RegClass(L"DKRecLvl", LvProc, 0);
        lvw = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"DKRecLvl", L"", WS_POPUP, x, r.top, W, S, NULL, NULL, g_inst, NULL);
        if (!lvw) { MiniSync(); return; }
        SetWindowDisplayAffinity(lvw, 0x11);                     // в видео не попадает
        SetWindowRgn(lvw, CreateRoundRectRgn(0, 0, W + 1, S + 1, 8, 8), TRUE);
        SetTimer(lvw, 1, 40, NULL);
    } else {
        RECT c; GetWindowRect(lvw, &c);
        if (c.right - c.left != W || c.bottom - c.top != S) SetWindowRgn(lvw, CreateRoundRectRgn(0, 0, W + 1, S + 1, 8, 8), TRUE);
    }
    SetWindowPos(lvw, HWND_TOPMOST, x, r.top, W, S, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    InvalidateRect(lvw, NULL, FALSE);
    MiniSync();
}
/* --- шестерёнка (меню настроек) и крестик (выход) у кнопки записи: свои окна, в запись не попадают --- */
static ULONG_PTR mtok; static BOOL mtokOn;
static void MiniGp(void) { if (!mtokOn) { GdiplusStartupInput in; if (GdiplusStartup(&mtok, &in, NULL) == Ok) mtokOn = TRUE; } }
static LRESULT CALLBACK MiniProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    int k = (int)GetWindowLongPtrW(h, GWLP_USERDATA);
    switch (m) {
    case WM_ERASEBKGND: return 1;
    case WM_SETCURSOR: SetCursor(LoadCursorW(NULL, IDC_HAND)); return TRUE;
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); RECT r; GetClientRect(h, &r); int W = r.right, H = r.bottom, c = W / 2;
        HBRUSH bg = CreateSolidBrush(RGB(32, 33, 36)); FillRect(dc, &r, bg); DeleteObject(bg);
        HPEN pb = CreatePen(PS_SOLID, 1, RGB(80, 82, 88)), pw = CreatePen(PS_SOLID, 2, RGB(240, 240, 240));
        HGDIOBJ op = SelectObject(dc, pb), ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
        Ellipse(dc, 0, 0, W, H);                                                     // ободок
        SelectObject(dc, pw);
        if (k == 2) {                                                                // крестик
            int a = W / 4;
            MoveToEx(dc, a, a, NULL); LineTo(dc, W - a, H - a);
            MoveToEx(dc, W - a - 1, a, NULL); LineTo(dc, a - 1, H - a);
        } else {                                                                     // шестерёнка: контур из 8 зубьев, как в настройках Windows
            static const short gp[][2] = {
                { 231, 96 }, { 240, 69 }, { 305, 54 }, { 305, -54 },
                { 240, -69 }, { 231, -96 }, { 219, -121 }, { 254, -178 },
                { 178, -254 }, { 121, -219 }, { 96, -231 }, { 69, -240 },
                { 54, -305 }, { -54, -305 }, { -69, -240 }, { -96, -231 },
                { -121, -219 }, { -178, -254 }, { -254, -178 }, { -219, -121 },
                { -231, -96 }, { -240, -69 }, { -305, -54 }, { -305, 54 },
                { -240, 69 }, { -231, 96 }, { -219, 121 }, { -254, 178 },
                { -178, 254 }, { -121, 219 }, { -96, 231 }, { -69, 240 },
                { -54, 305 }, { 54, 305 }, { 69, 240 }, { 96, 231 },
                { 121, 219 }, { 178, 254 }, { 254, 178 }, { 219, 121 } };
            MiniGp();
            GpGraphics *mg = NULL;
            if (mtokOn && GdipCreateFromHDC(dc, &mg) == Ok && mg) {
                GdipSetSmoothingMode(mg, SmoothingModeAntiAlias);
                GpPen *mp = NULL;
                if (GdipCreatePen1(0xFFF2F2F2, 1.5f, UnitPixel, &mp) == Ok && mp) {
                    GdipSetPenLineJoin(mp, LineJoinRound);
                    int IS = W * 85 / 100;                                   // значок мельче кружка
                    PointF q[40];
                    for (int i = 0; i < 40; i++) { q[i].X = (float)(c + MulDiv(gp[i][0], IS, 1000)); q[i].Y = (float)(c + MulDiv(gp[i][1], IS, 1000)); }
                    GdipDrawPolygon(mg, mp, q, 40);
                    float rh = IS * 0.125f;
                    GdipDrawEllipse(mg, mp, c - rh, c - rh, rh * 2, rh * 2);
                    GdipDeletePen(mp);
                }
                GdipDeleteGraphics(mg);
            }
        }
        SelectObject(dc, op); SelectObject(dc, ob); DeleteObject(pb); DeleteObject(pw);
        EndPaint(h, &ps); return 0;
    }
    case WM_LBUTTONUP:
        if (k == 2) { if (hw) DestroyWindow(hw); }                                   // выход из записи/диктофона
        else if (hw) PopupMenu(hw);
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
static void MiniSync(void) {
    if (!hw) {
        if (gwh) { HWND t = gwh; gwh = NULL; DestroyWindow(t); }
        if (xwh) { HWND t = xwh; xwh = NULL; DestroyWindow(t); }
        ScbSync(); return;
    }
    RECT r; if (!GetWindowRect(hw, &r)) return;
    int S = r.bottom - r.top;
    int GS = S * 72 / 100; if (GS < 32) GS = 32;                         // шестерёнка на 60% крупнее прежней
    int XS = S * 34 / 100; if (XS < 12) XS = 12;
    if ((gwh || xwh) && (GS != mGS || XS != mXS)) { if (gwh) { HWND t = gwh; gwh = NULL; DestroyWindow(t); } if (xwh) { HWND t = xwh; xwh = NULL; DestroyWindow(t); } }
    if (!gwh || !xwh) {
        RegClass(L"DKRecMini", MiniProc, 0);
        if (!gwh) {
            gwh = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"DKRecMini", L"", WS_POPUP, 0, 0, GS, GS, NULL, NULL, g_inst, NULL);
            if (gwh) { SetWindowLongPtrW(gwh, GWLP_USERDATA, 1); SetWindowDisplayAffinity(gwh, 0x11); SetWindowRgn(gwh, CreateEllipticRgn(0, 0, GS + 1, GS + 1), TRUE); }
        }
        if (!xwh) {
            xwh = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"DKRecMini", L"", WS_POPUP, 0, 0, XS, XS, NULL, NULL, g_inst, NULL);
            if (xwh) { SetWindowLongPtrW(xwh, GWLP_USERDATA, 2); SetWindowDisplayAffinity(xwh, 0x11); SetWindowRgn(xwh, CreateEllipticRgn(0, 0, XS + 1, XS + 1), TRUE); }
        }
        mGS = GS; mXS = XS;
    }
    BOOL vis = IsWindowVisible(hw) != FALSE;
    MONITORINFO mi; mi.cbSize = sizeof mi; GetMonitorInfoW(MonitorFromWindow(hw, MONITOR_DEFAULTTONEAREST), &mi);
    int gx = bGX, gy = bGY;
    int xx = gx + GS - XS, xy = gy - XS;                                 // крестик над шестерёнкой
    if (xy < mi.rcMonitor.top) xy = mi.rcMonitor.top;
    UINT fl = SWP_NOACTIVATE | SWP_NOZORDER | (vis ? SWP_SHOWWINDOW : SWP_HIDEWINDOW);
    if (gwh) SetWindowPos(gwh, NULL, gx, gy, GS, GS, fl);
    if (xwh) SetWindowPos(xwh, NULL, xx, xy, XS, XS, fl);
    ScbSync();
}
static void OpenMode(BOOL a) {                                    // a: диктофон; повторный вызов - старт, потом стоп; другой режим - переключает кнопку
    if (recording) { Stop(); return; }
    if (hw) { if (aud != a) { aud = a; Repaint(); LvSync(); if (a) ShowFree(); else ShowSync(); if (g_cmdGo) Start(); } else Start(); return; }
    aud = a;
    POINT pt; GetCursorPos(&pt);
    MONITORINFO mi; mi.cbSize = sizeof mi; GetMonitorInfoW(MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST), &mi);
    int S = MulDiv(48, GetDpiForSystem(), 96), x = mi.rcMonitor.right - S - S / 2, y = mi.rcMonitor.top + S / 2;
    POINT sp = {g_rPos[0], g_rPos[1]};
    if (g_rPos[0] != -99999 && MonitorFromPoint(sp, MONITOR_DEFAULTTONULL)) { x = g_rPos[0]; y = g_rPos[1]; }
    RegClass(L"DKRec", Proc, 0);
    hw = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"DKRec", L"", WS_POPUP, x, y, S, S, NULL, NULL, g_inst, NULL);
    if (!hw) return;
    SetWindowRgn(hw, CreateEllipticRgn(0, 0, S + 1, S + 1), TRUE);
    SetWindowDisplayAffinity(hw, 0x11);                      // WDA_EXCLUDEFROMCAPTURE: кнопка не попадает в видео
    ShowWindow(hw, SW_SHOWNOACTIVATE); LvSync();
    if (!aud) ShowSync();
    if (g_cmdGo) Start();                                           // голосовая команда: сразу начать запись
}
static void Open(void) { OpenMode(FALSE); }
static void OpenAudio(void) { OpenMode(TRUE); }
static wchar_t micList[16][80];
static wchar_t rndList[16][80];
static void EscAmp(const wchar_t *s, wchar_t *e, int max) { int o = 0; for (int j = 0; s[j] && o < max - 2; j++) { if (s[j] == L'&') e[o++] = L'&'; e[o++] = s[j]; } e[o] = 0; }
static HMENU MicMenu(void) {
    HMENU m = CreatePopupMenu(); BOOL off = g_rMic[0] == L'-' && !g_rMic[1], def = !g_rMic[0]; int nm = 0, nr = 0;
    AppendMenuW(m, MF_STRING | (def ? MF_CHECKED : 0), 30, Tr(L_REC_MICDEF));
    AppendMenuW(m, MF_STRING | (off ? MF_CHECKED : 0), 31, Tr(L_REC_MICOFF));
    IMMDeviceEnumerator *en = NULL; IMMDeviceCollection *col = NULL; UINT n = 0;
    if (SUCCEEDED(CoCreateInstance(CLSID_MMDeviceEnumerator, NULL, CLSCTX_ALL, IID_IMMDeviceEnumerator, (void **)&en))) {
        if (SUCCEEDED(en->EnumAudioEndpoints(eCapture, DEVICE_STATE_ACTIVE, &col))) {
            col->GetCount(&n); if (n) AppendMenuW(m, MF_SEPARATOR, 0, NULL);
            for (UINT i = 0; i < n && nm < 16; i++) {
                IMMDevice *d = NULL; IPropertyStore *ps = NULL; PROPVARIANT pv; PropVariantInit(&pv);
                if (SUCCEEDED(col->Item(i, &d)) && SUCCEEDED(d->OpenPropertyStore(STGM_READ, &ps)) && SUCCEEDED(ps->GetValue(kFriendly, &pv)) && pv.vt == VT_LPWSTR) {
                    lstrcpynW(micList[nm], pv.pwszVal, 80);
                    wchar_t e[170]; int o = 0; for (int j = 0; micList[nm][j] && o < 160; j++) { if (micList[nm][j] == L'&') e[o++] = L'&'; e[o++] = micList[nm][j]; } e[o] = 0;
                    AppendMenuW(m, MF_STRING | (!lstrcmpW(g_rMic, micList[nm]) ? MF_CHECKED : 0), 32 + nm, e); nm++;
                }
                PropVariantClear(&pv); if (ps) ps->Release(); if (d) d->Release();
            }
            col->Release();
        }
        col = NULL; n = 0;
        if (SUCCEEDED(en->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &col))) {            // устройства вывода - для записи системного звука (loopback)
            col->GetCount(&n);
            for (UINT i = 0; i < n && nr < 16; i++) {
                IMMDevice *d = NULL; IPropertyStore *ps = NULL; PROPVARIANT pv; PropVariantInit(&pv);
                if (SUCCEEDED(col->Item(i, &d)) && SUCCEEDED(d->OpenPropertyStore(STGM_READ, &ps)) && SUCCEEDED(ps->GetValue(kFriendly, &pv)) && pv.vt == VT_LPWSTR) { lstrcpynW(rndList[nr], pv.pwszVal, 80); nr++; }
                PropVariantClear(&pv); if (ps) ps->Release(); if (d) d->Release();
            }
            col->Release();
        }
        en->Release();
    }
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    for (int t = 0; t < 3; t++) {                                                              // дорожки 2-4: нет / системный звук / устройство
        HMENU sm = CreatePopupMenu(); const wchar_t *sp = g_rTrk[t]; wchar_t e[200], e2[170], lab[96];
        AppendMenuW(sm, MF_STRING | (!sp[0] ? MF_CHECKED : 0), 1100 + t * 60, Tr(L_REC_TRK_OFF));
        AppendMenuW(sm, MF_STRING | (!lstrcmpW(sp, L"sys") ? MF_CHECKED : 0), 1100 + t * 60 + 1, Tr(L_REC_TRK_SYS));
        for (int j = 0; j < nr; j++) {
            wchar_t full[100]; wsprintfW(full, L"sys:%s", rndList[j]); EscAmp(rndList[j], e2, 170); wsprintfW(e, Tr(L_REC_TRK_SYSN), e2);
            AppendMenuW(sm, MF_STRING | (!lstrcmpW(sp, full) ? MF_CHECKED : 0), 1100 + t * 60 + 2 + j, e);
        }
        for (int j = 0; j < nm; j++) {
            wchar_t full[100]; wsprintfW(full, L"mic:%s", micList[j]); EscAmp(micList[j], e2, 170); wsprintfW(e, Tr(L_REC_TRK_MIC), e2);
            AppendMenuW(sm, MF_STRING | (!lstrcmpW(sp, full) ? MF_CHECKED : 0), 1100 + t * 60 + 18 + j, e);
        }
        wsprintfW(lab, Tr(L_REC_TRK), t + 2);
        if (sp[0]) { int o = lstrlenW(lab); lab[o] = L' '; lab[o + 1] = 0x2713; lab[o + 2] = 0; }
        AppendMenuW(m, MF_POPUP, (UINT_PTR)sm, lab);
    }
    AppendMenuW(m, MF_STRING | (g_rBeep ? MF_CHECKED : 0), 1090, Tr(L_REC_BEEP));
    AppendMenuW(m, MF_STRING | (g_rLvl ? MF_CHECKED : 0), 1091, Tr(L_REC_LVL));
    return m;
}
/* --- окно настроек курсора и кликов: предпросмотр, размеры кнопками -/+, цвета; всё сразу пишется в ini --- */
static HWND fxw; static ULONG_PTR fxtok;
static const int kFxLo[4] = {8, 5, 150, 12}, kFxHi[4] = {80, 80, 1500, 120}, kFxSt[4] = {2, 5, 50, 4};
static int *FxVal(int i) { return i == 0 ? &g_hlR : i == 1 ? &g_hlA : i == 2 ? &g_ringMs : &g_ringSz; }
static const wchar_t *const kFxKey[4] = {L"HighlightRadius", L"HighlightOpacity", L"ClickMs", L"ClickSize"};
static const wchar_t *FxLab(int i) { return Tr(i == 0 ? L_FX_R : i == 1 ? L_FX_A : i == 2 ? L_FX_MS : L_FX_SZ); }
static DWORD *FxCol(int i) { return i == 0 ? &g_hlCol : i == 1 ? &g_clL : &g_clR; }
static const wchar_t *const kFxColKey[3] = {L"HighlightColor", L"ClickColorLeft", L"ClickColorRight"};
static COLORREF FxRgb(DWORD c) { return RGB((c >> 16) & 255, (c >> 8) & 255, c & 255); }
static const RECT kFxPrev = {10, 10, 320, 110}, kFxRows = {0, 150, 215, 290}, kFxSw = {0, 322, 340, 330};
static LRESULT CALLBACK FxProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps);
        int PW = kFxPrev.right - kFxPrev.left, PH = kFxPrev.bottom - kFxPrev.top;
        HDC md = CreateCompatibleDC(dc); HBITMAP hb = CreateCompatibleBitmap(dc, PW, PH); HGDIOBJ ob = SelectObject(md, hb);
        RECT all = {0, 0, PW, PH}; HBRUSH bk = CreateSolidBrush(RGB(38, 42, 50)); FillRect(md, &all, bk); DeleteObject(bk);
        GpGraphics *g = NULL; GdipCreateFromHDC(md, &g);
        DWORD ph = GetTickCount() % 2400; int cy = PH / 2, cx = ph < 1200 ? PW / 3 : PW * 2 / 3, k = ph < 1200 ? 1 : 2; DWORD age = ph % 1200 > 300 ? ph % 1200 - 300 : 0xFFFF;
        if (g) {
            if (g_rFx) FxHalo(g, cx, cy, age < 120);
            if (g_ringOn && age != 0xFFFF) FxRing(g, cx, cy, k, age);
            if (g_ringOn && g_ringUp && ph % 1200 > 700) FxRelease(g, cx, cy, k, ph % 1200 - 700);
            GdipDeleteGraphics(g);
        }
        DrawIconEx(md, cx, cy, LoadCursorW(NULL, IDC_ARROW), 0, 0, 0, NULL, DI_NORMAL);
        BitBlt(dc, kFxPrev.left, kFxPrev.top, PW, PH, md, 0, 0, SRCCOPY);
        SelectObject(md, ob); DeleteObject(hb); DeleteDC(md);
        HGDIOBJ of = SelectObject(dc, GetStockObject(DEFAULT_GUI_FONT)); SetBkMode(dc, TRANSPARENT);
        for (int i = 0; i < 4; i++) { wchar_t t[80]; wsprintfW(t, L"%s: %d", FxLab(i), *FxVal(i)); TextOutW(dc, 10, 179 + 28 * i, t, lstrlenW(t)); }
        for (int i = 0; i < 3; i++) { HBRUSH sb = CreateSolidBrush(FxRgb(*FxCol(i))); RECT r = {10 + 105 * i, kFxSw.top, 110 + 105 * i, kFxSw.bottom}; FillRect(dc, &r, sb); DeleteObject(sb); }
        SelectObject(dc, of); EndPaint(h, &ps); return 0;
    }
    case WM_TIMER: { RECT r = kFxPrev; InvalidateRect(h, &r, FALSE); return 0; }
    case WM_COMMAND: {
        int id = LOWORD(w); wchar_t v[16];
        if (id == 1) { g_rFx = SendMessageW((HWND)l, BM_GETCHECK, 0, 0) == BST_CHECKED; IniSet(L"Record", L"Highlight", g_rFx ? L"1" : L"0"); }
        else if (id == 2) { g_ringOn = SendMessageW((HWND)l, BM_GETCHECK, 0, 0) == BST_CHECKED; IniSet(L"Record", L"ClickRing", g_ringOn ? L"1" : L"0"); }
        else if (id == 3) { g_ringUp = SendMessageW((HWND)l, BM_GETCHECK, 0, 0) == BST_CHECKED; IniSet(L"Record", L"ClickRelease", g_ringUp ? L"1" : L"0"); }
        else if ((id >= 10 && id < 14) || (id >= 20 && id < 24)) {
            int i = id % 10, *p = FxVal(i); *p = Clamp(*p + (id < 20 ? -kFxSt[i] : kFxSt[i]), kFxLo[i], kFxHi[i]);
            wsprintfW(v, L"%d", *p); IniSet(L"Record", kFxKey[i], v); RECT r = kFxRows; InvalidateRect(h, &r, TRUE);
        } else if (id >= 30 && id < 33) {
            static COLORREF cust[16]; DWORD *c = FxCol(id - 30);
            CHOOSECOLORW cc; memset(&cc, 0, sizeof cc);
            cc.lStructSize = sizeof cc; cc.hwndOwner = h; cc.rgbResult = FxRgb(*c); cc.lpCustColors = cust; cc.Flags = CC_RGBINIT | CC_FULLOPEN;
            if (ChooseColorW(&cc)) {
                *c = ((DWORD)GetRValue(cc.rgbResult) << 16) | ((DWORD)GetGValue(cc.rgbResult) << 8) | GetBValue(cc.rgbResult);
                wsprintfW(v, L"%06X", *c); IniSet(L"Record", kFxColKey[id - 30], v); RECT r = kFxSw; r.right = 340; InvalidateRect(h, &r, FALSE);
            }
        }
        ShowSync();                           // экранная подсветка подхватывает новые настройки
        return 0;
    }
    case WM_CLOSE: DestroyWindow(h); return 0;
    case WM_DESTROY: KillTimer(h, 1); fxw = NULL; GdiplusShutdown(fxtok); return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
static void FxOpen(void) {
    if (fxw) { ForceFg(fxw); return; }
    GdiplusStartupInput in;
    if (GdiplusStartup(&fxtok, &in, NULL) != Ok) { Toast(Tr(L_D_GDIFAIL)); return; }
    RegClass(L"DKRecFx", FxProc, 0);
    POINT pt; GetCursorPos(&pt); MONITORINFO mi; mi.cbSize = sizeof mi; GetMonitorInfoW(MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST), &mi);
    RECT wr = {0, 0, 330, 340}; AdjustWindowRect(&wr, WS_CAPTION | WS_SYSMENU, FALSE);
    int W = wr.right - wr.left, H = wr.bottom - wr.top;
    fxw = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"DKRecFx", Tr(L_FX_TITLE), WS_POPUP | WS_CAPTION | WS_SYSMENU, (mi.rcWork.left + mi.rcWork.right - W) / 2, (mi.rcWork.top + mi.rcWork.bottom - H) / 2, W, H, NULL, NULL, g_inst, NULL);
    if (!fxw) { GdiplusShutdown(fxtok); return; }
    HFONT f = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
    struct { int id, x, y, w, st; const wchar_t *t; } cs[] = {
        {1, 10, 118, 300, BS_AUTOCHECKBOX, Tr(L_REC_FX)}, {2, 10, 142, 150, BS_AUTOCHECKBOX, Tr(L_FX_RING)}, {3, 165, 142, 155, BS_AUTOCHECKBOX, Tr(L_FX_REL)},
        {10, 214, 175, 28, 0, L"-"}, {11, 214, 203, 28, 0, L"-"}, {12, 214, 231, 28, 0, L"-"}, {13, 214, 259, 28, 0, L"-"},
        {20, 246, 175, 28, 0, L"+"}, {21, 246, 203, 28, 0, L"+"}, {22, 246, 231, 28, 0, L"+"}, {23, 246, 259, 28, 0, L"+"},
        {30, 10, 290, 100, 0, Tr(L_FX_CH)}, {31, 115, 290, 100, 0, Tr(L_FX_CL)}, {32, 220, 290, 100, 0, Tr(L_FX_CR)}};
    for (int i = 0; i < (int)(sizeof cs / sizeof cs[0]); i++) {
        HWND c = CreateWindowExW(0, L"BUTTON", cs[i].t, WS_CHILD | WS_VISIBLE | WS_TABSTOP | (cs[i].st ? cs[i].st : BS_PUSHBUTTON), cs[i].x, cs[i].y, cs[i].w, cs[i].id >= 30 ? 28 : cs[i].id >= 10 ? 24 : 22, fxw, (HMENU)(INT_PTR)cs[i].id, g_inst, NULL);
        SendMessageW(c, WM_SETFONT, (WPARAM)f, TRUE);
        if (cs[i].id == 1) SendMessageW(c, BM_SETCHECK, g_rFx ? BST_CHECKED : BST_UNCHECKED, 0);
        if (cs[i].id == 2) SendMessageW(c, BM_SETCHECK, g_ringOn ? BST_CHECKED : BST_UNCHECKED, 0);
        if (cs[i].id == 3) SendMessageW(c, BM_SETCHECK, g_ringUp ? BST_CHECKED : BST_UNCHECKED, 0);
    }
    SetTimer(fxw, 1, 33, NULL);
    ShowWindow(fxw, SW_SHOW); ForceFg(fxw);
}
/* --- настройка камеры-оверлея: все поля пресета ползунками, предпросмотр живой (своя камера-источник и свой слот кэша);
   «Сохранить» пишет json пресета, «Сохранить как…» - новый пресет рядом; маска svg/png копируется в папку пресета --- */
namespace CcNs {
static HWND w; static ULONG_PTR tok; static OvCam &cam = ccLiveCam; static OvPre pr; static OvCfg dm; static Ov po; static wchar_t name[64]; static BOOL dirty;
static HDC pdc; static HBITMAP phb; static void *pbits; static GpBitmap *pbmp; static GpGraphics *pg; static COLORREF cust[16]; static int lastCh = 0x00FF00;
static const int PW = 440, PH = 440, XA = 460, XB = 790;
struct F { int col, row, lo, hi, lab, cr; unsigned off; int def; };      // ползунок: колонка, строка, диапазон, подпись, номер стороны crop (-1 - нет), смещение int в OvCam
#define OFO(m) (unsigned)(size_t)&((OvCam *)0)->m
static const F fl[] = {
    {0, 4, 16, 2000, L_CC_W, -1, OFO(w), 320}, {0, 5, 16, 2000, L_CC_H, -1, OFO(h), 240}, {0, 6, 100, 400, L_CC_ZOOM, -1, OFO(zoom), 100},
    {0, 7, -100, 100, L_CC_SHX, -1, OFO(shx), 0}, {0, 8, -100, 100, L_CC_SHY, -1, OFO(shy), 0},
    {0, 9, 0, 50, L_CC_CT, 0, 0, 0}, {0, 10, 0, 50, L_CC_CR, 1, 0, 0}, {0, 11, 0, 50, L_CC_CB, 2, 0, 0}, {0, 12, 0, 50, L_CC_CL, 3, 0, 0},
    {0, 13, -100, 100, L_CC_BRI, -1, OFO(bri), 0}, {0, 14, -100, 100, L_CC_CON, -1, OFO(con), 0}, {0, 15, -100, 100, L_CC_SAT, -1, OFO(sat), 0}, {0, 16, 10, 300, L_CC_GAM, -1, OFO(gam), 100},
    {1, 1, 0, 100, L_CC_CHT, -1, OFO(chTol), 30}, {1, 2, 0, 100, L_CC_CHS, -1, OFO(chSoft), 10},
    {1, 4, 0, 300, L_CC_RAD, -1, OFO(radius), 0},
    {1, 6, 0, 60, L_CC_BW, -1, OFO(bw), 0}, {1, 8, 0, 100, L_CC_BO, -1, OFO(bop), 100},
    {1, 9, 0, 60, L_CC_SS, -1, OFO(shSize), 0}, {1, 10, 0, 100, L_CC_SO, -1, OFO(shOp), 40}, {1, 11, -60, 60, L_CC_SX, -1, OFO(shX), 0}, {1, 12, -60, 60, L_CC_SY, -1, OFO(shY), 0},
    {1, 13, 0, 100, L_CC_OP, -1, OFO(opacity), 100}, {1, 14, -45, 45, L_CC_ANG, -1, OFO(angle), 0}, {1, 15, 0, 60, L_CC_FPS, -1, OFO(fps), 0}};
static const int NF = (int)(sizeof fl / sizeof fl[0]);
static int RowY(int r) { return 12 + r * 26; }
static int ColX(int c) { return c ? XB : XA; }
static int *Ptr(int k) { return (int *)((char *)&cam + fl[k].off); }
static int Get(int k) { return fl[k].cr >= 0 ? cam.crop[fl[k].cr] : *Ptr(k); }
static void Sync(int k) {                                                // положение ползунка и текст значения
    wchar_t t[24]; int v = Get(k), cr = fl[k].cr;
    if (cr >= 0 && !cam.cropPct[cr] && v) wsprintfW(t, L"%d px", v); else if (cr >= 0) wsprintfW(t, L"%d%%", v); else wsprintfW(t, L"%d", v);
    SendDlgItemMessageW(w, 100 + k, WM_USER + 5, TRUE, JClamp(v, fl[k].lo, fl[k].hi)); SetDlgItemTextW(w, 200 + k, t);
}
static void Reacq(void);
static void Reset(int k) {                                              // двойной клик по ползунку - значение по умолчанию
    if (fl[k].cr >= 0) cam.crop[fl[k].cr] = fl[k].def; else *Ptr(k) = fl[k].def;
    Sync(k); dirty = TRUE; if (k < 2) Reacq();
}
static void ResetAll(void) {                                            // все параметры - по умолчанию (камера и разрешение остаются)
    OvCam d; memset(&d, 0, sizeof d);
    d.w = 320; d.h = 240; d.gam = 100; d.chKey = -1; d.chTol = 30; d.chSoft = 10; d.bcol = 0xFFFFFF; d.bop = 100; d.shOp = 40; d.opacity = 100; d.zoom = 100;
    lstrcpyW(d.dev, cam.dev); d.resW = cam.resW; d.resH = cam.resH; d.src = cam.src;
    cam = d; Reacq(); CamInvalidate(pr.stem);
    for (int k = 0; k < NF; k++) Sync(k);
    SendDlgItemMessageW(w, 300, BM_SETCHECK, BST_UNCHECKED, 0); SendDlgItemMessageW(w, 301, BM_SETCHECK, BST_UNCHECKED, 0); SendDlgItemMessageW(w, 302, BM_SETCHECK, BST_UNCHECKED, 0);
    SendDlgItemMessageW(w, 312, CB_SETCURSEL, 0, 0); SendDlgItemMessageW(w, 313, CB_SETCURSEL, 0, 0);
    SetDlgItemTextW(w, 400, Tr(L_CC_NOMASK)); dirty = TRUE; InvalidateRect(w, NULL, FALSE);
}
static WNDPROC tbProc;
static LRESULT CALLBACK TbSub(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    static DWORD lt; static HWND lh;
    if (m == WM_LBUTTONDBLCLK || m == WM_LBUTTONDOWN) {
        DWORD t = GetTickCount();
        if (m == WM_LBUTTONDBLCLK || (lh == h && t - lt <= GetDoubleClickTime())) { lh = NULL; Reset(GetDlgCtrlID(h) - 100); return 0; }
        lh = h; lt = t;
    }
    return CallWindowProcW(tbProc, h, m, wp, lp);
}
static void Reacq(void) { CamSrcNs::Rel(cam.src); cam.src = CamSrcNs::Acq(cam.dev, cam.w, cam.h, cam.resW, cam.resH); }
static void PDir(const wchar_t *p, wchar_t *d) { lstrcpynW(d, p, MAX_PATH); int n = lstrlenW(d); while (n > 0 && d[n - 1] != L'\\') n--; d[n] = 0; }       // папка файла (с косой чертой)
static void U8(const wchar_t *s, char *o, int n) {
    if (WideCharToMultiByte(CP_UTF8, 0, s, -1, o, n, NULL, NULL) <= 0) o[0] = 0;
    for (char *p = o; *p; p++) if (*p == '"' || *p == '\\') *p = ' ';
}
static void CropS(int k, char *o) { if (cam.cropPct[k]) { wsprintfA(o, "\"%d", cam.crop[k]); int l = lstrlenA(o); o[l] = '%'; o[l + 1] = '"'; o[l + 2] = 0; } else wsprintfA(o, "%d", cam.crop[k]); }
static BOOL Save(const wchar_t *path) {
    char *b = (char *)Alloc(4096); if (!b) return FALSE;
    char dv[256], mk[160], cr[4][16], chc[16], res[24]; int o = 0; const OvCam *c = &cam;
    U8(c->dev, dv, 256); U8(c->mask, mk, 160);
    for (int i = 0; i < 4; i++) CropS(i, cr[i]);
    if (c->chKey >= 0) wsprintfA(chc, "%06X", c->chKey); else chc[0] = 0;
    if (c->resW > 0 && c->resH > 0) wsprintfA(res, "%dx%d", c->resW, c->resH); else res[0] = 0;
    o += wsprintfA(b + o, "{\n  \"dkeys_camera\": \"%s\",\n  \"width\": %d, \"height\": %d,\n  \"rotate\": %d,\n  \"mirror\": %s,\n  \"zoom\": %d,\n", dv, c->w, c->h, c->rotate, c->mirror ? "true" : "false", c->zoom);
    o += wsprintfA(b + o, "  \"shift\": { \"x\": %d, \"y\": %d },\n", c->shx, c->shy);
    o += wsprintfA(b + o, "  \"crop\": { \"top\": %s, \"right\": %s, \"bottom\": %s, \"left\": %s },\n", cr[0], cr[1], cr[2], cr[3]);
    o += wsprintfA(b + o, "  \"adjust\": { \"brightness\": %d, \"contrast\": %d, \"saturation\": %d, \"gamma\": %d },\n", c->bri, c->con, c->sat, c->gam);
    o += wsprintfA(b + o, "  \"chroma\": { \"color\": \"%s\", \"tolerance\": %d, \"soft\": %d },\n", chc, c->chTol, c->chSoft);
    o += wsprintfA(b + o, "  \"fit\": \"%s\",\n  \"shape\": \"%s\",\n  \"radius\": %d,\n  \"mask\": \"%s\",\n", c->fit ? "contain" : "cover", c->shape == 2 ? "circle" : c->shape == 1 ? "round" : "rect", c->radius, mk);
    o += wsprintfA(b + o, "  \"border\": { \"width\": %d, \"color\": \"%06X\", \"opacity\": %d },\n", c->bw, c->bcol, c->bop);
    o += wsprintfA(b + o, "  \"shadow\": { \"size\": %d, \"opacity\": %d, \"x\": %d, \"y\": %d },\n", c->shSize, c->shOp, c->shX, c->shY);
    o += wsprintfA(b + o, "  \"opacity\": %d,\n  \"angle\": %d,\n  \"fps\": %d,\n  \"resolution\": \"%s\"\n}\n", c->opacity, c->angle, c->fps, res);
    HANDLE f = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL); DWORD wr = 0; BOOL ok = FALSE;
    if (f != INVALID_HANDLE_VALUE) { ok = WriteFile(f, b, o, &wr, NULL) && wr == (DWORD)o; CloseHandle(f); }
    Free(b); return ok;
}
static void Draw(HDC hdc) {                                              // предпросмотр: пресет по центру области, масштаб - чтобы влезло
    if (!pg) return;
    int W, H, dx, dy; float s = 1.f; OvDim(&po, 1.f, &W, &H, &dx, &dy);
    if (W > PW - 8) s = (PW - 8.f) / W; if (H * s > PH - 8) s = (PH - 8.f) / H;
    if (s < 0.05f) s = 0.05f;
    OvDim(&po, s, &W, &H, &dx, &dy);
    GdipGraphicsClear(pg, 0xFF454B55);
    DrawOv(pg, &po, (float)((PW - W) / 2 + dx), (float)((PH - H) / 2 + dy), s, 0);
    GdipFlush(pg, FlushIntentionSync);
    BitBlt(hdc, 10, 10, PW, PH, pdc, 0, 0, SRCCOPY);
}
static RECT SwR(int col, int row, int x) { RECT r = {ColX(col) + x, RowY(row) + 1, ColX(col) + x + 50, RowY(row) + 21}; return r; }
static void Swatch(HDC dc, int col, int row, int x, int c) {
    RECT r = SwR(col, row, x); HBRUSH b = CreateSolidBrush(c < 0 ? RGB(200, 200, 200) : RGB((c >> 16) & 255, (c >> 8) & 255, c & 255));
    FillRect(dc, &r, b); DeleteObject(b); FrameRect(dc, &r, (HBRUSH)GetStockObject(BLACK_BRUSH));
}
static void PickColor(int *col) {
    CHOOSECOLORW cc; memset(&cc, 0, sizeof cc); int c = *col < 0 ? 0 : *col;
    cc.lStructSize = sizeof cc; cc.hwndOwner = w; cc.rgbResult = RGB((c >> 16) & 255, (c >> 8) & 255, c & 255); cc.lpCustColors = cust; cc.Flags = CC_RGBINIT | CC_FULLOPEN;
    if (ChooseColorW(&cc)) *col = ((int)GetRValue(cc.rgbResult) << 16) | ((int)GetGValue(cc.rgbResult) << 8) | GetBValue(cc.rgbResult);
}
static void PickMask(void) {
    wchar_t f[MAX_PATH] = L""; OPENFILENAMEW o; memset(&o, 0, sizeof o);
    o.lStructSize = sizeof o; o.hwndOwner = w; o.lpstrFilter = L"SVG / PNG\0*.svg;*.png\0"; o.lpstrFile = f; o.nMaxFile = MAX_PATH;
    o.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_HIDEREADONLY;
    if (!GetOpenFileNameW(&o)) return;
    wchar_t sd[MAX_PATH], pd[MAX_PATH], dst[MAX_PATH], fin[64]; PDir(f, sd); PDir(pr.json, pd);
    const wchar_t *nm = f + lstrlenW(sd); int nl = lstrlenW(nm);
    if (nl < 5 || nl > 52) { Toast(Tr(L_CC_FAIL)); return; }
    lstrcpyW(fin, nm);
    if (lstrcmpiW(sd, pd)) {                                             // файл не рядом с пресетом - копируем туда (чужие файлы не затираем)
        int dot = nl; while (dot > 0 && nm[dot - 1] != L'.') dot--; if (dot <= 0) dot = nl; else dot--;
        BOOL ok = FALSE;
        for (int n = 1; n < 60 && !ok; n++) {
            if (n > 1) { lstrcpynW(fin, nm, dot + 1); wchar_t t[12]; wsprintfW(t, L"_%d", n); lstrcatW(fin, t); lstrcatW(fin, nm + dot); }
            lstrcpyW(dst, pd); Cat(dst, MAX_PATH, fin);
            if (CopyFileW(f, dst, TRUE)) ok = TRUE; else if (GetLastError() != ERROR_FILE_EXISTS) break;
        }
        if (!ok) { Toast(Tr(L_CC_FAIL)); return; }
    }
    lstrcpyW(cam.mask, fin); CamInvalidate(pr.stem); SetDlgItemTextW(w, 400, cam.mask); dirty = TRUE;
}
static void SaveAs(void) {
    wchar_t f[MAX_PATH], pd[MAX_PATH]; lstrcpynW(f, name, 60); PDir(pr.json, pd);
    OPENFILENAMEW o; memset(&o, 0, sizeof o);
    o.lStructSize = sizeof o; o.hwndOwner = w; o.lpstrFilter = L"JSON\0*.json\0"; o.lpstrFile = f; o.nMaxFile = MAX_PATH; o.lpstrInitialDir = pd; o.lpstrDefExt = L"json";
    o.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_HIDEREADONLY;
    if (!GetSaveFileNameW(&o)) return;
    wchar_t td[MAX_PATH]; PDir(f, td);
    if (cam.mask[0] && lstrcmpiW(td, pd)) { wchar_t a[MAX_PATH], b[MAX_PATH]; lstrcpyW(a, pd); Cat(a, MAX_PATH, cam.mask); lstrcpyW(b, td); Cat(b, MAX_PATH, cam.mask); CopyFileW(a, b, TRUE); }
    if (!Save(f)) { Toast(Tr(L_CC_FAIL)); return; }
    lstrcpynW(pr.json, f, MAX_PATH); dirty = FALSE;
    const wchar_t *nm = f + lstrlenW(td); int l = lstrlenW(nm); if (l > 5) l -= 5; lstrcpynW(name, nm, l < 63 ? l + 1 : 63);
    wchar_t t[160]; wsprintfW(t, Tr(L_CC_TITLE), name); SetWindowTextW(w, t);
    wsprintfW(t, Tr(L_CC_SAVED), name); Toast(t); ShowSync();
}
static LRESULT CALLBACK Proc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    switch (m) {
    case WM_TIMER: { HDC d = GetDC(h); Draw(d); ReleaseDC(h, d); return 0; }
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC d = BeginPaint(h, &ps); Draw(d);
        Swatch(d, 1, 0, 250, cam.chKey); Swatch(d, 1, 7, 165, cam.bcol);
        EndPaint(h, &ps); return 0;
    }
    case WM_HSCROLL: {
        int k = GetDlgCtrlID((HWND)lp) - 100; if (k < 0 || k >= NF) break;
        int pos = (int)SendMessageW((HWND)lp, WM_USER, 0, 0);
        if (fl[k].cr >= 0) { cam.crop[fl[k].cr] = pos; cam.cropPct[fl[k].cr] = 1; } else *Ptr(k) = pos;
        Sync(k); dirty = TRUE; if (k < 2) Reacq();
        return 0;
    }
    case WM_COMMAND: {
        int id = LOWORD(wp), nf = HIWORD(wp); wchar_t t[80];
        if (id == 300) cam.mirror = SendDlgItemMessageW(h, 300, BM_GETCHECK, 0, 0) == BST_CHECKED;
        else if (id == 301) cam.fit = SendDlgItemMessageW(h, 301, BM_GETCHECK, 0, 0) == BST_CHECKED;
        else if (id == 302) { if (SendDlgItemMessageW(h, 302, BM_GETCHECK, 0, 0) == BST_CHECKED) cam.chKey = lastCh; else { if (cam.chKey >= 0) lastCh = cam.chKey; cam.chKey = -1; } }
        else if (id == 320) { int c = cam.chKey < 0 ? lastCh : cam.chKey; PickColor(&c); cam.chKey = lastCh = c; SendDlgItemMessageW(h, 302, BM_SETCHECK, BST_CHECKED, 0); }
        else if (id == 323) PickColor(&cam.bcol);
        else if (id == 321) PickMask();
        else if (id == 322) { cam.mask[0] = 0; CamInvalidate(pr.stem); SetDlgItemTextW(h, 400, Tr(L_CC_NOMASK)); }
        else if (id == 330) { if (Save(pr.json)) { dirty = FALSE; wsprintfW(t, Tr(L_CC_SAVED), name); Toast(t); ShowSync(); } else Toast(Tr(L_CC_FAIL)); return 0; }
        else if (id == 331) { SaveAs(); return 0; }
        else if (id == 333) { ResetAll(); return 0; }
        else if (id == 332) { SendMessageW(h, WM_CLOSE, 0, 0); return 0; }
        else if (nf == CBN_SELCHANGE && id >= 310 && id <= 313) {
            int sel = (int)SendDlgItemMessageW(h, id, CB_GETCURSEL, 0, 0); if (sel < 0) return 0;
            t[0] = 0; SendDlgItemMessageW(h, id, CB_GETLBTEXT, sel, (LPARAM)t);
            if (id == 310) { if (sel == 0) cam.dev[0] = 0; else lstrcpynW(cam.dev, t, 80); Reacq(); }
            else if (id == 311) { cam.resW = cam.resH = 0; if (sel > 0) { const wchar_t *x = t; int a = 0, b = 0; while (*x >= L'0' && *x <= L'9') a = a * 10 + *x++ - L'0'; if (*x == L'x') { x++; while (*x >= L'0' && *x <= L'9') b = b * 10 + *x++ - L'0'; } cam.resW = a; cam.resH = b; } Reacq(); }
            else if (id == 312) cam.rotate = sel * 90;
            else cam.shape = sel;
        } else return 0;
        dirty = TRUE; InvalidateRect(h, NULL, FALSE);
        return 0;
    }
    case WM_CLOSE:
        if (dirty) {
            int r = MessageBoxW(h, Tr(L_CC_ASKSAVE), name, MB_YESNOCANCEL | MB_ICONQUESTION);
            if (r == IDCANCEL) return 0;
            if (r == IDYES) { if (Save(pr.json)) ShowSync(); else { Toast(Tr(L_CC_FAIL)); return 0; } }
        }
        DestroyWindow(h); return 0;
    case WM_DESTROY:
        KillTimer(h, 1); CamSrcNs::Rel(cam.src); cam.src = 0; CamInvalidate(pr.stem); ccLiveOn = FALSE;
        if (ow) { OvSave(); OvClose(); }                                 // редактор положения закрывается вместе с окном настройки (положения сохраняются)
        if (pg) GdipDeleteGraphics(pg); if (pbmp) GdipDisposeImage((GpImage *)pbmp); pg = NULL; pbmp = NULL;
        if (pdc) DeleteDC(pdc); if (phb) DeleteObject(phb); pdc = NULL; phb = NULL;
        w = NULL; GdiplusShutdown(tok); return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}
static HWND Ctl(const wchar_t *cls, const wchar_t *t, DWORD st, int x, int y, int ww, int hh, int id) {
    HWND c = CreateWindowExW(0, cls, t, WS_CHILD | WS_VISIBLE | st, x, y, ww, hh, w, (HMENU)(INT_PTR)id, g_inst, NULL);
    SendMessageW(c, WM_SETFONT, (WPARAM)GetStockObject(DEFAULT_GUI_FONT), TRUE); return c;
}
static void Open(int i) {
    if (w) { ForceFg(w); return; }
    OvPre *src = &pre[i]; Ov t; memset(&dm, 0, sizeof dm); dm.sc = 100;
    if (!OvLoad(src, &dm, &t) || !t.cam) { Toast(Tr(L_REC_OV_BAD)); return; }
    cam = *t.cam; cam.src = 0; OvFree(&t);
    GdiplusStartupInput in; if (GdiplusStartup(&tok, &in, NULL) != Ok) { Toast(Tr(L_D_GDIFAIL)); return; }
    { HMODULE cc = LoadLibraryW(L"comctl32.dll"); typedef BOOL (WINAPI *PI)(const void *); PI f = cc ? (PI)GetProcAddress(cc, "InitCommonControlsEx") : NULL; struct { DWORD sz, icc; } ic = {8, 4}; if (f) f(&ic); }      // ICC_BAR_CLASSES: ползунки
    memset(&pr, 0, sizeof pr); pr = *src; lstrcpyW(pr.stem, L"\x01setup"); lstrcpynW(name, src->stem, 64); dirty = FALSE;
    memset(&po, 0, sizeof po); po.pr = &pr; po.c = &dm; po.cam = &cam; po.cw = cam.w; po.ch = cam.h;
    RegClass(L"DKRecCam", Proc, 0);
    POINT pt; GetCursorPos(&pt); MONITORINFO mi; mi.cbSize = sizeof mi; GetMonitorInfoW(MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST), &mi);
    RECT wr = {0, 0, 1130, 520}; AdjustWindowRect(&wr, WS_CAPTION | WS_SYSMENU, FALSE);
    int W = wr.right - wr.left, H = wr.bottom - wr.top; wchar_t tt[160]; wsprintfW(tt, Tr(L_CC_TITLE), name);
    w = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"DKRecCam", tt, WS_POPUP | WS_CAPTION | WS_SYSMENU, (mi.rcWork.left + mi.rcWork.right - W) / 2, (mi.rcWork.top + mi.rcWork.bottom - H) / 2, W, H, NULL, NULL, g_inst, NULL);
    if (!w) { GdiplusShutdown(tok); return; }
    HDC sd = GetDC(NULL); BOOL okd = MkDib(sd, PW, PH, &pdc, &phb, &pbits) && MkGp(pbits, PW, PH, PixelFormat32bppPARGB, &pbmp, &pg); ReleaseDC(NULL, sd);
    if (!okd) { DestroyWindow(w); return; }
    cam.src = CamSrcNs::Acq(cam.dev, cam.w, cam.h, cam.resW, cam.resH);
    for (int k = 0; k < NF; k++) {
        int x = ColX(fl[k].col), y = RowY(fl[k].row);
        Ctl(L"STATIC", Tr(fl[k].lab), 0, x, y + 3, 112, 18, 0);
        HWND tb = Ctl(L"msctls_trackbar32", NULL, WS_TABSTOP | 0x10, x + 112, y, 148, 22, 100 + k);      // TBS_NOTICKS
        SendMessageW(tb, WM_USER + 7, FALSE, fl[k].lo); SendMessageW(tb, WM_USER + 8, TRUE, fl[k].hi);       // TBM_SETRANGEMIN/MAX: 32 бита со знаком
        Ctl(L"STATIC", L"", 0, x + 262, y + 3, 50, 18, 200 + k);
        Sync(k);
        WNDPROC op = (WNDPROC)SetWindowLongPtrW(tb, GWLP_WNDPROC, (LONG_PTR)TbSub); if (!tbProc) tbProc = op;
    }
    DWORD cs = CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP;
    Ctl(L"STATIC", Tr(L_CC_DEV), 0, XA, RowY(0) + 3, 80, 18, 0); HWND cd = Ctl(L"COMBOBOX", L"", cs, XA + 80, RowY(0), 230, 200, 310);
    SendMessageW(cd, CB_ADDSTRING, 0, (LPARAM)Tr(L_CC_DEV0)); int nc = CamEnum(-1, NULL), sel = 0;
    for (int j = 0; j < nc; j++) { SendMessageW(cd, CB_ADDSTRING, 0, (LPARAM)g_camName[j]); if (cam.dev[0] && !lstrcmpiW(cam.dev, g_camName[j])) sel = j + 1; }
    if (cam.dev[0] && !sel) { SendMessageW(cd, CB_ADDSTRING, 0, (LPARAM)cam.dev); sel = nc + 1; }
    SendMessageW(cd, CB_SETCURSEL, sel, 0);
    Ctl(L"STATIC", Tr(L_CC_RES), 0, XA, RowY(1) + 3, 80, 18, 0); HWND cr = Ctl(L"COMBOBOX", L"", cs, XA + 80, RowY(1), 230, 200, 311);
    static const wchar_t *const rs[] = {L"640x480", L"1280x720", L"1920x1080", L"2560x1440", L"3840x2160"};
    SendMessageW(cr, CB_ADDSTRING, 0, (LPARAM)Tr(L_CC_RES0)); sel = 0;
    for (int j = 0; j < 5; j++) { SendMessageW(cr, CB_ADDSTRING, 0, (LPARAM)rs[j]); wchar_t q[20]; wsprintfW(q, L"%dx%d", cam.resW, cam.resH); if (!lstrcmpW(q, rs[j])) sel = j + 1; }
    if (cam.resW > 0 && !sel) { wchar_t q[20]; wsprintfW(q, L"%dx%d", cam.resW, cam.resH); SendMessageW(cr, CB_ADDSTRING, 0, (LPARAM)q); sel = 6; }
    SendMessageW(cr, CB_SETCURSEL, sel, 0);
    Ctl(L"STATIC", Tr(L_CC_ROT), 0, XA, RowY(2) + 3, 80, 18, 0); HWND cro = Ctl(L"COMBOBOX", L"", cs, XA + 80, RowY(2), 230, 200, 312);
    static const wchar_t *const rt[] = {L"0\xB0", L"90\xB0", L"180\xB0", L"270\xB0"};
    for (int j = 0; j < 4; j++) SendMessageW(cro, CB_ADDSTRING, 0, (LPARAM)rt[j]);
    SendMessageW(cro, CB_SETCURSEL, cam.rotate / 90, 0);
    Ctl(L"BUTTON", Tr(L_CC_MIR), BS_AUTOCHECKBOX | WS_TABSTOP, XA, RowY(3), 110, 22, 300); SendDlgItemMessageW(w, 300, BM_SETCHECK, cam.mirror ? BST_CHECKED : BST_UNCHECKED, 0);
    Ctl(L"BUTTON", Tr(L_CC_FIT), BS_AUTOCHECKBOX | WS_TABSTOP, XA + 110, RowY(3), 200, 22, 301); SendDlgItemMessageW(w, 301, BM_SETCHECK, cam.fit ? BST_CHECKED : BST_UNCHECKED, 0);
    Ctl(L"BUTTON", Tr(L_CC_CHK), BS_AUTOCHECKBOX | WS_TABSTOP, XB, RowY(0), 160, 22, 302); SendDlgItemMessageW(w, 302, BM_SETCHECK, cam.chKey >= 0 ? BST_CHECKED : BST_UNCHECKED, 0);
    if (cam.chKey >= 0) lastCh = cam.chKey;
    Ctl(L"BUTTON", Tr(L_CC_CHC), BS_PUSHBUTTON | WS_TABSTOP, XB + 165, RowY(0), 80, 22, 320);
    Ctl(L"STATIC", Tr(L_CC_SHAPE), 0, XB, RowY(3) + 3, 80, 18, 0); HWND csh = Ctl(L"COMBOBOX", L"", cs, XB + 80, RowY(3), 230, 200, 313);
    SendMessageW(csh, CB_ADDSTRING, 0, (LPARAM)Tr(L_CC_SH0)); SendMessageW(csh, CB_ADDSTRING, 0, (LPARAM)Tr(L_CC_SH1)); SendMessageW(csh, CB_ADDSTRING, 0, (LPARAM)Tr(L_CC_SH2));
    SendMessageW(csh, CB_SETCURSEL, cam.shape, 0);
    Ctl(L"BUTTON", Tr(L_CC_MASK), BS_PUSHBUTTON | WS_TABSTOP, XB, RowY(5), 130, 22, 321);
    Ctl(L"BUTTON", Tr(L_CC_MASKX), BS_PUSHBUTTON | WS_TABSTOP, XB + 135, RowY(5), 60, 22, 322);
    Ctl(L"STATIC", cam.mask[0] ? cam.mask : Tr(L_CC_NOMASK), 0, XB + 200, RowY(5) + 3, 115, 18, 400);
    Ctl(L"BUTTON", Tr(L_CC_BC), BS_PUSHBUTTON | WS_TABSTOP, XB, RowY(7), 160, 22, 323);
    Ctl(L"BUTTON", Tr(L_CC_SAVE), BS_DEFPUSHBUTTON | WS_TABSTOP, XA, 476, 110, 28, 330);
    Ctl(L"BUTTON", Tr(L_CC_SAVEAS), BS_PUSHBUTTON | WS_TABSTOP, XA + 115, 476, 140, 28, 331);
    Ctl(L"BUTTON", Tr(L_CC_CLOSE), BS_PUSHBUTTON | WS_TABSTOP, XA + 260, 476, 100, 28, 332);
    Ctl(L"BUTTON", Tr(L_CC_RESETALL), BS_PUSHBUTTON | WS_TABSTOP, 1120 - 140, 476, 140, 28, 333);
    lstrcpynW(ccLiveStem, src->stem, 64); ccLiveOn = TRUE;
    OvConfig(src->stem);                                                 // заодно режим перемещения оверлеев: сразу собрать композицию
    SetTimer(w, 1, 40, NULL);
    ShowWindow(w, SW_SHOW); ForceFg(w);
}
}   // namespace CcNs
/* --- сцены оверлеев: снимок раскладки (какие пресеты включены, режим, положение и масштаб, положения по мониторам); файл overlays\scenes\<N>.json (plan_scenes.md) --- */
namespace ScNs {
struct Pos { wchar_t mon[24]; int x, y, sc; };
struct Ovr { wchar_t stem[64]; int mode, x, y, sc, np; Pos pos[8]; };
struct Scene { int num, button; wchar_t name[64]; int n; Ovr ov[24]; };      // во много КБ - только в куче
struct Hdr { int num, button; wchar_t name[64]; };
static Hdr lst[64]; static int nl;                                            // найденные сцены (по возрастанию номера)
static int tgt;                                                               // сцена, к которой относятся пункты «…текущую» открытого меню
static void FPath(int num, wchar_t *out) { lstrcpynW(out, g_dir, MAX_PATH); Cat(out, MAX_PATH, L"overlays\\scenes\\"); wchar_t t[16]; wsprintfW(t, L"%d.json", num); Cat(out, MAX_PATH, t); }
static const char *SkipWs(const char *q, const char *e) { while (q < e && (*q == ' ' || *q == '\t' || *q == '\r' || *q == '\n')) q++; return q; }
static const char *StrAt(const char *q, const char *e, wchar_t *out, int cap) {   // q на открывающей кавычке; строка с разбором \-экранирования -> out; возвращает указатель после закрывающей
    int o = 0; q++;
    while (q < e && *q != '"') {
        if (*q == '\\' && q + 1 < e) {
            q++; wchar_t c;
            if (*q == 'u') { int v = 0, k = 0; while (k < 4 && q + 1 < e) { char h = q[1]; int d = h >= '0' && h <= '9' ? h - '0' : (h | 32) >= 'a' && (h | 32) <= 'f' ? (h | 32) - 'a' + 10 : -1; if (d < 0) break; v = v * 16 + d; q++; k++; } c = (wchar_t)v; }
            else if (*q == 'n') c = L'\n'; else if (*q == 't') c = L'\t'; else if (*q == 'r') c = L'\r'; else c = (wchar_t)(BYTE)*q;
            q++; if (o < cap - 1) out[o++] = c;
        } else {
            const char *b = q; while (q < e && *q != '"' && *q != '\\') q++;
            if (cap - 1 - o > 0) { int w = MultiByteToWideChar(CP_UTF8, 0, b, (int)(q - b), out + o, cap - 1 - o); if (w > 0) o += w; }
        }
    }
    out[o] = 0; return q < e ? q + 1 : q;
}
static const char *ObjEnd(const char *q, const char *e) {                      // q на '{' или '[' -> после парной скобки
    int dp = 0;
    for (; q < e; q++) {
        if (*q == '{' || *q == '[') dp++;
        else if (*q == '}' || *q == ']') { if (--dp <= 0) return q + 1; }
        else if (*q == '"') { q++; while (q < e && *q != '"') { if (*q == '\\') q++; q++; } }
    }
    return e;
}
static int JI(const char *s, const char *e, const char *key, int def) {
    const char *q = JTop(s, e, key); if (!q || q >= e || !((*q >= '0' && *q <= '9') || *q == '-' || *q == '"')) return def;
    return JInt(q, e);
}
static BOOL Head(const char *s, const char *e, wchar_t *name, int *btn) {      // признак сцены, имя, кнопка
    if (!JTop(s, e, "dkeys_scene")) return FALSE;
    name[0] = 0; const char *q = JTop(s, e, "name"); if (q && q < e && *q == '"') StrAt(q, e, name, 64);
    *btn = JClamp(JI(s, e, "button", 0), 0, 5); return TRUE;
}
static void Body(const char *s, const char *e, Scene *sc) {                   // overlays: { "имя": { mode, x, y, sc, pos: { "DISPLAY1": [x,y,sc] } } }
    sc->n = 0; const char *q = JTop(s, e, "overlays"); if (!q || q >= e || *q != '{') return;
    const char *oe = ObjEnd(q, e); q++;
    while (q < oe && sc->n < 24) {
        while (q < oe && *q != '"') q++;
        if (q >= oe) break;
        Ovr *o = &sc->ov[sc->n]; memset(o, 0, sizeof *o);
        q = StrAt(q, oe, o->stem, 64); q = SkipWs(q, oe); if (q < oe && *q == ':') q++; q = SkipWs(q, oe);
        if (q >= oe || *q != '{') continue;
        const char *ob = q, *ox = ObjEnd(q, oe); q = ox;
        o->mode = JClamp(JI(ob, ox, "mode", 0), 0, 2); o->x = JI(ob, ox, "x", 700); o->y = JI(ob, ox, "y", 650); o->sc = JClamp(JI(ob, ox, "sc", 100), 10, 600);
        const char *pq = JTop(ob, ox, "pos");
        if (pq && pq < ox && *pq == '{') {
            const char *pe = ObjEnd(pq, ox); pq++;
            while (pq < pe && o->np < 8) {
                while (pq < pe && *pq != '"') pq++;
                if (pq >= pe) break;
                Pos *p = &o->pos[o->np]; p->mon[0] = 0;
                pq = StrAt(pq, pe, p->mon, 24); pq = SkipWs(pq, pe); if (pq < pe && *pq == ':') pq++; pq = SkipWs(pq, pe);
                if (pq >= pe || *pq != '[') continue;
                pq++; p->x = JInt(pq, pe); p->y = JInt(pq, pe); p->sc = JClamp(JInt(pq, pe), 10, 600);
                while (pq < pe && *pq != ']') pq++;
                if (pq < pe) pq++;
                if (p->mon[0]) o->np++;
            }
        }
        if (o->mode) sc->n++;
    }
}
static BYTE *Doc(const wchar_t *p, DWORD *sz, const char **s, const char **e) {
    BYTE *raw = ReadAll(p, sz); if (!raw) return NULL;
    *s = (const char *)raw; *e = *s + *sz; if (*sz >= 3 && raw[0] == 0xEF && raw[1] == 0xBB && raw[2] == 0xBF) *s += 3;
    return raw;
}
static Scene *Load(int num) {
    wchar_t p[MAX_PATH]; FPath(num, p); DWORD sz; const char *s, *e; BYTE *raw = Doc(p, &sz, &s, &e); if (!raw) return NULL;
    Scene *sc = (Scene *)Alloc(sizeof(Scene));
    if (!Head(s, e, sc->name, &sc->button)) { Free(sc); Free(raw); return NULL; }
    sc->num = num; Body(s, e, sc); Free(raw); return sc;
}
static void Esc(Buf *b, const wchar_t *t) {
    BufAdd(b, L"\"");
    for (; *t; t++) {
        wchar_t c = *t;
        if (c == L'"' || c == L'\\') { wchar_t x[3] = {L'\\', c, 0}; BufAdd(b, x); }
        else if (c < 32) { wchar_t x[8]; wsprintfW(x, L"\\u%04x", (unsigned)c); BufAdd(b, x); }
        else BufAdd(b, &c, 1);
    }
    BufAdd(b, L"\"");
}
static BOOL Save(const Scene *sc) {
    Buf b = {0}; wchar_t t[200];
    wsprintfW(t, L"{ \"dkeys_scene\": %d, \"name\": ", sc->num); BufAdd(&b, t); Esc(&b, sc->name);
    wsprintfW(t, L", \"button\": %d,\r\n  \"overlays\": {", sc->button); BufAdd(&b, t);
    for (int i = 0; i < sc->n; i++) {
        const Ovr *o = &sc->ov[i];
        BufAdd(&b, i ? L",\r\n    " : L"\r\n    "); Esc(&b, o->stem);
        wsprintfW(t, L": { \"mode\": %d, \"x\": %d, \"y\": %d, \"sc\": %d, \"pos\": {", o->mode, o->x, o->y, o->sc); BufAdd(&b, t);
        for (int j = 0; j < o->np; j++) { BufAdd(&b, j ? L", " : L" "); Esc(&b, o->pos[j].mon); wsprintfW(t, L": [%d,%d,%d]", o->pos[j].x, o->pos[j].y, o->pos[j].sc); BufAdd(&b, t); }
        BufAdd(&b, o->np ? L" } }" : L"} }");
    }
    BufAdd(&b, sc->n ? L"\r\n  }\r\n}\r\n" : L"}\r\n}\r\n");
    wchar_t d[MAX_PATH], p[MAX_PATH]; lstrcpynW(d, g_dir, MAX_PATH); Cat(d, MAX_PATH, L"overlays"); CreateDirectoryW(d, NULL); Cat(d, MAX_PATH, L"\\scenes"); CreateDirectoryW(d, NULL);
    FPath(sc->num, p); int n; char *u = ToUtf8(b.p ? b.p : L"", &n); BOOL ok = WriteAtomic(p, u, n); Free(u); Free(b.p); return ok;
}
static int Find(int num) { for (int i = 0; i < nl; i++) if (lst[i].num == num) return i; return -1; }
static void Scan(void) {
    nl = 0; wchar_t pat[MAX_PATH]; lstrcpynW(pat, g_dir, MAX_PATH); Cat(pat, MAX_PATH, L"overlays\\scenes\\*.json");
    WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW(pat, &fd); if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        const wchar_t *f = fd.cFileName; int n = 0, i = 0;
        if (f[0] == L'0') continue;
        for (; f[i] >= L'0' && f[i] <= L'9' && i < 6; i++) n = n * 10 + (f[i] - L'0');
        if (!i || lstrcmpiW(f + i, L".json") || nl >= 64) continue;
        wchar_t p[MAX_PATH]; FPath(n, p); DWORD sz; const char *s, *e; BYTE *raw = Doc(p, &sz, &s, &e); if (!raw) continue;
        Hdr *hd = &lst[nl]; memset(hd, 0, sizeof *hd);
        if (Head(s, e, hd->name, &hd->button)) { hd->num = n; nl++; }
        Free(raw);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    for (int i = 1; i < nl; i++) { Hdr t = lst[i]; int j = i - 1; while (j >= 0 && lst[j].num > t.num) { lst[j + 1] = lst[j]; j--; } lst[j + 1] = t; }
}
static void Snap(Scene *sc) {                                                  // текущая раскладка (g_ovc, g_opos) -> сцена
    sc->n = 0;
    for (int i = 0; i < g_novc && sc->n < 24; i++) {
        OvCfg *c = &g_ovc[i]; if (!c->mode) continue;
        Ovr *o = &sc->ov[sc->n++]; memset(o, 0, sizeof *o);
        lstrcpynW(o->stem, c->stem, 64); o->mode = c->mode; o->x = c->x; o->y = c->y; o->sc = c->sc;
        for (int j = 0; j < g_nopos && o->np < 8; j++) if (!lstrcmpiW(g_opos[j].stem, c->stem)) { Pos *p = &o->pos[o->np++]; lstrcpynW(p->mon, g_opos[j].mon, 24); p->x = g_opos[j].x; p->y = g_opos[j].y; p->sc = g_opos[j].sc; }
    }
}
static const Ovr *FindOv(const Scene *sc, const wchar_t *stem) { for (int i = 0; i < sc->n; i++) if (!lstrcmpiW(sc->ov[i].stem, stem)) return &sc->ov[i]; return NULL; }
static void UMark(UItem *t, int mode, int sc) { if (sc > t->scAll) t->scAll = sc; if (mode == 2) { t->m2 = TRUE; if (sc > t->sc2) t->sc2 = sc; } }
static UItem *UAdd(UItem *u, int *n, int cap, const wchar_t *stem) {
    for (int i = 0; i < *n; i++) if (!lstrcmpiW(u[i].stem, stem)) return &u[i];
    if (*n >= cap) return NULL;
    UItem *t = &u[(*n)++]; memset(t, 0, sizeof *t); lstrcpynW(t->stem, stem, 64); return t;
}
static int Collect(UItem *u, int cap) {                                        // объединение для записи: пресеты с режимом ≠0 в текущей раскладке (первыми), затем в сценах по номерам; масштаб сцены - как будет у монитора записи
    int n = 0; wchar_t mk[24]; MonKey(mk);
    for (int i = 0; i < g_novc; i++) { OvCfg *c = &g_ovc[i]; if (!c->mode) continue; UItem *t = UAdd(u, &n, cap, c->stem); if (t) UMark(t, c->mode, c->sc); }
    Scan();
    for (int i = 0; i < nl; i++) {
        Scene *s = Load(lst[i].num); if (!s) continue;
        for (int k = 0; k < s->n; k++) {
            const Ovr *o = &s->ov[k]; if (!o->mode) continue;
            int sc = o->sc; for (int j = 0; j < o->np; j++) if (!lstrcmpiW(o->pos[j].mon, mk)) sc = o->pos[j].sc;
            UItem *t = UAdd(u, &n, cap, o->stem); if (t) UMark(t, o->mode, sc);
        }
        Free(s);
    }
    return n;
}
static BOOL Differs(const Scene *sc) {                                        // текущая раскладка отличается от сцены (положения - по текущему монитору и по [OverlayPos])
    wchar_t mk[24]; MonKey(mk);
    for (int i = 0; i < g_novc; i++) {
        OvCfg *c = &g_ovc[i]; const Ovr *o = FindOv(sc, c->stem);
        if (!c->mode) { if (o) return TRUE; continue; }
        if (!o || o->mode != c->mode) return TRUE;
        BOOL hasMon = FALSE; for (int j = 0; j < o->np; j++) if (!lstrcmpiW(o->pos[j].mon, mk)) hasMon = TRUE;
        if (!hasMon && (c->x != o->x || c->y != o->y || c->sc != o->sc)) return TRUE;
    }
    for (int k = 0; k < sc->n; k++) {
        const Ovr *o = &sc->ov[k]; OvCfg *c = OvCfgGet(o->stem, FALSE); if (!c || c->mode != o->mode) return TRUE;
        for (int j = 0; j < o->np; j++) { OvPos *p = OvPosGet(o->stem, o->pos[j].mon, FALSE); if (!p || p->x != o->pos[j].x || p->y != o->pos[j].y || p->sc != o->pos[j].sc) return TRUE; }
    }
    return FALSE;
}
static void SetCur(int num) { g_scene = num; wchar_t v[12]; wsprintfW(v, L"%d", num); IniSet(L"Overlay", L"Scene", v); ScbRefresh(); }
static void Apply(const Scene *sc) {                                           // сцена -> g_ovc / g_opos и ini; пресеты не из сцены выключаются
    for (int i = 0; i < g_novc; i++) if (!FindOv(sc, g_ovc[i].stem)) g_ovc[i].mode = 0;
    for (int k = 0; k < sc->n; k++) {
        const Ovr *o = &sc->ov[k]; OvCfg *c = OvCfgGet(o->stem, TRUE); if (!c) continue;
        c->mode = o->mode; c->x = o->x; c->y = o->y; c->sc = o->sc;
        for (int j = g_nopos - 1; j >= 0; j--) if (!lstrcmpiW(g_opos[j].stem, o->stem)) {          // положения этого пресета заменяются положениями сцены
            wchar_t kk[100]; wsprintfW(kk, L"%s|%s", g_opos[j].stem, g_opos[j].mon); IniSet(L"OverlayPos", kk, NULL);
            for (int m = j; m + 1 < g_nopos; m++) g_opos[m] = g_opos[m + 1];
            g_nopos--;
        }
        for (int j = 0; j < o->np; j++) {
            OvPos *p = OvPosGet(o->stem, o->pos[j].mon, TRUE); if (!p) continue;
            p->x = o->pos[j].x; p->y = o->pos[j].y; p->sc = o->pos[j].sc;
            wchar_t kk[100], vv[48]; wsprintfW(kk, L"%s|%s", o->stem, o->pos[j].mon); wsprintfW(vv, L"%d,%d,%d", p->x, p->y, p->sc); IniSet(L"OverlayPos", kk, vv);
        }
    }
    for (int i = 0; i < g_novc; i++) OvCfgSave(&g_ovc[i]);
    SetCur(sc->num); OvApplyMon(); ShowSync();
}
static void Say(int id, int num, const wchar_t *name) {
    wchar_t t[160]; wsprintfW(t, Tr(id), num); if (name && name[0]) { Cat(t, 160, L" \x00b7 "); Cat(t, 160, name); } Toast(t);
}
static void Do(int num) {
    Scene *sc = Load(num);
    if (!sc) { wchar_t t[80]; wsprintfW(t, Tr(L_SC_NOSUCH), num); Toast(t); return; }
    Apply(sc); Say(L_SC_APPLIED, num, sc->name); Free(sc);
}
static void Next(void) {
    Scan(); if (!nl) { Toast(Tr(L_SC_EMPTY)); return; }
    int n = lst[0].num; for (int i = 0; i < nl; i++) if (lst[i].num > g_scene) { n = lst[i].num; break; }
    Do(n);
}
static void ByBtn(int b) {
    Scan(); for (int i = 0; i < nl; i++) if (lst[i].button == b) { Do(lst[i].num); return; }
    wchar_t t[80]; wsprintfW(t, Tr(L_SC_NOBTN), b); Toast(t);
}
static void SaveNew(void) {
    Scan(); if (nl >= 64) { Toast(Tr(L_SC_FAIL)); return; }
    int num = 1; for (int i = 0; i < nl; i++) if (lst[i].num >= num) num = lst[i].num + 1;
    Scene *sc = (Scene *)Alloc(sizeof(Scene)); sc->num = num; Snap(sc);
    for (int b = 1; b <= 5 && !sc->button; b++) { BOOL used = FALSE; for (int i = 0; i < nl; i++) if (lst[i].button == b) used = TRUE; if (!used) sc->button = b; }
    if (Save(sc)) { SetCur(num); Say(L_SC_SAVED, num, NULL); } else Toast(Tr(L_SC_FAIL));
    Free(sc);
}
static void Overwrite(int num) {
    Scene *sc = Load(num); if (!sc) { Toast(Tr(L_SC_FAIL)); return; }
    Snap(sc); if (Save(sc)) { SetCur(num); Say(L_SC_SAVED, num, sc->name); } else Toast(Tr(L_SC_FAIL));
    Free(sc);
}
static void SetButton(int num, int b) {
    Scan();
    if (b > 0) for (int i = 0; i < nl; i++) if (lst[i].num != num && lst[i].button == b) { Scene *o = Load(lst[i].num); if (o) { o->button = 0; Save(o); Free(o); } }     // кнопка у другой сцены снимается
    Scene *sc = Load(num); if (!sc) { Toast(Tr(L_SC_FAIL)); return; }
    sc->button = b; if (!Save(sc)) Toast(Tr(L_SC_FAIL)); Free(sc);
}
static void Delete(int num) {
    wchar_t p[MAX_PATH + 2]; FPath(num, p); p[lstrlenW(p) + 1] = 0;
    SHFILEOPSTRUCTW op; memset(&op, 0, sizeof op); op.wFunc = FO_DELETE; op.pFrom = p; op.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_SILENT | FOF_NOERRORUI;
    if (SHFileOperationW(&op) || op.fAnyOperationsAborted) { Toast(Tr(L_SC_FAIL)); return; }
    if (g_scene == num) SetCur(0);
    Say(L_SC_DELD, num, NULL);
}
/* маленький диалог ввода строки (имя сцены) */
static wchar_t dbuf[64]; static BOOL ddone, dok; static HWND dedit;
static LRESULT CALLBACK DProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_COMMAND) {
        if (LOWORD(w) == IDOK) { GetWindowTextW(dedit, dbuf, 64); dok = TRUE; ddone = TRUE; return 0; }
        if (LOWORD(w) == IDCANCEL) { ddone = TRUE; return 0; }
    }
    if (m == WM_CLOSE) { ddone = TRUE; return 0; }
    return DefWindowProcW(h, m, w, l);
}
static BOOL Ask(const wchar_t *title, wchar_t *buf) {                           // buf[64]: исходное значение / результат
    static BOOL reg; if (!reg) { RegClass(L"DKSceneName", DProc, 0); reg = TRUE; }
    POINT pt; GetCursorPos(&pt); MONITORINFO mi; mi.cbSize = sizeof mi; GetMonitorInfoW(MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST), &mi);
    DWORD st = WS_POPUP | WS_CAPTION | WS_SYSMENU, ex = WS_EX_TOPMOST | WS_EX_DLGMODALFRAME;
    RECT r = {0, 0, 320, 88}; AdjustWindowRectEx(&r, st, FALSE, ex);
    int W = r.right - r.left, H = r.bottom - r.top, X = (mi.rcWork.left + mi.rcWork.right - W) / 2, Y = (mi.rcWork.top + mi.rcWork.bottom - H) / 2;
    HWND dw = CreateWindowExW(ex, L"DKSceneName", title, st, X, Y, W, H, NULL, NULL, g_inst, NULL); if (!dw) return FALSE;
    HFONT f = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
    dedit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", buf, WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, 12, 12, 296, 24, dw, (HMENU)100, g_inst, NULL);
    HWND ok = CreateWindowExW(0, L"BUTTON", L"OK", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON, 148, 50, 76, 26, dw, (HMENU)IDOK, g_inst, NULL);
    HWND cn = CreateWindowExW(0, L"BUTTON", Tr(L_CANCEL), WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON, 232, 50, 76, 26, dw, (HMENU)IDCANCEL, g_inst, NULL);
    SendMessageW(dedit, WM_SETFONT, (WPARAM)f, TRUE); SendMessageW(ok, WM_SETFONT, (WPARAM)f, TRUE); SendMessageW(cn, WM_SETFONT, (WPARAM)f, TRUE);
    SendMessageW(dedit, EM_SETLIMITTEXT, 40, 0); SendMessageW(dedit, EM_SETSEL, 0, -1);
    ddone = dok = FALSE; ShowWindow(dw, SW_SHOW); ForceFg(dw); SetFocus(dedit);
    MSG m;
    while (!ddone && GetMessageW(&m, NULL, 0, 0) > 0) { if (!IsDialogMessage(dw, &m)) { TranslateMessage(&m); DispatchMessageW(&m); } }
    if (!ddone) PostQuitMessage(0);                                              // WM_QUIT во время ввода - отдать дальше
    BOOL r2 = dok; if (r2) lstrcpynW(buf, dbuf, 64);
    DestroyWindow(dw); dedit = NULL; return r2;
}
static void Rename(int num) {
    Scene *sc = Load(num); if (!sc) { Toast(Tr(L_SC_FAIL)); return; }
    wchar_t t[64]; lstrcpynW(t, sc->name, 64);
    if (Ask(Tr(L_SC_NAME_T), t)) { lstrcpynW(sc->name, t, 64); if (Save(sc)) Say(L_SC_SAVED, num, sc->name); else Toast(Tr(L_SC_FAIL)); }
    Free(sc);
}
static void EscAmp(const wchar_t *s, wchar_t *e, int cap) { int o = 0; for (; *s && o < cap - 2; s++) { if (*s == L'&') e[o++] = L'&'; e[o++] = *s; } e[o] = 0; }
static HMENU Menu(int cur) {                                                    // cur - сцена, к которой относятся пункты «…текущую» (0 - нет)
    Scan(); if (cur && Find(cur) < 0) cur = 0;
    tgt = cur; HMENU m = CreatePopupMenu();
    for (int i = 0; i < nl; i++) {
        wchar_t e[200], nm[140], t[16]; wsprintfW(t, L"%d", lst[i].num); lstrcpyW(e, t);
        if (lst[i].name[0]) { Cat(e, 200, L" \x00b7 "); EscAmp(lst[i].name, nm, 140); Cat(e, 200, nm); }
        if (lst[i].num == g_scene) { Scene *sc = Load(lst[i].num); if (sc) { if (Differs(sc)) Cat(e, 200, L" *"); Free(sc); } }
        if (lst[i].button) { wsprintfW(t, L"\t[%d]", lst[i].button); Cat(e, 200, t); }
        AppendMenuW(m, MF_STRING | (lst[i].num == g_scene ? MF_CHECKED : 0), 1300 + i, e);
    }
    if (nl) AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING, 1370, Tr(L_SC_NEW));
    if (nl) {
        UINT g = cur ? 0 : MF_GRAYED; int cb = cur ? lst[Find(cur)].button : 0;
        AppendMenuW(m, MF_STRING | g, 1371, Tr(L_SC_OVR)); AppendMenuW(m, MF_STRING | g, 1372, Tr(L_SC_REN));
        HMENU bm = CreatePopupMenu();
        for (int b = 0; b <= 5; b++) { wchar_t t[8]; wsprintfW(t, L"%d", b); AppendMenuW(bm, MF_STRING | (cb == b ? MF_CHECKED : 0), 1380 + b, b ? t : Tr(L_SC_BTN0)); }
        AppendMenuW(m, MF_POPUP | g, (UINT_PTR)bm, Tr(L_SC_BTN));
        AppendMenuW(m, MF_STRING | g, 1373, Tr(L_SC_DEL));
        AppendMenuW(m, MF_SEPARATOR, 0, NULL);
        AppendMenuW(m, MF_STRING | (g_rSceneBtn ? MF_CHECKED : 0), 1390, Tr(L_SC_SHOWBTN));
    }
    AppendMenuW(m, MF_STRING, 1391, Tr(L_SC_DIR));
    return m;
}
static void Cmd(int c) {
    if (c >= 1300 && c < 1364) { int i = c - 1300; if (i < nl) Do(lst[i].num); }
    else if (c == 1370) SaveNew();
    else if (c == 1371 && tgt) Overwrite(tgt);
    else if (c == 1372 && tgt) Rename(tgt);
    else if (c >= 1380 && c <= 1385 && tgt) SetButton(tgt, c - 1380);
    else if (c == 1373 && tgt) Delete(tgt);
    else if (c == 1390) { g_rSceneBtn = !g_rSceneBtn; IniSet(L"Overlay", L"SceneButtons", g_rSceneBtn ? L"1" : L"0"); }
    else if (c == 1391) { wchar_t d[MAX_PATH]; lstrcpynW(d, g_dir, MAX_PATH); Cat(d, MAX_PATH, L"overlays"); CreateDirectoryW(d, NULL); Cat(d, MAX_PATH, L"\\scenes"); CreateDirectoryW(d, NULL); ShellExecuteW(NULL, L"open", d, NULL, NULL, SW_SHOWNORMAL); }
    ScbRefresh();                                                               // кнопки сцен под кнопкой записи: список/выключатель могли измениться
}
}   // namespace ScNs
/* --- кнопки сцен 1..5 под полосой «кнопка записи + уровни + шестерёнка»: одно окно из круглых кнопок (только для номеров, к которым привязана сцена);
   список (номер кнопки, сцена, имя) держится в памяти и обновляется после операций ScNs и раз в ~1,5 с (ручные правки папки), в WM_PAINT диск не читается --- */
static HWND scw, sctip; static int scN, scB[5], scNum[5], scW, scH, scD, scHot = -1; static wchar_t scNm[5][64]; static BOOL scLoaded, scMenu; static wchar_t scSig[500], scTipTx[100];
static void ScbLoad(void) {
    ScNs::Scan(); scN = 0; wchar_t sg[500]; sg[0] = 0; int cur = g_scene; wchar_t t[12];
    for (int b = 1; b <= 5; b++) for (int i = 0; i < ScNs::nl; i++) if (ScNs::lst[i].button == b) {
        scB[scN] = b; scNum[scN] = ScNs::lst[i].num; lstrcpynW(scNm[scN], ScNs::lst[i].name, 64);
        wsprintfW(t, L"%d:%d|", b, scNum[scN]); Cat(sg, 500, t); Cat(sg, 500, scNm[scN]); Cat(sg, 500, L"|"); scN++; break;
    }
    wsprintfW(t, L"c%d", cur); Cat(sg, 500, t); scLoaded = TRUE;
    if (lstrcmpW(sg, scSig)) { lstrcpyW(scSig, sg); if (scw) InvalidateRect(scw, NULL, FALSE); }
}
static int ScbHit(int x, int y) { int g = scD / 8 < 2 ? 2 : scD / 8; for (int i = 0; i < scN; i++) { int cx = i * (scD + g); if (x >= cx && x < cx + scD && y >= 0 && y < scD) return i; } return -1; }
static LRESULT CALLBACK ScTipProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_ERASEBKGND) return 1;
    if (m == WM_NCHITTEST) return HTTRANSPARENT;
    if (m == WM_PAINT) {
        PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); RECT r; GetClientRect(h, &r);
        HBRUSH bg = CreateSolidBrush(RGB(32, 33, 36)), bd = CreateSolidBrush(RGB(80, 82, 88)); FillRect(dc, &r, bd); RECT q = {1, 1, r.right - 1, r.bottom - 1}; FillRect(dc, &q, bg);
        HGDIOBJ of = SelectObject(dc, GetStockObject(DEFAULT_GUI_FONT)); SetBkMode(dc, TRANSPARENT); SetTextColor(dc, RGB(240, 240, 240));
        DrawTextW(dc, scTipTx, -1, &q, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(dc, of); DeleteObject(bg); DeleteObject(bd); EndPaint(h, &ps); return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
static void ScbTip(BOOL show) {
    if (!show || scHot < 0 || scHot >= scN) { if (sctip) ShowWindow(sctip, SW_HIDE); return; }
    if (scNm[scHot][0]) lstrcpynW(scTipTx, scNm[scHot], 100); else wsprintfW(scTipTx, Tr(L_SC_APPLIED), scNum[scHot]);
    if (!sctip) {
        RegClass(L"DKRecScTip", ScTipProc, 0);
        sctip = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"DKRecScTip", L"", WS_POPUP, 0, 0, 10, 10, NULL, NULL, g_inst, NULL);
        if (!sctip) return; SetWindowDisplayAffinity(sctip, 0x11);
    }
    HDC dc = GetDC(sctip); HGDIOBJ of = SelectObject(dc, GetStockObject(DEFAULT_GUI_FONT)); SIZE sz = {0, 0}; GetTextExtentPoint32W(dc, scTipTx, lstrlenW(scTipTx), &sz); SelectObject(dc, of); ReleaseDC(sctip, dc);
    int W = sz.cx + 16, H = sz.cy + 8; POINT p; GetCursorPos(&p); MONITORINFO mi; mi.cbSize = sizeof mi; GetMonitorInfoW(MonitorFromPoint(p, MONITOR_DEFAULTTONEAREST), &mi);
    int x = p.x - W / 2, y = p.y + 22;
    if (y + H > mi.rcMonitor.bottom) y = p.y - H - 8;
    if (x + W > mi.rcMonitor.right) x = mi.rcMonitor.right - W; if (x < mi.rcMonitor.left) x = mi.rcMonitor.left;
    SetWindowPos(sctip, HWND_TOPMOST, x, y, W, H, SWP_NOACTIVATE | SWP_SHOWWINDOW); InvalidateRect(sctip, NULL, FALSE);
}
static LRESULT CALLBACK ScbProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_ERASEBKGND: return 1;
    case WM_SETCURSOR: SetCursor(LoadCursorW(NULL, IDC_HAND)); return TRUE;
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_TIMER:
        if (w == 2) { KillTimer(h, 2); ScbTip(TRUE); }
        else if (w == 1 && !scMenu && !g_menuOpen) ScbRefresh();
        return 0;
    case WM_MOUSEMOVE: {
        int i = ScbHit((short)LOWORD(l), (short)HIWORD(l));
        TRACKMOUSEEVENT te = {sizeof te, TME_LEAVE, h, 0}; TrackMouseEvent(&te);
        if (i != scHot) { scHot = i; ScbTip(FALSE); KillTimer(h, 2); if (i >= 0) SetTimer(h, 2, 350, NULL); }
        return 0;
    }
    case WM_MOUSELEAVE: scHot = -1; KillTimer(h, 2); ScbTip(FALSE); return 0;
    case WM_LBUTTONUP: { int i = ScbHit((short)LOWORD(l), (short)HIWORD(l)); if (i >= 0) { int n = scNum[i]; ScbTip(FALSE); ScNs::Do(n); } return 0; }
    case WM_RBUTTONUP: {
        int i = ScbHit((short)LOWORD(l), (short)HIWORD(l)); if (i < 0) return 0;
        ScbTip(FALSE); POINT p; GetCursorPos(&p); ForceFg(h); scMenu = TRUE;
        HMENU mn = ScNs::Menu(scNum[i]); int c = (int)TrackPopupMenu(mn, TPM_RETURNCMD | TPM_RIGHTBUTTON, p.x, p.y, 0, h, NULL);
        DestroyMenu(mn); PostMessageW(h, WM_NULL, 0, 0); scMenu = FALSE; if (c) Cmd(c); else ScbRefresh();
        return 0;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); RECT r; GetClientRect(h, &r);
        HBRUSH bg = CreateSolidBrush(RGB(32, 33, 36)); FillRect(dc, &r, bg); DeleteObject(bg);
        MiniGp(); GpGraphics *g = NULL; BOOL aa = mtokOn && GdipCreateFromHDC(dc, &g) == Ok && g;
        if (aa) GdipSetSmoothingMode(g, SmoothingModeAntiAlias);
        int gp = scD / 8 < 2 ? 2 : scD / 8;
        HFONT f = CreateFontW(-scD * 52 / 100, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Segoe UI"); HGDIOBJ of = SelectObject(dc, f); SetBkMode(dc, TRANSPARENT);
        for (int i = 0; i < scN; i++) {
            int x = i * (scD + gp); BOOL cur = scNum[i] == g_scene;
            if (aa) {
                GpBrush *br = NULL; GpPen *pn = NULL;
                if (GdipCreateSolidFill(cur ? 0xFF0A84FF : 0xFF202124, (GpSolidFill **)&br) == Ok) { GdipFillEllipse(g, br, (float)x + 0.5f, 0.5f, (float)scD - 1.5f, (float)scD - 1.5f); GdipDeleteBrush(br); }
                if (GdipCreatePen1(cur ? 0xFFF2F2F2 : 0xFF505258, 1.5f, UnitPixel, &pn) == Ok && pn) { GdipDrawEllipse(g, pn, (float)x + 0.75f, 0.75f, (float)scD - 2.f, (float)scD - 2.f); GdipDeletePen(pn); }
            }
            wchar_t t[4]; wsprintfW(t, L"%d", scB[i]); RECT q = {x, 0, x + scD, scD}; SetTextColor(dc, cur ? RGB(255, 255, 255) : RGB(240, 240, 240));
            DrawTextW(dc, t, -1, &q, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        }
        SelectObject(dc, of); DeleteObject(f); if (g) GdipDeleteGraphics(g);
        EndPaint(h, &ps); return 0;
    }
    case WM_DESTROY: KillTimer(h, 1); KillTimer(h, 2); if (sctip) { HWND t = sctip; sctip = NULL; DestroyWindow(t); } scw = NULL; scHot = -1; return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
static void ScbSync(void) {                                                     // видимость и позиция: только кэш списка, диск не читается (кроме первого показа)
    BOOL want = hw && !aud && g_rSceneBtn;
    if (want && !scLoaded) ScbLoad();
    if (!want) scLoaded = FALSE;
    if (!want || !scN) { if (scw) DestroyWindow(scw); return; }
    RECT r; if (!GetWindowRect(hw, &r)) return;
    if (!IsWindowVisible(hw)) { if (scw) ShowWindow(scw, SW_HIDE); return; }
    int S = r.bottom - r.top, GS = S * 72 / 100; if (GS < 32) GS = 32; int XS = S * 34 / 100; if (XS < 12) XS = 12;
    int D = S * 58 / 100; if (D < 22) D = 22; int gp = D / 8 < 2 ? 2 : D / 8, gap = 4, W = scN * D + (scN - 1) * gp;
    MONITORINFO mi; mi.cbSize = sizeof mi; GetMonitorInfoW(MonitorFromWindow(hw, MONITOR_DEFAULTTONEAREST), &mi);
    int sb = r.bottom > bGY + GS ? r.bottom : bGY + GS;                         // низ полосы: кнопка / шестерёнка
    int x = bSide > 0 ? r.left : r.right - W, y = sb + gap;
    if (y + D > mi.rcMonitor.bottom) { int st = r.top < bGY - XS ? r.top : bGY - XS; if (st < mi.rcMonitor.top) st = mi.rcMonitor.top; y = st - gap - D; }   // снизу не влезает - над полосой
    if (x + W > mi.rcMonitor.right) x = mi.rcMonitor.right - W; if (x < mi.rcMonitor.left) x = mi.rcMonitor.left;
    BOOL rg = FALSE;
    if (!scw) {
        RegClass(L"DKRecScn", ScbProc, 0);
        scw = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"DKRecScn", L"", WS_POPUP, x, y, W, D, NULL, NULL, g_inst, NULL);
        if (!scw) return;
        SetWindowDisplayAffinity(scw, 0x11);                                    // в видео не попадает
        SetTimer(scw, 1, 1500, NULL); rg = TRUE;
    } else if (scW != W || scH != D) rg = TRUE;
    scD = D;
    if (rg) {
        HRGN u = NULL; for (int i = 0; i < scN; i++) { HRGN e = CreateEllipticRgn(i * (D + gp), 0, i * (D + gp) + D + 1, D + 1); if (u) { CombineRgn(u, u, e, RGN_OR); DeleteObject(e); } else u = e; }
        SetWindowRgn(scw, u, TRUE); scW = W; scH = D; InvalidateRect(scw, NULL, FALSE);
    }
    SetWindowPos(scw, HWND_TOPMOST, x, y, W, D, SWP_NOACTIVATE | SWP_SHOWWINDOW);
}
static void ScbRefresh(void) { if (hw || scw) { ScbLoad(); ScbSync(); } }
static void SceneRun(int n) { if (n) ScNs::Do(n); else ScNs::Next(); }
static void SceneBtn(int b) { ScNs::ByBtn(b); }
static HMENU OvMenu(void) {
    HMENU m = CreatePopupMenu(); ScanOv(); BOOL done[24]; memset(done, 0, sizeof done);
    AppendMenuW(m, MF_STRING | (g_rOvOn ? MF_CHECKED : 0), 69, Tr(L_REC_OV_ON));     // общий выключатель оверлеев: и в записи, и на экране; режимы пресетов не меняет
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    if (!npre) AppendMenuW(m, MF_STRING | MF_GRAYED, 0, Tr(L_REC_OV_NONE));
    for (int g = 0; g < npre; g++) {
        if (done[g]) continue;
        HMENU gm = pre[g].grp[0] ? CreatePopupMenu() : m;                 // пресеты из подпапки - в своё подменю
        for (int i = g; i < npre; i++) {
            if (done[i] || lstrcmpiW(pre[i].grp, pre[g].grp)) continue;
            done[i] = TRUE;
            OvCfg *c = OvCfgGet(pre[i].stem, FALSE); int md = c ? c->mode : 0; HMENU s = CreatePopupMenu();
            const wchar_t *nm[3] = {Tr(L_REC_OV_OFF), Tr(L_REC_OV_VID), Tr(L_REC_OV_FILE)};
            for (int j = 0; j < 3; j++) AppendMenuW(s, MF_STRING | (md == j ? MF_CHECKED : 0), 300 + i * 8 + j, nm[j]);
            if (pre[i].cam) { AppendMenuW(s, MF_SEPARATOR, 0, NULL); AppendMenuW(s, MF_STRING, 300 + i * 8 + 4, Tr(L_CC_MENU)); }     // настройка камеры-оверлея
            wchar_t e[140]; int o = 0; for (int j = 0; pre[i].stem[j] && o < 130; j++) { if (pre[i].stem[j] == L'&') e[o++] = L'&'; e[o++] = pre[i].stem[j]; } e[o] = 0;
            if (pre[i].cam) { for (const wchar_t *t = Tr(L_REC_OV_CAM); *t && o < 134; t++) e[o++] = *t; e[o] = 0; }   // пометка «камера»
            if (md) { e[o++] = L' '; e[o++] = 0x2713; e[o] = 0; }               // галочка у включённых
            AppendMenuW(gm, MF_POPUP, (UINT_PTR)s, e);
        }
        if (gm != m) {
            wchar_t e[100]; int o = 0; for (int j = 0; pre[g].grp[j] && o < 90; j++) { if (pre[g].grp[j] == L'&') e[o++] = L'&'; e[o++] = pre[g].grp[j]; } e[o] = 0;
            AppendMenuW(m, MF_POPUP, (UINT_PTR)gm, e);
        }
    }
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING | (g_rShow ? MF_CHECKED : 0), 62, Tr(L_REC_OV_SHOW));
    AppendMenuW(m, MF_STRING | (g_rPwd ? MF_CHECKED : 0), 60, Tr(L_REC_OV_PWD));
    AppendMenuW(m, MF_STRING, 61, Tr(L_REC_OV_DIR));
    return m;
}
static HMENU Menu(void) {
    HMENU m = CreatePopupMenu(); wchar_t t[64];
    AppendMenuW(m, MF_STRING | (g_rNoTb ? MF_CHECKED : 0), 20, Tr(L_REC_NOTB));
    AppendMenuW(m, MF_STRING | (g_rCur ? MF_CHECKED : 0), 21, Tr(L_REC_CUR));
    AppendMenuW(m, MF_STRING | (g_fxAll ? MF_CHECKED : 0), 67, Tr(L_REC_FX));
    AppendMenuW(m, MF_STRING, 68, Tr(L_REC_FXCFG));
    AppendMenuW(m, MF_STRING | (!areaOn && g_rScr == 0 ? MF_CHECKED : 0), 27, Tr(L_REC_BTN));
    { HMONITOR hm[8]; int n = Mons(hm), am = AreaMon();                    // при выбранной области отмечаем её монитор, а не кнопку/прошлый выбор
      for (int i = 0; i < n; i++) {
          MONITORINFO m2; m2.cbSize = sizeof m2; wchar_t e[80]; if (!GetMonitorInfoW(hm[i], &m2)) continue;
          wsprintfW(e, Tr(L_REC_MON), i + 1, m2.rcMonitor.right - m2.rcMonitor.left, m2.rcMonitor.bottom - m2.rcMonitor.top);
          AppendMenuW(m, MF_STRING | ((areaOn ? am == i + 1 : g_rScr == i + 1) ? MF_CHECKED : 0), 50 + i, e);
      } }
    AppendMenuW(m, MF_STRING | (!areaOn && g_rScr < 0 ? MF_CHECKED : 0), 26, Tr(L_REC_ALL));
    AppendMenuW(m, MF_STRING | (areaOn ? MF_CHECKED : 0) | (aud || recording ? MF_GRAYED : 0), 28, Tr(L_REC_AREA));
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_POPUP, (UINT_PTR)MicMenu(), Tr(L_REC_MIC));
    AppendMenuW(m, MF_POPUP, (UINT_PTR)OvMenu(), Tr(L_REC_OV));
    AppendMenuW(m, MF_POPUP, (UINT_PTR)ScNs::Menu(g_scene), Tr(L_SC_MENU));
    AppendMenuW(m, MF_STRING, 63, Tr(L_REC_OV_CFG));
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    static const int f[3] = {15, 30, 60};
    for (int i = 0; i < 3; i++) { wsprintfW(t, Tr(L_REC_FPS), f[i]); AppendMenuW(m, MF_STRING | (g_rFps == f[i] ? MF_CHECKED : 0), 22 + i, t); }
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    static const int ak[3] = {96, 128, 192};
    for (int i = 0; i < 3; i++) { wsprintfW(t, Tr(L_REC_AUDKB), ak[i]); AppendMenuW(m, MF_STRING | (g_rAk == ak[i] ? MF_CHECKED : 0), 64 + i, t); }
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING, 25, Tr(L_REC_DIR));
    return m;
}
static void Cmd(int c) {
    wchar_t v[8];
    if (c == 20) { g_rNoTb = !g_rNoTb; IniSet(L"Record", L"NoTaskbar", g_rNoTb ? L"1" : L"0"); }
    else if (c == 21) { g_rCur = !g_rCur; IniSet(L"Record", L"Cursor", g_rCur ? L"1" : L"0"); }
    else if (c == 1090) { g_rBeep = !g_rBeep; IniSet(L"Record", L"TakeBeep", g_rBeep ? L"1" : L"0"); }
    else if (c == 1091) { g_rLvl = !g_rLvl; IniSet(L"Record", L"Levels", g_rLvl ? L"1" : L"0"); LvSync(); }
    else if (c >= 1100 && c < 1280) {
        int t = (c - 1100) / 60, e = (c - 1100) % 60; wchar_t *d = g_rTrk[t];
        if (e == 0) d[0] = 0; else if (e == 1) lstrcpyW(d, L"sys");
        else if (e < 18) wsprintfW(d, L"sys:%s", rndList[e - 2]); else wsprintfW(d, L"mic:%s", micList[e - 18]);
        wchar_t k[12]; wsprintfW(k, L"Track%d", t + 2); IniSet(L"Record", k, d); LvSync();
    }
    else if (c == 68) FxOpen();
    else if (c == 67) { g_fxAll = !g_fxAll; IniSet(L"Record", L"Effects", g_fxAll ? L"1" : L"0"); ShowSync(); }
    else if (c >= 64 && c <= 66) { g_rAk = c == 64 ? 96 : c == 65 ? 128 : 192; wsprintfW(v, L"%d", g_rAk); IniSet(L"Record", L"AudioKbps", v); }
    else if (c >= 22 && c <= 24) { g_rFps = c == 22 ? 15 : c == 23 ? 30 : 60; wsprintfW(v, L"%d", g_rFps); IniSet(L"Record", L"Fps", v); }
    else if (c == 28) SelectArea();
    else if (c == 26 || c == 27 || (c >= 50 && c < 58)) {
        g_rScr = c == 26 ? -1 : c == 27 ? 0 : c - 49; wsprintfW(v, L"%d", g_rScr); IniSet(L"Record", L"Screen", c == 26 ? L"all" : v);
        areaOn = FALSE; Repaint(); ShowSync();                       // другой экран - область, её индикатор на кнопке и места оверлеев сбрасываются
    }
    else if (c >= 30 && c < 48) {
        if (c == 30) g_rMic[0] = 0; else if (c == 31) { g_rMic[0] = L'-'; g_rMic[1] = 0; } else lstrcpynW(g_rMic, micList[c - 32], 80);
        IniSet(L"Record", L"Mic", g_rMic); LvSync();
    }
    else if (c == 60) { g_rPwd = !g_rPwd; IniSet(L"Overlay", L"HidePasswords", g_rPwd ? L"1" : L"0"); }
    else if (c == 62) { g_rShow = !g_rShow; IniSet(L"Overlay", L"Show", g_rShow ? L"1" : L"0"); ShowSync(); }
    else if (c == 69) { g_rOvOn = !g_rOvOn; IniSet(L"Overlay", L"Record", g_rOvOn ? L"1" : L"0"); ShowSync(); }
    else if (c == 63) OvConfig();
    else if (c == 61) { wchar_t d[MAX_PATH]; lstrcpynW(d, g_dir, MAX_PATH); Cat(d, MAX_PATH, L"\\overlays"); CreateDirectoryW(d, NULL); ShellExecuteW(NULL, L"open", d, NULL, NULL, SW_SHOWNORMAL); }
    else if (c >= 300 && c < 500) {
        int i = (c - 300) / 8, j = (c - 300) % 8;
        if (i < npre && j == 4 && pre[i].cam) CcNs::Open(i);
        else if (i < npre && j < 3) { OvCfg *g = OvCfgGet(pre[i].stem, TRUE); if (g) { g->mode = j; OvCfgSave(g); ShowSync(); if (j) Toast(Tr(L_REC_OV_WARN)); } }
    }
    else if (c >= 1300 && c < 1500) ScNs::Cmd(c);
    else if (c == 25) { wchar_t d[MAX_PATH]; Dir(d); CreateDirectoryW(d, NULL); ShellExecuteW(NULL, L"open", d, NULL, NULL, SW_SHOWNORMAL); }
}
}   // namespace RecNs

/* ---------- обрезка записи: предпросмотр, таймлайн, вырезание кусков (перепаковка, без перекодирования) ---------- */
namespace CutNs {
using namespace CutCore;
enum { CMD_FILE = 1, CMD_PLAYALL, CMD_PLAY, CMD_MARKA, CMD_MARKB, CMD_DEL, CMD_EDIT, CMD_UNDO, CMD_REDO, CMD_RESET, CMD_SAVE };
enum { WM_CUT_PCT = WM_APP + 40, WM_CUT_DONE };
static const int CLW = 900, CLH = 680;
static HWND hw, pv, tl, bFile, bPlayAll, bPlay, bA, bB, bDel, bEdit, bUndo, bRedo, bReset, bSave;
static IMFPMediaPlayer *pl; static BOOL mfOn;
static wchar_t file[MAX_PATH] = {0}, outFile[MAX_PATH] = {0}, status[240] = {0};
static Info info;
static long long pos, selA, selB; static BOOL hasA, hasB;
static BOOL dragging, dragMoved, playing, saving; static int playMode;                // режим: 1 - весь файл, 2 - только оставшееся
static long long dragFrom; static int dragX; static int dragMode; static long long dragOrigA, dragOrigB;
static Seg cuts[32]; static int ncuts;
static unsigned char wave[1200]; static BOOL waveOk;
static Seg gKeep[40]; static int gKeepN;
static struct Undo { Seg c[32]; int n; } und[24], red[24]; static int nund, nred;
static HANDLE th; static volatile LONG stopF;
static RECT rcPv = {12, 12, 888, 352}, rcTl = {12, 364, 888, 484};

static void Fmt(long long t, wchar_t *b) {
    if (t < 0) t = 0;
    long long s = (t + 5000000) / 10000000;
    wsprintfW(b, L"%d:%02d", (int)(s / 60), (int)(s % 60));
}
static void Fmt10(long long t, wchar_t *b) {
    if (t < 0) t = 0;
    long long r = t + 500000, s = r / 10000000;
    wsprintfW(b, L"%d:%02d.%d", (int)(s / 60), (int)(s % 60), (int)((r / 1000000) % 10));
}
static long long Snap(long long t) {                              // ближайший ключевой кадр
    long long best = t, bd = -1;
    for (int i = 0; i < info.nkeys; i++) {
        long long d = info.keys[i].pts - t; if (d < 0) d = -d;
        if (bd < 0 || d < bd) { bd = d; best = info.keys[i].pts; }
    }
    return best;
}
static long long SnapUp(long long t) {                            // первый ключевой кадр не раньше t (резать назад нельзя)
    if (info.nkeys <= 0) return t;
    for (int i = 0; i < info.nkeys; i++) if (info.keys[i].pts >= t) return info.keys[i].pts;
    return info.dur;
}
static long long KeyAfter(long long t) {
    if (info.nkeys <= 0) return t;
    for (int i = 0; i < info.nkeys; i++) if (info.keys[i].pts > t) return info.keys[i].pts;
    return info.dur;
}
static int XOf(long long t) { int w = rcTl.right - rcTl.left; if (info.dur <= 0) return 14; long long x = 14 + (w - 28) * t / info.dur; return (int)x; }
static long long TOf(int x) {
    int w = rcTl.right - rcTl.left; if (w <= 28 || info.dur <= 0) return 0;
    long long t = (long long)(x - 14) * info.dur / (w - 28);
    if (t < 0) t = 0; if (t > info.dur) t = info.dur; return t;
}
static BOOL SelOK(void) { return hasA && hasB && selB > selA + 100000; }
static void Seek(long long t) {
    if (!pl) return;
    PROPVARIANT p; PropVariantInit(&p); p.vt = VT_I8; p.hVal.QuadPart = t;
    pl->SetPosition(GUID_NULL, &p); PropVariantClear(&p);
}
static long long PlayerPos(void) {
    long long r = pos; PROPVARIANT p; PropVariantInit(&p);
    if (pl && SUCCEEDED(pl->GetPosition(GUID_NULL, &p)) && p.vt == VT_I8) r = p.hVal.QuadPart;
    PropVariantClear(&p); return r;
}
static long long SkipCuts(long long t) {                          // перескочить вырезанные куски
    for (;;) {
        BOOL ch = FALSE;
        for (int i = 0; i < ncuts; i++) if (t >= cuts[i].a && t < cuts[i].b) { t = cuts[i].b; ch = TRUE; }
        if (!ch) return t;
    }
}
static void PlayBtn(void) {
    if (bPlayAll) SetWindowTextW(bPlayAll, Tr(playing && playMode == 1 ? L_CUT_PAUSE : L_CUT_PLAYALL));
    if (bPlay) SetWindowTextW(bPlay, Tr(playing && playMode == 2 ? L_CUT_PAUSE : L_CUT_PLAY));
}
static void StopPlay(void) { if (playing && pl) pl->Pause(); playing = FALSE; playMode = 0; PlayBtn(); }
static int CutAt(long long t) { for (int i = 0; i < ncuts; i++) if (t >= cuts[i].a && t < cuts[i].b) return i; return -1; }
static void SetBtns(void) {
    BOOL on = !saving;
    HWND bs[] = {bFile, bPlayAll, bPlay, bA, bB, bDel, bEdit, bUndo, bRedo, bReset, bSave};
    for (int i = 0; i < 11; i++) if (bs[i]) EnableWindow(bs[i], on);
    if (!on) return;
    EnableWindow(bPlayAll, file[0] != 0); EnableWindow(bPlay, file[0] != 0);
    EnableWindow(bDel, SelOK()); EnableWindow(bEdit, file[0] && CutAt(pos) >= 0); EnableWindow(bUndo, nund > 0); EnableWindow(bRedo, nred > 0);
    EnableWindow(bSave, file[0] && ncuts > 0);
    EnableWindow(bReset, ncuts > 0); EnableWindow(bA, file[0] != 0); EnableWindow(bB, file[0] != 0);
}
static void SetStatus(const wchar_t *s) { lstrcpynW(status, s, 240); if (hw) InvalidateRect(hw, NULL, TRUE); }
static void Title(void) {
    if (!hw) return;
    wchar_t t[300], nm[MAX_PATH]; lstrcpynW(nm, file, MAX_PATH);
    wchar_t *p = nm; for (wchar_t *q = nm; *q; q++) if (*q == L'\\') p = q + 1;
    wsprintfW(t, L"%s — %s", Tr(L_CUT_TITLE), p);
    SetWindowTextW(hw, t);
}
static void MakeOut(void) {
    wchar_t base[MAX_PATH], ext[16] = {0};
    lstrcpynW(base, file, MAX_PATH);
    wchar_t *bs = base; for (wchar_t *q = base; *q; q++) if (*q == L'\\') bs = q + 1;
    wchar_t *dot = NULL; for (wchar_t *q = bs; *q; q++) if (*q == L'.') dot = q;
    if (dot) { lstrcpynW(ext, dot, 16); *dot = 0; }
    for (int k = 1; k < 10; k++) {
        if (k == 1) wsprintfW(outFile, L"%s_cut%s", base, ext);
        else wsprintfW(outFile, L"%s_cut%d%s", base, k, ext);
        if (lstrcmpiW(outFile, file) && GetFileAttributesW(outFile) == INVALID_FILE_ATTRIBUTES) return;
    }
}
static void InvalidateAll(void) { if (hw) InvalidateRect(hw, NULL, TRUE); if (tl) InvalidateRect(tl, NULL, TRUE); }
static void SaveUndo(void) {
    if (nund == 24) { memmove(und, und + 1, 23 * sizeof und[0]); nund = 23; }
    und[nund].n = ncuts; memcpy(und[nund].c, cuts, sizeof(Seg) * ncuts); nund++;
}
static void SaveRedo(void) {
    if (nred == 24) { memmove(red, red + 1, 23 * sizeof red[0]); nred = 23; }
    red[nred].n = ncuts; memcpy(red[nred].c, cuts, sizeof(Seg) * ncuts); nred++;
}
static void PushUndo(void) { SaveUndo(); nred = 0; }                  // новое действие обнуляет «повтор»
static void UndoAct(void) {
    if (!nund) return;
    SaveRedo();
    nund--; ncuts = und[nund].n; memcpy(cuts, und[nund].c, sizeof(Seg) * ncuts);
    hasA = hasB = FALSE; SetStatus(Tr(L_CUT_UNDONE)); InvalidateAll(); SetBtns();
}
static void RedoAct(void) {
    if (!nred) return;
    SaveUndo();
    nred--; ncuts = red[nred].n; memcpy(cuts, red[nred].c, sizeof(Seg) * ncuts);
    hasA = hasB = FALSE; SetStatus(Tr(L_CUT_REDONE)); InvalidateAll(); SetBtns();
}
static void DeleteSel(void) {
    if (!SelOK()) { Toast(Tr(L_CUT_NOSEL)); return; }
    if (ncuts >= 32) { Toast(Tr(L_CUT_MANY)); return; }
    long long a = selA, b = selB;
    if (a > b) { long long t = a; a = b; b = t; }
    b = SnapUp(b); if (b > info.dur) b = info.dur;                    // продолжение - с ключевого кадра
    if (b - a < 100000) { Toast(Tr(L_CUT_NOSEL)); return; }
    PushUndo();
    cuts[ncuts].a = a; cuts[ncuts].b = b; ncuts++;
    hasA = hasB = FALSE;
    SetStatus(Tr(L_CUT_DELETED)); InvalidateAll(); SetBtns();
}
static void EditCut(void) {                                       // вернуть кусок из-под курсора в выделение и поправить границы
    int i = CutAt(pos);
    if (i < 0) { Toast(Tr(L_CUT_NOZONE)); return; }
    StopPlay();
    PushUndo();
    selA = cuts[i].a; selB = cuts[i].b; hasA = hasB = TRUE;
    for (int k = i; k < ncuts - 1; k++) cuts[k] = cuts[k + 1];
    ncuts--;
    SetStatus(Tr(L_CUT_EDITING)); InvalidateAll(); SetBtns();
}
static void Step(int dir) {                                       // переход по ключевым кадрам
    if (info.dur <= 0) return;
    long long t = pos;
    if (info.nkeys > 0) {
        if (dir > 0) {
            t = info.dur;
            for (int i = 0; i < info.nkeys; i++) if (info.keys[i].pts > pos + 1000) { t = info.keys[i].pts; break; }
        } else {
            t = 0;
            for (int i = info.nkeys - 1; i >= 0; i--) if (info.keys[i].pts < pos - 1000) { t = info.keys[i].pts; break; }
        }
    } else t += dir * 1000000LL;
    if (t < 0) t = 0; if (t > info.dur) t = info.dur;
    pos = t; Seek(pos); if (tl) InvalidateRect(tl, NULL, FALSE); SetBtns();
}
static void StartPlay(int mode) {
    if (!pl || info.dur <= 0) return;
    if (playing && playMode == mode) { pl->Pause(); playing = FALSE; playMode = 0; PlayBtn(); return; }
    if (pos >= info.dur - 1000000) pos = 0;
    if (mode == 2) { pos = SkipCuts(pos); if (pos >= info.dur) pos = 0; }
    Seek(pos); pl->Play(); playing = TRUE; playMode = mode; PlayBtn();
}
static void Load(const wchar_t *p);
static void OpenFileDialog(void) {
    wchar_t f[MAX_PATH] = {0};
    OPENFILENAMEW o; memset(&o, 0, sizeof o); o.lStructSize = sizeof o; o.hwndOwner = hw;
    wchar_t flt[260]; int o2 = 0;
    const wchar_t *lab = Tr(L_CUT_FILTER_MEDIA), *pat = L"*.mp4;*.m4a;*.mov;*.m4v;*.wmv;*.avi;*.mp3;*.wav;*.aac", *all = Tr(L_CUT_FILTER_ALL);
    for (const wchar_t *s = lab; *s && o2 < 250; s++) flt[o2++] = *s; flt[o2++] = 0;
    for (const wchar_t *s = pat; *s && o2 < 250; s++) flt[o2++] = *s; flt[o2++] = 0;
    for (const wchar_t *s = all; *s && o2 < 250; s++) flt[o2++] = *s; flt[o2++] = 0;
    flt[o2++] = '*'; flt[o2++] = '.'; flt[o2++] = '*'; flt[o2++] = 0; flt[o2++] = 0;
    o.lpstrFilter = flt; o.lpstrFile = f; o.nMaxFile = MAX_PATH;
    o.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    if (g_recDir[0]) o.lpstrInitialDir = g_recDir;
    if (GetOpenFileNameW(&o)) Load(f);
}
static void Load(const wchar_t *p) {
    StopPlay();
    Info ni; memset(&ni, 0, sizeof ni);
    HCURSOR old = SetCursor(LoadCursorW(NULL, IDC_WAIT));
    int rc = Scan(p, &ni);
    waveOk = rc == CUT_OK ? (Waveform(p, ni.dur, wave, 1200) == CUT_OK) : FALSE;
    SetCursor(old);
    if (rc != CUT_OK) { FreeInfo(&ni); wchar_t t[400]; wsprintfW(t, Tr(L_CUT_OPENFAIL), p); Toast(t); if (!file[0]) DestroyWindow(hw); return; }
    FreeInfo(&info); info = ni;
    lstrcpynW(file, p, MAX_PATH);
    if (!pl) MFPCreateMediaPlayer(NULL, FALSE, MFP_OPTION_NONE, NULL, pv, &pl);
    if (pl) {
        IMFPMediaItem *it = NULL;
        if (SUCCEEDED(pl->CreateMediaItemFromURL(p, TRUE, 0, &it)) && it) { pl->SetMediaItem(it); it->Release(); pl->Play(); pl->Pause(); }
    }
    ncuts = 0; nund = 0; hasA = hasB = FALSE; selA = selB = 0; pos = 0;
    Seek(0); Title(); SetStatus(Tr(L_CUT_READY)); SetBtns(); InvalidateAll();
}
/* --- таймлайн: ключевые кадры, вырезанные куски, выделение, курсор --- */
/* --- курсор на таймлайне: у краёв выделения - двусторонняя стрелка, внутри - "переместить" --- */
static void TlCursor(HWND h) {
    if (info.dur <= 0) { SetCursor(LoadCursorW(NULL, IDC_ARROW)); return; }
    if (dragging) {
        LPCWSTR id = dragMode == 2 || dragMode == 3 ? (LPCWSTR)IDC_SIZEWE : dragMode == 4 ? (LPCWSTR)IDC_SIZEALL : (LPCWSTR)IDC_CROSS;
        SetCursor(LoadCursorW(NULL, id)); return;
    }
    if (SelOK()) {
        POINT p; GetCursorPos(&p); ScreenToClient(h, &p);
        int xa = XOf(selA), xb = XOf(selB);
        if ((p.x >= xa - 5 && p.x <= xa + 5) || (p.x >= xb - 5 && p.x <= xb + 5)) { SetCursor(LoadCursorW(NULL, IDC_SIZEWE)); return; }
        if (p.x > xa && p.x < xb) { SetCursor(LoadCursorW(NULL, IDC_SIZEALL)); return; }
    }
    SetCursor(LoadCursorW(NULL, IDC_ARROW));
}
static LRESULT CALLBACK TlProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_ERASEBKGND: return 1;
    case WM_SETCURSOR: if (LOWORD(l) == HTCLIENT) { TlCursor(h); return TRUE; } break;
    case WM_KEYDOWN:
        if (w == VK_LEFT) Step(-1);
        else if (w == VK_RIGHT) Step(1);
        else if (w == VK_DELETE) DeleteSel();
        else if (w == VK_HOME) { pos = 0; Seek(0); InvalidateAll(); }
        else if (w == VK_END) { pos = info.dur; Seek(pos); InvalidateAll(); }
        else if ((w | 32) == L'z' && (GetKeyState(VK_CONTROL) & 0x8000)) { if (GetKeyState(VK_SHIFT) & 0x8000) RedoAct(); else UndoAct(); }
        else if (w == VK_SPACE) StartPlay(playMode == 1 ? 1 : 2);
        else if (w == VK_ESCAPE) { hasA = hasB = FALSE; InvalidateAll(); SetBtns(); }
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); RECT r; GetClientRect(h, &r);
        HDC md = CreateCompatibleDC(dc); HBITMAP hb = CreateCompatibleBitmap(dc, r.right, r.bottom); HGDIOBJ ob = SelectObject(md, hb);
        HBRUSH bg = CreateSolidBrush(RGB(26, 28, 33)); FillRect(md, &r, bg); DeleteObject(bg);
        int w = r.right, hh = r.bottom, pad = 14;
        RECT rail = {pad, 26, w - pad, hh - 20};
        if (info.dur <= 0) { HGDIOBJ of = SelectObject(md, GetStockObject(DEFAULT_GUI_FONT)); SetBkMode(md, TRANSPARENT); SetTextColor(md, RGB(150, 150, 150)); const wchar_t *t = Tr(L_CUT_NOFILE); TextOutW(md, pad, 40, t, lstrlenW(t)); SelectObject(md, of); }
        else {
            HBRUSH kept = CreateSolidBrush(RGB(48, 52, 61)), out = CreateSolidBrush(RGB(20, 21, 24)), red = CreateSolidBrush(RGB(133, 54, 54)), rb = CreateSolidBrush(RGB(44, 88, 168));
            FillRect(md, &rail, kept);
            if (waveOk && info.naudio > 0) {                                   // форма волны первого звукового потока
                HPEN pw = CreatePen(PS_SOLID, 1, RGB(108, 112, 122)); HGDIOBJ ow = SelectObject(md, pw);
                int cy = (rail.top + rail.bottom) / 2, hw = (rail.bottom - rail.top) / 2 - 3, rw = rail.right - rail.left;
                for (int x = rail.left; x < rail.right; x++) {
                    int b = rw > 0 ? (x - rail.left) * 1200 / rw : 0; if (b < 0) b = 0; if (b >= 1200) b = 1199;
                    int hh = wave[b] * hw / 255; MoveToEx(md, x, cy - hh, NULL); LineTo(md, x, cy + hh + 1);
                }
                SelectObject(md, ow); DeleteObject(pw);
            }
            for (int i = 0; i < ncuts; i++) { RECT c = {XOf(cuts[i].a), rail.top, XOf(cuts[i].b), rail.bottom}; if (c.right > c.left) FillRect(md, &c, red); }
            if (SelOK()) { RECT s = {XOf(selA), rail.top, XOf(selB), rail.bottom}; if (s.right > s.left) FillRect(md, &s, rb); }
            DeleteObject(kept); DeleteObject(out); DeleteObject(red); DeleteObject(rb);
            HPEN pk = CreatePen(PS_SOLID, 1, RGB(92, 96, 108)); HGDIOBJ op = SelectObject(md, pk);
            { int kstep = info.nkeys > (w - 28) / 3 ? info.nkeys / ((w - 28) / 3) + 1 : 1; for (int i = 0; i < info.nkeys; i += kstep) { int x = XOf(info.keys[i].pts); MoveToEx(md, x, rail.bottom - 7, NULL); LineTo(md, x, rail.bottom); } }
            SelectObject(md, op); DeleteObject(pk);
            long long step = 1; for (;;) { int n = (int)(info.dur / (step * 10000000)); if (n <= 10) break; step = step < 5 ? 5 : step < 10 ? 10 : step < 30 ? 30 : step < 60 ? 60 : step * 2; if (step > 3600) break; }
            HFONT of = (HFONT)SelectObject(md, GetStockObject(DEFAULT_GUI_FONT));
            SetBkMode(md, TRANSPARENT); SetTextColor(md, RGB(150, 153, 160));
            HPEN pt = CreatePen(PS_SOLID, 1, RGB(70, 74, 84)); HGDIOBJ op2 = SelectObject(md, pt);
            for (long long t = 0; t <= info.dur; t += step * 10000000) {
                int x = XOf(t); MoveToEx(md, x, rail.top, NULL); LineTo(md, x, rail.top - 4);
                wchar_t b[24]; Fmt(t, b); if (x < w - 150) TextOutW(md, x + 2, 2, b, lstrlenW(b));
            }
            SelectObject(md, op2); DeleteObject(pt);
            wchar_t cur[48], tot[24]; Fmt(pos, cur); Fmt(info.dur, tot);
            wchar_t tt[80]; wsprintfW(tt, L"%s / %s", cur, tot);
            SetTextColor(md, RGB(235, 238, 244)); TextOutW(md, w - pad - 100, 2, tt, lstrlenW(tt));
            int px = XOf(pos); HPEN pp = CreatePen(PS_SOLID, 1, RGB(255, 255, 255)); op = SelectObject(md, pp);
            MoveToEx(md, px, 16, NULL); LineTo(md, px, rail.bottom + 2);
            POINT tri[3] = {{px - 5, 14}, {px + 5, 14}, {px, 22}}; HBRUSH wb = CreateSolidBrush(RGB(255, 255, 255));
            HGDIOBJ obr = SelectObject(md, wb); Polygon(md, tri, 3); SelectObject(md, obr);
            SelectObject(md, op); DeleteObject(pp); DeleteObject(wb);
            if (hasA) { int x = XOf(selA); HPEN pm = CreatePen(PS_SOLID, 2, RGB(52, 199, 89)); op = SelectObject(md, pm); MoveToEx(md, x, rail.top, NULL); LineTo(md, x, rail.bottom); SelectObject(md, op); DeleteObject(pm); }
            if (hasB) { int x = XOf(selB); HPEN pm = CreatePen(PS_SOLID, 2, RGB(255, 159, 10)); op = SelectObject(md, pm); MoveToEx(md, x, rail.top, NULL); LineTo(md, x, rail.bottom); SelectObject(md, op); DeleteObject(pm); }
            SelectObject(md, of);
        }
        BitBlt(dc, 0, 0, r.right, r.bottom, md, 0, 0, SRCCOPY);
        SelectObject(md, ob); DeleteObject(hb); DeleteDC(md); EndPaint(h, &ps); return 0;
    }
    case WM_LBUTTONDOWN:
        if (info.dur <= 0) return 0;
        SetFocus(h); SetCapture(h); StopPlay(); dragging = TRUE; dragMoved = FALSE;
        dragX = (short)LOWORD(l); dragFrom = TOf(dragX); dragMode = 1;     // 1 - новое выделение, 2/3 - левая/правая граница, 4 - всё выделение
        if (SelOK()) {
            int xa = XOf(selA), xb = XOf(selB), da = dragX > xa ? dragX - xa : xa - dragX, db = dragX > xb ? dragX - xb : xb - dragX;
            if (da <= 5) dragMode = 2;
            else if (db <= 5) dragMode = 3;
            else if (dragX > xa && dragX < xb) { dragMode = 4; dragOrigA = selA; dragOrigB = selB; }
        }
        return 0;
    case WM_MOUSEMOVE:
        if (dragging) {
            int x = (short)LOWORD(l);
            if (!dragMoved && (x > dragX + 2 || x < dragX - 2)) dragMoved = TRUE;
            if (dragMoved) {
                long long t = TOf(x);
                if (dragMode == 1) {
                    if (t == dragFrom) { selA = selB = t; hasA = hasB = FALSE; }
                    else { selA = dragFrom < t ? dragFrom : t; selB = dragFrom < t ? t : dragFrom; hasA = hasB = TRUE; }
                } else if (dragMode == 2) {
                    selA = t < selB ? t : selB - 10000; hasA = hasB = TRUE;
                } else if (dragMode == 3) {
                    selB = t > selA ? t : selA + 10000; hasA = hasB = TRUE;
                } else {
                    long long d = t - dragFrom, na = dragOrigA + d, nb = dragOrigB + d;
                    if (na < 0) { nb -= na; na = 0; }
                    if (nb > info.dur) { na -= nb - info.dur; nb = info.dur; if (na < 0) na = 0; }
                    selA = na; selB = nb; hasA = hasB = TRUE;
                }
                InvalidateAll(); SetBtns();
            }
        }
        return 0;
    case WM_LBUTTONUP:
        if (dragging) {
            ReleaseCapture(); dragging = FALSE;
            if (dragMoved) {
                if (!SelOK()) hasA = hasB = FALSE;                    // границы двигаются свободно; к ключевому кадру их приводим при удалении
            } else {                                                    // простой клик - перейти, ничего не выделяя
                pos = dragFrom; Seek(pos);
            }
            InvalidateAll(); SetBtns();
        }
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
static LRESULT CALLBACK PvProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_ERASEBKGND) { HDC dc = (HDC)w; RECT r; GetClientRect(h, &r); HBRUSH b = CreateSolidBrush(RGB(0, 0, 0)); FillRect(dc, &r, b); DeleteObject(b); return 1; }
    if (m == WM_PAINT) {
        PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); RECT r; GetClientRect(h, &r);
        HBRUSH b = CreateSolidBrush(RGB(0, 0, 0)); FillRect(dc, &r, b); DeleteObject(b);
        if (hw && !info.nvideo) {
            HGDIOBJ of = SelectObject(dc, GetStockObject(DEFAULT_GUI_FONT)); SetBkMode(dc, TRANSPARENT); SetTextColor(dc, RGB(140, 143, 150));
            const wchar_t *t = Tr(L_CUT_AUDIO); int n = lstrlenW(t); SIZE sz; GetTextExtentPoint32W(dc, t, n, &sz);
            TextOutW(dc, (r.right - sz.cx) / 2, (r.bottom - sz.cy) / 2, t, n); SelectObject(dc, of);
        }
        EndPaint(h, &ps); return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
static void DrawCutsText(HDC dc) {
    wchar_t s[600]; int o = 0;
    if (!ncuts) { lstrcpynW(s, Tr(L_CUT_NONE), 600); }
    else {
        o = wsprintfW(s, L"%s ", Tr(L_CUT_CUTS));
        for (int i = 0; i < ncuts && i < 4 && o < 500; i++) { wchar_t a[24], b[24]; Fmt10(cuts[i].a, a); Fmt10(cuts[i].b, b); o += wsprintfW(s + o, L"%d) %s–%s   ", i + 1, a, b); }
        if (ncuts > 4 && o < 520) wsprintfW(s + o, L"… +%d", ncuts - 4);
    }
    RECT r = {12, 600, 888, 618}; SetBkMode(dc, TRANSPARENT); SetTextColor(dc, GetSysColor(COLOR_WINDOWTEXT));
    DrawTextW(dc, s, -1, &r, DT_LEFT | DT_TOP | DT_WORDBREAK);
}
static LRESULT CALLBACK Proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_ERASEBKGND: { RECT r; GetClientRect(h, &r); HBRUSH b = CreateSolidBrush(GetSysColor(COLOR_BTNFACE)); FillRect((HDC)w, &r, b); DeleteObject(b); return 1; }
    case WM_KEYDOWN:
        if (w == VK_LEFT) Step(-1);
        else if (w == VK_RIGHT) Step(1);
        else if (w == VK_DELETE) DeleteSel();
        else if ((w | 32) == L'z' && (GetKeyState(VK_CONTROL) & 0x8000)) { if (GetKeyState(VK_SHIFT) & 0x8000) RedoAct(); else UndoAct(); }
        else if (w == VK_SPACE) StartPlay(playMode == 1 ? 1 : 2);
        else if (w == VK_ESCAPE) { hasA = hasB = FALSE; InvalidateAll(); SetBtns(); }
        return 0;
    case WM_ACTIVATE: if (LOWORD(w) != WA_INACTIVE && tl) SetFocus(tl); return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps);
        HGDIOBJ of = SelectObject(dc, GetStockObject(DEFAULT_GUI_FONT)); SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, GetSysColor(COLOR_WINDOWTEXT));
        wchar_t t[600], d[24], e[24];
        RECT r = {12, 536, 440, 596};
        if (file[0]) {
            const wchar_t *nm = file; for (const wchar_t *q = file; *q; q++) if (*q == L'\\') nm = q + 1;
            Fmt(info.dur, d);
            int o = wsprintfW(t, L"%s\r\n%s: %s   %s: %d, %s: %d\r\n%s: %d", nm, Tr(L_CUT_LEN), d, Tr(L_CUT_STREAMS), info.nvideo, Tr(L_CUT_AUDIO), info.naudio, Tr(L_CUT_KEYS), info.nkeys);
            if (hasA) { Fmt10(selA, e); o += wsprintfW(t + o, L"   %s: %s", Tr(L_CUT_MARKA), e); }
            if (hasB) { Fmt10(selB, e); o += wsprintfW(t + o, L"   %s: %s", Tr(L_CUT_MARKB), e); }
        } else lstrcpynW(t, Tr(L_CUT_NOFILE), 600);
        DrawTextW(dc, t, -1, &r, DT_LEFT | DT_TOP | DT_WORDBREAK);
        RECT hr = {450, 536, 888, 596};
        SetTextColor(dc, RGB(90, 94, 102));
        DrawTextW(dc, Tr(L_CUT_HINT), -1, &hr, DT_LEFT | DT_TOP | DT_WORDBREAK);
        DrawCutsText(dc);
        RECT sr = {12, 622, 888, 672};
        SetTextColor(dc, RGB(90, 94, 102));
        DrawTextW(dc, status, -1, &sr, DT_LEFT | DT_TOP | DT_WORDBREAK);
        SelectObject(dc, of); EndPaint(h, &ps); return 0;
    }
    case WM_COMMAND: {
        int id = LOWORD(w);
        if (id == CMD_FILE) OpenFileDialog();
        else if (!saving) {
            if (id == CMD_PLAYALL) StartPlay(1);
            else if (id == CMD_PLAY) StartPlay(2);
            else if (id == CMD_MARKA) { selA = pos; hasA = TRUE; if (hasB && selB <= selA) hasB = FALSE; SetStatus(Tr(L_CUT_READY)); InvalidateAll(); SetBtns(); }
            else if (id == CMD_MARKB) { selB = pos; hasB = TRUE; if (hasA && selB <= selA) hasB = FALSE; SetStatus(Tr(L_CUT_READY)); InvalidateAll(); SetBtns(); }
            else if (id == CMD_DEL) DeleteSel();
            else if (id == CMD_EDIT) EditCut();
            else if (id == CMD_UNDO) UndoAct();
            else if (id == CMD_REDO) RedoAct();
            else if (id == CMD_RESET) {
                if (ncuts && MessageBoxW(hw, Tr(L_CUT_CONFIRM), Tr(L_CUT_TITLE), MB_YESNO | MB_ICONQUESTION | MB_SETFOREGROUND) == IDYES) {
                    PushUndo(); ncuts = 0; hasA = hasB = FALSE; SetStatus(Tr(L_CUT_RESETDONE)); InvalidateAll(); SetBtns();
                }
            } else if (id == CMD_SAVE) {
                gKeepN = MakeSegs(0, info.dur, cuts, ncuts, gKeep, 40);
                if (!ncuts || gKeepN <= 0) { Toast(Tr(L_CUT_NOTHING)); return 0; }
                MakeOut();
                saving = TRUE; stopF = 0; SetBtns(); SetStatus(Tr(L_CUT_SAVING));
                th = CreateThread(NULL, 0, [](LPVOID) -> DWORD {
                    Job j; j.stop = &stopF; j.ctx = NULL;
                    j.progress = [](void *, int pct) { if (hw) PostMessageW(hw, WM_CUT_PCT, (WPARAM)pct, 0); };
                    int rc = Remux(file, outFile, gKeep, gKeepN, &j);
                    if (hw) PostMessageW(hw, WM_CUT_DONE, (WPARAM)rc, 0);
                    return 0;
                }, NULL, 0, NULL);
                if (!th) { saving = FALSE; SetBtns(); Toast(Tr(L_CUT_FAIL)); }
            }
        }
        if (tl) SetFocus(tl);
        return 0;
    }
    case WM_CUT_PCT: { wchar_t t[128]; wsprintfW(t, Tr(L_CUT_SAVING_PCT), (int)w); SetStatus(t); return 0; }
    case WM_CUT_DONE: {
        if (th) { WaitForSingleObject(th, 5000); CloseHandle(th); th = NULL; }
        saving = FALSE; SetBtns();
        if ((int)w == CUT_OK) { wchar_t t[400]; wsprintfW(t, Tr(L_CUT_SAVED), outFile); Toast(t); SetStatus(t); }
        else if ((int)w == CUT_CANCEL) SetStatus(Tr(L_CUT_CANCELLED));
        else { Toast(Tr(L_CUT_FAIL)); SetStatus(Tr(L_CUT_FAIL)); }
        return 0;
    }
    case WM_TIMER:
        if (w == 1 && playing) {
            pos = PlayerPos();
            if (playMode == 2) { long long s = SkipCuts(pos); if (s != pos) { pos = s; Seek(pos); } }
            if (pos >= info.dur) { playing = FALSE; playMode = 0; if (pl) pl->Pause(); PlayBtn(); }
            if (tl) InvalidateRect(tl, NULL, FALSE);
            SetBtns();
        }
        return 0;
    case WM_CLOSE:
        if (saving) { stopF = 1; if (th) { WaitForSingleObject(th, 15000); CloseHandle(th); th = NULL; } }
        DestroyWindow(h);
        return 0;
    case WM_DESTROY:
        KillTimer(h, 1);
        if (pl) { pl->Stop(); pl->ClearMediaItem(); pl->Release(); pl = NULL; }
        FreeInfo(&info); file[0] = 0; hw = NULL;
        if (mfOn) { MFShutdown(); mfOn = FALSE; }
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
static HWND Btn(HWND p, int id, const wchar_t *t, int x, int y, int w) {
    HWND b = CreateWindowExW(0, L"BUTTON", t, WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, x, y, w, 30, p, (HMENU)(INT_PTR)id, g_inst, NULL);
    if (b) SendMessageW(b, WM_SETFONT, (WPARAM)GetStockObject(DEFAULT_GUI_FONT), TRUE);
    return b;
}
static void Open(const wchar_t *path) {
    if (hw) { ForceFg(hw); SetForegroundWindow(hw); if (path) Load(path); return; }
    RegClass(L"DKRecCut", Proc, 0); RegClass(L"DKRecCutPv", PvProc, 0); RegClass(L"DKRecCutTl", TlProc, 0);
    if (!mfOn) { if (SUCCEEDED(MFStartup(MF_VERSION))) mfOn = TRUE; }
    RECT wr = {0, 0, CLW, CLH}; AdjustWindowRect(&wr, WS_CAPTION | WS_SYSMENU, FALSE);
    int W = wr.right - wr.left, H = wr.bottom - wr.top;
    POINT pt; GetCursorPos(&pt);
    MONITORINFO mi; mi.cbSize = sizeof mi; GetMonitorInfoW(MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST), &mi);
    hw = CreateWindowExW(WS_EX_TOPMOST, L"DKRecCut", Tr(L_CUT_TITLE), WS_POPUP | WS_CAPTION | WS_SYSMENU,
        (mi.rcWork.left + mi.rcWork.right - W) / 2, (mi.rcWork.top + mi.rcWork.bottom - H) / 2, W, H, NULL, NULL, g_inst, NULL);
    if (!hw) return;
    pv = CreateWindowExW(0, L"DKRecCutPv", L"", WS_CHILD | WS_VISIBLE, rcPv.left, rcPv.top, rcPv.right - rcPv.left, rcPv.bottom - rcPv.top, hw, NULL, g_inst, NULL);
    tl = CreateWindowExW(0, L"DKRecCutTl", L"", WS_CHILD | WS_VISIBLE, rcTl.left, rcTl.top, rcTl.right - rcTl.left, rcTl.bottom - rcTl.top, hw, NULL, g_inst, NULL);
    int by = 496;
    bFile = Btn(hw, CMD_FILE, Tr(L_CUT_OPEN), 12, by, 62);
    bPlayAll = Btn(hw, CMD_PLAYALL, Tr(L_CUT_PLAYALL), 78, by, 86);
    bPlay = Btn(hw, CMD_PLAY, Tr(L_CUT_PLAY), 168, by, 62);
    bA = Btn(hw, CMD_MARKA, Tr(L_CUT_MARKA), 234, by, 68);
    bB = Btn(hw, CMD_MARKB, Tr(L_CUT_MARKB), 306, by, 68);
    bDel = Btn(hw, CMD_DEL, Tr(L_CUT_CUT), 378, by, 76);
    bEdit = Btn(hw, CMD_EDIT, Tr(L_CUT_EDIT), 458, by, 68);
    bUndo = Btn(hw, CMD_UNDO, Tr(L_CUT_UNDO), 530, by, 76);
    bRedo = Btn(hw, CMD_REDO, Tr(L_CUT_REDO), 610, by, 68);
    bReset = Btn(hw, CMD_RESET, Tr(L_CUT_RESET), 682, by, 76);
    bSave = Btn(hw, CMD_SAVE, Tr(L_CUT_SAVE), 762, by, 96);
    SetStatus(Tr(L_CUT_READY));
    SetBtns();
    SetTimer(hw, 1, 100, NULL);
    ShowWindow(hw, SW_SHOW); ForceFg(hw); SetFocus(tl);
    if (path) Load(path); else OpenFileDialog();
    if (!file[0] && hw) DestroyWindow(hw);
}
}   // namespace CutNs
static void CutOpen(const wchar_t *p) { CutNs::Open(p); }

/* ---------- запись действий клавиатуры и мыши -> python-скрипт в records\ ---------- */
namespace MacroNs {
struct Ui { wchar_t win[170], name[160], aid[100]; int type; };                       // элемент под курсором в момент клика (UI Automation)
struct Ev { DWORD t; int kind, a, b, x, y; Ui *ui; };                                // kind: 0 клавиша (a=vk, b=вниз), 1 кнопка мыши (a=0..4, b=вниз), 2 пауза курсора, 3 колесо (a=дельта)
static HWND hw; static HANDLE th, evReq, evDone; static volatile LONG stopF;
static BOOL rec, paused, moved, skipUp[5]; static POINT dn, wp, lastRec; static BYTE downSet[256];
static Ev *ev; static int nev, cap; static CRITICAL_SECTION cs; static BOOL csInit;
static ULONGLONG t0, pauseAcc, pauseStart; static POINT reqPt; static Ui reqUi; static DWORD reqT; static volatile LONG reqWait, reqBusy;   // reqWait: хук ещё ждёт ответа; reqBusy: поток UIA занят запросом
static const struct { const char *n; int vk; } kKN[] = {
    {"Backspace", 8}, {"Tab", 9}, {"Enter", 13}, {"Pause", 0x13}, {"CapsLock", 0x14}, {"Esc", 27}, {"Space", 32}, {"PageUp", 33}, {"PageDown", 34}, {"End", 35}, {"Home", 36},
    {"Left", 37}, {"Up", 38}, {"Right", 39}, {"Down", 40}, {"PrintScreen", 44}, {"Insert", 45}, {"Delete", 46}, {"Win", 0x5B}, {"RWin", 0x5C}, {"Apps", 0x5D},
    {"Num0", 0x60}, {"Num1", 0x61}, {"Num2", 0x62}, {"Num3", 0x63}, {"Num4", 0x64}, {"Num5", 0x65}, {"Num6", 0x66}, {"Num7", 0x67}, {"Num8", 0x68}, {"Num9", 0x69},
    {"NumMul", 0x6A}, {"NumAdd", 0x6B}, {"NumSub", 0x6D}, {"NumDot", 0x6E}, {"NumDiv", 0x6F}, {"NumLock", 0x90}, {"ScrollLock", 0x91},
    {"Shift", 0xA0}, {"RShift", 0xA1}, {"Ctrl", 0xA2}, {"RCtrl", 0xA3}, {"Alt", 0xA4}, {"RAlt", 0xA5},
    {"Semicolon", 0xBA}, {"Equals", 0xBB}, {"Comma", 0xBC}, {"Minus", 0xBD}, {"Period", 0xBE}, {"Slash", 0xBF}, {"Backquote", 0xC0},
    {"LBracket", 0xDB}, {"Backslash", 0xDC}, {"RBracket", 0xDD}, {"Quote", 0xDE}, {"Oem102", 0xE2},
};
static void VkName(int vk, wchar_t *o) {                                              // имя клавиши для скрипта; незнакомая - числом
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) { o[0] = (wchar_t)vk; o[1] = 0; return; }
    if (vk >= VK_F1 && vk <= VK_F24) { wsprintfW(o, L"F%d", vk - VK_F1 + 1); return; }
    for (int i = 0; i < (int)(sizeof kKN / sizeof kKN[0]); i++) if (kKN[i].vk == vk) { for (int j = 0;; j++) { o[j] = (wchar_t)kKN[i].n[j]; if (!o[j]) break; } return; }
    wsprintfW(o, L"0x%02X", vk);
}
static DWORD Now(void) { return (DWORD)(GetTickCount64() - t0 - pauseAcc); }
static void Add(Ev e) {                                                               // вставка с сохранением порядка по времени
    if (!csInit) return;
    EnterCriticalSection(&cs);
    if (nev >= cap) { cap = cap ? cap * 2 : 256; ev = (Ev *)Realloc(ev, cap * sizeof(Ev)); }
    int j = nev++; while (j > 0 && ev[j - 1].t > e.t) { ev[j] = ev[j - 1]; j--; }
    ev[j] = e;
    LeaveCriticalSection(&cs);
}
static void Attach(void) {                                                            // ответ пришёл после того, как хук перестал ждать: дописать элемент к уже записанному нажатию
    if (!csInit || !(reqUi.name[0] || reqUi.aid[0] || reqUi.win[0])) return;
    EnterCriticalSection(&cs);
    for (int i = nev - 1; i >= 0; i--) {
        Ev *e = &ev[i];
        if (e->kind == 1 && e->b && e->t == reqT && e->x == reqPt.x && e->y == reqPt.y) { if (!e->ui) { e->ui = (Ui *)Alloc(sizeof(Ui)); *e->ui = reqUi; } break; }
    }
    LeaveCriticalSection(&cs);
}
static void Query(IUIAutomation *ua) {                                                // на потоке с COM: окно и элемент под reqPt
    memset(&reqUi, 0, sizeof reqUi);
    POINT pt = reqPt; HWND w = WindowFromPoint(pt), top = w ? GetAncestor(w, GA_ROOT) : NULL;
    if (top) { wchar_t cl[64], tt[100]; cl[0] = tt[0] = 0; GetClassNameW(top, cl, 64); GetWindowTextW(top, tt, 100); wsprintfW(reqUi.win, L"%s|%s", cl, tt); }
    if (!ua) return;
    IUIAutomationElement *el = NULL;
    if (SUCCEEDED(ua->ElementFromPoint(pt, &el)) && el) {
        BSTR n = NULL, a = NULL; CONTROLTYPEID ct = 0;
        el->get_CurrentName(&n); el->get_CurrentAutomationId(&a); el->get_CurrentControlType(&ct);
        if (n) { lstrcpynW(reqUi.name, n, 160); SysFreeString(n); }
        if (a) { lstrcpynW(reqUi.aid, a, 100); SysFreeString(a); }
        reqUi.type = (int)ct; el->Release();
    }
}
static DWORD WINAPI Worker(LPVOID) {                                                  // COM-поток: запросы к UI Automation и поиск остановок курсора
    CoInitializeEx(NULL, COINIT_MULTITHREADED);
    IUIAutomation *ua = NULL;
    CoCreateInstance(__uuidof(CUIAutomation), NULL, CLSCTX_INPROC_SERVER, __uuidof(IUIAutomation), (void **)&ua);
    POINT last; GetCursorPos(&last); ULONGLONG chg = GetTickCount64();
    while (!stopF) {
        if (WaitForSingleObject(evReq, 15) == WAIT_OBJECT_0) { Query(ua); if (InterlockedExchange(&reqWait, 0)) SetEvent(evDone); else Attach(); InterlockedExchange(&reqBusy, 0); }
        POINT p; GetCursorPos(&p);
        if (p.x != last.x || p.y != last.y) { last = p; chg = GetTickCount64(); continue; }
        if (rec && !paused && (p.x != lastRec.x || p.y != lastRec.y) && GetTickCount64() - chg >= (ULONGLONG)g_mHover && chg >= t0 + pauseAcc) {
            Ev e; memset(&e, 0, sizeof e); e.kind = 2; e.x = p.x; e.y = p.y; e.t = (DWORD)(chg - t0 - pauseAcc); lastRec = p; Add(e);
        }
    }
    if (ua) ua->Release();
    CoUninitialize();
    return 0;
}
static void MsgToast(const wchar_t *t) { PostMessageW(g_hwnd, WM_APP_MACRO, 0, (LPARAM)Dup(t)); }   // тост из другого потока: покажет главное окно
static DWORD WINAPI UiaThread(LPVOID) {                                               // при первой записи ставит python-пакет uiautomation, если его нет
    wchar_t c1[MAX_PATH + 80]; wsprintfW(c1, L"\"%s\" -c \"import uiautomation\"", g_python);
    STARTUPINFOW si; PROCESS_INFORMATION pi; memset(&si, 0, sizeof si); si.cb = sizeof si;
    if (CreateProcessW(NULL, c1, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) {
        WaitForSingleObject(pi.hProcess, 30000); DWORD ec = 1; GetExitCodeProcess(pi.hProcess, &ec); CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
        if (ec == 0) return 0;
    } else return 0;                                                                  // python не найден: ошибку покажет запуск скрипта
    MsgToast(Tr(L_M_UIA));
    wchar_t c2[MAX_PATH + 80]; wsprintfW(c2, L"\"%s\" -m pip install uiautomation", g_python);
    memset(&si, 0, sizeof si); si.cb = sizeof si;
    DWORD ec = 1;
    if (CreateProcessW(NULL, c2, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) {
        WaitForSingleObject(pi.hProcess, 300000); GetExitCodeProcess(pi.hProcess, &ec); CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    }
    MsgToast(ec == 0 ? Tr(L_M_UIAOK) : Tr(L_M_UIAFAIL));
    return 0;
}
static BOOL OnOwn(POINT pt) { HWND w = WindowFromPoint(pt); return hw && w && GetAncestor(w, GA_ROOT) == hw; }
}   // namespace MacroNs
static void MacroKey(UINT vk, BOOL down) {
    using namespace MacroNs;
    if (!rec || paused || vk > 255) return;
    if (down) { if (downSet[vk]) return; downSet[vk] = 1; } else { if (!downSet[vk]) return; downSet[vk] = 0; }
    Ev e; memset(&e, 0, sizeof e); e.kind = 0; e.a = (int)vk; e.b = down; e.t = Now(); Add(e);
}
static void MacroMouse(WPARAM wp, const MSLLHOOKSTRUCT *m) {
    using namespace MacroNs;
    if (!rec || paused || m->dwExtraInfo == DKMARK) return;
    int bt = -1, dn = 0;
    switch (wp) {
    case WM_LBUTTONDOWN: bt = 0; dn = 1; break; case WM_LBUTTONUP: bt = 0; break;
    case WM_RBUTTONDOWN: bt = 1; dn = 1; break; case WM_RBUTTONUP: bt = 1; break;
    case WM_MBUTTONDOWN: bt = 2; dn = 1; break; case WM_MBUTTONUP: bt = 2; break;
    case WM_XBUTTONDOWN: bt = HIWORD(m->mouseData) == 1 ? 3 : 4; dn = 1; break; case WM_XBUTTONUP: bt = HIWORD(m->mouseData) == 1 ? 3 : 4; break;
    case WM_MOUSEWHEEL: {
        Ev e; memset(&e, 0, sizeof e); e.kind = 3; e.a = (short)HIWORD(m->mouseData); e.x = m->pt.x; e.y = m->pt.y; e.t = Now(); Add(e); return;
    }
    default: return;
    }
    if (bt < 0) return;
    if (dn && OnOwn(m->pt)) { skipUp[bt] = TRUE; return; }                            // нажатие на кнопку записи в макрос не попадает
    if (!dn && skipUp[bt]) { skipUp[bt] = FALSE; return; }
    Ev e; memset(&e, 0, sizeof e); e.kind = 1; e.a = bt; e.b = dn; e.x = m->pt.x; e.y = m->pt.y; e.t = Now();
    lastRec = m->pt;
    if (dn && evReq && !InterlockedCompareExchange(&reqBusy, 1, 0)) {                   // элемент под курсором: запрос в COM-поток. Долго ждать в LL-хуке нельзя -
        reqPt = m->pt; reqT = e.t; ResetEvent(evDone); InterlockedExchange(&reqWait, 1); SetEvent(evReq);   // Windows молча снимает медленный хук; не успел - допишет сам поток
        if (WaitForSingleObject(evDone, 60) != WAIT_OBJECT_0) {
            Add(e);
            if (!InterlockedExchange(&reqWait, 0) && WaitForSingleObject(evDone, 50) == WAIT_OBJECT_0) Attach();   // поток успел в последний момент
            return;
        }
        if (reqUi.name[0] || reqUi.aid[0] || reqUi.win[0]) { e.ui = (Ui *)Alloc(sizeof(Ui)); *e.ui = reqUi; }
    }
    Add(e);
}
namespace MacroNs {
static void PyStr(Buf *b, const wchar_t *s) {                                         // строка в кавычках для python
    BufAdd(b, L"\"");
    for (; *s; s++) {
        if (*s == L'\\') BufAdd(b, L"\\\\"); else if (*s == L'"') BufAdd(b, L"\\\""); else if (*s < 32) BufAdd(b, L" ");
        else BufAdd(b, s, 1);
    }
    BufAdd(b, L"\"");
}
static void Sec(Buf *b, DWORD ms) { wchar_t t[40]; wsprintfW(t, L"    wait(%u.%02u)\n", ms / 1000, (ms % 1000) / 10); BufAdd(b, t); }
static const wchar_t *kEngine = LR"PY(
# ===================== движок воспроизведения (править не нужно) =====================
import ctypes, os, sys, time, tempfile, traceback
from ctypes import wintypes as _w

_u = ctypes.windll.user32
try:
    ctypes.windll.shcore.SetProcessDpiAwareness(2)
except Exception:
    try: _u.SetProcessDPIAware()
    except Exception: pass

_KEYS = {@KEYS@}
_EXT = {"Insert", "Delete", "Home", "End", "PageUp", "PageDown", "Left", "Right", "Up", "Down", "RCtrl", "RAlt", "Win", "RWin", "Apps", "NumDiv", "PrintScreen", "NumLock"}
_BTN = {"left": (2, 4, 0), "right": (8, 16, 0), "middle": (32, 64, 0), "x1": (128, 256, 1), "x2": (128, 256, 2)}


class _KI(ctypes.Structure):
    _fields_ = [("wVk", _w.WORD), ("wScan", _w.WORD), ("dwFlags", _w.DWORD), ("time", _w.DWORD), ("dwExtraInfo", ctypes.c_size_t)]
class _MI(ctypes.Structure):
    _fields_ = [("dx", _w.LONG), ("dy", _w.LONG), ("mouseData", _w.DWORD), ("dwFlags", _w.DWORD), ("time", _w.DWORD), ("dwExtraInfo", ctypes.c_size_t)]
class _U(ctypes.Union):
    _fields_ = [("ki", _KI), ("mi", _MI)]
class _IN(ctypes.Structure):
    _fields_ = [("type", _w.DWORD), ("u", _U)]


def _log(s):
    try:
        with open(os.path.join(tempfile.gettempdir(), "dkeys_macro.log"), "a", encoding="utf-8") as f:
            f.write(time.strftime("%Y-%m-%d %H:%M:%S ") + s + "\n")
    except Exception:
        pass

def _send(i):
    _u.SendInput(1, ctypes.byref(i), ctypes.sizeof(_IN))

def _factor():
    s = int(SPEED)
    return float(s) if s > 1 else (1.0 / -s if s < -1 else 1.0)

def wait(sec):
    time.sleep(sec / _factor())

def _vk(k):
    if isinstance(k, int): return k
    if len(k) == 1 and k.isalnum(): return ord(k.upper())
    if k[0] in "Ff" and k[1:].isdigit(): return 0x6F + int(k[1:])
    return _KEYS[k]

def _key(k, up):
    vk = _vk(k)
    i = _IN(1)
    i.u.ki = _KI(vk, _u.MapVirtualKeyW(vk, 0), (2 if up else 0) | (1 if k in _EXT else 0), 0, 0)
    _send(i)

def down(k): _key(k, False)
def up(k): _key(k, True)
def key(k):
    _key(k, False); time.sleep(0.02); _key(k, True)

def _mouse(fl, data=0):
    i = _IN(0)
    i.u.mi = _MI(0, 0, data, fl, 0, 0)
    _send(i)

def move(x, y):
    _u.SetCursorPos(int(x), int(y)); time.sleep(0.02)
def mouse_down(x, y, b="left"):
    move(x, y); d = _BTN[b]; _mouse(d[0], d[2])
def mouse_up(x, y, b="left"):
    move(x, y); d = _BTN[b]; _mouse(d[1], d[2])
def click(x, y, b="left"):
    mouse_down(x, y, b); time.sleep(0.03); mouse_up(x, y, b)
def wheel(n):
    _mouse(0x800, int(n * 120) & 0xFFFFFFFF)

def click_ui(x, y, b="left", win="", name="", aid="", ctype=0):
    """Клик по кнопке (элемент ищется через uiautomation), если не нашли - по координатам x, y."""
    if CLICK_BY_BUTTON and (name or aid):
        try:
            import uiautomation as auto
            cls, _, title = win.partition("|")
            w = None
            if title:
                w = auto.WindowControl(searchDepth=1, ClassName=cls, Name=title)
                if not w.Exists(0.5, 0.1): w = None
            if w is None:
                w = auto.WindowControl(searchDepth=1, ClassName=cls)
                if not w.Exists(UI_TIMEOUT, 0.2): raise LookupError("окно не найдено: " + win)
            p = {}
            if name: p["Name"] = name
            if aid: p["AutomationId"] = aid
            if ctype: p["ControlType"] = ctype
            e = w.Control(**p)
            if not e.Exists(UI_TIMEOUT, 0.2): raise LookupError("элемент не найден: " + (name or aid))
            r = e.BoundingRectangle
            if r.right <= r.left or r.bottom <= r.top: raise LookupError("у элемента нет размера: " + (name or aid))
            click((r.left + r.right) // 2, (r.top + r.bottom) // 2, b)
            return
        except Exception as ex:
            _log("click_ui: %r" % (ex,))
    click(x, y, b)


def _run():
    n = 0
    while True:
        macro()
        n += 1
        if int(REPEAT) > 0 and n >= int(REPEAT): break
        time.sleep(0.2)

try:
    _run()
except Exception:
    _log(traceback.format_exc())
    raise
)PY";
static void Save(DWORD mods) {                                                        // события -> records\rec_ГГГГММДД_ЧЧММСС.py
    EnterCriticalSection(&cs);
    int n = nev;
    for (int pass = 0; pass < 1; pass++) {                                            // хвост: нажатые модификаторы самого хоткея остановки в запись не попадают
        while (n > 0 && ev[n - 1].kind == 0 && ev[n - 1].b) {
            int vk = ev[n - 1].a; DWORD mb = (vk == 0x5B || vk == 0x5C) ? DM_WIN : (vk == 0xA0 || vk == 0xA1 || vk == 0x10) ? DM_SHIFT : (vk == 0xA2 || vk == 0xA3 || vk == 0x11) ? DM_CTRL : (vk == 0xA4 || vk == 0xA5 || vk == 0x12) ? DM_ALT : 0;
            if (mb && (mods & mb)) n--; else break;
        }
    }
    if (!n) { LeaveCriticalSection(&cs); Toast(Tr(L_M_EMPTY)); return; }
    SYSTEMTIME st; GetLocalTime(&st);
    Buf b = {0}; wchar_t t[400];
    wsprintfW(t, L"# Запись %02d.%02d.%04d %02d:%02d\n# Строки ниже - действия по порядку, wait() - пауза в секундах (правьте и удаляйте строки свободно)\n# Если нужен цикл используйте for i in range(5):\n", st.wDay, st.wMonth, st.wYear, st.wHour, st.wMinute);
    BufAdd(&b, t);
    BufAdd(&b, L"SPEED = 1              # скорость: от -10 до 10 (без 0). 2..10 - быстрее в N раз, -2..-10 - медленнее в N раз, 1 или -1 - как записано\n");
    BufAdd(&b, L"REPEAT = 1             # сколько раз повторить (0 - без конца, остановка повторным нажатием хоткея записи)\n");
    BufAdd(&b, L"CLICK_BY_BUTTON = True # True - клик по кнопке, найденной по имени (если окно сместилось); не нашли - клик по координатам. False - всегда по координатам\n");
    BufAdd(&b, L"UI_TIMEOUT = 3         # сколько секунд ждать окно или кнопку\n\n\ndef macro():\n");
    DWORD prev = 0; int emitted = 0;
    for (int i = 0; i < n; i++) {
        Ev *e = &ev[i]; wchar_t nm[24];
        if (e->t > prev && e->t - prev >= 10) Sec(&b, e->t - prev);
        prev = e->t;
        if (e->kind == 0) {
            VkName(e->a, nm);
            if (e->b && i + 1 < n && ev[i + 1].kind == 0 && !ev[i + 1].b && ev[i + 1].a == e->a && ev[i + 1].t - e->t <= 400) {
                wsprintfW(t, L"    key(\"%s\")\n", nm); BufAdd(&b, t); prev = ev[i + 1].t; i++;
            } else { wsprintfW(t, L"    %s(\"%s\")\n", e->b ? L"down" : L"up", nm); BufAdd(&b, t); }
        } else if (e->kind == 1) {
            const wchar_t *bn = e->a == 0 ? L"left" : e->a == 1 ? L"right" : e->a == 2 ? L"middle" : e->a == 3 ? L"x1" : L"x2";
            BOOL one = e->b && i + 1 < n && ev[i + 1].kind == 1 && !ev[i + 1].b && ev[i + 1].a == e->a && ev[i + 1].t - e->t <= 600 && (ev[i + 1].x - e->x <= 5 && e->x - ev[i + 1].x <= 5) && (ev[i + 1].y - e->y <= 5 && e->y - ev[i + 1].y <= 5);
            if (one) {
                Ui *u = e->ui;
                if (u && (u->name[0] || u->aid[0])) {
                    wsprintfW(t, L"    click_ui(%d, %d, \"%s\", win=", e->x, e->y, bn); BufAdd(&b, t); PyStr(&b, u->win);
                    BufAdd(&b, L", name="); PyStr(&b, u->name); BufAdd(&b, L", aid="); PyStr(&b, u->aid);
                    wsprintfW(t, L", ctype=%d)\n", u->type); BufAdd(&b, t);
                } else { wsprintfW(t, L"    click(%d, %d, \"%s\")\n", e->x, e->y, bn); BufAdd(&b, t); }
                prev = ev[i + 1].t; i++;
            } else { wsprintfW(t, L"    mouse_%s(%d, %d, \"%s\")\n", e->b ? L"down" : L"up", e->x, e->y, bn); BufAdd(&b, t); }
        } else if (e->kind == 2) { wsprintfW(t, L"    move(%d, %d)\n", e->x, e->y); BufAdd(&b, t); }
        else { int d = e->a / 120; if (!d) d = e->a > 0 ? 1 : -1; wsprintfW(t, L"    wheel(%d)\n", d); BufAdd(&b, t); }
        emitted++;
    }
    LeaveCriticalSection(&cs);
    if (!emitted) BufAdd(&b, L"    pass\n");
    Buf keys = {0}; wchar_t kt[60];
    for (int i = 0; i < (int)(sizeof kKN / sizeof kKN[0]); i++) {
        wchar_t nm[24]; for (int j = 0;; j++) { nm[j] = (wchar_t)kKN[i].n[j]; if (!nm[j]) break; }
        wsprintfW(kt, L"\"%s\": %d, ", nm, kKN[i].vk); BufAdd(&keys, kt);
    }
    const wchar_t *en = kEngine, *ph = en; while (*ph && !(ph[0] == L'@' && ph[1] == L'K' && ph[2] == L'E' && ph[3] == L'Y' && ph[4] == L'S' && ph[5] == L'@')) ph++;
    BufAdd(&b, L"\n"); BufAdd(&b, en, (int)(ph - en)); if (keys.p) BufAdd(&b, keys.p); if (*ph) BufAdd(&b, ph + 6);
    Free(keys.p);
    wchar_t p[MAX_PATH]; wsprintfW(p, L"%srec_%04d%02d%02d_%02d%02d%02d.py", g_recDir, st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    WriteText(p, b.p); Free(b.p);
    wchar_t m[MAX_PATH + 60]; wsprintfW(m, Tr(L_M_SAVED), p + lstrlenW(g_recDir)); Toast(m);
}
static void SavePos(void) {
    RECT r; if (!hw || !GetWindowRect(hw, &r)) return;
    wchar_t v[32]; wsprintfW(v, L"%d,%d", r.left, r.top); IniSet(L"Macro", L"Pos", v); g_mPos[0] = r.left; g_mPos[1] = r.top;
}
static void Start(void) {
    if (rec) return;
    if (!csInit) { InitializeCriticalSection(&cs); csInit = TRUE; }
    EnterCriticalSection(&cs); nev = 0; LeaveCriticalSection(&cs);
    memset(downSet, 0, sizeof downSet); memset(skipUp, 0, sizeof skipUp);
    t0 = GetTickCount64(); pauseAcc = 0; paused = FALSE; GetCursorPos(&lastRec);
    evReq = CreateEventW(NULL, FALSE, FALSE, NULL); evDone = CreateEventW(NULL, FALSE, FALSE, NULL); reqWait = reqBusy = 0;
    stopF = 0; th = CreateThread(NULL, 0, Worker, NULL, 0, NULL);
    rec = TRUE;
    HANDLE u = CreateThread(NULL, 0, UiaThread, NULL, 0, NULL); if (u) CloseHandle(u);
    Toast(Tr(L_M_START));
    if (hw) InvalidateRect(hw, NULL, FALSE);
}
static void Stop(DWORD mods) {
    if (!rec) return;
    rec = FALSE; InterlockedExchange(&stopF, 1);
    if (th) { WaitForSingleObject(th, 1000); CloseHandle(th); th = NULL; }
    if (evReq) { CloseHandle(evReq); evReq = NULL; } if (evDone) { CloseHandle(evDone); evDone = NULL; }
    if (hw) InvalidateRect(hw, NULL, FALSE);
    Save(mods);
    EnterCriticalSection(&cs);
    for (int i = 0; i < nev; i++) Free(ev[i].ui);
    nev = 0; LeaveCriticalSection(&cs);
}
static void Pause(void) {
    if (!rec) return;
    if (!paused) { pauseStart = GetTickCount64(); paused = TRUE; }
    else { pauseAcc += GetTickCount64() - pauseStart; paused = FALSE; GetCursorPos(&lastRec); }
    if (hw) InvalidateRect(hw, NULL, FALSE);
}
static void MenuCmd(int c) {                                                          // пункты меню настроек записи действий
    if (c == 1) { CreateDirectoryW(g_recDir, NULL); ShellExecuteW(NULL, L"open", g_recDir, NULL, NULL, SW_SHOWNORMAL); }
    else if (c >= 10 && c < 15) {
        static const int ms[5] = {100, 200, 300, 500, 1000};
        g_mHover = ms[c - 10]; wchar_t v[8]; wsprintfW(v, L"%d", g_mHover); IniSet(L"Macro", L"HoverMs", v);
    }
}
static HMENU MacroMenu(void) {
    HMENU m = CreatePopupMenu(), s = CreatePopupMenu();
    static const int ms[5] = {100, 200, 300, 500, 1000};
    for (int i = 0; i < 5; i++) { wchar_t t[32]; wsprintfW(t, Tr(L_M_MS), ms[i]); AppendMenuW(s, MF_STRING | (g_mHover == ms[i] ? MF_CHECKED : 0), 10 + i, t); }
    AppendMenuW(m, MF_POPUP, (UINT_PTR)s, Tr(L_M_HOVER));
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING, 1, Tr(L_M_FOLDER));
    return m;
}
static void PopupMenu(HWND h) {                                                       // меню настроек: правый клик по кнопке
    POINT p; GetCursorPos(&p); ForceFg(h);
    HMENU mn = MacroMenu(); int c = (int)TrackPopupMenu(mn, TPM_RETURNCMD | TPM_RIGHTBUTTON, p.x, p.y, 0, h, NULL);
    DestroyMenu(mn); PostMessageW(h, WM_NULL, 0, 0); if (c) MenuCmd(c);
}
static LRESULT CALLBACK Proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); RECT r; GetClientRect(h, &r); int S = r.right;
        HBRUSH bg = CreateSolidBrush(RGB(32, 33, 36)); FillRect(dc, &r, bg); DeleteObject(bg);
        HPEN pw = CreatePen(PS_SOLID, 2, RGB(255, 255, 255)); HBRUSH red = CreateSolidBrush(RGB(255, 59, 48));
        HGDIOBJ op = SelectObject(dc, pw), ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
        Ellipse(dc, 2, 2, S - 2, S - 2);
        SelectObject(dc, GetStockObject(NULL_PEN)); SelectObject(dc, red);
        if (rec && paused) { RoundRect(dc, S * 32 / 100, S * 30 / 100, S * 45 / 100, S * 70 / 100 + 1, 3, 3); RoundRect(dc, S * 55 / 100, S * 30 / 100, S * 68 / 100 + 1, S * 70 / 100 + 1, 3, 3); }
        else if (rec) { RoundRect(dc, S * 28 / 100, S * 28 / 100, S * 72 / 100 + 1, S * 72 / 100 + 1, S / 10, S / 10); BtnGlyph(dc, S, 1); }
        else { Ellipse(dc, S * 24 / 100, S * 24 / 100, S * 76 / 100 + 1, S * 76 / 100 + 1); BtnGlyph(dc, S, 1); }
        SelectObject(dc, op); SelectObject(dc, ob); DeleteObject(pw); DeleteObject(red);
        EndPaint(h, &ps); return 0;
    }
    case WM_LBUTTONDOWN: { GetCursorPos(&dn); RECT r; GetWindowRect(h, &r); wp.x = r.left; wp.y = r.top; moved = FALSE; SetCapture(h); return 0; }
    case WM_MOUSEMOVE:
        if (GetCapture() == h) {
            POINT p; GetCursorPos(&p);
            if (!moved && (p.x - dn.x) * (p.x - dn.x) + (p.y - dn.y) * (p.y - dn.y) > 36) moved = TRUE;
            if (moved) SetWindowPos(h, NULL, wp.x + p.x - dn.x, wp.y + p.y - dn.y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        }
        return 0;
    case WM_LBUTTONUP:
        if (GetCapture() == h) {
            ReleaseCapture();
            if (moved) SavePos(); else if (rec) { BOOL c = (w & MK_CONTROL) != 0; if (paused ? c : !c) Stop(0); else Pause(); }
            else Start();
        }
        return 0;
    case WM_RBUTTONUP: PopupMenu(h); return 0;                                        // правый клик - меню настроек
    case WM_MBUTTONUP: DestroyWindow(h); return 0;                                    // средний клик - закрыть (стоп и выход)
    case WM_DESTROY: Stop(0); SavePos(); hw = NULL; return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
static void Open(void) {
    POINT pt; GetCursorPos(&pt);
    MONITORINFO mi; mi.cbSize = sizeof mi; GetMonitorInfoW(MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST), &mi);
    int S = MulDiv(48, GetDpiForSystem(), 96), x = mi.rcMonitor.right - S - S / 2, y = mi.rcMonitor.top + S * 2;
    POINT sp = {g_mPos[0], g_mPos[1]};
    if (g_mPos[0] != -99999 && MonitorFromPoint(sp, MONITOR_DEFAULTTONULL)) { x = g_mPos[0]; y = g_mPos[1]; }
    WNDCLASSW wc; memset(&wc, 0, sizeof wc);
    if (!GetClassInfoW(g_inst, L"DKMac", &wc)) { wc.lpfnWndProc = Proc; wc.hInstance = g_inst; wc.lpszClassName = L"DKMac"; wc.hCursor = LoadCursorW(NULL, IDC_HAND); RegisterClassW(&wc); }
    hw = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"DKMac", L"", WS_POPUP, x, y, S, S, NULL, NULL, g_inst, NULL);
    if (!hw) return;
    SetWindowRgn(hw, CreateEllipticRgn(0, 0, S + 1, S + 1), TRUE);
    SetWindowDisplayAffinity(hw, 0x11);
    ShowWindow(hw, SW_SHOWNOACTIVATE);
}
}   // namespace MacroNs
static void MacroToggle(DWORD mods) {                                                 // хоткей: идёт воспроизведение - стоп; иначе кнопка -> запись -> сохранение
    using namespace MacroNs;
    if (PlayStop()) return;
    if (rec) { Stop(mods); return; }
    if (hw) { Start(); return; }
    Open();
    if (g_cmdGo && hw) Start();
}
static void RecOpen(void) { RecNs::Open(); }
static void RecAudioOpen(void) { RecNs::OpenAudio(); }
static void RecShowSync(void) { RecNs::ShowSync(); }
static void RecScene(int n) { RecNs::SceneRun(n); }
static void RecSceneBtn(int b) { RecNs::SceneBtn(b); }
static BOOL RecBusy(void) { return RecNs::recording; }
static void RecMark(void) { RecNs::Mark(); }

/* ---------- голосовой набор: микрофон -> WAV 16 кГц -> whisper.cpp (whisper\whisper-cli.exe + модель) -> текст в место курсора ---------- */
namespace VoiceNs {
#include "whisper_fetch.inc"                                                           // kEx4: скрипт whisper\fetch.py - скачивает движок и модели (exe сам в сеть не ходит)
static wchar_t lang[8];
static volatile LONG stopF;
static void Dir(wchar_t *p) { lstrcpynW(p, g_dir, MAX_PATH); Cat(p, MAX_PATH, L"whisper\\"); }
static BOOL FindCli(wchar_t *out) {
    static const wchar_t *s[2] = {L"whisper-cli.exe", L"Release\\whisper-cli.exe"};
    for (int i = 0; i < 2; i++) { Dir(out); Cat(out, MAX_PATH, s[i]); if (GetFileAttributesW(out) != INVALID_FILE_ATTRIBUTES) return TRUE; }
    return FALSE;
}
static void ModelPath(wchar_t *p, const wchar_t *m) { Dir(p); Cat(p, MAX_PATH, L"ggml-"); Cat(p, MAX_PATH, m); Cat(p, MAX_PATH, L".bin"); }
static BOOL HaveModel(const wchar_t *m) { wchar_t a[MAX_PATH]; ModelPath(a, m); return GetFileAttributesW(a) != INVALID_FILE_ATTRIBUTES; }
static BOOL Ready(void) { wchar_t a[MAX_PATH]; return FindCli(a) && HaveModel(g_vcModel) && (!g_vcCmdModel[0] || HaveModel(g_vcCmdModel)); }
static void Say(const wchar_t *t) { PostMessageW(g_hwnd, WM_APP_MACRO, 0, (LPARAM)Dup(t)); }
// Скрытый запуск и ожидание. out != NULL - stdout в этот файл-трубу (читает вызывающий); poll - файл, размер которого показываем как ход загрузки.
static DWORD RunWait(wchar_t *cmd, const wchar_t *dir, DWORD timeout, const wchar_t *poll, ULONGLONG total) {
    STARTUPINFOW si; PROCESS_INFORMATION pi; memset(&si, 0, sizeof si); si.cb = sizeof si;
    if (!CreateProcessW(NULL, cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, dir, &si, &pi)) return (DWORD)-1;
    CloseHandle(pi.hThread);
    DWORD t0 = GetTickCount(), lastSay = t0, code = (DWORD)-1;
    for (;;) {
        DWORD w = WaitForSingleObject(pi.hProcess, 1000);
        if (w == WAIT_OBJECT_0) { GetExitCodeProcess(pi.hProcess, &code); break; }
        if (GetTickCount() - t0 > timeout) { TerminateProcess(pi.hProcess, 1); break; }
        if (poll && GetTickCount() - lastSay >= 8000) {
            lastSay = GetTickCount();
            WIN32_FILE_ATTRIBUTE_DATA fa; ULONGLONG sz = 0; if (GetFileAttributesExW(poll, GetFileExInfoStandard, &fa)) sz = ((ULONGLONG)fa.nFileSizeHigh << 32) | fa.nFileSizeLow;
            wchar_t v[40], m[120]; if (total) wsprintfW(v, L"%d%%", (int)(sz * 100 / total)); else wsprintfW(v, Tr(L_VOICE_DLMB), (int)(sz >> 20));
            wsprintfW(m, Tr(L_VOICE_DLPROG), v); Say(m);
        }
    }
    CloseHandle(pi.hProcess); return code;
}
static BOOL GetModel(const wchar_t *m, const wchar_t *dir) {
    wchar_t mp[MAX_PATH], part[MAX_PATH], cmd[1400];
    if (HaveModel(m)) return TRUE;
    ModelPath(mp, m); lstrcpyW(part, mp); Cat(part, MAX_PATH, L".part"); DeleteFileW(part);
    wsprintfW(cmd, L"\"%s\" \"%swhisper\\fetch.py\" model \"%s\" \"%s\"", g_python, g_dir, m, part);
    BOOL ok = RunWait(cmd, dir, 4 * 3600 * 1000, part, lstrcmpiW(m, L"small") ? 0 : 487601967ULL) == 0 && MoveFileExW(part, mp, MOVEFILE_REPLACE_EXISTING);
    if (!ok) DeleteFileW(part);
    return ok;
}
static DWORD WINAPI DlThread(LPVOID) {
    wchar_t d[MAX_PATH], dd[MAX_PATH], cli[MAX_PATH], cmd[1400];
    Dir(d); CreateDirectoryW(d, NULL); lstrcpyW(dd, d); dd[lstrlenW(dd) - 1] = 0;           // без хвостового \ (иначе \" в командной строке)
    { wchar_t fp[MAX_PATH]; lstrcpyW(fp, d); Cat(fp, MAX_PATH, L"fetch.py"); WriteText(fp, kEx4); }
    BOOL ok = TRUE;
    if (!FindCli(cli)) {
        Say(Tr(L_VOICE_DLENG));
        wsprintfW(cmd, L"\"%s\" \"%sfetch.py\" engine \"%s\"", g_python, d, dd);
        ok = RunWait(cmd, d, 900000, NULL, 0) == 0 && FindCli(cli);
    }
    if (ok) ok = GetModel(g_vcModel, d);
    if (ok && g_vcCmdModel[0]) ok = GetModel(g_vcCmdModel, d);
    InterlockedExchange(&g_voiceSt, 0);
    Say(ok ? Tr(L_VOICE_READY) : Tr(L_VOICE_DLERR));
    return 0;
}
static BOOL WriteWav(const wchar_t *path, const short *pcm, SIZE_T n) {
    BYTE h[44] = {'R','I','F','F',0,0,0,0,'W','A','V','E','f','m','t',' ',16,0,0,0,1,0,1,0,0x80,0x3E,0,0,0x00,0x7D,0,0,2,0,16,0,'d','a','t','a',0,0,0,0};
    DWORD dl = (DWORD)(n * 2); *(DWORD *)(h + 4) = 36 + dl; *(DWORD *)(h + 40) = dl;
    HANDLE f = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL); if (f == INVALID_HANDLE_VALUE) return FALSE;
    DWORD w = 0; BOOL ok = WriteFile(f, h, 44, &w, NULL) && WriteFile(f, pcm, dl, &w, NULL); CloseHandle(f); return ok;
}
// ---- голосовые команды: словарь langs\<язык>.commands.ini, нечёткое сопоставление фразы ----
static const char kCmdRu[] = u8R"CMD(; DKeys: голосовые команды (хоткей voicecmd: сказать команду, запись закончится после паузы). Сказали фразу - выполнилось действие справа от =.
; Вариантов фразы у одного действия может быть несколько через |. Знак ! в начале - перед выполнением спросить подтверждение.
; Подстановки: {N} - число (цифрами или словами из [Numbers]), {U} - единица из [Units], {NAME} - название из меню запуска ([Launcher]), {TEXT} - всё, что сказано дальше (как есть), только в конце фразы.
; Действие - любая строка, как в хоткеях ini: audio, record, timer 3h, script 2, run notepad.exe ... ({N}, {U}, {NAME} в ней подставляются).
; Распознанная речь сравнивается с фразами нечётко (опечатки Whisper прощаются), лишние слова вокруг фразы допустимы.
; Другой язык: скопируйте файл в <язык>.commands.ini (язык - Language в [General]) и переведите слова. Файл сам не перезаписывается.
[Commands]
включи диктофон | запусти диктофон | диктофон = audio
запись экрана | включи запись экрана | запусти запись экрана | запись видео | включи запись видео = record
запись действий | включи запись действий | запиши действия = macro
покажи записи | открой записи = records
рисовалка | включи рисовалку | открой рисовалку = draw
пипетка | включи пипетку | определи цвет = picker
веб камера | вебкамера | покажи камеру | включи камеру = webcam
секундомер | включи секундомер | запусти секундомер = stopwatch
таймер на {N} {U} | включи таймер на {N} {U} | поставь таймер на {N} {U} | запусти таймер на {N} {U} = timer {N}{U}
стабильная громкость | включи стабильную громкость | выключи стабильную громкость = volume
дублирование звука | включи дублирование звука | выключи дублирование звука = duplicate
покажи буфер | открой буфер = buffer
покажи историю | открой историю = history
меню запуска | покажи запуск | открой запуск = launcher
покажи скрипты | открой скрипты | скрипты = scripts
выполни скрипт {N} | запусти скрипт {N} | скрипт {N} = script {N}
исправь раскладку | поправь раскладку = layout
поверх всех окон | закрепи окно = topmost
убери в трей | спрячь в трей = totray
запусти блокнот | открой блокнот | блокнот = run notepad.exe
запусти калькулятор | открой калькулятор | калькулятор = run calc.exe
запусти проводник | открой проводник = run explorer.exe
запусти {NAME} | открой {NAME} = run {NAME}
! выключи компьютер = run shutdown.exe /s /t 30
! перезагрузи компьютер = run shutdown.exe /r /t 30
отмени выключение = run shutdown.exe /a

[Units]
секунда | секунды | секунд | секунду = s
минута | минуты | минут | минуту = m
час | часа | часов = h

[Numbers]
ноль = 0
один | одна | одну = 1
два | две = 2
три = 3
четыре = 4
пять = 5
шесть = 6
семь = 7
восемь = 8
девять = 9
десять = 10
одиннадцать = 11
двенадцать = 12
тринадцать = 13
четырнадцать = 14
пятнадцать = 15
шестнадцать = 16
семнадцать = 17
восемнадцать = 18
девятнадцать = 19
двадцать = 20
тридцать = 30
сорок = 40
пятьдесят = 50
шестьдесят = 60
семьдесят = 70
восемьдесят = 80
девяносто = 90
сто = 100
двести = 200
триста = 300
четыреста = 400
пятьсот = 500
полтора | полторы = 1.5
)CMD";
// Фразы календаря: дописываются в конец русского файла, если в нём ещё нет ни одной команды calendar (правки пользователя не затрагиваются).
static const char kCmdCal[] = u8R"CMD(
; Календарь: {TEXT} - всё, что сказано дальше (фраза быстрого ввода: «завтра в 15 с Иваном», «через час позвонить»). Действие calendar - в шаблоне DKeys.ini
[Commands]
добавь встречу {TEXT} | добавь событие {TEXT} | создай встречу {TEXT} | запиши в календарь {TEXT} | добавь в календарь {TEXT} = calendar add {TEXT}
напомни мне {TEXT} | напомни {TEXT} = calendar remind {TEXT}
что у меня сегодня | что сегодня в календаре | события на сегодня = calendar agenda today
что у меня завтра | что завтра в календаре | события на завтра = calendar agenda tomorrow
что у меня на неделе | что на этой неделе | события на неделю = calendar agenda week
следующее событие | какое следующее событие | что дальше в календаре = calendar next
открой календарь | покажи календарь | календарь = calendar
синхронизируй календарь | обнови календарь | синхронизация календаря = calendar sync
)CMD";
struct CmdPat { int nw; wchar_t w[10][32]; char ty[10]; wchar_t *act; BOOL conf; };       // ty: 0 слово, 1 {N}, 2 {U}, 3 {NAME}, 4 {TEXT}
struct CmdWord { wchar_t w[32]; wchar_t code[16]; int val; };
static CmdPat *g_cmd; static int g_ncmd; static CmdWord *g_unit, *g_num; static int g_nunit, g_nnum;
static int Tok(const wchar_t *s, wchar_t (*t)[32], int max, int *off = NULL) {                                // слова: нижний регистр, ё=е, цифры с точкой (3,5 -> 3.5)
    int n = 0, l = 0; wchar_t cur[32];
    for (const wchar_t *p = s;; p++) {
        wchar_t c = *p;
        BOOL keep = c && (IsCharAlphaNumericW(c) || ((c == L'.' || c == L',') && l && cur[l - 1] >= L'0' && cur[l - 1] <= L'9' && p[1] >= L'0' && p[1] <= L'9'));
        if (keep) { if (l == 0 && off && n < max) off[n] = (int)(p - s); if (l < 31) { wchar_t lc = c; CharLowerBuffW(&lc, 1); if (lc == 0x451) lc = 0x435; if (lc == L',') lc = L'.'; cur[l++] = lc; } }
        else { if (l && n < max) { cur[l] = 0; lstrcpyW(t[n++], cur); } l = 0; }
        if (!c) break;
    }
    return n;
}
static int Lev(const wchar_t *a, const wchar_t *b) {
    int la = lstrlenW(a), lb = lstrlenW(b); if (la > 63 || lb > 63) return 99;
    int p[65], c[65]; for (int j = 0; j <= lb; j++) p[j] = j;
    for (int i = 1; i <= la; i++) {
        c[0] = i;
        for (int j = 1; j <= lb; j++) { int v = p[j - 1] + (a[i - 1] != b[j - 1]); if (p[j] + 1 < v) v = p[j] + 1; if (c[j - 1] + 1 < v) v = c[j - 1] + 1; c[j] = v; }
        memcpy(p, c, (lb + 1) * sizeof(int));
    }
    return p[lb];
}
static int Allow(int len) { return len <= 3 ? 0 : len <= 6 ? 1 : 2; }
static int DecTenths(const wchar_t *s) { int a = 0; while (*s >= L'0' && *s <= L'9') a = a * 10 + (*s++ - L'0'); int f = 0; if (*s == L'.' && s[1] >= L'0' && s[1] <= L'9') f = s[1] - L'0'; return a * 10 + f; }
static void CmdCb(const wchar_t *s, const wchar_t *k, const wchar_t *v) {
    BOOL isCmd = !lstrcmpiW(s, L"Commands"), isUnit = !lstrcmpiW(s, L"Units"), isNum = !lstrcmpiW(s, L"Numbers");
    if (!isCmd && !isUnit && !isNum) return;
    BOOL conf = FALSE; while (*k == L' ') k++; if (isCmd && *k == L'!') { conf = TRUE; k++; }
    BOOL first = TRUE; const wchar_t *q = k;
    while (*q) {
        const wchar_t *e = q; while (*e && *e != L'|') e++;
        wchar_t ph[160]; int l = (int)(e - q); if (l > 159) l = 159; memcpy(ph, q, l * sizeof(wchar_t)); ph[l] = 0;
        if (isCmd && g_ncmd < 200 && g_nunit >= 0) {
            CmdPat *c = &g_cmd[g_ncmd]; memset(c, 0, sizeof *c); c->conf = conf;
            wchar_t wd[10][32]; int nw = Tok(ph, wd, 10);                                    // слова фразы; {N}/{U}/{NAME} Tok разобьёт на букву - распознаем отдельно
            const wchar_t *r = ph;
            while (*r && c->nw < 10) {
                while (*r == L' ') r++; if (!*r) break;
                const wchar_t *w = r; while (*r && *r != L' ') r++;
                int wl = (int)(r - w);
                if (wl == 3 && CompareStringOrdinal(w, 3, L"{N}", 3, TRUE) == CSTR_EQUAL) c->ty[c->nw++] = 1;
                else if (wl == 3 && CompareStringOrdinal(w, 3, L"{U}", 3, TRUE) == CSTR_EQUAL) c->ty[c->nw++] = 2;
                else if (wl == 6 && CompareStringOrdinal(w, 6, L"{NAME}", 6, TRUE) == CSTR_EQUAL) c->ty[c->nw++] = 3;
                else if (wl == 6 && CompareStringOrdinal(w, 6, L"{TEXT}", 6, TRUE) == CSTR_EQUAL) c->ty[c->nw++] = 4;
                else { wchar_t one[40]; int ol = wl > 38 ? 38 : wl; memcpy(one, w, ol * sizeof(wchar_t)); one[ol] = 0; wchar_t tt[3][32]; int nt = Tok(one, tt, 3); for (int z = 0; z < nt && c->nw < 10; z++) { lstrcpyW(c->w[c->nw], tt[z]); c->ty[c->nw++] = 0; } }
            }
            (void)nw; (void)wd;
            if (c->nw) {
                c->act = Dup(v); g_ncmd++;
                if (first) { int pl = lstrlenW(g_cmdPrompt); for (int z = 0; z < c->nw && pl < 330; z++) if (!c->ty[z]) { if (pl) g_cmdPrompt[pl++] = L' '; int zl = lstrlenW(c->w[z]); if (pl + zl > 340) break; memcpy(g_cmdPrompt + pl, c->w[z], zl * sizeof(wchar_t)); pl += zl; } if (pl < 350) { g_cmdPrompt[pl++] = L'.'; } g_cmdPrompt[pl] = 0; }
            }
        } else if (isUnit && g_nunit < 40) {
            wchar_t tt[2][32]; if (Tok(ph, tt, 2) >= 1) { CmdWord *w = &g_unit[g_nunit++]; lstrcpyW(w->w, tt[0]); lstrcpynW(w->code, v, 16); }
        } else if (isNum && g_nnum < 100) {
            wchar_t tt[2][32]; if (Tok(ph, tt, 2) >= 1) { CmdWord *w = &g_num[g_nnum++]; lstrcpyW(w->w, tt[0]); w->val = DecTenths(v); }
        }
        first = FALSE; q = *e ? e + 1 : e;
    }
}
static void CmdLoad(void) {
    if (!g_cmdDirty) return;
    g_cmdDirty = FALSE;
    if (!g_cmd) { g_cmd = (CmdPat *)Alloc(200 * sizeof(CmdPat)); g_unit = (CmdWord *)Alloc(40 * sizeof(CmdWord)); g_num = (CmdWord *)Alloc(100 * sizeof(CmdWord)); }
    for (int i = 0; i < g_ncmd; i++) Free(g_cmd[i].act);
    g_ncmd = g_nunit = g_nnum = 0; g_cmdPrompt[0] = 0;
    wchar_t dir[MAX_PATH], path[MAX_PATH];
    lstrcpynW(dir, g_dir, MAX_PATH); Cat(dir, MAX_PATH, L"langs\\");
    lstrcpynW(path, dir, MAX_PATH); Cat(path, MAX_PATH, g_lang); Cat(path, MAX_PATH, L".commands.ini");
    DWORD sz = 0; BYTE *raw = ReadAll(path, &sz);
    if (!raw) { CreateDirectoryW(dir, NULL); WriteAtomic(path, kCmdRu, (DWORD)(sizeof kCmdRu - 1)); raw = ReadAll(path, &sz); }
    if (!raw) return;
    if (!lstrcmpiW(g_lang, L"ru")) {                                                           // старый файл без календаря: дописать блок, остальное не трогаем
        BOOL has = FALSE; for (DWORD i = 0; i + 9 <= sz && !has; i++) { static const char k[] = "calendar "; DWORD j = 0; while (j < 9 && raw[i + j] == (BYTE)k[j]) j++; has = j == 9; }
        if (!has) {
            DWORD add = (DWORD)(sizeof kCmdCal - 1); BYTE *nb = (BYTE *)Alloc(sz + add + 2); memcpy(nb, raw, sz); DWORD o = sz; if (o && nb[o - 1] != '\n') nb[o++] = '\n';
            memcpy(nb + o, kCmdCal, add); o += add; WriteAtomic(path, nb, o); Free(raw); raw = nb; sz = o;
        }
    }
    wchar_t *t = FromUtf8((char *)raw, sz); Free(raw);
    IniParse(t, CmdCb); Free(t);
}
static int NumAt(wchar_t (*t)[32], int nt, int p, int *tenths) {                                // число с позиции p: цифрами или словами (слова складываются: двадцать пять = 25)
    int cnt = 0, sum = 0;
    while (p + cnt < nt) {
        const wchar_t *w = t[p + cnt]; int v = -1;
        if (w[0] >= L'0' && w[0] <= L'9') { if (cnt) break; sum = DecTenths(w); cnt = 1; break; }
        for (int i = 0; i < g_nnum; i++) if (Lev(w, g_num[i].w) <= (lstrlenW(g_num[i].w) >= 6 ? 1 : 0)) { v = g_num[i].val; break; }
        if (v < 0) break;
        sum += v; cnt++;
    }
    *tenths = sum; return cnt;
}
struct Res { int cost, pat, nameIdx, tenths, textTok; const wchar_t *tail; wchar_t ucode[16]; };
static BOOL MatchPat(const CmdPat *c, wchar_t (*t)[32], int nt, int start, Res *r) {
    int pos = start, cost = start * 2; r->nameIdx = -1; r->tenths = 0; r->ucode[0] = 0; r->textTok = -1; r->tail = NULL;
    for (int i = 0; i < c->nw; i++) {
        if (pos >= nt) return FALSE;
        if (c->ty[i] == 0) { int dd = Lev(t[pos], c->w[i]); if (dd > Allow(lstrlenW(c->w[i]))) return FALSE; cost += dd * 2; pos++; }
        else if (c->ty[i] == 1) { int k = NumAt(t, nt, pos, &r->tenths); if (!k) return FALSE; pos += k; }
        else if (c->ty[i] == 2) {
            int f = -1; for (int j = 0; j < g_nunit; j++) if (Lev(t[pos], g_unit[j].w) <= Allow(lstrlenW(g_unit[j].w))) { f = j; break; }
            if (f < 0) return FALSE;
            lstrcpyW(r->ucode, g_unit[f].code); pos++;
        } else if (c->ty[i] == 4) { r->textTok = pos; pos = nt; }                          // {TEXT}: остаток фразы как есть (хотя бы одно слово)
        else {                                                                                // {NAME}: остаток фразы сравниваем с названиями из [Launcher]
            wchar_t rest[64]; int o = 0; rest[0] = 0;
            for (int k = pos; k < nt; k++) { int l = lstrlenW(t[k]); if (o + l + 1 > 63) break; if (o) rest[o++] = L' '; memcpy(rest + o, t[k], l * sizeof(wchar_t)); o += l; }
            rest[o] = 0;
            int bi = -1, bd = 99;
            for (int n = 0; n < g_nlaunch; n++) {
                wchar_t tn[8][32], nm[64]; int ntn = Tok(g_launch[n].k, tn, 8), no = 0; nm[0] = 0;
                for (int k = 0; k < ntn; k++) { int l = lstrlenW(tn[k]); if (no + l + 1 > 63) break; if (no) nm[no++] = L' '; memcpy(nm + no, tn[k], l * sizeof(wchar_t)); no += l; }
                nm[no] = 0; if (!no) continue;
                int dd = Lev(rest, nm); if (dd <= no / 4 + 1 && dd < bd) { bd = dd; bi = n; }
            }
            if (bi < 0) return FALSE;
            r->nameIdx = bi; cost += bd * 2; pos = nt;
        }
    }
    int extra = nt - pos; cost += extra * 2;
    if (start + extra > 2) return FALSE;
    r->cost = cost; return TRUE;
}
static void Subst(const wchar_t *act, const Res *r, wchar_t *out, int cap) {
    int o = 0;
    for (const wchar_t *p = act; *p && o < cap - 40;) {
        if (CompareStringOrdinal(p, 3, L"{N}", 3, TRUE) == CSTR_EQUAL) { o += wsprintfW(out + o, r->tenths % 10 ? L"%d.%d" : L"%d", r->tenths / 10, r->tenths % 10); p += 3; }
        else if (CompareStringOrdinal(p, 3, L"{U}", 3, TRUE) == CSTR_EQUAL) { lstrcpyW(out + o, r->ucode); o += lstrlenW(r->ucode); p += 3; }
        else if (CompareStringOrdinal(p, 6, L"{TEXT}", 6, TRUE) == CSTR_EQUAL) {
            for (const wchar_t *q = r->tail; q && *q && o < cap - 2; q++) out[o++] = *q;
            while (o > 0 && (out[o - 1] == L' ' || out[o - 1] == L'.' || out[o - 1] == L'!' || out[o - 1] == L'?' || out[o - 1] == L',')) o--;   // точка и пробелы в конце распознанной речи не нужны
            p += 6;
        } else if (CompareStringOrdinal(p, 6, L"{NAME}", 6, TRUE) == CSTR_EQUAL) {
            if (r->nameIdx >= 0) { UINT lm, lk; const wchar_t *lc = LauncherSplit(g_launch[r->nameIdx].v, &lm, &lk); int l = lstrlenW(lc); if (o + l < cap - 4) { memcpy(out + o, lc, l * sizeof(wchar_t)); o += l; } }
            p += 6;
        } else out[o++] = *p++;
    }
    out[o] = 0;
}
static void VLog(const char *msg, const char *txt, int tl);
static void RunCmdText(const wchar_t *text) {                                                // главный поток: сопоставить, подтвердить, выполнить
    CmdLoad();
    wchar_t (*t)[32] = (wchar_t (*)[32])Alloc(sizeof(wchar_t[32]) * 40); int offs[40], nt = Tok(text, t, 40, offs);
    Res best, second; best.cost = second.cost = 1000; best.pat = second.pat = -1;
    for (int pidx = 0; pidx < g_ncmd; pidx++) {
        Res r; r.cost = 1000;
        for (int st = 0; st < 3 && st < nt; st++) { Res x; if (MatchPat(&g_cmd[pidx], t, nt, st, &x) && x.cost < r.cost) r = x; }
        if (r.cost >= 1000) continue;
        r.pat = pidx;
        if (r.cost < best.cost) { second = best; best = r; }
        else if (r.cost < second.cost && lstrcmpW(g_cmd[pidx].act, g_cmd[best.pat].act)) second = r;
    }
    Free(t);
    wchar_t shown[110], m[260]; lstrcpynW(shown, text, 100);
    if (g_vcDebug) { char lm[160]; wsprintfA(lm, "cmd tokens=%d patterns=%d best=%d cost=%d second=%d:", nt, g_ncmd, best.pat, best.cost, second.cost); char u8[300]; int ul = WideCharToMultiByte(CP_UTF8, 0, shown, -1, u8, 299, NULL, NULL); VLog(lm, u8, ul > 0 ? ul - 1 : 0); }
    if (best.pat < 0 || best.cost > 5) { wsprintfW(m, Tr(L_VOICE_NOCMD), shown); Toast(m); return; }
    if (second.pat >= 0 && second.cost - best.cost < 2 && lstrcmpW(g_cmd[second.pat].act, g_cmd[best.pat].act)) { wsprintfW(m, Tr(L_VOICE_AMBIG), shown); Toast(m); return; }
    if (best.textTok >= 0) best.tail = text + offs[best.textTok];
    wchar_t act[600]; Subst(g_cmd[best.pat].act, &best, act, 600);
    wsprintfW(m, Tr(L_VOICE_CMD), shown); Toast(m);
    if (g_cmd[best.pat].conf) {
        wchar_t q[260]; wsprintfW(q, Tr(L_VOICE_CONFIRM), shown);
        if (MessageBoxW(NULL, q, Tr(L_TRAY_VOICE), MB_YESNO | MB_ICONQUESTION | MB_SETFOREGROUND | MB_TOPMOST) != IDYES) return;
    }
    g_noGrab = TRUE; g_cmdGo = TRUE; ExecSpec(act); g_cmdGo = FALSE; g_noGrab = FALSE;
}
// Запуск whisper-cli и сбор stdout (UTF-8). Возвращает буфер (Free) или NULL.
static char *Recognize(const wchar_t *wav, int *len, SIZE_T ns, BOOL cm) {
    wchar_t cli[MAX_PATH], mp[MAX_PATH], d[MAX_PATH], cmd[1200]; *len = 0;
    if (!FindCli(cli)) return NULL;
    ModelPath(mp, cm && g_vcCmdModel[0] ? g_vcCmdModel : g_vcModel); Dir(d);
    SYSTEM_INFO sy; GetSystemInfo(&sy); int th = g_vcThr > 0 ? g_vcThr : (int)sy.dwNumberOfProcessors / 2; if (th < 4) th = 4; if (th > 16) th = 16;
    int ac = (int)(ns / 320) + 300; wchar_t acs[24]; acs[0] = 0; if (ac < 1400) { if (ac < 500) ac = 500; wsprintfW(acs, L" -ac %d", ac); }   // энкодер Whisper считает 30 с; для короткой записи уменьшаем контекст (50 отсчётов на секунду) - в разы быстрее
    wchar_t pr[400]; pr[0] = 0; const wchar_t *ptxt = cm ? g_cmdPrompt : g_vcPrompt; if (*ptxt) wsprintfW(pr, L" --prompt \"%s\"", ptxt);
    wsprintfW(cmd, L"\"%s\" -m \"%s\" -f \"%s\" -l %s -nt -np -bs 1 -mc 0 -nf -t %d%s%s", cli, mp, wav, cm ? g_lang : lang, th, acs, pr);
    SECURITY_ATTRIBUTES sa; sa.nLength = sizeof sa; sa.lpSecurityDescriptor = NULL; sa.bInheritHandle = TRUE;
    HANDLE rd = NULL, wr = NULL; if (!CreatePipe(&rd, &wr, &sa, 0)) return NULL;
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
    HANDLE nul = CreateFileW(L"NUL", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, NULL);
    STARTUPINFOW si; PROCESS_INFORMATION pi; memset(&si, 0, sizeof si); si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES; si.hStdInput = nul; si.hStdOutput = wr; si.hStdError = nul;
    char *buf = NULL;
    if (CreateProcessW(NULL, cmd, NULL, NULL, TRUE, CREATE_NO_WINDOW | BELOW_NORMAL_PRIORITY_CLASS, NULL, d, &si, &pi)) {
        CloseHandle(wr); wr = NULL; CloseHandle(pi.hThread);
        buf = (char *)Alloc(1 << 20); int n = 0; DWORD t0 = GetTickCount();
        while (GetTickCount() - t0 < 300000) {                                              // до 5 минут
            DWORD av = 0;
            if (!PeekNamedPipe(rd, NULL, 0, NULL, &av, NULL)) break;
            if (av) { DWORD got = 0; if (!ReadFile(rd, buf + n, (DWORD)((1 << 20) - 1 - n < (int)av ? (1 << 20) - 1 - n : av), &got, NULL) || !got) break; n += got; if (n >= (1 << 20) - 1) break; }
            else Sleep(30);
        }
        if (WaitForSingleObject(pi.hProcess, 300) == WAIT_TIMEOUT) TerminateProcess(pi.hProcess, 1);
        CloseHandle(pi.hProcess); *len = n;
    }
    if (wr) CloseHandle(wr);
    if (nul != INVALID_HANDLE_VALUE) CloseHandle(nul);
    CloseHandle(rd); return buf;
}
static void VLog(const char *msg, const char *txt, int tl) {                                  // журнал отладки Debug=1: whisper\voice.log
    if (!g_vcDebug) return;
    wchar_t pth[MAX_PATH]; Dir(pth); Cat(pth, MAX_PATH, L"voice.log");
    char t[300]; wsprintfA(t, "%u %s ", GetTickCount(), msg);
    HANDLE f = CreateFileW(pth, FILE_APPEND_DATA, FILE_SHARE_READ, NULL, OPEN_ALWAYS, 0, NULL); if (f == INVALID_HANDLE_VALUE) return;
    DWORD w; WriteFile(f, t, lstrlenA(t), &w, NULL); if (txt && tl > 0) WriteFile(f, txt, tl, &w, NULL); WriteFile(f, "\r\n", 2, &w, NULL); CloseHandle(f);
}
struct Chunk { short *pcm; SIZE_T n; int kind; };                                          // kind: 0 обычный, 1 последний, 2 последний - микрофон не открылся
static Chunk q[16]; static int qh, qt; static CRITICAL_SECTION qcs; static BOOL qInit;
static BOOL Push(short *src, SIZE_T n, int kind) {
    short *c = NULL; if (n) { c = (short *)Alloc(n * 2); memcpy(c, src, n * 2); }
    for (int w = 0; w < 1200; w++) {
        EnterCriticalSection(&qcs);
        if (qt - qh < 16) { Chunk *k = &q[qt & 15]; k->pcm = c; k->n = n; k->kind = kind; qt++; LeaveCriticalSection(&qcs); return TRUE; }
        LeaveCriticalSection(&qcs); Sleep(100);
    }
    Free(c); return FALSE;
}
static BOOL Pop(Chunk *c) { BOOL ok = FALSE; EnterCriticalSection(&qcs); if (qh < qt) { *c = q[qh & 15]; qh++; ok = TRUE; } LeaveCriticalSection(&qcs); return ok; }
static int ISqrt(long long x) { if (x <= 0) return 0; long long r = x, y = (r + 1) / 2; while (y < r) { r = y; y = (r + x / r) / 2; } return (int)r; }
// Распознавание кусков по очереди; вставка текста - сразу (live) или в конце (end).
static DWORD WINAPI RecogThread(LPVOID) {
    char *acc = NULL; int an = 0; BOOL any = FALSE, fail = FALSE, err = FALSE, done = FALSE, first = TRUE; Chunk c;
    while (!done) {
        if (!Pop(&c)) { Sleep(40); continue; }
        done = c.kind != 0; if (c.kind == 2) err = TRUE;
        else if (c.n >= 8000) {                                                             // короче полсекунды - не речь
            BOOL cm = g_vcCmd != 0;
            int pk = 0; for (SIZE_T i = 0; i < c.n; i++) { int a = c.pcm[i] < 0 ? -c.pcm[i] : c.pcm[i]; if (a > pk) pk = a; }
            if (pk > 0 && pk < 12000) { int g = 24000 / pk; if (g > 8) g = 8; for (SIZE_T i = 0; i < c.n; i++) c.pcm[i] = (short)(c.pcm[i] * g); }   // тихий микрофон - подтягиваем
            wchar_t wav[MAX_PATH]; int len = 0; char *out = NULL; DWORD t0 = GetTickCount();
            if (g_vcDebug) { Dir(wav); Cat(wav, MAX_PATH, L"debug\\"); CreateDirectoryW(wav, NULL); wchar_t nm[40]; wsprintfW(nm, L"chunk_%u.wav", t0); Cat(wav, MAX_PATH, nm); }
            else { GetTempPathW(MAX_PATH, wav); Cat(wav, MAX_PATH, L"dkeys_voice.wav"); }
            { char m[80]; wsprintfA(m, "chunk samples=%d kind=%d", (int)c.n, c.kind); VLog(m, NULL, 0); }
            if (WriteWav(wav, c.pcm, c.n)) out = Recognize(wav, &len, c.n, cm);
            if (!g_vcDebug) DeleteFileW(wav);                                               // запись голоса на диске не оставляем
            { char m[80]; wsprintfA(m, "recognized ms=%d len=%d:", (int)(GetTickCount() - t0), len); VLog(m, out, len); }
            if (!out) fail = TRUE;
            else {
                for (int i = 0; i < len; i++) if (out[i] == '\r' || out[i] == '\n') out[i] = ' ';
                int s = 0; while (s < len && out[s] == ' ') s++;
                while (len > s && out[len - 1] == ' ') len--;
                if (len - s >= 2 && ((out[s] == '[' && out[len - 1] == ']') || (out[s] == '(' && out[len - 1] == ')'))) len = s;   // [BLANK_AUDIO] и т.п.
                if (len > s) {
                    any = TRUE;
                    if (g_vcLive && !cm) {
                        char *t = (char *)Alloc(len - s + 2); int o = 0; if (!first) t[o++] = ' '; memcpy(t + o, out + s, len - s); o += len - s;
                        PostMessageW(g_hwnd, WM_APP_DPY, 0, (LPARAM)FromUtf8(t, o)); Free(t);
                    } else {
                        acc = (char *)Realloc(acc, an + len - s + 2); if (an) acc[an++] = ' '; memcpy(acc + an, out + s, len - s); an += len - s;
                    }
                    first = FALSE;
                }
                Free(out);
            }
        }
        Free(c.pcm);
    }
    if (acc && an) { if (g_vcCmd) InterlockedExchange(&g_voiceSt, 0); PostMessageW(g_hwnd, g_vcCmd ? WM_APP_VCMD : WM_APP_DPY, 0, (LPARAM)FromUtf8(acc, an)); }   // команде нужно свободное состояние (запись видео не стартует при занятом голосе)
    Free(acc);
    if (err) Say(Tr(L_REC_FAIL)); else if (fail && !any) Say(Tr(L_VOICE_ERR)); else if (!any) Say(Tr(L_VOICE_EMPTY));
    InterlockedExchange(&g_voiceSt, 0);
    return 0;
}
// Запись с микрофона 16 кГц моно. В режиме stream речь режется на куски по паузам (громкость блоками по 100 мс).
static DWORD WINAPI VoiceThread(LPVOID) {
    CoInitializeEx(NULL, COINIT_MULTITHREADED);
    const SIZE_T cap = g_vcStream ? (SIZE_T)g_vcMaxChunk * 16000 + 3200 : 16000 * 300;      // без stream - не больше 5 минут
    short *pcm = (short *)Alloc(cap * 2); SIZE_T n = 0; BOOL mic = RecNs::AudioInit(TRUE);
    if (mic) {
        RecNs::aclient->Start(); int acc = 0, cnt = 0, blk = 0, floorv = 1 << 30, silentMs = 0; long long bsum = 0; BOOL speech = FALSE;
        int bc = 0, idle = 0;
        auto feed = [&](short v) {                                                          // один отсчёт 16 кГц
            if (n < cap) pcm[n++] = v;
            bsum += (long long)v * v;
            if (++blk < 1600) return;
            int rms = ISqrt(bsum / 1600); blk = 0; bsum = 0;
            if (!g_vcStream && !g_vcCmd) return;
            if (rms < floorv) floorv = rms;
            int thr = floorv * 3; if (thr < g_vcSil) thr = g_vcSil; if (thr > 3000) thr = 3000;
            if (rms >= thr) { speech = TRUE; silentMs = 0; } else silentMs += 100;
            if (g_vcDebug && ++bc % 5 == 0) { char m[120]; wsprintfA(m, "rms=%d thr=%d floor=%d speech=%d silent=%d n=%d", rms, thr, floorv, speech, silentMs, (int)n); VLog(m, NULL, 0); }
            if (g_vcCmd) {                                                                  // команда: конец после первой паузы после речи; тишина 8 с - отмена
                if ((speech ? silentMs >= 700 : (idle += 100) >= 8000) || n + 1700 >= cap) { InterlockedExchange(&stopF, 1); InterlockedExchange(&g_voiceSt, 2); }
                else if (!speech && n > 4800) { memmove(pcm, pcm + n - 4800, 9600); n = 4800; }
                return;
            }
            if (!speech && n > 4800) { memmove(pcm, pcm + n - 4800, 9600); n = 4800; }          // начало без речи: оставляем 0,3 с
            else if (speech && ((silentMs >= g_vcPause && n >= 24000) || n + 1700 >= cap)) {   // пауза или слишком длинный кусок: отправляем
                SIZE_T e = n; if (silentMs > 300) e -= (SIZE_T)(silentMs - 300) * 16; if (e > n) e = n;
                { char m[80]; wsprintfA(m, "cut e=%d silent=%d", (int)e, silentMs); VLog(m, NULL, 0); }
                Push(pcm, e, 0); n = 0; speech = FALSE; silentMs = 0;
            }
        };
        while (!stopF) {
            Sleep(20); UINT32 pk = 0;
            while (SUCCEEDED(RecNs::aclip->GetNextPacketSize(&pk)) && pk) {
                BYTE *b = NULL; UINT32 fr = 0; DWORD fl = 0;
                if (FAILED(RecNs::aclip->GetBuffer(&b, &fr, &fl, NULL, NULL))) break;
                const short *s = (const short *)b; BOOL sil = (fl & AUDCLNT_BUFFERFLAGS_SILENT) != 0;
                for (UINT32 i = 0; i < fr; i++) {
                    acc += sil ? 0 : (s[2 * i] + s[2 * i + 1]) / 2;
                    if (++cnt < 3) continue;
                    feed((short)(acc / 3)); acc = 0; cnt = 0;                               // 48 кГц стерео -> 16 кГц моно
                }
                RecNs::aclip->ReleaseBuffer(fr);
            }
        }
        RecNs::aclient->Stop();
        if (RecNs::aclip) { RecNs::aclip->Release(); RecNs::aclip = NULL; } if (RecNs::aclient) { RecNs::aclient->Release(); RecNs::aclient = NULL; }
        Push(pcm, ((g_vcStream || g_vcCmd) && !speech) ? 0 : n, 1);                                      // остаток и сигнал «конец»
    } else {
        if (RecNs::aclip) { RecNs::aclip->Release(); RecNs::aclip = NULL; } if (RecNs::aclient) { RecNs::aclient->Release(); RecNs::aclient = NULL; }
        Push(NULL, 0, 2);
    }
    Free(pcm); CoUninitialize(); return 0;
}
static void Toggle(BOOL cmd) {
    if (g_voiceSt == 1) { InterlockedExchange(&stopF, 1); InterlockedExchange(&g_voiceSt, 2); Toast(Tr(L_VOICE_WORK)); return; }
    if (g_voiceSt || RecNs::recording || RecNs::aclient) { Toast(Tr(L_VOICE_BUSY)); return; }
    if (!Ready()) {
        wchar_t t[600]; wsprintfW(t, Tr(L_VOICE_ASK), g_vcModel);
        if (MessageBoxW(NULL, t, Tr(L_TRAY_VOICE), MB_YESNO | MB_ICONQUESTION | MB_SETFOREGROUND | MB_TOPMOST) != IDYES) return;
        InterlockedExchange(&g_voiceSt, 3);
        HANDLE h = CreateThread(NULL, 0, DlThread, NULL, 0, NULL);
        if (h) CloseHandle(h); else InterlockedExchange(&g_voiceSt, 0);
        return;
    }
    if (g_vcLang[0] && lstrcmpiW(g_vcLang, L"layout")) lstrcpynW(lang, g_vcLang, 8);          // язык: из ini, иначе по раскладке окна с курсором
    else {
        HWND f = GetForegroundWindow(); HKL k = GetKeyboardLayout(f ? GetWindowThreadProcessId(f, NULL) : 0);
        if (!GetLocaleInfoW(LOWORD((UINT_PTR)k), LOCALE_SISO639LANGNAME, lang, 8) || !lang[0]) lstrcpyW(lang, L"auto");
    }
    InterlockedExchange(&stopF, 0); InterlockedExchange(&g_voiceSt, 1); InterlockedExchange(&g_vcCmd, cmd);
    if (cmd) CmdLoad();
    if (!qInit) { InitializeCriticalSection(&qcs); qInit = TRUE; }
    qh = qt = 0;
    HANDLE hr = CreateThread(NULL, 0, RecogThread, NULL, 0, NULL), h = hr ? CreateThread(NULL, 0, VoiceThread, NULL, 0, NULL) : NULL;
    if (!h) { if (hr) { Push(NULL, 0, 1); CloseHandle(hr); } else InterlockedExchange(&g_voiceSt, 0); Toast(Tr(L_VOICE_ERR)); return; }
    CloseHandle(h); CloseHandle(hr); Toast(Tr(cmd ? L_VOICE_CMDREC : L_VOICE_REC));
}
}   // namespace VoiceNs
static void VoiceToggle(void) { VoiceNs::Toggle(FALSE); }
static void VoiceCmdToggle(void) { VoiceNs::Toggle(TRUE); }
static void VoiceCmd(const wchar_t *t) { VoiceNs::RunCmdText(t); }
static void VoiceCmdInit(void) { VoiceNs::CmdLoad(); }

/* ---------- стабильная громкость: пик звука выше порога - громкость системы снижается, потом медленно возвращается ---------- */
namespace VolNs {
static HANDLE th; static volatile LONG stopF; static volatile float lvl;      // lvl - пик сигнала до регулятора громкости, 0..1
static HWND hw; static HFONT fnt; static int dpi = 96, drag;
static wchar_t devs[16][80]; static int ndev;

static IMMDevice *Pick(IMMDeviceEnumerator *en) {                              // выбранное по имени устройство вывода, иначе по умолчанию
    IMMDevice *dev = NULL;
    if (g_vDev[0]) {
        IMMDeviceCollection *col = NULL; UINT n = 0;
        if (SUCCEEDED(en->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &col))) {
            col->GetCount(&n);
            for (UINT i = 0; i < n && !dev; i++) {
                IMMDevice *d = NULL; IPropertyStore *ps = NULL; PROPVARIANT pv; PropVariantInit(&pv);
                if (SUCCEEDED(col->Item(i, &d)) && SUCCEEDED(d->OpenPropertyStore(STGM_READ, &ps)) && SUCCEEDED(ps->GetValue(RecNs::kFriendly, &pv)) && pv.vt == VT_LPWSTR && !lstrcmpW(pv.pwszVal, g_vDev)) { dev = d; d = NULL; }
                PropVariantClear(&pv); if (ps) ps->Release(); if (d) d->Release();
            }
            col->Release();
        }
    }
    if (!dev) en->GetDefaultAudioEndpoint(eRender, eConsole, &dev);
    return dev;
}
static float CurVol(void) {
    float v = 0.5f; IMMDeviceEnumerator *en = NULL;
    if (SUCCEEDED(CoCreateInstance(CLSID_MMDeviceEnumerator, NULL, CLSCTX_ALL, IID_IMMDeviceEnumerator, (void **)&en))) {
        IMMDevice *d = Pick(en); IAudioEndpointVolume *ev = NULL;
        if (d && SUCCEEDED(d->Activate(IID_IAudioEndpointVolume, CLSCTX_ALL, NULL, (void **)&ev))) { ev->GetMasterVolumeLevelScalar(&v); ev->Release(); }
        if (d) d->Release();
        en->Release();
    }
    return v;
}
static void SaveInt(const wchar_t *k, int v) { wchar_t t[16]; wsprintfW(t, L"%d", v); IniSet(L"Volume", k, t); }
static DWORD WINAPI Worker(LPVOID) {
    CoInitializeEx(NULL, COINIT_MULTITHREADED);
    IMMDeviceEnumerator *en = NULL; IAudioMeterInformation *mt = NULL; IAudioEndpointVolume *ev = NULL;
    wchar_t id[256] = L"", dn[80] = L""; DWORD last = 0; float hold = 0, V = -1; BOOL owned = FALSE;
    CoCreateInstance(CLSID_MMDeviceEnumerator, NULL, CLSCTX_ALL, IID_IMMDeviceEnumerator, (void **)&en);
    timeBeginPeriod(1);
    while (en && !stopF) {
        DWORD now = GetTickCount();
        if (!mt || now - last > 1000 || lstrcmpW(dn, g_vDev)) {                // раз в секунду: устройство по умолчанию могло смениться
            last = now; lstrcpynW(dn, g_vDev, 80);
            IMMDevice *d = Pick(en); LPWSTR nid = NULL;
            if (d && SUCCEEDED(d->GetId(&nid)) && nid) {
                if (!mt || lstrcmpW(id, nid)) {
                    if (mt) { mt->Release(); mt = NULL; } if (ev) { ev->Release(); ev = NULL; }
                    d->Activate(IID_IAudioMeterInformation, CLSCTX_ALL, NULL, (void **)&mt);
                    d->Activate(IID_IAudioEndpointVolume, CLSCTX_ALL, NULL, (void **)&ev);
                    lstrcpynW(id, nid, 256); V = -1; hold = 0; owned = FALSE;
                }
                CoTaskMemFree(nid);
            }
            if (d) d->Release();
        }
        if (mt && ev) {
            float S = 0, cur = 0; mt->GetPeakValue(&S); ev->GetMasterVolumeLevelScalar(&cur); lvl = S;     // счётчик меряет сигнал до мастер-громкости
            float C = g_vCeil / 100.f;
            if (g_vOn && C > 0.f) {
                float T = g_vLim / 100.f; if (T < 0.01f) T = 0.01f;
                hold = S > hold ? S : hold * 0.993f;                           // удержанный пик (спад ~2 с) - чтобы громкость не качалась
                float Cb = C;                                                  // совсем тихий звук - чуть выше максимума
                if (g_vBoost && hold * C < T * 0.25f) { Cb = C * (1.f + g_vBoost / 100.f); if (Cb > 1.f) Cb = 1.f; }
                float vf = S > T ? C * T / S : Cb, vh = hold > T ? C * T / hold : Cb;      // пик выше порога - громкость, при которой он звучит как пик на пороге
                if (vf > Cb) vf = Cb; if (vh > Cb) vh = Cb;
                if (V < 0) V = cur < Cb ? cur : Cb;
                if (vf < V) V = vf;                                            // атака - сразу
                else if (vh > V) V += (vh - V) * 0.02f;                        // возврат - плавно
                if (V > Cb) V = Cb;
                owned = TRUE;
                if (V - cur > 0.004f || cur - V > 0.004f) ev->SetMasterVolumeLevelScalar(V, NULL);
            } else if (owned) {                                                // режим выключили - вернуть максимум
                owned = FALSE; V = -1; hold = 0;
                if (C > 0.f) ev->SetMasterVolumeLevelScalar(C, NULL);
            }
        }
        Sleep(15);
    }
    if (owned && ev && g_vCeil > 0) ev->SetMasterVolumeLevelScalar(g_vCeil / 100.f, NULL);
    timeEndPeriod(1);
    if (mt) mt->Release(); if (ev) ev->Release(); if (en) en->Release();
    CoUninitialize(); return 0;
}
static void Stop(void) { if (th) { stopF = 1; WaitForSingleObject(th, 3000); CloseHandle(th); th = NULL; } }
static void Sync(void) {                                                        // поток работает, пока режим включён или открыто окно
    BOOL need = g_vOn || hw;
    if (g_vOn && !g_vCeil) { g_vCeil = (int)(CurVol() * 100 + 0.5f); if (g_vCeil < 1) g_vCeil = 1; SaveInt(L"Ceiling", g_vCeil); }
    if (need && !th) { stopF = 0; th = CreateThread(NULL, 0, Worker, NULL, 0, NULL); }
    else if (!need) Stop();
}
static void Toggle(void) {
    g_vOn = !g_vOn; IniSet(L"Volume", L"Enabled", g_vOn ? L"1" : L"0");
    Sync(); Toast(g_vOn ? Tr(L_VOL_TOASTON) : Tr(L_VOL_TOASTOFF));
    if (hw) InvalidateRect(hw, NULL, FALSE);
}
/* --- окно: полоса текущего пика, на ней перетаскиваемая черта порога; ниже ползунок максимальной громкости и переключатель --- */
static int D(int v) { return MulDiv(v, dpi, 96); }
static RECT RBar(void) { RECT r = {D(14), D(34), D(346), D(62)}; return r; }
static RECT RCeil(void) { RECT r = {D(14), D(98), D(346), D(112)}; return r; }
static RECT RBoost(void) { RECT r = {D(14), D(148), D(346), D(162)}; return r; }
static RECT RDev(void) { RECT r = {D(14), D(176), D(346), D(200)}; return r; }
static RECT RChk(void) { RECT r = {D(14), D(212), D(346), D(234)}; return r; }
static int XVal(int x, RECT r) { int v = (x - r.left) * 100 / (r.right - r.left); return v < 1 ? 1 : v > 100 ? 100 : v; }
static void Fill(HDC dc, RECT r, COLORREF c) { HBRUSH b = CreateSolidBrush(c); FillRect(dc, &r, b); DeleteObject(b); }
static void Paint(HDC dc, int W, int H) {
    RECT all = {0, 0, W, H}; Fill(dc, all, RGB(32, 33, 36));
    SetBkMode(dc, TRANSPARENT); SetTextColor(dc, RGB(235, 235, 235)); HGDIOBJ of = SelectObject(dc, fnt);
    wchar_t t[96];
    wsprintfW(t, Tr(L_VOL_LIM), g_vLim); TextOutW(dc, D(14), D(10), t, lstrlenW(t));
    RECT b = RBar(); Fill(dc, b, RGB(58, 60, 64));
    float S = lvl; if (S > 1.f) S = 1.f; if (S < 0.f) S = 0.f;
    RECT f = b; f.right = b.left + (int)(S * (b.right - b.left)); Fill(dc, f, S * 100 > g_vLim ? RGB(255, 149, 0) : RGB(52, 199, 89));
    int tx = b.left + (b.right - b.left) * g_vLim / 100;
    RECT m = {tx - D(2), b.top - D(5), tx + D(2), b.bottom + D(5)}; Fill(dc, m, RGB(255, 59, 48));
    wsprintfW(t, Tr(L_VOL_CEIL), g_vCeil); TextOutW(dc, D(14), D(74), t, lstrlenW(t));
    RECT c = RCeil(); RECT ct = {c.left, c.top + D(4), c.right, c.bottom - D(4)}; Fill(dc, ct, RGB(58, 60, 64));
    int cx = c.left + (c.right - c.left) * g_vCeil / 100;
    RECT cf = ct; cf.right = cx; Fill(dc, cf, RGB(10, 132, 255));
    RECT ch = {cx - D(4), c.top, cx + D(4), c.bottom}; Fill(dc, ch, RGB(235, 235, 235));
    if (g_vBoost) wsprintfW(t, Tr(L_VOL_BOOSTN), g_vBoost); else lstrcpynW(t, Tr(L_VOL_BOOSTOFF), 48);
    wchar_t t2[160]; wsprintfW(t2, L"%s: %s", Tr(L_VOL_BOOST), t); TextOutW(dc, D(14), D(124), t2, lstrlenW(t2));
    RECT bo = RBoost(); RECT bt = {bo.left, bo.top + D(4), bo.right, bo.bottom - D(4)}; Fill(dc, bt, RGB(58, 60, 64));
    int bx = bo.left + (bo.right - bo.left) * g_vBoost / 50;
    RECT bf = bt; bf.right = bx; Fill(dc, bf, RGB(10, 132, 255));
    RECT bh = {bx - D(4), bo.top, bx + D(4), bo.bottom}; Fill(dc, bh, RGB(235, 235, 235));
    RECT dv = RDev(); Fill(dc, dv, RGB(58, 60, 64));
    wchar_t t3[200]; wsprintfW(t3, L"%s: %s  ▾", Tr(L_VOL_DEV), g_vDev[0] ? g_vDev : Tr(L_VOL_DEVDEF));
    RECT dt = {dv.left + D(8), dv.top, dv.right - D(8), dv.bottom}; DrawTextW(dc, t3, -1, &dt, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
    RECT k = RChk(); RECT kb = {k.left, k.top + D(3), k.left + D(16), k.top + D(19)}; Fill(dc, kb, RGB(90, 92, 96));
    if (g_vOn) { RECT ki = {kb.left + D(3), kb.top + D(3), kb.right - D(3), kb.bottom - D(3)}; Fill(dc, ki, RGB(52, 199, 89)); }
    wsprintfW(t, L"%s", Tr(L_VOL_CHK)); TextOutW(dc, k.left + D(26), k.top, t, lstrlenW(t));
    SelectObject(dc, of);
}
static void DevPick(HWND h, RECT r);
static void Drag(int x) {
    if (drag == 1) g_vLim = XVal(x, RBar()); else if (drag == 2) g_vCeil = XVal(x, RCeil());
    else if (drag == 3) { RECT b = RBoost(); int v = (x - b.left) * 50 / (b.right - b.left); v = (v + 2) / 5 * 5; g_vBoost = v < 0 ? 0 : v > 50 ? 50 : v; }
    InvalidateRect(hw, NULL, FALSE);
}
static LRESULT CALLBACK Proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_ERASEBKGND: return 1;
    case WM_TIMER: InvalidateRect(h, NULL, FALSE); return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); RECT r; GetClientRect(h, &r);
        HDC md = CreateCompatibleDC(dc); HBITMAP bm = CreateCompatibleBitmap(dc, r.right, r.bottom); HGDIOBJ ob = SelectObject(md, bm);
        Paint(md, r.right, r.bottom); BitBlt(dc, 0, 0, r.right, r.bottom, md, 0, 0, SRCCOPY);
        SelectObject(md, ob); DeleteObject(bm); DeleteDC(md); EndPaint(h, &ps); return 0;
    }
    case WM_LBUTTONDOWN: {
        int x = (short)LOWORD(l), y = (short)HIWORD(l); POINT p = {x, y}; RECT b = RBar(), c = RCeil(), bo = RBoost(), k = RChk(), dv = RDev();
        InflateRect(&b, 0, D(8)); InflateRect(&c, D(4), D(6)); InflateRect(&bo, D(4), D(6));
        if (PtInRect(&b, p)) drag = 1; else if (PtInRect(&c, p)) drag = 2; else if (PtInRect(&bo, p)) drag = 3;
        else if (PtInRect(&dv, p)) { DevPick(h, dv); return 0; }
        else if (PtInRect(&k, p)) { Toggle(); return 0; }
        if (drag) { SetCapture(h); Drag(x); }
        return 0;
    }
    case WM_MOUSEMOVE: if (drag && GetCapture() == h) Drag((short)LOWORD(l)); return 0;
    case WM_LBUTTONUP:
        if (drag) { ReleaseCapture(); if (drag == 1) SaveInt(L"Limit", g_vLim); else if (drag == 2) SaveInt(L"Ceiling", g_vCeil); else SaveInt(L"Boost", g_vBoost); drag = 0; }
        return 0;
    case WM_KEYDOWN: if (w == VK_ESCAPE) DestroyWindow(h); return 0;
    case WM_DESTROY: KillTimer(h, 1); hw = NULL; if (fnt) { DeleteObject(fnt); fnt = NULL; } Sync(); return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
static void Open(void) {
    if (hw) { SetForegroundWindow(hw); return; }
    if (!g_vCeil) { g_vCeil = (int)(CurVol() * 100 + 0.5f); if (g_vCeil < 1) g_vCeil = 1; SaveInt(L"Ceiling", g_vCeil); }
    dpi = GetDpiForSystem();
    RegClass(L"DKVol", Proc, 0);
    DWORD st = WS_CAPTION | WS_SYSMENU, ex = WS_EX_TOPMOST | WS_EX_TOOLWINDOW; RECT r = {0, 0, D(360), D(246)}; AdjustWindowRectEx(&r, st, FALSE, ex);
    POINT pt; GetCursorPos(&pt); MONITORINFO mi; mi.cbSize = sizeof mi; GetMonitorInfoW(MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST), &mi);
    int W = r.right - r.left, H = r.bottom - r.top, x = (mi.rcWork.left + mi.rcWork.right - W) / 2, y = (mi.rcWork.top + mi.rcWork.bottom - H) / 2;
    fnt = CreateFontW(-D(15), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    hw = CreateWindowExW(ex, L"DKVol", Tr(L_VOL_TITLE), st, x, y, W, H, NULL, NULL, g_inst, NULL);
    if (!hw) return;
    SetTimer(hw, 1, 33, NULL); Sync(); ShowWindow(hw, SW_SHOW); ForceFg(hw);
}
static void DevPick(HWND h, RECT r) {                                           // выбор устройства вывода: меню под строкой
    HMENU d = CreatePopupMenu();
    AppendMenuW(d, MF_STRING | (!g_vDev[0] ? MF_CHECKED : 0), 1, Tr(L_VOL_DEVDEF));
    ndev = 0;
    IMMDeviceEnumerator *en = NULL; IMMDeviceCollection *col = NULL; UINT n = 0;
    if (SUCCEEDED(CoCreateInstance(CLSID_MMDeviceEnumerator, NULL, CLSCTX_ALL, IID_IMMDeviceEnumerator, (void **)&en))) {
        if (SUCCEEDED(en->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &col))) {
            col->GetCount(&n);
            for (UINT i = 0; i < n && ndev < 16; i++) {
                IMMDevice *dv = NULL; IPropertyStore *ps = NULL; PROPVARIANT pv; PropVariantInit(&pv);
                if (SUCCEEDED(col->Item(i, &dv)) && SUCCEEDED(dv->OpenPropertyStore(STGM_READ, &ps)) && SUCCEEDED(ps->GetValue(RecNs::kFriendly, &pv)) && pv.vt == VT_LPWSTR) {
                    lstrcpynW(devs[ndev], pv.pwszVal, 80);
                    wchar_t e[170]; int o = 0; for (int j = 0; devs[ndev][j] && o < 160; j++) { if (devs[ndev][j] == L'&') e[o++] = L'&'; e[o++] = devs[ndev][j]; } e[o] = 0;
                    AppendMenuW(d, MF_STRING | (!lstrcmpW(g_vDev, devs[ndev]) ? MF_CHECKED : 0), 2 + ndev, e); ndev++;
                }
                PropVariantClear(&pv); if (ps) ps->Release(); if (dv) dv->Release();
            }
            col->Release();
        }
        en->Release();
    }
    POINT pt = {r.left, r.bottom}; ClientToScreen(h, &pt);
    int c = TrackPopupMenu(d, TPM_RETURNCMD | TPM_LEFTALIGN | TPM_TOPALIGN, pt.x, pt.y, 0, h, NULL);
    DestroyMenu(d);
    if (c == 1) { g_vDev[0] = 0; IniSet(L"Volume", L"Device", L""); }
    else if (c >= 2 && c - 2 < ndev) { lstrcpynW(g_vDev, devs[c - 2], 80); IniSet(L"Volume", L"Device", g_vDev); }
    InvalidateRect(h, NULL, FALSE);
}
static HMENU Menu(void) {
    HMENU m = CreatePopupMenu();
    AddHk(m, MF_STRING | (g_vOn ? MF_CHECKED : 0), 600, Tr(L_VOL_ON), A_VOL);
    AddHk(m, MF_STRING, 601, Tr(L_VOL_SET), A_VOLSET);
    return m;
}
static void Cmd(int c) {
    if (c == 600) Toggle();
    else if (c == 601) Open();
}
}   // namespace VolNs
static void VolToggle(void) { VolNs::Toggle(); }
static void VolOpen(void) { VolNs::Open(); }
static void VolSync(void) { VolNs::Sync(); }

/* ---------- дублирование звука: WASAPI loopback источника -> устройство-приёмник ---------- */
namespace DupNs {
static HANDLE th; static volatile LONG stopF;
static wchar_t dn[16][80]; static int ndn;
static IMMDevice *ByName(IMMDeviceEnumerator *en, const wchar_t *name) {          // по имени; пустое имя - устройство по умолчанию
    IMMDevice *dev = NULL;
    if (!name[0]) { en->GetDefaultAudioEndpoint(eRender, eConsole, &dev); return dev; }
    IMMDeviceCollection *col = NULL; UINT n = 0;
    if (SUCCEEDED(en->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &col))) {
        col->GetCount(&n);
        for (UINT i = 0; i < n && !dev; i++) {
            IMMDevice *dv = NULL; IPropertyStore *ps = NULL; PROPVARIANT pv; PropVariantInit(&pv);
            if (SUCCEEDED(col->Item(i, &dv)) && SUCCEEDED(dv->OpenPropertyStore(STGM_READ, &ps)) && SUCCEEDED(ps->GetValue(RecNs::kFriendly, &pv)) && pv.vt == VT_LPWSTR && !lstrcmpW(pv.pwszVal, name)) { dev = dv; dv = NULL; }
            PropVariantClear(&pv); if (ps) ps->Release(); if (dv) dv->Release();
        }
        col->Release();
    }
    return dev;
}
static void DevId(IMMDevice *dv, wchar_t *out) { LPWSTR s = NULL; out[0] = 0; if (dv && dv->GetId(&s) == S_OK && s) { lstrcpynW(out, s, 256); CoTaskMemFree(s); } }
static DWORD WINAPI Worker(LPVOID) {
    CoInitializeEx(NULL, COINIT_MULTITHREADED);
    IMMDeviceEnumerator *en = NULL; CoCreateInstance(CLSID_MMDeviceEnumerator, NULL, CLSCTX_ALL, IID_IMMDeviceEnumerator, (void **)&en);
    timeBeginPeriod(1);
    while (en && !stopF) {
        wchar_t sn[80], dk[80], sid[256], did[256]; lstrcpynW(sn, g_dSrc, 80); lstrcpynW(dk, g_dDst, 80);
        IMMDevice *src = ByName(en, sn), *dst = dk[0] ? ByName(en, dk) : NULL;
        IAudioClient *ac = NULL, *rc = NULL; IAudioCaptureClient *cc = NULL; IAudioRenderClient *rr = NULL; WAVEFORMATEX *wf = NULL; UINT32 bsz = 0; BOOL run = FALSE;
        DevId(src, sid); DevId(dst, did);
        if (src && dst && lstrcmpW(sid, did)                                           // источник и приёмник - одно устройство: был бы замкнутый круг
            && SUCCEEDED(src->Activate(IID_IAudioClient, CLSCTX_ALL, NULL, (void **)&ac))
            && SUCCEEDED(ac->GetMixFormat(&wf))
            && SUCCEEDED(ac->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_LOOPBACK, 2000000, 0, wf, NULL))
            && SUCCEEDED(ac->GetService(IID_IAudioCaptureClient, (void **)&cc))
            && SUCCEEDED(dst->Activate(IID_IAudioClient, CLSCTX_ALL, NULL, (void **)&rc))
            && SUCCEEDED(rc->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY, 2000000, 0, wf, NULL))
            && SUCCEEDED(rc->GetService(IID_IAudioRenderClient, (void **)&rr))
            && SUCCEEDED(rc->GetBufferSize(&bsz))) run = TRUE;
        if (run) {
            UINT32 fs = wf->nBlockAlign, pre = wf->nSamplesPerSec * g_dLat / 1000, maxPad = wf->nSamplesPerSec * (g_dLat * 3 + 30) / 1000; BYTE *o = NULL;   // запас тишины Latency мс (он же задержка); больше Latency*3+30 мс в буфере приёмника - кадры выбрасываем (дрейф часов)
            if (pre && pre < bsz && SUCCEEDED(rr->GetBuffer(pre, &o))) rr->ReleaseBuffer(pre, AUDCLNT_BUFFERFLAGS_SILENT);
            ac->Start(); rc->Start();
            DWORD last = GetTickCount(); BOOL bad = FALSE;
            while (!stopF && !bad && g_dOn) {
                DWORD now = GetTickCount();
                if (now - last > 100) {
                    last = now;
                    if (lstrcmpW(sn, g_dSrc) || lstrcmpW(dk, g_dDst)) break;           // выбрали другие устройства
                    if (!sn[0]) { IMMDevice *df = NULL; wchar_t cur[256]; en->GetDefaultAudioEndpoint(eRender, eConsole, &df); DevId(df, cur); if (df) df->Release(); if (lstrcmpW(cur, sid)) break; }   // сменилось устройство по умолчанию
                }
                UINT32 np = 0; if (FAILED(cc->GetNextPacketSize(&np))) break;
                while (np && !bad) {
                    BYTE *dp = NULL; UINT32 fr = 0, pad = 0; DWORD fl = 0;
                    if (FAILED(cc->GetBuffer(&dp, &fr, &fl, NULL, NULL))) { bad = TRUE; break; }
                    if (FAILED(rc->GetCurrentPadding(&pad))) bad = TRUE;
                    else if (pad <= maxPad && fr <= bsz - pad && SUCCEEDED(rr->GetBuffer(fr, &o))) {
                        if (fl & AUDCLNT_BUFFERFLAGS_SILENT) memset(o, 0, (size_t)fr * fs); else memcpy(o, dp, (size_t)fr * fs);
                        rr->ReleaseBuffer(fr, 0);
                    }
                    cc->ReleaseBuffer(fr);
                    if (FAILED(cc->GetNextPacketSize(&np))) bad = TRUE;
                }
                Sleep(2);
            }
            ac->Stop(); rc->Stop();
        }
        if (rr) rr->Release(); if (rc) rc->Release(); if (cc) cc->Release(); if (ac) ac->Release();
        if (wf) CoTaskMemFree(wf);
        if (src) src->Release(); if (dst) dst->Release();
        if (!run) for (int k = 0; k < 10 && !stopF; k++) Sleep(100);                   // не вышло (нет приёмника / устройство занято) - повтор через секунду
        else Sleep(50);
    }
    if (en) en->Release();
    timeEndPeriod(1); CoUninitialize(); return 0;
}
static void Stop(void) { if (th) { stopF = 1; WaitForSingleObject(th, 5000); CloseHandle(th); th = NULL; } }
static void Sync(void) {
    if (g_dOn && !th) { stopF = 0; th = CreateThread(NULL, 0, Worker, NULL, 0, NULL); }
    else if (!g_dOn) Stop();
}
static HMENU Menu(void) {
    HMENU m = CreatePopupMenu(), s = CreatePopupMenu(), d = CreatePopupMenu();
    AddHk(m, MF_STRING | (g_dOn ? MF_CHECKED : 0), 700, Tr(L_DUP_ON), A_DUP);
    AppendMenuW(s, MF_STRING | (!g_dSrc[0] ? MF_CHECKED : 0), 701, Tr(L_DUP_DEF));
    ndn = 0;
    IMMDeviceEnumerator *en = NULL; IMMDeviceCollection *col = NULL; UINT n = 0;
    if (SUCCEEDED(CoCreateInstance(CLSID_MMDeviceEnumerator, NULL, CLSCTX_ALL, IID_IMMDeviceEnumerator, (void **)&en))) {
        if (SUCCEEDED(en->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &col))) {
            col->GetCount(&n);
            for (UINT i = 0; i < n && ndn < 16; i++) {
                IMMDevice *dv = NULL; IPropertyStore *ps = NULL; PROPVARIANT pv; PropVariantInit(&pv);
                if (SUCCEEDED(col->Item(i, &dv)) && SUCCEEDED(dv->OpenPropertyStore(STGM_READ, &ps)) && SUCCEEDED(ps->GetValue(RecNs::kFriendly, &pv)) && pv.vt == VT_LPWSTR) {
                    lstrcpynW(dn[ndn], pv.pwszVal, 80);
                    wchar_t e[170]; int o = 0; for (int j = 0; dn[ndn][j] && o < 160; j++) { if (dn[ndn][j] == L'&') e[o++] = L'&'; e[o++] = dn[ndn][j]; } e[o] = 0;
                    AppendMenuW(s, MF_STRING | (!lstrcmpW(g_dSrc, dn[ndn]) ? MF_CHECKED : 0), 702 + ndn, e);
                    AppendMenuW(d, MF_STRING | (!lstrcmpW(g_dDst, dn[ndn]) ? MF_CHECKED : 0), 720 + ndn, e); ndn++;
                }
                PropVariantClear(&pv); if (ps) ps->Release(); if (dv) dv->Release();
            }
            col->Release();
        }
        en->Release();
    }
    AppendMenuW(m, MF_POPUP, (UINT_PTR)s, Tr(L_DUP_SRC));
    AppendMenuW(m, MF_POPUP, (UINT_PTR)d, Tr(L_DUP_DST));
    return m;
}
static void Cmd(int c) {
    if (c == 700) {
        g_dOn = !g_dOn; IniSet(L"Duplicate", L"Enabled", g_dOn ? L"1" : L"0"); Sync();
        if (g_dOn && !g_dDst[0]) Toast(Tr(L_DUP_NODST));
        else Toast(g_dOn ? Tr(L_DUP_TOASTON) : Tr(L_DUP_TOASTOFF));
    } else if (c == 701) { g_dSrc[0] = 0; IniSet(L"Duplicate", L"Source", L""); }
    else if (c >= 702 && c - 702 < ndn) { lstrcpynW(g_dSrc, dn[c - 702], 80); IniSet(L"Duplicate", L"Source", g_dSrc); }
    else if (c >= 720 && c - 720 < ndn) { lstrcpynW(g_dDst, dn[c - 720], 80); IniSet(L"Duplicate", L"Sink", g_dDst); }
}
}   // namespace DupNs
static void DupSync(void) { DupNs::Sync(); }
static void DupToggle(void) { DupNs::Cmd(700); }

/* ---------- камера телефона: TCP (adb forward) -> протокол WebCam v2 -> декодер H.264 (MFT) -> вписанный кадр NV12 в общую память (vcam\vcamshm.h) ----------
   Работает в своём потоке. Пока DLL камеры не создана или камеру никто не открыл, поток спит (опрос раз в 150-500 мс) и телефон не трогает. */
namespace PhoneNs {
DEFINE_GUID(CLSID_PhH264Dec, 0x62CE7E72, 0x4C71, 0x4D20, 0xB1, 0x5D, 0x45, 0x28, 0x31, 0xA8, 0x7D, 0x9D);
static HANDLE th; static volatile LONG stopF;
static volatile LONG stSt, stW, stH, stFps;          // статус для меню: 0 камера DKeys не создана, 1 камеру не открыли, 2 ждём телефон, 3 идёт поток; размер и fps
static VcamShm *shm;
static const int kPktMax = 6 << 20;

static UINT32 Be32(const BYTE *p) { return (UINT32)p[0] << 24 | (UINT32)p[1] << 16 | (UINT32)p[2] << 8 | p[3]; }
static BOOL CamOpen(void) { return shm && shm->open && (LONGLONG)(GetTickCount64() - shm->hb) < VCAM_HB_MS; }
static BOOL Alive(void) { return !stopF && CamOpen(); }
static void SleepA(int ms) { for (int t = 0; t < ms && Alive(); t += 50) Sleep(50); }

/* ---- публикация кадра: вписать в camW x camH (чёрные поля), без растяжения ---- */
static int *xmY, *xmU; static int xmFw, xmSw;
static unsigned long long geom[VCAM_NBUF];
static void Fill8(BYTE *d, size_t n, BYTE v) { UINT64 q = 0x0101010101010101ull * v; size_t i = 0; for (; i + 8 <= n; i += 8) *(UINT64 *)(d + i) = q; for (; i < n; i++) d[i] = v; }
static void Copy8(BYTE *d, const BYTE *s, size_t n) { size_t i = 0; for (; i + 8 <= n; i += 8) *(UINT64 *)(d + i) = *(const UINT64 *)(s + i); for (; i < n; i++) d[i] = s[i]; }
static LONGLONG qf, tRecv, latDec, latPub, latDecMax; static int latN;                // замер: tRecv - пакет получен; latDec - получен -> кадр из декодера; latPub - публикация (QPC-тики, сумма за секунду)
static LONGLONG Qpc(void) { LARGE_INTEGER q; QueryPerformanceCounter(&q); return q.QuadPart; }
static void Publish(const BYTE *base, int pitch, int alH, int sw, int sh) {
    LONGLONG q1 = Qpc();
    int dw = (int)shm->camW, dh = (int)shm->camH;
    if (dw < 64 || dh < 64 || dw > VCAM_MAXW || dh > VCAM_MAXW || dw * dh > VCAM_MAXW * VCAM_MAXH || ((dw | dh) & 1)) { dw = 1920; dh = 1080; }
    int fw, fh;
    if ((long long)sw * dh >= (long long)sh * dw) { fw = dw; fh = (int)((long long)sh * dw / sw); } else { fh = dh; fw = (int)((long long)sw * dh / sh); }
    fw &= ~1; fh &= ~1;
    if (fw < 2 || fh < 2 || sw < 2 || sh < 2) return;
    int ox = ((dw - fw) / 2) & ~1, oy = ((dh - fh) / 2) & ~1;
    long i = (shm->last + 1) % VCAM_NBUF; if (i < 0) i = 0;
    VcamBuf *b = &shm->b[i]; BYTE *d = (BYTE *)shm + VCAM_HDR + (size_t)i * VCAM_BUFSZ;
    InterlockedIncrement(&b->gen);                                                   // нечётное: идёт запись
    unsigned long long key = (unsigned long long)dw | (unsigned long long)dh << 12 | (unsigned long long)fw << 24 | (unsigned long long)fh << 36;
    if (geom[i] != key) { geom[i] = key; if (fw != dw || fh != dh) { Fill8(d, (size_t)dw * dh, 16); Fill8(d + (size_t)dw * dh, (size_t)dw * dh / 2, 128); } }
    b->w = dw; b->h = dh;
    BYTE *dy = d + (size_t)oy * dw + ox, *duv = d + (size_t)dw * dh + (size_t)(oy / 2) * dw + ox;
    const BYTE *sy = base, *suv = base + (size_t)pitch * alH;
    if (fw == sw && fh == sh) {
        for (int j = 0; j < fh; j++) Copy8(dy + (size_t)j * dw, sy + (size_t)j * pitch, fw);
        for (int j = 0; j < fh / 2; j++) Copy8(duv + (size_t)j * dw, suv + (size_t)j * pitch, fw);
    } else {
        if (!xmY) { xmY = (int *)Alloc(VCAM_MAXW * sizeof(int)); xmU = (int *)Alloc(VCAM_MAXW * sizeof(int)); }
        if (xmFw != fw || xmSw != sw) { for (int x = 0; x < fw; x++) xmY[x] = (int)((long long)x * sw / fw); for (int x = 0; x < fw / 2; x++) xmU[x] = (int)((long long)x * (sw / 2) / (fw / 2)); xmFw = fw; xmSw = sw; }
        for (int j = 0; j < fh; j++) {
            const BYTE *sr = sy + (size_t)((long long)j * sh / fh) * pitch; BYTE *dp = dy + (size_t)j * dw;
            for (int x = 0; x < fw; x++) dp[x] = sr[xmY[x]];
        }
        for (int j = 0; j < fh / 2; j++) {
            const WORD *sr = (const WORD *)(suv + (size_t)((long long)j * (sh / 2) / (fh / 2)) * pitch); WORD *dp = (WORD *)(duv + (size_t)j * dw);
            for (int x = 0; x < fw / 2; x++) dp[x] = sr[xmU[x]];
        }
    }
    MemoryBarrier();
    LONGLONG q2 = Qpc();
    b->stamp = GetTickCount64(); b->qpc = (unsigned long long)q2;
    InterlockedIncrement(&b->gen);                                                   // чётное: кадр готов
    shm->last = i; InterlockedIncrement(&shm->seq);
    if (tRecv) { LONGLONG d = q1 - tRecv; latDec += d; if (d > latDecMax) latDecMax = d; latPub += q2 - q1; latN++; }
}

/* ---- декодер H.264 (Media Foundation, низкая задержка, вывод NV12) ---- */
struct Dec { IMFTransform *mft; ICodecAPI *api; IMFSample *outS; BOOL prov, bad; int sw, sh, fh, stride; int frames; };
static Dec dc;
static void DecClose(void) {
    if (dc.outS) dc.outS->Release();
    if (dc.api) dc.api->Release();
    if (dc.mft) dc.mft->Release();
    memset(&dc, 0, sizeof dc);
}
static BOOL DecSetOut(void) {                                                         // выбрать NV12 и прочитать геометрию кадра
    IMFMediaType *t = NULL; BOOL ok = FALSE;
    for (DWORD i = 0; !ok && SUCCEEDED(dc.mft->GetOutputAvailableType(0, i, &t)); i++) {
        GUID sub; if (SUCCEEDED(t->GetGUID(MF_MT_SUBTYPE, &sub)) && sub == MFVideoFormat_NV12 && SUCCEEDED(dc.mft->SetOutputType(0, t, 0))) ok = TRUE;
        t->Release();
    }
    if (!ok) return FALSE;
    IMFMediaType *c = NULL; if (FAILED(dc.mft->GetOutputCurrentType(0, &c))) return FALSE;
    UINT32 w = 0, h = 0; MFGetAttributeSize(c, MF_MT_FRAME_SIZE, &w, &h);
    dc.fh = (int)h; dc.sw = (int)w; dc.sh = (int)h;
    MFVideoArea ap; if (SUCCEEDED(c->GetBlob(MF_MT_MINIMUM_DISPLAY_APERTURE, (UINT8 *)&ap, sizeof ap, NULL)) && ap.Area.cx > 0 && ap.Area.cy > 0) { dc.sw = ap.Area.cx; dc.sh = ap.Area.cy; }
    int st = (int)MFGetAttributeUINT32(c, MF_MT_DEFAULT_STRIDE, 0); dc.stride = st > 0 ? st : (int)w;
    c->Release();
    MFT_OUTPUT_STREAM_INFO si; memset(&si, 0, sizeof si); dc.mft->GetOutputStreamInfo(0, &si);
    dc.prov = (si.dwFlags & (MFT_OUTPUT_STREAM_PROVIDES_SAMPLES | MFT_OUTPUT_STREAM_CAN_PROVIDE_SAMPLES)) != 0;
    if (dc.outS) { dc.outS->Release(); dc.outS = NULL; }
    if (!dc.prov) {
        IMFMediaBuffer *mb = NULL;
        if (FAILED(MFCreateAlignedMemoryBuffer(si.cbSize ? si.cbSize : (DWORD)(dc.stride * dc.fh * 3 / 2), 63, &mb))) return FALSE;
        if (FAILED(MFCreateSample(&dc.outS))) { mb->Release(); return FALSE; }
        dc.outS->AddBuffer(mb); mb->Release();
    }
    Log(L"Phone: вывод декодера %dx%d (кадр %dx%d), шаг %d, сам даёт кадры %d, cbSize %u, флаги %X, выравн. %u", dc.sw, dc.sh, (int)w, (int)h, dc.stride, dc.prov, (UINT)si.cbSize, (UINT)si.dwFlags, (UINT)si.cbAlignment);
    return TRUE;
}
static BOOL DecOpen(int w, int h) {
    memset(&dc, 0, sizeof dc);
    if (FAILED(CoCreateInstance(CLSID_PhH264Dec, NULL, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dc.mft)))) { dc.mft = NULL; return FALSE; }
    IMFAttributes *a = NULL;
    if (SUCCEEDED(dc.mft->GetAttributes(&a)) && a) { a->SetUINT32(MF_LOW_LATENCY, TRUE); a->Release(); }
    if (SUCCEEDED(dc.mft->QueryInterface(IID_PPV_ARGS(&dc.api))) && dc.api) { VARIANT v; memset(&v, 0, sizeof v); v.vt = VT_BOOL; v.boolVal = VARIANT_TRUE; dc.api->SetValue(&CODECAPI_AVLowLatencyMode, &v); }
    IMFMediaType *t = NULL;
    if (FAILED(MFCreateMediaType(&t))) { DecClose(); return FALSE; }
    t->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video); t->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_H264);
    MFSetAttributeSize(t, MF_MT_FRAME_SIZE, w, h); t->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
    HRESULT hr = dc.mft->SetInputType(0, t, 0); t->Release();
    if (FAILED(hr)) { DecClose(); return FALSE; }
    if (!DecSetOut()) Log(L"Phone: вывод декодера пока не выбран");               // уточнится по MF_E_TRANSFORM_STREAM_CHANGE после разбора SPS
    dc.mft->ProcessMessage(MFT_MESSAGE_NOTIFY_BEGIN_STREAMING, 0);
    dc.mft->ProcessMessage(MFT_MESSAGE_NOTIFY_START_OF_STREAM, 0);
    return TRUE;
}
static void Emit(IMFSample *s) {                                                      // готовый кадр NV12 -> общая память
    IMFMediaBuffer *mb = NULL; if (FAILED(s->ConvertToContiguousBuffer(&mb))) return;
    IMF2DBuffer *b2 = NULL; BYTE *p = NULL; LONG pitch = 0; DWORD len = 0; BOOL two = FALSE;
    mb->GetCurrentLength(&len);
    if (SUCCEEDED(mb->QueryInterface(IID_PPV_ARGS(&b2))) && b2) { if (SUCCEEDED(b2->Lock2D(&p, &pitch))) two = TRUE; else { b2->Release(); b2 = NULL; } }
    if (!two) { DWORD mx = 0; if (SUCCEEDED(mb->Lock(&p, &mx, &len))) pitch = dc.stride; else p = NULL; }
    if (p && pitch > 0 && dc.sw > 0 && dc.sh > 0 && shm) {
        int alH = dc.fh; if (alH < dc.sh) alH = dc.sh;
        if ((size_t)len >= (size_t)pitch * dc.sh * 3 / 2 && (size_t)len < (size_t)pitch * alH * 3 / 2) alH = (int)((size_t)len * 2 / 3 / pitch);
        if ((size_t)pitch * alH * 3 / 2 <= (size_t)len || two) { Publish(p, (int)pitch, alH, dc.sw, dc.sh); dc.frames++; }
    }
    if (two) { b2->Unlock2D(); b2->Release(); } else if (p) mb->Unlock();
    mb->Release();
}
static void Drain(void) {                                                             // забрать все готовые кадры
    for (;;) {
        MFT_OUTPUT_DATA_BUFFER ob; memset(&ob, 0, sizeof ob); ob.pSample = dc.prov ? NULL : dc.outS;
        if (dc.outS) { IMFMediaBuffer *ob0 = NULL; if (SUCCEEDED(dc.outS->GetBufferByIndex(0, &ob0))) { ob0->SetCurrentLength(0); ob0->Release(); } }   // буфер используется повторно
        DWORD stat = 0; HRESULT hr = dc.mft->ProcessOutput(0, 1, &ob, &stat);
        if (ob.pEvents) ob.pEvents->Release();
        if (hr == MF_E_TRANSFORM_NEED_MORE_INPUT) return;
        if (hr == MF_E_TRANSFORM_STREAM_CHANGE) { if (!DecSetOut()) { dc.bad = TRUE; return; } continue; }
        if (FAILED(hr)) { Log(L"Phone: ProcessOutput 0x%08X (кадров %d)", (UINT)hr, dc.frames); dc.bad = TRUE; return; }
        if (ob.pSample) { Emit(ob.pSample); if (dc.prov) ob.pSample->Release(); }
    }
}
static BOOL Feed(const BYTE *p1, int n1, const BYTE *p2, int n2, LONGLONG t100) {      // пакет в декодер сразу (кадр = пакет, следующего не ждём)
    IMFMediaBuffer *mb = NULL; IMFSample *sm = NULL; BYTE *d = NULL; BOOL ok = FALSE;
    if (FAILED(MFCreateMemoryBuffer(n1 + n2, &mb)) || FAILED(mb->Lock(&d, NULL, NULL))) { if (mb) mb->Release(); return FALSE; }
    if (n1) Copy8(d, p1, n1); Copy8(d + n1, p2, n2);
    mb->Unlock(); mb->SetCurrentLength(n1 + n2);
    if (SUCCEEDED(MFCreateSample(&sm))) {
        sm->AddBuffer(mb); sm->SetSampleTime(t100);
        HRESULT hr = dc.mft->ProcessInput(0, sm, 0);
        if (hr == MF_E_NOTACCEPTING) { Drain(); hr = dc.mft->ProcessInput(0, sm, 0); }
        ok = SUCCEEDED(hr);
        if (!ok) Log(L"Phone: ProcessInput 0x%08X", (UINT)hr);
        sm->Release();
    }
    mb->Release();
    return ok;
}

/* ---- сеть ---- */
static BOOL AdbRun(const wchar_t *args, const wchar_t *what) {                       // adb [-s серийный] <args> (без окна), ждёт до 20 с
    wchar_t cmd[520]; int n = wsprintfW(cmd, L"\"%s\"", g_phAdb);
    if (g_phSerial[0]) n += wsprintfW(cmd + n, L" -s %s", g_phSerial);
    wsprintfW(cmd + n, L" %s", args);
    STARTUPINFOW si; memset(&si, 0, sizeof si); si.cb = sizeof si; si.dwFlags = STARTF_USESHOWWINDOW; si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi;
    if (!CreateProcessW(NULL, cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) { Log(L"Phone: adb не запустился (%u)", GetLastError()); return FALSE; }
    CloseHandle(pi.hThread);
    DWORD rc = (DWORD)-1; BOOL done = FALSE;
    for (int i = 0; i < 400 && Alive(); i++) if (WaitForSingleObject(pi.hProcess, 50) == WAIT_OBJECT_0) { GetExitCodeProcess(pi.hProcess, &rc); done = TRUE; break; }
    if (!done) TerminateProcess(pi.hProcess, 1);                                       // свой дочерний процесс (по дескриптору)
    CloseHandle(pi.hProcess);
    Log(L"Phone: adb %s -> %d", what, (int)rc);
    return done && rc == 0;
}
static BOOL AdbForward(void) {                                                       // adb forward tcp:порт tcp:порт
    wchar_t a[64]; wsprintfW(a, L"forward tcp:%d tcp:%d", g_phPort, g_phPort);
    return AdbRun(a, L"forward");
}
static void AdbWake(void) {                                                          // телефон без клиентов усыпляет камеру, а EMUI замораживает его процесс: loopback его не будит, broadcast будит
    AdbRun(L"shell am broadcast -n com.dukered.webcam/.WakeReceiver", L"wake");
}
static SOCKET sk = INVALID_SOCKET; static LONG sentV;
static void PollVert(void) {                                                         // галочка «Вертикально» сменилась - сразу новая команда холста
    LONG v = g_phVert;
    if (shm && shm->camH > shm->camW) v = 1;                                          // вертикальный тип камеры (1080x1920, 720x1280): холст 9:16 независимо от галочки
    if (v != sentV) { BYTE c = v ? 0x03 : 0x02; if (send(sk, (const char *)&c, 1, 0) == 1) sentV = v; }
}
static DWORD lastRx; static BOOL viaWifi, waitHdr;                                            // viaWifi: по Wi-Fi телефон, замолчавший > 4 с, считаем пропавшим (TCP сам заметит через минуты)
static int RecvAll(BYTE *p, int n) {                                                 // 1 - получили, 0 - отменено (камеру закрыли и т.п.), -1 - соединение закрыто
    int got = 0;
    while (got < n) {
        int r = recv(sk, (char *)p + got, n - got, 0);
        if (r > 0) { got += r; lastRx = GetTickCount(); continue; }
        if (r == 0 || WSAGetLastError() != WSAETIMEDOUT) return -1;
        if (!Alive()) return 0;
        if ((viaWifi && GetTickCount() - lastRx > 4000) || (waitHdr && GetTickCount() - lastRx > 3000)) return -1;   // заголовка нет 3 с (телефон заморожен/завис) - переподключиться с новым будильником
        PollVert();
    }
    return 1;
}
static BYTE *pkt; static BYTE prm[2048]; static int prmN; static int fails;

/* ---- Wi-Fi: поиск телефона (UDP WCAM? на 28702 -> WCAM! + порт + имя) и проверка PIN (WAUT + nonce -> HMAC-SHA256(PIN, nonce)), см. docs\protocol.md проекта WebCam ---- */
struct PhFound { DWORD ip; int port; wchar_t name[48]; };
static int Discover(PhFound *out, int max) {                                         // ждёт ~1.2 с; в вызывающем потоке нужен WSAStartup
    int n = 0;
    SOCKET u = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (u == INVALID_SOCKET) return 0;
    BOOL on = TRUE; setsockopt(u, SOL_SOCKET, SO_BROADCAST, (const char *)&on, sizeof on);
    DWORD to = 150; setsockopt(u, SOL_SOCKET, SO_RCVTIMEO, (const char *)&to, sizeof to);
    DWORD targets[17]; int nt = 0; targets[nt++] = 0xFFFFFFFF;
    BYTE ib[4096]; DWORD got = 0;
    if (WSAIoctl(u, SIO_GET_INTERFACE_LIST, NULL, 0, ib, sizeof ib, &got, NULL, NULL) == 0) {   // ещё подсетевые широковещательные адреса: общий 255.255.255.255 уходит только с одного интерфейса (может быть VPN)
        INTERFACE_INFO *ii = (INTERFACE_INFO *)ib;
        for (DWORD i = 0; i < got / sizeof(INTERFACE_INFO) && nt < 16; i++) {
            if (!(ii[i].iiFlags & IFF_UP) || (ii[i].iiFlags & IFF_LOOPBACK) || ii[i].iiAddress.AddressIn.sin_family != AF_INET) continue;
            DWORD ad = ii[i].iiAddress.AddressIn.sin_addr.s_addr, mk = ii[i].iiNetmask.AddressIn.sin_addr.s_addr;
            if (ad) targets[nt++] = ad | ~mk;
        }
    }
    for (int i = 0; i < nt; i++) {
        sockaddr_in a; memset(&a, 0, sizeof a); a.sin_family = AF_INET; a.sin_port = htons(28702); a.sin_addr.s_addr = targets[i];
        sendto(u, "WCAM?", 5, 0, (sockaddr *)&a, sizeof a);
    }
    for (DWORD t0 = GetTickCount(); GetTickCount() - t0 < 1200 && n < max;) {
        BYTE b[160]; sockaddr_in from; int fl = sizeof from;
        int r = recvfrom(u, (char *)b, sizeof b, 0, (sockaddr *)&from, &fl);
        if (r < 7 || memcmp(b, "WCAM!", 5)) continue;
        BOOL dup = FALSE; for (int i = 0; i < n; i++) if (out[i].ip == from.sin_addr.s_addr) dup = TRUE;
        if (dup) continue;
        out[n].ip = from.sin_addr.s_addr; out[n].port = b[5] << 8 | b[6];
        int k = MultiByteToWideChar(CP_UTF8, 0, (const char *)b + 7, r - 7, out[n].name, 47); out[n].name[k > 0 ? k : 0] = 0;
        n++;
    }
    closesocket(u);
    return n;
}
static void IpText(DWORD ip, wchar_t *t) { wsprintfW(t, L"%u.%u.%u.%u", ip & 255, (ip >> 8) & 255, (ip >> 16) & 255, ip >> 24); }
static BOOL HmacPin(const BYTE *nonce, BYTE *mac) {                                  // HMAC-SHA256, ключ - PIN в ASCII
    BYTE key[16]; int kn = 0; for (; g_phPin[kn] && kn < 16; kn++) key[kn] = (BYTE)g_phPin[kn];
    BCRYPT_ALG_HANDLE h = NULL; BOOL ok = FALSE;
    if (BCryptOpenAlgorithmProvider(&h, BCRYPT_SHA256_ALGORITHM, NULL, BCRYPT_ALG_HANDLE_HMAC_FLAG) == 0) {
        ok = BCryptHash(h, key, kn, (PUCHAR)nonce, 16, mac, 32) == 0;
        BCryptCloseAlgorithmProvider(h, 0);
    }
    return ok;
}
static BOOL ConnectTo(DWORD ip, int port) {                                          // sk: TCP-сокет, соединение не дольше ~3 с (по Wi-Fi телефона может не быть), опрос Alive
    sk = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (sk == INVALID_SOCKET) return FALSE;
    DWORD to = 300; setsockopt(sk, SOL_SOCKET, SO_RCVTIMEO, (const char *)&to, sizeof to);
    BOOL nd = TRUE; setsockopt(sk, IPPROTO_TCP, TCP_NODELAY, (const char *)&nd, sizeof nd);
    sockaddr_in a; memset(&a, 0, sizeof a); a.sin_family = AF_INET; a.sin_port = htons((u_short)port); a.sin_addr.s_addr = ip;
    u_long nb = 1; ioctlsocket(sk, FIONBIO, &nb);
    BOOL ok = FALSE;
    if (connect(sk, (sockaddr *)&a, sizeof a) == 0) ok = TRUE;
    else if (WSAGetLastError() == WSAEWOULDBLOCK) {
        for (int i = 0; i < 30 && Alive(); i++) {
            fd_set w, e; FD_ZERO(&w); FD_ZERO(&e); FD_SET(sk, &w); FD_SET(sk, &e); timeval tv = {0, 100000};
            int r = select(0, NULL, &w, &e, &tv);
            if (r > 0) { ok = FD_ISSET(sk, &w) != 0; break; }
        }
    }
    nb = 0; ioctlsocket(sk, FIONBIO, &nb);
    if (!ok) { closesocket(sk); sk = INVALID_SOCKET; }
    return ok;
}
static volatile LONG stVia;                                                          // 0 USB, 1 Wi-Fi (для статуса); stViaTxt - «Wi-Fi 192.168.1.8»
static wchar_t stViaTxt[40], badPin[16];
static DWORD wfIp; static int wfPort;                                                // найденный поиском телефон (кэш; сбрасывается при неудаче)
static DWORD WifiHost(int *port) {                                                   // IP телефона: Host из ini, иначе поиск
    *port = g_phPort;
    if (g_phHost[0]) {
        char h[64]; WideCharToMultiByte(CP_ACP, 0, g_phHost, -1, h, 64, NULL, NULL);
        IN_ADDR ia; return InetPtonA(AF_INET, h, &ia) == 1 ? ia.S_un.S_addr : 0;
    }
    if (!wfIp) { PhFound f[4]; if (Discover(f, 4) > 0) { wfIp = f[0].ip; wfPort = f[0].port; } }
    if (wfIp) *port = wfPort;
    return wfIp;
}

static BOOL Session(void) {                                                          // одно подключение к телефону; TRUE - кадры шли
    static BOOL fwdOk;
    stSt = 2;
    BOOL got = FALSE; LONG mode = g_phMode; BOOL wifi = FALSE;
    viaWifi = FALSE; lastRx = GetTickCount();
    if (mode != 1) {                                                                  // USB: adb forward + localhost
        BOOL fw = fwdOk || AdbForward(); fwdOk = fw;
        if (fw) AdbWake();
        if (fw && !ConnectTo(0x0100007F, g_phPort)) fwdOk = FALSE;
        if (sk == INVALID_SOCKET && mode == 0) { if (!fw) SleepA(3000); return FALSE; }
    }
    if (sk == INVALID_SOCKET) {                                                       // Wi-Fi (режим wifi, или авто, когда по USB телефона нет)
        if (!g_phPin[0] || !lstrcmpW(badPin, g_phPin)) { stSt = 4; SleepA(1000); return FALSE; }   // PIN нет или он уже отвергнут: ждём, пока его не поменяют (иначе телефон заблокирует Wi-Fi на минуту)
        int port; DWORD ip = WifiHost(&port);
        if (!ip) { SleepA(2000); return FALSE; }
        if (!ConnectTo(ip, port)) { wfIp = 0; return FALSE; }
        wifi = TRUE; viaWifi = TRUE; lastRx = GetTickCount();
        wchar_t ipt[20]; IpText(ip, ipt); wsprintfW(stViaTxt, L"Wi-Fi %s", ipt);
        BYTE ch[20], mac[32];
        if (RecvAll(ch, 20) != 1 || memcmp(ch, "WAUT", 4)) { Log(L"Phone: Wi-Fi: нет запроса PIN (в приложении выключен Wi-Fi?)"); goto done; }
        if (!HmacPin(ch + 4, mac) || send(sk, (const char *)mac, 32, 0) != 32) goto done;
    } else lstrcpyW(stViaTxt, L"USB");
    stVia = wifi;
    sentV = -1; PollVert();                                                          // команда холста сразу после подключения (по Wi-Fi - после проверки PIN)
    {
        BYTE hd[24]; lastRx = GetTickCount(); waitHdr = !wifi; int r = RecvAll(hd, 24); waitHdr = FALSE;
        if (r != 1) {
            if (r < 0) { fwdOk = FALSE; if (wifi) { lstrcpynW(badPin, g_phPin, 16); wfIp = 0; Log(L"Phone: Wi-Fi: PIN отвергнут"); } }
            goto done;
        }
        if (hd[0] != 'W' || hd[1] != 'C' || hd[2] != 'A' || hd[3] != 'M' || (hd[4] << 8 | hd[5]) != (wifi ? 3 : 2) || (hd[6] << 8 | hd[7]) != 1) { Log(L"Phone: чужой заголовок"); fwdOk = FALSE; goto done; }
        int w = (int)Be32(hd + 8), h = (int)Be32(hd + 12);
        if (w < 64 || h < 64 || w > 4096 || h > 4096) goto done;
        Log(L"Phone: сеанс %dx%d, %d fps", w, h, (int)Be32(hd + 16));
        if (!DecOpen(w, h)) { Log(L"Phone: декодер H.264 недоступен"); SleepA(3000); goto done; }
        prmN = 0; stW = w; stH = h; stSt = 3;
        DWORD t0 = GetTickCount(); int cnt = 0; const wchar_t *why = L"?";
        for (;;) {
            BYTE ph[16];
            int rr = RecvAll(ph, 16); if (rr != 1) { why = rr ? L"телефон закрыл соединение" : L"камеру закрыли"; break; }
            UINT32 fl = Be32(ph + 8), len = Be32(ph + 12);
            if (len > (UINT32)kPktMax) { why = L"пакет слишком большой"; break; }
            if (len && RecvAll(pkt, (int)len) != 1) { why = L"обрыв данных пакета"; break; }
            if (!Alive()) { why = L"камеру закрыли"; break; }
            tRecv = Qpc();
            PollVert();
            LONGLONG ts = ((LONGLONG)Be32(ph) << 32 | Be32(ph + 4)) * 10;
            if (fl & 1) { prmN = len < sizeof prm ? (int)len : 0; if (prmN) Copy8(prm, pkt, prmN); continue; }   // SPS/PPS: прицепим к ключевому кадру
            int before = dc.frames;
            BOOL ok = (fl & 2) && prmN ? Feed(prm, prmN, pkt, (int)len, ts) : Feed(NULL, 0, pkt, (int)len, ts);
            if (!ok) { why = L"декодер не принял пакет"; break; }
            Drain();
            if (dc.bad) { why = L"ошибка декодера"; break; }
            cnt += dc.frames - before;
            DWORD now = GetTickCount();
            if (now - t0 >= 1000) {
                stFps = (cnt * 1000 + (int)(now - t0) / 2) / (int)(now - t0); cnt = 0; t0 = now;
                if (!qf) { LARGE_INTEGER f; QueryPerformanceFrequency(&f); qf = f.QuadPart; }
                if (latN && shm) {                                                    // задержка на ПК за секунду, в 0.1 мс
                    unsigned a = (unsigned)(latDec * 10000 / qf / latN), m = (unsigned)(latDecMax * 10000 / qf), p = (unsigned)(latPub * 10000 / qf / latN);
                    shm->decAvg10 = a; shm->decMax10 = m; shm->pubAvg10 = p;
                    Log(L"Phone: задержка: приём->кадр из декодера %u.%u мс (макс %u.%u), публикация %u.%u мс; в DLL возраст кадра %u.%u мс (макс %u.%u)", a / 10, a % 10, m / 10, m % 10, p / 10, p % 10, (UINT)shm->ageAvg10 / 10, (UINT)shm->ageAvg10 % 10, (UINT)shm->ageMax10 / 10, (UINT)shm->ageMax10 % 10);
                }
                latDec = latPub = latDecMax = 0; latN = 0;
            }
        }
        Log(L"Phone: сеанс закончен: %s", why);
    }
done:
    got = dc.frames > 0;
    DecClose();
    closesocket(sk); sk = INVALID_SOCKET;
    stFps = 0; stSt = CamOpen() ? 2 : 1;
    return got;
}

static DWORD WINAPI Worker(LPVOID) {
    CoInitializeEx(NULL, COINIT_MULTITHREADED);
    BOOL mf = SUCCEEDED(MFStartup(MF_VERSION, MFSTARTUP_LITE));
    WSADATA wd; BOOL ws = WSAStartup(MAKEWORD(2, 2), &wd) == 0;
    HANDLE hm = NULL; pkt = (BYTE *)Alloc(kPktMax + 16);
    while (!stopF) {
        if (!shm) {
            hm = OpenFileMappingW(FILE_MAP_READ | FILE_MAP_WRITE, FALSE, VCAM_SHM_NAME);
            if (hm) {
                shm = (VcamShm *)MapViewOfFile(hm, FILE_MAP_READ | FILE_MAP_WRITE, 0, 0, VCAM_SHM_SIZE);
                if (shm && (shm->magic != VCAM_MAGIC || shm->version != VCAM_VERSION)) { UnmapViewOfFile(shm); shm = NULL; }
                if (!shm) { CloseHandle(hm); hm = NULL; }
            }
            if (!shm) { stSt = 0; for (int i = 0; i < 10 && !stopF; i++) Sleep(50); continue; }
        }
        if (!CamOpen()) { stSt = 1; Sleep(150); continue; }
        if (!ws || !mf || !pkt) { stSt = 2; Sleep(1000); continue; }
        fails = Session() ? 0 : fails + 1;                                            // телефон после смены холста ~1 с пересоздаёт кодировщик: пока кадров нет - паузы длиннее
        SleepA(fails > 2 ? 2500 : fails ? 1500 : 800);                                // обрыв: переподключение с паузой
    }
    if (shm) { UnmapViewOfFile(shm); shm = NULL; } if (hm) CloseHandle(hm);
    Free(pkt); pkt = NULL;
    if (ws) WSACleanup();
    if (mf) MFShutdown();
    CoUninitialize(); return 0;
}
/* ---- создание виртуальной камеры «DKeys Camera» самим DKeys ----
   dkvcam.dll лежит рядом с exe и зарегистрирована в HKLM (один раз, с повышением: `DKeys.exe vcamreg`, пункт меню «Зарегистрировать камеру…»).
   Камера создаётся и убирается в своём потоке (MTA): создание и Remove не задерживают окно. mfsensorgroup.dll грузится динамически - без неё (Windows 10) камеры нет, но и падения нет. */
static const wchar_t kVcClsid[] = L"{6B1E9A52-3D7C-4F08-9A25-C1D84E7F03B6}";
typedef HRESULT (WINAPI *PFN_CreateVC)(MFVirtualCameraType, MFVirtualCameraLifetime, MFVirtualCameraAccess, LPCWSTR, LPCWSTR, const GUID *, ULONG, IMFVirtualCamera **);
static HANDLE cth, cEvt; static volatile LONG cStop, cSt, cErr, regBusy;               // cSt: 0 не создаём/не создана, 1 создана, 2 не зарегистрирована, 3 ошибка (cErr), 4 нет Windows 11
static void VcOwnDll(wchar_t *p) {                                                    // dkvcam.dll рядом с exe
    GetModuleFileNameW(NULL, p, MAX_PATH);
    wchar_t *s = p; for (wchar_t *q = p; *q; q++) if (*q == L'\\') s = q + 1;
    lstrcpyW(s, L"dkvcam.dll");
}
static BOOL VcRegistered(void) {                                                      // в HKLM путь именно к нашей dkvcam.dll
    wchar_t own[MAX_PATH], v[MAX_PATH], key[160]; DWORD n = sizeof v; VcOwnDll(own);
    wsprintfW(key, L"Software\\Classes\\CLSID\\%s\\InprocServer32", kVcClsid);
    if (RegGetValueW(HKEY_LOCAL_MACHINE, key, NULL, RRF_RT_REG_SZ | RRF_SUBKEY_WOW6464KEY, NULL, v, &n)) return FALSE;
    return !lstrcmpiW(v, own);
}
static int RegCmd(BOOL reg) {                                                         // `DKeys.exe vcamreg|vcamunreg` (от администратора): код возврата 0 - готово
    wchar_t p[MAX_PATH]; VcOwnDll(p);
    HMODULE m = LoadLibraryW(p); if (!m) return 2;
    HRESULT (WINAPI *f)() = (HRESULT (WINAPI *)())GetProcAddress(m, reg ? "DllRegisterServer" : "DllUnregisterServer");
    HRESULT hr = f ? f() : E_FAIL; FreeLibrary(m);
    return FAILED(hr) ? ((hr & 0xFFFF) == ERROR_ACCESS_DENIED ? 5 : 1) : 0;
}
static DWORD WINAPI CamWorker(LPVOID) {
    CoInitializeEx(NULL, COINIT_MULTITHREADED);
    BOOL mf = SUCCEEDED(MFStartup(MF_VERSION));
    HMODULE ms = LoadLibraryW(L"mfsensorgroup.dll");
    PFN_CreateVC fn = ms ? (PFN_CreateVC)GetProcAddress(ms, "MFCreateVirtualCamera") : NULL;
    IMFVirtualCamera *vc = NULL;
    while (!cStop) {
        BOOL want = g_phOnNow && g_phCamNow;
        if (!want) {
            if (vc) { vc->Remove(); vc->Release(); vc = NULL; Log(L"Phone: камера убрана"); }   // после Remove Shutdown не вызывать
            cSt = 0;
        } else if (!vc) {
            wchar_t own[MAX_PATH]; VcOwnDll(own);
            if (!fn || !mf) cSt = 4;
            else if (GetFileAttributesW(own) == INVALID_FILE_ATTRIBUTES) { cErr = HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND); cSt = 3; }
            else if (!VcRegistered()) cSt = 2;
            else {
                HRESULT hr = fn(MFVirtualCameraType_SoftwareCameraSource, MFVirtualCameraLifetime_Session, MFVirtualCameraAccess_CurrentUser, L"DKeys Camera", kVcClsid, NULL, 0, &vc);
                if (SUCCEEDED(hr)) { hr = vc->Start(NULL); if (FAILED(hr)) { vc->Remove(); vc->Release(); vc = NULL; } }
                else vc = NULL;
                if (vc) { cSt = 1; Log(L"Phone: камера создана"); } else { cErr = hr; cSt = 3; Log(L"Phone: камера не создана 0x%08X", (UINT)hr); }
            }
        }
        WaitForSingleObject(cEvt, vc ? INFINITE : 4000);                              // не создана - раз в 4 с проверяем регистрацию и пробуем снова
    }
    if (vc) { vc->Remove(); vc->Release(); }
    cSt = 0;
    if (ms) FreeLibrary(ms);
    if (mf) MFShutdown();
    CoUninitialize(); return 0;
}
static DWORD WINAPI RegThread(LPVOID) {                                               // запуск `DKeys.exe vcamreg` с повышением (UAC), без блокировки окна
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    SHELLEXECUTEINFOW e; memset(&e, 0, sizeof e);
    e.cbSize = sizeof e; e.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC | SEE_MASK_FLAG_NO_UI; e.lpVerb = g_elev ? NULL : L"runas";
    e.lpFile = g_exe; e.lpParameters = L"vcamreg"; e.nShow = SW_HIDE;
    DWORD rc = 1;
    if (ShellExecuteExW(&e)) { if (e.hProcess) { WaitForSingleObject(e.hProcess, 120000); GetExitCodeProcess(e.hProcess, &rc); CloseHandle(e.hProcess); } }
    else if (GetLastError() == ERROR_CANCELLED) rc = (DWORD)-1;                      // отказ в UAC - молча
    Log(L"Phone: регистрация камеры, код %d", (int)rc);
    if (rc == 0) { if (cEvt) SetEvent(cEvt); }
    else if (rc != (DWORD)-1) { wchar_t m[120]; wsprintfW(m, Tr(L_PH_REGFAIL), (int)rc); PostMessageW(g_hwnd, WM_APP_MACRO, 0, (LPARAM)Dup(m)); }
    InterlockedExchange(&regBusy, 0);
    CoUninitialize(); return 0;
}
static void Stop(void) {
    if (cth) { cStop = 1; SetEvent(cEvt); WaitForSingleObject(cth, 6000); CloseHandle(cth); cth = NULL; }
    if (th) { stopF = 1; WaitForSingleObject(th, 8000); CloseHandle(th); th = NULL; }
}
static void Sync(void) {
    if (g_phOnNow && !th) { stopF = 0; th = CreateThread(NULL, 0, Worker, NULL, 0, NULL); }
    else if (!g_phOnNow && th) { stopF = 1; WaitForSingleObject(th, 8000); CloseHandle(th); th = NULL; stSt = 1; }
    if (!cEvt) cEvt = CreateEventW(NULL, FALSE, FALSE, NULL);
    if (g_phOnNow && g_phCamNow && !cth && cEvt) { cStop = 0; cth = CreateThread(NULL, 0, CamWorker, NULL, 0, NULL); }   // поток живёт до выхода и сам следит за настройкой
    else if (cth) SetEvent(cEvt);
}
static void Fill(HMENU m) {                                                           // содержимое подменю «Камера телефона» (меню «Настройки» окна вебкамеры)
    while (GetMenuItemCount(m) > 0) DeleteMenu(m, 0, MF_BYPOSITION);
    wchar_t t[120];
    LONG s = stSt, c = cSt;
    if (c == 2) lstrcpynW(t, Tr(L_PH_STREG), 120);
    else if (c == 3) wsprintfW(t, Tr(L_PH_STERR), (UINT)cErr);
    else if (c == 4) lstrcpynW(t, Tr(L_PH_STWIN), 120);
    else if (s == 3) wsprintfW(t, Tr(L_PH_ST3), stViaTxt, (int)stW, (int)stH, (int)stFps);
    else if (s == 4) lstrcpynW(t, Tr(L_PH_STPIN), 120);
    else lstrcpynW(t, Tr(s == 0 ? L_PH_ST0 : s == 1 ? L_PH_ST1 : L_PH_ST2), 120);
    AppendMenuW(m, MF_STRING | MF_GRAYED, 781, t);
    if (s != 0 && shm && shm->camW && shm->camH) { wsprintfW(t, Tr(L_PH_CAM), (int)shm->camW, (int)shm->camH); AppendMenuW(m, MF_STRING | MF_GRAYED, 784, t); }
    if (c != 2 && c != 3 && c != 4 && s == 3 && shm && shm->decAvg10) {                // замер задержки: приём -> публикация (DKeys) и возраст кадра при выдаче (DLL)
        UINT d = shm->decAvg10 + shm->pubAvg10, a = shm->ageAvg10;
        wsprintfW(t, Tr(L_PH_LAT), (int)(d / 10), (int)(d % 10), (int)(a / 10), (int)(a % 10));
        AppendMenuW(m, MF_STRING | MF_GRAYED, 783, t);
    }
    if (c == 2 || c == 3) AppendMenuW(m, MF_STRING | (regBusy ? MF_GRAYED : 0), 782, Tr(L_PH_REG));
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    int first = GetMenuItemCount(m);
    AppendMenuW(m, MF_STRING, 785, Tr(L_PH_MUSB)); AppendMenuW(m, MF_STRING, 786, Tr(L_PH_MWIFI)); AppendMenuW(m, MF_STRING, 787, Tr(L_PH_MAUTO));
    CheckMenuRadioItem(m, first, first + 2, first + (g_phMode == 1 ? 1 : g_phMode == 2 ? 2 : 0), MF_BYPOSITION);
    AppendMenuW(m, MF_STRING, 788, Tr(L_PH_FIND)); AppendMenuW(m, MF_STRING, 789, Tr(L_PH_PIN));
}
static void ModeSet(int v) {
    InterlockedExchange(&g_phMode, v); IniSet(L"Phone", L"Mode", v == 1 ? L"wifi" : v == 2 ? L"auto" : L"usb"); Log(L"Phone: режим подключения = %d", v);
    if (v != 0) badPin[0] = 0;                                                         // выбор режима - явная просьба попробовать ещё раз
}
static void FindCmd(void) {                                                           // «Найти телефон по Wi-Fi…»: ~1.2 с в потоке окна, при нескольких - выбор из меню
    WSADATA wd; if (WSAStartup(MAKEWORD(2, 2), &wd)) return;
    HCURSOR old = SetCursor(LoadCursorW(NULL, IDC_WAIT));
    PhFound f[8]; int n = Discover(f, 8);
    SetCursor(old); WSACleanup();
    if (!n) { Toast(Tr(L_PH_NOFIND)); return; }
    int pick = 0;
    if (n > 1) {
        HMENU pm = CreatePopupMenu();
        for (int i = 0; i < n; i++) { wchar_t ip[20], t[100]; IpText(f[i].ip, ip); wsprintfW(t, L"%s  (%s)", f[i].name, ip); AppendMenuW(pm, MF_STRING, 1 + i, t); }
        POINT pt; GetCursorPos(&pt); SetForegroundWindow(g_hwnd);
        pick = (int)TrackPopupMenu(pm, TPM_RETURNCMD | TPM_NONOTIFY, pt.x, pt.y, 0, g_hwnd, NULL);
        DestroyMenu(pm);
        if (pick < 1) return;
        pick--;
    }
    wchar_t ip[20], t[120]; IpText(f[pick].ip, ip);
    lstrcpynW(g_phHost, ip, 64); IniSet(L"Phone", L"Host", ip); wfIp = 0;
    wsprintfW(t, Tr(L_PH_FOUND), f[pick].name, ip); Toast(t);
}
static void PinCmd(void) {                                                            // «PIN…»: однострочный диалог DKeys
    g_edLine = TRUE; wchar_t *s = EditDialog(Tr(L_PH_PINT), g_phPin); g_edLine = FALSE;
    if (!s) return;
    wchar_t p[16]; int n = 0; for (const wchar_t *q = s; *q && n < 15; q++) if (*q > L' ' && *q < 127) p[n++] = *q;   // только печатные ASCII: ключ HMAC - байты PIN
    p[n] = 0; Free(s);
    lstrcpynW(g_phPin, p, 16); IniSet(L"Phone", L"Pin", p); badPin[0] = 0;
}
static void Cmd(int c) {
    if (c == 780) { LONG v = !g_phVert; InterlockedExchange(&g_phVert, v); IniSet(L"Phone", L"Vertical", v ? L"1" : L"0"); Log(L"Phone: вертикально = %d", (int)v); CamPhVertChanged(); }
    else if (c >= 785 && c <= 787) ModeSet(c - 785);
    else if (c == 788) FindCmd();
    else if (c == 789) PinCmd();
    else if (c == 782 && !InterlockedExchange(&regBusy, 1)) {
        HANDLE h = CreateThread(NULL, 0, RegThread, NULL, 0, NULL);
        if (h) CloseHandle(h); else regBusy = 0;
    }
}
}   // namespace PhoneNs
static void PhSync(void) { PhoneNs::Sync(); }
static void PhVertToggle(void) { PhoneNs::Cmd(780); }
static void PhMenuFill(HMENU m) { PhoneNs::Fill(m); }
static void PhMenuCmd(int c) { PhoneNs::Cmd(c); }

static int g_nav[8], g_navN;                                  // путь к пункту: номера (без разделителей) по уровням
static BOOL FindPath(HMENU m, UINT id, int depth) {            // ищет пункт id в дереве меню
    int n = GetMenuItemCount(m), k = 0;
    for (int i = 0; i < n && depth < 8; i++) {
        MENUITEMINFOW mi; memset(&mi, 0, sizeof mi); mi.cbSize = sizeof mi; mi.fMask = MIIM_ID | MIIM_SUBMENU | MIIM_FTYPE;
        if (!GetMenuItemInfoW(m, i, TRUE, &mi)) continue;
        if (mi.fType & MFT_SEPARATOR) continue;
        g_nav[depth] = k++;
        if (mi.hSubMenu) { if (FindPath(mi.hSubMenu, id, depth + 1)) return TRUE; }
        else if (mi.wID == id) { g_navN = depth + 1; return TRUE; }
    }
    return FALSE;
}
static void NavKey(WORD vk) {
    keybd_event((BYTE)vk, 0, KEYEVENTF_EXTENDEDKEY, 0);
    keybd_event((BYTE)vk, 0, KEYEVENTF_EXTENDEDKEY | KEYEVENTF_KEYUP, 0);
}
static void NavRun(void) {                                      // клавишами проходим к пункту, как после ручного открытия
    for (int d = 0; d < g_navN; d++) {
        if (d) NavKey(VK_RIGHT);
        for (int i = 0; i < g_nav[d] + (d == 0); i++) NavKey(VK_DOWN);
    }
}
/* ---------- календарь: окно «месяц», редактор события, быстрый ввод. Ядро - calendar.h, логика вида - calview.h, проверка - tests\run.cmd ---------- */
// Одно окно на программу, всё рисуется самим DKeys (GDI, буфер в памяти). События - memory\calendar\<источник>.ics (источник local - local.ics).
// Выбранный день sel задаёт и показанный месяц; мини-месяц слева листается отдельно и возвращается к основному при любой навигации.
// Любое изменение: Cal::Touch, сразу запись файла источника (SaveSrc), перестройка вида. Диалоги (редактор, удаление) - свои, модальные, только из главного потока.
static void CalHookEv(int kind, const Cal::Event *e);                           // скрипты по событию (0 OnReminder, 1 OnCreate, 2 OnChange), см. CalAct
static void CalHookAt(int kind, const Cal::Event *e, Cal::I64 sw, Cal::I64 ew);
namespace CalNs {
using namespace CalView;
struct Geo { RECT vw[4], panel, head, tgl, prev, next, tod, add, dm, dy, title, wd, grid, qbox, qlab, qedit, mPrev, mNext, mTitle, mWd, mGrid, srcHdr, src[8], hid, rem, sst, sbtn, cbtn; int wnW, mcw, mrh; };
static HWND hw, hQuick; static WNDPROC quickOld; static HBRUSH hbrQ; static RECT lastQ;
static Cal::Store st; static Cal::OccList ol; static DayLists dl; static I64 *locStart;      // locStart[i] - начало вхождения i в местном времени
static int dpi = 96, mY, mM, wheelAcc, selEv = -1; static BOOL dark, placing; static HFONT fN, fB, fT, fS;     // selEv - выбранное событие (индекс в st) в выбранном дне
static I64 sel, today, first; static Geo G;
static I64 *locEnd;                                           // locEnd[i] - конец вхождения i в местном времени
struct TG { int gx, gw, ncol, tTop, tBot, hh, adTop, adBot; };      // геометрия видов «неделя» и «день»
struct TB { RECT r; int occ, day; BOOL ad; };                        // блок на экране (occ -1 - заголовок дня списка); day - номер дня от first
static TB *tb; static int ntb, tbCap, tsc, lsc; static BOOL needScroll = TRUE;      // tsc, lsc - прокрутка сетки и списка, пикс.
static int dOcc = -1, dMode; static BOOL dMoved; static I64 dRaw0, dS0, dE0, dS, dE; static POINT dP0;      // перетаскивание блока: вхождение, 0 перенос / 1 длительность, исходные и новые местные секунды

static int Sc(int v) { return MulDiv(v, dpi, 96); }
static RECT Mk(int l, int t, int r, int b) { RECT x = {l, t, r, b}; return x; }
static void Inv(void) { if (hw) InvalidateRect(hw, NULL, FALSE); }
static int SrcOf(const Cal::Event *e) {                       // индекс источника события (без источника - local), -1 - неизвестный
    if (!e->source) return 0;
    for (int i = 0; i < g_ncalSrc; i++) if (!lstrcmpiW(g_calSrc[i].id, e->source)) return i;
    return -1;
}
static int SrcIdx(const wchar_t *id) { for (int i = 0; i < g_ncalSrc; i++) if (!lstrcmpiW(g_calSrc[i].id, id)) return i; return -1; }
static const wchar_t *SrcName(int i) { return i == 0 ? Tr(L_CAL_LOCAL) : g_calSrc[i].id; }
static int DefSrc(void) { int i = g_calDefSrc[0] ? SrcIdx(g_calDefSrc) : 0; return i < 0 ? 0 : i; }
static BOOL ShowEv(const Cal::Event *e) { int i = SrcOf(e); return i < 0 || g_calSrc[i].show; }
static COLORREF ColOf(const Cal::Event *e) { int i = SrcOf(e); return g_calSrc[i < 0 ? 0 : i].col; }
static COLORREF OnCol(COLORREF c) { int l = (GetRValue(c) * 299 + GetGValue(c) * 587 + GetBValue(c) * 114) / 1000; return l > 150 ? RGB(20, 20, 20) : RGB(255, 255, 255); }
static COLORREF Mix(COLORREF a, COLORREF b, int pa) { return RGB((GetRValue(a) * pa + GetRValue(b) * (100 - pa)) / 100, (GetGValue(a) * pa + GetGValue(b) * (100 - pa)) / 100, (GetBValue(a) * pa + GetBValue(b) * (100 - pa)) / 100); }
static void Item(const wchar_t *list, int idx, wchar_t *out, int cap) {      // idx-й элемент списка через запятую (названия месяцев и дней - в одном тексте Tr)
    const wchar_t *p = list;
    for (; idx > 0 && *p; idx--) { while (*p && *p != L',') p++; if (*p) p++; }
    int n = 0; while (p[n] && p[n] != L',' && n < cap - 1) { out[n] = p[n]; n++; }
    out[n] = 0;
}
static HFONT Font(int pt, int wt) { return CreateFontW(-MulDiv(pt, dpi, 72), 0, 0, 0, wt, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI"); }
static void MakeFonts(void) {
    HFONT *f[4] = {&fN, &fB, &fT, &fS};
    for (int i = 0; i < 4; i++) if (*f[i]) DeleteObject(*f[i]);
    fN = Font(9, FW_NORMAL); fB = Font(9, FW_SEMIBOLD); fT = Font(15, FW_SEMIBOLD); fS = Font(8, FW_NORMAL);
}
static void DarkTitle(HWND h) {                               // тёмный заголовок окна (Windows 10 20H1+); dwmapi подгружается на лету, чтобы не раздувать импорт
    HMODULE m = LoadLibraryW(L"dwmapi.dll"); if (!m) return;
    typedef HRESULT (WINAPI *Fn)(HWND, DWORD, LPCVOID, DWORD);
    Fn f = (Fn)GetProcAddress(m, "DwmSetWindowAttribute"); BOOL v = dark;
    if (f) f(h, 20, &v, sizeof v);
}
static void MakeQBrush(void) { if (hbrQ) DeleteObject(hbrQ); hbrQ = CreateSolidBrush((dark ? ::kDark : ::kLight).hdr); }

/* данные */
static void Cleanup(void) { Cal::StoreFree(&st); Cal::OccFree(&ol); DaysFree(&dl); Free(locStart); locStart = NULL; Free(locEnd); locEnd = NULL; Free(tb); tb = NULL; ntb = tbCap = 0; dOcc = -1; selEv = -1; }
static void SrcFile(const wchar_t *id, const wchar_t *ext, wchar_t *p) {      // memory\calendar\<источник><ext>; двоеточие профиля в имени файла - тильда
    wchar_t rel[64]; lstrcpyW(rel, L"calendar\\"); int n = lstrlenW(rel);
    for (int i = 0; id[i] && n < 50; i++) rel[n++] = id[i] == L':' ? L'~' : id[i];
    rel[n] = 0; Cat(rel, 64, ext); MemPath(p, rel);
}
static void SrcPath(const wchar_t *id, wchar_t *p) { SrcFile(id, L".ics", p); }
static void SyncSoon(int si);
static void SaveSrcS(const Cal::Store *S, const wchar_t *id) { // записать файл источника из хранилища S (неизвестные источники, в том числе demo, не пишутся)
    if (!id || SrcIdx(id) < 0) return;
    wchar_t p[MAX_PATH]; SrcPath(id, p);
    if (!Cal::SaveFile(S, p, id)) Toast(Tr(L_CAL_SAVEFAIL));
    RemDirty();                                                // напоминания перечитают файлы
    SyncSoon(SrcIdx(id));                                      // подключённый источник - отправить правку через 3 с
}
static void SaveSrc(const wchar_t *id) { SaveSrcS(&st, id); }
static void Load(void) {
    Cal::StoreFree(&st); selEv = -1;
    for (int i = 0; i < g_ncalSrc; i++) { wchar_t p[MAX_PATH]; SrcPath(g_calSrc[i].id, p); Cal::LoadFile(&st, p, g_calSrc[i].id); }
    if (g_calDemo) DemoFill(&st, today);                      // [Calendar] Demo=1: тестовые события (источник demo) только в памяти
}
static void Rebuild(void) {                                   // события видимой сетки по дням
    Cal::OccFree(&ol); DaysFree(&dl); Free(locStart); locStart = NULL; Free(locEnd); locEnd = NULL;
    if (dOcc >= 0) { dOcc = -1; dMoved = FALSE; if (GetCapture() == hw) ReleaseCapture(); }
    int y, m, d; Cal::CivilFromDays(sel, &y, &m, &d);
    if (g_calView == 0) first = GridStart(y, m, g_calWs);
    else if (g_calView == 1) { int wd = Cal::Weekday(sel); first = sel - (g_calWs ? (wd + 1) % 7 : wd); }
    else first = sel;
    I64 a, b; Range(first, GRID, &a, &b);
    Cal::Query(&st, a, b, &ol, g_calHid);
    BuildDays(&st, &ol, first, ShowEv, &dl);
    locStart = (I64 *)Alloc((ol.n + 1) * sizeof(I64));
    locEnd = (I64 *)Alloc((ol.n + 1) * sizeof(I64));
    for (int i = 0; i < ol.n; i++) { locStart[i] = ol.a[i].allDay ? ol.a[i].wall : Cal::UtcToWall(ol.a[i].s, L""); locEnd[i] = ol.a[i].allDay ? ol.a[i].wall + 86400 : Cal::UtcToWall(ol.a[i].e, L""); }
}
static void SetSel(I64 d) { sel = d; selEv = -1; int y, m, dd; Cal::CivilFromDays(d, &y, &m, &dd); mY = y; mM = m; Rebuild(); Inv(); }
static void GoMonth(int n) { SetSel(ShiftMonths(sel, n)); }
static void SelDay(I64 d) {                                   // выбрать день без перестройки (в пределах показанного)
    if (g_calView == 3) return;
    sel = d; selEv = -1; int y, m, dd; Cal::CivilFromDays(d, &y, &m, &dd); mY = y; mM = m; Inv();
}
static void GoNav(int dir) { if (g_calView == 0) GoMonth(dir); else SetSel(sel + dir * (g_calView == 2 ? 1 : 7)); }
static void SetView(int v) {
    static const wchar_t *const nm[4] = {L"month", L"week", L"day", L"list"};
    if (v < 0 || v > 3 || v == g_calView) return;
    g_calView = v; IniSet(L"Calendar", L"View", nm[v]); needScroll = TRUE; lsc = 0; SetSel(sel);
}
static void GoToday(void) { today = TodayLocal(); SetSel(today); }
static I64 LocalDay(const Cal::Event &e) {                    // день начала события в местном времени
    if (e.allDay) return Cal::FloorDiv(e.start, 86400);
    return Cal::FloorDiv(Cal::UtcToWall(Cal::WallToUtc(e.start, e.tzid ? e.tzid : L""), L""), 86400);
}

/* ---------- синхронизация: хост (договор провайдера - calendars\README.md, слияние - calsync.h, проверка - tests\run.cmd) ---------- */
// Главный поток собирает задание (PushBuild), фоновый поток только запускает скрипт (SyncIO), результат приходит сообщением WM_APP_SYNC и применяется
// в главном потоке: в хранилище открытого окна или во временное из файла источника. Одновременно идёт один скрипт; сбой источника другие не останавливает.
// Состояние источника: memory\calendar\<источник>.sync (курсор и время последней удачи), журнал - memory\calendar\sync.log. Пауза после неудач растёт вдвое (до часа).
struct SyState { wchar_t id[24]; wchar_t *cursor; I64 okAt, retryAt; int fails; BOOL loaded, err; wchar_t errText[240]; };
struct SyJob { Cal::SyncJob j; Cal::SyncOut o; Cal::Script sc; wchar_t id[24]; };
static SyState sy[16]; static int nsy;
static volatile LONG syRun; static SyJob *syDone; static unsigned syQ, sySoon, syRepush; static BOOL syManual, syDid; static wchar_t syErr[300];
static BOOL Busy(void);
static void Refresh(void);
static BOOL BusyUI(void) { return Busy() || g_menuOpen; }
static SyState *SyOf(const wchar_t *id) {
    for (int i = 0; i < nsy; i++) if (!lstrcmpiW(sy[i].id, id)) return &sy[i];
    SyState *s = &sy[nsy < 16 ? nsy++ : 15]; memset(s, 0, sizeof *s); lstrcpynW(s->id, id, 24); return s;
}
static void SyDir(void) { wchar_t d[MAX_PATH]; MemPath(d, L"calendar"); CreateDirectoryW(d, NULL); }
static void SyLoad(SyState *s) {
    if (s->loaded) return; s->loaded = TRUE;
    wchar_t p[MAX_PATH]; SrcFile(s->id, L".sync", p); DWORD sz = 0; BYTE *raw = ReadAll(p, &sz);
    if (!raw) return;
    wchar_t *t = FromUtf8((char *)raw, (int)sz); Free(raw); Free(s->cursor); Cal::SyncStateLoad(t, &s->cursor, &s->okAt); Free(t);
}
static void SySave(SyState *s) { SyDir(); wchar_t p[MAX_PATH]; SrcFile(s->id, L".sync", p); wchar_t *t = Cal::SyncStateSave(s->cursor, s->okAt); WriteText(p, t); Free(t); }
static void SyLog(const wchar_t *id, const wchar_t *text) {       // по строке «время [источник] текст»; файл не больше ~256 КБ (старое отрезается)
    if (!text || !*text) return;
    SyDir(); wchar_t p[MAX_PATH], pre[96]; MemPath(p, L"calendar\\sync.log");
    SYSTEMTIME t; GetLocalTime(&t); wsprintfW(pre, L"%04d-%02d-%02d %02d:%02d:%02d [%s] ", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, id);
    Buf b = {0};
    for (const wchar_t *q = text; *q; ) { const wchar_t *e = q; while (*e && *e != L'\n') e++; if (e > q) { BufAdd(&b, pre); BufAdd(&b, q, (int)(e - q)); BufAdd(&b, L"\r\n"); } q = *e ? e + 1 : e; }
    if (!b.p) return;
    int nb = 0; char *add = ToUtf8(b.p, &nb); Free(b.p);
    DWORD old = 0, skip = 0; BYTE *raw = ReadAll(p, &old);
    if (!raw) old = 0;
    if (old + (DWORD)nb > 262144) { skip = old + nb - 131072; if (skip > old) skip = old; while (skip < old && raw[skip] != '\n') skip++; if (skip < old) skip++; }
    BYTE *o = (BYTE *)Alloc(old - skip + nb); if (raw) memcpy(o, raw + skip, old - skip); memcpy(o + (old - skip), add, nb);
    WriteAtomic(p, o, old - skip + nb); Free(o); Free(add); Free(raw);
}
static void SplitId(const wchar_t *id, wchar_t *stem, wchar_t *prof) {      // имя[:профиль]
    int n = 0; while (id[n] && id[n] != L':') n++;
    lstrcpynW(stem, id, n + 1); lstrcpyW(prof, id[n] ? id + n + 1 : L"");
}
static BOOL HasProv(void) { if (g_nUnc) return TRUE; for (int i = 0; i < g_ncalSrc; i++) if (g_calSrc[i].prov) return TRUE; return FALSE; }
static unsigned AllMask(void) { unsigned m = 0; for (int i = 0; i < g_ncalSrc; i++) if (g_calSrc[i].prov && g_calSrc[i].sync) m |= 1u << i; return m; }
static void ErrText(const Cal::SyncStat &r, wchar_t *o, int cap) {
    wchar_t t[300];
    switch (r.errKind) {
    case Cal::SYE_RUN: lstrcpynW(o, Tr(L_CAL_E_RUN), cap); break;
    case Cal::SYE_TIME: lstrcpynW(o, Tr(L_CAL_E_TIME), cap); break;
    case Cal::SYE_EXIT: wsprintfW(t, Tr(L_CAL_E_EXIT), r.errCode, r.errText); lstrcpynW(o, t, cap); break;
    case Cal::SYE_EVT: wsprintfW(t, Tr(L_CAL_E_EVT), r.errText); lstrcpynW(o, t, cap); break;
    default: lstrcpynW(o, Tr(L_CAL_E_BAD), cap);
    }
}
static void StatusText(wchar_t *o, int cap, BOOL *err) {            // строка под списком календарей: идёт | ошибка (красным) | нет источников | когда в последний раз
    wchar_t t[400]; I64 last = 0; BOOL any = FALSE; *err = FALSE; o[0] = 0;
    for (int i = 0; i < g_ncalSrc; i++) {
        if (!g_calSrc[i].prov || !g_calSrc[i].sync) continue;
        any = TRUE; SyState *s = SyOf(g_calSrc[i].id); SyLoad(s);
        if (s->err && !*err) { wsprintfW(t, Tr(L_CAL_S_ERR), g_calSrc[i].id, s->errText); lstrcpynW(o, t, cap); *err = TRUE; }
        if (s->okAt > last) last = s->okAt;
    }
    if (syRun) { *err = FALSE; lstrcpynW(o, Tr(L_CAL_S_BUSY), cap); return; }
    if (*err) return;
    if (!any) { lstrcpynW(o, Tr(L_CAL_S_NONE), cap); return; }
    if (!last) { lstrcpynW(o, Tr(L_CAL_S_NEVER), cap); return; }
    I64 w = Cal::UtcToWall(last, L""); Cal::Tm m = Cal::SecToTm(w); wchar_t tm[40];
    if (Cal::FloorDiv(w, 86400) == today) wsprintfW(tm, L"%02d:%02d", m.h, m.mi); else wsprintfW(tm, L"%02d.%02d %02d:%02d", m.d, m.mo, m.h, m.mi);
    wsprintfW(t, Tr(L_CAL_S_LAST), tm); lstrcpynW(o, t, cap);
}
static Cal::Store *SyStore(Cal::Store *tmp, const wchar_t *id) {    // открытое окно - его хранилище, иначе временное из файла источника
    if (hw) return &st;
    memset(tmp, 0, sizeof *tmp); wchar_t p[MAX_PATH]; SrcPath(id, p); Cal::LoadFile(tmp, p, id); return tmp;
}
static void SyPersist(Cal::Store *S, const wchar_t *id) {           // файл источника без нового запуска синхронизации (SaveSrc запланировал бы её снова)
    SyDir(); wchar_t p[MAX_PATH]; SrcPath(id, p);
    if (!Cal::SaveFile(S, p, id)) Toast(Tr(L_CAL_SAVEFAIL));
    RemDirty();
}
static DWORD WINAPI SyThread(void *a) {
    SyJob *jb = (SyJob *)a; Cal::SyncIO(&jb->j, Cal::ScriptRun, &jb->sc, &jb->o);
    PostMessageW(g_hwnd, WM_APP_SYNC, 0, (LPARAM)jb); return 0;
}
static BOOL SyStartOne(int si) {                                    // собрать задание для источника si и запустить фоновый поток
    const CalSrc &c = g_calSrc[si]; SyState *s = SyOf(c.id); SyLoad(s);
    Cal::Store tmp; Cal::Store *S = SyStore(&tmp, c.id); int n0 = S->n;
    SyJob *jb = (SyJob *)Alloc(sizeof(SyJob)); lstrcpyW(jb->id, c.id);
    Cal::PushBuild(S, c.id, s->cursor ? s->cursor : L"", &jb->j);
    if (S->n != n0) { SyPersist(S, c.id); if (hw) { selEv = -1; Rebuild(); Inv(); } }     // убраны ни разу не отправленные удалённые
    if (!hw) Cal::StoreFree(&tmp);
    wchar_t stem[24], prof[24]; SplitId(c.id, stem, prof);
    lstrcpynW(jb->sc.python, g_python, MAX_PATH); lstrcpynW(jb->sc.dir, g_dir, MAX_PATH); Cat(jb->sc.dir, MAX_PATH, L"calendars\\");
    lstrcpyW(jb->sc.path, jb->sc.dir); Cat(jb->sc.path, MAX_PATH, stem); Cat(jb->sc.path, MAX_PATH, L".py");
    lstrcpynW(jb->sc.profile, prof, 48); jb->sc.timeoutMs = 60000;
    SetEnvironmentVariableW(L"PYTHONIOENCODING", L"utf-8");           // вывод python - UTF-8 независимо от кодовой страницы
    HANDLE h = CreateThread(NULL, 0, SyThread, jb, 0, NULL);
    if (!h) { Cal::JobFree(&jb->j); Free(jb); return FALSE; }
    CloseHandle(h); syRun = TRUE; return TRUE;
}
static void SyCycleEnd(void) {
    BOOL man = syManual; syDid = syManual = FALSE; syRepush = 0;
    if (man) Toast(syErr[0] ? syErr : Tr(L_CAL_T_OK));
    syErr[0] = 0; Inv();
}
static void SyPump(void) {                                          // следующий источник из очереди; пусто - конец цикла
    if (syRun) return;
    if (hw && BusyUI()) { SetTimer(g_hwnd, TID_SYNCD, 400, NULL); return; }
    for (int si = 0; si < g_ncalSrc; si++) {
        if (!(syQ & (1u << si))) continue;
        syQ &= ~(1u << si);
        const CalSrc &c = g_calSrc[si]; if (!c.prov || !c.sync) continue;
        if (!syManual && SyOf(c.id)->retryAt > Cal::NowUtc()) continue;                // пауза после неудач; ручной запуск её игнорирует
        if (SyStartOne(si)) { syDid = TRUE; Inv(); return; }
    }
    if (syDid || syManual) SyCycleEnd();
}
static void SyKick(unsigned mask, BOOL manual) {
    mask &= AllMask();
    if (!mask) { if (manual) Toast(Tr(L_CAL_T_NONE)); return; }
    syQ |= mask; if (manual) syManual = TRUE;
    SyPump();
}
static void SyncSoon(int si) {                                      // правка в подключённом источнике: отправить через 3 с (серия правок склеивается)
    if (g_calSyncMin <= 0 || si < 0 || si >= g_ncalSrc || !g_calSrc[si].prov || !g_calSrc[si].sync || !g_hwnd) return;
    sySoon |= 1u << si; SetTimer(g_hwnd, TID_SYNCQ, 3000, NULL);
}
static void SyApply(SyJob *jb) {                                    // результат фонового запуска: слияние, запись файла, состояние, журнал
    int si = SrcIdx(jb->id);
    if (si >= 0) {
        SyState *s = SyOf(jb->id); Cal::Store tmp; Cal::Store *S = SyStore(&tmp, jb->id); Cal::SyncStat r;
        Cal::SyncApply(S, jb->id, &jb->j, &jb->o, &r);
        BOOL chg = r.pushed || r.added || r.updated || r.removed || r.conflicts;
        if (chg) SyPersist(S, jb->id);
        if (!hw) Cal::StoreFree(&tmp);
        I64 now = Cal::NowUtc(); wchar_t line[300];
        if (r.ok) {
            s->fails = 0; s->retryAt = 0; s->okAt = now; if (r.cursor) { Free(s->cursor); s->cursor = Dup(r.cursor); }
            SySave(s); s->err = r.errKind == Cal::SYE_EVT; s->errText[0] = 0;
            if (s->err) ErrText(r, s->errText, 240);
        } else {
            s->fails++; s->retryAt = now + Cal::Backoff(s->fails); s->err = TRUE; ErrText(r, s->errText, 240);
        }
        if (s->err && !syErr[0]) { wsprintfW(line, Tr(L_CAL_S_ERR), jb->id, s->errText); lstrcpynW(syErr, line, 300); }
        if (r.log.p) SyLog(jb->id, r.log.p);
        if (chg) { wsprintfW(line, L"отправлено %d, получено +%d ~%d -%d", r.pushed, r.added, r.updated, r.removed); SyLog(jb->id, line); }
        if (!r.ok || r.errKind) { wsprintfW(line, L"ошибка: %s", s->errText); SyLog(jb->id, line); }
        if (r.repush && !(syRepush & (1u << si))) { syRepush |= 1u << si; syQ |= 1u << si; }      // победила местная версия - отправить ещё раз с новым etag
        if (hw && chg) { selEv = -1; Rebuild(); }
        Cal::StatFree(&r);
    }
    Cal::JobFree(&jb->j); Cal::OutFree(&jb->o); Free(jb);
    Inv();
}
static void SyFinish(void) {                                        // применить пришедшее; пока открыт диалог или меню - подождать (индексы событий в них)
    if (!syDone) return;
    if (hw && BusyUI()) { SetTimer(g_hwnd, TID_SYNCD, 400, NULL); return; }
    SyJob *jb = syDone; syDone = NULL; SyApply(jb); syRun = FALSE; SyPump();
}
static void SyReload(void) {                                        // после «Перечитать настройки»: источники могли смениться
    syQ = sySoon = 0; KillTimer(g_hwnd, TID_SYNCQ);
    if (g_calSyncMin > 0) SetTimer(g_hwnd, TID_SYNC, (UINT)(g_calSyncMin > 1440 ? 1440 : g_calSyncMin) * 60000, NULL); else KillTimer(g_hwnd, TID_SYNC);
}
static void SyStart(void) { SyReload(); if (g_calSyncMin > 0) { sySoon = AllMask(); SetTimer(g_hwnd, TID_SYNCQ, 20000, NULL); } }     // при запуске - один раз через 20 с
static void SyTimer(UINT id) {
    if (id == TID_SYNC) SyKick(AllMask(), FALSE);
    else if (id == TID_SYNCQ) { KillTimer(g_hwnd, TID_SYNCQ); unsigned m = sySoon; sySoon = 0; SyKick(m, FALSE); }
    else if (id == TID_SYNCD) { KillTimer(g_hwnd, TID_SYNCD); if (syDone) SyFinish(); else SyPump(); }
}
static DWORD WINAPI SetupWait(void *a) { WaitForSingleObject((HANDLE)a, INFINITE); CloseHandle((HANDLE)a); PostMessageW(g_hwnd, WM_APP_SETUP, 0, 0); return 0; }
static void ConnectId(const wchar_t *id);
static void Connect(int si) {                                       // «Подключить…»: скрипт setup в своей консоли; когда она закроется - источники ищутся заново и идёт синхронизация
    if (si < 0 || si >= g_ncalSrc || !g_calSrc[si].prov) return;
    ConnectId(g_calSrc[si].id);
}
static void ConnectId(const wchar_t *id) {
    wchar_t stem[24], prof[24], dir[MAX_PATH], script[MAX_PATH]; SplitId(id, stem, prof);
    lstrcpynW(dir, g_dir, MAX_PATH); Cat(dir, MAX_PATH, L"calendars\\"); lstrcpyW(script, dir); Cat(script, MAX_PATH, stem); Cat(script, MAX_PATH, L".py");
    Buf c = {0}; BufAdd(&c, L"cmd.exe /d /c \"chcp 65001 >nul & \""); BufAdd(&c, g_python); BufAdd(&c, L"\" \""); BufAdd(&c, script); BufAdd(&c, L"\" setup");
    if (prof[0]) { BufAdd(&c, L" --profile \""); BufAdd(&c, prof); BufAdd(&c, L"\""); }
    BufAdd(&c, L" & echo. & pause\"");
    SetEnvironmentVariableW(L"PYTHONIOENCODING", L"utf-8");
    STARTUPINFOW si2; PROCESS_INFORMATION pi; memset(&si2, 0, sizeof si2); si2.cb = sizeof si2;
    if (CreateProcessW(NULL, c.p, NULL, NULL, FALSE, 0, NULL, dir, &si2, &pi)) {
        CloseHandle(pi.hThread);
        HANDLE t = CreateThread(NULL, 0, SetupWait, pi.hProcess, 0, NULL);
        if (t) CloseHandle(t); else CloseHandle(pi.hProcess);
    } else { wchar_t m[200]; wsprintfW(m, Tr(L_T_PYFAIL), g_python); Toast(m); }
    Free(c.p);
}
static void PickYM(int y, int m) {                                    // перейти к месяцу/году, день по возможности сохраняется
    int cy, cm, cd; Cal::CivilFromDays(sel, &cy, &cm, &cd); if (y < 1900) y = 1900; if (y > 2999) y = 2999;
    int dim = Cal::DaysInMonth(y, m); SetSel(Cal::DaysFromCivil(y, m, cd > dim ? dim : cd));
}
static void DropMenu(BOOL year) {                                     // выпадающий список месяцев или лет под кнопкой
    int y, m, d; Cal::CivilFromDays(sel, &y, &m, &d); HMENU mn = CreatePopupMenu();
    if (!year) { for (int i = 0; i < 12; i++) { wchar_t t[24]; Item(Tr(L_CAL_MONTHS), i, t, 24); AppendMenuW(mn, MF_STRING | (i == m - 1 ? MF_CHECKED : 0), 200 + i, t); } }
    else {
        for (int k = -7; k <= 7; k++) { wchar_t t[12]; wsprintfW(t, L"%d", y + k); AppendMenuW(mn, MF_STRING | (k == 0 ? MF_CHECKED : 0), 300 + k + 7, t); }
        AppendMenuW(mn, MF_SEPARATOR, 0, NULL); AppendMenuW(mn, MF_STRING, 299, Tr(L_CAL_YEARIN));
    }
    const RECT &b = year ? G.dy : G.dm; POINT p = {b.left, b.bottom}; ClientToScreen(hw, &p); g_menuOpen = TRUE;
    int c = TrackPopupMenu(mn, TPM_RETURNCMD | TPM_RIGHTBUTTON, p.x, p.y, 0, hw, NULL); g_menuOpen = FALSE; DestroyMenu(mn);
    if (c >= 200 && c < 212) PickYM(y, c - 200 + 1);
    else if (c >= 300 && c < 315) PickYM(y + c - 307, m);
    else if (c == 299) {
        wchar_t cur[12]; wsprintfW(cur, L"%d", y); g_edLine = TRUE; wchar_t *s = EditDialog(Tr(L_CAL_YEARIN_T), cur); g_edLine = FALSE;
        int v = s ? ToInt(s) : 0; Free(s); if (v >= 1900 && v <= 2999) PickYM(v, m);
    }
}
static void ConnectMenu(int x, int y) {                             // кнопка «Подключить…»: один скрипт - сразу, несколько - выбор
    int one = -1, n = g_nUnc; for (int i = 0; i < g_ncalSrc; i++) if (g_calSrc[i].prov) { one = i; n++; }
    if (n == 1 && one >= 0) { Connect(one); return; }
    if (n == 1) { ConnectId(g_calUnc[0]); return; }
    HMENU m = CreatePopupMenu(); for (int i = 0; i < g_ncalSrc; i++) if (g_calSrc[i].prov) AppendMenuW(m, MF_STRING, 100 + i, g_calSrc[i].id);
    for (int i = 0; i < g_nUnc; i++) AppendMenuW(m, MF_STRING, 200 + i, g_calUnc[i]);
    POINT p = {x, y}; ClientToScreen(hw, &p); g_menuOpen = TRUE;
    int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON, p.x, p.y, 0, hw, NULL); g_menuOpen = FALSE; DestroyMenu(m);
    if (cmd >= 200) ConnectId(g_calUnc[cmd - 200]); else if (cmd >= 100) Connect(cmd - 100);
}
static void PickColor(int si) {
    static COLORREF cust[16]; CHOOSECOLORW cc; memset(&cc, 0, sizeof cc);
    cc.lStructSize = sizeof cc; cc.hwndOwner = hw; cc.rgbResult = g_calSrc[si].col; cc.lpCustColors = cust; cc.Flags = CC_RGBINIT | CC_FULLOPEN;
    g_menuOpen = TRUE; BOOL ok = ChooseColorW(&cc); g_menuOpen = FALSE;
    if (!ok || si >= g_ncalSrc) return;
    g_calSrc[si].col = cc.rgbResult;
    wchar_t k[40] = L"Color.", v[16]; Cat(k, 40, g_calSrc[si].id); wsprintfW(v, L"%02X%02X%02X", GetRValue(cc.rgbResult), GetGValue(cc.rgbResult), GetBValue(cc.rgbResult));
    IniSet(L"Calendar", k, v); Rebuild(); Inv();
}
static void SrcMenu(int si, int x, int y) {                         // правая кнопка на источнике в списке слева
    HMENU m = CreatePopupMenu(); const CalSrc &c = g_calSrc[si];
    if (c.prov && c.sync) AppendMenuW(m, MF_STRING, 1, Tr(L_CAL_SYNC));
    if (c.prov) AppendMenuW(m, MF_STRING, 2, Tr(L_CAL_CONN));
    AppendMenuW(m, MF_STRING, 3, Tr(L_CAL_M_COLOR));
    POINT p = {x, y}; ClientToScreen(hw, &p); g_menuOpen = TRUE;
    int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON, p.x, p.y, 0, hw, NULL); g_menuOpen = FALSE; DestroyMenu(m);
    if (cmd == 1) SyKick(1u << si, TRUE); else if (cmd == 2) Connect(si); else if (cmd == 3) PickColor(si);
}

/* раскладка */
static void Layout(int W, int H) {
    int pad = Sc(10), pw = g_calPanel ? Sc(232) : 0, hh = Sc(54), bs = Sc(32), by = (hh - bs) / 2, mx = pw;
    G.panel = Mk(0, 0, pw, H); G.head = Mk(mx, 0, W, hh);
    G.tgl = Mk(mx + pad, by, mx + pad + bs, by + bs);
    G.prev = Mk(G.tgl.right + Sc(12), by, G.tgl.right + Sc(12) + bs, by + bs);
    G.tod = Mk(G.prev.right + Sc(4), by, G.prev.right + Sc(4) + Sc(74), by + bs);
    G.next = Mk(G.tod.right + Sc(4), by, G.tod.right + Sc(4) + bs, by + bs);
    G.add = Mk(W - pad - Sc(104), by, W - pad, by + bs);
    for (int i = 0; i < 4; i++) G.vw[i] = Mk(G.add.left - Sc(12) - (4 - i) * Sc(56), by, G.add.left - Sc(12) - (3 - i) * Sc(56), by + bs);
    G.dm = Mk(G.next.right + Sc(16), by, G.next.right + Sc(16) + Sc(104), by + bs);
    G.dy = Mk(G.dm.right + Sc(6), by, G.dm.right + Sc(6) + Sc(66), by + bs);
    G.title = Mk(G.dy.right + Sc(14), 0, G.vw[0].left - Sc(8), hh);
    G.wnW = g_calWkn ? Sc(34) : 0;
    G.qbox = Mk(mx + pad, H - pad - Sc(34), W - pad, H - pad);
    G.qlab = Mk(G.qbox.left + Sc(10), G.qbox.top, G.qbox.left + Sc(10) + Sc(64), G.qbox.bottom);
    G.qedit = Mk(G.qlab.right, G.qbox.top + Sc(8), G.qbox.right - Sc(10), G.qbox.bottom - Sc(8));
    G.wd = Mk(mx + pad, hh, W - pad, hh + Sc(26));
    G.grid = Mk(mx + pad, G.wd.bottom, W - pad, G.qbox.top - Sc(8));
    int x0 = pad, x1 = pw - pad, y = pad; G.mcw = (x1 - x0) / 7; G.mrh = Sc(26);
    G.mNext = Mk(x1 - Sc(28), y, x1, y + Sc(28)); G.mPrev = Mk(G.mNext.left - Sc(28), y, G.mNext.left, y + Sc(28));
    G.mTitle = Mk(x0 + Sc(4), y, G.mPrev.left, y + Sc(28));
    G.mWd = Mk(x0, y + Sc(32), x0 + G.mcw * 7, y + Sc(52));
    G.mGrid = Mk(x0, G.mWd.bottom, x0 + G.mcw * 7, G.mWd.bottom + G.mrh * 6);
    G.srcHdr = Mk(x0 + Sc(4), G.mGrid.bottom + Sc(20), x1, G.mGrid.bottom + Sc(44));
    for (int i = 0; i < g_ncalSrc && i < 8; i++) G.src[i] = Mk(x0, G.srcHdr.bottom + i * Sc(30), x1, G.srcHdr.bottom + (i + 1) * Sc(30));
    int ns = g_ncalSrc < 8 ? g_ncalSrc : 8; G.hid = Mk(x0, G.srcHdr.bottom + ns * Sc(30) + Sc(8), x1, G.srcHdr.bottom + ns * Sc(30) + Sc(38));
    G.rem = Mk(x0, G.hid.bottom, x1, G.hid.bottom + Sc(30));
    G.sst = Mk(x0 + Sc(4), G.rem.bottom + Sc(8), x1, G.rem.bottom + Sc(46));                     // состояние синхронизации и две кнопки под списком календарей
    G.sbtn = Mk(x0, G.sst.bottom + Sc(2), x1, G.sst.bottom + Sc(32)); G.cbtn = Mk(x0, G.sbtn.bottom + Sc(4), x1, G.sbtn.bottom + Sc(34));
    if (hQuick && !EqualRect(&G.qedit, &lastQ)) { lastQ = G.qedit; MoveWindow(hQuick, G.qedit.left, G.qedit.top, G.qedit.right - G.qedit.left, G.qedit.bottom - G.qedit.top, TRUE); }
}
static void Lay(void) { RECT c; GetClientRect(hw, &c); Layout(c.right, c.bottom); }
static void CellRc(int i, RECT *r) {                          // клетка i (0..41) сетки месяца
    int gx = G.wd.left + G.wnW, gw = G.wd.right - gx, gh = G.grid.bottom - G.grid.top, c = i % 7, row = i / 7;
    r->left = gx + c * gw / 7; r->right = gx + (c + 1) * gw / 7; r->top = G.grid.top + row * gh / 6; r->bottom = G.grid.top + (row + 1) * gh / 6;
}
static RECT PlusRc(const RECT &r) { return Mk(r.right - Sc(26), r.top + Sc(3), r.right - Sc(4), r.top + Sc(3) + Sc(22)); }   // «+» в правом верхнем углу клетки месяца: новое событие
static int CellAt(int x, int y) { POINT p = {x, y}; for (int i = 0; i < GRID; i++) { RECT r; CellRc(i, &r); if (PtInRect(&r, p)) return i; } return -1; }
static void CellPlates(int i, const RECT &r, int *y0, int *shown, int *cnt) {      // где начинаются плашки клетки, сколько показано из cnt (остальные - «+N ещё»)
    int ph = Sc(18), gap = Sc(2); *cnt = dl.off[i + 1] - dl.off[i]; *y0 = r.top + Sc(31);
    int avail = (r.bottom - Sc(3) - *y0) / (ph + gap);
    *shown = *cnt <= avail ? *cnt : (avail > 0 ? avail - 1 : 0);
}
static int PlateAt(int x, int y, int *cell) {                 // индекс события (в st) под курсором или -1; в *cell - клетка
    int c = CellAt(x, y); *cell = c; if (c < 0) return -1;
    RECT r; CellRc(c, &r); int y0, shown, cnt; CellPlates(c, r, &y0, &shown, &cnt);
    if (y < y0 || x < r.left + Sc(3) || x >= r.right - Sc(3)) return -1;
    int k = (y - y0) / (Sc(18) + Sc(2)); if (k >= shown) return -1;
    return ol.a[dl.items[dl.off[c] + k]].ev;
}

/* рисование */
static void Fill(HDC dc, const RECT &r, COLORREF c) { SetBkColor(dc, c); ExtTextOutW(dc, 0, 0, ETO_OPAQUE, &r, NULL, 0, NULL); }
static void Txt(HDC dc, const wchar_t *s, RECT r, COLORREF c, UINT fl) { SetTextColor(dc, c); DrawTextW(dc, s, -1, &r, fl | DT_NOPREFIX | DT_SINGLELINE); }
static void Round(HDC dc, const RECT &r, COLORREF c, int rad, BOOL ell) {
    HBRUSH b = CreateSolidBrush(c); HGDIOBJ ob = SelectObject(dc, b), op = SelectObject(dc, GetStockObject(NULL_PEN));
    if (ell) Ellipse(dc, r.left, r.top, r.right + 1, r.bottom + 1); else RoundRect(dc, r.left, r.top, r.right + 1, r.bottom + 1, rad, rad);
    SelectObject(dc, op); SelectObject(dc, ob); DeleteObject(b);
}
static void Chev(HDC dc, const RECT &r, int dir, COLORREF c) {      // стрелка ‹ (dir -1) или › (dir 1)
    HPEN p = CreatePen(PS_SOLID, Sc(2) > 1 ? Sc(2) : 1, c); HGDIOBJ op = SelectObject(dc, p);
    int cx = (r.left + r.right) / 2, cy = (r.top + r.bottom) / 2, a = Sc(5);
    MoveToEx(dc, cx - dir * a / 2, cy - a, NULL); LineTo(dc, cx + dir * a / 2, cy); LineTo(dc, cx - dir * a / 2, cy + a + 1);
    SelectObject(dc, op); DeleteObject(p);
}
static void Tick(HDC dc, const RECT &bx, COLORREF c) {              // галочка в квадрате
    int cy = (bx.top + bx.bottom) / 2; HPEN p = CreatePen(PS_SOLID, Sc(2) > 1 ? Sc(2) : 1, c); HGDIOBJ op = SelectObject(dc, p);
    MoveToEx(dc, bx.left + Sc(4), cy, NULL); LineTo(dc, bx.left + Sc(7), cy + Sc(3)); LineTo(dc, bx.left + Sc(12), cy - Sc(3));
    SelectObject(dc, op); DeleteObject(p);
}
static void Button(HDC dc, const Pal &P, const RECT &r) { Round(dc, r, P.bd, Sc(8), FALSE); RECT i = r; InflateRect(&i, -1, -1); Round(dc, i, P.hdr, Sc(8), FALSE); }
static void MonthTitle(wchar_t *out, int y, int m) { wchar_t mn[24]; Item(Tr(L_CAL_MONTHS), m - 1, mn, 24); wsprintfW(out, L"%s %d", mn, y); }

static void PaintCheck(HDC dc, const Pal &P, const RECT &r, BOOL on, const wchar_t *text) {
    int cy = (r.top + r.bottom) / 2; RECT bx = Mk(r.left + Sc(6), cy - Sc(8), r.left + Sc(22), cy + Sc(8));
    Round(dc, bx, on ? P.acc : P.bd, Sc(4), FALSE);
    if (on) Tick(dc, bx, OnCol(P.acc)); else { RECT in = bx; InflateRect(&in, -Sc(2), -Sc(2)); Round(dc, in, P.hdr, Sc(2), FALSE); }
    RECT tr = Mk(bx.right + Sc(10), r.top, r.right, r.bottom); SelectObject(dc, fN); Txt(dc, text, tr, P.fg, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
}
static void PaintMini(HDC dc, const Pal &P) {
    Fill(dc, G.panel, P.hdr);
    RECT ln = Mk(G.panel.right - 1, 0, G.panel.right, G.panel.bottom); Fill(dc, ln, P.bd);
    wchar_t t[48]; MonthTitle(t, mY, mM);
    SelectObject(dc, fB); Txt(dc, t, G.mTitle, P.fg, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
    Chev(dc, G.mPrev, -1, P.fg); Chev(dc, G.mNext, 1, P.fg);
    SelectObject(dc, fS);
    for (int c = 0; c < 7; c++) {
        wchar_t n[16]; Item(Tr(L_CAL_DAYS), (c + (g_calWs ? 6 : 0)) % 7, n, 16);
        RECT r = Mk(G.mWd.left + c * G.mcw, G.mWd.top, G.mWd.left + (c + 1) * G.mcw, G.mWd.bottom); Txt(dc, n, r, P.dim, DT_CENTER | DT_VCENTER);
    }
    I64 g0 = GridStart(mY, mM, g_calWs);
    for (int i = 0; i < GRID; i++) {
        int y, m, d; I64 day = g0 + i; Cal::CivilFromDays(day, &y, &m, &d);
        RECT r = Mk(G.mGrid.left + (i % 7) * G.mcw, G.mGrid.top + (i / 7) * G.mrh, G.mGrid.left + (i % 7 + 1) * G.mcw, G.mGrid.top + (i / 7 + 1) * G.mrh);
        RECT c = r; InflateRect(&c, -Sc(2), -Sc(1));
        COLORREF fg = m != mM ? P.dim : P.fg;
        if (g_calView == 1 && day >= first && day < first + 7) { RECT wr = r; if (day == first) wr.left += Sc(2); if (day == first + 6) wr.right -= Sc(2); InflateRect(&wr, 0, -Sc(1)); Fill(dc, wr, P.sel); }
        if (day == sel && g_calView != 1) Round(dc, c, P.sel, Sc(8), FALSE);
        if (day == today) { int s = c.bottom - c.top, cx = (c.left + c.right) / 2; RECT e = Mk(cx - s / 2, c.top, cx - s / 2 + s, c.bottom); Round(dc, e, P.acc, 0, TRUE); fg = RGB(255, 255, 255); }
        wsprintfW(t, L"%d", d); SelectObject(dc, day == today ? fB : fN); Txt(dc, t, r, fg, DT_CENTER | DT_VCENTER);
    }
    SelectObject(dc, fB); Txt(dc, Tr(L_CAL_CALS), G.srcHdr, P.dim, DT_LEFT | DT_VCENTER);
    for (int i = 0; i < g_ncalSrc && i < 8; i++) {
        const CalSrc &s = g_calSrc[i]; const RECT &row = G.src[i]; int cy = (row.top + row.bottom) / 2;
        RECT bx = Mk(row.left + Sc(6), cy - Sc(8), row.left + Sc(22), cy + Sc(8));
        Round(dc, bx, s.col, Sc(4), FALSE);
        if (s.show) Tick(dc, bx, OnCol(s.col));
        else { RECT in = bx; InflateRect(&in, -Sc(2), -Sc(2)); Round(dc, in, P.hdr, Sc(2), FALSE); }
        RECT tr = Mk(bx.right + Sc(10), row.top, row.right, row.bottom);
        const wchar_t *tag = NULL; COLORREF tc = P.dim;                     // справа: не подключён (серым) или ошибка последней синхронизации (красным)
        if (s.prov && !s.sync) tag = Tr(L_CAL_S_OFF); else if (s.prov && SyOf(s.id)->err) { tag = L"!"; tc = dark ? RGB(255, 110, 110) : RGB(200, 40, 40); }
        if (tag) { RECT tg = tr; SelectObject(dc, fS); DrawTextW(dc, tag, -1, &tg, DT_CALCRECT | DT_SINGLELINE | DT_NOPREFIX); int w = tg.right - tg.left; tg = tr; tg.left = tr.right - w - Sc(4); Txt(dc, tag, tg, tc, DT_LEFT | DT_VCENTER); tr.right = tg.left - Sc(4); }
        SelectObject(dc, fN); Txt(dc, SrcName(i), tr, P.fg, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
    }
    PaintCheck(dc, P, G.hid, g_calHid, Tr(L_CAL_SHOWHID));                  // «показывать скрытые», «напоминания»
    PaintCheck(dc, P, G.rem, g_calRem, Tr(L_CAL_R_ON));
    if (HasProv()) {                                                         // состояние синхронизации и кнопки
        wchar_t t[400]; BOOL err; StatusText(t, 400, &err); RECT r = G.sst; SelectObject(dc, fS); SetTextColor(dc, err ? (dark ? RGB(255, 110, 110) : RGB(200, 40, 40)) : P.dim);
        DrawTextW(dc, t, -1, &r, DT_WORDBREAK | DT_END_ELLIPSIS | DT_NOPREFIX);
        Button(dc, P, G.sbtn); SelectObject(dc, fB); Txt(dc, Tr(L_CAL_SYNC), G.sbtn, P.fg, DT_CENTER | DT_VCENTER | DT_END_ELLIPSIS);
        Button(dc, P, G.cbtn); Txt(dc, Tr(L_CAL_CONN), G.cbtn, P.fg, DT_CENTER | DT_VCENTER | DT_END_ELLIPSIS);
    }
}
static void PaintHead(HDC dc, const Pal &P) {
    Button(dc, P, G.tgl);
    for (int i = -1; i <= 1; i++) { int cx = (G.tgl.left + G.tgl.right) / 2, cy = (G.tgl.top + G.tgl.bottom) / 2 + i * Sc(5); RECT l = Mk(cx - Sc(7), cy - 1, cx + Sc(7), cy + 1); Fill(dc, l, P.fg); }
    Button(dc, P, G.prev); Chev(dc, G.prev, -1, P.fg);
    Button(dc, P, G.next); Chev(dc, G.next, 1, P.fg);
    Button(dc, P, G.tod); SelectObject(dc, fB); Txt(dc, Tr(L_CAL_TODAY), G.tod, P.fg, DT_CENTER | DT_VCENTER);
    Button(dc, P, G.add); Txt(dc, Tr(L_CAL_ADD), G.add, P.fg, DT_CENTER | DT_VCENTER);
    static const int vid[4] = {L_CAL_V_MONTH, L_CAL_V_WEEK, L_CAL_V_DAY, L_CAL_V_LIST};
    SelectObject(dc, fB);
    for (int i = 0; i < 4; i++) {
        if (i == g_calView) { Round(dc, G.vw[i], P.acc, Sc(8), FALSE); Txt(dc, Tr(vid[i]), G.vw[i], OnCol(P.acc), DT_CENTER | DT_VCENTER); }
        else { Button(dc, P, G.vw[i]); Txt(dc, Tr(vid[i]), G.vw[i], P.fg, DT_CENTER | DT_VCENTER); }
    }
    int y, m, d; Cal::CivilFromDays(sel, &y, &m, &d); wchar_t t[64]; MonthTitle(t, y, m);
    {                                                                         // выпадающие списки: месяц и год
        wchar_t mn[24], yn[12]; Item(Tr(L_CAL_MONTHS), m - 1, mn, 24); wsprintfW(yn, L"%d", y); SelectObject(dc, fB);
        for (int k = 0; k < 2; k++) {
            const RECT &b = k ? G.dy : G.dm; Button(dc, P, b);
            RECT tr = b; tr.left += Sc(10); tr.right -= Sc(22); Txt(dc, k ? yn : mn, tr, P.fg, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
            RECT ar = b; ar.left = b.right - Sc(24); ar.right -= Sc(4); Txt(dc, L"\u25BE", ar, P.dim, DT_CENTER | DT_VCENTER);
        }
    }
    if (g_calView == 2) { wchar_t dn[16], mn[24]; Item(Tr(L_CAL_DAYS), Cal::Weekday(sel), dn, 16); Item(Tr(L_CAL_MONTHS), m - 1, mn, 24); wsprintfW(t, L"%s, %d %s %d", dn, d, mn, y); }
    else if (g_calView == 1) {
        int y2, m2, d2; wchar_t m1n[24], m2n[24]; Cal::CivilFromDays(first + 6, &y2, &m2, &d2); Cal::CivilFromDays(first, &y, &m, &d);
        Item(Tr(L_CAL_MONTHS), m - 1, m1n, 24); Item(Tr(L_CAL_MONTHS), m2 - 1, m2n, 24);
        if (m == m2) wsprintfW(t, L"%d\u2013%d %s %d", d, d2, m2n, y2); else wsprintfW(t, L"%d %s \u2013 %d %s %d", d, m1n, d2, m2n, y2);
    }
    if (g_calView == 0 || g_calView == 3) return;                              // в месяце и списке заголовок - сами списки
    SelectObject(dc, fT); RECT cr = G.title; DrawTextW(dc, t, -1, &cr, DT_CALCRECT | DT_SINGLELINE | DT_NOPREFIX); if (cr.right - cr.left > G.title.right - G.title.left) SelectObject(dc, fB);      // длинный заголовок - шрифтом поменьше
    Txt(dc, t, G.title, P.fg, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
}
static void Plate(HDC dc, const Pal &P, int occ, I64 day, int x0, int y0, int x1, int ph, BOOL other) {      // плашка события в клетке дня
    const Cal::Occ &o = ol.a[occ]; const Cal::Event &e = st.ev[o.ev]; COLORREF col = ColOf(&e); BOOL hid = e.hidden;
    const wchar_t *s = e.summary && *e.summary ? e.summary : Tr(L_CAL_NOTITLE);
    RECT r = Mk(x0, y0, x1, y0 + ph); SelectObject(dc, fN);
    if (o.allDay) { Round(dc, r, hid ? Mix(col, P.bg, 30) : col, Sc(6), FALSE); r.left += Sc(6); Txt(dc, s, r, hid ? P.dim : OnCol(col), DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS); }
    else {
        int dd = Sc(8); RECT dot = Mk(x0 + Sc(4), y0 + (ph - dd) / 2, x0 + Sc(4) + dd, y0 + (ph - dd) / 2 + dd); Round(dc, dot, hid ? Mix(col, P.bg, 30) : col, 0, TRUE);
        wchar_t t[160]; t[0] = 0; int n = 0;
        if (Cal::FloorDiv(locStart[occ], 86400) == day) { Cal::Tm tm = Cal::SecToTm(locStart[occ]); wsprintfW(t, L"%02d:%02d ", tm.h, tm.mi); n = lstrlenW(t); }
        lstrcpynW(t + n, s, 160 - n);
        r.left += Sc(16); Txt(dc, t, r, other || hid ? P.dim : P.fg, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
    }
    if (o.ev == selEv && day == sel) {                                       // выбранное событие - рамка
        RECT a = Mk(x0 - 1, y0 - 1, x1 + 1, y0 + 1), b = Mk(x0 - 1, y0 + ph - 1, x1 + 1, y0 + ph + 1), c = Mk(x0 - 1, y0, x0 + 1, y0 + ph), d = Mk(x1 - 1, y0, x1 + 1, y0 + ph);
        Fill(dc, a, P.fg); Fill(dc, b, P.fg); Fill(dc, c, P.fg); Fill(dc, d, P.fg);
    }
}
static void PaintGrid(HDC dc, const Pal &P) {
    COLORREF shade = dark ? RGB(24, 24, 24) : RGB(238, 238, 238);
    int vy, vm, vd; Cal::CivilFromDays(sel, &vy, &vm, &vd);
    SelectObject(dc, fB);
    for (int c = 0; c < 7; c++) {
        wchar_t n[16]; Item(Tr(L_CAL_DAYS), (c + (g_calWs ? 6 : 0)) % 7, n, 16); RECT a, r; CellRc(c, &a);
        r = Mk(a.left, G.wd.top, a.right, G.wd.bottom); Txt(dc, n, r, P.dim, DT_CENTER | DT_VCENTER);
    }
    int ph = Sc(18), gap = Sc(2);
    for (int i = 0; i < GRID; i++) {
        RECT r; CellRc(i, &r); I64 day = first + i; int y, m, d; Cal::CivilFromDays(day, &y, &m, &d);
        BOOL other = y != vy || m != vm;
        Fill(dc, r, day == sel ? P.sel : other ? shade : P.bg);
        wchar_t t[16]; wsprintfW(t, L"%d", d); int cx = (r.left + r.right) / 2, s = Sc(24);
        RECT nr = Mk(cx - s / 2, r.top + Sc(3), cx - s / 2 + s, r.top + Sc(3) + s);
        if (day == today) { Round(dc, nr, P.acc, 0, TRUE); SelectObject(dc, fB); Txt(dc, t, nr, RGB(255, 255, 255), DT_CENTER | DT_VCENTER); }
        else { SelectObject(dc, fN); Txt(dc, t, nr, other ? P.dim : P.fg, DT_CENTER | DT_VCENTER); }
        { RECT pr = PlusRc(r); SelectObject(dc, fN); Txt(dc, L"+", pr, P.dim, DT_CENTER | DT_VCENTER); }
        int y0, shown, cnt; CellPlates(i, r, &y0, &shown, &cnt);
        for (int k = 0; k < shown; k++) Plate(dc, P, dl.items[dl.off[i] + k], day, r.left + Sc(3), y0 + k * (ph + gap), r.right - Sc(3), ph, other);
        if (cnt > shown && (r.bottom - Sc(3) - y0) / (ph + gap) > 0) {      // «+N ещё»
            wchar_t mt[32]; wsprintfW(mt, Tr(L_CAL_MORE), cnt - shown);
            RECT mr = Mk(r.left + Sc(6), y0 + shown * (ph + gap), r.right - Sc(3), y0 + shown * (ph + gap) + ph); SelectObject(dc, fN); Txt(dc, mt, mr, P.dim, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
        }
    }
    RECT a, b; CellRc(0, &a); CellRc(GRID - 1, &b);
    for (int c = 0; c <= 7; c++) { RECT cc; CellRc(c < 7 ? c : 6, &cc); int x = c < 7 ? cc.left : cc.right; RECT l = Mk(x, a.top, x + 1, b.bottom); Fill(dc, l, P.bd); }
    for (int rw = 0; rw <= 6; rw++) { RECT rc; CellRc(rw < 6 ? rw * 7 : 35, &rc); int y = rw < 6 ? rc.top : rc.bottom; RECT l = Mk(a.left, y, b.right, y + 1); Fill(dc, l, P.bd); }
    if (g_calWkn) {                                                         // номера недель по ISO (по четвергу строки)
        SelectObject(dc, fS);
        for (int rw = 0; rw < 6; rw++) {
            RECT c0; CellRc(rw * 7, &c0); wchar_t t[8]; wsprintfW(t, L"%d", RowWeek(first + rw * 7, g_calWs));
            RECT r = Mk(G.wd.left, c0.top + Sc(6), G.wd.left + G.wnW - Sc(4), c0.top + Sc(26)); Txt(dc, t, r, P.dim, DT_CENTER | DT_VCENTER);
        }
    }
}
/* виды «неделя», «день» и «список» */
static void TimeGeo(TG *g) {
    g->ncol = g_calView == 1 ? 7 : 1; g->gx = G.wd.left + Sc(56); g->gw = G.wd.right - g->gx; if (g->gw < g->ncol) g->gw = g->ncol;
    g->hh = Sc(44); int nad = 0;
    for (int c = 0; c < g->ncol; c++) { int n = 0; for (int k = dl.off[c]; k < dl.off[c + 1]; k++) if (ol.a[dl.items[k]].allDay) n++; if (n > nad) nad = n; }
    if (nad > 4) nad = 4;
    g->adTop = G.grid.top; g->adBot = g->adTop + (nad ? nad * Sc(20) + Sc(6) : Sc(26));
    g->tTop = g->adBot + 1; g->tBot = G.grid.bottom; if (g->tBot < g->tTop + Sc(40)) g->tBot = g->tTop + Sc(40);
}
static int ColX(const TG &g, int c) { return g.gx + c * g.gw / g.ncol; }
static int ColAt(const TG &g, int x) { if (x < g.gx || x >= g.gx + g.gw) return -1; return (x - g.gx) * g.ncol / g.gw; }
static void AddTB(int l, int t, int r, int b, int occ, int day, BOOL ad) { TB &x = tb[ntb++]; x.r = Mk(l, t, r, b); x.occ = occ; x.day = day; x.ad = ad; }
static void BuildBlocks(void) {                                // блоки событий на экране для видов 1-3 (с учётом прокрутки)
    ntb = 0; if (g_calView == 0 || !dl.items) return;
    int need = dl.off[GRID] + GRID + 4; if (need > tbCap) { Free(tb); tbCap = need + 64; tb = (TB *)Alloc(tbCap * sizeof(TB)); }
    if (g_calView == 3) {
        int top = G.wd.top, bot = G.grid.bottom, y = top, hdrH = Sc(30), rowH = Sc(28);
        for (int k = 0; k < 30; k++) {
            int a = dl.off[k], b = dl.off[k + 1]; if (a == b) continue;
            AddTB(G.wd.left, y, G.wd.right, y + hdrH, -1, k, FALSE); y += hdrH;
            for (int i = a; i < b; i++) { AddTB(G.wd.left, y, G.wd.right, y + rowH, dl.items[i], k, FALSE); y += rowH; }
            y += Sc(6);
        }
        int mx = y - top - (bot - top); if (mx < 0) mx = 0; if (lsc > mx) lsc = mx; if (lsc < 0) lsc = 0;
        for (int i = 0; i < ntb; i++) { tb[i].r.top -= lsc; tb[i].r.bottom -= lsc; }
        return;
    }
    TG g; TimeGeo(&g);
    int mx = 24 * g.hh - (g.tBot - g.tTop); if (mx < 0) mx = 0;
    if (needScroll) {                                          // при открытии: к началу рабочего дня, а если сейчас вне рабочих часов - к текущему часу
        needScroll = FALSE; int h = g_calWk[0]; I64 nw = Cal::UtcToWall(Cal::NowUtc(), L""), td = Cal::FloorDiv(nw, 86400);
        if (td >= first && td < first + g.ncol) { int nh = (int)((nw - td * 86400) / 3600); if (nh < g_calWk[0] || nh >= g_calWk[1]) h = nh > 0 ? nh - 1 : 0; }
        tsc = h * g.hh;
    }
    if (tsc > mx) tsc = mx; if (tsc < 0) tsc = 0;
    for (int c = 0; c < g.ncol; c++) {
        I64 day = first + c; int x0 = ColX(g, c), x1 = ColX(g, c + 1), k = 0, nb = 0; Blk bl[MAXBLK]; int ix[MAXBLK];
        for (int i = dl.off[c]; i < dl.off[c + 1]; i++) {
            int oc = dl.items[i];
            if (ol.a[oc].allDay) { if (k < 4) AddTB(x0 + Sc(2), g.adTop + Sc(3) + k * Sc(20), x1 - Sc(2), g.adTop + Sc(21) + k * Sc(20), oc, c, TRUE); k++; continue; }
            if ((dMoved && oc == dOcc) || nb >= MAXBLK) continue;
            I64 s = (locStart[oc] - day * 86400) / 60, e = (locEnd[oc] - day * 86400 + 59) / 60;
            if (s < 0) s = 0; if (s > 1420) s = 1420; if (e > 1440) e = 1440; if (e < s + 20) e = s + 20; if (e > 1440) { e = 1440; s = 1420; }
            bl[nb].s = (int)s; bl[nb].e = (int)e; ix[nb++] = oc;
        }
        LayoutBlocks(bl, nb);
        for (int j = 0; j < nb; j++) {
            int cw = x1 - x0 - Sc(4), l = x0 + Sc(2) + bl[j].col * cw / bl[j].ncol, r = x0 + Sc(2) + (bl[j].col + 1) * cw / bl[j].ncol - 1;
            AddTB(l, g.tTop + bl[j].s * g.hh / 60 - tsc, r, g.tTop + bl[j].e * g.hh / 60 - tsc, ix[j], c, FALSE);
        }
    }
}
static int HitTB(int x, int y) {                               // индекс блока под курсором или -1 (заголовки дней списка не считаются)
    TG g; if (g_calView != 3) TimeGeo(&g);
    POINT p = {x, y};
    for (int i = ntb - 1; i >= 0; i--) {
        if (tb[i].occ < 0 || !PtInRect(&tb[i].r, p)) continue;
        if (g_calView == 3 || tb[i].ad || (y >= g.tTop && y < g.tBot)) return i;
    }
    return -1;
}
static void Outline(HDC dc, const RECT &r, COLORREF c) {
    RECT a = Mk(r.left - 1, r.top - 1, r.right + 1, r.top + 1), b = Mk(r.left - 1, r.bottom - 1, r.right + 1, r.bottom + 1), l = Mk(r.left - 1, r.top, r.left + 1, r.bottom), q = Mk(r.right - 1, r.top, r.right + 1, r.bottom);
    Fill(dc, a, c); Fill(dc, b, c); Fill(dc, l, c); Fill(dc, q, c);
}
static void Block(HDC dc, const Pal &P, const RECT &r, int occ, BOOL ad) {
    const Cal::Event &e = st.ev[ol.a[occ].ev]; COLORREF col = ColOf(&e); BOOL hid = e.hidden;
    const wchar_t *s = e.summary && *e.summary ? e.summary : Tr(L_CAL_NOTITLE);
    Round(dc, r, hid ? Mix(col, P.bg, 30) : col, Sc(5), FALSE);
    RECT tr = r; tr.left += Sc(5); tr.top += ad ? 0 : Sc(2); tr.right -= Sc(3); SelectObject(dc, fN);
    COLORREF fg = hid ? P.dim : OnCol(col);
    if (ad) { Txt(dc, s, tr, fg, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS | DT_SINGLELINE); return; }
    Cal::Tm tm = Cal::SecToTm(locStart[occ]); wchar_t t[200]; wsprintfW(t, L"%02d:%02d %s", tm.h, tm.mi, s);
    SetTextColor(dc, fg); DrawTextW(dc, t, -1, &tr, DT_LEFT | DT_TOP | DT_WORDBREAK | DT_END_ELLIPSIS | DT_NOPREFIX);
}
static void PaintTime(HDC dc, const Pal &P) {                  // вид «неделя» / «день»
    TG g; TimeGeo(&g); wchar_t t[48];
    for (int c = 0; c < g.ncol; c++) {                         // заголовки дней
        I64 day = first + c; int y, m, d; Cal::CivilFromDays(day, &y, &m, &d); wchar_t n[16]; Item(Tr(L_CAL_DAYS), Cal::Weekday(day), n, 16);
        wsprintfW(t, L"%s %d", n, d); RECT r = Mk(ColX(g, c), G.wd.top, ColX(g, c + 1), G.wd.bottom);
        if (day == today) { SelectObject(dc, fB); Txt(dc, t, r, P.acc, DT_CENTER | DT_VCENTER); } else { SelectObject(dc, fN); Txt(dc, t, r, day == sel ? P.fg : P.dim, DT_CENTER | DT_VCENTER); }
    }
    SelectObject(dc, fS); RECT al = Mk(G.wd.left, g.adTop, g.gx - Sc(6), g.adTop + Sc(26)); Txt(dc, Tr(L_CAL_V_ALLDAY), al, P.dim, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    for (int i = 0; i < ntb; i++) if (tb[i].ad) Block(dc, P, tb[i].r, tb[i].occ, TRUE);
    int sv = SaveDC(dc); IntersectClipRect(dc, G.wd.left, g.tTop, G.wd.right, g.tBot);
    for (int h = 0; h <= 24; h++) {
        int y = g.tTop + h * g.hh - tsc; if (y < g.tTop - Sc(16) || y > g.tBot) continue;
        RECT ln = Mk(g.gx, y, g.gx + g.gw, y + 1); Fill(dc, ln, P.bd);
        if (h < 24) { wsprintfW(t, L"%02d:00", h); RECT lr = Mk(G.wd.left, y + Sc(1), g.gx - Sc(6), y + Sc(16)); SelectObject(dc, fS); Txt(dc, t, lr, P.dim, DT_RIGHT | DT_TOP | DT_SINGLELINE); }
    }
    for (int i = 0; i < ntb; i++) if (!tb[i].ad) { Block(dc, P, tb[i].r, tb[i].occ, FALSE); }
    if (selEv >= 0) for (int i = 0; i < ntb; i++) if (ol.a[tb[i].occ].ev == selEv) Outline(dc, tb[i].r, P.fg);
    if (dOcc >= 0 && dMoved) {                                 // предварительный вид перетаскиваемого блока
        const Cal::Event &e = st.ev[ol.a[dOcc].ev]; COLORREF col = ColOf(&e);
        for (int c = 0; c < g.ncol; c++) {
            I64 d0 = (first + c) * 86400, a = dS > d0 ? dS : d0, b = dE < d0 + 86400 ? dE : d0 + 86400; if (b <= a) continue;
            RECT r = Mk(ColX(g, c) + Sc(2), g.tTop + (int)(a - d0) * g.hh / 3600 - tsc, ColX(g, c + 1) - Sc(2), g.tTop + (int)(b - d0) * g.hh / 3600 - tsc);
            Round(dc, r, col, Sc(5), FALSE); Outline(dc, r, P.fg);
            Cal::Tm t1 = Cal::SecToTm(dS), t2 = Cal::SecToTm(dE); wsprintfW(t, L"%02d:%02d–%02d:%02d", t1.h, t1.mi, t2.h, t2.mi);
            RECT tr = r; tr.left += Sc(5); tr.top += Sc(2); SelectObject(dc, fN); Txt(dc, t, tr, OnCol(col), DT_LEFT | DT_TOP | DT_SINGLELINE);
        }
    }
    I64 nw = Cal::UtcToWall(Cal::NowUtc(), L""), td = Cal::FloorDiv(nw, 86400);
    if (td >= first && td < first + g.ncol) {                  // линия «сейчас»
        int y = g.tTop + (int)(nw - td * 86400) * g.hh / 3600 - tsc, c = (int)(td - first); COLORREF red = RGB(230, 60, 60);
        RECT l1 = Mk(g.gx, y, g.gx + g.gw, y + 1), l2 = Mk(ColX(g, c), y - 1, ColX(g, c + 1), y + 1), dot = Mk(ColX(g, c) - Sc(4), y - Sc(4), ColX(g, c) + Sc(4), y + Sc(4));
        Fill(dc, l1, Mix(red, P.bg, 45)); Fill(dc, l2, red); Round(dc, dot, red, 0, TRUE);
    }
    RestoreDC(dc, sv);
    for (int c = 0; c <= g.ncol; c++) { RECT l = Mk(ColX(g, c), g.adTop, ColX(g, c) + 1, g.tBot); Fill(dc, l, P.bd); }
    RECT hl = Mk(G.wd.left, g.adBot, g.gx + g.gw, g.adBot + 1); Fill(dc, hl, P.bd);
}
static void PaintList(HDC dc, const Pal &P) {                  // вид «список»: ближайшие 30 дней, по дням
    int top = G.wd.top, bot = G.grid.bottom;
    if (!ntb) { RECT r = Mk(G.wd.left, top + Sc(20), G.wd.right, top + Sc(60)); SelectObject(dc, fN); Txt(dc, Tr(L_CAL_V_NONE), r, P.dim, DT_CENTER | DT_VCENTER); return; }
    int sv = SaveDC(dc); IntersectClipRect(dc, G.wd.left, top, G.wd.right, bot); wchar_t t[160];
    for (int i = 0; i < ntb; i++) {
        const RECT &r = tb[i].r; if (r.bottom < top || r.top > bot) continue;
        I64 day = first + tb[i].day;
        if (tb[i].occ < 0) {
            int y, m, d; Cal::CivilFromDays(day, &y, &m, &d); wchar_t dn[16], mn[24]; Item(Tr(L_CAL_DAYS), Cal::Weekday(day), dn, 16); Item(Tr(L_CAL_MONTHS), m - 1, mn, 24);
            if (day == today) wsprintfW(t, L"%s — %s, %d %s", Tr(L_CAL_TODAY), dn, d, mn); else if (day == today + 1) wsprintfW(t, L"%s — %s, %d %s", Tr(L_CAL_V_TOMORROW), dn, d, mn); else wsprintfW(t, L"%s, %d %s", dn, d, mn);
            RECT hr = r; hr.left += Sc(8); SelectObject(dc, fB); Txt(dc, t, hr, day == today ? P.acc : P.fg, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            RECT ln = Mk(r.left, r.bottom - 1, r.right, r.bottom); Fill(dc, ln, P.bd); continue;
        }
        const Cal::Occ &o = ol.a[tb[i].occ]; const Cal::Event &e = st.ev[o.ev]; COLORREF col = ColOf(&e); BOOL hid = e.hidden;
        if (o.ev == selEv) Fill(dc, r, P.sel);
        int dd = Sc(10); RECT dot = Mk(r.left + Sc(12), (r.top + r.bottom - dd) / 2, r.left + Sc(12) + dd, (r.top + r.bottom - dd) / 2 + dd); Round(dc, dot, hid ? Mix(col, P.bg, 30) : col, 0, TRUE);
        if (o.allDay) lstrcpyW(t, Tr(L_CAL_V_ALLDAY));
        else { Cal::Tm a = Cal::SecToTm(locStart[tb[i].occ]), b = Cal::SecToTm(locEnd[tb[i].occ]); wsprintfW(t, L"%02d:%02d–%02d:%02d", a.h, a.mi, b.h, b.mi); }
        RECT tr = Mk(dot.right + Sc(10), r.top, dot.right + Sc(10) + Sc(110), r.bottom); SelectObject(dc, fN); Txt(dc, t, tr, P.dim, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        const wchar_t *s = e.summary && *e.summary ? e.summary : Tr(L_CAL_NOTITLE); wchar_t t2[260]; lstrcpynW(t2, s, 200);
        if (e.loc && *e.loc) { Cat(t2, 260, L"  ·  "); Cat(t2, 260, e.loc); }
        RECT sr = Mk(tr.right, r.top, r.right - Sc(8), r.bottom); Txt(dc, t2, sr, hid ? P.dim : P.fg, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS | DT_SINGLELINE);
    }
    RestoreDC(dc, sv);
}
static void PaintQuick(HDC dc, const Pal &P) {                              // строка быстрого ввода внизу (сам ввод - поле hQuick)
    Round(dc, G.qbox, P.bd, Sc(8), FALSE); RECT i = G.qbox; InflateRect(&i, -1, -1); Round(dc, i, P.hdr, Sc(8), FALSE);
    SelectObject(dc, fB); Txt(dc, Tr(L_CAL_QUICK), G.qlab, P.dim, DT_LEFT | DT_VCENTER);
}
static void Paint(HDC dc, int W, int H) {
    const Pal &P = dark ? ::kDark : ::kLight;
    RECT all = Mk(0, 0, W, H); Fill(dc, all, P.bg); SetBkMode(dc, TRANSPARENT);
    Layout(W, H);
    if (g_calPanel) PaintMini(dc, P);
    PaintHead(dc, P);
    if (g_calView == 0) PaintGrid(dc, P); else { BuildBlocks(); if (g_calView == 3) PaintList(dc, P); else PaintTime(dc, P); }
    PaintQuick(dc, P);
}
/* ---------- диалоги: редактор события и удаление (свои, GDI; кнопки, галочки, радио и выпадающие списки рисуются сами - тёмная/светлая тема) ---------- */
enum { R_NONE, R_SAVE, R_DELETE, R_DALL, R_DHID };
enum { K_NONE, K_BTN, K_CHK, K_RAD, K_SEL };
enum { E_TITLE = 100, E_ALLDAY, E_SD, E_SPREV, E_SNEXT, E_ST, E_ED, E_EPREV, E_ENEXT, E_ET, E_TZ, E_TZINFO, E_REP, E_RINT, E_RUNIT,
       E_RWD, E_REND = E_RWD + 7, E_RENDV, E_ALST, E_ANUM, E_AUNIT, E_AADD, E_ADEL, E_LOC, E_DESC, E_SRC, E_KEEP = E_SRC + 8, E_NOTE, E_ERR, E_DEL,
       E_LAB, E_DMSG = E_LAB + 12, E_DHINT, E_DALL, E_DHID, E_END };
static HWND ed, ec[E_END]; static BYTE eKind[E_END]; static int eVal[E_END]; static RECT eFr[E_END];   // ec - элементы по id; eVal - галочка/выбранный пункт; eFr - рамка поля
static Cal::Event *eEv; static BOOL eNew, eDelMode, eRaw, eDone, eCust, eBusy; static int eRes, eOrigSrc, eRep0, eAl[16], eNal, eTzN, eOutSrc; static BOOL eOutKeep;
static I64 eS, eEn; static wchar_t eTzX[80], eErr[100]; static HBRUSH hbBg, hbFld;     // eS, eEn - начало и конец (стенные секунды пояса события; у целодневного конец - последний день включительно)

static void SetT(int id, const wchar_t *t) { SetWindowTextW(ec[id], t); }
static void GetT(int id, wchar_t *o, int cap) { GetWindowTextW(ec[id], o, cap); }
static BOOL TxtEmpty(int id) { return GetWindowTextLengthW(ec[id]) == 0; }
static void CopyText(const wchar_t *t) {                                       // Ctrl+щелчок по статусу или ошибке: текст в буфер обмена
    int n = lstrlenW(t); if (!n) return;
    HGLOBAL hg = GlobalAlloc(GMEM_MOVEABLE, (n + 1) * sizeof(wchar_t)); if (!hg) return;
    memcpy(GlobalLock(hg), t, (n + 1) * sizeof(wchar_t)); GlobalUnlock(hg);
    if (ClipSet(CF_UNICODETEXT, hg)) Toast(Tr(L_CAL_COPIED));
}
static void ErrMsg(int lid) { SetT(E_ERR, lid ? Tr(lid) : L""); }
static void Fail(int lid, int ctl) { ErrMsg(lid); SetFocus(ec[ctl]); SendMessageW(ec[ctl], EM_SETSEL, 0, -1); MessageBeep(MB_ICONWARNING); }
/* списки выбора (Sel): пункты зависят от поля */
static int SelCount(int id) {
    if (id == E_REP) return eRaw ? 7 : 6;
    if (id == E_TZ) return 2 + eTzN + (eTzX[0] ? 1 : 0);
    return id == E_RUNIT ? 4 : 3;
}
static void SelText(int id, int i, wchar_t *o, int cap) {
    o[0] = 0;
    if (id == E_REP) { if (i < 6) Item(Tr(L_CAL_ED_REPS), i, o, cap); else { wchar_t r[60]; lstrcpynW(r, eEv->rrule ? eEv->rrule : L"", 60); wsprintfW(o, Tr(L_CAL_ED_REPRAW), r); } }
    else if (id == E_TZ) {
        if (i == 0) lstrcpynW(o, Tr(L_CAL_ED_FLOAT), cap); else if (i == 1) lstrcpynW(o, L"UTC", cap);
        else if (i - 2 < eTzN) { const char *ia, *wn; if (Cal::ZoneMapGet(i - 2, &ia, &wn)) Cal::Widen(o, ia, cap); } else lstrcpynW(o, eTzX, cap);
    }
    else if (id == E_RUNIT) Item(Tr(L_CAL_ED_UNITS), i, o, cap);
    else if (id == E_REND) Item(Tr(L_CAL_ED_ENDS), i, o, cap);
    else if (id == E_AUNIT) Item(Tr(L_CAL_ED_AUNITS), i, o, cap);
}
static void TzStr(int idx, wchar_t *o) { if (idx == 0) o[0] = 0; else if (idx == 1) lstrcpyW(o, L"UTC"); else SelText(E_TZ, idx, o, 80); }
static int TzIdxOf(const wchar_t *tz) {                      // номер пояса в списке; незнакомый TZID дописывается в конец
    if (!tz || !*tz) return 0;
    if (Cal::IsUtcName(tz)) return 1;
    const char *ia, *wn; for (int i = 0; Cal::ZoneMapGet(i, &ia, &wn); i++) if (Cal::EqIA(tz, ia)) return 2 + i;
    lstrcpynW(eTzX, tz, 80); return 2 + eTzN;
}
static void AlarmText(int m, wchar_t *o) {
    if (m == 0) Item(Tr(L_CAL_ED_AFMT), 3, o, 60);
    else { wchar_t f[40]; int k = m % 1440 == 0 ? 2 : m % 60 == 0 ? 1 : 0; Item(Tr(L_CAL_ED_AFMT), k, f, 40); wsprintfW(o, f, k == 2 ? m / 1440 : k == 1 ? m / 60 : m); }
}
static void AlarmsShow(void) { SendMessageW(ec[E_ALST], LB_RESETCONTENT, 0, 0); for (int i = 0; i < eNal; i++) { wchar_t t[60]; AlarmText(eAl[i], t); SendMessageW(ec[E_ALST], LB_ADDSTRING, 0, (LPARAM)t); } }
static void AlarmAdd(void) {
    wchar_t t[16]; GetT(E_ANUM, t, 16); const wchar_t *q = t; int v = ToInt(q);
    if (TxtEmpty(E_ANUM) || v < 0 || v > 99999) { Fail(L_CAL_ED_BADNUM, E_ANUM); return; }
    ErrMsg(0); int m = v * (eVal[E_AUNIT] == 0 ? 1 : eVal[E_AUNIT] == 1 ? 60 : 1440);
    for (int i = 0; i < eNal; i++) if (eAl[i] == m) return;
    if (eNal >= 16) return;
    int k = eNal++; while (k > 0 && eAl[k - 1] > m) { eAl[k] = eAl[k - 1]; k--; } eAl[k] = m;       // по возрастанию
    AlarmsShow();
}
static void AlarmDel(void) {
    int s = (int)SendMessageW(ec[E_ALST], LB_GETCURSEL, 0, 0); if (s < 0 || s >= eNal) return;
    for (int i = s; i < eNal - 1; i++) eAl[i] = eAl[i + 1];
    eNal--; AlarmsShow(); if (eNal) SendMessageW(ec[E_ALST], LB_SETCURSEL, s < eNal ? s : eNal - 1, 0);
}
/* начало и конец */
static void UpdTz(void) {                                    // «= 12:00 по местному» для события в чужом поясе
    wchar_t t[80], o[100]; o[0] = 0;
    if (!eVal[E_ALLDAY] && eVal[E_TZ] != 0) {
        TzStr(eVal[E_TZ], t); I64 lw = Cal::UtcToWall(Cal::WallToUtc(eS, t), L"");
        if (lw != eS) { Cal::Tm tm = Cal::SecToTm(lw); wchar_t f[24]; wsprintfW(f, L"%02d.%02d %02d:%02d", tm.d, tm.mo, tm.h, tm.mi); wsprintfW(o, Tr(L_CAL_ED_TZLOCAL), f); }
    }
    SetT(E_TZINFO, o);
}
static void ShowFields(void) {
    wchar_t t[24]; eBusy = TRUE; I64 d = Cal::FloorDiv(eS, 86400), e = Cal::FloorDiv(eEn, 86400);
    Cal::FmtDay(t, d); SetT(E_SD, t); Cal::FmtTod(t, (int)(eS - d * 86400)); SetT(E_ST, t);
    Cal::FmtDay(t, e); SetT(E_ED, t); Cal::FmtTod(t, (int)(eEn - e * 86400)); SetT(E_ET, t);
    eBusy = FALSE; ErrMsg(0); UpdTz();
}
static int ReadDT(int idD, int idT, I64 *out, int *bad) {   // 0 - разобрано, иначе номер текста ошибки; *bad - поле
    wchar_t t[40]; I64 d; int tod = 0;
    GetT(idD, t, 40); if (!Cal::ParseDayStr(t, today, &d)) { *bad = idD; return L_CAL_ED_BADDATE; }
    if (!eVal[E_ALLDAY]) { GetT(idT, t, 40); if (!Cal::ParseTodStr(t, &tod)) { *bad = idT; return L_CAL_ED_BADTIME; } }
    *out = d * 86400 + tod; return 0;
}
static BOOL SyncStart(BOOL report) {                         // поля начала -> eS; конец сдвигается на столько же (длительность сохраняется)
    I64 v; int bad = 0, e = ReadDT(E_SD, E_ST, &v, &bad);
    if (e) { if (report) Fail(e, bad); else { ShowFields(); ErrMsg(e); } return FALSE; }
    eEn += v - eS; eS = v; ShowFields(); return TRUE;
}
static BOOL SyncEnd(BOOL report) {
    I64 v; int bad = 0, e = ReadDT(E_ED, E_ET, &v, &bad);
    if (e) { if (report) Fail(e, bad); else { ShowFields(); ErrMsg(e); } return FALSE; }
    eEn = v < eS ? eS : v; ShowFields(); return TRUE;
}
/* раскладка (числа - при 96 dpi) */
static void Put(int id, int x, int y, int w, int h, BOOL show, int ix = 0, int iy = 0) {
    HWND c = ec[id]; if (!c) return;
    eFr[id] = Mk(Sc(x), Sc(y), Sc(x + w), Sc(y + h));
    if (!show || !ix) memset(&eFr[id], 0, sizeof(RECT));
    SetWindowPos(c, NULL, Sc(x + ix), Sc(y + iy), Sc(w - 2 * ix), Sc(h - 2 * iy), SWP_NOZORDER | SWP_NOACTIVATE | (show ? SWP_SHOWWINDOW : SWP_HIDEWINDOW));
}
static const int EW = 600;                                   // ширина клиентской области редактора
static int EdLayout(void) {
    const int X0 = 16, LW = 100, FX = X0 + LW, FW = EW - FX - X0; int y = 14;
    BOOL ad = eVal[E_ALLDAY], cust = eVal[E_REP] == 5, wk = cust && eVal[E_RUNIT] == 1, note = eEv->hasRec || eEv->rrule || eVal[E_REP] != 0;
    Put(E_NOTE, X0, y, EW - 2 * X0, 18, note); if (note) y += 24;
    Put(E_LAB + 0, X0, y + 5, LW - 6, 18, TRUE); Put(E_TITLE, FX, y, FW, 28, TRUE, 6, 6); y += 36;
    Put(E_ALLDAY, FX, y, 220, 24, TRUE); y += 32;
    Put(E_LAB + 1, X0, y + 5, LW - 6, 18, TRUE); Put(E_SD, FX, y, 112, 28, TRUE, 6, 6); Put(E_SPREV, FX + 118, y, 26, 28, TRUE); Put(E_SNEXT, FX + 146, y, 26, 28, TRUE); Put(E_ST, FX + 182, y, 72, 28, !ad, 6, 6); y += 36;
    Put(E_LAB + 2, X0, y + 5, LW - 6, 18, TRUE); Put(E_ED, FX, y, 112, 28, TRUE, 6, 6); Put(E_EPREV, FX + 118, y, 26, 28, TRUE); Put(E_ENEXT, FX + 146, y, 26, 28, TRUE); Put(E_ET, FX + 182, y, 72, 28, !ad, 6, 6); y += 36;
    Put(E_LAB + 3, X0, y + 5, LW - 6, 18, !ad); Put(E_TZ, FX, y, 250, 28, !ad); Put(E_TZINFO, FX + 260, y + 6, FW - 260, 18, !ad); if (!ad) y += 36;
    Put(E_LAB + 4, X0, y + 5, LW - 6, 18, TRUE); Put(E_REP, FX, y, 250, 28, TRUE); y += 36;
    Put(E_LAB + 5, X0, y + 5, LW - 6, 18, cust); Put(E_RINT, FX, y, 64, 28, cust, 6, 6); Put(E_RUNIT, FX + 72, y, 130, 28, cust); if (cust) y += 36;
    for (int i = 0; i < 7; i++) Put(E_RWD + i, FX + i * (FW / 7), y, FW / 7, 24, wk); if (wk) y += 30;
    Put(E_REND, FX, y, 160, 28, cust); Put(E_RENDV, FX + 170, y, 120, 28, cust && eVal[E_REND] != 0, 6, 6); if (cust) y += 36;
    Put(E_LAB + 6, X0, y + 5, LW - 6, 18, TRUE); Put(E_ALST, FX, y, 250, 72, TRUE, 3, 3);
    Put(E_ANUM, FX + 262, y, 56, 28, TRUE, 6, 6); Put(E_AUNIT, FX + 326, y, 100, 28, TRUE); Put(E_AADD, FX + 262, y + 36, 96, 28, TRUE); Put(E_ADEL, FX + 366, y + 36, 96, 28, TRUE); y += 80;
    Put(E_LAB + 7, X0, y + 5, LW - 6, 18, TRUE); Put(E_LOC, FX, y, FW, 28, TRUE, 6, 6); y += 36;
    Put(E_LAB + 8, X0, y + 5, LW - 6, 18, TRUE); Put(E_DESC, FX, y, FW, 84, TRUE, 6, 5); y += 92;
    int n = g_ncalSrc < 8 ? g_ncalSrc : 8, sw = FW / n < 150 ? FW / n : 150;
    Put(E_LAB + 9, X0, y + 3, LW - 6, 18, TRUE); for (int i = 0; i < 8; i++) Put(E_SRC + i, FX + i * sw, y, sw, 24, i < n); y += 30;
    BOOL keep = n > 1 && !eNew && eOrigSrc >= 0; Put(E_KEEP, FX, y, FW, 24, keep); if (keep) y += 30;
    y += 6; Put(E_DEL, X0, y, 112, 32, !eNew); Put(E_ERR, X0 + 122, y + 7, EW - X0 - 232 - (X0 + 122) - 8, 20, TRUE); Put(IDOK, EW - X0 - 232, y, 112, 32, TRUE); Put(IDCANCEL, EW - X0 - 112, y, 112, 32, TRUE);
    return y + 32 + 14;
}
static void ResizeEd(int h96) {                              // подогнать окно под клиентскую область (EW x h96)
    RECT r = {0, 0, Sc(EW), Sc(h96)}; AdjustWindowRectExForDpi(&r, WS_POPUP | WS_CAPTION | WS_SYSMENU, FALSE, WS_EX_DLGMODALFRAME, dpi);
    SetWindowPos(ed, NULL, 0, 0, r.right - r.left, r.bottom - r.top, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
}
static void CenterEd(void) {                                 // по центру окна календаря, в пределах рабочей области
    RECT o, r; GetWindowRect(hw, &o); GetWindowRect(ed, &r); int w = r.right - r.left, h = r.bottom - r.top;
    MONITORINFO mi; mi.cbSize = sizeof mi; GetMonitorInfoW(MonitorFromWindow(hw, MONITOR_DEFAULTTONEAREST), &mi);
    int x = (o.left + o.right - w) / 2, y = (o.top + o.bottom - h) / 2;
    if (x + w > mi.rcWork.right) x = mi.rcWork.right - w; if (y + h > mi.rcWork.bottom) y = mi.rcWork.bottom - h;
    if (x < mi.rcWork.left) x = mi.rcWork.left; if (y < mi.rcWork.top) y = mi.rcWork.top;
    SetWindowPos(ed, NULL, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}
/* выпадающий список: меню под полем */
static void TzMenu(HMENU m, int cur) {                       // пояса по частям света (Europe, Asia, ...), первыми - плавающий и UTC
    AppendMenuW(m, MF_STRING | (cur == 0 ? MF_CHECKED : 0), 1, Tr(L_CAL_ED_FLOAT));
    AppendMenuW(m, MF_STRING | (cur == 1 ? MF_CHECKED : 0), 2, L"UTC"); AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    HMENU sub[12]; wchar_t pre[12][16]; int ns = 0;
    for (int i = 0; i < eTzN; i++) {
        const char *ia, *wn; Cal::ZoneMapGet(i, &ia, &wn); int pl = 0; while (ia[pl] && ia[pl] != '/') pl++;
        int k = 0; for (; k < ns; k++) { int j = 0; while (j < pl && pre[k][j] == (wchar_t)ia[j]) j++; if (j == pl && !pre[k][pl]) break; }
        if (k == ns) { if (ns >= 12 || pl > 15) continue; sub[ns] = CreatePopupMenu(); for (int j = 0; j < pl; j++) pre[ns][j] = (wchar_t)ia[j]; pre[ns][pl] = 0; AppendMenuW(m, MF_POPUP, (UINT_PTR)sub[ns], pre[ns]); ns++; }
        wchar_t nm[64]; Cal::Widen(nm, ia + pl + (ia[pl] ? 1 : 0), 64); for (wchar_t *q = nm; *q; q++) if (*q == L'_') *q = L' ';
        AppendMenuW(sub[k], MF_STRING | (cur == 2 + i ? MF_CHECKED : 0), 3 + i, nm);
    }
    if (eTzX[0]) AppendMenuW(m, MF_STRING | (cur == 2 + eTzN ? MF_CHECKED : 0), 3 + eTzN, eTzX);
}
static void SelSet(int id, int v) {
    if (eVal[id] == v) return;
    eVal[id] = v; InvalidateRect(ec[id], NULL, FALSE);
    if (id == E_REP || id == E_RUNIT || id == E_REND) { if (id != E_REP) eCust = TRUE; ResizeEd(EdLayout()); InvalidateRect(ed, NULL, TRUE); }
    else if (id == E_TZ) UpdTz();
}
static void SelPopup(int id) {
    HMENU m = CreatePopupMenu(); int n = SelCount(id);
    if (id == E_TZ) TzMenu(m, eVal[id]);
    else for (int i = 0; i < n; i++) { wchar_t t[120]; SelText(id, i, t, 120); AppendMenuW(m, MF_STRING | (i == eVal[id] ? MF_CHECKED : 0), i + 1, t); }
    RECT r; GetWindowRect(ec[id], &r);
    int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_NONOTIFY | TPM_LEFTALIGN | TPM_TOPALIGN, r.left, r.bottom, 0, ed, NULL);
    DestroyMenu(m); if (cmd > 0) SelSet(id, cmd - 1);
}
/* рисование элементов */
static void DrawCtl(const DRAWITEMSTRUCT *d) {
    const Pal &P = dark ? ::kDark : ::kLight; int id = (int)d->CtlID, k = eKind[id]; HDC dc = d->hDC; RECT r = d->rcItem;
    BOOL on = eVal[id] != 0, dis = (d->itemState & ODS_DISABLED) != 0, pr = (d->itemState & ODS_SELECTED) != 0;
    wchar_t t[160]; if (k == K_SEL) SelText(id, eVal[id], t, 160); else GetWindowTextW(d->hwndItem, t, 160);
    Fill(dc, r, P.bg); SetBkMode(dc, TRANSPARENT); SelectObject(dc, fN);
    COLORREF fg = dis ? P.dim : P.fg;
    if (k == K_BTN) {
        COLORREF bg = id == IDOK ? P.acc : pr ? P.sel : P.hdr; Round(dc, r, P.bd, Sc(6), FALSE); RECT i = r; InflateRect(&i, -1, -1); Round(dc, i, bg, Sc(6), FALSE);
        Txt(dc, t, r, id == IDOK ? OnCol(P.acc) : fg, DT_CENTER | DT_VCENTER | DT_END_ELLIPSIS);
    } else if (k == K_SEL) {
        Fill(dc, r, P.bd); RECT i = r; InflateRect(&i, -1, -1); Fill(dc, i, pr ? P.sel : P.hdr);
        RECT tr = Mk(r.left + Sc(8), r.top, r.right - Sc(22), r.bottom); Txt(dc, t, tr, fg, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
        RECT ar = Mk(r.right - Sc(22), r.top, r.right - Sc(6), r.bottom); HPEN p = CreatePen(PS_SOLID, 1, P.dim); HGDIOBJ op = SelectObject(dc, p); int cx = (ar.left + ar.right) / 2, cy = (ar.top + ar.bottom) / 2, a = Sc(4);
        for (int j = 0; j < 2; j++) { MoveToEx(dc, cx - a, cy - a / 2 + j, NULL); LineTo(dc, cx, cy + a / 2 + j); LineTo(dc, cx + a + 1, cy - a / 2 + j - 1); }
        SelectObject(dc, op); DeleteObject(p);
    } else {                                                                // галочка или радио: квадрат/круг 16 и подпись справа
        int bs = Sc(16), cy = (r.top + r.bottom) / 2; RECT bx = Mk(r.left + Sc(2), cy - bs / 2, r.left + Sc(2) + bs, cy - bs / 2 + bs);
        BOOL rad = k == K_RAD; Round(dc, bx, dis ? P.dim : P.bd, Sc(4), rad); RECT in = bx; InflateRect(&in, -1, -1); Round(dc, in, on && !rad ? P.acc : P.hdr, Sc(4), rad);
        if (on && !rad) Tick(dc, Mk(bx.left - Sc(1), bx.top, bx.right, bx.bottom), OnCol(P.acc));
        if (on && rad) { RECT dt = bx; InflateRect(&dt, -Sc(4), -Sc(4)); Round(dc, dt, P.acc, 0, TRUE); }
        RECT tr = Mk(bx.right + Sc(8), r.top, r.right, r.bottom); Txt(dc, t, tr, fg, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
    }
    if (d->itemState & ODS_FOCUS) { RECT f = r; InflateRect(&f, -Sc(2), -Sc(2)); DrawFocusRect(dc, &f); }
}
static void PaintEd(HDC dc) {                                // рамки полей ввода
    const Pal &P = dark ? ::kDark : ::kLight; HBRUSH bd = CreateSolidBrush(P.bd), fl = CreateSolidBrush(P.hdr);
    for (int id = E_TITLE; id < E_END; id++) {
        if (!ec[id] || (eFr[id].right == 0 && eFr[id].bottom == 0) || !IsWindowVisible(ec[id])) continue;
        FillRect(dc, &eFr[id], fl); FrameRect(dc, &eFr[id], bd);
    }
    DeleteObject(bd); DeleteObject(fl);
}
/* сбор значений и сохранение */
static wchar_t *EditText(int id) { int n = GetWindowTextLengthW(ec[id]); wchar_t *t = (wchar_t *)Alloc((n + 1) * sizeof(wchar_t)); GetWindowTextW(ec[id], t, n + 1); return t; }
static BOOL ReadNum(int id, int *v) { wchar_t t[16]; GetT(id, t, 16); const wchar_t *q = t; *v = ToInt(q); return !TxtEmpty(id) && *v > 0 && *v < 100000; }
static BOOL CollectRule(const wchar_t *tz) {                 // FALSE - ошибка (поле подсвечено); правило не тронуто, если выбор и свои поля не менялись
    int rep = eVal[E_REP]; if ((rep == eRep0 && !eCust) || rep == 6) return TRUE;
    wchar_t r[200]; r[0] = 0; Cal::RuleSpec sp; memset(&sp, 0, sizeof sp); sp.interval = 1; BOOL ad = eVal[E_ALLDAY] != 0;
    if (rep >= 1 && rep <= 4) sp.freq = rep;
    else if (rep == 5) {
        sp.freq = eVal[E_RUNIT] + 1;
        if (!ReadNum(E_RINT, &sp.interval)) { Fail(L_CAL_ED_BADNUM, E_RINT); return FALSE; }
        if (sp.freq == 2) for (int i = 0; i < 7; i++) if (eVal[E_RWD + i]) sp.wdMask |= 1 << i;
        sp.endKind = eVal[E_REND];
        if (sp.endKind == 1) { wchar_t t[40]; GetT(E_RENDV, t, 40); if (!Cal::ParseDayStr(t, today, &sp.untilDay)) { Fail(L_CAL_ED_BADDATE, E_RENDV); return FALSE; } }
        else if (sp.endKind == 2 && !ReadNum(E_RENDV, &sp.count)) { Fail(L_CAL_ED_BADNUM, E_RENDV); return FALSE; }
    }
    Cal::RuleBuild(sp, ad, tz, r, 200); Cal::SetStr(&eEv->rrule, r[0] ? r : NULL); return TRUE;
}
static BOOL DoSave(void) {                                   // поля -> рабочая копия события
    ErrMsg(0); if (!SyncStart(TRUE) || !SyncEnd(TRUE)) return FALSE;
    BOOL ad = eVal[E_ALLDAY] != 0; wchar_t tz[80]; TzStr(eVal[E_TZ], tz);
    if (!CollectRule(ad ? L"" : tz)) return FALSE;
    wchar_t *t = EditText(E_TITLE); Cal::SetStr(&eEv->summary, t); Free(t);
    t = EditText(E_LOC); Cal::SetStr(&eEv->loc, *t ? t : NULL); Free(t);
    t = EditText(E_DESC); { int o = 0; for (int i = 0; t[i]; i++) if (t[i] != L'\r') t[o++] = t[i]; t[o] = 0; } Cal::SetStr(&eEv->desc, *t ? t : NULL); Free(t);
    eEv->allDay = ad; Cal::SetStr(&eEv->tzid, ad ? NULL : tz);
    if (ad) { eEv->start = Cal::FloorDiv(eS, 86400) * 86400; eEv->end = (Cal::FloorDiv(eEn, 86400) + 1) * 86400; if (eEv->end < eEv->start + 86400) eEv->end = eEv->start + 86400; }
    else { eEv->start = eS; eEv->end = eEn < eS ? eS : eEn; }
    Free(eEv->alarms); eEv->alarms = NULL; eEv->nal = 0; for (int i = 0; i < eNal; i++) Cal::AddAlarm(eEv, eAl[i]);
    eOutSrc = -1; for (int i = 0; i < g_ncalSrc && i < 8; i++) if (eVal[E_SRC + i]) eOutSrc = i;
    eOutKeep = eVal[E_KEEP] && IsWindowEnabled(ec[E_KEEP]); return TRUE;
}
static void SrcPick(int i) {
    for (int k = 0; k < 8; k++) { eVal[E_SRC + k] = k == i; if (ec[E_SRC + k]) InvalidateRect(ec[E_SRC + k], NULL, FALSE); }
    EnableWindow(ec[E_KEEP], !eNew && eOrigSrc >= 0 && i != eOrigSrc); InvalidateRect(ec[E_KEEP], NULL, FALSE);
}
static void AllDayToggle(void) {
    eVal[E_ALLDAY] = !eVal[E_ALLDAY]; InvalidateRect(ec[E_ALLDAY], NULL, FALSE);
    if (!eVal[E_ALLDAY] && eS % 86400 == 0 && eEn % 86400 == 0) {          // из целодневного во временное: 9:00-10:00 вместо 0:00-0:00
        I64 sd = Cal::FloorDiv(eS, 86400), ed2 = Cal::FloorDiv(eEn, 86400); eS = sd * 86400 + 9 * 3600; eEn = ed2 == sd ? eS + 3600 : ed2 * 86400 + 10 * 3600;
    }
    ShowFields(); ResizeEd(EdLayout()); InvalidateRect(ed, NULL, TRUE);
}
static void StepDate(int id, int dir) {                      // кнопки ‹ ›: день назад/вперёд (начало тянет за собой конец)
    if (id == E_SPREV || id == E_SNEXT) { if (!SyncStart(FALSE)) return; eS += dir * 86400; eEn += dir * 86400; }
    else { if (!SyncEnd(FALSE)) return; if (eEn + dir * 86400 >= eS) eEn += dir * 86400; }
    ShowFields();
}
static LRESULT CALLBACK EdProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    const Pal &P = dark ? ::kDark : ::kLight;
    switch (m) {
    case WM_ERASEBKGND: { RECT r; GetClientRect(h, &r); FillRect((HDC)w, &r, hbBg); return 1; }
    case WM_PAINT: { PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); PaintEd(dc); EndPaint(h, &ps); return 0; }
    case WM_DRAWITEM: DrawCtl((const DRAWITEMSTRUCT *)l); return TRUE;
    case WM_CTLCOLOREDIT: case WM_CTLCOLORLISTBOX: SetTextColor((HDC)w, P.fg); SetBkColor((HDC)w, P.hdr); return (LRESULT)hbFld;
    case WM_CTLCOLORSTATIC: {
        int id = GetDlgCtrlID((HWND)l); SetBkColor((HDC)w, P.bg);
        SetTextColor((HDC)w, id == E_ERR ? RGB(224, 80, 80) : id == E_NOTE || id == E_TZINFO || id == E_DHINT ? P.dim : P.fg);
        return (LRESULT)hbBg;
    }
    case WM_COMMAND: {
        int id = LOWORD(w), nf = HIWORD(w); if (eBusy) return 0;
        if (nf == EN_KILLFOCUS) { if (id == E_SD || id == E_ST) SyncStart(FALSE); else if (id == E_ED || id == E_ET) SyncEnd(FALSE); return 0; }
        if (nf == EN_CHANGE) { if (id == E_RINT || id == E_RENDV) eCust = TRUE; return 0; }
        if (nf != BN_CLICKED) return 0;
        if (id == IDOK) { if (!eDelMode && DoSave()) { eRes = R_SAVE; eDone = TRUE; } }
        else if (id == IDCANCEL) { eRes = R_NONE; eDone = TRUE; }
        else if (id == E_DEL) { eRes = R_DELETE; eDone = TRUE; }
        else if (id == E_DALL) { eRes = R_DALL; eDone = TRUE; }
        else if (id == E_DHID) { eRes = R_DHID; eDone = TRUE; }
        else if (id == E_ALLDAY) AllDayToggle();
        else if (id == E_SPREV || id == E_ENEXT || id == E_SNEXT || id == E_EPREV) StepDate(id, id == E_SPREV || id == E_EPREV ? -1 : 1);
        else if (id == E_TZ || id == E_REP || id == E_RUNIT || id == E_REND || id == E_AUNIT) { SetFocus(ec[id]); SelPopup(id); }
        else if (id >= E_RWD && id < E_RWD + 7) { eVal[id] = !eVal[id]; eCust = TRUE; InvalidateRect(ec[id], NULL, FALSE); }
        else if (id >= E_SRC && id < E_SRC + 8) SrcPick(id - E_SRC);
        else if (id == E_KEEP) { eVal[id] = !eVal[id]; InvalidateRect(ec[id], NULL, FALSE); }
        else if ((id == E_ERR || id == E_NOTE || id == E_TZINFO || id == E_DHINT) && (GetKeyState(VK_CONTROL) & 0x8000)) { wchar_t t[400]; GetWindowTextW(ec[id], t, 400); CopyText(t); }
        else if (id == E_AADD) AlarmAdd();
        else if (id == E_ADEL) AlarmDel();
        return 0;
    }
    case WM_CLOSE: eRes = R_NONE; eDone = TRUE; return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
static HWND Ctl(int id, const wchar_t *cls, const wchar_t *txt, DWORD style, int kind = K_NONE) {
    if (kind) style |= BS_OWNERDRAW | WS_TABSTOP;
    HWND c = CreateWindowExW(0, cls, txt, WS_CHILD | style, 0, 0, 10, 10, ed, (HMENU)(INT_PTR)id, g_inst, NULL);
    SendMessageW(c, WM_SETFONT, (WPARAM)fN, TRUE); ec[id] = c; eKind[id] = (BYTE)kind; return c;
}
static void Btn(int id, const wchar_t *t) { Ctl(id, L"BUTTON", t, 0, K_BTN); }
static void Lab(int id, const wchar_t *t) { Ctl(id, L"STATIC", t, SS_LEFT | SS_NOTIFY); }     // SS_NOTIFY: Ctrl+щелчок по подсказке/ошибке копирует текст
static void Fld(int id, DWORD extra = 0) { Ctl(id, L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL | extra); }
static void MakeEd(void) {
    Lab(E_NOTE, L""); Lab(E_LAB + 0, Tr(L_CAL_ED_NAME)); Fld(E_TITLE); SendMessageW(ec[E_TITLE], EM_SETLIMITTEXT, 300, 0);
    Ctl(E_ALLDAY, L"BUTTON", Tr(L_CAL_ED_ALLDAY), 0, K_CHK);
    Lab(E_LAB + 1, Tr(L_CAL_ED_START)); Fld(E_SD); Btn(E_SPREV, L"\x2039"); Btn(E_SNEXT, L"\x203A"); Fld(E_ST);
    Lab(E_LAB + 2, Tr(L_CAL_ED_END)); Fld(E_ED); Btn(E_EPREV, L"\x2039"); Btn(E_ENEXT, L"\x203A"); Fld(E_ET);
    Lab(E_LAB + 3, Tr(L_CAL_ED_TZ)); Ctl(E_TZ, L"BUTTON", L"", 0, K_SEL); Lab(E_TZINFO, L"");
    Lab(E_LAB + 4, Tr(L_CAL_ED_REPEAT)); Ctl(E_REP, L"BUTTON", L"", 0, K_SEL);
    Lab(E_LAB + 5, Tr(L_CAL_ED_EVERY)); Fld(E_RINT, ES_NUMBER); Ctl(E_RUNIT, L"BUTTON", L"", 0, K_SEL);
    for (int i = 0; i < 7; i++) { wchar_t n[16]; Item(Tr(L_CAL_DAYS), i, n, 16); Ctl(E_RWD + i, L"BUTTON", n, 0, K_CHK); }
    Ctl(E_REND, L"BUTTON", L"", 0, K_SEL); Fld(E_RENDV);
    Lab(E_LAB + 6, Tr(L_CAL_ED_ALARMS)); Ctl(E_ALST, L"LISTBOX", L"", WS_TABSTOP | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT);
    Fld(E_ANUM, ES_NUMBER); Ctl(E_AUNIT, L"BUTTON", L"", 0, K_SEL); Btn(E_AADD, Tr(L_CAL_ED_AADD)); Btn(E_ADEL, Tr(L_CAL_ED_ADEL));
    Lab(E_LAB + 7, Tr(L_CAL_ED_LOC)); Fld(E_LOC); SendMessageW(ec[E_LOC], EM_SETLIMITTEXT, 300, 0);
    Lab(E_LAB + 8, Tr(L_CAL_ED_DESC)); Ctl(E_DESC, L"EDIT", L"", WS_TABSTOP | WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN); SendMessageW(ec[E_DESC], EM_SETLIMITTEXT, 100000, 0);
    Lab(E_LAB + 9, Tr(L_CAL_ED_SRC)); for (int i = 0; i < g_ncalSrc && i < 8; i++) Ctl(E_SRC + i, L"BUTTON", SrcName(i), 0, K_RAD);
    Ctl(E_KEEP, L"BUTTON", Tr(L_CAL_ED_KEEP), 0, K_CHK); Lab(E_ERR, L"");
    Btn(E_DEL, Tr(L_CAL_ED_DEL)); Btn(IDOK, Tr(L_CAL_ED_SAVE)); Btn(IDCANCEL, Tr(L_CANCEL));
}
static void FillEd(void) {                                   // событие -> поля
    Cal::Event *e = eEv; eBusy = TRUE;
    SetT(E_TITLE, e->summary ? e->summary : L""); SetT(E_LOC, e->loc ? e->loc : L"");
    { Buf b = {0}; if (e->desc) for (const wchar_t *p = e->desc; *p; p++) { if (*p == L'\n') BufAdd(&b, L"\r\n"); else if (*p != L'\r') BufAdd(&b, p, 1); } SetT(E_DESC, b.p ? b.p : L""); Free(b.p); }
    eVal[E_ALLDAY] = e->allDay; eS = e->start; eEn = e->allDay ? (e->end > e->start + 86400 ? e->end - 86400 : e->start) : (e->end < e->start ? e->start : e->end);
    wchar_t lt[80]; Cal::LocalTzid(lt, 80); eTzX[0] = 0;
    eVal[E_TZ] = TzIdxOf(e->allDay || !e->tzid ? lt : e->tzid);
    eNal = 0; for (int i = 0; i < e->nal && i < 16; i++) { int k = eNal++; while (k > 0 && eAl[k - 1] > e->alarms[i]) { eAl[k] = eAl[k - 1]; k--; } eAl[k] = e->alarms[i]; }
    AlarmsShow(); SetT(E_ANUM, L"10"); eVal[E_AUNIT] = 0;
    Cal::RuleSpec sp; BOOL simple = Cal::RuleSpecParse(e->rrule, e, &sp); int rep = 0;
    if (!e->rrule || !*e->rrule) rep = 0;
    else if (!simple) { eRaw = TRUE; rep = 6; memset(&sp, 0, sizeof sp); sp.interval = 1; }
    else rep = sp.interval == 1 && sp.endKind == 0 && (sp.freq != 2 || sp.wdMask == 0 || sp.wdMask == 1 << Cal::Weekday(Cal::FloorDiv(e->start, 86400))) ? sp.freq : 5;
    eVal[E_REP] = eRep0 = rep; eCust = FALSE;
    wchar_t t[24]; wsprintfW(t, L"%d", sp.interval < 1 ? 1 : sp.interval); SetT(E_RINT, t); eVal[E_RUNIT] = sp.freq ? sp.freq - 1 : 1;
    int wm = sp.wdMask ? sp.wdMask : 1 << Cal::Weekday(Cal::FloorDiv(e->start, 86400)); for (int i = 0; i < 7; i++) eVal[E_RWD + i] = (wm >> i) & 1;
    eVal[E_REND] = sp.endKind; if (sp.endKind == 1) Cal::FmtDay(t, sp.untilDay); else if (sp.endKind == 2) wsprintfW(t, L"%d", sp.count); else lstrcpyW(t, L"10"); SetT(E_RENDV, t);
    SetT(E_NOTE, Tr(e->hasRec ? L_CAL_ED_RECID : L_CAL_ED_SERIES));
    for (int i = 0; i < 8; i++) eVal[E_SRC + i] = i == eOrigSrc;
    EnableWindow(ec[E_KEEP], FALSE); eVal[E_KEEP] = FALSE;
    eBusy = FALSE; ShowFields();
}
// Диалог события: ev - рабочая копия (меняется при «Сохранить»). Возвращает R_SAVE / R_DELETE / R_NONE; *outSrc - выбранный источник (-1 - не выбран), *outKeep - оставить копию в прежнем.
static int RunModal(void) {
    EnableWindow(hw, FALSE); InterlockedExchange(&g_modal, 1);
    MSG msg;
    while (!eDone && GetMessageW(&msg, NULL, 0, 0) > 0) {
        if (msg.message == WM_KEYDOWN) {
            HWND f = GetFocus(); BOOL mine = f && (f == ed || IsChild(ed, f)); int id = mine && f != ed ? GetDlgCtrlID(f) : 0;
            if (mine && msg.wParam == VK_ESCAPE) { eRes = R_NONE; break; }
            if (mine && msg.wParam == VK_RETURN) {
                if (id == E_DESC && !(GetKeyState(VK_CONTROL) & 0x8000)) { /* перевод строки в описании */ }
                else if (id == E_ANUM) { SendMessageW(ed, WM_COMMAND, E_AADD, 0); continue; }
                else if (id > 0 && id < E_END && eKind[id] == K_BTN) { SendMessageW(f, BM_CLICK, 0, 0); continue; }
                else { SendMessageW(ed, WM_COMMAND, eDelMode ? IDCANCEL : IDOK, 0); continue; }
            }
        }
        if (!IsDialogMessage(ed, &msg)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    }
    InterlockedExchange(&g_modal, 0); EnableWindow(hw, TRUE);
    return eRes;
}
static void EdOpen(const wchar_t *title) {
    static BOOL reg; if (!reg) { RegClass(L"DKCalEd", EdProc, 0); reg = TRUE; }
    const Pal &P = dark ? ::kDark : ::kLight; hbBg = CreateSolidBrush(P.bg); hbFld = CreateSolidBrush(P.hdr);
    memset(ec, 0, sizeof ec); memset(eKind, 0, sizeof eKind); memset(eVal, 0, sizeof eVal); memset(eFr, 0, sizeof eFr);
    eDone = FALSE; eRes = R_NONE; eBusy = FALSE;
    ed = CreateWindowExW(WS_EX_DLGMODALFRAME, L"DKCalEd", title, WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN, 0, 0, 100, 100, hw, NULL, g_inst, NULL);
    DarkTitle(ed);
}
static void EdClose(void) {
    DestroyWindow(ed); ed = NULL; DeleteObject(hbBg); DeleteObject(hbFld); hbBg = hbFld = NULL;
    if (hw) { SetForegroundWindow(hw); SetFocus(hw); }
}
static int EditDlg(Cal::Event *ev, BOOL isNew, int origSrc, int *outSrc, BOOL *outKeep) {
    eEv = ev; eNew = isNew; eDelMode = FALSE; eRaw = FALSE; eOrigSrc = origSrc; eOutSrc = origSrc; eOutKeep = FALSE; eTzN = 0; eTzX[0] = 0; eNal = 0;
    { const char *a, *b; while (Cal::ZoneMapGet(eTzN, &a, &b)) eTzN++; }
    EdOpen(Tr(isNew ? L_CAL_ED_NEW : L_CAL_ED_EDIT)); MakeEd(); FillEd();
    ResizeEd(EdLayout()); CenterEd(); ShowWindow(ed, SW_SHOW); ForceFg(ed);
    SetFocus(ec[E_TITLE]); SendMessageW(ec[E_TITLE], EM_SETSEL, 0, -1);
    int r = RunModal(); *outSrc = eOutSrc; *outKeep = eOutKeep; EdClose(); return r;
}
// Удаление: R_DALL («удалить везде»), R_DHID («убрать только из DKeys») или R_NONE.
static int AskDelete(const Cal::Event *e) {
    eEv = (Cal::Event *)e; eDelMode = TRUE; eNew = FALSE; eRaw = FALSE; eOrigSrc = -1; eTzN = 0; eTzX[0] = 0; eNal = 0;
    EdOpen(Tr(L_CAL_DEL_TITLE));
    wchar_t sm[80], msg[200]; lstrcpynW(sm, e->summary && *e->summary ? e->summary : Tr(L_CAL_NOTITLE), 80); wsprintfW(msg, Tr(L_CAL_DEL_ASK), sm);
    Lab(E_DMSG, msg); SendMessageW(ec[E_DMSG], WM_SETFONT, (WPARAM)fB, TRUE);
    Lab(E_NOTE, e->rrule || e->hasRec ? Tr(L_CAL_DEL_SERIES) : L""); Lab(E_DHINT, Tr(L_CAL_DEL_HINT));
    Btn(E_DALL, Tr(L_CAL_DEL_ALL)); Btn(E_DHID, Tr(L_CAL_DEL_HIDE)); Btn(IDCANCEL, Tr(L_CANCEL));
    const int W = 540, X = 20; int y = 18, bw = (W - 2 * X - 16) / 3;
    Put(E_DMSG, X, y, W - 2 * X, 22, TRUE); y += 28;
    BOOL ser = e->rrule || e->hasRec; Put(E_NOTE, X, y, W - 2 * X, 18, ser); if (ser) y += 24;
    Put(E_DHINT, X, y, W - 2 * X, 42, TRUE); y += 54;
    Put(E_DALL, X, y, bw, 32, TRUE); Put(E_DHID, X + bw + 8, y, bw, 32, TRUE); Put(IDCANCEL, X + 2 * (bw + 8), y, bw, 32, TRUE); y += 32 + 18;
    RECT r = {0, 0, Sc(W), Sc(y)}; AdjustWindowRectExForDpi(&r, WS_POPUP | WS_CAPTION | WS_SYSMENU, FALSE, WS_EX_DLGMODALFRAME, dpi);
    SetWindowPos(ed, NULL, 0, 0, r.right - r.left, r.bottom - r.top, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE); CenterEd();
    ShowWindow(ed, SW_SHOW); ForceFg(ed); SetFocus(ec[E_DHID]);
    int rs = RunModal(); EdClose(); return rs == R_DALL || rs == R_DHID ? rs : R_NONE;
}
/* ---------- действия над событиями: каждое сразу пишет файл источника и перестраивает вид ---------- */
static BOOL pendRef;                                          // «Перечитать настройки» пришло, пока был открыт диалог: перечитать после него
static void Refresh(void);
static void Settle(void) { if (pendRef && !ed) { pendRef = FALSE; Refresh(); } }
static BOOL SrcSyncs(int si) { return si >= 0 && g_calSrc[si].sync; }
static const wchar_t *SrcId(int si) { return si >= 0 && si < g_ncalSrc ? g_calSrc[si].id : NULL; }
static BOOL Busy(void) { return ed || g_modal; }
static void EnsureShown(int si) {                             // событие в скрытом источнике не увидишь: включить показ
    if (si < 0 || g_calSrc[si].show) return;
    wchar_t k[40] = L"Show."; Cat(k, 40, g_calSrc[si].id); g_calSrc[si].show = TRUE; IniSet(L"Calendar", k, L"1");
}
static void Focus(int idx) {                                  // перейти к событию idx и выделить его
    if (idx < 0 || idx >= st.n) { Rebuild(); Inv(); return; }
    I64 d = LocalDay(st.ev[idx]);
    if (g_calView == 3 && d >= first && d < first + 30) { Rebuild(); selEv = idx; Inv(); return; }      // список не прыгает к началу события
    SetSel(d); selEv = idx; Inv();
}
static void NewEvent(I64 day, int hour = -1) {
    if (Busy()) return;
    Cal::Event w; memset(&w, 0, sizeof w); wchar_t u[80], tz[80]; Cal::NewUid(u, 80); Cal::SetStr(&w.uid, u);
    Cal::LocalTzid(tz, 80); Cal::SetStr(&w.tzid, tz[0] ? tz : NULL);
    int h = 9; if (day == today) { h = (int)((Cal::UtcToWall(Cal::NowUtc(), L"") - today * 86400) / 3600) + 1; if (h > 22) h = 22; }
    if (hour >= 0 && hour < 24) h = hour;
    w.start = day * 86400 + h * 3600; w.end = w.start + 3600; if (g_calAlarm > 0) Cal::AddAlarm(&w, g_calAlarm);
    int si = DefSrc(), os = si; BOOL keep = FALSE;
    if (EditDlg(&w, TRUE, si, &os, &keep) == R_SAVE) {
        if (os < 0) os = si;
        Cal::SetStr(&w.source, g_calSrc[os].id); Cal::Touch(&w); EnsureShown(os);
        Cal::Event *e = Cal::StoreNew(&st); *e = w; int k = (int)(e - st.ev); memset(&w, 0, sizeof w);
        SaveSrc(g_calSrc[os].id); Focus(k); CalHookEv(1, &st.ev[k]);
    } else Cal::EventFree(&w);
    Settle();
}
static void DeleteFlow(int idx) {
    if (idx < 0 || idx >= st.n || Busy()) return;
    int r = AskDelete(&st.ev[idx]); Settle();
    if (r == R_NONE || idx >= st.n) return;
    int s = SrcOf(&st.ev[idx]); wchar_t id[24]; lstrcpynW(id, s >= 0 ? g_calSrc[s].id : L"", 24);
    if (r == R_DALL) Cal::DeleteEvent(&st, idx, TRUE, SrcSyncs(s)); else Cal::DeleteEvent(&st, idx, FALSE, FALSE);
    if (s >= 0) SaveSrc(id);
    selEv = -1; Rebuild(); Inv();
}
static void EditEvent(int idx) {
    if (idx < 0 || idx >= st.n || Busy()) return;
    Cal::Event w; Cal::EventClone(&w, &st.ev[idx]);
    int s0 = SrcOf(&w), os = s0; BOOL keep = FALSE;
    int r = EditDlg(&w, FALSE, s0, &os, &keep);
    if (r == R_DELETE) { Cal::EventFree(&w); DeleteFlow(idx); return; }
    if (r != R_SAVE || pendRef) { Cal::EventFree(&w); Settle(); return; }          // перечитали настройки - индекс мог устареть
    if (os < 0) os = s0 < 0 ? 0 : s0;
    Cal::Touch(&w); Cal::EventTake(&st.ev[idx], &w); int k = idx;
    if (os != s0) {
        EnsureShown(os); k = Cal::MoveEvent(&st, idx, g_calSrc[os].id, keep, SrcSyncs(s0));
        if (s0 >= 0) SaveSrc(g_calSrc[s0].id);
    }
    SaveSrc(g_calSrc[os].id); Focus(k); if (k >= 0 && k < st.n) CalHookEv(2, &st.ev[k]);
}
static void DupEv(int idx) {
    if (idx < 0 || idx >= st.n) return;
    int s = SrcOf(&st.ev[idx]); int k = Cal::MoveEvent(&st, idx, s >= 0 ? g_calSrc[s].id : g_calSrc[0].id, TRUE, FALSE);
    if (s >= 0) SaveSrc(g_calSrc[s].id);
    Focus(k);
}
static void MoveEv(int idx, int ns) {
    if (idx < 0 || idx >= st.n || ns < 0 || ns >= g_ncalSrc) return;
    int s0 = SrcOf(&st.ev[idx]); if (s0 == ns) return;
    EnsureShown(ns); int k = Cal::MoveEvent(&st, idx, g_calSrc[ns].id, FALSE, SrcSyncs(s0));
    if (s0 >= 0) SaveSrc(g_calSrc[s0].id);
    SaveSrc(g_calSrc[ns].id); Focus(k);
}
static BOOL IsTask(const Cal::Event &e) { return e.extra && Cal::FindStr(e.extra, L"X-DKEYS-TASK"); }     // задача Google Tasks (gtasks.py)
static BOOL IsDone(const Cal::Event &e) { return e.summary && e.summary[0] == 0x2713; }                  // «✓ название» - выполнена
static void ToggleDone(int idx) {
    if (idx < 0 || idx >= st.n) return;
    Cal::Event *e = &st.ev[idx]; const wchar_t *old = e->summary ? e->summary : L""; wchar_t *n;
    if (IsDone(*e)) { const wchar_t *p = old + 1; while (*p == L' ') p++; n = Dup(p); }
    else { n = (wchar_t *)Alloc((lstrlenW(old) + 3) * sizeof(wchar_t)); n[0] = 0x2713; n[1] = L' '; lstrcpyW(n + 2, old); }
    int s = SrcOf(e); Cal::SetStr(&e->summary, n); Free(n); Cal::Touch(e); if (s >= 0) SaveSrc(g_calSrc[s].id);
    Rebuild(); Inv();
}
static void Unhide(int idx) {
    if (idx < 0 || idx >= st.n) return;
    int s = SrcOf(&st.ev[idx]); Cal::SetHidden(&st, idx, FALSE); if (s >= 0) SaveSrc(g_calSrc[s].id);
    Rebuild(); Inv();
}
static void QuickAdd(void) {                                   // строка быстрого ввода: «завтра 15:00 встреча» -> событие в источнике по умолчанию
    int n = GetWindowTextLengthW(hQuick); if (n <= 0) return;
    wchar_t *t = (wchar_t *)Alloc((n + 1) * sizeof(wchar_t)); GetWindowTextW(hQuick, t, n + 1);
    Cal::Quick q; BOOL ok = Cal::QuickParse(t, Cal::UtcToWall(Cal::NowUtc(), L""), sel, &q); Free(t);
    if (ok) {
        int si = DefSrc(); EnsureShown(si);
        Cal::Event *e = Cal::StoreNew(&st); int k = (int)(e - st.ev); wchar_t u[80], tz[80], rr[200];
        Cal::NewUid(u, 80); Cal::SetStr(&e->uid, u); Cal::SetStr(&e->summary, q.summary); Cal::SetStr(&e->source, g_calSrc[si].id);
        e->allDay = q.allDay; e->start = q.start; e->end = q.end;
        if (!q.allDay) { Cal::LocalTzid(tz, 80); Cal::SetStr(&e->tzid, tz[0] ? tz : NULL); if (g_calAlarm > 0) Cal::AddAlarm(e, g_calAlarm); }
        Cal::RuleBuild(q.rule, q.allDay, q.allDay ? L"" : (e->tzid ? e->tzid : L""), rr, 200); if (rr[0]) Cal::SetStr(&e->rrule, rr);
        Cal::Touch(e); SaveSrc(g_calSrc[si].id); SetWindowTextW(hQuick, L""); Focus(k); CalHookEv(1, &st.ev[k]);
    }
    Free(q.summary);
}
struct AddRes { wchar_t title[100]; I64 wall; BOOL allDay; };     // wall - местное начало
// Действие «calendar add|remind ФРАЗА»: событие по быстрому вводу в источнике по умолчанию (remind - напоминание в момент начала, иначе DefaultAlarm).
// Окно открыто - добавляется в его хранилище, закрыто - во временное (файл источника читается и пишется целиком).
static BOOL AddText(const wchar_t *text, BOOL remind, AddRes *r) {
    Cal::Quick q; I64 now = Cal::UtcToWall(Cal::NowUtc(), L"");
    if (!text || !*text || !Cal::QuickParse(text, now, Cal::FloorDiv(now, 86400), &q)) return FALSE;
    Cal::Store tmp; memset(&tmp, 0, sizeof tmp); int si = DefSrc(); Cal::Store *S = &st;
    if (!hw) { wchar_t p[MAX_PATH]; SrcPath(g_calSrc[si].id, p); Cal::LoadFile(&tmp, p, g_calSrc[si].id); S = &tmp; } else EnsureShown(si);
    Cal::Event *e = Cal::StoreNew(S); int k = (int)(e - S->ev); wchar_t u[80], tz[80], rr[200];
    Cal::NewUid(u, 80); Cal::SetStr(&e->uid, u); Cal::SetStr(&e->summary, q.summary); Cal::SetStr(&e->source, g_calSrc[si].id);
    e->allDay = q.allDay; e->start = q.start; e->end = q.end;
    if (!q.allDay) { Cal::LocalTzid(tz, 80); Cal::SetStr(&e->tzid, tz[0] ? tz : NULL); }
    if (remind) Cal::AddAlarm(e, 0); else if (!q.allDay && g_calAlarm > 0) Cal::AddAlarm(e, g_calAlarm);
    Cal::RuleBuild(q.rule, q.allDay, q.allDay ? L"" : (e->tzid ? e->tzid : L""), rr, 200); if (rr[0]) Cal::SetStr(&e->rrule, rr);
    Cal::Touch(e); SaveSrcS(S, g_calSrc[si].id);
    lstrcpynW(r->title, q.summary, 100); r->wall = q.start; r->allDay = q.allDay;
    if (!g_calFromHook) CalHookEv(1, e);                                  // событие, добавленное скриптом из OnCreate/OnChange/OnReminder, OnCreate не вызывает
    if (hw) Focus(k);
    Cal::StoreFree(&tmp); Free(q.summary); return TRUE;
}
static void CycleSel(int dir) {                                // Tab / Shift+Tab: следующее событие выбранного дня
    int c = (int)(sel - first); if (c < 0 || c >= GRID) return;
    int a = dl.off[c], n = dl.off[c + 1] - a; if (n <= 0) return;
    int cur = -1; for (int k = 0; k < n; k++) if (ol.a[dl.items[a + k]].ev == selEv) cur = k;
    int k = cur < 0 ? (dir > 0 ? 0 : n - 1) : (cur + dir + n) % n;
    selEv = ol.a[dl.items[a + k]].ev; Inv();
}
/* ввод в видах «неделя», «день», «список» */
static I64 CurSec(const TG &g, int x, int y) {                 // местные секунды под курсором (колонка зажата в видимые)
    int c = (x - g.gx) * g.ncol / g.gw; if (c < 0) c = 0; if (c >= g.ncol) c = g.ncol - 1;
    I64 s = (I64)(y - g.tTop + tsc) * 3600 / g.hh; if (s < 0) s = 0; if (s > 86399) s = 86399;
    return (first + c) * 86400 + s;
}
static void DragMove(int x, int y) {
    if (dOcc < 0) return;
    if (!dMoved && (x - dP0.x < Sc(4) && dP0.x - x < Sc(4)) && (y - dP0.y < Sc(4) && dP0.y - y < Sc(4))) return;
    TG g; TimeGeo(&g); const Cal::Event &e = st.ev[ol.a[dOcc].ev];
    DragApply(dMode, dS0, dE0, CurSec(g, x, y) - dRaw0, e.rrule && *e.rrule != 0, &dS, &dE);   // у повторяющегося день менять нельзя (правило задаёт дни)
    dMoved = TRUE; BuildBlocks(); Inv();
}
static void DragEnd(BOOL apply) {
    if (dOcc < 0) return;
    int oc = dOcc, mv = dMoved; dOcc = -1; dMoved = FALSE; if (GetCapture() == hw) ReleaseCapture();
    if (apply && mv && (dS != dS0 || dE != dE0)) {
        int ev = ol.a[oc].ev; Cal::Event *e = &st.ev[ev]; int s = SrcOf(e); wchar_t id[24]; lstrcpynW(id, s >= 0 ? g_calSrc[s].id : L"", 24);
        e->start += dS - dS0; e->end += dE - dE0; Cal::Touch(e);
        SaveSrc(id); Rebuild(); selEv = ev; CalHookEv(2, &st.ev[ev]);
    }
    Inv();
}
static void ListStep(int dir) {                                // список: выбрать следующее / предыдущее событие
    BuildBlocks(); int cur = -1;
    for (int i = 0; i < ntb; i++) if (tb[i].occ >= 0 && ol.a[tb[i].occ].ev == selEv) { cur = i; break; }
    int i = cur; do { i += dir; } while (i >= 0 && i < ntb && tb[i].occ < 0);
    if (i < 0 || i >= ntb) { if (cur >= 0) return; for (i = 0; i < ntb && tb[i].occ < 0; i++); if (i >= ntb) return; }
    selEv = ol.a[tb[i].occ].ev; int top = G.wd.top, bot = G.grid.bottom;
    if (tb[i].r.top < top) lsc -= top - tb[i].r.top; else if (tb[i].r.bottom > bot) lsc += tb[i].r.bottom - bot;
    Inv();
}
static void ClickTime(int x, int y, BOOL dbl) {
    BuildBlocks(); TG g; if (g_calView != 3) TimeGeo(&g);
    int i = HitTB(x, y);
    if (i >= 0) {
        int ev = ol.a[tb[i].occ].ev;
        if (g_calView != 3) SelDay(first + tb[i].day);
        selEv = ev; Inv();
        if (dbl) { EditEvent(ev); return; }
        if (g_calView != 3 && !tb[i].ad) {                     // начать перетаскивание; у нижнего края - растягивание
            dOcc = tb[i].occ; dMode = y >= tb[i].r.bottom - Sc(6) ? 1 : 0; dS0 = dS = locStart[dOcc]; dE0 = dE = locEnd[dOcc];
            dP0.x = x; dP0.y = y; dMoved = FALSE; dRaw0 = CurSec(g, x, y); SetCapture(hw);
        }
        return;
    }
    if (g_calView == 3) return;
    int c = ColAt(g, x); if (c < 0) return;
    if (y >= G.wd.top && y < G.wd.bottom) { SelDay(first + c); return; }
    if (y >= g.adTop && y < g.adBot) { NewEvent(first + c); return; }
    if (y >= g.tTop && y < g.tBot) NewEvent(first + c, (y - g.tTop + tsc) / g.hh);
}
static void Context(int x, int y) {                            // правая кнопка: меню события или «новое событие»
    Lay(); POINT pp = {x, y};
    if (g_calPanel && PtInRect(&G.panel, pp)) { for (int i = 0; i < g_ncalSrc && i < 8; i++) if (PtInRect(&G.src[i], pp)) { SrcMenu(i, x, y); return; } return; }
    int c, ev = -1, hr = -1;
    if (g_calView == 0) { ev = PlateAt(x, y, &c); if (c < 0) return; }
    else {
        BuildBlocks(); int i = HitTB(x, y); c = -1;
        if (i >= 0) { ev = ol.a[tb[i].occ].ev; c = tb[i].day; }
        else if (g_calView != 3) { TG g; TimeGeo(&g); c = ColAt(g, x); if (y >= g.tTop && y < g.tBot) hr = (y - g.tTop + tsc) / g.hh; }
        if (c < 0 && g_calView != 3) return;
        if (g_calView == 3 && ev < 0) return;
    }
    if (g_calView == 0) SetSel(first + c); else SelDay(first + c);
    if (ev >= 0) selEv = ev; Inv();
    HMENU m = CreatePopupMenu(), mv = NULL; int ns = g_ncalSrc < 8 ? g_ncalSrc : 8;
    if (ev >= 0) {
        int s0 = SrcOf(&st.ev[ev]); BOOL hid = st.ev[ev].hidden;
        AppendMenuW(m, MF_STRING, 1, Tr(L_CAL_M_EDIT)); AppendMenuW(m, MF_STRING, 2, Tr(L_CAL_M_DUP));
        if (ns > 1) { mv = CreatePopupMenu(); for (int i = 0; i < ns; i++) if (i != s0) AppendMenuW(mv, MF_STRING, 10 + i, SrcName(i)); AppendMenuW(m, MF_POPUP, (UINT_PTR)mv, Tr(L_CAL_M_MOVE)); }
        if (hid) AppendMenuW(m, MF_STRING, 4, Tr(L_CAL_M_UNHIDE));
        if (IsTask(st.ev[ev])) AppendMenuW(m, MF_STRING, 6, Tr(IsDone(st.ev[ev]) ? L_CAL_M_UNDONE : L_CAL_M_DONE));
        AppendMenuW(m, MF_SEPARATOR, 0, NULL); AppendMenuW(m, MF_STRING, 3, Tr(L_CAL_M_DEL));
    } else AppendMenuW(m, MF_STRING, 5, Tr(L_CAL_M_NEW));
    POINT p = {x, y}; ClientToScreen(hw, &p); g_menuOpen = TRUE;
    int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON, p.x, p.y, 0, hw, NULL);
    g_menuOpen = FALSE; DestroyMenu(m);
    if (cmd == 1) EditEvent(ev); else if (cmd == 2) DupEv(ev); else if (cmd == 3) DeleteFlow(ev); else if (cmd == 4) Unhide(ev); else if (cmd == 6) ToggleDone(ev);
    else if (cmd == 5) NewEvent(sel, hr); else if (cmd >= 10) MoveEv(ev, cmd - 10);
}

/* ввод и окно */
static void Click(int x, int y, BOOL dbl) {
    Lay(); POINT p = {x, y};
    if (hQuick && PtInRect(&G.qbox, p)) { SetFocus(hQuick); return; }
    SetFocus(hw);
    if (g_calPanel && PtInRect(&G.panel, p)) {
        if (PtInRect(&G.mPrev, p)) { AddMonths(&mY, &mM, -1); Inv(); }
        else if (PtInRect(&G.mNext, p)) { AddMonths(&mY, &mM, 1); Inv(); }
        else if (PtInRect(&G.mGrid, p)) { if (dbl) NewEvent(sel); else SetSel(GridStart(mY, mM, g_calWs) + (y - G.mGrid.top) / G.mrh * 7 + (x - G.mGrid.left) / G.mcw); }
        else if (PtInRect(&G.hid, p)) { g_calHid = !g_calHid; IniSet(L"Calendar", L"ShowHidden", g_calHid ? L"1" : L"0"); Rebuild(); Inv(); }
        else if (HasProv() && PtInRect(&G.sst, p) && (GetKeyState(VK_CONTROL) & 0x8000)) { wchar_t t[400]; BOOL er; StatusText(t, 400, &er); CopyText(t); }   // Ctrl+щелчок по статусу синхронизации
        else if (PtInRect(&G.rem, p)) { g_calRem = !g_calRem; IniSet(L"Calendar", L"Reminders", g_calRem ? L"1" : L"0"); RemSync(); Inv(); }
        else if (HasProv() && PtInRect(&G.sbtn, p)) SyKick(AllMask(), TRUE);
        else if (HasProv() && PtInRect(&G.cbtn, p)) ConnectMenu(x, y);
        else for (int i = 0; i < g_ncalSrc && i < 8; i++) if (PtInRect(&G.src[i], p)) {
            wchar_t k[40] = L"Show."; Cat(k, 40, g_calSrc[i].id);
            g_calSrc[i].show = !g_calSrc[i].show; IniSet(L"Calendar", k, g_calSrc[i].show ? L"1" : L"0"); Rebuild(); Inv();
        }
        return;
    }
    if (PtInRect(&G.tgl, p)) { g_calPanel = !g_calPanel; Inv(); }
    else if (PtInRect(&G.prev, p)) GoNav(-1);
    else if (PtInRect(&G.next, p)) GoNav(1);
    else if (PtInRect(&G.tod, p)) GoToday();
    else if (PtInRect(&G.dm, p)) DropMenu(FALSE);
    else if (PtInRect(&G.dy, p)) DropMenu(TRUE);
    else if (PtInRect(&G.add, p)) NewEvent(sel);
    else if (PtInRect(&G.vw[0], p) || PtInRect(&G.vw[1], p) || PtInRect(&G.vw[2], p) || PtInRect(&G.vw[3], p)) { for (int i = 0; i < 4; i++) if (PtInRect(&G.vw[i], p)) SetView(i); }
    else if (g_calView != 0) ClickTime(x, y, dbl);
    else {
        int cc = CellAt(x, y);
        if (cc >= 0) { RECT cr, pr; CellRc(cc, &cr); pr = PlusRc(cr); if (PtInRect(&pr, p)) { SetSel(first + cc); NewEvent(first + cc); return; } }
        if (dbl) { if (cc >= 0) { if (selEv >= 0) EditEvent(selEv); else { SetSel(first + cc); SetView(2); } } }   // двойной щелчок: по событию - правка, по дню - открыть день
        else { int c, ev = PlateAt(x, y, &c); if (c >= 0) { SetSel(first + c); selEv = ev; Inv(); } }
    }
}
static void Save(void) {                                      // положение, размер и панель - в ini
    if (!hw) return;
    WINDOWPLACEMENT wp; wp.length = sizeof wp; wchar_t v[64];
    if (GetWindowPlacement(hw, &wp)) {
        const RECT &r = wp.rcNormalPosition; BOOL mx = wp.showCmd == SW_SHOWMAXIMIZED || (wp.flags & WPF_RESTORETOMAXIMIZED);
        g_calWin[0] = r.left; g_calWin[1] = r.top; g_calWin[2] = r.right - r.left; g_calWin[3] = r.bottom - r.top; g_calWin[4] = mx;
        wsprintfW(v, L"%d,%d,%d,%d,%d", g_calWin[0], g_calWin[1], g_calWin[2], g_calWin[3], g_calWin[4]); IniSet(L"Calendar", L"Window", v);
    }
    IniSet(L"Calendar", L"Panel", g_calPanel ? L"1" : L"0");
}
static void Close(void) { if (hw && !ed) { Save(); DestroyWindow(hw); } }
static void Key(UINT vk) {
    BOOL ctl = GetKeyState(VK_CONTROL) < 0, shf = GetKeyState(VK_SHIFT) < 0;
    switch (vk) {
    case VK_ESCAPE: if (dOcc >= 0) { DragEnd(FALSE); break; } if (selEv >= 0) { selEv = -1; Inv(); } else Close(); break;
    case VK_LEFT: if (g_calView == 3) GoNav(-1); else SetSel(sel - 1); break;
    case VK_RIGHT: if (g_calView == 3) GoNav(1); else SetSel(sel + 1); break;
    case VK_UP: if (g_calView == 0) SetSel(sel - 7); else if (g_calView == 3) ListStep(-1); else { tsc -= Sc(44); Inv(); } break;
    case VK_DOWN: if (g_calView == 0) SetSel(sel + 7); else if (g_calView == 3) ListStep(1); else { tsc += Sc(44); Inv(); } break;
    case VK_PRIOR: if (g_calView == 0) GoMonth(ctl ? -12 : -1); else GoNav(-1); break;
    case VK_NEXT: if (g_calView == 0) GoMonth(ctl ? 12 : 1); else GoNav(1); break;
    case VK_HOME: GoToday(); break;
    case VK_TAB: if (g_calView == 3) ListStep(shf ? -1 : 1); else CycleSel(shf ? -1 : 1); break;
    case VK_RETURN: if (selEv >= 0) EditEvent(selEv); break;
    case VK_DELETE: if (selEv >= 0) DeleteFlow(selEv); break;
    case VK_INSERT: SetFocus(hQuick); break;
    case 'M': case 'W': case 'D': case 'L': if (!ctl) SetView(vk == 'M' ? 0 : vk == 'W' ? 1 : vk == 'D' ? 2 : 3); break;
    case 'N': if (ctl) NewEvent(sel); else SetFocus(hQuick); break;
    }
}
static LRESULT CALLBACK QuickProc(HWND h, UINT m, WPARAM w, LPARAM l) {      // поле быстрого ввода: Enter - добавить, Esc - очистить и вернуться к календарю; подсказка рисуется поверх пустого поля
    switch (m) {
    case WM_KEYDOWN:
        if (w == VK_RETURN) { QuickAdd(); return 0; }
        if (w == VK_ESCAPE) { SetWindowTextW(h, L""); SetFocus(hw); return 0; }
        break;
    case WM_CHAR: if (w == VK_RETURN || w == VK_ESCAPE) return 0; break;
    case WM_PAINT: {
        LRESULT r = CallWindowProcW(quickOld, h, m, w, l);
        if (!GetWindowTextLengthW(h) && GetFocus() != h) {
            HDC dc = GetDC(h); RECT rc; GetClientRect(h, &rc); SelectObject(dc, fN); SetBkMode(dc, TRANSPARENT);
            Txt(dc, Tr(L_CAL_QHINT), rc, (dark ? ::kDark : ::kLight).dim, DT_LEFT | DT_END_ELLIPSIS); ReleaseDC(h, dc);
        }
        return r;
    }
    case WM_SETFOCUS: case WM_KILLFOCUS: { LRESULT r = CallWindowProcW(quickOld, h, m, w, l); InvalidateRect(h, NULL, TRUE); return r; }
    }
    return CallWindowProcW(quickOld, h, m, w, l);
}
static LRESULT CALLBACK Proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_CREATE:
        hw = h; dpi = GetDpiForWindow(h); dark = IsDark(); MakeFonts(); DarkTitle(h); MakeQBrush(); SetTimer(h, 1, 30000, NULL);
        SendMessageW(h, WM_SETICON, ICON_SMALL, (LPARAM)g_icon); SendMessageW(h, WM_SETICON, ICON_BIG, (LPARAM)g_icon);
        hQuick = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 0, 0, 10, 10, h, (HMENU)(INT_PTR)99, g_inst, NULL);
        SendMessageW(hQuick, WM_SETFONT, (WPARAM)fN, TRUE); SendMessageW(hQuick, EM_SETLIMITTEXT, 300, 0); memset(&lastQ, 0, sizeof lastQ);
        quickOld = (WNDPROC)SetWindowLongPtrW(hQuick, GWLP_WNDPROC, (LONG_PTR)QuickProc);
        return 0;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); RECT rc; GetClientRect(h, &rc);
        HDC md = CreateCompatibleDC(dc); HBITMAP bm = CreateCompatibleBitmap(dc, rc.right, rc.bottom); HGDIOBJ ob = SelectObject(md, bm);
        Paint(md, rc.right, rc.bottom);
        BitBlt(dc, 0, 0, rc.right, rc.bottom, md, 0, 0, SRCCOPY);
        SelectObject(md, ob); DeleteObject(bm); DeleteDC(md); EndPaint(h, &ps); return 0;
    }
    case WM_CTLCOLOREDIT:
        if ((HWND)l == hQuick) { const Pal &P = dark ? ::kDark : ::kLight; SetTextColor((HDC)w, P.fg); SetBkColor((HDC)w, P.hdr); return (LRESULT)hbrQ; }
        break;
    case WM_SIZE: Inv(); return 0;
    case WM_GETMINMAXINFO: { MINMAXINFO *mi = (MINMAXINFO *)l; mi->ptMinTrackSize.x = Sc(770) + (g_calPanel ? Sc(232) : 0); mi->ptMinTrackSize.y = Sc(420); return 0; }
    case WM_LBUTTONDOWN: Click((short)LOWORD(l), (short)HIWORD(l), FALSE); return 0;
    case WM_LBUTTONDBLCLK: Click((short)LOWORD(l), (short)HIWORD(l), TRUE); return 0;
    case WM_RBUTTONUP: Context((short)LOWORD(l), (short)HIWORD(l)); return 0;
    case WM_MOUSEMOVE: if (dOcc >= 0 && (w & MK_LBUTTON)) DragMove((short)LOWORD(l), (short)HIWORD(l)); return 0;
    case WM_LBUTTONUP: DragEnd(TRUE); return 0;
    case WM_CAPTURECHANGED: if (dOcc >= 0 && (HWND)l != h) { dOcc = -1; dMoved = FALSE; Inv(); } return 0;
    case WM_MOUSEWHEEL:
        if (g_calView != 0) { int dy = GET_WHEEL_DELTA_WPARAM(w) * Sc(60) / WHEEL_DELTA; if (g_calView == 3) lsc -= dy; else tsc -= dy; if (dOcc >= 0) { POINT q; GetCursorPos(&q); ScreenToClient(h, &q); DragMove(q.x, q.y); } Inv(); return 0; }
        wheelAcc += GET_WHEEL_DELTA_WPARAM(w);
        while (wheelAcc >= WHEEL_DELTA) { wheelAcc -= WHEEL_DELTA; GoMonth(-1); }
        while (wheelAcc <= -WHEEL_DELTA) { wheelAcc += WHEEL_DELTA; GoMonth(1); }
        return 0;
    case WM_KEYDOWN: Key((UINT)w); return 0;
    case WM_TIMER: {                                                        // сменились сутки: сегодня переезжает (вместе с выбором, если выбран был он)
        I64 t = TodayLocal();
        if (t != today) { BOOL follow = sel == today; today = t; if (follow) SetSel(t); else Inv(); }
        return 0;
    }
    case WM_SETTINGCHANGE:
        if (l && !lstrcmpW((LPCWSTR)l, L"ImmersiveColorSet")) { dark = IsDark(); DarkTitle(h); MakeQBrush(); Inv(); if (hQuick) InvalidateRect(hQuick, NULL, TRUE); }
        return 0;
    case WM_DPICHANGED:
        dpi = HIWORD(w); MakeFonts(); if (hQuick) SendMessageW(hQuick, WM_SETFONT, (WPARAM)fN, TRUE); memset(&lastQ, 0, sizeof lastQ);
        if (!placing) { const RECT *r = (const RECT *)l; SetWindowPos(h, NULL, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE); }
        Inv(); return 0;
    case WM_CLOSE: Close(); return 0;
    case WM_DESTROY: {
        KillTimer(h, 1); hw = NULL; hQuick = NULL; Cleanup();
        if (hbrQ) { DeleteObject(hbrQ); hbrQ = NULL; }
        HFONT *f[4] = {&fN, &fB, &fT, &fS}; for (int i = 0; i < 4; i++) if (*f[i]) { DeleteObject(*f[i]); *f[i] = NULL; }
        return 0;
    }
    }
    return DefWindowProcW(h, m, w, l);
}
static void Open(void) {
    if (hw) { if (IsIconic(hw)) ShowWindow(hw, SW_RESTORE); SetForegroundWindow(hw); return; }
    static BOOL reg; if (!reg) { RegClass(L"DKCal", Proc, CS_DBLCLKS); reg = TRUE; }
    today = TodayLocal(); Load(); needScroll = TRUE; lsc = 0; SetSel(today);       // сразу на сегодня, вид из [Calendar] View
    placing = TRUE;
    HWND h = CreateWindowExW(0, L"DKCal", Tr(L_CAL_WND), WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, 0, 0, 100, 100, NULL, NULL, g_inst, NULL);
    if (!h) { placing = FALSE; Cleanup(); return; }
    POINT pt; GetCursorPos(&pt); MONITORINFO mi; mi.cbSize = sizeof mi; GetMonitorInfoW(MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST), &mi);
    RECT wa = mi.rcWork, r = Mk(g_calWin[0], g_calWin[1], g_calWin[0] + g_calWin[2], g_calWin[1] + g_calWin[3]);
    BOOL saved = g_calWin[2] > 200 && g_calWin[3] > 200 && MonitorFromRect(&r, MONITOR_DEFAULTTONULL) != NULL;
    WINDOWPLACEMENT wp; memset(&wp, 0, sizeof wp); wp.length = sizeof wp; wp.ptMinPosition.x = wp.ptMinPosition.y = wp.ptMaxPosition.x = wp.ptMaxPosition.y = -1;
    if (saved) { wp.rcNormalPosition = r; wp.showCmd = g_calWin[4] ? SW_SHOWMAXIMIZED : SW_SHOW; SetWindowPlacement(h, &wp); }
    else {                                                                  // по умолчанию - по центру монитора с курсором
        int sw = wa.right - wa.left, sh = wa.bottom - wa.top, w = Sc(1000), hh = Sc(700);
        if (w > sw * 9 / 10) w = sw * 9 / 10;
        if (hh > sh * 9 / 10) hh = sh * 9 / 10;
        SetWindowPos(h, NULL, wa.left + (sw - w) / 2, wa.top + (sh - hh) / 2, w, hh, SWP_NOZORDER | SWP_NOACTIVATE); ShowWindow(h, SW_SHOW);
    }
    placing = FALSE; SetForegroundWindow(h);
    if (g_calSyncMin > 0) SyKick(AllMask(), FALSE);                         // открыли окно - свежие данные из подключённых источников
}
static void Refresh(void) { if (!hw) return; if (ed) { pendRef = TRUE; return; } today = TodayLocal(); Load(); Rebuild(); Inv(); }      // после «Перечитать настройки»
static void OpenOn(I64 day, const wchar_t *uid) {              // из напоминания: окно на день вхождения, событие выделено
    Open(); if (!hw) return;
    if (Busy()) { SetForegroundWindow(hw); return; }
    int idx = -1; for (int i = 0; i < st.n; i++) if (st.ev[i].uid && !st.ev[i].deleted && !lstrcmpW(st.ev[i].uid, uid) && (idx < 0 || !st.ev[i].hasRec)) idx = i;
    if (idx >= 0) EnsureShown(SrcOf(&st.ev[idx]));
    SetSel(day); if (idx >= 0) selEv = idx;
    Inv();
}
static void OpenView(I64 day, int view) {                      // действия calendar today|tomorrow|week: окно на дне в нужном виде (0 месяц, 1 неделя, 2 день)
    Open(); if (!hw) return;
    if (Busy()) { SetForegroundWindow(hw); return; }
    SetView(view); SetSel(day); Inv();
}
} // namespace CalNs
static void CalOpenOn(Cal::I64 day, const wchar_t *uid) { CalNs::OpenOn(day, uid); }
static void CalOpen(void) { CalNs::Open(); }
static void CalRefresh(void) { CalNs::SyReload(); CalNs::Refresh(); }
static void CalSyncNow(void) { CalNs::SyKick(CalNs::AllMask(), TRUE); }
static void CalSyncStart(void) { CalNs::SyStart(); }
static void CalSyncTimer(UINT id) { CalNs::SyTimer(id); }
static void CalSyncDone(void *job) { CalNs::syDone = (CalNs::SyJob *)job; CalNs::SyFinish(); }
static void CalSetupDone(void) { CalDiscover(); CalNs::syQ = CalNs::sySoon = 0; CalNs::Refresh(); CalNs::SyKick(CalNs::AllMask(), TRUE); }
static void CalClose(void) { CalNs::Close(); }

/* ---------- напоминания календаря ---------- */
// Планировщик в главном потоке (таймер TID_REM): свой набор событий из memory\calendar\*.ics (перечитывается раз в 5 минут и при любой правке календаря),
// расчёт срабатываний, журнал и отложенные - в calendar.h (проверка: tests\run.cmd). Показ - окно-стопка в углу экрана без фокуса (DKRem).
// В игре на весь экран, презентации и при блокировке ничего не показывается и не отмечается: всё накопленное всплывает после (много пропущенного - одной сводкой).
// Журнал: memory\calendar\fired.txt, отложенное: snooze.txt.
namespace RemNs {
using Cal::I64;
struct Card { int id, n, nl, alarm; BOOL sum, allDay; wchar_t *uid, *title, *loc, *lines; I64 occ, end, wall; COLORREF col; ULONGLONG expire; };      // sum - сводка пропущенного (n событий, nl строк текста)
enum { MAXC = 24, VIS = 4, H_SNZ = 1, H_ARR, H_OPEN, H_CLOSE };
struct Geo { int top[VIS + 1], h[VIS], nvis, foot, total; };
static Cal::Store st; static Cal::FireList fl; static Cal::SeenList seen; static I64 builtAt; static BOOL dirty = TRUE, loaded, dark;
static Card cards[MAXC]; static int nc, nextId = 1, dpi = 96, hotC = -1, hotB, ticks;
static HWND hw; static HFONT fN, fT; static int fontDpi;

static int Sc(int v) { return MulDiv(v, dpi, 96); }
static RECT Mk(int l, int t, int r, int b) { RECT x = {l, t, r, b}; return x; }
static void Fill(HDC dc, const RECT &r, COLORREF c) { SetBkColor(dc, c); ExtTextOutW(dc, 0, 0, ETO_OPAQUE, &r, NULL, 0, NULL); }
static void Frame(HDC dc, const RECT &r, COLORREF c) { RECT a = Mk(r.left, r.top, r.right, r.top + 1), b = Mk(r.left, r.bottom - 1, r.right, r.bottom), l = Mk(r.left, r.top, r.left + 1, r.bottom), x = Mk(r.right - 1, r.top, r.right, r.bottom); Fill(dc, a, c); Fill(dc, b, c); Fill(dc, l, c); Fill(dc, x, c); }
static void Txt(HDC dc, const wchar_t *s, RECT r, COLORREF c, UINT fl2) { SetTextColor(dc, c); DrawTextW(dc, s, -1, &r, fl2 | DT_NOPREFIX | DT_SINGLELINE); }

/* журнал и данные */
static void SeenPath(const wchar_t *name, wchar_t *p) { wchar_t rel[40]; lstrcpyW(rel, L"calendar\\"); Cat(rel, 40, name); MemPath(p, rel); }
static void SaveAll(void) {
    wchar_t p[MAX_PATH]; lstrcpynW(p, g_memDir, MAX_PATH); Cat(p, MAX_PATH, L"calendar"); CreateDirectoryW(p, NULL);
    for (int k = 0; k < 2; k++) {
        wchar_t *t = Cal::SeenSave(&seen, k); int n; char *u = ToUtf8(t, &n); Free(t);
        SeenPath(k ? L"snooze.txt" : L"fired.txt", p); WriteAtomic(p, u, (DWORD)n); Free(u);
    }
}
static void SeenReload(void) {
    Cal::SeenFree(&seen);
    for (int k = 0; k < 2; k++) {
        wchar_t p[MAX_PATH]; SeenPath(k ? L"snooze.txt" : L"fired.txt", p); DWORD sz; BYTE *raw = ReadAll(p, &sz);
        if (raw) { wchar_t *t = FromUtf8((char *)raw, (int)sz); Free(raw); Cal::SeenLoad(&seen, t, k); Free(t); }
    }
    loaded = TRUE;
}
static void Rebuild(I64 now) {
    Cal::StoreFree(&st); Cal::FireFree(&fl);
    for (int i = 0; i < g_ncalSrc; i++) { wchar_t p[MAX_PATH]; CalNs::SrcPath(g_calSrc[i].id, p); Cal::LoadFile(&st, p, g_calSrc[i].id); }
    Cal::RemBuild(&st, now, g_calAdTod, &fl); builtAt = now; dirty = FALSE;
}
static BOOL Blocked(void) {                                    // заблокированный экран, игра на весь экран, презентация: напоминания ждут
    if (g_locked) return TRUE;
    QUERY_USER_NOTIFICATION_STATE s;
    return SUCCEEDED(SHQueryUserNotificationState(&s)) && (s == QUNS_NOT_PRESENT || s == QUNS_BUSY || s == QUNS_RUNNING_D3D_FULL_SCREEN || s == QUNS_PRESENTATION_MODE);
}

/* карточки */
static void CardFree(Card *c) { Free(c->uid); Free(c->title); Free(c->loc); Free(c->lines); }
static void Drop(int i) { CardFree(&cards[i]); memmove(cards + i, cards + i + 1, (nc - i - 1) * sizeof(Card)); nc--; memset(&cards[nc], 0, sizeof(Card)); }
static int Find(int id) { for (int i = 0; i < nc; i++) if (cards[i].id == id) return i; return -1; }
static Card *NewCard(void) {
    if (nc == MAXC) Drop(0);
    Card *c = &cards[nc++]; memset(c, 0, sizeof *c); c->id = nextId++;
    if (g_calPopSec > 0) c->expire = GetTickCount64() + (ULONGLONG)g_calPopSec * 1000;
    return c;
}
static I64 LocDay(I64 utc) { return Cal::FloorDiv(Cal::UtcToWall(utc, L""), 86400); }
static void DayPrefix(I64 day, I64 today, wchar_t *o) {         // "" сегодня, "завтра ", "17.11 "
    wchar_t w[16]; o[0] = 0;
    if (day == today) return;
    if (day == today + 1) { CalNs::Item(Tr(L_CAL_R_DAYS), 1, w, 16); wsprintfW(o, L"%s ", w); return; }
    int y, m, d; Cal::CivilFromDays(day, &y, &m, &d); wsprintfW(o, L"%02d.%02d ", d, m);
}
static void Span(I64 secs, wchar_t *o) {                       // «10 мин», «2 ч 5 мин», «3 дн»
    wchar_t u[3][8]; for (int i = 0; i < 3; i++) CalNs::Item(Tr(L_CAL_R_UNITS), i, u[i], 8);
    int m = (int)((secs + 30) / 60); if (m < 1) m = 1;
    if (m < 60) wsprintfW(o, L"%d %s", m, u[0]);
    else if (m < 1440) { if (m % 60) wsprintfW(o, L"%d %s %d %s", m / 60, u[1], m % 60, u[0]); else wsprintfW(o, L"%d %s", m / 60, u[1]); }
    else { if (m % 1440 / 60) wsprintfW(o, L"%d %s %d %s", m / 1440, u[2], m % 1440 / 60, u[1]); else wsprintfW(o, L"%d %s", m / 1440, u[2]); }
}
static void TimeLine(const Card &c, I64 now, wchar_t *o) {      // «через 10 мин · 15:00–16:00», «завтра · весь день»
    wchar_t rel[60], rng[80], pre[24], sp[40]; I64 today = LocDay(now);
    if (c.allDay) {
        I64 day = Cal::FloorDiv(c.wall, 86400); CalNs::Item(Tr(L_CAL_R_DAYS), 2, rng, 80);
        if (day == today) CalNs::Item(Tr(L_CAL_R_DAYS), 0, rel, 60); else { DayPrefix(day, today, pre); lstrcpynW(rel, pre, 60); rel[lstrlenW(rel) - 1] = 0; }
        wsprintfW(o, L"%s · %s", rel, rng); return;
    }
    I64 d = c.occ - now;
    if (d > 60) { Span(d, sp); wsprintfW(rel, Tr(L_CAL_R_IN), sp); } else if (d >= -60) lstrcpynW(rel, Tr(L_CAL_R_NOW), 60); else { Span(-d, sp); wsprintfW(rel, Tr(L_CAL_R_AGO), sp); }
    I64 ws = Cal::UtcToWall(c.occ, L""), we = Cal::UtcToWall(c.end, L""); Cal::Tm a = Cal::SecToTm(ws), b = Cal::SecToTm(we);
    DayPrefix(Cal::FloorDiv(ws, 86400), today, pre);
    if (c.end <= c.occ) wsprintfW(rng, L"%02d:%02d", a.h, a.mi);
    else if (Cal::FloorDiv(we, 86400) == Cal::FloorDiv(ws, 86400)) wsprintfW(rng, L"%02d:%02d–%02d:%02d", a.h, a.mi, b.h, b.mi);
    else wsprintfW(rng, L"%02d:%02d–%02d.%02d %02d:%02d", a.h, a.mi, b.d, b.mo, b.h, b.mi);
    wsprintfW(o, L"%s · %s%s", rel, pre, rng);
}
static wchar_t *DupS(const wchar_t *s) { return s && *s ? Dup(s) : NULL; }
static void AddFire(int fi) {
    const Cal::Fire &f = fl.a[fi]; const Cal::Event &e = st.ev[f.ev]; Card *c = NewCard();
    c->uid = Dup(e.uid); c->title = Dup(e.summary && *e.summary ? e.summary : Tr(L_CAL_NOTITLE)); c->loc = DupS(e.loc);
    c->occ = f.occ; c->end = f.end; c->wall = f.wall; c->alarm = f.alarm; c->allDay = f.allDay; c->col = CalNs::ColOf(&e); c->n = c->nl = 1;
}
static void AddSummary(const int *idx, int n) {                  // одна карточка на всё пропущенное: до 5 строк «время название», остальное «+N ещё»
    const Cal::Fire &f0 = fl.a[idx[0]]; Card *c = NewCard(); I64 today = LocDay(Cal::NowUtc());
    c->sum = TRUE; c->n = n; c->uid = Dup(st.ev[f0.ev].uid); c->occ = f0.occ; c->end = f0.end; c->wall = f0.wall; c->allDay = f0.allDay; c->col = CalNs::ColOf(&st.ev[f0.ev]);
    Buf b = {0};
    for (int i = 0; i < n && i < 5; i++) {
        const Cal::Fire &f = fl.a[idx[i]]; const Cal::Event &e = st.ev[f.ev]; wchar_t tm[48], pre[24];
        if (f.allDay) CalNs::Item(Tr(L_CAL_R_DAYS), 2, tm, 48);
        else { I64 ws = Cal::UtcToWall(f.occ, L""); Cal::Tm a = Cal::SecToTm(ws); DayPrefix(Cal::FloorDiv(ws, 86400), today, pre); wsprintfW(tm, L"%s%02d:%02d", pre, a.h, a.mi); }
        if (b.n) BufAdd(&b, L"\n");
        BufAdd(&b, tm); BufAdd(&b, L"  "); BufAdd(&b, e.summary && *e.summary ? e.summary : Tr(L_CAL_NOTITLE)); c->nl++;
    }
    if (n > 5) { wchar_t t[40]; wsprintfW(t, Tr(L_CAL_MORE), n - 5); BufAdd(&b, L"\n"); BufAdd(&b, t); c->nl++; }
    c->lines = b.p;
}

/* окно */
static void MakeFonts(void) {
    if (fN && fontDpi == dpi) return;
    if (fN) DeleteObject(fN); if (fT) DeleteObject(fT);
    fN = CreateFontW(-MulDiv(9, dpi, 72), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    fT = CreateFontW(-MulDiv(10, dpi, 72), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    fontDpi = dpi;
}
static int CardH(const Card &c) { return Sc(10 + 22 + 8 + 28 + 10) + (c.sum ? c.nl : 1 + (c.loc ? 1 : 0)) * Sc(18); }
static void Calc(Geo *g) {
    g->nvis = nc < VIS ? nc : VIS; int y = 0;
    for (int i = 0; i < g->nvis; i++) { g->top[i] = y; g->h[i] = CardH(cards[i]); y += g->h[i]; }
    g->foot = nc > VIS ? Sc(24) : 0; g->total = y + g->foot;
}
static void Btns(const Card &c, int top, int h, RECT r[4]) {     // 0 отложить, 1 стрелка меню, 2 открыть, 3 закрыть
    int y1 = top + h - Sc(10), y0 = y1 - Sc(28), x0 = Sc(14), x1 = Sc(340) - Sc(12), g = Sc(6), tw = x1 - x0 - 2 * g;
    memset(r, 0, 4 * sizeof(RECT));
    if (c.sum) { int w2 = (x1 - x0 - g) / 2; r[2] = Mk(x0, y0, x0 + w2, y1); r[3] = Mk(x0 + w2 + g, y0, x1, y1); return; }
    int ws = tw * 42 / 100, wo = (tw - ws) / 2;
    r[0] = Mk(x0, y0, x0 + ws - Sc(26), y1); r[1] = Mk(x0 + ws - Sc(26), y0, x0 + ws, y1);
    r[2] = Mk(x0 + ws + g, y0, x0 + ws + g + wo, y1); r[3] = Mk(x0 + ws + g + wo + g, y0, x1, y1);
}
static BOOL Hit(int x, int y, int *ci, int *b) {
    Geo g; Calc(&g); POINT p = {x, y};
    for (int i = 0; i < g.nvis; i++) { RECT r[4]; Btns(cards[i], g.top[i], g.h[i], r); for (int k = 0; k < 4; k++) if (!IsRectEmpty(&r[k]) && PtInRect(&r[k], p)) { *ci = i; *b = k + 1; return TRUE; } }
    return FALSE;
}
static void Paint(HDC dc, int W, int H) {
    const Pal &P = dark ? ::kDark : ::kLight; RECT all = Mk(0, 0, W, H); Fill(dc, all, P.bg); SetBkMode(dc, TRANSPARENT);
    Geo g; Calc(&g); I64 now = Cal::NowUtc();
    for (int i = 0; i < g.nvis; i++) {
        const Card &c = cards[i]; int top = g.top[i], x0 = Sc(14), x1 = W - Sc(12), y = top + Sc(10); wchar_t t[400];
        if (i) { RECT l = Mk(0, top, W, top + 1); Fill(dc, l, P.bd); }
        RECT sr = Mk(0, top + (i ? 1 : 0), Sc(4), top + g.h[i]); Fill(dc, sr, c.col);
        SelectObject(dc, fT);
        if (c.sum) wsprintfW(t, Tr(L_CAL_R_MISSED), c.n); else lstrcpynW(t, c.title, 400);
        Txt(dc, t, Mk(x0, y, x1, y + Sc(22)), P.fg, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS); y += Sc(22);
        SelectObject(dc, fN);
        if (c.sum) {
            const wchar_t *p = c.lines;
            while (p && *p) { const wchar_t *q = p; while (*q && *q != L'\n') q++; int n = (int)(q - p); if (n > 399) n = 399; memcpy(t, p, n * sizeof(wchar_t)); t[n] = 0;
                Txt(dc, t, Mk(x0, y, x1, y + Sc(18)), P.fg, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS); y += Sc(18); p = *q ? q + 1 : q; }
        } else {
            TimeLine(c, now, t); Txt(dc, t, Mk(x0, y, x1, y + Sc(18)), P.dim, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS); y += Sc(18);
            if (c.loc) Txt(dc, c.loc, Mk(x0, y, x1, y + Sc(18)), P.dim, DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
        }
        RECT r[4]; Btns(c, top, g.h[i], r); const wchar_t *lab[4] = {Tr(L_CAL_R_SNOOZE), L"", Tr(L_CAL_R_OPEN), Tr(L_CAL_R_CLOSE)};
        for (int k = 0; k < 4; k++) {
            if (IsRectEmpty(&r[k])) continue;
            Fill(dc, r[k], hotC == i && hotB == k + 1 ? P.sel : P.hdr);
            if (k == 1) {                                                   // стрелка меню отложить
                int cx = (r[k].left + r[k].right) / 2, cy = (r[k].top + r[k].bottom) / 2, a = Sc(4);
                HPEN pn = CreatePen(PS_SOLID, Sc(2) > 1 ? Sc(2) : 1, P.fg); HGDIOBJ op = SelectObject(dc, pn);
                MoveToEx(dc, cx - a, cy - a / 2, NULL); LineTo(dc, cx, cy + a / 2 + 1); LineTo(dc, cx + a + 1, cy - a / 2 - 1); SelectObject(dc, op); DeleteObject(pn);
                RECT dv = Mk(r[k].left, r[k].top + Sc(5), r[k].left + 1, r[k].bottom - Sc(5)); Fill(dc, dv, P.bd);
            } else Txt(dc, lab[k], r[k], P.fg, DT_CENTER | DT_VCENTER | DT_END_ELLIPSIS);
        }
        if (!c.sum) { RECT u = Mk(r[0].left, r[0].top, r[1].right, r[0].bottom); Frame(dc, u, P.bd); }
        Frame(dc, r[2], P.bd); Frame(dc, r[3], P.bd);
    }
    if (g.foot) { wchar_t t[40]; wsprintfW(t, Tr(L_CAL_MORE), nc - VIS); SelectObject(dc, fN); RECT l = Mk(0, g.total - g.foot, W, g.total - g.foot + 1); Fill(dc, l, P.bd); Txt(dc, t, Mk(Sc(14), g.total - g.foot, W - Sc(12), g.total), P.dim, DT_LEFT | DT_VCENTER); }
    Frame(dc, all, P.bd);
}
static void Relayout(void);
static void Act(int ci, int b);
static LRESULT CALLBACK Proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); RECT rc; GetClientRect(h, &rc);
        HDC md = CreateCompatibleDC(dc); HBITMAP bm = CreateCompatibleBitmap(dc, rc.right, rc.bottom); HGDIOBJ ob = SelectObject(md, bm);
        Paint(md, rc.right, rc.bottom); BitBlt(dc, 0, 0, rc.right, rc.bottom, md, 0, 0, SRCCOPY);
        SelectObject(md, ob); DeleteObject(bm); DeleteDC(md); EndPaint(h, &ps); return 0;
    }
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_MOUSEMOVE: {
        int ci = -1, b = 0; if (!Hit((short)LOWORD(l), (short)HIWORD(l), &ci, &b)) { ci = -1; b = 0; }
        if (ci != hotC || b != hotB) { hotC = ci; hotB = b; InvalidateRect(h, NULL, FALSE); }
        TRACKMOUSEEVENT te = {sizeof te, TME_LEAVE, h, 0}; TrackMouseEvent(&te); return 0;
    }
    case WM_MOUSELEAVE: if (hotC >= 0) { hotC = -1; InvalidateRect(h, NULL, FALSE); } return 0;
    case WM_LBUTTONDOWN: { int ci, b; if (Hit((short)LOWORD(l), (short)HIWORD(l), &ci, &b)) Act(ci, b); return 0; }
    case WM_RBUTTONUP: { int ci, b; if (Hit((short)LOWORD(l), (short)HIWORD(l), &ci, &b) && (b == H_SNZ || b == H_ARR)) Act(ci, H_ARR); return 0; }
    case WM_TIMER: {                                                        // автозакрытие; время «через N мин» обновляется
        ULONGLONG t = GetTickCount64(); BOOL ch = FALSE;
        for (int i = nc - 1; i >= 0; i--) if (cards[i].expire && t >= cards[i].expire) { Drop(i); ch = TRUE; }
        if (ch) Relayout(); else if (++ticks % 20 == 0) InvalidateRect(h, NULL, FALSE);
        return 0;
    }
    case WM_DPICHANGED: dpi = HIWORD(w); Relayout(); return 0;
    case WM_DISPLAYCHANGE: Relayout(); return 0;
    case WM_SETTINGCHANGE: if (l && !lstrcmpW((LPCWSTR)l, L"ImmersiveColorSet")) { dark = IsDark(); InvalidateRect(h, NULL, FALSE); } return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
static void Relayout(void) {                                    // размер и место (правый нижний угол основного монитора), показать или спрятать
    if (!nc) { if (hw) { KillTimer(hw, 1); ShowWindow(hw, SW_HIDE); } hotC = -1; return; }
    POINT o = {0, 0}; MONITORINFO mi; mi.cbSize = sizeof mi; GetMonitorInfoW(MonitorFromPoint(o, MONITOR_DEFAULTTOPRIMARY), &mi); const RECT &wa = mi.rcWork;
    if (!hw) {
        static BOOL reg; if (!reg) { RegClass(L"DKRem", Proc, CS_DROPSHADOW); reg = TRUE; }
        hw = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"DKRem", L"", WS_POPUP, wa.right - 50, wa.bottom - 50, 10, 10, NULL, NULL, g_inst, NULL);
        if (!hw) return;
        dpi = GetDpiForWindow(hw);
    }
    dark = IsDark(); MakeFonts();
    Geo g; Calc(&g); int W = Sc(340), x = wa.right - W - Sc(12), y = wa.bottom - g.total - Sc(12); if (y < wa.top) y = wa.top;
    SetWindowPos(hw, HWND_TOPMOST, x, y, W, g.total, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    SetTimer(hw, 1, 1000, NULL); InvalidateRect(hw, NULL, FALSE);
}
static void Arm(I64 now) {                                      // следующий такт: ближайшее срабатывание, но не реже раза в 20 секунд
    I64 d = 20000, nx = Cal::RemNext(&st, &fl, &seen, now);
    if (nx) { I64 ms = (nx - now) * 1000 + 300; if (ms < 500) ms = 500; if (ms < d) d = ms; }
    SetTimer(g_hwnd, TID_REM, (UINT)d, NULL);
}
static void Snooze(int i, int kind) {                          // kind 0..3 - 5/10/30/60 минут, 4 - до начала
    static const int mins[4] = {5, 10, 30, 60}; Card &c = cards[i]; I64 now = Cal::NowUtc(), until = kind < 4 ? now + mins[kind] * 60 : c.occ;
    if (!c.sum && until > now) { Cal::SeenSnooze(&seen, c.uid, c.occ, c.alarm, until); SaveAll(); }
    Drop(i); Relayout(); if (g_calRem) Arm(now);
}
static void Act(int ci, int b) {
    if (ci >= nc) return;
    if (b == H_SNZ) Snooze(ci, 0);
    else if (b == H_ARR) {                                                  // меню «Отложить»
        int id = cards[ci].id; I64 now = Cal::NowUtc(); BOOL canStart = cards[ci].occ > now + 30;
        Geo g; Calc(&g); RECT r[4]; Btns(cards[ci], g.top[ci], g.h[ci], r); POINT p = {r[0].left, r[0].bottom}; ClientToScreen(hw, &p);
        HMENU mn = CreatePopupMenu();
        for (int k = 0; k < 5; k++) { wchar_t t[48]; CalNs::Item(Tr(L_CAL_R_SNZ), k, t, 48); AppendMenuW(mn, MF_STRING | (k == 4 && !canStart ? MF_GRAYED : 0), 1 + k, t); }
        HWND prev = GetForegroundWindow(); g_menuOpen = TRUE; SetForegroundWindow(hw);
        int cmd = TrackPopupMenu(mn, TPM_RETURNCMD | TPM_RIGHTBUTTON, p.x, p.y, 0, hw, NULL);
        g_menuOpen = FALSE; DestroyMenu(mn); PostMessageW(hw, WM_NULL, 0, 0);
        if (prev && prev != hw && IsWindow(prev)) SetForegroundWindow(prev);
        int i = Find(id); if (cmd >= 1 && i >= 0) Snooze(i, cmd - 1);
    } else if (b == H_OPEN) {
        Card &c = cards[ci]; I64 day = c.allDay ? Cal::FloorDiv(c.wall, 86400) : LocDay(c.occ); wchar_t uid[200]; lstrcpynW(uid, c.uid, 200);
        Drop(ci); Relayout(); CalOpenOn(day, uid);
    } else if (b == H_CLOSE) { Drop(ci); Relayout(); }
}
static void ShowPicks(const Cal::PickList &pk) {
    int before = nc, nlate = 0, *late = (int *)Alloc((pk.n + 1) * sizeof(int));
    for (int i = 0; i < pk.n; i++) if (pk.a[i].late) late[nlate++] = pk.a[i].fire;
    if (nlate >= 2) AddSummary(late, nlate);                                // много пропущенного (после сна, игры, блокировки) - одной карточкой
    for (int i = 0; i < pk.n; i++) if (nlate < 2 || !pk.a[i].late) AddFire(pk.a[i].fire);
    for (int i = 0; i < pk.n && i < 8; i++) {                             // скрипт OnReminder: по разу на каждое сработавшее напоминание (не больше 8 за раз)
        const Cal::Fire &f = fl.a[pk.a[i].fire]; const Cal::Event &e = st.ev[f.ev];
        I64 sw = f.allDay ? f.wall : Cal::UtcToWall(f.occ, L""), ew = f.allDay ? f.wall + (e.end - e.start) : Cal::UtcToWall(f.end, L"");
        CalHookAt(0, &e, sw, ew);
    }
    Free(late);
    if (nc > before) { if (g_calSound) TmAlarmPlay(1); Relayout(); }
}
static void Tick(void) {
    if (!g_calRem) { KillTimer(g_hwnd, TID_REM); return; }
    I64 now = Cal::NowUtc();
    if (Blocked()) { SetTimer(g_hwnd, TID_REM, 10000, NULL); return; }
    if (!loaded) SeenReload();
    if (dirty || now - builtAt >= 300 || now < builtAt) Rebuild(now);
    Cal::PickList pk; BOOL ch = Cal::RemPick(&st, &fl, &seen, now, 120, &pk);
    if (Cal::SeenPrune(&seen, now)) ch = TRUE;
    if (ch) SaveAll();
    if (pk.n) ShowPicks(pk);
    Cal::PickFree(&pk); Arm(now);
}
static void At(int ms) { if (g_calRem) SetTimer(g_hwnd, TID_REM, ms, NULL); else KillTimer(g_hwnd, TID_REM); }
static void Start(void) { SeenReload(); At(3000); }
static void Dirty(void) { dirty = TRUE; At(1500); }
static void Poke(void) { dirty = TRUE; At(2500); }                          // после сна и разблокировки: пересчитать и показать накопленное
static void Sync(void) { dirty = TRUE; At(1000); }                         // настройки перечитаны или напоминания включили/выключили
} // namespace RemNs
/* ---------- действия календаря (calendar add|remind|today|tomorrow|week|agenda|next|sync) и скрипты по событию ---------- */
// Разбор подкоманд и формат ответов - calendar.h (CalCmdParse, AgendaFormat, NextOcc, HookPack; проверка: tests\run.cmd).
namespace CalAct {
using Cal::I64;
static I64 Today(void) { return Cal::FloorDiv(Cal::UtcToWall(Cal::NowUtc(), L""), 86400); }
static void LoadShown(Cal::Store *s) { for (int i = 0; i < g_ncalSrc; i++) if (g_calSrc[i].show) { wchar_t p[MAX_PATH]; CalNs::SrcPath(g_calSrc[i].id, p); Cal::LoadFile(s, p, g_calSrc[i].id); } }
static void Add(const wchar_t *text, BOOL remind) {
    CalNs::AddRes r;
    if (!CalNs::AddText(text, remind, &r)) { Toast(Tr(L_CAL_A_EMPTY)); return; }
    wchar_t pre[24], when[64], m[260]; RemNs::DayPrefix(Cal::FloorDiv(r.wall, 86400), Today(), pre);
    if (r.allDay) { wchar_t ad[24]; CalNs::Item(Tr(L_CAL_R_DAYS), 2, ad, 24); wsprintfW(when, L"%s%s", pre, ad); }
    else { Cal::Tm t = Cal::SecToTm(r.wall); wsprintfW(when, L"%s%02d:%02d", pre, t.h, t.mi); }
    wsprintfW(m, Tr(L_CAL_A_ADDED), r.title[0] ? r.title : Tr(L_CAL_NOTITLE), when); Toast(m);
}
static void Agenda(int which) {                                // 0 сегодня, 1 завтра, 2 неделя: тост со списком до 6 строк
    I64 d0 = Today() + (which == 1), d1 = d0 + (which == 2 ? 7 : 1); Cal::Store s; memset(&s, 0, sizeof s); LoadShown(&s);
    Cal::OccList ol; Cal::Query(&s, Cal::WallToUtc(d0 * 86400, L""), Cal::WallToUtc(d1 * 86400, L""), &ol);
    wchar_t hd[40], m[100]; CalNs::Item(Tr(L_CAL_A_HEAD), which, hd, 40);
    if (!ol.n) { wsprintfW(m, L"%s: %s", hd, Tr(L_CAL_A_NONE)); Toast(m); }
    else {
        wchar_t ad[24]; CalNs::Item(Tr(L_CAL_R_DAYS), 2, ad, 24); Cal::AgLbl lb = {ad, Tr(L_CAL_MORE), Tr(L_CAL_NOTITLE)};
        Buf b = {0}; BufAdd(&b, hd); BufAdd(&b, L":\n"); Cal::AgendaFormat(&s, &ol, 6, which == 2, lb, &b); Toast(b.p); Free(b.p);
    }
    Cal::OccFree(&ol); Cal::StoreFree(&s);
}
static void Next(void) {
    Cal::Store s; memset(&s, 0, sizeof s); LoadShown(&s); I64 now = Cal::NowUtc(); Cal::Occ o; wchar_t m[300];
    if (!Cal::NextOcc(&s, now, 60, &o)) Toast(Tr(L_CAL_A_NONEXT));
    else {
        const Cal::Event &e = s.ev[o.ev]; wchar_t sp[40], rel[60], pre[24]; RemNs::Span(o.s - now, sp); wsprintfW(rel, Tr(L_CAL_R_IN), sp);
        I64 w = Cal::UtcToWall(o.s, L""); Cal::Tm t = Cal::SecToTm(w); RemNs::DayPrefix(Cal::FloorDiv(w, 86400), Today(), pre);
        wchar_t tm[40]; wsprintfW(tm, L"%s%02d:%02d", pre, t.h, t.mi);
        wsprintfW(m, Tr(L_CAL_A_NEXT), e.summary && *e.summary ? e.summary : Tr(L_CAL_NOTITLE), rel, tm); Toast(m);
    }
    Cal::StoreFree(&s);
}
} // namespace CalAct
static void CalAction(const wchar_t *arg) {
    const wchar_t *rest; int c = Cal::CalCmdParse(arg, &rest);
    switch (c) {
    case Cal::CC_ADD: case Cal::CC_REMIND: CalAct::Add(rest, c == Cal::CC_REMIND); break;
    case Cal::CC_TODAY: CalNs::OpenView(CalAct::Today(), 2); break;
    case Cal::CC_TOMORROW: CalNs::OpenView(CalAct::Today() + 1, 2); break;
    case Cal::CC_WEEK: CalNs::OpenView(CalAct::Today(), 1); break;
    case Cal::CC_AGENDA: { const wchar_t *r2; int d = Cal::CalCmdParse(rest, &r2); CalAct::Agenda(d == Cal::CC_TOMORROW ? 1 : d == Cal::CC_WEEK ? 2 : 0); break; }
    case Cal::CC_NEXT: CalAct::Next(); break;
    case Cal::CC_SYNC: CalSyncNow(); break;
    default: CalOpen();
    }
}
// Скрипты по событию: посылка (calendar.h HookPack) уходит в главный поток, где выполняется как обычное действие, пока не открыт диалог или меню (Defer).
static void CalHookAt(int kind, const Cal::Event *e, Cal::I64 sw, Cal::I64 ew) {
    if (kind < 0 || kind > 2 || !g_calOn[kind][0] || !g_hwnd) return;
    wchar_t *p = Cal::HookPack(g_calOn[kind], e->summary, sw, ew, e->allDay, e->loc, e->source ? e->source : L"local", e->uid);
    if (!PostMessageW(g_hwnd, WM_APP_CALHOOK, 0, (LPARAM)p)) Free(p);
}
static void CalHookEv(int kind, const Cal::Event *e) { Cal::I64 sw, ew; Cal::HookTimes(e, &sw, &ew); CalHookAt(kind, e, sw, ew); }
static void CalHookRun(wchar_t *t) {
    static const wchar_t *const nm[6] = {L"DKEYS_EVENT_TITLE", L"DKEYS_EVENT_START", L"DKEYS_EVENT_END", L"DKEYS_EVENT_PLACE", L"DKEYS_EVENT_SOURCE", L"DKEYS_EVENT_UID"};
    wchar_t *f[7]; Cal::HookUnpack(t, f);
    for (int i = 0; i < 6; i++) SetEnvironmentVariableW(nm[i], f[i + 1]);       // скрипты получают их в окружении (RunPy и RunDpy копируют окружение при запуске)
    g_noGrab = TRUE; g_noFg = TRUE; ExecSpec(f[0]); g_noFg = FALSE; g_noGrab = FALSE;
    for (int i = 0; i < 6; i++) SetEnvironmentVariableW(nm[i], NULL);
}
static void RemDirty(void) { RemNs::Dirty(); }
static void RemSync(void) { RemNs::Sync(); }
static void RemPoke(void) { RemNs::Poke(); }
static void RemStart(void) { RemNs::Start(); }

/* Номера пунктов меню трея. Свои пункты трея: 1..19 и 70..79. Подменю модулей - свои диапазоны в kMenuMods (не пересекаться!).
   keep: после выбора меню открывается снова на том же пункте (переключатели настроек). */
static BOOL KeepAll(int) { return TRUE; }
static BOOL KeepNone(int) { return FALSE; }
static BOOL RecKeep(int c) { return c >= 1300 ? (c < 1370 || (c >= 1380 && c <= 1385) || c == 1390) : c >= 1090 ? TRUE : c >= 300 ? (c - 300) % 8 < 4 : c != 25 && c != 61 && c != 63 && c != 68; }   // папки и окно настройки оверлеев - закрыть меню
static BOOL VolKeep(int c) { return c != 601; }
static BOOL TmKeep(int) { return FALSE; }
static void HidCmd(int c) { ShowHidden(c - 200); }
static const struct MenuMod { int lo, hi; void (*cmd)(int); BOOL (*keep)(int); } kMenuMods[] = {
    {20, 69, RecNs::Cmd, RecKeep}, {300, 500, RecNs::Cmd, RecKeep}, {1090, 1280, RecNs::Cmd, RecKeep}, {1300, 1500, RecNs::Cmd, RecKeep},                // запись: настройки, микрофоны 30..47, мониторы 50..57, оверлеи
    {200, 232, HidCmd, KeepNone}, {1000, 1064, QrCmd, KeepNone},          // скрытые окна; быстрый запуск ([QuickRun], до 64)                                                   // скрытые окна (g_hid[32])
    {600, 700, VolNs::Cmd, VolKeep}, {700, 760, DupNs::Cmd, KeepAll},
    {899, 964, SchCmd, KeepAll}, {TM_ID, TM_ID + 80, TmCommand, TmKeep},
};
static void TrayMenuAt(POINT pt, int again);
static void TrayMenu(void) { POINT pt; GetCursorPos(&pt); TrayMenuAt(pt, 0); }
static void TrayMenuAt(POINT pt, int again) {
    HMENU m = CreatePopupMenu(), hm = NULL;
    AddHk(m, MF_STRING, 1, Tr(L_TRAY_BUF), A_BUFFER);
    AddHk(m, g_histOn ? MF_STRING : MF_STRING | MF_GRAYED, 2, Tr(L_TRAY_HIST), A_HIST);
    AddHk(m, MF_STRING, 3, Tr(L_TRAY_LAUNCH), A_LAUNCH);
    AddHk(m, MF_STRING, 8, Tr(L_TRAY_SCR), A_SCRIPTS);
    AddHk(m, MF_STRING, 19, Tr(L_TRAY_RECS), A_RECORDS);
    AddHk(m, MF_STRING | (MacroNs::rec ? MF_CHECKED : 0), 72, Tr(L_TRAY_MACRO), A_MACRO);
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AddHk(m, MF_STRING, 4, Tr(L_TRAY_CAM), A_WEBCAM);
    AddHk(m, MF_STRING, 5, Tr(L_TRAY_DRAW), A_DRAW);
    AddHk(m, MF_STRING, 6, Tr(L_TRAY_PICK), A_PICKER);
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AddHk(m, MF_STRING, 7, RecNs::recording && !RecNs::aud ? Tr(L_TRAY_RECSTOP) : Tr(L_TRAY_REC), A_RECORD);
    AddHk(m, MF_STRING | (RecNs::recording && RecNs::aud ? MF_CHECKED : 0), 70, Tr(L_TRAY_AUD), A_AUDIO);
    AddHk(m, MF_STRING, 76, Tr(L_TRAY_CUT), A_CUTTER);
    AddHk(m, MF_STRING | (g_voiceSt == 1 ? MF_CHECKED : 0), 71, Tr(L_TRAY_VOICE), A_VOICE);
    AppendMenuW(m, MF_POPUP, (UINT_PTR)RecNs::Menu(), Tr(L_TRAY_RECSET));
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_POPUP | (g_vOn ? MF_CHECKED : 0), (UINT_PTR)VolNs::Menu(), Tr(L_TRAY_VOL));
    AppendMenuW(m, MF_POPUP | (g_dOn ? MF_CHECKED : 0), (UINT_PTR)DupNs::Menu(), Tr(L_TRAY_DUP));
    AppendMenuW(m, MF_POPUP | (TmAnyActive() ? MF_CHECKED : 0), (UINT_PTR)TmMenu(0), Tr(L_TRAY_TIMER));
    AddHk(m, MF_STRING, 73, Tr(L_TRAY_CAL), A_CALENDAR);
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AddHk(m, MF_STRING | (g_histOn ? MF_CHECKED : 0), 10, Tr(L_TRAY_HISTON), A_HIST);
    AppendMenuW(m, MF_STRING | (g_selCopy ? MF_CHECKED : 0), 9, Tr(L_TRAY_SELCOPY));
    AppendMenuW(m, MF_STRING | (AutoGet() ? MF_CHECKED : 0), 11, Tr(L_TRAY_AUTO));
    AddHk(m, MF_STRING | (g_paused ? MF_CHECKED : 0), 15, Tr(L_TRAY_PAUSE), A_PAUSE);
    AppendMenuW(m, MF_POPUP | (g_schOn && g_nsch ? MF_CHECKED : 0), (UINT_PTR)SchMenu(), Tr(L_TRAY_SCHED));
    AppendMenuW(m, MF_STRING | (g_guardOn ? MF_CHECKED : 0) | (g_guardKill[0] ? 0 : MF_GRAYED), 77, Tr(L_TRAY_GUARD));
    if (!g_elev) AppendMenuW(m, MF_STRING, 17, Tr(L_TRAY_ELEV));
    else AppendMenuW(m, MF_STRING, 75, Tr(L_TRAY_UNELEV));
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    for (int i = g_nhid - 1; i >= 0; i--) if (!IsWindow(g_hid[i])) { memmove(g_hid + i, g_hid + i + 1, (g_nhid - i - 1) * sizeof(HWND)); g_nhid--; }
    if (g_nhid) {
        hm = CreatePopupMenu();
        for (int i = 0; i < g_nhid; i++) {
            wchar_t t[64], e[140]; GetWindowTextW(g_hid[i], t, 50);
            int o = 0; for (int j = 0; t[j] && o < 130; j++) { if (t[j] == L'&') e[o++] = L'&'; e[o++] = t[j]; }
            e[o] = 0;
            AppendMenuW(hm, MF_STRING, 200 + i, *e ? e : Tr(L_TRAY_NONAME));
        }
        AppendMenuW(m, MF_POPUP, (UINT_PTR)hm, Tr(L_TRAY_HIDDEN));
        AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    }
    AppendMenuW(m, MF_POPUP, (UINT_PTR)QrMenu(), Tr(L_TRAY_QUICK));
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING, 12, Tr(L_TRAY_INI));
    AppendMenuW(m, MF_STRING, 13, Tr(L_TRAY_MEM));
    AppendMenuW(m, MF_STRING, 14, Tr(L_TRAY_RELOAD));
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING, 18, Tr(L_TRAY_ABOUT));
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING, 16, Tr(L_TRAY_EXIT));
    SetForegroundWindow(g_hwnd);
    g_navN = 0;
    if (again && FindPath(m, again, 0) && g_navN) SetTimer(g_hwnd, TID_NAV, 40, NULL);
    g_menuOpen = TRUE; g_trayOpen = TRUE;
    int c = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON | g_trayAlign, pt.x, pt.y, 0, g_hwnd, NULL);
    g_menuOpen = FALSE; g_trayOpen = FALSE;
    KillTimer(g_hwnd, TID_NAV);
    PostMessageW(g_hwnd, WM_NULL, 0, 0);
    DestroyMenu(m);
    for (int i = 0; i < (int)(sizeof kMenuMods / sizeof kMenuMods[0]); i++) {
        const MenuMod *r = &kMenuMods[i];
        if (c < r->lo || c >= r->hi) continue;
        r->cmd(c);
        if (r->keep(c)) TrayMenuAt(pt, c);
        return;
    }
    switch (c) {
    case 1: PopupOpen(PM_BUF); break;
    case 2: PopupOpen(PM_HIST); break;
    case 3: PopupOpen(PM_LAUNCH); break;
    case 8: PopupOpen(PM_SCRIPTS); break;
    case 19: PopupOpen(PM_RECORDS); break;
    case 72: Sleep(150); MacroToggle(0); break;
    case 73: CalOpen(); break;
    case 74: CalSyncNow(); break;
    case 4: CamOpen(); break;
    case 5: Sleep(150); DrawOpen(); break;      // пауза: меню успевает исчезнуть с экрана
    case 6: Sleep(150); PickerOpen(); break;
    case 7: Sleep(150); RecOpen(); break;
    case 70: Sleep(150); RecAudioOpen(); break;
    case 76: Sleep(150); CutOpen(NULL); break;
    case 71: Sleep(150); VoiceToggle(); break;
    case 10: SetHistory(!g_histOn); break;
    case 9: g_selCopy = !g_selCopy; IniSet(L"AutoCopy", L"Enabled", g_selCopy ? L"1" : L"0"); break;
    case 11: AutoSet(!AutoGet()); break;
    case 15: InterlockedExchange(&g_paused, !g_paused); break;
    case 77: GuardToggle(); break;
    case 17: RestartElevated(); break;
    case 75: RestartUnelevated(); break;
    case 12: OpenEditor(g_ini); break;
    case 13: ShellExecuteW(NULL, L"open", g_memDir, NULL, NULL, SW_SHOWNORMAL); break;
    case 14: Reload(); break;
    case 18: {
        wchar_t t[1200]; wsprintfW(t, Tr(L_ABOUT_TXT), L"2.1"); lstrcatW(t, L"\n\n"); lstrcatW(t, Tr(L_ABOUT_BODY)); lstrcatW(t, L"\n\n"); lstrcatW(t, Tr(L_ABOUT_AUTH)); lstrcatW(t, L"\n\n"); lstrcatW(t, Tr(L_ABOUT_ASK));
        MSGBOXPARAMSW mp; memset(&mp, 0, sizeof mp);                                  // со значком программы (ресурс 1)
        mp.cbSize = sizeof mp; mp.hwndOwner = g_hwnd; mp.hInstance = GetModuleHandleW(NULL); mp.lpszText = t; mp.lpszCaption = Tr(L_TRAY_ABOUT);
        mp.dwStyle = MB_YESNO | MB_USERICON | MB_SETFOREGROUND | MB_TOPMOST; mp.lpszIcon = MAKEINTRESOURCEW(1);
        if (MessageBoxIndirectW(&mp) == IDYES)
            ShellExecuteW(NULL, L"open", L"https://github.com/mrDukereD/Dkeys", NULL, NULL, SW_SHOWNORMAL);
        break;
    }
    case 16: DestroyWindow(g_hwnd); break;
    }
}

/* ---------- main window ---------- */
// Команды пульта, голоса и вывод .dpy шлют клавиши: пока открыт диалог правки или меню трея, они ждут в очереди (проверка раз в 0,3 с).
static struct { UINT msg; wchar_t *t; } g_defer[8]; static int g_ndefer;
static BOOL Defer(UINT msg, wchar_t *t) {                                             // TRUE - отложено (t теперь у очереди)
    if (!g_modal && !g_menuOpen) return FALSE;
    if (g_ndefer < 8) { g_defer[g_ndefer].msg = msg; g_defer[g_ndefer].t = t; g_ndefer++; } else Free(t);
    SetTimer(g_hwnd, TID_DEFER, 300, NULL);
    return TRUE;
}
static void OnDeferTimer(void) {
    if (g_modal || g_menuOpen) return;
    KillTimer(g_hwnd, TID_DEFER);
    for (int i = 0; i < g_ndefer; i++) PostMessageW(g_hwnd, g_defer[i].msg, 0, (LPARAM)g_defer[i].t);
    g_ndefer = 0;
}
static LRESULT CALLBACK MainProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_COPYDATA: {                                                                // DKeys.exe do "действие"
        COPYDATASTRUCT *cd = (COPYDATASTRUCT *)l;
        if (!g_remote || !cd || (cd->dwData != 0x444B && cd->dwData != 0x444C) || !cd->lpData || cd->cbData < 2 || cd->cbData > 2000) return FALSE;
        wchar_t *t = (wchar_t *)Alloc(cd->cbData + 4); int sh = cd->dwData == 0x444C; if (sh) t[0] = 2; memcpy(t + sh, cd->lpData, cd->cbData & ~1u);       // 0x444C - вызов из скрипта события (в окружении DKEYS_EVENT_UID): метка  в начале
        PostMessageW(g_hwnd, WM_APP_SPEC, 0, (LPARAM)t); return TRUE;
    }
    case WM_APP_HOT: {
        if ((int)w >= g_nbind || (g_modal && g_bind[w].act != A_LAYOUT)) return 0;
        Bind b = g_bind[w];
        ExecBind(&b);
        return 0;
    }
    case WM_APP_KEY: PopupKey((UINT)w, (UINT)(l >> 16) & 0xFF, (WCHAR)(l & 0xFFFF)); return 0;
    case WM_APP_CLOSE: PopupClose(); return 0;
    case WM_APP_TMCLICK: {
        int saved = g_tmCurrent; g_tmCurrent = g_tmClickSlot;
        if (g_hwndTm && g_tmMode == 1 && !g_tmRun) { g_tmAcc = 0; g_tmStart = GetTickCount64(); g_tmRun = TRUE; TmPaint(); }
        g_tmCurrent = saved; return 0;
    }
    case WM_APP_VCMD: { wchar_t *t = (wchar_t *)l; if (t && !Defer(m, t)) { VoiceCmd(t); Free(t); } return 0; }
    case WM_APP_PCLICK: PopupChoose((int)w); return 0;
    case WM_APP_PTAB: PopupTab((int)w); return 0;
    case WM_APP_PIMG: PopupImg((int)w); return 0;
    case WM_APP_SCHSTOP: { wchar_t *t = (wchar_t *)l; if (t) { SchStopByName(t); Free(t); } return 0; }
    case WM_APP_FG: if (l && IsWindow((HWND)l)) ForceFg((HWND)l); return 0;
    case WM_APP_SPEC: { wchar_t *t = (wchar_t *)l; if (t && !Defer(m, t)) { BOOL fh = t[0] == 2; g_calFromHook = fh; g_noGrab = TRUE; ExecSpec(t + fh); g_noGrab = FALSE; g_calFromHook = FALSE; Free(t); } return 0; }
    case WM_APP_DPY: { wchar_t *t = (wchar_t *)l; if (t && !Defer(m, t)) { PasteText(t); Free(t); } return 0; }
    case WM_APP_MACRO: { wchar_t *t = (wchar_t *)l; if (t) { Toast(t); Free(t); } return 0; }
    case WM_APP_CALHOOK: { wchar_t *t = (wchar_t *)l; if (t && !Defer(m, t)) { CalHookRun(t); Free(t); } return 0; }
    case WM_APP_SYNC: CalSyncDone((void *)l); return 0;
    case WM_APP_SETUP: CalSetupDone(); return 0;
    case WM_TRAY:
        if (l == WM_LBUTTONUP) { if (g_hwndPop) PopupClose(); else PopupOpen(PM_BUF); }
        else if (l == WM_RBUTTONUP) { g_trayAlign = 0; TrayMenu(); }
        return 0;
    case WM_TIMER:
        if (w == TID_RESTORE) OnRestoreTimer();
        else if (w == TID_POPWATCH) PopupClose();
        else if (w == TID_LAYOUT) OnLayoutTimer();
        else if (w == TID_POPFG) OnPopFg();
        else if (w == TID_TRAY) TrayAdd();
        else if (w == TID_NAV) { KillTimer(h, TID_NAV); NavRun(); }
        else if (w == TID_SCHED) SchTick();
        else if (w == TID_SELCOPY) OnSelCopy();
        else if (w == TID_DEFER) OnDeferTimer();
        else if (w == TID_REM) RemNs::Tick();
        else if (w == TID_SYNC || w == TID_SYNCQ || w == TID_SYNCD) CalSyncTimer((UINT)w);
        return 0;
    case WM_CLIPBOARDUPDATE: OnClip(); return 0;
    case WM_APP_RENDERED: if (g_psPending) SetTimer(g_hwnd, TID_RESTORE, g_pasteDelay, NULL); return 0;
    case 0x2B1:                                                                       // WM_WTSSESSION_CHANGE
        if (w == 7) { g_locked = TRUE; SchEvent(SE_LOCK); } else if (w == 8) { g_locked = FALSE; PostThreadMessageW(g_hookTid, TM_REHOOK, 0, 0); SchEvent(SE_UNLOCK); RemPoke(); }   // хуки могли снять, пока экран был заблокирован; накопленные напоминания - показать
        return 0;
    case WM_POWERBROADCAST:
        if (w == 0x12 || w == 7) { static DWORD wk; if (!wk || GetTickCount() - wk > 10000) { wk = GetTickCount() | 1; PostThreadMessageW(g_hookTid, TM_REHOOK, 0, 0); SchEvent(SE_WAKE); RemPoke(); } }   // выход из сна (приходит дважды); хуки - заново; напоминания - пересчитать
        else if (w == 0xA) {
            SYSTEM_POWER_STATUS sp;
            if (GetSystemPowerStatus(&sp) && sp.ACLineStatus != 255) { int ac = sp.ACLineStatus == 1; if (ac != g_acPrev) { int was = g_acPrev; g_acPrev = ac; if (was != -1) SchEvent(ac ? SE_AC : SE_BATT); } }
        }
        return TRUE;
    case WM_QUERYENDSESSION: ExitTrace(L"QUERYENDSESSION", l); return TRUE;
    case WM_CLOSE: ExitTrace(L"WM_CLOSE"); DestroyWindow(h); return 0;
    case WM_ENDSESSION: ExitTrace(L"ENDSESSION", w); if (w) { for (int i = 0; i < g_nhid; i++) if (IsWindow(g_hid[i])) ShowWindow(g_hid[i], SW_SHOW); } return 0;
    case WM_DESTROY: ExitTrace(L"WM_DESTROY"); GuardStop(); CalClose(); if (RecNs::hw) DestroyWindow(RecNs::hw); VolNs::Stop(); DupNs::Stop(); PhoneNs::Stop(); CamRecNs::Stop(); RecNs::CamWkStop(); CamSrcNs::Stop(); PostQuitMessage(0); return 0;     // запись корректно дописывается
    }
    if (m == g_msgTaskbar && m) { TrayAdd(); return 0; }
    return DefWindowProcW(h, m, w, l);
}

static BOOL RegClass(const wchar_t *name, WNDPROC proc, UINT style) {
    WNDCLASSW wc; memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = proc; wc.hInstance = g_inst; wc.lpszClassName = name; wc.style = style;
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    return RegisterClassW(&wc) != 0;
}
static void InitPaths(void) {
    GetModuleFileNameW(NULL, g_exe, MAX_PATH);
    lstrcpynW(g_dir, g_exe, MAX_PATH);
    wchar_t *p = g_dir + lstrlenW(g_dir);
    while (p > g_dir && p[-1] != L'\\') p--;
    *p = 0;
    lstrcpynW(g_ini, g_dir, MAX_PATH); Cat(g_ini, MAX_PATH, L"DKeys.ini");
    lstrcpynW(g_memDir, g_dir, MAX_PATH); Cat(g_memDir, MAX_PATH, L"memory\\");
    lstrcpynW(g_pyDir, g_dir, MAX_PATH); Cat(g_pyDir, MAX_PATH, L"scripts\\");
    lstrcpynW(g_runDir, g_dir, MAX_PATH); Cat(g_runDir, MAX_PATH, L"runs\\");
    lstrcpynW(g_recDir, g_dir, MAX_PATH); Cat(g_recDir, MAX_PATH, L"records\\");
}

static const wchar_t kEx1[] = LR"PY(# Вставить дату и время
# .dpy: DKeys запускает скрипт без окна и вставляет в место курсора всё, что он напечатал (print).
# Формат: %d день, %m месяц, %y год (2 цифры), %Y год (4), %H час, %M минуты, %S секунды.
import datetime
print(datetime.datetime.now().strftime("%d.%m.%y %H:%M"))
)PY";
static const wchar_t kEx2[] = LR"PY(# Курс доллара НБРБ
# .dpy: вставляет в место курсора официальный курс USD к белорусскому рублю, например 2.9921.
# Источник: API НБРБ, запасной - страница myfin.by/bank/kursy_valjut_nbrb.
import json, re, urllib.request

def get(url):
    r = urllib.request.Request(url, headers={"User-Agent": "Mozilla/5.0"})
    return urllib.request.urlopen(r, timeout=8).read().decode("utf-8")

try:
    rate = json.loads(get("https://api.nbrb.by/exrates/rates/USD?parammode=2"))["Cur_OfficialRate"]
    print(rate)
except Exception:
    html = get("https://myfin.by/bank/kursy_valjut_nbrb")
    m = re.search(r'kursy_valjut_nbrb/usd[^>]*>[^<]*</a></td><td>([\d.,]+)</td>', html)
    print(m.group(1))
)PY";
#include "check_update.inc"
#include "calendar_add_selection.inc"                                                  // kEx5, kEx6: примеры для календаря (scripts\calendar_add_selection.py и onreminder.py)
#include "onreminder.inc"
static void EnsureUpdater(void) {                                                    // скрипт проверки обновлений: кладём, если его нет (в том числе у тех, у кого папка scripts уже была)
    wchar_t f[MAX_PATH]; lstrcpynW(f, g_pyDir, MAX_PATH); Cat(f, MAX_PATH, L"check_update.py");
    if (GetFileAttributesW(f) == INVALID_FILE_ATTRIBUTES) WriteText(f, kEx3);
}
static void MakeScripts(void) {                                                       // папка scripts создана впервые: кладём примеры (два .dpy и два скрипта для календаря)
    wchar_t f[MAX_PATH];
    lstrcpynW(f, g_pyDir, MAX_PATH); Cat(f, MAX_PATH, L"datetime.dpy"); WriteText(f, kEx1);
    lstrcpynW(f, g_pyDir, MAX_PATH); Cat(f, MAX_PATH, L"usd_nbrb.dpy"); WriteText(f, kEx2);
    lstrcpynW(f, g_pyDir, MAX_PATH); Cat(f, MAX_PATH, L"calendar_add_selection.py"); WriteText(f, kEx5);
    lstrcpynW(f, g_pyDir, MAX_PATH); Cat(f, MAX_PATH, L"onreminder.py"); WriteText(f, kEx6);
}

// Сторож: DKeys.exe watch <pid> - отдельный процесс без окон; ждёт завершения DKeys и пишет в %TEMP%\dkeys_exit.log код выхода
// (0 - обычный выход, 1 - убит снаружи, 0xC... - падение) и список процессов в тот момент
static int WatchProc(DWORD pid) {
    HANDLE ph = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!ph) return 1;
    WaitForSingleObject(ph, INFINITE);
    DWORD code = 0; GetExitCodeProcess(ph, &code); CloseHandle(ph);
    wchar_t *b = (wchar_t *)Alloc(2200 * sizeof(wchar_t)); if (!b) return 1;
    SYSTEMTIME st; GetLocalTime(&st);
    int n = wsprintfW(b, L"%04u-%02u-%02u %02u:%02u:%02u watch: pid=%u exit=0x%08X procs:", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, pid, code);
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap != INVALID_HANDLE_VALUE) {
        PROCESSENTRY32W pe; pe.dwSize = sizeof pe;
        for (BOOL ok = Process32FirstW(snap, &pe); ok && n < 1900; ok = Process32NextW(snap, &pe)) n += wsprintfW(b + n, L" %s", pe.szExeFile);
        CloseHandle(snap);
    }
    b[n++] = L'\r'; b[n++] = L'\n';
    wchar_t p[MAX_PATH]; GetTempPathW(MAX_PATH, p); lstrcatW(p, L"dkeys_exit.log");
    char *u = (char *)Alloc(n * 3 + 4); int l = u ? WideCharToMultiByte(CP_UTF8, 0, b, n, u, n * 3 + 4, NULL, NULL) : 0;
    HANDLE h = CreateFileW(p, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_ALWAYS, 0, NULL);
    if (h != INVALID_HANDLE_VALUE) { DWORD w; if (l) WriteFile(h, u, l, &w, NULL); CloseHandle(h); }
    return 0;
}

static void WatchStart(void) {
    wchar_t exe[MAX_PATH], cmd[MAX_PATH + 40];
    GetModuleFileNameW(NULL, exe, MAX_PATH);
    wsprintfW(cmd, L"\"%s\" watch %u", exe, GetCurrentProcessId());
    STARTUPINFOW si; PROCESS_INFORMATION pi; memset(&si, 0, sizeof si); si.cb = sizeof si;
    if (CreateProcessW(NULL, cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW | DETACHED_PROCESS, NULL, NULL, &si, &pi)) { CloseHandle(pi.hThread); CloseHandle(pi.hProcess); }
}

static int Run(void) {
    g_heap = GetProcessHeap();
    g_inst = GetModuleHandleW(NULL);
    {                                                                               // DKeys.exe do "действие": передать запущенному DKeys и выйти (код 0 - принято, 2 - не запущен, 3 - не принято/выключено в [Remote])
        const wchar_t *c = GetCommandLineW();
        if (*c == L'"') { c++; while (*c && *c != L'"') c++; if (*c) c++; } else while (*c && *c != L' ') c++;
        while (*c == L' ') c++;
        for (int u = 0; u < 2; u++) {                                               // DKeys.exe vcamreg | vcamunreg: (раз)регистрация dkvcam.dll в HKLM (нужны права администратора), код 0 - готово
            const wchar_t *w = u ? L"vcamunreg" : L"vcamreg"; int i = 0;
            while (w[i] && (c[i] | 32) == w[i]) i++;
            if (!w[i] && (c[i] == L' ' || !c[i])) return PhoneNs::RegCmd(!u);
        }
        if ((c[0] | 32) == L'w' && (c[1] | 32) == L'a' && (c[2] | 32) == L't' && (c[3] | 32) == L'c' && (c[4] | 32) == L'h' && c[5] == L' ') {
            DWORD pid = 0; for (const wchar_t *d = c + 6; *d >= L'0' && *d <= L'9'; d++) pid = pid * 10 + (*d - L'0');
            return pid ? WatchProc(pid) : 1;
        }
        if ((c[0] | 32) == L'd' && (c[1] | 32) == L'o' && (c[2] == L' ' || !c[2])) {
            c += 2; while (*c == L' ') c++;
            int n = lstrlenW(c); wchar_t *a = (wchar_t *)Alloc((n + 2) * sizeof(wchar_t)); lstrcpyW(a, c);
            if (n >= 2 && a[0] == L'"' && a[n - 1] == L'"') { a[n - 1] = 0; MoveMemory(a, a + 1, n * sizeof(wchar_t)); }
            HWND tw = FindWindowW(L"DKMain", L"DKeys"); int rc = 2;
            if (tw && *a) { COPYDATASTRUCT cd; cd.dwData = GetEnvironmentVariableW(L"DKEYS_EVENT_UID", NULL, 0) ? 0x444C : 0x444B; cd.cbData = (lstrlenW(a) + 1) * sizeof(wchar_t); cd.lpData = a; rc = SendMessageW(tw, WM_COPYDATA, 0, (LPARAM)&cd) ? 0 : 3; }
            return rc;
        }
    }
    BOOL wait = ContainsI(GetCommandLineW(), L"/wait");
    if (ContainsI(GetCommandLineW(), L"/noadmin")) g_admCmd = 0; else if (ContainsI(GetCommandLineW(), L"/admin")) g_admCmd = 1;
    HANDLE mx = NULL;
    for (int i = 0; i < 50; i++) {
        mx = CreateMutexW(NULL, TRUE, L"Local\\DKeys_single_instance");
        if (GetLastError() != ERROR_ALREADY_EXISTS) break;
        CloseHandle(mx); mx = NULL;
        if (!wait) return 0;
        Sleep(100);
    }
    if (!mx) return 0;
    g_elev = IsElevated();
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    InitPaths();
    {                                                                              // старая папка py -> scripts (один раз)
        wchar_t old[MAX_PATH]; lstrcpynW(old, g_dir, MAX_PATH); Cat(old, MAX_PATH, L"py");
        if (GetFileAttributesW(g_pyDir) == INVALID_FILE_ATTRIBUTES && GetFileAttributesW(old) != INVALID_FILE_ATTRIBUTES) MoveFileW(old, g_pyDir);
    }
    CreateDirectoryW(g_memDir, NULL);
    if (CreateDirectoryW(g_pyDir, NULL)) MakeScripts();
    EnsureUpdater();
    CreateDirectoryW(g_runDir, NULL); CreateDirectoryW(g_recDir, NULL);
    LoadConfig();
    if (g_elev && !WantAdmin() && !ContainsI(GetCommandLineW(), L"/deelev")) {      // Admin=0 или /noadmin: перезапуск без прав (при автозапуске ждём explorer до 30 с)
        for (int i = 0; i < 60; i++) {
            if (RunUnelevated(g_admCmd == 0 ? L"/wait /noadmin /deelev" : L"/wait /deelev")) { CloseHandle(mx); return 0; }
            Sleep(500);
        }
    }
    SetEnvironmentVariableW(L"DKEYS_ADMIN", WantAdmin() ? L"1" : L"0");             // скриптам обновления: перезапускать ли DKeys от администратора
    BuffersLoad(); HistLoad();
    RegClass(L"DKMain", MainProc, 0); RegClass(L"DKToast", ToastProc, CS_DROPSHADOW);
    RegClass(L"DKPop", PopProc, CS_DROPSHADOW); RegClass(L"DKEdit", EdProc, 0);
    g_hwnd = CreateWindowExW(WS_EX_TOOLWINDOW, L"DKMain", L"DKeys", WS_POPUP, 0, 0, 0, 0, NULL, NULL, g_inst, NULL);
    if (!g_hwnd) return 1;
    InitFormats();
    g_msgTaskbar = RegisterWindowMessageW(L"TaskbarCreated");
    ChangeWindowMessageFilterEx(g_hwnd, WM_COPYDATA, g_remote ? MSGFLT_ALLOW : MSGFLT_RESET, NULL);
    ChangeWindowMessageFilterEx(g_hwnd, g_msgTaskbar, MSGFLT_ALLOW, NULL);   // от админа иначе не получим сообщение от explorer
    g_icon = (HICON)LoadImageW(g_inst, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR);
    TrayAdd();
    WTSRegisterSessionNotification(g_hwnd, 0);
    { SYSTEM_POWER_STATUS sp; if (GetSystemPowerStatus(&sp) && sp.ACLineStatus != 255) g_acPrev = sp.ACLineStatus == 1; }
    SetTimer(g_hwnd, TID_SCHED, 5000, NULL);
    g_caps = GetKeyState(VK_CAPITAL) & 1;
    HANDLE ev = CreateEventW(NULL, TRUE, FALSE, NULL);
    HANDLE ht = CreateThread(NULL, 0, HookThread, ev, 0, &g_hookTid);
    WaitForSingleObject(ev, 3000); CloseHandle(ev);
    SetThreadPriority(ht, THREAD_PRIORITY_ABOVE_NORMAL);
    if (g_histOn) AddClipboardFormatListener(g_hwnd);
    RecShowSync(); VolSync(); DupSync(); CamRecSync(); TmResumeSaved();
    SchEvent(SE_START); SchBadToast(); RemStart(); CalSyncStart();
    MSG msg; int gm, bad = 0;
    ExitTrace(L"start"); WatchStart();
    while ((gm = (int)GetMessageW(&msg, NULL, 0, 0)) != 0) {
        if (gm < 0) { if (++bad > 100) { ExitTrace(L"GetMessage error", GetLastError()); break; } Sleep(50); continue; }   // сбой GetMessage - не выходить сразу
        bad = 0;
        if (g_hwndRec && IsDialogMessageW(g_hwndRec, &msg)) continue; TranslateMessage(&msg); DispatchMessageW(&msg);
    }
    ExitTrace(L"loop end", (UINT64)msg.wParam);
    for (int i = 0; i < g_nhid; i++) if (IsWindow(g_hid[i])) ShowWindow(g_hid[i], SW_SHOW);
    Shell_NotifyIconW(NIM_DELETE, &g_nid);
    PostThreadMessageW(g_hookTid, WM_QUIT, 0, 0);
    WaitForSingleObject(ht, 1000);
    CloseHandle(mx);
    return 0;
}

extern "C" void start(void) { ExitProcess(Run()); }



























