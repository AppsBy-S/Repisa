// Lectura del consumo del equipo para el panel Tracker. Solo lee: no necesita permisos de administrador.
#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

enum class Columna { Cpu, Ram, Gpu, Es };

struct App {
    std::wstring exe, nombre;   // «firefox.exe», «Firefox»
    unsigned pid = 0;           // uno cualquiera de sus procesos
    int procesos = 0;
    double cpu = 0, gpu = 0;    // porcentaje del equipo completo
    double ram = 0, es = 0;     // bytes de memoria privada; bytes por segundo leídos y escritos
};

struct Instantanea {
    bool valida = false;
    double cpu = 0, gpu = 0, ramUsada = 0, ramTotal = 0, discoLee = 0, discoEscribe = 0, redBaja = 0, redSube = 0;
    bool hayGpu = false;
    std::vector<double> nucleos;
    std::vector<App> apps;
};

// «pid_1234_luid_0x…_phys_0_eng_3_engtype_3D» → 1234 y «luid_0x…_phys_0_eng_3».
bool leerMotorGpu(std::wstring_view instancia, unsigned& pid, std::wstring_view& motor);
void ordenar(std::vector<App>& apps, Columna c);

// Nombre legible del programa. Se recuerda, porque hay que abrir el archivo para saberlo.
const std::wstring& nombreApp(const App& a);

class Medidor {
public:
    Medidor();
    ~Medidor();
    // Los porcentajes se calculan entre dos lecturas. `empezar` hace la primera y `leer` las siguientes.
    void empezar();
    Instantanea leer();
private:
    struct Datos;
    std::unique_ptr<Datos> d_;
};
