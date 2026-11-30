// dkvcam.dll - прототип виртуальной камеры Windows 11 (Media Foundation virtual camera) для DKeys.
// Чистый COM/WinAPI без CRT. Грузится службой Frame Server (LOCAL SERVICE), а не нашим процессом.
// Устройство: Activator (IMFActivate, это и есть CLSID) -> MediaSource (IMFMediaSourceEx) -> Stream (IMFMediaStream2).
// Источник кадров изолирован в разделе "ИСТОЧНИК КАДРОВ" (GetFrame): сейчас тестовый генератор,
// позже сюда придёт общая память от DKeys.
// Схема устройства сверена с github.com/smourier/VCamSample (MIT), код написан заново.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <initguid.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfobjects.h>
#include <mferror.h>
#include <mfvirtualcamera.h>
#include <ks.h>
#include <ksmedia.h>
#include <ksproxy.h>
#include <sddl.h>
#include "vcamshm.h"
#pragma comment(linker, "/VERSION:5.3")     // версия образа (этап 5.3: камеру создаёт сам DKeys); видна в свойствах PE, меняет файл при пересборке

// GUID-ы, которых нет в import-библиотеках
DEFINE_GUID(DK_PINNAME_VIDEO_CAPTURE, 0xFB6C4281, 0x0353, 0x11D1, 0x90, 0x5F, 0x00, 0x00, 0xC0, 0xCC, 0x16, 0xBA);
DEFINE_GUID(DK_KSCAMERAPROFILE_Legacy, 0xB4894D81, 0x62B7, 0x4EEC, 0x87, 0x40, 0x80, 0x65, 0x8C, 0x4A, 0x9D, 0x3E);

// CLSID камеры DKeys: {6B1E9A52-3D7C-4F08-9A25-C1D84E7F03B6}
DEFINE_GUID(CLSID_DKeysVCam, 0x6B1E9A52, 0x3D7C, 0x4F08, 0x9A, 0x25, 0xC1, 0xD8, 0x4E, 0x7F, 0x03, 0xB6);
static const wchar_t kClsidStr[] = L"{6B1E9A52-3D7C-4F08-9A25-C1D84E7F03B6}";

// ---------------------------------------------------------------- рантайм без CRT
#pragma optimize("", off)
extern "C" void *memset(void *d, int c, size_t n) { BYTE *p = (BYTE *)d; while (n--) *p++ = (BYTE)c; return d; }
extern "C" void *memcpy(void *d, const void *s, size_t n) { BYTE *p = (BYTE *)d; const BYTE *q = (const BYTE *)s; while (n--) *p++ = *q++; return d; }
extern "C" int memcmp(const void *a, const void *b, size_t n) { const BYTE *p = (const BYTE *)a, *q = (const BYTE *)b; while (n--) { if (*p != *q) return *p < *q ? -1 : 1; p++; q++; } return 0; }
#pragma optimize("", on)
#pragma function(memset, memcpy, memcmp)

void *operator new(size_t n) { return HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, n); }
void operator delete(void *p) { if (p) HeapFree(GetProcessHeap(), 0, p); }
void operator delete(void *p, size_t) { if (p) HeapFree(GetProcessHeap(), 0, p); }
extern "C" int _fltused = 1;

static HMODULE g_hMod;
static LONG g_locks;   // живые объекты + LockServer

// быстрое копирование 8 байт за раз (n кратно 8, указатели выровнены)
static void Copy8(void *d, const void *s, size_t n)
{
    UINT64 *a = (UINT64 *)d; const UINT64 *b = (const UINT64 *)s;
    for (size_t i = 0; i < n / 8; i++) a[i] = b[i];
}

// ---------------------------------------------------------------- журнал (служба: консоли нет)
// OutputDebugString + файл %TEMP%\dkvcam.log (для службы это C:\Windows\ServiceProfiles\LocalService\AppData\Local\Temp).
// Включается значением HKLM\Software\DKeys\VCam : Log (DWORD) = 1, по умолчанию выключен.
static int g_logOn = -1;
static void Log(const wchar_t *fmt, ...)
{
    if (g_logOn < 0)
    {
        DWORD v = 0, sz = sizeof v;
        RegGetValueW(HKEY_LOCAL_MACHINE, L"Software\\DKeys\\VCam", L"Log", RRF_RT_REG_DWORD, NULL, &v, &sz);
        g_logOn = v ? 1 : 0;
    }
    if (!g_logOn) return;
    wchar_t buf[512];
    va_list ap; va_start(ap, fmt);
    int n = wvsprintfW(buf, fmt, ap);
    va_end(ap);
    if (n > 0 && n < 510) { buf[n++] = L'\r'; buf[n++] = L'\n'; buf[n] = 0; }
    OutputDebugStringW(buf);
    wchar_t path[MAX_PATH + 16];
    DWORD l = GetTempPathW(MAX_PATH, path);
    if (!l) return;
    lstrcpyW(path + l, L"dkvcam.log");
    HANDLE h = CreateFileW(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return;
    char u[1100]; int ul = WideCharToMultiByte(CP_UTF8, 0, buf, -1, u, sizeof u, NULL, NULL);
    DWORD wr; if (ul > 1) WriteFile(h, u, ul - 1, &wr, NULL);
    CloseHandle(h);
}

// ================================================================ ОБЩАЯ ПАМЯТЬ С DKEYS
// Секцию создаёт эта DLL (у службы есть SeCreateGlobalPrivilege) с DACL, пускающим запись интерактивных пользователей;
// DKeys любых прав открывает её и кладёт кадры. Раскладка и протокол публикации - vcamshm.h.
static VcamShm *g_shm;
static HANDLE g_shmH;

static void ShmEnsure()
{
    if (g_shm) return;
    SECURITY_ATTRIBUTES sa; sa.nLength = sizeof sa; sa.bInheritHandle = FALSE; sa.lpSecurityDescriptor = NULL;
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(VCAM_SHM_SDDL, SDDL_REVISION_1, &sa.lpSecurityDescriptor, NULL))
    { Log(L"Shm: SDDL ошибка %u", GetLastError()); return; }
    HANDLE h = CreateFileMappingW(INVALID_HANDLE_VALUE, &sa, PAGE_READWRITE, 0, VCAM_SHM_SIZE, VCAM_SHM_NAME);
    DWORD err = GetLastError();
    LocalFree(sa.lpSecurityDescriptor);
    if (!h) { Log(L"Shm: CreateFileMapping ошибка %u", err); return; }
    VcamShm *s = (VcamShm *)MapViewOfFile(h, FILE_MAP_ALL_ACCESS, 0, 0, VCAM_SHM_SIZE);
    if (!s) { Log(L"Shm: MapViewOfFile ошибка %u", GetLastError()); CloseHandle(h); return; }
    if (s->magic != VCAM_MAGIC || s->version != VCAM_VERSION)     // новая секция (или чужая версия): заголовок с нуля
    {
        memset(s, 0, sizeof(VcamShm));
        s->version = VCAM_VERSION; s->hdrSize = VCAM_HDR; s->bufSize = VCAM_BUFSZ;
        MemoryBarrier();
        s->magic = VCAM_MAGIC;
    }
    g_shmH = h; g_shm = s;
    Log(L"Shm: создана/открыта (уже была: %d)", err == ERROR_ALREADY_EXISTS);
}

