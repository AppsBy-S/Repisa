#include "metricas.h"
#include <winsock2.h>
#include <ws2ipdef.h>
#include <windows.h>
#include <winternl.h>
#include <iphlpapi.h>
#include <netioapi.h>
#include <pdh.h>
#include <pdhmsg.h>
#include <winioctl.h>
#include <algorithm>
#include <map>
#pragma comment(lib, "ntdll")
#pragma comment(lib, "pdh")
#pragma comment(lib, "iphlpapi")
#pragma comment(lib, "version")

namespace {

// SYSTEM_PROCESS_INFORMATION completa: winternl.h deja la mayoría de los campos como reservados.
struct Proceso {
    ULONG siguiente, hilos;
    LARGE_INTEGER ramPrivada;
    ULONG fallosDuros, maxHilos;
    ULONGLONG ciclos;
    LARGE_INTEGER creado, usuario, nucleo;
    UNICODE_STRING imagen;
    LONG prioridad;
    HANDLE pid, padre;
    ULONG handles, sesion;
    ULONG_PTR clave;
    SIZE_T maxVirtual, virtual_;
    ULONG fallos;
    SIZE_T maxRam, ram, r1, r2, r3, r4, paginacion, maxPaginacion, privadas;
    LARGE_INTEGER nLee, nEscribe, nOtras, bLee, bEscribe, bOtras;
};
static_assert(offsetof(Proceso, imagen) == 0x38 && offsetof(Proceso, pid) == 0x50 && offsetof(Proceso, bLee) == 0xE8);

struct Anterior { LONGLONG creado, tiempo; ULONGLONG es; };
struct Totales { ULONGLONG lee = 0, escribe = 0; };

constexpr NTSTATUS kFaltaSitio = NTSTATUS(0xC0000004);
double reloj() { LARGE_INTEGER f, c; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&c); return double(c.QuadPart) / double(f.QuadPart); }
double resta(ULONGLONG a, ULONGLONG b) { return a > b ? double(a - b) : 0; }   // un contador puede reiniciarse

} // namespace

struct Medidor::Datos {
    std::vector<BYTE> procesos = std::vector<BYTE>(512 * 1024), gpu;
    std::unordered_map<unsigned, Anterior> antes;
    std::vector<SYSTEM_PROCESSOR_PERFORMANCE_INFORMATION> nucleos, nucleosAntes;
    std::vector<HANDLE> discos;
    Totales disco, red;
    double momento = 0;
    PDH_HQUERY consulta = nullptr; PDH_HCOUNTER motores = nullptr;

