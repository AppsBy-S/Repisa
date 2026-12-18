// Mensajes entre el programa y el editor, que es otro proceso: al cerrarse devuelve toda su memoria.
// Viajan como JSON dentro de WM_COPYDATA.
#pragma once
#include "json.h"
#include <windows.h>

// Con REPISA_PRUEBA se compila una copia que puede funcionar a la vez que la normal.
#ifdef REPISA_PRUEBA
#define REPISA_NOMBRE(x) x L"Prueba"
#else
#define REPISA_NOMBRE(x) x
#endif
inline constexpr wchar_t kClaseControl[] = REPISA_NOMBRE(L"RepisaControl"), kClasePanel[] = REPISA_NOMBRE(L"RepisaPanel"), kClaseEditor[] = REPISA_NOMBRE(L"RepisaEditor");
inline constexpr ULONG_PTR kMensaje = 0x52455031;

inline bool enviar(HWND a, const json::Valor& v, DWORD espera) {
    std::string s; json::escribir(s, v);
    COPYDATASTRUCT c{kMensaje, DWORD(s.size()), s.data()}; DWORD_PTR r = 0;
    return SendMessageTimeoutW(a, WM_COPYDATA, 0, reinterpret_cast<LPARAM>(&c), SMTO_ABORTIFHUNG, espera, &r) && r == 1;
}

inline std::optional<json::Valor> recibir(LPARAM l) {
    const auto* c = reinterpret_cast<const COPYDATASTRUCT*>(l);
    if (!c || c->dwData != kMensaje || !c->lpData || c->cbData > 4 * 1024 * 1024) return std::nullopt;
    return json::Lector({static_cast<const char*>(c->lpData), c->cbData}).leer();
}

int ejecutarEditor(HINSTANCE inst, int id);
