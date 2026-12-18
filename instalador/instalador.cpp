// Instalador de Repisa. Lleva Repisa.exe dentro y lo instala en la cuenta del usuario, sin permisos de
// administrador. Si ya estaba, lo actualiza sin tocar los paneles.
#include "../src/instalacion.h"
#include "../src/version.h"
#include <commctrl.h>
#include <shobjidl.h>
#include <wrl/client.h>
#pragma comment(lib, "comctl32")
#pragma comment(lib, "shell32")
#pragma comment(lib, "ole32")
#pragma comment(lib, "user32")
#pragma comment(lib, "advapi32")
using Microsoft::WRL::ComPtr;

#define ANCHO2(x) L##x
#define ANCHO(x) ANCHO2(x)
constexpr int kInstalar = 100, kTraer = 101;

static bool hay(const std::wstring& r) { return GetFileAttributesW(r.c_str()) != INVALID_FILE_ATTRIBUTES; }
static int fallo(const std::wstring& t) { MessageBoxW(nullptr, t.c_str(), L"Instalar Repisa", MB_ICONWARNING | MB_SETFOREGROUND); return 1; }

static std::wstring elegirCarpeta() {
    ComPtr<IFileOpenDialog> f; ComPtr<IShellItem> s; PWSTR p = nullptr; FILEOPENDIALOGOPTIONS o = 0; std::wstring r;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&f)))) return r;
    f->GetOptions(&o); f->SetOptions(o | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM); f->SetTitle(L"Elige la carpeta donde tienes Repisa.exe y config.json"); f->SetOkButtonLabel(L"Traer de aquí");
    if (f->Show(nullptr) == S_OK && SUCCEEDED(f->GetResult(&s)) && SUCCEEDED(s->GetDisplayName(SIGDN_FILESYSPATH, &p))) r = std::wstring(p) + L"\\";
    CoTaskMemFree(p); return r;
}

// Copia sin tocar el original. Devuelve cuántos archivos han fallado.
static int copiarTipo(const std::wstring& de, const std::wstring& a, const wchar_t* tipo) {
    WIN32_FIND_DATAW d; int malos = 0; HANDLE h = FindFirstFileW((de + tipo).c_str(), &d); if (h == INVALID_HANDLE_VALUE) return 0;
    CreateDirectoryW(a.c_str(), nullptr);
    do if (!(d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && !CopyFileW((de + d.cFileName).c_str(), (a + d.cFileName).c_str(), FALSE)) ++malos; while (FindNextFileW(h, &d));
    FindClose(h); return malos;
}

static bool escribirPrograma(const std::wstring& carpeta) {
    HRSRC r = FindResourceW(nullptr, MAKEINTRESOURCEW(10), RT_RCDATA); const DWORD n = r ? SizeofResource(nullptr, r) : 0; const void* p = r ? LockResource(LoadResource(nullptr, r)) : nullptr;
    const std::wstring nuevo = carpeta + L"Repisa.nuevo", exe = carpeta + L"Repisa.exe"; DWORD k = 0;
    HANDLE h = p ? CreateFileW(nuevo.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr) : INVALID_HANDLE_VALUE; if (h == INVALID_HANDLE_VALUE) return false;
    const bool ok = WriteFile(h, p, n, &k, nullptr) && k == n && FlushFileBuffers(h); CloseHandle(h);
    // Al cerrarse, Repisa puede dejar un momento un proceso breve mostrando los iconos: se le espera.
    for (int i = 0; ok && i < 50 && hay(exe) && !DeleteFileW(exe.c_str()); ++i) Sleep(200);
    if (ok && hay(exe)) MoveFileExW(exe.c_str(), (carpeta + L"Repisa.viejo-" + std::to_wstring(GetTickCount64()) + L".exe").c_str(), 0);
    if (ok && MoveFileExW(nuevo.c_str(), exe.c_str(), MOVEFILE_WRITE_THROUGH)) return true;
    DeleteFileW(nuevo.c_str()); return false;
}

static bool crearAcceso(const std::wstring& exe, const std::wstring& carpeta) {
    ComPtr<IShellLinkW> l; ComPtr<IPersistFile> f;
    return SUCCEEDED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&l))) && SUCCEEDED(l->SetPath(exe.c_str())) && SUCCEEDED(l->SetWorkingDirectory(carpeta.c_str())) &&
           SUCCEEDED(l->SetDescription(L"Paneles de accesos directos para el escritorio")) && SUCCEEDED(l.As(&f)) && SUCCEEDED(f->Save(accesoDeInicio().c_str(), TRUE));
}

