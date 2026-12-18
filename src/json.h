// JSON mínimo. Conserva el orden y las claves que no conoce, para no perder nada al guardar.
#pragma once
#include <charconv>
#include <cmath>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace json {

struct Valor {
    enum Tipo { Nulo, Logico, Numero, Texto, Lista, Objeto } tipo = Nulo;
    bool logico = false;
    double numero = 0;
    std::string texto;
    std::vector<Valor> lista;
    std::vector<std::pair<std::string, Valor>> objeto;

    Valor() = default;
    Valor(bool v) : tipo(Logico), logico(v) {}
    Valor(int v) : tipo(Numero), numero(v) {}
    Valor(double v) : tipo(Numero), numero(v) {}
    Valor(const char* v) : tipo(Texto), texto(v) {}
    Valor(std::string v) : tipo(Texto), texto(std::move(v)) {}

    const Valor* buscar(std::string_view k) const {
        if (tipo == Objeto) for (auto& [c, v] : objeto) if (c == k) return &v;
        return nullptr;
    }
    Valor* buscar(std::string_view k) { return const_cast<Valor*>(std::as_const(*this).buscar(k)); }
    static Valor vacia() { Valor v; v.tipo = Lista; return v; }
    void poner(std::string_view k, Valor v) {
        if (tipo != Objeto) { *this = Valor(); tipo = Objeto; }
        for (auto& [c, x] : objeto) if (c == k) { x = std::move(v); return; }
        objeto.emplace_back(std::string(k), std::move(v));
    }
};

class Lector {
public:
    explicit Lector(std::string_view s) : s_(s) { if (s_.starts_with("\xEF\xBB\xBF")) i_ = 3; }
    std::optional<Valor> leer() {
        Valor v;
        if (!valor(v, 0)) return std::nullopt;
        blancos();
        if (i_ != s_.size()) return std::nullopt;
        return v;
    }
private:
    std::string_view s_; size_t i_ = 0;
    void blancos() { while (i_ < s_.size() && (s_[i_] == ' ' || s_[i_] == '\t' || s_[i_] == '\n' || s_[i_] == '\r')) ++i_; }
    bool come(char c) { blancos(); if (i_ < s_.size() && s_[i_] == c) { ++i_; return true; } return false; }
    bool literal(std::string_view l) { if (!s_.substr(i_).starts_with(l)) return false; i_ += l.size(); return true; }
    bool hex4(unsigned& r) {
        if (i_ + 4 > s_.size()) return false;
        auto [p, e] = std::from_chars(s_.data() + i_, s_.data() + i_ + 4, r, 16);
        if (e != std::errc() || p != s_.data() + i_ + 4) return false;
        i_ += 4; return true;
    }
    static void utf8(std::string& o, unsigned c) {
        if (c < 0x80) o += char(c);
        else if (c < 0x800) { o += char(0xC0 | c >> 6); o += char(0x80 | (c & 63)); }
        else if (c < 0x10000) { o += char(0xE0 | c >> 12); o += char(0x80 | (c >> 6 & 63)); o += char(0x80 | (c & 63)); }
        else { o += char(0xF0 | c >> 18); o += char(0x80 | (c >> 12 & 63)); o += char(0x80 | (c >> 6 & 63)); o += char(0x80 | (c & 63)); }
    }
    bool cadena(std::string& o) {
        if (!come('"')) return false;
        while (i_ < s_.size()) {
            const char c = s_[i_++];
            if (c == '"') return true;
            if (static_cast<unsigned char>(c) < 0x20) return false;
            if (c != '\\') { o += c; continue; }
            if (i_ >= s_.size()) return false;
            switch (s_[i_++]) {
                case '"': o += '"'; break; case '\\': o += '\\'; break; case '/': o += '/'; break;
                case 'b': o += '\b'; break; case 'f': o += '\f'; break; case 'n': o += '\n'; break;
                case 'r': o += '\r'; break; case 't': o += '\t'; break;
                case 'u': {
                    unsigned a, b;
                    if (!hex4(a)) return false;
                    if (a >= 0xD800 && a < 0xDC00) {
                        if (!literal("\\u") || !hex4(b) || b < 0xDC00 || b > 0xDFFF) return false;
                        a = 0x10000 + ((a - 0xD800) << 10) + (b - 0xDC00);
                    } else if (a >= 0xDC00 && a < 0xE000) return false;
                    utf8(o, a); break;
                }
                default: return false;
            }
        }
        return false;
    }
    bool valor(Valor& v, int nivel) {
        if (nivel > 32) return false;
        blancos();
        if (i_ >= s_.size()) return false;
        const char c = s_[i_];
        if (c == '{') {
            ++i_; v.tipo = Valor::Objeto;
            if (come('}')) return true;
            do { std::string k; Valor x; if (!cadena(k) || !come(':') || !valor(x, nivel + 1)) return false; v.poner(k, std::move(x)); } while (come(','));
            return come('}');
        }
        if (c == '[') {
            ++i_; v.tipo = Valor::Lista;
            if (come(']')) return true;
            do { Valor x; if (!valor(x, nivel + 1)) return false; v.lista.push_back(std::move(x)); } while (come(','));
            return come(']');
        }
        if (c == '"') { v.tipo = Valor::Texto; return cadena(v.texto); }
        if (c == 't') { v = Valor(true); return literal("true"); }
        if (c == 'f') { v = Valor(false); return literal("false"); }
        if (c == 'n') { v = Valor(); return literal("null"); }
        if (c != '-' && (c < '0' || c > '9')) return false;
        v.tipo = Valor::Numero;
        auto [p, e] = std::from_chars(s_.data() + i_, s_.data() + s_.size(), v.numero);
        if (e != std::errc() || !std::isfinite(v.numero)) return false;
        i_ = p - s_.data(); return true;
    }
};