// «камеру открыли / закрыли»: DKeys по этому флагу включает и выключает приём с телефона
static void ShmSetOpen(int open, UINT w, UINT h)
{
    ShmEnsure();
    if (!g_shm) return;
    if (open) { g_shm->camW = w; g_shm->camH = h; g_shm->hb = GetTickCount64(); }
    InterlockedExchange(&g_shm->open, open);
}

// Последний опубликованный кадр DKeys нужного размера и не старше VCAM_STALE_MS -> buf; иначе false.
static bool ShmRead(int w, int h, BYTE *buf, unsigned long long *qpc)
{
    VcamShm *s = g_shm;
    if (!s || s->magic != VCAM_MAGIC) return false;
    size_t sz = ((size_t)w * h * 3 / 2) & ~(size_t)7;
    if (sz > VCAM_BUFSZ) return false;
    for (int attempt = 0; attempt < 2; attempt++)
    {
        long i = s->last;
        if (i < 0 || i >= VCAM_NBUF) return false;
        VcamBuf *b = &s->b[i];
        long g1 = b->gen;
        if (g1 & 1) continue;
        MemoryBarrier();
        unsigned long long st = b->stamp;
        if (b->w != (UINT)w || b->h != (UINT)h || st == 0 || GetTickCount64() - st > VCAM_STALE_MS) return false;
        unsigned long long q = b->qpc;
        Copy8(buf, (const BYTE *)s + VCAM_HDR + (size_t)i * VCAM_BUFSZ, sz);
        MemoryBarrier();
        if (b->gen == g1) { *qpc = q; return true; }
    }
    return false;
}

// ================================================================ ИСТОЧНИК КАДРОВ
// Единственное место, откуда берётся картинка: кадр DKeys из общей памяти, а без него (DKeys не запущен, телефон не
// подключён, кадры старше секунды) - «нет сигнала»: приглушённая тестовая картинка (движется - видно, что камера жива).

struct Gen
{
    int w, h;
    BYTE *bg;       // статический фон NV12 (w*h*3/2)
    BYTE *frame;    // рабочий кадр
};

static const BYTE kBars[8][3] = {    // 75% цветные полосы, YUV (BT.601, limited)
    {180,128,128},{162,44,142},{131,156,44},{112,72,58},{84,184,198},{65,100,212},{35,212,114},{16,128,128}
};
static const BYTE kFont[10][7] = {   // цифры 5x7
    {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E},{0x04,0x0C,0x04,0x04,0x04,0x04,0x0E},{0x0E,0x11,0x01,0x02,0x04,0x08,0x1F},
    {0x1F,0x02,0x04,0x02,0x01,0x11,0x0E},{0x02,0x06,0x0A,0x12,0x1F,0x02,0x02},{0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E},
    {0x06,0x08,0x10,0x1E,0x11,0x11,0x0E},{0x1F,0x01,0x02,0x04,0x08,0x08,0x08},{0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E},
    {0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C}};

static void FillRectY(Gen *g, int x0, int y0, int x1, int y1, BYTE y)
{
    if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0; if (x1 > g->w) x1 = g->w; if (y1 > g->h) y1 = g->h;
    for (int j = y0; j < y1; j++) { BYTE *p = g->frame + (size_t)j * g->w; for (int i = x0; i < x1; i++) p[i] = y; }
}
static void FillRectUV(Gen *g, int x0, int y0, int x1, int y1, BYTE u, BYTE v)   // координаты в пикселях, чётные
{
    if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0; if (x1 > g->w) x1 = g->w; if (y1 > g->h) y1 = g->h;
    BYTE *uv = g->frame + (size_t)g->w * g->h;
    for (int j = y0 / 2; j < y1 / 2; j++) { BYTE *p = uv + (size_t)j * g->w; for (int i = x0 / 2; i < x1 / 2; i++) { p[2 * i] = u; p[2 * i + 1] = v; } }
}

static void GenFree(Gen *g)
{
    if (g->bg) HeapFree(GetProcessHeap(), 0, g->bg);
    if (g->frame) HeapFree(GetProcessHeap(), 0, g->frame);
    g->bg = g->frame = NULL;
}

static bool GenInit(Gen *g, int w, int h)
{
    GenFree(g);
    g->w = w; g->h = h;
    size_t ysz = (size_t)w * h, total = ysz * 3 / 2;
    g->bg = (BYTE *)HeapAlloc(GetProcessHeap(), 0, total + 16);
    g->frame = (BYTE *)HeapAlloc(GetProcessHeap(), 0, total + 16);
    if (!g->bg || !g->frame) { GenFree(g); return false; }
    // frame временно используем как холст для фона
    int barsH = h * 3 / 4 & ~1, rampH = (h * 15 / 100) & ~1;
    for (int j = 0; j < h; j++)
    {
        BYTE *p = g->bg + (size_t)j * w;
        for (int i = 0; i < w; i++)
        {
            if (j < barsH) p[i] = kBars[i * 8 / w][0];
            else if (j < barsH + rampH) p[i] = (BYTE)(16 + (i * 219) / w);
            else p[i] = 16;
        }
    }
    BYTE *uv = g->bg + ysz;
    for (int j = 0; j < h / 2; j++)
    {
        BYTE *p = uv + (size_t)j * w;
        for (int i = 0; i < w / 2; i++)
        {
            BYTE u = 128, v = 128;
            if (j * 2 < barsH) { const BYTE *c = kBars[(i * 2) * 8 / w]; u = c[1]; v = c[2]; }
            p[2 * i] = u; p[2 * i + 1] = v;
        }
    }
    return true;
}

