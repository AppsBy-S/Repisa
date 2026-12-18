// Muestra lo mismo que lee el Tracker, para compararlo con Windows. Uso: ver_metricas.exe [segundos]
#include "../src/metricas.h"
#include <windows.h>
#include <cstdio>
#include <cstdlib>
int main(int c, char** v) {
    SetConsoleOutputCP(65001); Medidor m; m.empezar(); Sleep(DWORD((c > 1 ? atof(v[1]) : 2) * 1000)); auto r = m.leer();
    double cpu = 0, ram = 0; int n = 0; for (auto& a : r.apps) { cpu += a.cpu; ram += a.ram; n += a.procesos; }
    printf("CPU %.1f %% (suma de apps %.1f)  GPU %.1f %% (%d)  RAM %.2f/%.2f GB  disco L %.0f E %.0f B/s  red %.0f/%.0f B/s  apps=%zu procesos=%d\n", r.cpu, cpu, r.gpu, r.hayGpu, r.ramUsada / 1073741824, r.ramTotal / 1073741824, r.discoLee, r.discoEscribe, r.redBaja, r.redSube, r.apps.size(), n);
    for (auto k : {Columna::Cpu, Columna::Ram, Columna::Gpu}) { ordenar(r.apps, k); for (int i = 0; i < 4; ++i) { auto& a = r.apps[i]; printf("  %-34ls n=%-3d cpu=%5.1f ram=%6.0f MB gpu=%5.1f es=%.0f\n", nombreApp(a).c_str(), a.procesos, a.cpu, a.ram / 1048576, a.gpu, a.es); } puts(""); }
}