inline void escribirTexto(std::string& o, std::string_view s) {
    o += '"';
    for (const char c : s) {
        if (c == '"' || c == '\\') { o += '\\'; o += c; }
        else if (c == '\n') o += "\\n";
        else if (c == '\t') o += "\\t";
        else if (static_cast<unsigned char>(c) < 0x20) { constexpr char h[] = "0123456789abcdef"; o += "\\u00"; o += h[c >> 4]; o += h[c & 15]; }
        else o += c;
    }
    o += '"';
}

inline void escribir(std::string& o, const Valor& v, int nivel = 0) {
    const std::string sangria(size_t(nivel + 1) * 2, ' '), cierre(size_t(nivel) * 2, ' ');
    switch (v.tipo) {
        case Valor::Nulo: o += "null"; break;
        case Valor::Logico: o += v.logico ? "true" : "false"; break;
        case Valor::Numero: { char b[32]; auto r = std::to_chars(b, b + sizeof b, v.numero); o.append(b, r.ptr); break; }
        case Valor::Texto: escribirTexto(o, v.texto); break;
        case Valor::Lista:
            if (v.lista.empty()) { o += "[]"; break; }
            o += "[\n";
            for (size_t i = 0; i < v.lista.size(); ++i) { o += sangria; escribir(o, v.lista[i], nivel + 1); o += i + 1 < v.lista.size() ? ",\n" : "\n"; }
            o += cierre + "]"; break;
        case Valor::Objeto:
            if (v.objeto.empty()) { o += "{}"; break; }
            o += "{\n";
            for (size_t i = 0; i < v.objeto.size(); ++i) { o += sangria; escribirTexto(o, v.objeto[i].first); o += ": "; escribir(o, v.objeto[i].second, nivel + 1); o += i + 1 < v.objeto.size() ? ",\n" : "\n"; }
            o += cierre + "}"; break;
    }
}

} // namespace json