// Отдать кадр номер n (NV12, шаг = w) в g->frame. 'scale' - размер пикселя шрифта.
static const BYTE *GenFrame(Gen *g, UINT64 n)
{
    int w = g->w, h = g->h;
    size_t total = (size_t)w * h * 3 / 2;
    Copy8(g->frame, g->bg, total & ~(size_t)7);
    int barsH = h * 3 / 4 & ~1, rampH = (h * 15 / 100) & ~1;

    // бегущая белая вертикальная полоса по цветным полосам: 12 пикселей/кадр при 1080p
    int bw = (w / 120) & ~1; if (bw < 4) bw = 4;
    int bx = (int)((n * (UINT64)(w / 160)) % (UINT64)w) & ~1;
    FillRectY(g, bx, 0, bx + bw, barsH, 235);
    FillRectUV(g, bx, 0, bx + bw, barsH, 128, 128);

    // дорожка внизу: ячейка делает шаг каждый кадр, круг = 30 кадров (1 с при 30 fps)
    int trackY = barsH + rampH, cw = w / 30;
    int cx = (int)(n % 30) * cw;
    FillRectY(g, cx, trackY, cx + cw, h, 235);
    FillRectUV(g, cx & ~1, trackY & ~1, (cx + cw) & ~1, h, 128, 128);

    // счётчик кадров в чёрной плашке по центру цветных полос
    int sc = h / 100; if (sc < 3) sc = 3;
    BYTE digs[10]; int nd = 0;
    UINT64 t = n; do { digs[nd++] = (BYTE)(t % 10); t /= 10; } while (t && nd < 10);
    if (nd < 6) { while (nd < 6) digs[nd++] = 0; }
    int tw = nd * 6 * sc - sc, th = 7 * sc;
    int px = ((w - tw) / 2 - 2 * sc) & ~1, py = ((barsH - th) / 2 - 2 * sc) & ~1;
    FillRectY(g, px, py, px + tw + 4 * sc, py + th + 4 * sc, 16);
    FillRectUV(g, px, py, px + tw + 4 * sc, py + th + 4 * sc, 128, 128);
    for (int d = 0; d < nd; d++)
    {
        const BYTE *gl = kFont[digs[nd - 1 - d]];
        int ox = px + 2 * sc + d * 6 * sc, oy = py + 2 * sc;
        for (int r = 0; r < 7; r++)
            for (int c = 0; c < 5; c++)
                if (gl[r] & (0x10 >> c))
                    FillRectY(g, ox + c * sc, oy + r * sc, ox + (c + 1) * sc, oy + (r + 1) * sc, 235);
    }
    return g->frame;
}

// Функция "дай кадр": заполняет buf (NV12, размер w x h, шаг w) и возвращает true.
// ts - метка времени кадра (100 нс, база MFGetSystemTime). Будущая версия: брать из общей памяти DKeys.
static bool GetFrame(Gen *g, UINT64 n, BYTE *buf, LONGLONG *ts, unsigned long long *qpc)
{
    if (g_shm) g_shm->hb = GetTickCount64();
    *qpc = 0;
    if (!ShmRead(g->w, g->h, buf, qpc))
    {
        const BYTE *f = GenFrame(g, n);
        size_t ysz = (size_t)g->w * g->h, tot = ysz * 3 / 2;
        for (size_t i = 0; i < ysz; i++) buf[i] = (BYTE)(16 + ((f[i] - 16) >> 2));           // яркость /4
        for (size_t i = ysz; i < tot; i++) buf[i] = (BYTE)(128 + (((int)f[i] - 128) >> 1));   // цвет /2
    }
    *ts = MFGetSystemTime();
    return true;
}


// Замер возраста кадра: от готовности в DKeys (QPC) до выдачи Frame Server; раз в секунду - в общую память (и в журнал).
static LONGLONG g_qf;
static unsigned long long g_aSum, g_aMax, g_aN, g_aDup, g_aLastQ; static DWORD g_aT0;
static void AgeStat(unsigned long long fq)
{
    if (!g_qf) { LARGE_INTEGER f; QueryPerformanceFrequency(&f); g_qf = f.QuadPart; }
    if (fq)
    {
        LARGE_INTEGER n; QueryPerformanceCounter(&n);
        unsigned long long a = (unsigned long long)(n.QuadPart - (LONGLONG)fq) * 10000 / g_qf;     // 0.1 мс
        g_aSum += a; if (a > g_aMax) g_aMax = a; g_aN++;
        if (fq == g_aLastQ) g_aDup++;
        g_aLastQ = fq;
    }
    DWORD t = GetTickCount();
    if (!g_aT0) g_aT0 = t;
    if (t - g_aT0 >= 1000)
    {
        if (g_shm && g_aN) { g_shm->ageAvg10 = (unsigned int)(g_aSum / g_aN); g_shm->ageMax10 = (unsigned int)g_aMax; g_shm->ageDup = (unsigned int)g_aDup; }
        else if (g_shm) { g_shm->ageAvg10 = g_shm->ageMax10 = g_shm->ageDup = 0; }
        if (g_aN) Log(L"Возраст кадра при выдаче: средний %u.%u мс, макс %u.%u мс, повторов %u из %u", (UINT)(g_aSum / g_aN / 10), (UINT)(g_aSum / g_aN % 10), (UINT)(g_aMax / 10), (UINT)(g_aMax % 10), (UINT)g_aDup, (UINT)g_aN);
        g_aSum = g_aMax = g_aN = g_aDup = 0; g_aT0 = t;
    }
}
// кадры от DKeys идут (последний свежий)? тогда выдаём по их приходу, а не по своим 30 тактам
static bool ShmLive()
{
    VcamShm *s = g_shm;
    if (!s || s->magic != VCAM_MAGIC) return false;
    long i = s->last; if (i < 0 || i >= VCAM_NBUF) return false;
    unsigned long long st = s->b[i].stamp;
    return st != 0 && GetTickCount64() - st <= VCAM_STALE_MS;
}

// ================================================================ MediaStream
struct MediaSource;

static const int kMaxTok = 64;

struct MediaStream : IMFMediaStream2
{
    LONG ref;
    CRITICAL_SECTION cs;
    IMFMediaEventQueue *queue;
    IMFAttributes *attrs;
    IMFStreamDescriptor *desc;
    IMFMediaSource *source;      // сильная ссылка до Shutdown
    MF_STREAM_STATE state;
    GUID format;
    int w, h, fps;
    // поток подачи кадров
    HANDLE hThread, hStop, hTok;
    IUnknown *tok[kMaxTok]; int tokN;
    Gen gen;

    MediaStream() : ref(1), queue(NULL), attrs(NULL), desc(NULL), source(NULL), state(MF_STREAM_STATE_STOPPED),
                    w(1920), h(1080), fps(30), hThread(NULL), hStop(NULL), hTok(NULL), tokN(0)
    {
        InitializeCriticalSection(&cs);
        InterlockedIncrement(&g_locks);
    }
    ~MediaStream()
    {
        StopThread();
        GenFree(&gen);
        DeleteCriticalSection(&cs);
        InterlockedDecrement(&g_locks);
    }