static bool registrar(const std::wstring& exe, const std::wstring& carpeta) {
    auto texto = [](const wchar_t* n, const std::wstring& v) { return RegSetKeyValueW(HKEY_CURRENT_USER, kClaveApp, n, REG_SZ, v.c_str(), DWORD((v.size() + 1) * 2)) == ERROR_SUCCESS; };
    auto numero = [](const wchar_t* n, DWORD v) { return RegSetKeyValueW(HKEY_CURRENT_USER, kClaveApp, n, REG_DWORD, &v, sizeof v) == ERROR_SUCCESS; };
    return texto(L"DisplayName", kNombreApp) && texto(L"DisplayVersion", ANCHO(REPISA_VERSION)) && texto(L"Publisher", L"AppsBy-S") && texto(L"DisplayIcon", exe) && texto(L"InstallLocation", carpeta.substr(0, carpeta.size() - 1)) &&
           texto(L"UninstallString", L"\"" + exe + L"\" --desinstalar") && texto(L"URLInfoAbout", L"https://github.com/AppsBy-S/Repisa") && numero(L"NoModify", 1) && numero(L"NoRepair", 1) &&
           numero(L"EstimatedSize", SizeofResource(nullptr, FindResourceW(nullptr, MAKEINTRESOURCEW(10), RT_RCDATA)) / 1024);
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int) {
    SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE))) return 1;
    const std::wstring carpeta = carpetaInstalada(), exe = carpeta + L"Repisa.exe"; if (carpeta.empty()) return fallo(L"No encuentro la carpeta de programas de tu usuario.");
    const bool estaba = hay(exe), conPaneles = hay(carpeta + L"config.json"); const std::wstring abierta = repisaAbierta();
    std::wstring origen = abierta.empty() || !_wcsicmp(abierta.c_str(), exe.c_str()) ? L"" : abierta.substr(0, abierta.rfind(L'\\') + 1);

    std::wstring texto = estaba ? L"Tus paneles, estilos y copias se conservan." : L"Se instala solo para tu usuario, sin permisos de administrador, en:\n" + carpeta;
    if (!estaba && conPaneles) texto += L"\n\nHe encontrado tus paneles de una instalación anterior y se van a usar.";
    if (!abierta.empty()) texto += L"\n\nRepisa está abierta: se cerrará un momento y se abrirá la instalada.";
    const std::wstring traer = origen.empty() ? L"Instalar y traer mis paneles…\nElige la carpeta de una Repisa que ya uses. Se copian; la original no cambia." : L"Instalar y traer mis paneles\nSe copian de " + origen + L"  La original no cambia.";
    const TASKDIALOG_BUTTON b[] = {{conPaneles ? kInstalar : kTraer, conPaneles ? (estaba ? L"Actualizar" : L"Instalar") : traer.c_str()}, {kInstalar, L"Instalar desde cero\nEmpieza con un panel de ejemplo."}};
    TASKDIALOGCONFIG c{sizeof c}; int boton = 0; BOOL inicio = FALSE; const std::wstring run = leerClave(kClaveRun, kNombreApp);
    c.hInstance = inst; c.pszMainIcon = MAKEINTRESOURCEW(1); c.pszWindowTitle = L"Instalar Repisa"; c.pszMainInstruction = estaba ? L"Actualizar Repisa a la versión " ANCHO(REPISA_VERSION) : L"Instalar Repisa " ANCHO(REPISA_VERSION);
    c.pszContent = texto.c_str(); c.pButtons = b; c.cButtons = conPaneles ? 1 : 2; c.nDefaultButton = !conPaneles && origen.empty() ? kInstalar : b[0].nButtonID; c.dwCommonButtons = TDCBF_CANCEL_BUTTON; c.pszVerificationText = L"Iniciar con Windows";
    c.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION | (conPaneles ? 0 : TDF_USE_COMMAND_LINKS) | (run.empty() ? 0 : TDF_VERIFICATION_FLAG_CHECKED);
    for (;;) {
        if (FAILED(TaskDialogIndirect(&c, &boton, nullptr, &inicio)) || (boton != kInstalar && boton != kTraer)) return 0;
        if (boton == kInstalar) { origen.clear(); break; }
        if (origen.empty()) origen = elegirCarpeta();
        if (origen.empty()) continue;
        if (hay(origen + L"config.json")) break;
        fallo(L"En esa carpeta no hay ningún config.json de Repisa."); origen.clear();
    }

    if (!cerrarRepisa()) return fallo(L"Repisa no se ha podido cerrar. Elige «Salir» en su menú y vuelve a intentarlo.");
    CreateDirectoryW(carpeta.c_str(), nullptr);
    if (!escribirPrograma(carpeta)) return fallo(L"No se ha podido escribir en " + carpeta);
    WIN32_FIND_DATAW d; if (HANDLE h = FindFirstFileW((carpeta + L"Repisa.viejo-*.exe").c_str(), &d); h != INVALID_HANDLE_VALUE) { do DeleteFileW((carpeta + d.cFileName).c_str()); while (FindNextFileW(h, &d)); FindClose(h); }
    if (!origen.empty()) {
        // config.json va el último: si algo falla antes, no queda una configuración a medias.
        const int malos = copiarTipo(origen + L"accesos\\", carpeta + L"accesos\\", L"*.lnk") + copiarTipo(origen + L"accesos\\", carpeta + L"accesos\\", L"*.url") + copiarTipo(origen + L"copias\\", carpeta + L"copias\\", L"*.json");
        if (!CopyFileW((origen + L"config.json").c_str(), (carpeta + L"config.json").c_str(), FALSE)) return fallo(L"Repisa está copiada, pero no se han podido traer tus paneles. Vuelve a ejecutar el instalador.");
        if (malos) fallo(L"No se han podido copiar " + std::to_wstring(malos) + L" archivos. Sus accesos pueden salir atenuados.");
    }
    const std::wstring orden = L"\"" + exe + L"\""; bool bien = registrar(exe, carpeta) && crearAcceso(exe, carpeta);
    if (inicio) bien = RegSetKeyValueW(HKEY_CURRENT_USER, kClaveRun, kNombreApp, REG_SZ, orden.c_str(), DWORD((orden.size() + 1) * 2)) == ERROR_SUCCESS && bien;
    else if (!run.empty()) RegDeleteKeyValueW(HKEY_CURRENT_USER, kClaveRun, kNombreApp);

    std::wstring o = orden; STARTUPINFOW si{sizeof si}; PROCESS_INFORMATION pi{};
    if (!CreateProcessW(exe.c_str(), o.data(), nullptr, nullptr, FALSE, 0, nullptr, carpeta.c_str(), &si, &pi)) return fallo(L"Repisa está instalada, pero no se ha podido abrir. Búscala en Inicio.");
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    if (!bien) return fallo(L"Repisa está instalada, pero no se ha podido crear el acceso de Inicio o la entrada de «Aplicaciones instaladas».");
    TASKDIALOGCONFIG f{sizeof f}; f.hInstance = inst; f.pszMainIcon = MAKEINTRESOURCEW(1); f.pszWindowTitle = L"Instalar Repisa"; f.pszMainInstruction = estaba ? L"Repisa está actualizada" : L"Repisa está instalada"; f.dwCommonButtons = TDCBF_CLOSE_BUTTON;
    f.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION; f.pszContent = L"Ya está en marcha en el escritorio. Para abrirla otra vez, búscala en Inicio. Para quitarla, ve a Configuración > Aplicaciones > Aplicaciones instaladas.";
    TaskDialogIndirect(&f, nullptr, nullptr, nullptr);
    return 0;
}
