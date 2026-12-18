// Lo que comparten el instalador (instalador\) y la desinstalación (Repisa.exe --desinstalar).
// Todo queda en la cuenta del usuario: no hacen falta permisos de administrador.
#pragma once
#include "mensajes.h"
#include <windows.h>
#include <shlobj.h>
#include <string>

inline constexpr wchar_t kNombreApp[] = REPISA_NOMBRE(L"Repisa"), kClaveApp[] = REPISA_NOMBRE(L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\Repisa"),
                         kClaveRun[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", kClaveAprobado[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\Run";

inline std::wstring carpetaConocida(const KNOWNFOLDERID& id) {
    PWSTR p = nullptr; std::wstring r; if (SUCCEEDED(SHGetKnownFolderPath(id, KF_FLAG_CREATE, nullptr, &p))) r = std::wstring(p) + L"\\";
    CoTaskMemFree(p); return r;
}
inline std::wstring carpetaInstalada() { const auto p = carpetaConocida(FOLDERID_UserProgramFiles); return p.empty() ? p : p + kNombreApp + L"\\"; }   // termina en «\»
inline std::wstring accesoDeInicio() { const auto p = carpetaConocida(FOLDERID_Programs); return p.empty() ? p : p + kNombreApp + L".lnk"; }

inline std::wstring leerClave(const wchar_t* clave, const wchar_t* valor) {
    wchar_t v[1024]; DWORD n = sizeof v; return RegGetValueW(HKEY_CURRENT_USER, clave, valor, RRF_RT_REG_SZ, nullptr, v, &n) == ERROR_SUCCESS ? v : L"";
}

// Programa de la Repisa que esté en marcha, o vacío.
inline std::wstring repisaAbierta() {
    DWORD pid = 0; GetWindowThreadProcessId(FindWindowW(kClaseControl, nullptr), &pid);
    HANDLE h = pid ? OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid) : nullptr; wchar_t r[1024]; DWORD n = 1024;
    const bool ok = h && QueryFullProcessImageNameW(h, 0, r, &n); if (h) CloseHandle(h);
    return ok ? std::wstring(r, n) : L"";
}

// Se cierra igual que con «Salir»: guarda y devuelve los iconos del escritorio.
inline bool cerrarRepisa() {
    HWND c = FindWindowW(kClaseControl, nullptr); if (!c) return true;
    DWORD pid = 0; GetWindowThreadProcessId(c, &pid); HANDLE h = OpenProcess(SYNCHRONIZE, FALSE, pid);
    PostMessageW(c, WM_CLOSE, 0, 0);
    const bool ok = h && WaitForSingleObject(h, 15000) == WAIT_OBJECT_0; if (h) CloseHandle(h);
    return ok;
}