    // IUnknown
    STDMETHODIMP QueryInterface(REFIID riid, void **ppv) override
    {
        if (!ppv) return E_POINTER;
        *ppv = NULL;
        if (riid == IID_IUnknown || riid == __uuidof(IMFMediaEventGenerator) || riid == __uuidof(IMFMediaStream) || riid == __uuidof(IMFMediaStream2))
            *ppv = static_cast<IMFMediaStream2 *>(this);
        else if (riid == __uuidof(IMFAttributes) && attrs) { attrs->AddRef(); *ppv = attrs; return S_OK; }
        else return E_NOINTERFACE;
        AddRef();
        return S_OK;
    }
    STDMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&ref); }
    STDMETHODIMP_(ULONG) Release() override { LONG r = InterlockedDecrement(&ref); if (!r) delete this; return r; }

    HRESULT Init(IMFMediaSource *src, DWORD id);
    HRESULT Start(IMFMediaType *type);
    HRESULT Stop();
    void Shutdown();
    void StopThread();
    static DWORD WINAPI ThreadProc(void *p) { ((MediaStream *)p)->Run(); return 0; }
    void Run();

    // IMFMediaEventGenerator
    STDMETHODIMP GetEvent(DWORD fl, IMFMediaEvent **e) override { IMFMediaEventQueue *q = Q(); if (!q) return MF_E_SHUTDOWN; HRESULT hr = q->GetEvent(fl, e); q->Release(); return hr; }
    STDMETHODIMP BeginGetEvent(IMFAsyncCallback *cb, IUnknown *st) override { IMFMediaEventQueue *q = Q(); if (!q) return MF_E_SHUTDOWN; HRESULT hr = q->BeginGetEvent(cb, st); q->Release(); return hr; }
    STDMETHODIMP EndGetEvent(IMFAsyncResult *r, IMFMediaEvent **e) override { IMFMediaEventQueue *q = Q(); if (!q) return MF_E_SHUTDOWN; HRESULT hr = q->EndGetEvent(r, e); q->Release(); return hr; }
    STDMETHODIMP QueueEvent(MediaEventType t, REFGUID ext, HRESULT st, const PROPVARIANT *v) override { IMFMediaEventQueue *q = Q(); if (!q) return MF_E_SHUTDOWN; HRESULT hr = q->QueueEventParamVar(t, ext, st, v); q->Release(); return hr; }
    IMFMediaEventQueue *Q() { EnterCriticalSection(&cs); IMFMediaEventQueue *q = queue; if (q) q->AddRef(); LeaveCriticalSection(&cs); return q; }

    // IMFMediaStream
    STDMETHODIMP GetMediaSource(IMFMediaSource **pp) override
    {
        if (!pp) return E_POINTER; *pp = NULL;
        EnterCriticalSection(&cs); IMFMediaSource *s = source; if (s) s->AddRef(); LeaveCriticalSection(&cs);
        if (!s) return MF_E_SHUTDOWN; *pp = s; return S_OK;
    }
    STDMETHODIMP GetStreamDescriptor(IMFStreamDescriptor **pp) override
    {
        if (!pp) return E_POINTER; *pp = NULL;
        EnterCriticalSection(&cs); IMFStreamDescriptor *d = desc; if (d) d->AddRef(); LeaveCriticalSection(&cs);
        if (!d) return MF_E_SHUTDOWN; *pp = d; return S_OK;
    }
    STDMETHODIMP RequestSample(IUnknown *token) override
    {
        EnterCriticalSection(&cs);
        HRESULT hr = S_OK;
        if (!queue) hr = MF_E_SHUTDOWN;
        else if (state != MF_STREAM_STATE_RUNNING) hr = MF_E_INVALIDREQUEST;
        else if (tokN >= kMaxTok) hr = MF_E_NOTACCEPTING;
        else { if (token) token->AddRef(); tok[tokN++] = token; SetEvent(hTok); }
        LeaveCriticalSection(&cs);
        return hr;
    }

    // IMFMediaStream2
    STDMETHODIMP SetStreamState(MF_STREAM_STATE v) override
    {
        if (v == state) return S_OK;
        switch (v)
        {
        case MF_STREAM_STATE_PAUSED:
            if (state != MF_STREAM_STATE_RUNNING) return MF_E_INVALID_STATE_TRANSITION;
            state = v; return S_OK;
        case MF_STREAM_STATE_RUNNING: return Start(NULL);
        case MF_STREAM_STATE_STOPPED: return Stop();
        }
        return MF_E_INVALID_STATE_TRANSITION;
    }
    STDMETHODIMP GetStreamState(MF_STREAM_STATE *v) override { if (!v) return E_POINTER; *v = state; return S_OK; }
};

HRESULT MediaStream::Init(IMFMediaSource *src, DWORD id)
{
    source = src; src->AddRef();
    HRESULT hr = MFCreateAttributes(&attrs, 8);
    if (FAILED(hr)) return hr;
    attrs->SetGUID(MF_DEVICESTREAM_STREAM_CATEGORY, DK_PINNAME_VIDEO_CAPTURE);
    attrs->SetUINT32(MF_DEVICESTREAM_STREAM_ID, id);
    attrs->SetUINT32(MF_DEVICESTREAM_FRAMESERVER_SHARED, 1);
    attrs->SetUINT32(MF_DEVICESTREAM_ATTRIBUTE_FRAMESOURCE_TYPES, MFFrameSourceTypes_Color);
    hr = MFCreateEventQueue(&queue);
    if (FAILED(hr)) return hr;

    // Режимы: NV12 1920x1080@30 (первый - по умолчанию) , 1280x720@30 и 3840x2160@30, затем вертикальные 1080x1920, 720x1280 и 2160x3840 (для программ с портретом).
    // Конвертер YUY2 в Frame Server (DirectShow-мост) портит кадры с шириной не кратной 64 (1080, 720): NV12 чистый, YUY2 - с перекосом.
    static const int kSz[10][3] = { {1920, 1080, 30}, {1280, 720, 30}, {3840, 2160, 30}, {1080, 1920, 30}, {720, 1280, 30}, {2160, 3840, 30}, {1920, 1080, 60}, {1280, 720, 60}, {1080, 1920, 60}, {720, 1280, 60} };
    IMFMediaType *types[10] = {};
    for (int i = 0; i < 10; i++)
    {
        IMFMediaType *t;
        hr = MFCreateMediaType(&t);
        if (FAILED(hr)) return hr;
        t->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
        t->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_NV12);
        MFSetAttributeSize(t, MF_MT_FRAME_SIZE, kSz[i][0], kSz[i][1]);
        MFSetAttributeRatio(t, MF_MT_FRAME_RATE, kSz[i][2], 1);
        MFSetAttributeRatio(t, MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
        t->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
        t->SetUINT32(MF_MT_ALL_SAMPLES_INDEPENDENT, TRUE);
        t->SetUINT32(MF_MT_DEFAULT_STRIDE, kSz[i][0]);
        t->SetUINT32(MF_MT_SAMPLE_SIZE, kSz[i][0] * kSz[i][1] * 3 / 2);
        t->SetUINT32(MF_MT_AVG_BITRATE, (UINT32)((UINT64)kSz[i][0] * kSz[i][1] * 3 / 2 * 8 * kSz[i][2]));
        types[i] = t;
    }
    hr = MFCreateStreamDescriptor(id, 10, types, &desc);
    if (SUCCEEDED(hr))
    {
        desc->SetGUID(MF_DEVICESTREAM_STREAM_CATEGORY, DK_PINNAME_VIDEO_CAPTURE);
        desc->SetUINT32(MF_DEVICESTREAM_STREAM_ID, id);
        IMFMediaTypeHandler *mh;
        hr = desc->GetMediaTypeHandler(&mh);
        if (SUCCEEDED(hr)) { hr = mh->SetCurrentMediaType(types[0]); mh->Release(); }
    }
    for (int i = 0; i < 10; i++) if (types[i]) types[i]->Release();
    return hr;
}

