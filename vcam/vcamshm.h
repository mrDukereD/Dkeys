// vcamshm.h - общая память DKeys <-> dkvcam.dll (камера DKeys). Один заголовок для обеих сторон.
// Секцию Global\DKeysVCam создаёт DLL (служба Frame Server: LOCAL SERVICE, сессия 0) с DACL, дающим запись
// интерактивным пользователям; DKeys (любые права) её открывает и пишет кадры. Без CRT, только типы WinAPI.
//
// Раскладка: [VcamShm - заголовок, VCAM_HDR байт][буфер 0][буфер 1][буфер 2], буфер - NV12 (Y, затем UV; шаг = ширина кадра).
// Кадр в буфере всегда ровно camW x camH (согласованный размер камеры); DKeys сам вписывает в него картинку телефона.
// Публикация (писатель - DKeys): выбрать буфер i = (last+1)%3, gen[i]++ (нечётное: идёт запись), записать w,h,stamp и кадр,
// gen[i]++ (чётное), затем last = i. Читатель (DLL): взять last, прочитать gen, скопировать, прочитать gen ещё раз;
// не совпало или нечётное - буфер перезаписывали, кадр пропустить.
#pragma once

#define VCAM_SHM_NAME  L"Global\\DKeysVCam"
// SDDL: полный доступ SYSTEM и администраторам, LOCAL SERVICE; чтение и запись - интерактивным пользователям
#define VCAM_SHM_SDDL  L"D:(A;;GA;;;SY)(A;;GA;;;BA)(A;;GA;;;LS)(A;;GRGW;;;IU)"
#define VCAM_MAGIC     0x43564B44u          // "DKVC"
#define VCAM_VERSION   3
#define VCAM_HDR       4096
#define VCAM_MAXW      3840
#define VCAM_MAXH      2160
#define VCAM_BUFSZ     (VCAM_MAXW * VCAM_MAXH * 3 / 2)     // 12441600, кратно 8
#define VCAM_NBUF      3
#define VCAM_SHM_SIZE  (VCAM_HDR + VCAM_NBUF * VCAM_BUFSZ)
#define VCAM_STALE_MS  1000                 // кадр старше - «нет сигнала»
#define VCAM_HB_MS     2500                 // сердцебиение DLL старше - камеру считать закрытой (служба убита и т.п.)

struct VcamBuf
{
    volatile long gen;                      // нечётное - идёт запись
    unsigned int w, h;                      // размер кадра в буфере
    unsigned long long stamp;               // GetTickCount64() в момент публикации
    unsigned long long qpc;                 // QueryPerformanceCounter в момент готовности кадра (для замера возраста в DLL)
};

struct VcamShm
{
    unsigned int magic, version, hdrSize, bufSize;
    volatile long open;                     // DLL: 1 - камеру открыли (Start потока), 0 - закрыли (Stop/Shutdown)
    unsigned int camW, camH;                // DLL: согласованный размер камеры (1920x1080, 1280x720, 3840x2160, 1080x1920, 720x1280 или 2160x3840; пока 0 - 1920x1080)
    unsigned int pad0;
    volatile unsigned long long hb;         // DLL: GetTickCount64() на каждом выданном кадре (и при Start)
    volatile long last;                     // DKeys: индекс последнего опубликованного буфера
    volatile long seq;                      // DKeys: счётчик опубликованных кадров
    // замеры задержки (в 0.1 мс; обновляются раз в секунду). DKeys: приём пакета -> кадр из декодера, публикация; DLL: возраст кадра при выдаче Frame Server
    volatile unsigned int decAvg10, decMax10, pubAvg10;     // DKeys
    volatile unsigned int ageAvg10, ageMax10, ageDup;       // DLL: средний/максимальный возраст кадра при выдаче; ageDup - сколько выдач из последних ~30 были повтором прежнего кадра
    VcamBuf b[VCAM_NBUF];
};
