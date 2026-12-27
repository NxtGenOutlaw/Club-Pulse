// Club Pulse: in a club the controller vibrates to the beat of the music. GTA VI build 1.0.2.1, story mode.
// Needs ViceHook. Kerosene is optional: it adds the page.
#include <windows.h>
#include <atomic>
#include <cstdio>
#include "natives.h"
#include "kerosene_addon.h"
#include "beat.h"
#include "clubs.h"
#include "listen.h"
#include "pads.h"

#define MOD_ID "nxtgenoutlaw.clubpulse"
#define MOD_NAME "Club Pulse"
#define MOD_VERSION "1.0.0"

namespace {
HMODULE g_module;
const KeroseneApiV1* volatile g_kerosene;
KeroItem g_switch;
bool run();
std::atomic<bool> g_on{true}, g_stop{false};
std::atomic<int> g_strength{100}, g_early{0}, g_picking{0};
std::atomic<int> g_club{-1};   // the club the player is in, -1: none
std::atomic<bool> g_buzz{false}, g_nopad{false};  // the test button; it found no controller
std::atomic<int> g_beats{0}, g_tempo{0}, g_bass{0}, g_state{0};  // 0 off, 1 starting, 2 listening, 3 failed
HANDLE g_thread;

template <class... A> void logf(const char* how, A... a) {
    char text[300], line[330];
    snprintf(text, sizeof text, how, a...);
    snprintf(line, sizeof line, "[ClubPulse] %s", text);
    logLine(line);
}

// ---------- Listening, on a thread of its own, and only in a club ----------
bool run() { return g_on && g_club >= 0 && !g_stop; }
void buzz() {
    pads::find();
    logf("test buzz: %s", pads::found());
    if (const KeroseneApiV1* k = g_kerosene; k && pads::g_slot < 0 && pads::g_ps5 == INVALID_HANDLE_VALUE) g_nopad = true;
    pads::shake(g_strength / 100.f);
    Sleep(500);
    pads::letGo();
}
void listenOnce() {
    static constexpr float PICK[3] = {0.88f, 1.f, 1.4f};
    hearing_::Ear ear;
    g_state = 1;
    const HRESULT hr = ear.open();
    if (FAILED(hr)) {
        logf("can't hear the game: %s, %08lX", ear.step, static_cast<unsigned long>(hr));
        g_state = 3;
        for (int i = 0; i < 50 && run(); i++) Sleep(100);
        return;
    }
    pads::find();
    logf("listening to the game's sound, controller: %s", pads::found());
    g_state = 2;
    Beat beat;
    float sent = 0, was = 0;
    int since = 0;
    while (run()) {
        if (g_buzz.exchange(false)) buzz();
        beat.sensitivity = PICK[g_picking];
        beat.early = g_early / 5;
        const HRESULT heard = ear.hear([&](float x) {
            if (!beat.feed(x)) return;
            since++;
            const float force = beat.force * g_strength / 100.f;
            const bool hit = beat.force > was + 0.2f;
            was = beat.force;
            if (hit || (force == 0 && sent > 0) || (since >= 4 && std::fabs(force - sent) > 0.05f)) { pads::shake(force); sent = force; since = 0; }  // not more than Bluetooth can carry
        });
        g_beats = beat.beats; g_tempo = beat.tempo(); g_bass = static_cast<int>(std::min(1.f, beat.bass) * 1000);
        if (FAILED(heard)) { logf("the sound stopped: %08lX", static_cast<unsigned long>(heard)); Sleep(500); break; }
    }
    pads::letGo();
    g_state = 0; g_tempo = 0; g_bass = 0;
}
DWORD WINAPI listener(void*) {
    const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    while (!g_stop) { if (g_buzz.exchange(false)) buzz(); if (run()) listenOnce(); else { g_state = 0; Sleep(50); } }
    if (SUCCEEDED(com)) CoUninitialize();
    return 0;
}

// ---------- In the game's script ----------
void tick() {
    static ULONGLONG looked, told;
    const ULONGLONG now = GetTickCount64();
    if (g_nopad.exchange(false)) if (const KeroseneApiV1* k = g_kerosene) k->notify(k->context, "Club Pulse: no Xbox controller, and no PS5 controller by USB");
    if (now - looked < 200) return;
    looked = now;
    int club = -1, inside = 0;
    if (g_on) {
        const Ped me = PLAYER::PLAYER_PED_ID();
        if (me.valid() && !PED::IS_PED_IN_ANY_VEHICLE(me, FALSE, FALSE, FALSE)) {
            inside = INTERIOR::GET_INTERIOR_FROM_ENTITY(me);
            const Vector3 at = ENTITY::GET_ENTITY_COORDS(me, FALSE);
            club = clubAt(inside, at.x, at.y, at.z);
        }
    }
    if (club != g_club) {
        if (club >= 0) logf("in %s, interior %d", CLUBS[club].name, inside); else logf("out of the club, %d beats", g_beats.load());
        g_club = club; told = now;
    }
    if (club >= 0 && now - told > 60000) {
        told = now;
        logf("beats %d, tempo %d, bass %d, strength %d, early %d, picking %d", g_beats.load(), g_tempo.load(), g_bass.load(), g_strength.load(), g_early.load(), g_picking.load());
    }
}
bool knownBuild() {
    size_t size = 0;
    const uint8_t* const image = static_cast<const uint8_t*>(getGameImage(&size));
    if (!image || size < 0x100) return false;
    const uint32_t header = *reinterpret_cast<const uint32_t*>(image + 0x3C);
    return header < 0x1000 && header + 12 <= size && *reinterpret_cast<const uint32_t*>(image + header + 8) == 1794606036;
}
void cleanUp() {  // before the plugin is taken out: its thread first
    g_stop = true;
    if (g_thread) { WaitForSingleObject(g_thread, 8000); CloseHandle(g_thread); g_thread = nullptr; }
}
void scriptMain() {
    unloadHandlerRegister(g_module, cleanUp);
    logf("loaded, version " MOD_VERSION);
    if (!knownBuild()) {
        logf("this version of the game isn't 1.0.2.1: switched off");
        for (;;) WAIT(1000);
    }
    g_thread = CreateThread(nullptr, 0, listener, nullptr, 0, nullptr);
    for (;;) { tick(); WAIT(0); }
}

// ---------- The page in Kerosene ----------
void KEROSENE_CALL onSwitch(void*, int32_t v) { g_on = v != 0; }
void KEROSENE_CALL onStrength(void*, int32_t v) { g_strength = std::clamp(v, 10, 100); }
void KEROSENE_CALL onEarly(void*, int32_t v) { g_early = std::clamp(v, 0, 150); }
void KEROSENE_CALL onPicking(void*, int32_t v) { g_picking = std::clamp(v, 0, 2); }
void KEROSENE_CALL onBuzz(void*) { g_buzz = true; }
void KEROSENE_CALL hearing(void*, char* out, uint32_t n) {
    const int state = g_state, tempo = g_tempo, club = g_club;
    if (!g_on) snprintf(out, n, "off");
    else if (club < 0) snprintf(out, n, "not in a club");
    else if (state == 3) snprintf(out, n, "can't hear the game");
    else if (tempo) snprintf(out, n, "%s, %d BPM", CLUBS[club].name, tempo);
    else snprintf(out, n, "%s", CLUBS[club].name);
}
void KEROSENE_CALL allOff(void*, const KeroEventV1*) {
    g_on = false;
    if (const KeroseneApiV1* k = g_kerosene) k->item_set_toggle(k->context, g_switch, 0);
}
}  // namespace