HRESULT MediaStream::Start(IMFMediaType *type)
{
    IMFMediaType *cur = NULL;
    if (!type)
    {
        IMFMediaTypeHandler *mh = NULL;
        if (desc && SUCCEEDED(desc->GetMediaTypeHandler(&mh))) { mh->GetCurrentMediaType(&cur); mh->Release(); }
        type = cur;
    }
    HRESULT hr = S_OK;
    UINT32 tw = 1920, th = 1080, fn = 30, fd = 1;
    if (type) { MFGetAttributeSize(type, MF_MT_FRAME_SIZE, &tw, &th); MFGetAttributeRatio(type, MF_MT_FRAME_RATE, &fn, &fd); type->GetGUID(MF_MT_SUBTYPE, &format); }
    if (cur) cur->Release();
    if (tw < 64 || th < 64 || tw > 4096 || th > 4096 || (tw & 1) || (th & 1)) return MF_E_INVALIDMEDIATYPE;
    if (!queue) return MF_E_SHUTDOWN;

    StopThread();
    w = tw; h = th; fps = (fd && fn / fd >= 5 && fn / fd <= 120) ? (int)(fn / fd) : 30;
    if (!GenInit(&gen, w, h)) return E_OUTOFMEMORY;
    Log(L"MediaStream::Start %dx%d", w, h);
    hStop = CreateEventW(NULL, TRUE, FALSE, NULL);
    hTok = CreateEventW(NULL, TRUE, FALSE, NULL);
    EnterCriticalSection(&cs); state = MF_STREAM_STATE_RUNNING; LeaveCriticalSection(&cs);
    hThread = CreateThread(NULL, 0, ThreadProc, this, 0, NULL);
    if (!hThread) { state = MF_STREAM_STATE_STOPPED; return HRESULT_FROM_WIN32(GetLastError()); }
    ShmSetOpen(1, w, h);
    queue->QueueEventParamVar(MEStreamStarted, GUID_NULL, S_OK, NULL);
    return hr;
}

void MediaStream::StopThread()
{
    if (hThread)
    {
        SetEvent(hStop);
        WaitForSingleObject(hThread, 3000);
        CloseHandle(hThread); hThread = NULL;
    }
    if (hStop) { CloseHandle(hStop); hStop = NULL; }
    if (hTok) { CloseHandle(hTok); hTok = NULL; }
    EnterCriticalSection(&cs);
    for (int i = 0; i < tokN; i++) if (tok[i]) tok[i]->Release();
    tokN = 0;
    LeaveCriticalSection(&cs);
}

HRESULT MediaStream::Stop()
{
    if (!queue) return MF_E_SHUTDOWN;
    EnterCriticalSection(&cs); state = MF_STREAM_STATE_STOPPED; LeaveCriticalSection(&cs);
    StopThread();
    ShmSetOpen(0, w, h);
    queue->QueueEventParamVar(MEStreamStopped, GUID_NULL, S_OK, NULL);
    return S_OK;
}

void MediaStream::Shutdown()
{
    EnterCriticalSection(&cs); state = MF_STREAM_STATE_STOPPED; LeaveCriticalSection(&cs);
    StopThread();
    if (g_shm) ShmSetOpen(0, w, h);
    EnterCriticalSection(&cs);
    IMFMediaEventQueue *q = queue; queue = NULL;
    IMFStreamDescriptor *d = desc; desc = NULL;
    IMFMediaSource *s = source; source = NULL;
    IMFAttributes *a = attrs; attrs = NULL;
    LeaveCriticalSection(&cs);
    if (q) { q->Shutdown(); q->Release(); }
    if (d) d->Release();
    if (s) s->Release();
    if (a) a->Release();
}