    Datos() {
        SYSTEM_INFO s; GetSystemInfo(&s); nucleos.resize(s.dwNumberOfProcessors);
        for (int i = 0; i < 16; ++i) {   // sin permiso de lectura: basta para preguntar por la actividad
            HANDLE h = CreateFileW((L"\\\\.\\PhysicalDrive" + std::to_wstring(i)).c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
            if (h != INVALID_HANDLE_VALUE) discos.push_back(h);
        }
        if (PdhOpenQueryW(nullptr, 0, &consulta) == ERROR_SUCCESS && PdhAddEnglishCounterW(consulta, L"\\GPU Engine(*)\\Utilization Percentage", 0, &motores) != ERROR_SUCCESS) motores = nullptr;
    }
    ~Datos() { for (HANDLE h : discos) CloseHandle(h); if (consulta) PdhCloseQuery(consulta); }

    template <class F> void cadaProceso(F&& f) {
        ULONG n = 0; NTSTATUS e;
        while ((e = NtQuerySystemInformation(SystemProcessInformation, procesos.data(), ULONG(procesos.size()), &n)) == kFaltaSitio) procesos.resize(size_t(n) + 128 * 1024);
        if (e < 0) return;
        for (auto* p = reinterpret_cast<const Proceso*>(procesos.data());; p = reinterpret_cast<const Proceso*>(reinterpret_cast<const BYTE*>(p) + p->siguiente)) {
            if (p->pid) f(*p);   // el 0 es el tiempo libre
            if (!p->siguiente) break;
        }
    }
    void leerNucleos() {
        ULONG n = 0;
        NtQuerySystemInformation(SystemProcessorPerformanceInformation, nucleos.data(), ULONG(nucleos.size() * sizeof nucleos[0]), &n);
    }
    Totales leerDisco() const {
        Totales t; DWORD n;
        for (HANDLE h : discos) { DISK_PERFORMANCE p{}; if (DeviceIoControl(h, IOCTL_DISK_PERFORMANCE, nullptr, 0, &p, sizeof p, &n, nullptr)) { t.lee += p.BytesRead.QuadPart; t.escribe += p.BytesWritten.QuadPart; } }
        return t;
    }
    static Totales leerRed() {   // solo tarjetas físicas, para no contar dos veces una VPN
        Totales t; MIB_IF_TABLE2* l = nullptr;
        if (GetIfTable2Ex(MibIfTableNormal, &l) != NO_ERROR) return t;
        for (ULONG i = 0; i < l->NumEntries; ++i) { const auto& f = l->Table[i]; if (f.InterfaceAndOperStatusFlags.HardwareInterface && !f.InterfaceAndOperStatusFlags.FilterInterface && f.OperStatus == IfOperStatusUp) { t.lee += f.InOctets; t.escribe += f.OutOctets; } }
        FreeMibTable(l); return t;
    }
};

bool leerMotorGpu(std::wstring_view s, unsigned& pid, std::wstring_view& motor) {
    if (!s.starts_with(L"pid_")) return false;
    size_t i = 4; pid = 0;
    for (; i < s.size() && s[i] >= L'0' && s[i] <= L'9'; ++i) pid = pid * 10 + unsigned(s[i] - L'0');
    const size_t fin = s.find(L"_engtype_");
    if (i == 4 || i >= s.size() || s[i] != L'_' || fin == s.npos || fin <= i + 1) return false;
    motor = s.substr(i + 1, fin - i - 1);
    return true;
}

void ordenar(std::vector<App>& v, Columna c) {
    auto k = [c](const App& a) { return c == Columna::Cpu ? a.cpu : c == Columna::Ram ? a.ram : c == Columna::Gpu ? a.gpu : a.es; };
    // A igualdad, primero la que más memoria usa: así las filas a cero no bailan.
    std::sort(v.begin(), v.end(), [&](const App& a, const App& b) { const double x = k(a), y = k(b); return x != y ? x > y : a.ram != b.ram ? a.ram > b.ram : a.exe < b.exe; });
}

Medidor::Medidor() : d_(std::make_unique<Datos>()) {}
Medidor::~Medidor() = default;

void Medidor::empezar() {
    auto& d = *d_; d.antes.clear();
    d.cadaProceso([&](const Proceso& p) { d.antes[unsigned(ULONG_PTR(p.pid))] = {p.creado.QuadPart, p.usuario.QuadPart + p.nucleo.QuadPart, ULONGLONG(p.bLee.QuadPart + p.bEscribe.QuadPart)}; });
    d.leerNucleos(); d.nucleosAntes = d.nucleos;
    d.disco = d.leerDisco(); d.red = Datos::leerRed();
    if (d.motores) PdhCollectQueryData(d.consulta);
    d.momento = reloj();
}

Instantanea Medidor::leer() {
    auto& d = *d_; Instantanea r;
    const double ahora = reloj(), t = std::max(0.001, ahora - d.momento); d.momento = ahora;
    const double capacidad = t * 1e7 * double(d.nucleos.size());

    std::unordered_map<std::wstring, size_t> indice; std::unordered_map<unsigned, size_t> deQuien; std::unordered_map<unsigned, Anterior> nuevos;
    d.cadaProceso([&](const Proceso& p) {
        const unsigned pid = unsigned(ULONG_PTR(p.pid));
        std::wstring exe = p.imagen.Buffer ? std::wstring(p.imagen.Buffer, p.imagen.Length / 2) : L"System", clave = exe;
        CharLowerBuffW(clave.data(), DWORD(clave.size()));
        const auto [i, nueva] = indice.try_emplace(std::move(clave), r.apps.size());
        if (nueva) { App a; a.exe = std::move(exe); a.pid = pid; r.apps.push_back(std::move(a)); }
        App& a = r.apps[i->second]; deQuien[pid] = i->second;
        const Anterior q{p.creado.QuadPart, p.usuario.QuadPart + p.nucleo.QuadPart, ULONGLONG(p.bLee.QuadPart + p.bEscribe.QuadPart)};
        const auto v = d.antes.find(pid);
        const bool mismo = v != d.antes.end() && v->second.creado == q.creado;   // Windows reutiliza los números de proceso
        a.cpu += 100 * resta(q.tiempo, mismo ? v->second.tiempo : 0) / capacidad;
        a.es += resta(q.es, mismo ? v->second.es : 0) / t;
        a.ram += double(p.ramPrivada.QuadPart); ++a.procesos;
        nuevos[pid] = q;
    });
    d.antes = std::move(nuevos);

    d.leerNucleos();
    double libre = 0, total = 0;
    for (size_t i = 0; i < d.nucleos.size() && i < d.nucleosAntes.size(); ++i) {
        const auto &a = d.nucleosAntes[i], &b = d.nucleos[i];   // el tiempo de núcleo ya incluye el libre
        const double l = resta(b.IdleTime.QuadPart, a.IdleTime.QuadPart), s = resta(b.KernelTime.QuadPart + b.UserTime.QuadPart, a.KernelTime.QuadPart + a.UserTime.QuadPart);
        r.nucleos.push_back(s > 0 ? std::clamp(100 * (1 - l / s), 0.0, 100.0) : 0); libre += l; total += s;
    }
    d.nucleosAntes = d.nucleos;
    r.cpu = total > 0 ? std::clamp(100 * (1 - libre / total), 0.0, 100.0) : 0;

    MEMORYSTATUSEX m{sizeof m}; GlobalMemoryStatusEx(&m);
    r.ramTotal = double(m.ullTotalPhys); r.ramUsada = double(m.ullTotalPhys - m.ullAvailPhys);
    const Totales disco = d.leerDisco(), red = Datos::leerRed();
    r.discoLee = resta(disco.lee, d.disco.lee) / t; r.discoEscribe = resta(disco.escribe, d.disco.escribe) / t;
    r.redBaja = resta(red.lee, d.red.lee) / t; r.redSube = resta(red.escribe, d.red.escribe) / t;
    d.disco = disco; d.red = red;

    if (d.motores && PdhCollectQueryData(d.consulta) == ERROR_SUCCESS) {
        DWORD n = DWORD(d.gpu.size()), k = 0; PDH_STATUS e;
        while ((e = PdhGetFormattedCounterArrayW(d.motores, PDH_FMT_DOUBLE, &n, &k, reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W*>(d.gpu.data()))) == PDH_STATUS(PDH_MORE_DATA)) d.gpu.resize(n);
        if (e == ERROR_SUCCESS) {
            // Como el Administrador de tareas: se suma por motor y cuenta el motor más ocupado.
            r.hayGpu = true; std::map<std::wstring_view, double> motores; std::map<std::pair<size_t, std::wstring_view>, double> porApp;
            const auto* v = reinterpret_cast<const PDH_FMT_COUNTERVALUE_ITEM_W*>(d.gpu.data());
            for (DWORD i = 0; i < k; ++i) {
                unsigned pid; std::wstring_view motor; const double x = v[i].FmtValue.doubleValue;
                if (v[i].FmtValue.CStatus != ERROR_SUCCESS || x <= 0 || !leerMotorGpu(v[i].szName, pid, motor)) continue;
                motores[motor] += x;
                if (auto a = deQuien.find(pid); a != deQuien.end()) porApp[{a->second, motor}] += x;
            }
            for (auto& [_, x] : motores) r.gpu = std::max(r.gpu, std::min(x, 100.0));
            for (auto& [a, x] : porApp) r.apps[a.first].gpu = std::max(r.apps[a.first].gpu, std::min(x, 100.0));
        }
    }
    r.valida = true;
    return r;
}

const std::wstring& nombreApp(const App& a) {
    static std::unordered_map<std::wstring, std::wstring> m;
    if (m.size() > 2000) m.clear();
    if (auto i = m.find(a.exe); i != m.end()) return i->second;
    std::wstring n = a.exe; wchar_t ruta[1024]; DWORD k = 1024;
    if (n.size() > 4 && !_wcsicmp(n.c_str() + n.size() - 4, L".exe")) n.resize(n.size() - 4);
    if (HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, a.pid)) {
        if (QueryFullProcessImageNameW(h, 0, ruta, &k)) {
            DWORD x; std::vector<BYTE> b(GetFileVersionInfoSizeW(ruta, &x)); struct { WORD idioma, pagina; }* l = nullptr; UINT t = 0; wchar_t* s = nullptr;
            if (!b.empty() && GetFileVersionInfoW(ruta, 0, DWORD(b.size()), b.data()) && VerQueryValueW(b.data(), L"\\VarFileInfo\\Translation", reinterpret_cast<void**>(&l), &t) && t >= sizeof *l) {
                wchar_t c[64]; swprintf_s(c, L"\\StringFileInfo\\%04x%04x\\FileDescription", l->idioma, l->pagina);
                if (VerQueryValueW(b.data(), c, reinterpret_cast<void**>(&s), &t) && t > 1 && s[0] > L' ') n = s;
            }
        }
        CloseHandle(h);
    }
    return m[a.exe] = n;
}