KEROSENE_ADDON_MANIFEST(MOD_ID, MOD_NAME, MOD_VERSION, 3);
extern "C" {
KEROSENE_EXPORT int32_t KEROSENE_CALL kerosene_addon_info(KeroseneAddonInfoV1* out) {
    out->abi_major = KEROSENE_ADDON_ABI_MAJOR;
    out->abi_minor = 3;
    snprintf(out->id, sizeof out->id, "%s", MOD_ID);
    snprintf(out->name, sizeof out->name, "%s", MOD_NAME);
    snprintf(out->version, sizeof out->version, "%s", MOD_VERSION);
    return KEROSENE_OK;
}
KEROSENE_EXPORT int32_t KEROSENE_CALL kerosene_addon_init(const KeroseneApiV1* api) {
    if (api->abi_major != KEROSENE_ADDON_ABI_MAJOR) return KEROSENE_UNSUPPORTED_ABI;
    static const char* const PICKING[] = {"Only clear beats", "Normal", "More bass"};
    void* c = api->context;
    const KeroMenu page = api->menu_create(c, MOD_NAME);
    g_switch = api->add_toggle(c, page, "Club Pulse", "Inside a club, the controller vibrates to the beat of the music.", 1, onSwitch, nullptr);
    api->add_action(c, page, "Test buzz", "Half a second of vibration, to see that it reaches your controller: Xbox, or PS5 by USB.", onBuzz, nullptr);
    const KeroItem strength = api->add_int(c, page, "Strength", "How hard it vibrates.", 100, 10, 100, 10, "%d%%", onStrength, nullptr);
    const KeroItem early = api->add_int(c, page, "Earlier by", "If the pulse comes after the beat, as it can by Bluetooth, raise this until they match. Works when the song has a steady beat.", 0, 0, 150, 10, "%d ms", onEarly, nullptr);
    const KeroItem picking = api->add_list(c, page, "Beats", "Which beats count.", PICKING, 3, 0, onPicking, nullptr);
    for (const KeroItem i : {g_switch, strength, early, picking}) api->item_set_saved(c, i, 1);
    api->add_info(c, page, "Now", "The club you are in, and the tempo of the song.", hearing, nullptr);
    if (KEROSENE_API_HAS(api, subscribe)) api->subscribe(c, KEROSENE_EVENT_EFFECTS_OFF, allOff, nullptr);
    g_kerosene = api;
    return KEROSENE_OK;
}
KEROSENE_EXPORT void KEROSENE_CALL kerosene_addon_shutdown(void) { g_on = false; g_kerosene = nullptr; }
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) { g_module = module; scriptRegister(module, scriptMain); }
    else if (reason == DLL_PROCESS_DETACH) scriptUnregister(module);
    return TRUE;
}