// Поток подачи: на каждый запрос RequestSample выдаёт ровно один кадр, не чаще fps раз в секунду (30 или 60).
void MediaStream::Run()
{
    const LONGLONG dur = 10000000 / fps;         // период кадра в 100 нс (30 или 60 fps по выбранному типу)
    HANDLE tm = CreateWaitableTimerExW(NULL, NULL, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    if (!tm) tm = CreateWaitableTimerW(NULL, FALSE, NULL);
    LONGLONG next = MFGetSystemTime();
    UINT64 n = 0; long lastSeq = -1;
    for (;;)
    {
        HANDLE hw[2] = { hStop, hTok };
        if (WaitForMultipleObjects(2, hw, FALSE, INFINITE) == WAIT_OBJECT_0) break;
        // дождаться момента кадра. Кадры DKeys идут - ждём нового (seq), опрос 1 мс; не пришёл за 2 периода - повтор прежнего.
        // Иначе (нет сигнала) - свои 30 тактов. Так кадр не ждёт в среднем полпериода своего такта.
        LONGLONG now = MFGetSystemTime();
        if (ShmLive())
        {
            bool stop = false;
            while (g_shm->seq == lastSeq && MFGetSystemTime() - now < 2 * dur)
            {
                LARGE_INTEGER due; due.QuadPart = -10000;
                SetWaitableTimer(tm, &due, 0, NULL, NULL, FALSE);
                HANDLE h2[2] = { hStop, tm };
                if (WaitForMultipleObjects(2, h2, FALSE, INFINITE) == WAIT_OBJECT_0) { stop = true; break; }
            }
            if (stop) break;
            next = MFGetSystemTime() + dur;
        }
        else if (now + 20000 < next)
        {
            LARGE_INTEGER due; due.QuadPart = -(next - now);
            SetWaitableTimer(tm, &due, 0, NULL, NULL, FALSE);
            HANDLE h2[2] = { hStop, tm };
            if (WaitForMultipleObjects(2, h2, FALSE, INFINITE) == WAIT_OBJECT_0) break;
        }
        else if (now > next + 4 * dur) next = now;   // отстали - не догонять пачкой

        IUnknown *token = NULL; bool have = false;
        EnterCriticalSection(&cs);
        if (tokN > 0)
        {
            token = tok[0]; have = true;
            for (int i = 1; i < tokN; i++) tok[i - 1] = tok[i];
            tokN--;
            if (!tokN) ResetEvent(hTok);
        }
        else ResetEvent(hTok);
        IMFMediaEventQueue *q = queue; if (q) q->AddRef();
        LeaveCriticalSection(&cs);
        if (!have || !q) { if (token) token->Release(); if (q) q->Release(); continue; }

        DWORD sz = (DWORD)((size_t)w * h * 3 / 2);
        IMFMediaBuffer *mb = NULL; IMFSample *sm = NULL;
        if (SUCCEEDED(MFCreateMemoryBuffer(sz, &mb)) && SUCCEEDED(MFCreateSample(&sm)))
        {
            BYTE *p = NULL; DWORD mx, cur;
            if (SUCCEEDED(mb->Lock(&p, &mx, &cur)))
            {
                LONGLONG ts = 0;
                unsigned long long fq = 0;
                GetFrame(&gen, n, p, &ts, &fq);
                lastSeq = g_shm ? g_shm->seq : -1;
                AgeStat(fq);
                mb->Unlock();
                mb->SetCurrentLength(sz);
                sm->AddBuffer(mb);
                sm->SetSampleTime(ts);
                sm->SetSampleDuration(dur);
                if (token) sm->SetUnknown(MFSampleExtension_Token, token);
                q->QueueEventParamUnk(MEMediaSample, GUID_NULL, S_OK, sm);
                n++; next += dur;
            }
        }
        if (sm) sm->Release();
        if (mb) mb->Release();
        if (token) token->Release();
        q->Release();
    }
    if (tm) CloseHandle(tm);
}

// ================================================================ MediaSource
struct MediaSource : IMFMediaSourceEx, IMFGetService, IKsControl, IMFSampleAllocatorControl
{
    LONG ref;
    CRITICAL_SECTION cs;
    IMFMediaEventQueue *queue;
    IMFAttributes *attrs;
    IMFPresentationDescriptor *pd;
    MediaStream *stream;
    bool started;

    MediaSource() : ref(1), queue(NULL), attrs(NULL), pd(NULL), stream(NULL), started(false)
    {
        InitializeCriticalSection(&cs);
        InterlockedIncrement(&g_locks);
    }
    ~MediaSource() { DeleteCriticalSection(&cs); InterlockedDecrement(&g_locks); }

    STDMETHODIMP QueryInterface(REFIID riid, void **ppv) override
    {
        if (!ppv) return E_POINTER;
        *ppv = NULL;
        if (riid == IID_IUnknown || riid == __uuidof(IMFMediaEventGenerator) || riid == __uuidof(IMFMediaSource) || riid == __uuidof(IMFMediaSourceEx))
            *ppv = static_cast<IMFMediaSourceEx *>(this);
        else if (riid == __uuidof(IMFGetService)) *ppv = static_cast<IMFGetService *>(this);
        else if (riid == __uuidof(IKsControl)) *ppv = static_cast<IKsControl *>(this);
        else if (riid == __uuidof(IMFSampleAllocatorControl)) *ppv = static_cast<IMFSampleAllocatorControl *>(this);
        else if (riid == __uuidof(IMFAttributes) && attrs) { attrs->AddRef(); *ppv = attrs; return S_OK; }
        else { Log(L"MediaSource QI: нет интерфейса %08X", riid.Data1); return E_NOINTERFACE; }
        AddRef();
        return S_OK;
    }
    STDMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&ref); }
    STDMETHODIMP_(ULONG) Release() override { LONG r = InterlockedDecrement(&ref); if (!r) delete this; return r; }

    HRESULT Init(IMFAttributes *from);
    IMFMediaEventQueue *Q() { EnterCriticalSection(&cs); IMFMediaEventQueue *q = queue; if (q) q->AddRef(); LeaveCriticalSection(&cs); return q; }

    // IMFMediaEventGenerator
    STDMETHODIMP GetEvent(DWORD fl, IMFMediaEvent **e) override { IMFMediaEventQueue *q = Q(); if (!q) return MF_E_SHUTDOWN; HRESULT hr = q->GetEvent(fl, e); q->Release(); return hr; }
    STDMETHODIMP BeginGetEvent(IMFAsyncCallback *cb, IUnknown *st) override { IMFMediaEventQueue *q = Q(); if (!q) return MF_E_SHUTDOWN; HRESULT hr = q->BeginGetEvent(cb, st); q->Release(); return hr; }
    STDMETHODIMP EndGetEvent(IMFAsyncResult *r, IMFMediaEvent **e) override { IMFMediaEventQueue *q = Q(); if (!q) return MF_E_SHUTDOWN; HRESULT hr = q->EndGetEvent(r, e); q->Release(); return hr; }
    STDMETHODIMP QueueEvent(MediaEventType t, REFGUID ext, HRESULT st, const PROPVARIANT *v) override { IMFMediaEventQueue *q = Q(); if (!q) return MF_E_SHUTDOWN; HRESULT hr = q->QueueEventParamVar(t, ext, st, v); q->Release(); return hr; }

    // IMFMediaSource
    STDMETHODIMP CreatePresentationDescriptor(IMFPresentationDescriptor **pp) override
    {
        if (!pp) return E_POINTER; *pp = NULL;
        EnterCriticalSection(&cs);
        HRESULT hr = pd ? pd->Clone(pp) : MF_E_SHUTDOWN;
        LeaveCriticalSection(&cs);
        return hr;
    }
    STDMETHODIMP GetCharacteristics(DWORD *c) override { if (!c) return E_POINTER; *c = MFMEDIASOURCE_IS_LIVE; return S_OK; }
    STDMETHODIMP Pause() override { return MF_E_INVALID_STATE_TRANSITION; }
    STDMETHODIMP Shutdown() override
    {
        Log(L"MediaSource::Shutdown");
        EnterCriticalSection(&cs);
        IMFMediaEventQueue *q = queue; queue = NULL;
        IMFPresentationDescriptor *p = pd; pd = NULL;
        MediaStream *s = stream; stream = NULL;
        IMFAttributes *a = attrs; attrs = NULL;
        LeaveCriticalSection(&cs);
        if (!q) return MF_E_SHUTDOWN;
        q->Shutdown(); q->Release();
        if (s) { s->Shutdown(); s->Release(); }
        if (p) p->Release();
        if (a) a->Release();
        return S_OK;
    }
    STDMETHODIMP Start(IMFPresentationDescriptor *ppd, const GUID *tf, const PROPVARIANT *pos) override
    {
        if (!ppd || !pos) return E_POINTER;
        if (tf && *tf != GUID_NULL) return E_INVALIDARG;
        EnterCriticalSection(&cs);
        HRESULT hr = S_OK;
        if (!queue || !pd || !stream) hr = MF_E_SHUTDOWN;
        else
        {
            DWORD cnt = 0; ppd->GetStreamDescriptorCount(&cnt);
            if (cnt != 1) hr = E_INVALIDARG;
            else
            {
                BOOL sel = FALSE; IMFStreamDescriptor *sd = NULL;
                hr = ppd->GetStreamDescriptorByIndex(0, &sel, &sd);
                if (SUCCEEDED(hr))
                {
                    Log(L"MediaSource::Start selected=%d", sel);
                    if (sel)
                    {
                        pd->SelectStream(0);
                        IMFMediaTypeHandler *mh = NULL; IMFMediaType *type = NULL;
                        if (SUCCEEDED(sd->GetMediaTypeHandler(&mh))) { mh->GetCurrentMediaType(&type); mh->Release(); }
                        // выбранный клиентом тип записать в наш дескриптор, чтобы Start/SetStreamState взяли тот же
                        IStreamDescriptorSet(type);
                        queue->QueueEventParamUnk(started ? MEUpdatedStream : MENewStream, GUID_NULL, S_OK, static_cast<IMFMediaStream *>(stream));
                        hr = stream->Start(type);
                        started = true;
                        if (type) type->Release();
                    }
                    else { pd->DeselectStream(0); stream->Stop(); }
                    sd->Release();
                }
                if (SUCCEEDED(hr))
                {
                    PROPVARIANT t; PropVariantInit(&t); t.vt = VT_I8; t.hVal.QuadPart = MFGetSystemTime();
                    queue->QueueEventParamVar(MESourceStarted, GUID_NULL, S_OK, &t);
                }
            }
        }
        LeaveCriticalSection(&cs);
        Log(L"MediaSource::Start -> 0x%08X", hr);
        return hr;
    }
    void IStreamDescriptorSet(IMFMediaType *type)
    {
        if (!type || !stream || !stream->desc) return;
        IMFMediaTypeHandler *mh = NULL;
        if (SUCCEEDED(stream->desc->GetMediaTypeHandler(&mh))) { mh->SetCurrentMediaType(type); mh->Release(); }
    }
    STDMETHODIMP Stop() override
    {
        EnterCriticalSection(&cs);
        HRESULT hr = S_OK;
        if (!queue || !stream) hr = MF_E_SHUTDOWN;
        else
        {
            stream->Stop();
            if (pd) pd->DeselectStream(0);
            PROPVARIANT t; PropVariantInit(&t); t.vt = VT_I8; t.hVal.QuadPart = MFGetSystemTime();
            queue->QueueEventParamVar(MESourceStopped, GUID_NULL, S_OK, &t);
        }
        LeaveCriticalSection(&cs);
        return hr;
    }

    // IMFMediaSourceEx
    STDMETHODIMP GetSourceAttributes(IMFAttributes **pp) override
    {
        if (!pp) return E_POINTER; *pp = NULL;
        EnterCriticalSection(&cs); IMFAttributes *a = attrs; if (a) a->AddRef(); LeaveCriticalSection(&cs);
        if (!a) return MF_E_SHUTDOWN; *pp = a; return S_OK;
    }
    STDMETHODIMP GetStreamAttributes(DWORD id, IMFAttributes **pp) override
    {
        if (!pp) return E_POINTER; *pp = NULL;
        EnterCriticalSection(&cs);
        HRESULT hr = (stream && stream->attrs && id == 0) ? S_OK : E_FAIL;
        if (SUCCEEDED(hr)) { *pp = stream->attrs; (*pp)->AddRef(); }
        LeaveCriticalSection(&cs);
        return hr;
    }
    STDMETHODIMP SetD3DManager(IUnknown *) override { return S_OK; }   // кадры в системной памяти

    // IMFGetService
    STDMETHODIMP GetService(REFGUID, REFIID, LPVOID *ppv) override { if (ppv) *ppv = NULL; return MF_E_UNSUPPORTED_SERVICE; }

    // IMFSampleAllocatorControl: свои сэмплы, аллокатор Frame Server не нужен
    STDMETHODIMP SetDefaultAllocator(DWORD, IUnknown *) override { return S_OK; }
    STDMETHODIMP GetAllocatorUsage(DWORD id, DWORD *in, MFSampleAllocatorUsage *u) override
    {
        if (!in || !u) return E_POINTER; *in = id; *u = MFSampleAllocatorUsage_DoesNotAllocate; return S_OK;
    }

    // IKsControl: свойств не поддерживаем
    STDMETHODIMP KsProperty(PKSPROPERTY, ULONG, LPVOID, ULONG, ULONG *br) override { if (br) *br = 0; return HRESULT_FROM_WIN32(ERROR_SET_NOT_FOUND); }
    STDMETHODIMP KsMethod(PKSMETHOD, ULONG, LPVOID, ULONG, ULONG *br) override { if (br) *br = 0; return HRESULT_FROM_WIN32(ERROR_SET_NOT_FOUND); }
    STDMETHODIMP KsEvent(PKSEVENT, ULONG, LPVOID, ULONG, ULONG *br) override { if (br) *br = 0; return HRESULT_FROM_WIN32(ERROR_SET_NOT_FOUND); }
};

