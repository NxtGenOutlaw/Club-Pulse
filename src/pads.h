#pragma once
// Vibration straight to the controller: Xbox by Windows' XInput, PS5 (DualSense, by USB) with its own message.
// Only ever used from the listening thread, so a slow controller can't hold up the game.
#include <windows.h>
#include <cfgmgr32.h>
#include <hidsdi.h>
#include <xinput.h>
#include <algorithm>
#include <cstdint>
#include <cwctype>
#include <string>
#include <vector>
namespace pads {
// ---------- PS5 ----------
constexpr size_t REPORT = 48;
// Says "only the motors": lights, triggers and sound stay as the game's layer set them. NEWER: firmware from 2.24 on.
inline void message(uint8_t* r, float force, bool newer) {
    memset(r, 0, REPORT);
    r[0] = 0x02;
    r[1] = newer ? 0x02 : 0x03;
    r[3] = static_cast<uint8_t>(force * 0.6f * 255);  // the small quick motor
    r[4] = static_cast<uint8_t>(force * 255);         // the big slow one
    if (newer) r[39] = 0x04;
}
inline bool isPs5(std::wstring path) {
    for (wchar_t& c : path) c = static_cast<wchar_t>(std::towlower(c));
    return path.find(L"vid_054c&pid_0ce6") != path.npos || path.find(L"vid_054c&pid_0df2") != path.npos;  // DualSense, DualSense Edge
}
inline HANDLE g_ps5 = INVALID_HANDLE_VALUE, g_done;
inline bool g_newer;
inline void findPs5() {
    if (g_ps5 != INVALID_HANDLE_VALUE) return;
    GUID hid; HidD_GetHidGuid(&hid);
    ULONG n = 0;
    if (CM_Get_Device_Interface_List_SizeW(&n, &hid, nullptr, CM_GET_DEVICE_INTERFACE_LIST_PRESENT) != CR_SUCCESS || n < 2) return;
    std::vector<wchar_t> all(n);
    if (CM_Get_Device_Interface_ListW(&hid, nullptr, all.data(), n, CM_GET_DEVICE_INTERFACE_LIST_PRESENT) != CR_SUCCESS) return;
    for (const wchar_t* p = all.data(); *p; p += wcslen(p) + 1) {
        if (!isPs5(p)) continue;  // no other device is ever opened
        const HANDLE h = CreateFileW(p, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
        if (h == INVALID_HANDLE_VALUE) continue;
        uint8_t about[64] = {0x20};
        g_newer = !HidD_GetFeature(h, about, sizeof about) || (about[44] | about[45] << 8) >= 0x0224;
        g_ps5 = h;
        return;
    }
}
inline void dropPs5() { if (g_ps5 != INVALID_HANDLE_VALUE) CloseHandle(g_ps5); g_ps5 = INVALID_HANDLE_VALUE; }
inline bool send(const uint8_t* r) {
    if (!g_done) g_done = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    OVERLAPPED o = {}; o.hEvent = g_done;
    DWORD n = 0;
    if (WriteFile(g_ps5, r, REPORT, nullptr, &o)) return true;
    if (GetLastError() != ERROR_IO_PENDING) return false;
    if (WaitForSingleObject(g_done, 50) != WAIT_OBJECT_0) CancelIoEx(g_ps5, &o);
    return GetOverlappedResult(g_ps5, &o, &n, TRUE) != FALSE;
}
// ---------- Xbox ----------
using Set = DWORD(WINAPI*)(DWORD, XINPUT_VIBRATION*);
using Get = DWORD(WINAPI*)(DWORD, XINPUT_STATE*);
inline Set g_set; inline Get g_get;
inline int g_slot = -1;
inline void findXbox() {
    if (!g_set) {
        const HMODULE x = LoadLibraryW(L"xinput1_4.dll");
        if (!x) return;
        g_get = reinterpret_cast<Get>(reinterpret_cast<void*>(GetProcAddress(x, "XInputGetState")));
        g_set = reinterpret_cast<Set>(reinterpret_cast<void*>(GetProcAddress(x, "XInputSetState")));
    }
    XINPUT_STATE s;
    for (DWORD i = 0; i < 4 && g_slot < 0 && g_get && g_set; i++) if (g_get(i, &s) == ERROR_SUCCESS) g_slot = static_cast<int>(i);
}
// ---------- Both ----------
inline ULONGLONG g_looked;
inline bool g_moving;
inline void find() { findXbox(); findPs5(); g_looked = GetTickCount64(); }  // slow when none is there: seldom
inline const char* found() {
    const bool x = g_slot >= 0, p = g_ps5 != INVALID_HANDLE_VALUE;
    return x && p ? "Xbox and PS5" : x ? "Xbox" : p ? "PS5" : "none";
}
inline void shake(float force) {  // 0 to 1
    force = std::clamp(force, 0.f, 1.f);
    if (force > 0 && g_slot < 0 && g_ps5 == INVALID_HANDLE_VALUE && GetTickCount64() - g_looked > 5000) find();
    if (force == 0 && !g_moving) return;
    g_moving = force > 0;
    if (g_slot >= 0) {
        XINPUT_VIBRATION v = {static_cast<WORD>(force * 65535), static_cast<WORD>(force * 0.6f * 65535)};
        if (g_set(static_cast<DWORD>(g_slot), &v) != ERROR_SUCCESS) g_slot = -1;
    }
    if (g_ps5 != INVALID_HANDLE_VALUE) {
        uint8_t r[REPORT];
        message(r, force, g_newer);
        if (!send(r)) dropPs5();
    }
}
inline void letGo() {  // still, and the PS5 pad's own effects back to the game
    shake(0);
    if (g_ps5 != INVALID_HANDLE_VALUE) { const uint8_t r[REPORT] = {0x02}; send(r); }
    dropPs5();
}
}  // namespace pads
