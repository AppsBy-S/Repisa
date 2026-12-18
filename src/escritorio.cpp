#include "escritorio.h"
#include "config.h"
#include "iconos.h"
#include "mensajes.h"
#include <windows.h>
#include <ole2.h>
#include <exdisp.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <wrl/client.h>
#pragma comment(lib, "ole32")
#pragma comment(lib, "advapi32")
#pragma comment(lib, "shell32")
using Microsoft::WRL::ComPtr;
using json::Valor;

static constexpr wchar_t kAvanzado[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Advanced", kRun[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",
                         kAprobado[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\Run", kNombre[] = REPISA_NOMBRE(L"Repisa");

static ComPtr<IFolderView2> vistaEscritorio() {
    ComPtr<IShellWindows> w; ComPtr<IDispatch> d; ComPtr<IServiceProvider> s; ComPtr<IShellBrowser> b; ComPtr<IShellView> v; ComPtr<IFolderView2> f;
    VARIANT l{}, e{}; l.vt = VT_I4; l.lVal = CSIDL_DESKTOP; long h = 0;
    if (SUCCEEDED(CoCreateInstance(CLSID_ShellWindows, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&w))) && w->FindWindowSW(&l, &e, SWC_DESKTOP, &h, SWFO_NEEDDISPATCH, &d) == S_OK &&
        SUCCEEDED(d.As(&s)) && SUCCEEDED(s->QueryService(SID_STopLevelBrowser, IID_PPV_ARGS(&b))) && SUCCEEDED(b->QueryActiveShellView(&v))) v.As(&f);
    return f;
}

int ponerIconos(bool ocultar) {
    for (int i = 0; i < 60; ++i, Sleep(500)) {   // el Explorador puede estar arrancando
        auto f = vistaEscritorio(); DWORD a = 0;
        if (f && SUCCEEDED(f->SetCurrentFolderFlags(FWF_NOICONS, ocultar ? FWF_NOICONS : 0)) && SUCCEEDED(f->GetCurrentFolderFlags(&a)) && !!(a & FWF_NOICONS) == ocultar) return 0;
    }
    return 1;
}

bool iconosOcultos() {
    DWORD v = 0, n = sizeof v;
    return RegGetValueW(HKEY_CURRENT_USER, kAvanzado, L"HideIcons", RRF_RT_DWORD, nullptr, &v, &n) == ERROR_SUCCESS && v;
}

void mostrarIconosAlReiniciar() { const DWORD v = 0; RegSetKeyValueW(HKEY_CURRENT_USER, kAvanzado, L"HideIcons", REG_DWORD, &v, sizeof v); }

static std::wstring ordenInicio() {
    std::wstring r(32768, L'\0'); r.resize(GetModuleFileNameW(nullptr, r.data(), DWORD(r.size())));
    return L"\"" + r + L"\"";
}

Inicio inicioConWindows() {
    std::wstring v(33000, L'\0'); DWORD n = DWORD(v.size() * 2); BYTE a[16]{}; DWORD k = sizeof a;
    if (RegGetValueW(HKEY_CURRENT_USER, kRun, kNombre, RRF_RT_REG_SZ, nullptr, v.data(), &n) != ERROR_SUCCESS || _wcsicmp(v.c_str(), ordenInicio().c_str())) return Inicio::No;
    return RegGetValueW(HKEY_CURRENT_USER, kAprobado, kNombre, RRF_RT_REG_BINARY, nullptr, a, &k) == ERROR_SUCCESS && (a[0] & 1) ? Inicio::Desactivado : Inicio::Si;
}

bool ponerInicio(bool si) {
    if (!si) { const auto e = RegDeleteKeyValueW(HKEY_CURRENT_USER, kRun, kNombre); return e == ERROR_SUCCESS || e == ERROR_FILE_NOT_FOUND; }
    const std::wstring o = ordenInicio();
    return RegSetKeyValueW(HKEY_CURRENT_USER, kRun, kNombre, REG_SZ, o.c_str(), DWORD((o.size() + 1) * 2)) == ERROR_SUCCESS;
}

int restaurarWindows() {
    const bool iconos = ponerIconos(false) == 0, inicio = ponerInicio(false);
    const std::wstring ruta = carpetaPrograma() + L"config.json"; Config c; bool guardado = true;
    if (releer(ruta, "", c) == Lectura::Nueva && c.doc.buscar("ocultar_iconos")) { c.doc.poner("ocultar_iconos", false); guardado = guardarConfig(c, ruta) == Guardado::Bien; }
    const bool bien = iconos && inicio && guardado;
    MessageBoxW(nullptr, bien ? L"Los iconos del escritorio vuelven a verse y Repisa ya no arranca con Windows." : L"No se ha podido restaurar todo. Para ver los iconos: clic derecho en el escritorio, «Ver» y «Mostrar iconos del escritorio».", L"Repisa", MB_SETFOREGROUND | (bien ? MB_ICONINFORMATION : MB_ICONWARNING));
    return bien ? 0 : 1;
}

// ---------------------------------------------------------------- Importar

struct Elemento { std::wstring nombre, ruta; bool archivo; };

static void leerCarpeta(IShellItem* c, std::vector<Elemento>& r) {
    ComPtr<IEnumShellItems> e;
    if (!c || FAILED(c->BindToHandler(nullptr, BHID_EnumItems, IID_PPV_ARGS(&e)))) return;
    for (ComPtr<IShellItem> s; e->Next(1, &s, nullptr) == S_OK; s.Reset()) {
        SFGAOF a = 0; PWSTR n = nullptr, p = nullptr;
        if (FAILED(s->GetAttributes(SFGAO_HIDDEN | SFGAO_FOLDER | SFGAO_STREAM | SFGAO_LINK | SFGAO_FILESYSTEM, &a)) && !a) continue;
        if (!(a & SFGAO_HIDDEN) && (a & SFGAO_FILESYSTEM) && SUCCEEDED(s->GetDisplayName(SIGDN_NORMALDISPLAY, &n)) && SUCCEEDED(s->GetDisplayName(SIGDN_FILESYSPATH, &p))) {
            const std::wstring ext = PathFindExtensionW(p); const bool carpeta = (a & SFGAO_FOLDER) && !(a & SFGAO_STREAM);   // un .zip es archivo y carpeta a la vez
            bool programa = carpeta || (a & SFGAO_LINK);
            for (auto x : {L".lnk", L".url", L".exe", L".bat", L".cmd", L".appref-ms"}) programa = programa || !_wcsicmp(ext.c_str(), x);
            r.push_back({n, p, !programa});
        }
        CoTaskMemFree(n); CoTaskMemFree(p);
    }
}

static std::vector<Elemento> leerEscritorio() {
    std::vector<Elemento> r; ComPtr<IShellItem> s;
#ifdef REPISA_PRUEBA
    if (wchar_t c[MAX_PATH]; GetEnvironmentVariableW(L"REPISA_ESCRITORIO", c, MAX_PATH)) { SHCreateItemFromParsingName(c, nullptr, IID_PPV_ARGS(&s)); leerCarpeta(s.Get(), r); return r; }
#endif
    DWORD oculta = 0, n = sizeof oculta;
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\HideDesktopIcons\\NewStartPanel", L"{645FF040-5081-101B-9F08-00AA002F954E}", RRF_RT_DWORD, nullptr, &oculta, &n) != ERROR_SUCCESS || !oculta)
        r.push_back({L"Papelera", L"::{645FF040-5081-101B-9F08-00AA002F954E}", false});
    for (auto& id : {FOLDERID_Desktop, FOLDERID_PublicDesktop}) { s.Reset(); if (SUCCEEDED(SHGetKnownFolderItem(id, KF_FLAG_DEFAULT, nullptr, IID_PPV_ARGS(&s)))) leerCarpeta(s.Get(), r); }
    return r;
}

int importarEscritorio() {
    HWND control = FindWindowW(kClaseControl, nullptr); if (!control) return 1;
    auto decir = [](const std::wstring& t, UINT tipo) { return MessageBoxW(nullptr, t.c_str(), L"Repisa", tipo | MB_SETFOREGROUND); };
    std::vector<std::wstring> tengo; Config c;
    if (releer(carpetaPrograma() + L"config.json", "", c) == Lectura::Nueva) for (auto& p : c.doc.buscar("paneles")->lista) for (auto& a : leerPanel(p).accesos) tengo.push_back(expandir(a.destino));
    auto esta = [&](const std::wstring& d) { return std::any_of(tengo.begin(), tengo.end(), [&](auto& t) { return !_wcsicmp(t.c_str(), d.c_str()); }); };

    std::vector<Elemento> nuevos; int repetidos = 0;
    for (auto& e : leerEscritorio()) {
        const std::wstring copia = copiaIgual(e.ruta);   // si ya se importó, el panel apunta a nuestra copia
        if (esta(e.ruta[0] == L':' ? expandir(L"shell:RecycleBinFolder") : e.ruta) || (!copia.empty() && esta(expandir(copia)))) ++repetidos; else nuevos.push_back(e);
    }
    const std::wstring omitidos = repetidos ? L"\n\nYa están en tus paneles y no se repiten: " + std::to_wstring(repetidos) + L"." : L"";
    if (nuevos.empty()) { decir(L"No hay nada nuevo que importar del escritorio." + omitidos, MB_ICONINFORMATION); return 0; }
    const auto archivos = std::count_if(nuevos.begin(), nuevos.end(), [](auto& e) { return e.archivo; }), accesos = std::ssize(nuevos) - archivos;
    std::wstring t = L"Se van a añadir a paneles nuevos:";
    if (accesos) t += L"\n• Programas, carpetas y accesos directos: " + std::to_wstring(accesos);
    if (archivos) t += L"\n• Archivos: " + std::to_wstring(archivos);
    if (decir(t + omitidos + L"\n\nEn el escritorio no se mueve ni se borra nada. ¿Continuar?", MB_YESNO | MB_ICONQUESTION) != IDYES) return 0;

    Valor m, l[2] = {Valor::vacia(), Valor::vacia()}; int fallos = 0;
    for (auto& e : nuevos) {
        const std::wstring d = importarDestino(e.ruta); if (d.empty()) { ++fallos; continue; }
        Valor x; x.poner("nombre", estrecho(nombreBonito(e.nombre))); x.poner("destino", estrecho(d)); l[e.archivo].lista.push_back(std::move(x));
    }
    m.poner("orden", "importar"); m.poner("accesos", std::move(l[0])); m.poner("archivos", std::move(l[1]));
    if (!enviar(control, m, 60000)) { decir(L"No se ha podido crear el panel: no caben todos los accesos en la pantalla.", MB_ICONWARNING); return 1; }
    if (fallos) decir(L"No se han podido copiar " + std::to_wstring(fallos) + L" accesos directos.", MB_ICONWARNING);
    return 0;
}