HRESULT MediaSource::Init(IMFAttributes *from)
{
    ShmEnsure();
    HRESULT hr = MFCreateAttributes(&attrs, 8);
    if (FAILED(hr)) return hr;
    if (from) from->CopyAllItems(attrs);

    // профили сенсора (как у настоящей камеры: 30 fps и высокая частота)
    IMFSensorProfileCollection *col = NULL;
    if (SUCCEEDED(MFCreateSensorProfileCollection(&col)))
    {
        IMFSensorProfile *pr = NULL;
        if (SUCCEEDED(MFCreateSensorProfile(DK_KSCAMERAPROFILE_Legacy, 0, NULL, &pr)))
        { pr->AddProfileFilter(0, L"((RES==;FRT<=60,1;SUT==))"); col->AddProfile(pr); pr->Release(); }
        attrs->SetUnknown(MF_DEVICEMFT_SENSORPROFILE_COLLECTION, col);
        col->Release();
    }

    stream = new MediaStream();
    if (!stream) return E_OUTOFMEMORY;
    hr = stream->Init(static_cast<IMFMediaSourceEx *>(this), 0);
    if (FAILED(hr)) return hr;
    IStreamDescriptorSet(NULL);
    IMFStreamDescriptor *sds[1] = { stream->desc };
    hr = MFCreatePresentationDescriptor(1, sds, &pd);
    if (FAILED(hr)) return hr;
    return MFCreateEventQueue(&queue);
}

