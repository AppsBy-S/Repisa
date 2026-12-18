#include "config.h"
#include "escritorio.h"
#include "iconos.h"
#include "instalacion.h"
#include <commctrl.h>
#include <shlwapi.h>

static void borrar(const std::wstring& carpeta, std::initializer_list<const wchar_t*> tipos) {   // solo lo que crea Repisa
    for (auto t : tipos) {
        WIN32_FIND_DATAW d; HANDLE h = FindFirstFileW((carpeta + t).c_str(), &d); if (h == INVALID_HANDLE_VALUE) continue;
        do if (!(d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) DeleteFileW((carpeta + d.cFileName).c_str()); while (FindNextFileW(h, &d));
        FindClose(h);
    }
}

int desinstalar() {
    const std::wstring base = carpetaPrograma(), aqui = leerClave(kClaveApp, L"InstallLocation");
    auto decir = [](const wchar_t* t, UINT tipo) { MessageBoxW(nullptr, t, L"Repisa", tipo | MB_SETFOREGROUND); };
    if (aqui.empty() || _wcsicmp((aqui + L"\\").c_str(), base.c_str())) { decir(L"Esta copia de Repisa no está instalada. Para quitarla, elige «Salir» en su menú y borra su carpeta.", MB_ICONINFORMATION); return 1; }

    TASKDIALOGCONFIG c{sizeof c}; const TASKDIALOG_BUTTON b[] = {{IDOK, L"Desinstalar"}}; int boton = 0; BOOL todo = FALSE;
    c.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION; c.pszWindowTitle = L"Desinstalar Repisa"; c.pszMainIcon = MAKEINTRESOURCEW(1); c.hInstance = GetModuleHandleW(nullptr);
    c.pszMainInstruction = L"¿Desinstalar Repisa?"; c.pszContent = L"Los iconos del escritorio vuelven a verse. Tus programas y archivos no se tocan.";
    c.pButtons = b; c.cButtons = 1; c.dwCommonButtons = TDCBF_CANCEL_BUTTON; c.pszVerificationText = L"Borrar también mis paneles, estilos y copias de seguridad";
    if (FAILED(TaskDialogIndirect(&c, &boton, nullptr, &todo)) || boton != IDOK) return 0;

    const std::wstring abierta = repisaAbierta();
    if (!abierta.empty() && !_wcsicmp(abierta.c_str(), (base + L"Repisa.exe").c_str()) && !cerrarRepisa()) { decir(L"Repisa no se ha podido cerrar. No se ha desinstalado nada.", MB_ICONWARNING); return 1; }
    Config k; auto si = [&](const char* n) { auto v = k.doc.buscar(n); return v && v->tipo == json::Valor::Logico && v->logico; };
    const bool leida = releer(base + L"config.json", "", k) == Lectura::Nueva;
    const bool iconos = !(leida && si("ocultar_iconos") && !si("iconos_ya_ocultos")) || ponerIconos(false) == 0;
    if (leida && si("ocultar_iconos") && !todo) { k.doc.poner("ocultar_iconos", false); guardarConfig(k, base + L"config.json"); }
    if (inicioConWindows() != Inicio::No) { ponerInicio(false); RegDeleteKeyValueW(HKEY_CURRENT_USER, kClaveAprobado, kNombreApp); }
    DeleteFileW(accesoDeInicio().c_str());
    if (todo) {
        borrar(base + L"accesos\\", {L"*.lnk", L"*.url"}); RemoveDirectoryW((base + L"accesos").c_str());
        borrar(base + L"copias\\", {L"repisa-????????-??????.json"}); RemoveDirectoryW((base + L"copias").c_str());
        borrar(base, {L"config.json", L"config.danado-*.json"});
    }
    // Un programa en marcha no se puede borrar, pero sí mover: se aparta a la carpeta temporal, que Windows limpia.
    wchar_t t[MAX_PATH + 1]; bool quitado = DeleteFileW((base + L"Repisa.exe").c_str());
    if (!quitado && GetTempPathW(MAX_PATH, t)) quitado = MoveFileExW((base + L"Repisa.exe").c_str(), (std::wstring(t) + L"Repisa-desinstalada-" + std::to_wstring(GetTickCount64()) + L".exe").c_str(), 0);
    borrar(base, {L"Repisa.viejo-*.exe"});
    SetCurrentDirectoryW(t); RemoveDirectoryW(base.c_str());   // solo se borra si ha quedado vacía
    if (quitado) RegDeleteKeyW(HKEY_CURRENT_USER, kClaveApp);
    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
    if (!quitado) decir(L"No se ha podido borrar Repisa.exe. Vuelve a intentarlo.", MB_ICONWARNING);
    else if (!iconos) decir(L"Repisa está desinstalada, pero no he podido mostrar los iconos del escritorio. Clic derecho en el escritorio, «Ver» y «Mostrar iconos del escritorio».", MB_ICONWARNING);
    else decir(todo ? L"Repisa está desinstalada." : L"Repisa está desinstalada. Tus paneles siguen guardados y volverán si la instalas de nuevo.", MB_ICONINFORMATION);
    return quitado ? 0 : 1;
}
