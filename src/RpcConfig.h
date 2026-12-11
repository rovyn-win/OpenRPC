#ifndef OPENRPC_CONFIG_H
#define OPENRPC_CONFIG_H
#include "RpcCore.h"
namespace OpenRpc {
class ConfigCursor {
public:
    Span text; size_t pos; bool valid;
    explicit ConfigCursor(Span s) : text(s), pos(0), valid(s.data && s.size <= MaxConfig) {
        if (valid && s.size >= 3 && (unsigned char)s.data[0] == 0xef &&
            (unsigned char)s.data[1] == 0xbb && (unsigned char)s.data[2] == 0xbf) pos = 3;
    }
    bool Skip() {
        while (valid && pos < text.size) {
            char c = text.data[pos];
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') { ++pos; continue; }
            if (c == '/' && pos + 1 < text.size && text.data[pos+1] == '/') {
                pos += 2; while (pos < text.size && text.data[pos] != '\n') ++pos; continue;
            }
            if (c == '/' && pos + 1 < text.size && text.data[pos+1] == '*') {
                pos += 2;
                while (pos + 1 < text.size && !(text.data[pos] == '*' && text.data[pos+1] == '/')) ++pos;
                if (pos + 1 >= text.size) { valid = false; return false; }
                pos += 2; continue;
            }
            return true;
        }
        return false;
    }
    // Moves to the next quote. Anything else is ignored, as in JRPC2.
    bool Next() {
        while (Skip()) { if (text.data[pos] == '"') return true; ++pos; }
        return false;
    }
    bool Quoted(Span& out) {
        if (!Skip() || text.data[pos] != '"') return false;
        size_t start = ++pos;
        while (pos < text.size) {
            if (text.data[pos] == '"') { out = Span(text.data + start, pos++ - start); return true; }
            if (text.data[pos] == '\r' || text.data[pos] == '\n') break;
            ++pos;
        }
        return false;
    }
};
inline bool ConfigSection(Span file, const char* name, Span& out) {
    ConfigCursor c(file);
    while (c.Next()) {
        Span key;
        if (!c.Quoted(key)) continue;
        if (!c.Skip() || file.data[c.pos] != '{') continue;
        size_t start = ++c.pos; unsigned depth = 1;
        while (depth && c.Skip()) {
            char ch = file.data[c.pos];
            if (ch == '"') { Span ignored; c.Quoted(ignored); }
            else {
                ++c.pos;
                if (ch == '{' && ++depth > 8) return false;
                if (ch == '}') --depth;
            }
        }
        if (depth || !c.valid) return false;
        if (Equal(key, name)) { out = Span(file.data + start, c.pos - start - 1); return true; }
    }
    return false;
}
inline bool ConfigValue(Span section, const char* name, Span& out) {
    ConfigCursor c(section);
    while (c.Next()) {
        Span key, value;
        if (!c.Quoted(key)) continue;
        if (!c.Skip() || section.data[c.pos] != '=') continue;
        ++c.pos;
        if (!c.Skip()) return false;
        if (section.data[c.pos] == '"') { if (!c.Quoted(value)) continue; }
        else {
            size_t start = c.pos;
            while (c.pos < section.size && section.data[c.pos] != '\r' && section.data[c.pos] != '\n' && section.data[c.pos] != '}' &&
                !(section.data[c.pos] == '/' && c.pos + 1 < section.size && (section.data[c.pos+1] == '/' || section.data[c.pos+1] == '*'))) ++c.pos;
            size_t end = c.pos;
            while (end > start && (section.data[end-1] == ' ' || section.data[end-1] == '\t')) --end;
            value = Span(section.data + start, end - start);
        }
        if (Equal(key, name)) { out = value; return true; }
    }
    return false;
}
inline bool ConfigString(Span section, const char* name, char* out, size_t capacity) {
    Span value;
    if (!out || !capacity || !ConfigValue(section, name, value) || value.size >= capacity) return false;
    for (size_t i = 0; i < value.size; ++i) if (value.data[i] == '\r' || value.data[i] == '\n' || !value.data[i]) return false;
    memcpy(out, value.data, value.size); out[value.size] = 0; return true;
}
inline bool ConfigBool(Span section, const char* name, bool& out) {
    Span value;
    if (!ConfigValue(section, name, value)) return false;
    // JRPC2 looks for the word true and takes anything else as false.
    out = Equal(value, "1");
    for (size_t i = 0; i + 4 <= value.size; ++i) if (Equal(Span(value.data + i, 4), "true")) out = true;
    return true;
}
}
#endif