// ================================================================ Activator (объект по CLSID)
struct Activator : IMFActivate
{
    LONG ref;
    IMFAttributes *a;
    Activator() : ref(1), a(NULL) { InterlockedIncrement(&g_locks); }
    ~Activator() { if (a) a->Release(); InterlockedDecrement(&g_locks); }
    HRESULT Init()
    {
        HRESULT hr = MFCreateAttributes(&a, 8);
        if (FAILED(hr)) return hr;
        a->SetUINT32(MF_VIRTUALCAMERA_PROVIDE_ASSOCIATED_CAMERA_SOURCES, 1);
        a->SetGUID(MFT_TRANSFORM_CLSID_Attribute, CLSID_DKeysVCam);
        return S_OK;
    }
    STDMETHODIMP QueryInterface(REFIID riid, void **ppv) override
    {
        if (!ppv) return E_POINTER;
        if (riid == IID_IUnknown || riid == __uuidof(IMFActivate) || riid == __uuidof(IMFAttributes)) { *ppv = static_cast<IMFActivate *>(this); AddRef(); return S_OK; }
        *ppv = NULL; return E_NOINTERFACE;
    }
    STDMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&ref); }
    STDMETHODIMP_(ULONG) Release() override { LONG r = InterlockedDecrement(&ref); if (!r) delete this; return r; }

    // IMFActivate
    STDMETHODIMP ActivateObject(REFIID riid, void **ppv) override
    {
        if (!ppv) return E_POINTER; *ppv = NULL;
        MediaSource *s = new MediaSource();
        if (!s) return E_OUTOFMEMORY;
        HRESULT hr = s->Init(a);
        if (SUCCEEDED(hr)) hr = s->QueryInterface(riid, ppv);
        Log(L"Activator::ActivateObject iid %08X -> 0x%08X", riid.Data1, hr);
        s->Release();
        return hr;
    }
    STDMETHODIMP ShutdownObject() override { return S_OK; }
    STDMETHODIMP DetachObject() override { return S_OK; }

    // IMFAttributes: всё в a
    STDMETHODIMP GetItem(REFGUID k, PROPVARIANT *v) override { return a->GetItem(k, v); }
    STDMETHODIMP GetItemType(REFGUID k, MF_ATTRIBUTE_TYPE *t) override { return a->GetItemType(k, t); }
    STDMETHODIMP CompareItem(REFGUID k, REFPROPVARIANT v, BOOL *r) override { return a->CompareItem(k, v, r); }
    STDMETHODIMP Compare(IMFAttributes *o, MF_ATTRIBUTES_MATCH_TYPE t, BOOL *r) override { return a->Compare(o, t, r); }
    STDMETHODIMP GetUINT32(REFGUID k, UINT32 *v) override { return a->GetUINT32(k, v); }
    STDMETHODIMP GetUINT64(REFGUID k, UINT64 *v) override { return a->GetUINT64(k, v); }
    STDMETHODIMP GetDouble(REFGUID k, double *v) override { return a->GetDouble(k, v); }
    STDMETHODIMP GetGUID(REFGUID k, GUID *v) override { return a->GetGUID(k, v); }
    STDMETHODIMP GetStringLength(REFGUID k, UINT32 *l) override { return a->GetStringLength(k, l); }
    STDMETHODIMP GetString(REFGUID k, LPWSTR b, UINT32 n, UINT32 *l) override { return a->GetString(k, b, n, l); }
    STDMETHODIMP GetAllocatedString(REFGUID k, LPWSTR *b, UINT32 *l) override { return a->GetAllocatedString(k, b, l); }
    STDMETHODIMP GetBlobSize(REFGUID k, UINT32 *l) override { return a->GetBlobSize(k, l); }
    STDMETHODIMP GetBlob(REFGUID k, UINT8 *b, UINT32 n, UINT32 *l) override { return a->GetBlob(k, b, n, l); }
    STDMETHODIMP GetAllocatedBlob(REFGUID k, UINT8 **b, UINT32 *l) override { return a->GetAllocatedBlob(k, b, l); }
    STDMETHODIMP GetUnknown(REFGUID k, REFIID r, LPVOID *p) override { return a->GetUnknown(k, r, p); }
    STDMETHODIMP SetItem(REFGUID k, REFPROPVARIANT v) override { return a->SetItem(k, v); }
    STDMETHODIMP DeleteItem(REFGUID k) override { return a->DeleteItem(k); }
    STDMETHODIMP DeleteAllItems() override { return a->DeleteAllItems(); }
    STDMETHODIMP SetUINT32(REFGUID k, UINT32 v) override { return a->SetUINT32(k, v); }
    STDMETHODIMP SetUINT64(REFGUID k, UINT64 v) override { return a->SetUINT64(k, v); }
    STDMETHODIMP SetDouble(REFGUID k, double v) override { return a->SetDouble(k, v); }
    STDMETHODIMP SetGUID(REFGUID k, REFGUID v) override { return a->SetGUID(k, v); }
    STDMETHODIMP SetString(REFGUID k, LPCWSTR v) override { return a->SetString(k, v); }
    STDMETHODIMP SetBlob(REFGUID k, const UINT8 *b, UINT32 n) override { return a->SetBlob(k, b, n); }
    STDMETHODIMP SetUnknown(REFGUID k, IUnknown *u) override { return a->SetUnknown(k, u); }
    STDMETHODIMP LockStore() override { return a->LockStore(); }
    STDMETHODIMP UnlockStore() override { return a->UnlockStore(); }
    STDMETHODIMP GetCount(UINT32 *c) override { return a->GetCount(c); }
    STDMETHODIMP GetItemByIndex(UINT32 i, GUID *k, PROPVARIANT *v) override { return a->GetItemByIndex(i, k, v); }
    STDMETHODIMP CopyAllItems(IMFAttributes *d) override { return a->CopyAllItems(d); }
};

// ================================================================ COM-сервер
struct Factory : IClassFactory
{
    STDMETHODIMP QueryInterface(REFIID riid, void **ppv) override
    {
        if (!ppv) return E_POINTER;
        if (riid == IID_IUnknown || riid == IID_IClassFactory) { *ppv = static_cast<IClassFactory *>(this); return S_OK; }
        *ppv = NULL; return E_NOINTERFACE;
    }
    STDMETHODIMP_(ULONG) AddRef() override { return 2; }     // статический объект
    STDMETHODIMP_(ULONG) Release() override { return 1; }
    STDMETHODIMP CreateInstance(IUnknown *outer, REFIID riid, void **ppv) override
    {
        if (!ppv) return E_POINTER; *ppv = NULL;
        if (outer) return CLASS_E_NOAGGREGATION;
        Activator *a = new Activator();
        if (!a) return E_OUTOFMEMORY;
        HRESULT hr = a->Init();
        if (SUCCEEDED(hr)) hr = a->QueryInterface(riid, ppv);
        a->Release();
        return hr;
    }
    STDMETHODIMP LockServer(BOOL l) override { if (l) InterlockedIncrement(&g_locks); else InterlockedDecrement(&g_locks); return S_OK; }
};
static Factory g_factory;

extern "C" BOOL WINAPI DllMain(HMODULE h, DWORD reason, void *)
{
    if (reason == DLL_PROCESS_ATTACH) { g_hMod = h; DisableThreadLibraryCalls(h); }
    return TRUE;
}

STDAPI DllGetClassObject(REFCLSID rclsid, REFIID riid, LPVOID *ppv)
{
    if (!ppv) return E_POINTER;
    *ppv = NULL;
    if (rclsid != CLSID_DKeysVCam) return CLASS_E_CLASSNOTAVAILABLE;
    return g_factory.QueryInterface(riid, ppv);
}

STDAPI DllCanUnloadNow() { return g_locks ? S_FALSE : S_OK; }

// Frame Server читает регистрацию из HKLM, поэтому нужны права администратора.
STDAPI DllRegisterServer()
{
    wchar_t path[MAX_PATH];
    if (!GetModuleFileNameW(g_hMod, path, MAX_PATH)) return HRESULT_FROM_WIN32(GetLastError());
    wchar_t key[128];
    lstrcpyW(key, L"Software\\Classes\\CLSID\\"); lstrcatW(key, kClsidStr); lstrcatW(key, L"\\InprocServer32");
    HKEY k;
    LONG r = RegCreateKeyExW(HKEY_LOCAL_MACHINE, key, 0, NULL, 0, KEY_WRITE, NULL, &k, NULL);
    if (r) return HRESULT_FROM_WIN32(r);
    RegSetValueExW(k, NULL, 0, REG_SZ, (BYTE *)path, (lstrlenW(path) + 1) * 2);
    RegSetValueExW(k, L"ThreadingModel", 0, REG_SZ, (BYTE *)L"Both", 10);
    RegCloseKey(k);
    return S_OK;
}

STDAPI DllUnregisterServer()
{
    wchar_t key[128];
    lstrcpyW(key, L"Software\\Classes\\CLSID\\"); lstrcatW(key, kClsidStr);
    LONG r = RegDeleteTreeW(HKEY_LOCAL_MACHINE, key);
    return (r == 0 || r == ERROR_FILE_NOT_FOUND) ? S_OK : HRESULT_FROM_WIN32(r);
}
