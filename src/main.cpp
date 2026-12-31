// winshun-steam — Win顺 resident C++ plugin.
// Keyword/default queries, localized names, local icons, localized status
// rows, launch action and the defaultSearch setting. No external dependencies
// except the Win32 API and winshun.h.

#include "winshun.h"

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace steamgames {

using winshun::Item;
using winshun::Items;
using winshun::Json;
using JsonObject = Json::Object;
using JsonArray = Json::Array;

// ---------------------------------------------------------------------------
// Small string helpers

static bool startsWith(const std::string& s, const std::string& prefix)
{
    return s.size() >= prefix.size() && s.compare(0, prefix.size(), prefix) == 0;
}

static bool endsWith(const std::string& s, const std::string& suffix)
{
    return s.size() >= suffix.size() && s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
}

static bool contains(const std::string& s, const std::string& part)
{
    return !part.empty() && s.find(part) != std::string::npos;
}

static std::string lowerAscii(std::string s)
{
    for (char& c : s) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return s;
}

static bool equalsLowerAscii(const std::string& a, const std::string& b)
{
    return lowerAscii(a) == lowerAscii(b);
}

static bool startsWithLowerAscii(const std::string& s, const std::string& prefix)
{
    return lowerAscii(s.substr(0, prefix.size())) == lowerAscii(prefix);
}

static bool endsWithLowerAscii(const std::string& s, const std::string& suffix)
{
    return s.size() >= suffix.size() && lowerAscii(s.substr(s.size() - suffix.size())) == lowerAscii(suffix);
}

static std::string trimAscii(const std::string& s)
{
    std::size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) ++a;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) --b;
    return s.substr(a, b - a);
}

static bool allDigits(const std::string& s)
{
    if (s.empty()) return false;
    for (char c : s) {
        if (c < '0' || c > '9') return false;
    }
    return true;
}

static std::string replaceAll(std::string s, const std::string& from, const std::string& to)
{
    if (from.empty()) return s;
    std::size_t at = 0;
    while ((at = s.find(from, at)) != std::string::npos) {
        s.replace(at, from.size(), to);
        at += to.size();
    }
    return s;
}

// JS RegExp `\s` used by the old implementation; all inputs here are already
// NFKC-normalized and lower-cased, so ordinary Unicode spaces dominate.
static bool isWideSpace(wchar_t c)
{
    WORD type = 0;
    if (::GetStringTypeW(CT_CTYPE1, &c, 1, &type)) return (type & C1_SPACE) != 0;
    return c == L' ' || c == L'\t' || c == L'\r' || c == L'\n' || c == 0x00A0 || c == 0x3000;
}

static std::size_t codepointCount(const std::string& utf8)
{
    if (utf8.empty()) return 0;
    const std::wstring w = winshun::wide(utf8);
    std::size_t count = 0;
    for (std::size_t i = 0; i < w.size(); ++i) {
        ++count;
        if (w[i] >= 0xD800 && w[i] <= 0xDBFF && i + 1 < w.size() && w[i + 1] >= 0xDC00 && w[i + 1] <= 0xDFFF) ++i;
    }
    return count;
}

static bool isCjkCodepoint(uint32_t cp)
{
    return (cp >= 0x3400 && cp <= 0x9FFF) || (cp >= 0xF900 && cp <= 0xFAFF)
        || (cp >= 0x20000 && cp <= 0x2FA1F) || (cp >= 0x3040 && cp <= 0x30FF)
        || (cp >= 0x31F0 && cp <= 0x31FF) || (cp >= 0xAC00 && cp <= 0xD7AF)
        || (cp >= 0x1100 && cp <= 0x11FF) || (cp >= 0x3130 && cp <= 0x318F);
}

static bool containsCjk(const std::string& utf8)
{
    if (utf8.empty()) return false;
    const std::wstring w = winshun::wide(utf8);
    for (std::size_t i = 0; i < w.size(); ++i) {
        uint32_t cp = w[i];
        if (w[i] >= 0xD800 && w[i] <= 0xDBFF && i + 1 < w.size() && w[i + 1] >= 0xDC00 && w[i + 1] <= 0xDFFF) {
            cp = 0x10000 + ((static_cast<uint32_t>(w[i]) - 0xD800) << 10) + (static_cast<uint32_t>(w[i + 1]) - 0xDC00);
            ++i;
        }
        if (isCjkCodepoint(cp)) return true;
    }
    return false;
}

// ---------------------------------------------------------------------------
// Unicode normalization, lower-casing and classification

using NormalizeStringFn = int (WINAPI*)(int, const wchar_t*, int, wchar_t*, int);

static NormalizeStringFn normalizeStringFn()
{
    static NormalizeStringFn fn = [] {
        HMODULE module = ::LoadLibraryExW(L"Normaliz.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        return module ? reinterpret_cast<NormalizeStringFn>(::GetProcAddress(module, "NormalizeString")) : nullptr;
    }();
    return fn;
}

// NFKC, then invariant lower-case, then collapse all Unicode whitespace to a
// single ASCII space and trim. Returns UTF-8.
static std::string normalizeText(const std::string& utf8)
{
    if (utf8.empty()) return {};
    std::wstring source = winshun::wide(utf8);
    if (source.empty()) return {};
    std::wstring normalized;
    if (NormalizeStringFn fn = normalizeStringFn()) {
        int cap = static_cast<int>(source.size() * 2 + 32);
        for (int attempt = 0; attempt < 12; ++attempt) {
            normalized.assign(static_cast<std::size_t>(std::max(cap, 1)), L'\0');
            ::SetLastError(0);
            const int n = fn(5 /* NormalizationKC */, source.data(), static_cast<int>(source.size()),
                normalized.data(), static_cast<int>(normalized.size()));
            if (n > 0) {
                normalized.resize(static_cast<std::size_t>(n));
                break;
            }
            if (n == 0) {
                normalized.clear();
                break;
            }
            const DWORD error = ::GetLastError();
            if (error != ERROR_INSUFFICIENT_BUFFER) {
                normalized = source;
                break;
            }
            cap = std::max(cap * 2, -n + 2);
            normalized = source;
        }
        if (normalized.empty()) normalized = source;
    } else {
        normalized = source;
    }

    const int need = ::LCMapStringEx(LOCALE_NAME_INVARIANT, LCMAP_LOWERCASE, normalized.data(),
        static_cast<int>(normalized.size()), nullptr, 0, nullptr, nullptr, 0);
    if (need > 0) {
        std::wstring lower(static_cast<std::size_t>(need), L'\0');
        const int got = ::LCMapStringEx(LOCALE_NAME_INVARIANT, LCMAP_LOWERCASE, normalized.data(),
            static_cast<int>(normalized.size()), lower.data(), need, nullptr, nullptr, 0);
        if (got > 0) {
            lower.resize(static_cast<std::size_t>(got));
            normalized.swap(lower);
        }
    }

    std::wstring collapsed;
    collapsed.reserve(normalized.size());
    bool pendingSpace = false;
    for (wchar_t c : normalized) {
        if (isWideSpace(c)) {
            if (!collapsed.empty()) pendingSpace = true;
            continue;
        }
        if (pendingSpace) {
            collapsed.push_back(L' ');
            pendingSpace = false;
        }
        collapsed.push_back(c);
    }
    while (!collapsed.empty() && collapsed.back() == L' ') collapsed.pop_back();
    return winshun::utf8(collapsed);
}

struct TextParts {
    std::string normalized;
    std::string compact;
    std::vector<std::string> words;
    std::string initials;
};

static bool utf16AlnumAt(const std::wstring& w, const std::vector<WORD>& types, std::size_t i, std::size_t& width)
{
    width = 1;
    if (w[i] >= 0xD800 && w[i] <= 0xDBFF && i + 1 < w.size() && w[i + 1] >= 0xDC00 && w[i + 1] <= 0xDFFF) {
        width = 2;
        return true;
    }
    if (w[i] >= 0xDC00 && w[i] <= 0xDFFF) return false;
    return i < types.size() && (types[i] & (C1_ALPHA | C1_DIGIT)) != 0;
}

static void classifyWide(const std::wstring& w, std::vector<WORD>& types)
{
    types.assign(w.size(), 0);
    if (!w.empty()) {
        if (!::GetStringTypeW(CT_CTYPE1, w.data(), static_cast<int>(w.size()), types.data())) {
            std::fill(types.begin(), types.end(), 0);
        }
    }
}

static TextParts analyzeText(const std::string& value)
{
    TextParts parts;
    parts.normalized = normalizeText(value);
    if (parts.normalized.empty()) return parts;
    const std::wstring w = winshun::wide(parts.normalized);
    std::vector<WORD> types;
    classifyWide(w, types);

    std::size_t i = 0;
    std::wstring compactWide;
    while (i < w.size()) {
        std::size_t width = 1;
        if (!utf16AlnumAt(w, types, i, width)) {
            ++i;
            continue;
        }
        const std::size_t start = i;
        while (i < w.size()) {
            std::size_t step = 1;
            if (!utf16AlnumAt(w, types, i, step)) break;
            i += step;
        }
        const std::wstring word = w.substr(start, i - start);
        compactWide += word;
        parts.words.push_back(winshun::utf8(word));
        if (!parts.initials.empty() || true) {
            std::size_t firstWidth = 1;
            if (word.size() >= 2 && word[0] >= 0xD800 && word[0] <= 0xDBFF && word[1] >= 0xDC00 && word[1] <= 0xDFFF) firstWidth = 2;
            parts.initials += winshun::utf8(word.substr(0, firstWidth));
        }
    }
    parts.compact = winshun::utf8(compactWide);
    return parts;
}

static std::string compactText(const std::string& value)
{
    return analyzeText(value).compact;
}

static std::vector<std::string> splitSpaces(const std::string& text)
{
    std::vector<std::string> out;
    std::size_t start = 0;
    while (start < text.size()) {
        const std::size_t end = text.find(' ', start);
        const std::size_t stop = end == std::string::npos ? text.size() : end;
        if (stop > start) out.push_back(text.substr(start, stop - start));
        if (end == std::string::npos) break;
        start = stop + 1;
    }
    return out;
}

// ---------------------------------------------------------------------------
// Paths and files (all strings crossing the protocol are UTF-8)

struct FileInfo {
    bool exists = false;
    bool isDirectory = false;
    std::uint64_t size = 0;
    std::uint64_t mtime = 0;
};

static FileInfo fileInfo(const std::string& utf8Path)
{
    FileInfo info;
    if (utf8Path.empty()) return info;
    WIN32_FILE_ATTRIBUTE_DATA data {};
    if (!::GetFileAttributesExW(winshun::wide(utf8Path).c_str(), GetFileExInfoStandard, &data)) return info;
    info.exists = true;
    info.isDirectory = (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
    info.size = (static_cast<std::uint64_t>(data.nFileSizeHigh) << 32) | data.nFileSizeLow;
    info.mtime = (static_cast<std::uint64_t>(data.ftLastWriteTime.dwHighDateTime) << 32) | data.ftLastWriteTime.dwLowDateTime;
    return info;
}

static bool isDirectory(const std::string& path)
{
    const FileInfo info = fileInfo(path);
    return info.exists && info.isDirectory;
}

static bool isFile(const std::string& path)
{
    const FileInfo info = fileInfo(path);
    return info.exists && !info.isDirectory;
}

static std::string normalizeWindowsPath(std::string raw)
{
    raw = trimAscii(raw);
    if (!raw.empty() && raw.front() == '"' && raw.back() == '"' && raw.size() >= 2) raw = trimAscii(raw.substr(1, raw.size() - 2));
    if (raw.empty()) return {};
    std::wstring w = winshun::wide(raw);
    for (wchar_t& c : w) {
        if (c == L'/') c = L'\\';
    }
    const bool unc = w.size() >= 2 && w[0] == L'\\' && w[1] == L'\\';
    std::wstring collapsed;
    collapsed.reserve(w.size());
    if (unc) {
        collapsed += L"\\\\";
        std::size_t i = 2;
        while (i < w.size() && w[i] == L'\\') ++i;
        for (; i < w.size(); ++i) {
            if (w[i] == L'\\' && !collapsed.empty() && collapsed.back() == L'\\') continue;
            collapsed.push_back(w[i]);
        }
    } else {
        for (wchar_t c : w) {
            if (c == L'\\' && !collapsed.empty() && collapsed.back() == L'\\') continue;
            collapsed.push_back(c);
        }
    }
    std::wstring normalized = std::filesystem::path(collapsed).lexically_normal().wstring();
    while (normalized.size() > 3 && normalized.back() == L'\\') normalized.pop_back();
    if (normalized.size() == 3) {
        if (normalized[1] == L':') {
            // keep "C:\"
        } else if (normalized.back() == L'\\') {
            while (normalized.size() > 1 && normalized.back() == L'\\' && !(normalized.size() == 2 && normalized[0] == L'\\')) normalized.pop_back();
        }
    }
    if (normalized.size() == 2 && normalized[1] == L':') normalized.push_back(L'\\');
    if (normalized.size() >= 2 && normalized[1] == L':' && normalized[0] >= L'a' && normalized[0] <= L'z') {
        normalized[0] = static_cast<wchar_t>(normalized[0] - L'a' + L'A');
    }
    return winshun::utf8(normalized);
}

static std::string joinPath(const std::string& base, const std::string& child)
{
    if (base.empty()) return normalizeWindowsPath(child);
    if (child.empty()) return normalizeWindowsPath(base);
    const std::wstring w = (std::filesystem::path(winshun::wide(base)) / winshun::wide(child)).wstring();
    return normalizeWindowsPath(winshun::utf8(w));
}

static std::string pathDirname(const std::string& path)
{
    if (path.empty()) return {};
    return winshun::utf8(std::filesystem::path(winshun::wide(path)).parent_path().wstring());
}

static std::string pathBasename(const std::string& path)
{
    if (path.empty()) return {};
    return winshun::utf8(std::filesystem::path(winshun::wide(path)).filename().wstring());
}

static std::vector<std::string> listDirectory(const std::string& dir)
{
    std::vector<std::string> names;
    if (dir.empty()) return names;
    WIN32_FIND_DATAW data {};
    const std::string pattern = joinPath(dir, "*");
    HANDLE handle = ::FindFirstFileW(winshun::wide(pattern).c_str(), &data);
    if (handle == INVALID_HANDLE_VALUE) return names;
    do {
        const std::wstring name = data.cFileName;
        if (name == L"." || name == L"..") continue;
        names.push_back(winshun::utf8(name));
    } while (::FindNextFileW(handle, &data));
    ::FindClose(handle);
    return names;
}

static bool readTextFile(const std::string& path, std::string& out, std::string* error = nullptr)
{
    out.clear();
    HANDLE handle = ::CreateFileW(winshun::wide(path).c_str(), GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE) {
        if (error) *error = "error " + std::to_string(::GetLastError());
        return false;
    }
    char buffer[32 * 1024];
    DWORD got = 0;
    for (;;) {
        if (!::ReadFile(handle, buffer, sizeof buffer, &got, nullptr)) {
            if (error) *error = "error " + std::to_string(::GetLastError());
            ::CloseHandle(handle);
            out.clear();
            return false;
        }
        if (got == 0) break;
        out.append(buffer, got);
        if (out.size() > 64 * 1024 * 1024) {
            if (error) *error = "file is too large";
            ::CloseHandle(handle);
            out.clear();
            return false;
        }
    }
    ::CloseHandle(handle);
    return true;
}

// ---------------------------------------------------------------------------
// VDF (KeyValues) parser, a faithful port of the previous lib/vdf.js subset

struct VdfSyntaxError : std::runtime_error {
    int line;
    VdfSyntaxError(const std::string& message, int atLine)
        : std::runtime_error(atLine > 0 ? message + " (line " + std::to_string(atLine) + ")" : message)
        , line(atLine)
    {
    }
};

struct VdfValue {
    bool object = false;
    std::string string;
    std::vector<std::pair<std::string, VdfValue>> members;
};

struct VdfToken {
    char type = 0; // 's', '{', '}'
    std::string value;
    int line = 1;
};

static std::vector<VdfToken> tokenizeVdf(const std::string& text)
{
    std::vector<VdfToken> tokens;
    const std::size_t length = text.size();
    std::size_t i = 0;
    int line = 1;
    while (i < length) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        if (c == '\n') {
            ++line;
            ++i;
            continue;
        }
        if (c == ' ' || c == '\t' || c == '\r') {
            ++i;
            continue;
        }
        if (c == 0xEF && i + 2 < length && static_cast<unsigned char>(text[i + 1]) == 0xBB
            && static_cast<unsigned char>(text[i + 2]) == 0xBF) {
            i += 3;
            continue;
        }
        if (c == '/' && i + 1 < length && text[i + 1] == '/') {
            i += 2;
            while (i < length && text[i] != '\n') ++i;
            continue;
        }
        if (c == '{' || c == '}') {
            tokens.push_back({static_cast<char>(c), std::string(1, static_cast<char>(c)), line});
            ++i;
            continue;
        }
        if (c == '"') {
            const int startLine = line;
            std::string value;
            ++i;
            bool closed = false;
            while (i < length) {
                const char ch = text[i];
                if (ch == '"') {
                    ++i;
                    closed = true;
                    break;
                }
                if (ch == '\\' && i + 1 < length) {
                    const char next = text[i + 1];
                    if (next == 'n') value.push_back('\n');
                    else if (next == 't') value.push_back('\t');
                    else if (next == 'r') value.push_back('\r');
                    else if (next == '\\') value.push_back('\\');
                    else if (next == '"') value.push_back('"');
                    else value.push_back(next);
                    i += 2;
                    continue;
                }
                if (ch == '\n') {
                    ++line;
                    value.push_back('\n');
                    ++i;
                    continue;
                }
                value.push_back(ch);
                ++i;
            }
            if (!closed) throw VdfSyntaxError("unterminated quoted string", startLine);
            tokens.push_back({'s', std::move(value), startLine});
            continue;
        }
        const int startLine = line;
        std::string value;
        while (i < length) {
            const char ch = text[i];
            if (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n' || ch == '{' || ch == '}' || ch == '"') break;
            if (ch == '/' && i + 1 < length && text[i + 1] == '/') break;
            value.push_back(ch);
            ++i;
        }
        if (value.empty()) throw VdfSyntaxError("unexpected character", startLine);
        tokens.push_back({'s', std::move(value), startLine});
    }
    return tokens;
}

class VdfParser {
public:
    explicit VdfParser(std::vector<VdfToken> t)
        : tokens(std::move(t))
    {
    }
    VdfValue parse()
    {
        VdfValue root = parseObject(false);
        if (index != tokens.size()) throw VdfSyntaxError("unexpected trailing tokens", tokens[index].line);
        return root;
    }

private:
    VdfValue parseObject(bool expectClosing)
    {
        VdfValue object;
        object.object = true;
        while (index < tokens.size()) {
            const VdfToken& token = tokens[index];
            if (token.type == '}') {
                if (!expectClosing) throw VdfSyntaxError("unexpected }", token.line);
                ++index;
                return object;
            }
            if (token.type != 's') throw VdfSyntaxError(std::string("expected a key, got ") + token.type, token.line);
            const std::string key = token.value;
            const int keyLine = token.line;
            ++index;
            if (index >= tokens.size()) throw VdfSyntaxError("missing value for \"" + key + "\"", keyLine);
            const VdfToken& next = tokens[index];
            VdfValue value;
            if (next.type == '{') {
                ++index;
                value = parseObject(true);
            } else if (next.type == 's') {
                value.object = false;
                value.string = next.value;
                ++index;
            } else {
                throw VdfSyntaxError("unexpected } after \"" + key + "\"", next.line);
            }
            bool replaced = false;
            for (auto& member : object.members) {
                if (member.first == key) {
                    member.second = std::move(value);
                    replaced = true;
                    break;
                }
            }
            if (!replaced) object.members.emplace_back(key, std::move(value));
        }
        if (expectClosing) throw VdfSyntaxError("unterminated object", tokens.empty() ? 1 : tokens.back().line);
        return object;
    }

    std::vector<VdfToken> tokens;
    std::size_t index = 0;
};

static VdfValue parseVdf(const std::string& text)
{
    return VdfParser(tokenizeVdf(text)).parse();
}

// Standard binary KeyValues (shortcuts.vdf): typed key/value pairs, objects
// opened with 0x00 and closed with 0x08. Appinfo uses a separate string-table
// format, so it has its own reader later in this file.
class BinaryVdfParser {
public:
    explicit BinaryVdfParser(const std::string& bytes)
        : bytes_(bytes)
    {
    }

    bool parse(VdfValue& root)
    {
        root = VdfValue {};
        root.object = true;
        while (pos_ < bytes_.size()) {
            std::uint8_t type = 0;
            if (!readByte(type)) return false;
            if (type == 0x08) return true;
            std::string key;
            if (!cstring(key) || !readMember(type, std::move(key), root)) return false;
        }
        return true;
    }

private:
    bool readByte(std::uint8_t& out)
    {
        if (pos_ >= bytes_.size()) return false;
        out = static_cast<std::uint8_t>(bytes_[pos_++]);
        return true;
    }

    bool readU32(std::uint32_t& out)
    {
        if (pos_ + 4 > bytes_.size()) return false;
        out = static_cast<std::uint32_t>(static_cast<unsigned char>(bytes_[pos_]))
            | (static_cast<std::uint32_t>(static_cast<unsigned char>(bytes_[pos_ + 1])) << 8)
            | (static_cast<std::uint32_t>(static_cast<unsigned char>(bytes_[pos_ + 2])) << 16)
            | (static_cast<std::uint32_t>(static_cast<unsigned char>(bytes_[pos_ + 3])) << 24);
        pos_ += 4;
        return true;
    }

    bool cstring(std::string& out)
    {
        const std::size_t end = bytes_.find('\0', pos_);
        if (end == std::string::npos) return false;
        out = bytes_.substr(pos_, end - pos_);
        pos_ = end + 1;
        return true;
    }

    bool skip(std::size_t count)
    {
        if (pos_ + count > bytes_.size()) return false;
        pos_ += count;
        return true;
    }

    bool skipWideString()
    {
        while (pos_ + 1 < bytes_.size()) {
            const bool terminator = bytes_[pos_] == '\0' && bytes_[pos_ + 1] == '\0';
            pos_ += 2;
            if (terminator) return true;
        }
        return false;
    }

    static void put(VdfValue& object, const std::string& key, VdfValue value)
    {
        const std::string lower = lowerAscii(key);
        for (auto& member : object.members) {
            if (lowerAscii(member.first) == lower) {
                member.second = std::move(value);
                return;
            }
        }
        object.members.emplace_back(key, std::move(value));
    }

    bool readMember(std::uint8_t type, std::string key, VdfValue& parent)
    {
        if (type == 0x00) {
            VdfValue child;
            if (!readObject(child)) return false;
            put(parent, key, std::move(child));
            return true;
        }
        if (type == 0x01) {
            std::string value;
            if (!cstring(value)) return false;
            VdfValue child;
            child.string = std::move(value);
            put(parent, key, std::move(child));
            return true;
        }
        if (type == 0x02) {
            std::uint32_t value = 0;
            if (!readU32(value)) return false;
            VdfValue child;
            child.string = std::to_string(value);
            put(parent, key, std::move(child));
            return true;
        }
        if (type == 0x03 || type == 0x04 || type == 0x06) return skip(4);
        if (type == 0x07 || type == 0x0A) return skip(8);
        if (type == 0x05) return skipWideString();
        return false;
    }

    bool readObject(VdfValue& object)
    {
        object = VdfValue {};
        object.object = true;
        while (pos_ < bytes_.size()) {
            std::uint8_t type = 0;
            if (!readByte(type)) return false;
            if (type == 0x08) return true;
            std::string key;
            if (!cstring(key) || !readMember(type, std::move(key), object)) return false;
        }
        return false;
    }

    const std::string& bytes_;
    std::size_t pos_ = 0;
};

static bool parseBinaryVdf(const std::string& bytes, VdfValue& root)
{
    return BinaryVdfParser(bytes).parse(root);
}

static VdfValue* findKey(VdfValue& object, const std::string& name)
{
    if (!object.object) return nullptr;
    const std::string lower = lowerAscii(name);
    for (auto& member : object.members) {
        if (lowerAscii(member.first) == lower) return &member.second;
    }
    return nullptr;
}

static const VdfValue* findKey(const VdfValue& object, const std::string& name)
{
    if (!object.object) return nullptr;
    const std::string lower = lowerAscii(name);
    for (const auto& member : object.members) {
        if (lowerAscii(member.first) == lower) return &member.second;
    }
    return nullptr;
}

static std::string vdfString(const VdfValue* value)
{
    return value && !value->object ? value->string : std::string();
}

static std::vector<std::string> extractLibraryPaths(const VdfValue& tree)
{
    const VdfValue* container = findKey(tree, "libraryfolders");
    if (!container || !container->object) throw std::runtime_error("missing libraryfolders section");
    std::vector<std::string> paths;
    for (const auto& member : container->members) {
        if (!member.second.object) {
            if (allDigits(member.first) && !trimAscii(member.second.string).empty()) paths.push_back(member.second.string);
        } else {
            const std::string path = trimAscii(vdfString(findKey(member.second, "path")));
            if (!path.empty()) paths.push_back(path);
        }
    }
    return paths;
}

// ---------------------------------------------------------------------------
// Localized messages and formatting

static std::string pickLocale(const std::string& locale)
{
    if (locale.empty()) return "zh";
    return startsWith(lowerAscii(locale), "zh") ? "zh" : "en";
}

static const std::map<std::string, std::map<std::string, std::string>>& gameMessages()
{
    static const std::map<std::string, std::map<std::string, std::string>> messages = {
        {"zh", {
            {"noGamesTitle", "没有找到已安装的游戏"},
            {"noGamesSubtitle", "已扫描 {sources} 个游戏来源，但没有发现可启动的已安装游戏。"},
            {"noMatchTitle", "没有匹配 “{query}” 的游戏"},
            {"noMatchSubtitle", "已搜索 {count} 个已安装游戏，可输入游戏名、AppID、首字母缩写或本地化名称。"},
            {"loadingTitle", "正在建立游戏索引"},
            {"loadingSubtitle", "首次扫描在后台进行；完成后会自动刷新结果，不会拖慢 Win顺。"},
            {"refreshingTitle", "正在重新扫描游戏"},
            {"refreshingSubtitle", "索引完成后会自动刷新当前列表。"},
            {"invalidQueryTitle", "无效的查询"},
            {"invalidQuerySubtitle", "查询内容格式不正确，未读取游戏数据。"},
            {"internalErrorTitle", "搜索游戏时出错"},
            {"internalErrorSubtitle", "未能完成查询：{detail}"},
            {"shortcut", "非 Steam 快捷方式"},
            {"incomplete", "安装未完成"},
            {"actionUnknown", "不支持的操作，未启动任何游戏。"},
            {"actionInvalid", "无法启动：这一行缺少有效的游戏标识，请重新搜索后再试。"},
            {"actionNotInstalled", "无法启动：AppID {appId} 当前不在已安装的游戏列表中。"},
            {"actionTargetMissing", "无法启动“{name}”：启动目标不存在，请刷新游戏列表或重新安装。"},
            {"actionLoading", "游戏索引尚未完成，请稍后再试。"},
        }},
        {"en", {
            {"noGamesTitle", "No installed games found"},
            {"noGamesSubtitle", "Scanned {sources} game sources, but no launchable installed game was found."},
            {"noMatchTitle", "No game matches “{query}”"},
            {"noMatchSubtitle", "Searched {count} installed games. Try a name, an AppID, initials, or a localized title."},
            {"loadingTitle", "Building the game index"},
            {"loadingSubtitle", "The first scan runs in the background. Results refresh automatically when it finishes."},
            {"refreshingTitle", "Rescanning games"},
            {"refreshingSubtitle", "The visible list refreshes automatically when the index is ready."},
            {"invalidQueryTitle", "Invalid query"},
            {"invalidQuerySubtitle", "The query was not in the expected format, so game data was not read."},
            {"internalErrorTitle", "Error while searching games"},
            {"internalErrorSubtitle", "The query could not be completed: {detail}"},
            {"shortcut", "Non-Steam shortcut"},
            {"incomplete", "installation incomplete"},
            {"actionUnknown", "Unsupported action; no game was launched."},
            {"actionInvalid", "Cannot launch: this row has no valid game identifier. Search again and retry."},
            {"actionNotInstalled", "Cannot launch: AppID {appId} is not in the installed game list."},
            {"actionTargetMissing", "Cannot launch “{name}”: the launch target is missing. Rescan games or reinstall it."},
            {"actionLoading", "The game index is still building. Please try again in a moment."},
        }},
    };
    return messages;
}

static std::string formatMessage(const std::string& lang, const std::string& key, const std::map<std::string, std::string>& vars = {})
{
    const auto& messages = gameMessages();
    auto table = messages.find(lang);
    if (table == messages.end()) table = messages.find("zh");
    auto value = table->second.find(key);
    std::string text = value == table->second.end() ? key : value->second;
    for (const auto& [name, replacement] : vars) {
        const std::string needle = "{" + name + "}";
        text = replaceAll(std::move(text), needle, replacement);
    }
    return text;
}

// Control characters become spaces, runs of whitespace collapse, and the
// result is clipped by UTF-16 units at maxLength (with an ellipsis).
static std::string toOneLine(const std::string& value, std::size_t maxLength = 160)
{
    const std::wstring w = winshun::wide(value);
    std::wstring clean;
    clean.reserve(w.size());
    bool pendingSpace = false;
    for (wchar_t c : w) {
        if (c < 0x20 || c == 0x7F || isWideSpace(c)) {
            if (!clean.empty()) pendingSpace = true;
            continue;
        }
        if (pendingSpace) {
            clean.push_back(L' ');
            pendingSpace = false;
        }
        clean.push_back(c);
    }
    if (clean.size() > maxLength) {
        std::size_t cut = maxLength > 0 ? maxLength - 1 : 0;
        if (cut > 0 && clean[cut - 1] >= 0xD800 && clean[cut - 1] <= 0xDBFF) --cut;
        clean.resize(cut);
        clean.push_back(0x2026);
    }
    return winshun::utf8(clean);
}

static std::string sanitizeName(const std::string& value)
{
    return toOneLine(value, std::numeric_limits<std::size_t>::max() / 2);
}

static std::optional<std::uint64_t> parseNonNegative(const std::string& raw)
{
    const std::string text = trimAscii(raw);
    if (!allDigits(text)) return std::nullopt;
    try {
        std::size_t used = 0;
        const unsigned long long value = std::stoull(text, &used, 10);
        if (used != text.size() || value > 9007199254740991ULL) return std::nullopt;
        return static_cast<std::uint64_t>(value);
    } catch (...) {
        return std::nullopt;
    }
}

static std::string normalizeAppId(const std::string& raw)
{
    std::string text = trimAscii(raw);
    if (text.empty() || text.size() > 20 || !allDigits(text)) return {};
    std::size_t first = text.find_first_not_of('0');
    if (first == std::string::npos) return {};
    text = text.substr(first);
    try {
        std::size_t used = 0;
        const unsigned long long value = std::stoull(text, &used, 10);
        if (used != text.size() || value == 0) return {};
        return std::to_string(value);
    } catch (...) {
        return {};
    }
}

static std::string steamLaunchUrl(const std::string& appId)
{
    return "steam://rungameid/" + appId;
}

// ---------------------------------------------------------------------------
// Game data, discovery and loading

struct Game {
    std::string appId;
    std::string name;
    std::string manifestName;
    std::string installDir;
    std::string libraryRoot;
    std::string manifestPath;
    std::string executablePath;
    std::string customIconPath;
    std::uint64_t appIdNum = 0;
    bool shortcut = false;
    bool incomplete = false;
    std::string source = "steam";
    std::string launchUrl;
    std::string launchPath;
    std::string launchArgs;
    std::string iconSpec;
    std::string discoveryPath;
    std::string iconRaw;
    std::vector<std::string> offerIds;
    std::vector<std::string> aliases;
};

struct LoadResult {
    std::string error;
    std::string detail;
    std::string root;
    std::vector<std::string> libraries;
    std::vector<std::string> missingLibraries;
    std::vector<Game> games;
    std::vector<std::string> manifestErrors;
};

static std::string steamAppsDir(const std::string& libraryRoot)
{
    const std::string root = normalizeWindowsPath(libraryRoot);
    if (root.empty()) return {};
    if (equalsLowerAscii(pathBasename(root), "steamapps")) return root;
    return joinPath(root, "steamapps");
}

static bool parseManifestFilename(const std::string& filename, std::string& appId)
{
    const std::string lower = lowerAscii(filename);
    if (!startsWith(lower, "appmanifest_") || !endsWith(lower, ".acf")) return false;
    const std::string digits = filename.substr(12, filename.size() - 12 - 4);
    appId = normalizeAppId(digits);
    return !appId.empty();
}

static Game parseManifest(const std::string& text, const std::string& filename, const std::string& libraryRoot,
    const std::string& manifestPath)
{
    const VdfValue tree = parseVdf(text);
    const VdfValue* state = findKey(tree, "AppState");
    if (!state || !state->object) throw std::runtime_error("missing AppState section");

    std::string fileAppId;
    parseManifestFilename(filename, fileAppId);
    std::string appId = normalizeAppId(vdfString(findKey(*state, "appid")));
    if (appId.empty()) appId = fileAppId;
    if (appId.empty()) throw std::runtime_error("missing or invalid appid");

    const std::string name = sanitizeName(vdfString(findKey(*state, "name")));
    if (name.empty()) throw std::runtime_error("missing name");

    Game game;
    game.appId = appId;
    try {
        game.appIdNum = std::stoull(appId);
    } catch (...) {
        throw std::runtime_error("missing or invalid appid");
    }
    game.name = name;
    game.manifestName = name;
    const std::optional<std::uint64_t> flags = parseNonNegative(vdfString(findKey(*state, "StateFlags")));
    game.incomplete = flags.has_value() && ((*flags & 4ULL) == 0);
    game.installDir = trimAscii(vdfString(findKey(*state, "installdir")));
    game.libraryRoot = normalizeWindowsPath(libraryRoot);
    game.manifestPath = manifestPath;
    return game;
}

// ---- Steam non-Steam shortcuts (userdata/<id>/config/shortcuts.vdf) -------

static bool isAbsoluteWindowsPath(const std::string& path)
{
    return (path.size() >= 2 && path[1] == ':')
        || (path.size() >= 2 && path[0] == '\\' && path[1] == '\\');
}

static std::string resolveShortcutPath(const std::string& raw, const std::string& startDir)
{
    std::string path = normalizeWindowsPath(raw);
    if (path.empty()) return {};
    if (!isAbsoluteWindowsPath(path) && !startDir.empty()) path = joinPath(startDir, path);
    return path;
}

static std::string shortcutExecutablePath(const std::string& raw, const std::string& startDir)
{
    const std::string text = trimAscii(raw);
    if (text.empty()) return {};
    std::string path = text;
    if (text.front() == '"') {
        const std::size_t close = text.find('"', 1);
        if (close == std::string::npos) return {};
        path = text.substr(1, close - 1);
    } else if (!isFile(resolveShortcutPath(text, startDir))) {
        const std::size_t space = text.find_first_of(" \t");
        if (space != std::string::npos) path = text.substr(0, space);
    }
    return resolveShortcutPath(path, startDir);
}

static std::vector<Game> parseShortcutsFile(const std::string& bytes, const std::string& filePath)
{
    VdfValue root;
    if (!parseBinaryVdf(bytes, root)) throw std::runtime_error("invalid binary VDF");
    const VdfValue* container = findKey(root, "shortcuts");
    if (!container || !container->object) throw std::runtime_error("missing shortcuts section");

    std::vector<Game> games;
    for (const auto& member : container->members) {
        if (!member.second.object) continue;
        const VdfValue& entry = member.second;
        const auto hidden = parseNonNegative(vdfString(findKey(entry, "IsHidden")));
        if (hidden && *hidden != 0) continue;

        const auto appId32 = parseNonNegative(vdfString(findKey(entry, "appid")));
        if (!appId32 || *appId32 == 0 || *appId32 > 0xFFFFFFFFULL) continue;
        const std::uint64_t launchId = (*appId32 << 32) | 0x02000000ULL;

        const std::string startDir = normalizeWindowsPath(vdfString(findKey(entry, "StartDir")));
        const std::string executablePath = shortcutExecutablePath(vdfString(findKey(entry, "Exe")), startDir);
        const std::string iconPath = resolveShortcutPath(vdfString(findKey(entry, "icon")), startDir);

        std::string name = sanitizeName(vdfString(findKey(entry, "AppName")));
        if (name.empty() && !executablePath.empty()) {
            name = pathBasename(executablePath);
            if (endsWithLowerAscii(name, ".exe") && name.size() > 4) name.resize(name.size() - 4);
            name = sanitizeName(name);
        }
        if (name.empty()) continue;

        Game game;
        game.appId = std::to_string(launchId);
        game.appIdNum = launchId;
        game.name = name;
        game.manifestName = name;
        game.manifestPath = filePath;
        game.executablePath = executablePath;
        game.customIconPath = iconPath;
        game.shortcut = true;
        games.push_back(std::move(game));
    }
    return games;
}

// ---- registry / environment discovery

static std::optional<Json> registryFixture()
{
    const std::string file = trimAscii(winshun::env("GAMES_REGISTRY_FIXTURE"));
    if (file.empty()) return std::nullopt;
    std::string text;
    if (!readTextFile(file, text)) return std::nullopt;
    return Json::parse(text);
}

static std::string registryRootName(HKEY root)
{
    return root == HKEY_CURRENT_USER ? "HKCU" : "HKLM";
}

static bool registryValue(HKEY root, const wchar_t* subkey, const wchar_t* value, std::string& out)
{
    const auto fixture = registryFixture();
    if (fixture && fixture->isObject()) {
        const std::string full = registryRootName(root) + "\\" + winshun::utf8(subkey);
        for (const auto& [key, values] : fixture->toObject()) {
            if (!equalsLowerAscii(key, full) || !values.isObject()) continue;
            for (const auto& [name, fixtureValue] : values.toObject()) {
                if (!equalsLowerAscii(name, winshun::utf8(value))) continue;
                if (fixtureValue.isString()) out = fixtureValue.toString();
                else if (fixtureValue.isNumber()) out = std::to_string(fixtureValue.toInt());
                else continue;
                return !trimAscii(out).empty();
            }
        }
        return false;
    }
    DWORD bytes = 0;
    const DWORD flags = RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ;
    if (::RegGetValueW(root, subkey, value, flags, nullptr, nullptr, &bytes) != ERROR_SUCCESS || bytes < sizeof(wchar_t)) return false;
    std::wstring buffer(bytes / sizeof(wchar_t), L'\0');
    if (::RegGetValueW(root, subkey, value, flags, nullptr, buffer.data(), &bytes) != ERROR_SUCCESS) return false;
    while (!buffer.empty() && buffer.back() == L'\0') buffer.pop_back();
    out = winshun::utf8(buffer);
    return !trimAscii(out).empty();
}

struct RegistryEntry {
    std::string path;
    std::map<std::string, std::string> values;
};

static std::string regValueCI(const RegistryEntry& entry, std::initializer_list<const char*> names)
{
    for (const char* wanted : names) {
        const std::string lower = lowerAscii(wanted);
        for (const auto& [name, value] : entry.values) {
            if (lowerAscii(name) == lower && !trimAscii(value).empty()) return trimAscii(value);
        }
    }
    return {};
}

static std::string expandEnvironment(const std::wstring& value)
{
    if (value.empty()) return {};
    const DWORD needed = ::ExpandEnvironmentStringsW(value.c_str(), nullptr, 0);
    if (needed == 0) return winshun::utf8(value);
    std::wstring expanded(static_cast<std::size_t>(needed), L'\0');
    const DWORD written = ::ExpandEnvironmentStringsW(value.c_str(), expanded.data(), needed);
    if (written == 0 || written > needed) return winshun::utf8(value);
    expanded.resize(std::max<std::size_t>(0, written - 1));
    return winshun::utf8(expanded);
}

static void enumerateRegistryKey(HKEY key, const std::wstring& relative, const std::string& display,
    std::vector<RegistryEntry>& entries, int depth, const std::atomic_bool* canceled)
{
    if (depth > 8 || entries.size() > 20000 || (canceled && canceled->load())) return;
    RegistryEntry entry;
    entry.path = display;

    DWORD valueCount = 0;
    DWORD maxValueName = 0;
    DWORD maxValueData = 0;
    if (::RegQueryInfoKeyW(key, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, &valueCount,
            &maxValueName, &maxValueData, nullptr, nullptr) == ERROR_SUCCESS) {
        for (DWORD index = 0; index < valueCount && entries.size() <= 20000; ++index) {
            if (canceled && canceled->load()) break;
            std::wstring name;
            name.resize(static_cast<std::size_t>(maxValueName) + 2);
            DWORD nameLength = static_cast<DWORD>(name.size());
            DWORD type = 0;
            const DWORD cap = std::min<DWORD>(maxValueData + 4, 1024 * 1024);
            std::vector<BYTE> data(cap > 0 ? cap : 4, 0);
            DWORD dataLength = static_cast<DWORD>(data.size());
            LONG result = ::RegEnumValueW(key, index, name.data(), &nameLength, nullptr, &type, data.data(), &dataLength);
            if (result == ERROR_MORE_DATA) {
                data.assign(std::min<DWORD>(maxValueData + 1024, 4 * 1024 * 1024), 0);
                dataLength = static_cast<DWORD>(data.size());
                result = ::RegEnumValueW(key, index, name.data(), &nameLength, nullptr, &type, data.data(), &dataLength);
            }
            if (result != ERROR_SUCCESS) continue;
            if (type != REG_SZ && type != REG_EXPAND_SZ) continue;
            name.resize(nameLength);
            std::wstring text(reinterpret_cast<const wchar_t*>(data.data()), dataLength / sizeof(wchar_t));
            while (!text.empty() && text.back() == L'\0') text.pop_back();
            entry.values[winshun::utf8(name)] = type == REG_EXPAND_SZ ? expandEnvironment(text) : winshun::utf8(text);
        }
    }
    entries.push_back(std::move(entry));

    DWORD subkeyCount = 0;
    DWORD maxSubkeyName = 0;
    if (::RegQueryInfoKeyW(key, nullptr, nullptr, nullptr, &subkeyCount, &maxSubkeyName, nullptr, nullptr,
            nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) {
        return;
    }
    for (DWORD index = 0; index < subkeyCount && entries.size() <= 20000; ++index) {
        if (canceled && canceled->load()) return;
        std::wstring child;
        child.resize(static_cast<std::size_t>(maxSubkeyName) + 2);
        DWORD childLength = static_cast<DWORD>(child.size());
        if (::RegEnumKeyExW(key, index, child.data(), &childLength, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) continue;
        child.resize(childLength);
        HKEY childKey = nullptr;
        if (::RegOpenKeyExW(key, child.c_str(), 0, KEY_READ, &childKey) != ERROR_SUCCESS) continue;
        const std::wstring childRelative = relative.empty() ? child : relative + L"\\" + child;
        const std::string childDisplay = entry.path + "\\" + winshun::utf8(child);
        enumerateRegistryKey(childKey, childRelative, childDisplay, entries, depth + 1, canceled);
        ::RegCloseKey(childKey);
    }
}

static std::vector<RegistryEntry> registryTree(HKEY root, const wchar_t* subkey, const std::atomic_bool* canceled = nullptr)
{
    std::vector<RegistryEntry> entries;
    if (!subkey) return entries;
    if (const auto fixture = registryFixture(); fixture && fixture->isObject()) {
        const std::string prefix = registryRootName(root) + "\\" + winshun::utf8(subkey);
        const std::string prefixLower = lowerAscii(prefix);
        for (const auto& [key, values] : fixture->toObject()) {
            const std::string keyLower = lowerAscii(key);
            if (keyLower != prefixLower && !startsWith(keyLower, prefixLower + "\\")) continue;
            RegistryEntry entry;
            entry.path = key;
            if (values.isObject()) {
                for (const auto& [name, value] : values.toObject()) {
                    if (value.isString()) entry.values[name] = value.toString();
                    else if (value.isNumber()) entry.values[name] = std::to_string(value.toInt());
                }
            }
            entries.push_back(std::move(entry));
        }
        std::sort(entries.begin(), entries.end(), [](const RegistryEntry& left, const RegistryEntry& right) {
            return left.path < right.path;
        });
        return entries;
    }
    HKEY key = nullptr;
    if (::RegOpenKeyExW(root, subkey, 0, KEY_READ, &key) != ERROR_SUCCESS) return entries;
    const std::string display = std::string(root == HKEY_CURRENT_USER ? "HKCU\\" : "HKLM\\") + winshun::utf8(subkey);
    enumerateRegistryKey(key, subkey, display, entries, 0, canceled);
    ::RegCloseKey(key);
    return entries;
}

static std::string registryValueSpec(const std::string& specification)
{
    std::wstring spec = winshun::wide(specification);
    for (wchar_t& c : spec) {
        if (c == L'/') c = L'\\';
    }
    std::wstring lower = spec;
    for (wchar_t& c : lower) {
        if (c >= L'A' && c <= L'Z') c = static_cast<wchar_t>(c - L'A' + L'a');
    }
    HKEY root = nullptr;
    std::wstring rest;
    if (lower.rfind(L"hkey_local_machine\\", 0) == 0) {
        root = HKEY_LOCAL_MACHINE;
        rest = spec.substr(19);
    } else if (lower.rfind(L"hkey_current_user\\", 0) == 0) {
        root = HKEY_CURRENT_USER;
        rest = spec.substr(18);
    } else if (lower.rfind(L"hklm\\", 0) == 0) {
        root = HKEY_LOCAL_MACHINE;
        rest = spec.substr(5);
    } else if (lower.rfind(L"hkcu\\", 0) == 0) {
        root = HKEY_CURRENT_USER;
        rest = spec.substr(5);
    } else {
        return {};
    }
    while (!rest.empty() && rest.back() == L'\\') rest.pop_back();
    const std::size_t slash = rest.rfind(L'\\');
    if (slash == std::wstring::npos || slash + 1 >= rest.size()) return {};
    std::string value;
    if (!registryValue(root, rest.substr(0, slash).c_str(), rest.substr(slash + 1).c_str(), value)) return {};
    return trimAscii(value);
}

static std::vector<std::string> defaultRegistryPaths()
{
    std::vector<std::string> found;
    std::string value;
    if (registryValue(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath", value) && !trimAscii(value).empty()) found.push_back(value);
    value.clear();
    if (registryValue(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamExe", value) && !trimAscii(value).empty()) found.push_back(value);
    value.clear();
    if (registryValue(HKEY_LOCAL_MACHINE, L"SOFTWARE\\WOW6432Node\\Valve\\Steam", L"InstallPath", value) && !trimAscii(value).empty()) found.push_back(value);
    value.clear();
    if (registryValue(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Valve\\Steam", L"InstallPath", value) && !trimAscii(value).empty()) found.push_back(value);
    return found;
}

static std::vector<std::string> defaultCandidatePaths()
{
    std::vector<std::string> candidates;
    std::string pf86 = winshun::env("ProgramFiles(x86)");
    std::string pf = winshun::env("ProgramFiles");
    std::string systemDrive = winshun::env("SystemDrive");
    if (pf86.empty()) pf86 = "C:\\Program Files (x86)";
    if (pf.empty()) pf = "C:\\Program Files";
    if (systemDrive.empty()) systemDrive = "C:";
    candidates.push_back(pf86 + "\\Steam");
    candidates.push_back(pf + "\\Steam");
    candidates.push_back(systemDrive + "\\Program Files (x86)\\Steam");
    candidates.push_back(systemDrive + "\\Program Files\\Steam");
    return candidates;
}

static std::string discoverSteamRoot()
{
    std::vector<std::string> ordered;
    const std::string overrideRoot = winshun::env("STEAM_GAMES_ROOT");
    if (!trimAscii(overrideRoot).empty()) {
        ordered.push_back(overrideRoot);
    } else {
        const std::vector<std::string> registry = defaultRegistryPaths();
        ordered.insert(ordered.end(), registry.begin(), registry.end());
        const std::vector<std::string> fallback = defaultCandidatePaths();
        ordered.insert(ordered.end(), fallback.begin(), fallback.end());
    }
    std::set<std::string> seen;
    for (const std::string& raw : ordered) {
        std::string trimmed = trimAscii(raw);
        if (!trimmed.empty() && trimmed.front() == '"' && trimmed.back() == '"' && trimmed.size() >= 2) {
            trimmed = trimAscii(trimmed.substr(1, trimmed.size() - 2));
        }
        if (endsWithLowerAscii(trimmed, ".exe")) {
            const std::string parent = pathDirname(normalizeWindowsPath(trimmed));
            if (!parent.empty()) trimmed = parent;
        }
        const std::string candidate = normalizeWindowsPath(trimmed);
        if (candidate.empty()) continue;
        const std::string key = lowerAscii(candidate);
        if (!seen.insert(key).second) continue;
        if (!isDirectory(candidate)) continue;
        if (isDirectory(steamAppsDir(candidate)) || isFile(joinPath(candidate, "steam.exe"))) return candidate;
    }
    return {};
}

// ---- local game icons (main executable heuristic)

static bool isHelperDirectory(const std::string& name)
{
    static const std::set<std::string> helpers = {
        "_commonredist", "commonredist", "redist", "redistributables", "support", "installer",
        "installers", "directx", "dotnet", "easyanticheat", "battleye", "anticheat", "anti-cheat",
    };
    return helpers.count(lowerAscii(name)) != 0;
}

static bool isHelperExecutable(const std::string& name)
{
    const std::string n = lowerAscii(name);
    if (startsWith(n, "unins") || startsWith(n, "uninstall") || startsWith(n, "setup")) return true;
    if (contains(n, "installer") || startsWith(n, "epiconlineservices")) return true;
    if (startsWith(n, "vc_redist") || startsWith(n, "vcredist") || startsWith(n, "dxsetup")
        || startsWith(n, "dotnet") || startsWith(n, "redist")) return true;
    if (startsWith(n, "crashhandler") || startsWith(n, "crashreport") || startsWith(n, "crashpad")
        || startsWith(n, "unitycrashhandler")) return true;
    if (startsWith(n, "steamerrorreporter") || startsWith(n, "steamservice")) return true;
    if (endsWith(n, "updater") || n == "update" || n == "start_protected_game") return true;
    if (startsWith(n, "goldminer") && contains(n, "guard")) return true;
    if (startsWith(n, "battleye") || startsWith(n, "easyanticheat")) return true;
    return false;
}

static int executableMatchScore(const std::string& executableBase, const TextParts& gameParts, const TextParts& installParts)
{
    const TextParts base = analyzeText(executableBase);
    if (base.compact.empty()) return 0;
    int best = 0;
    for (const TextParts* target : {&gameParts, &installParts}) {
        if (target->compact.empty()) continue;
        if (base.compact == target->compact) best = std::max(best, 10000);
        if (codepointCount(target->initials) >= 2 && base.compact == target->initials) best = std::max(best, 9000);
        if (target->compact.size() >= 4 && base.compact.size() >= 4
            && (startsWith(base.compact, target->compact) || startsWith(target->compact, base.compact))) {
            best = std::max(best, 6000);
        }
        const std::string firstWord = target->words.empty() ? std::string() : target->words.front();
        if (codepointCount(firstWord) >= 3 && startsWith(base.compact, firstWord)) best = std::max(best, 4000);
    }
    return best;
}

struct ExecutableChoice {
    bool found = false;
    std::string path;
    std::uint64_t size = 0;
    int depth = 0;
    int rank = 0;
};

static ExecutableChoice findGameExecutable(const std::string& gameDir, const Game& game)
{
    ExecutableChoice best;
    if (!isDirectory(gameDir)) return best;
    std::vector<std::pair<std::string, int>> pending;
    pending.emplace_back(gameDir, 0);
    const TextParts gameParts = analyzeText(game.manifestName.empty() ? game.name : game.manifestName);
    const TextParts installParts = analyzeText(game.installDir);
    int directories = 0;
    int files = 0;
    while (!pending.empty() && directories < 400) {
        auto [dir, depth] = pending.back();
        pending.pop_back();
        ++directories;
        WIN32_FIND_DATAW data {};
        const std::string pattern = joinPath(dir, "*");
        HANDLE handle = ::FindFirstFileW(winshun::wide(pattern).c_str(), &data);
        if (handle == INVALID_HANDLE_VALUE) continue;
        do {
            const std::wstring wname = data.cFileName;
            if (wname == L"." || wname == L"..") continue;
            const std::string name = winshun::utf8(wname);
            const std::string full = joinPath(dir, name);
            if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                if (depth < 3 && (data.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) == 0 && !isHelperDirectory(name)) {
                    pending.emplace_back(full, depth + 1);
                }
                continue;
            }
            if (files >= 4000) continue;
            if (!endsWithLowerAscii(name, ".exe")) continue;
            ++files;
            const std::string base = name.substr(0, name.size() - 4);
            if (isHelperExecutable(base)) continue;
            std::uint64_t size = (static_cast<std::uint64_t>(data.nFileSizeHigh) << 32) | data.nFileSizeLow;
            const int rank = std::max(executableMatchScore(base, gameParts, installParts), 0) - depth * 300;
            const bool better = !best.found || rank > best.rank
                || (rank == best.rank && size > best.size)
                || (rank == best.rank && size == best.size && depth < best.depth)
                || (rank == best.rank && size == best.size && depth == best.depth && lowerAscii(full) < lowerAscii(best.path));
            if (better) {
                best.found = true;
                best.path = full;
                best.size = size;
                best.depth = depth;
                best.rank = rank;
            }
        } while (::FindNextFileW(handle, &data));
        ::FindClose(handle);
    }
    return best;
}

static std::string gameIconSpec(const Game& game)
{
    if (game.shortcut) {
        if (!game.executablePath.empty() && isFile(game.executablePath)) return "file:" + game.executablePath;
        if (!game.customIconPath.empty() && isFile(game.customIconPath)) return "file:" + game.customIconPath;
        return {};
    }
    if (game.libraryRoot.empty() || game.installDir.empty()) return {};
    const std::string commonRoot = normalizeWindowsPath(joinPath(joinPath(game.libraryRoot, "steamapps"), "common"));
    if (commonRoot.empty()) return {};
    const std::string gameDir = normalizeWindowsPath(joinPath(commonRoot, game.installDir));
    if (gameDir.empty()) return {};
    const std::string rootLower = lowerAscii(commonRoot);
    const std::string dirLower = lowerAscii(gameDir);
    if (dirLower != rootLower && !startsWith(dirLower, rootLower + "\\")) return {};
    const ExecutableChoice executable = findGameExecutable(gameDir, game);
    return executable.found ? "file:" + executable.path : std::string();
}

// ---- Steam appinfo shard parser (localized names) -------------------------
//
// Modern Steam stores appinfo in appcache/appinfo/appinfo_XX.vdf shards
// (version 42). Each shard has an index, a string table shared by its binary
// VDFs, and the data entries. Only `common.name` and
// `common.name_localized.<language>` are needed here.

struct AppInfoEntry {
    std::string commonName;
    std::map<std::string, std::string> localized;
};

static bool readU32LE(const std::string& bytes, std::size_t offset, std::uint32_t& out)
{
    if (offset + 4 > bytes.size()) return false;
    out = static_cast<std::uint32_t>(static_cast<unsigned char>(bytes[offset]))
        | (static_cast<std::uint32_t>(static_cast<unsigned char>(bytes[offset + 1])) << 8)
        | (static_cast<std::uint32_t>(static_cast<unsigned char>(bytes[offset + 2])) << 16)
        | (static_cast<std::uint32_t>(static_cast<unsigned char>(bytes[offset + 3])) << 24);
    return true;
}

class BinaryVdfReader {
public:
    BinaryVdfReader(const std::string& data, std::size_t start, std::size_t end)
        : data_(data)
        , pos_(start)
        , end_(std::min(end, data.size()))
    {
    }

    bool u8(std::uint8_t& out)
    {
        if (pos_ >= end_) return false;
        out = static_cast<std::uint8_t>(data_[pos_++]);
        return true;
    }

    bool u32(std::uint32_t& out)
    {
        if (pos_ + 4 > end_) return false;
        out = static_cast<std::uint32_t>(static_cast<unsigned char>(data_[pos_]))
            | (static_cast<std::uint32_t>(static_cast<unsigned char>(data_[pos_ + 1])) << 8)
            | (static_cast<std::uint32_t>(static_cast<unsigned char>(data_[pos_ + 2])) << 16)
            | (static_cast<std::uint32_t>(static_cast<unsigned char>(data_[pos_ + 3])) << 24);
        pos_ += 4;
        return true;
    }

    bool skip(std::size_t count)
    {
        if (pos_ + count > end_) return false;
        pos_ += count;
        return true;
    }

    bool cstring(std::string& out)
    {
        for (std::size_t i = pos_; i < end_; ++i) {
            if (data_[i] == '\0') {
                out.assign(data_, pos_, i - pos_);
                pos_ = i + 1;
                return true;
            }
        }
        return false;
    }

private:
    const std::string& data_;
    std::size_t pos_;
    std::size_t end_;
};

static bool skipBinaryVdfValue(BinaryVdfReader& reader, std::uint8_t type, int depth)
{
    if (depth > 64) return false;
    switch (type) {
    case 0: { // nested object
        for (;;) {
            std::uint8_t childType = 0;
            if (!reader.u8(childType)) return false;
            if (childType == 8) return true;
            std::uint32_t keyIndex = 0;
            if (!reader.u32(keyIndex)) return false;
            if (!skipBinaryVdfValue(reader, childType, depth + 1)) return false;
        }
    }
    case 1: { // string
        std::string value;
        return reader.cstring(value);
    }
    case 2: case 3: case 4: case 6:
        return reader.skip(4);
    case 7: case 10:
        return reader.skip(8);
    default:
        return false;
    }
}

static bool parseCommonVdf(BinaryVdfReader& reader, const std::vector<std::string>& strings, AppInfoEntry& out)
{
    for (;;) {
        std::uint8_t type = 0;
        if (!reader.u8(type)) return false;
        if (type == 8) return true;
        std::uint32_t keyIndex = 0;
        if (!reader.u32(keyIndex) || keyIndex >= strings.size()) return false;
        const std::string& key = strings[keyIndex];
        if (key == "name" && type == 1) {
            std::string name;
            if (!reader.cstring(name)) return false;
            out.commonName = name;
        } else if (key == "name_localized" && type == 0) {
            for (;;) {
                std::uint8_t languageType = 0;
                if (!reader.u8(languageType)) return false;
                if (languageType == 8) break;
                std::uint32_t languageIndex = 0;
                if (!reader.u32(languageIndex) || languageIndex >= strings.size()) return false;
                if (languageType == 1) {
                    std::string localized;
                    if (!reader.cstring(localized)) return false;
                    out.localized[strings[languageIndex]] = localized;
                } else if (!skipBinaryVdfValue(reader, languageType, 1)) {
                    return false;
                }
            }
        } else if (!skipBinaryVdfValue(reader, type, 1)) {
            return false;
        }
    }
}

static bool parseAppInfoVdf(const std::string& bytes, std::size_t start, std::size_t end,
    const std::vector<std::string>& strings, AppInfoEntry& out)
{
    BinaryVdfReader reader(bytes, start, end);
    std::uint8_t rootType = 0;
    std::uint32_t rootKey = 0;
    if (!reader.u8(rootType) || rootType != 0 || !reader.u32(rootKey)) return false;
    for (;;) {
        std::uint8_t type = 0;
        if (!reader.u8(type)) return false;
        if (type == 8) return false;
        std::uint32_t keyIndex = 0;
        if (!reader.u32(keyIndex) || keyIndex >= strings.size()) return false;
        if (strings[keyIndex] == "common" && type == 0) return parseCommonVdf(reader, strings, out);
        if (!skipBinaryVdfValue(reader, type, 1)) return false;
    }
}

static std::uint8_t appInfoShardIndex(std::uint32_t appId)
{
    std::uint32_t h = appId;
    h ^= h >> 16;
    h *= 0x85EBCA6Bu;
    h ^= h >> 13;
    h *= 0xC2B2AE35u;
    h ^= h >> 16;
    return static_cast<std::uint8_t>(h & 0xFFu);
}

static std::map<std::uint32_t, AppInfoEntry> parseAppInfoShard(const std::string& bytes)
{
    std::map<std::uint32_t, AppInfoEntry> apps;
    if (bytes.size() < 44) return apps;
    std::uint32_t magic = 0, universe = 0, shardIndex = 0, shardCount = 0, appCount = 0;
    std::uint32_t indexSize = 0, stringCount = 0, stringTableSize = 0, dataSize = 0;
    if (!readU32LE(bytes, 0, magic) || magic != 0x0756442Au) return apps;
    if (!readU32LE(bytes, 4, universe) || !readU32LE(bytes, 8, shardIndex) || !readU32LE(bytes, 12, shardCount)
        || !readU32LE(bytes, 16, appCount) || !readU32LE(bytes, 20, indexSize) || !readU32LE(bytes, 24, stringCount)
        || !readU32LE(bytes, 28, stringTableSize) || !readU32LE(bytes, 32, dataSize)) {
        return apps;
    }
    const std::size_t indexStart = 44;
    const std::size_t indexEnd = indexStart + indexSize;
    const std::size_t stringStart = indexEnd;
    const std::size_t stringEnd = stringStart + stringTableSize;
    const std::size_t dataStart = stringEnd;
    if (indexEnd > bytes.size() || stringEnd > bytes.size() || dataStart + dataSize > bytes.size()) return apps;

    std::vector<std::string> strings;
    strings.reserve(stringCount);
    BinaryVdfReader stringReader(bytes, stringStart, stringEnd);
    for (std::uint32_t i = 0; i < stringCount; ++i) {
        std::string value;
        if (!stringReader.cstring(value)) {
            strings.clear();
            return apps;
        }
        strings.push_back(std::move(value));
    }

    std::size_t entry = indexStart;
    for (std::uint32_t i = 0; i < appCount; ++i) {
        if (entry + 16 > indexEnd) break;
        std::uint32_t appId = 0, dataOffset = 0, dataEntrySize = 0, summarySize = 0;
        if (!readU32LE(bytes, entry, appId) || !readU32LE(bytes, entry + 4, dataOffset)
            || !readU32LE(bytes, entry + 8, dataEntrySize) || !readU32LE(bytes, entry + 12, summarySize)) {
            break;
        }
        const std::size_t nextEntry = entry + 16 + summarySize;
        if (nextEntry > indexEnd || nextEntry <= entry) break;
        const std::size_t dataPos = dataStart + dataOffset;
        if (dataEntrySize >= 20 && dataPos + dataEntrySize <= bytes.size()) {
            AppInfoEntry parsed;
            if (parseAppInfoVdf(bytes, dataPos + 20, dataPos + dataEntrySize, strings, parsed)
                && (!parsed.commonName.empty() || !parsed.localized.empty())) {
                apps[appId] = std::move(parsed);
            }
        }
        entry = nextEntry;
    }
    return apps;
}

// Steam keeps the client's display language in this registry value. It is
// independent of Win顺's own UI locale. The environment override is for tests
// and portable setups.
static std::string steamDisplayLanguage()
{
    const std::string overrideLanguage = lowerAscii(trimAscii(winshun::env("STEAM_GAMES_LANGUAGE")));
    if (!overrideLanguage.empty()) return overrideLanguage;
    std::string language;
    if (registryValue(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"Language", language)
        && !trimAscii(language).empty()) {
        return lowerAscii(trimAscii(language));
    }
    if (registryValue(HKEY_CURRENT_USER, L"Software\\Valve\\Steam\\steamglobal", L"Language", language)
        && !trimAscii(language).empty()) {
        return lowerAscii(trimAscii(language));
    }
    return "english";
}

// ---- Steam library loader

class SteamService {
public:
    LoadResult load()
    {
        LoadResult result;
        const std::string root = findRoot();
        if (root.empty()) {
            result.error = "steam-not-found";
            return result;
        }
        result.root = root;
        try {
            result = loadLibrary(root);
        } catch (const std::exception& err) {
            result.error = err.what();
            result.root = root;
        }
        if (result.error == "steamapps-missing") {
            rootChecked_ = false;
            rootCache_.clear();
        }
        if (!result.missingLibraries.empty()) {
            std::string joined;
            for (const std::string& path : result.missingLibraries) {
                if (!joined.empty()) joined += ", ";
                joined += path;
            }
            logOnce("missing:" + joined, "skipping unavailable Steam libraries: " + joined);
        }
        for (const std::string& error : result.manifestErrors) {
            logOnce("manifest:" + error, "skipping " + error);
        }
        return result;
    }

    std::string iconFor(const Game& game)
    {
        std::string key = game.manifestPath + "|" + game.libraryRoot + "|" + game.installDir + "|" + game.appId
            + "|" + game.executablePath + "|" + game.customIconPath;
        if (game.shortcut) {
            const FileInfo executableInfo = fileInfo(game.executablePath);
            const FileInfo iconInfo = fileInfo(game.customIconPath);
            key += "|" + std::to_string(executableInfo.mtime) + ":" + std::to_string(executableInfo.size)
                + "|" + std::to_string(iconInfo.mtime) + ":" + std::to_string(iconInfo.size);
        }
        auto found = iconCache_.find(key);
        if (found != iconCache_.end()) return found->second;
        std::string spec;
        try {
            spec = gameIconSpec(game);
        } catch (const std::exception& err) {
            logOnce("icon:" + game.appId + ":" + err.what(), "could not find an icon for " + game.name + ": " + err.what());
        }
        iconCache_[key] = spec;
        return spec;
    }

private:
    struct ManifestCacheEntry {
        std::uint64_t mtime = 0;
        std::uint64_t size = 0;
        bool ok = false;
        Game game;
        std::string error;
    };

    struct ShortcutFileCache {
        bool parsed = false;
        std::uint64_t mtime = 0;
        std::uint64_t size = 0;
        std::vector<Game> games;
        std::string error;
    };

    std::string findRoot()
    {
        const std::uint64_t now = ::GetTickCount64();
        if (rootChecked_ && now - rootCheckedAt_ < 5000) return rootCache_;
        rootCache_ = discoverSteamRoot();
        rootCheckedAt_ = now;
        rootChecked_ = true;
        if (!rootCache_.empty()) logOnce("root:" + rootCache_, "Steam root: " + rootCache_);
        return rootCache_;
    }

    void logOnce(const std::string& key, const std::string& text)
    {
        if (!logged_.insert(key).second) return;
        winshun::debug("[games] " + text);
    }

    struct AppInfoShardCache {
        bool parsed = false;
        std::uint64_t mtime = 0;
        std::uint64_t size = 0;
        std::map<std::uint32_t, AppInfoEntry> apps;
    };

    const AppInfoEntry* appInfoEntry(const std::string& appIdText, const std::string& root)
    {
        std::uint32_t appId = 0;
        try {
            const unsigned long value = std::stoul(appIdText);
            if (value > 0xFFFFFFFFUL) return nullptr;
            appId = static_cast<std::uint32_t>(value);
        } catch (...) {
            return nullptr;
        }
        char filename[48];
        const std::uint8_t shard = appInfoShardIndex(appId);
        std::snprintf(filename, sizeof filename, "appinfo_%02x.vdf", static_cast<unsigned>(shard));
        const std::string path = joinPath(joinPath(joinPath(root, "appcache"), "appinfo"), filename);
        const FileInfo info = fileInfo(path);
        if (!info.exists || info.isDirectory) return nullptr;
        AppInfoShardCache& cache = appInfoCache_[path];
        if (!cache.parsed || cache.mtime != info.mtime || cache.size != info.size) {
            cache.parsed = true;
            cache.mtime = info.mtime;
            cache.size = info.size;
            cache.apps.clear();
            std::string bytes;
            std::string readError;
            if (!readTextFile(path, bytes, &readError)) {
                logOnce("appinfo-read:" + path + ":" + readError, "could not read Steam appinfo " + path + " (" + readError + ")");
                return nullptr;
            }
            cache.apps = parseAppInfoShard(bytes);
            if (cache.apps.empty()) {
                logOnce("appinfo-parse:" + path, "could not parse localized names from Steam appinfo " + path);
            }
        }
        auto found = cache.apps.find(appId);
        return found == cache.apps.end() ? nullptr : &found->second;
    }

    void applyLocalizedNames(std::vector<Game>& games, const std::string& root)
    {
        if (games.empty()) return;
        const std::string language = steamDisplayLanguage();
        logOnce("steam-language:" + language, "Steam display language: " + language);
        for (Game& game : games) {
            if (game.shortcut) continue;
            const AppInfoEntry* info = appInfoEntry(game.appId, root);
            if (!info) continue;
            std::string display;
            std::set<std::string> seenAliases;
            if (!game.manifestName.empty()) seenAliases.insert(game.manifestName);
            seenAliases.insert(game.name);
            for (const auto& [locale, localized] : info->localized) {
                (void)locale;
                if (game.aliases.size() >= 16) break;
                const std::string alias = sanitizeName(localized);
                if (!alias.empty() && seenAliases.insert(alias).second) game.aliases.push_back(alias);
            }
            if (language != "english") {
                auto found = info->localized.find(language);
                if (found != info->localized.end() && !found->second.empty()) display = found->second;
            }
            if (display.empty()) display = info->commonName;
            if (display.empty()) continue;
            display = sanitizeName(display);
            if (!display.empty()) {
                if (display != game.name && seenAliases.insert(display).second && game.aliases.size() < 16) game.aliases.push_back(display);
                game.name = display;
            }
        }
    }

    void appendShortcuts(const std::string& root, std::set<std::string>& seenAppIds, LoadResult& result)
    {
        const std::string userdata = joinPath(root, "userdata");
        if (!isDirectory(userdata)) return;
        std::set<std::string> activeFiles;
        for (const std::string& user : listDirectory(userdata)) {
            const std::string userDir = joinPath(userdata, user);
            if (!isDirectory(userDir)) continue;
            const std::string path = joinPath(joinPath(userDir, "config"), "shortcuts.vdf");
            const FileInfo info = fileInfo(path);
            if (!info.exists || info.isDirectory) continue;
            activeFiles.insert(path);
            ShortcutFileCache& cache = shortcutCache_[path];
            if (!cache.parsed || cache.mtime != info.mtime || cache.size != info.size) {
                cache.parsed = true;
                cache.mtime = info.mtime;
                cache.size = info.size;
                cache.games.clear();
                cache.error.clear();
                std::string bytes;
                std::string readError;
                if (!readTextFile(path, bytes, &readError)) {
                    cache.error = readError.empty() ? "unreadable" : readError;
                } else {
                    try {
                        cache.games = parseShortcutsFile(bytes, path);
                    } catch (const std::exception& err) {
                        cache.error = err.what();
                    }
                }
            }
            if (!cache.error.empty()) {
                logOnce("shortcuts:" + path + ":" + cache.error, "skipping the shortcuts file " + path + ": " + cache.error);
                continue;
            }
            for (const Game& game : cache.games) {
                if (seenAppIds.insert(game.appId).second) result.games.push_back(game);
            }
        }
        for (auto it = shortcutCache_.begin(); it != shortcutCache_.end();) {
            if (activeFiles.count(it->first) == 0) it = shortcutCache_.erase(it);
            else ++it;
        }
    }

    LoadResult loadLibrary(const std::string& root)
    {
        LoadResult result;
        result.root = root;
        const std::string rootApps = steamAppsDir(root);
        if (root.empty() || !isDirectory(rootApps)) {
            result.error = "steamapps-missing";
            result.detail = rootApps.empty() ? root : rootApps;
            return result;
        }

        const std::string vdfPath = joinPath(rootApps, "libraryfolders.vdf");
        std::vector<std::string> listed {root};
        const FileInfo vdfInfo = fileInfo(vdfPath);
        if (vdfInfo.exists && !vdfInfo.isDirectory) {
            if (vdfFresh_ && vdfPath_ == vdfPath && vdfMtime_ == vdfInfo.mtime && vdfSize_ == vdfInfo.size) {
                if (!vdfError_.empty()) {
                    result.error = "libraryfolders-unreadable";
                    result.detail = vdfError_;
                    return result;
                }
                listed.insert(listed.end(), vdfPaths_.begin(), vdfPaths_.end());
            } else {
                std::string text;
                std::string readError;
                try {
                    if (!readTextFile(vdfPath, text, &readError)) throw std::runtime_error(readError.empty() ? "unreadable" : readError);
                    vdfPaths_ = extractLibraryPaths(parseVdf(text));
                    vdfError_.clear();
                } catch (const std::exception& err) {
                    vdfPaths_.clear();
                    vdfError_ = err.what();
                }
                vdfFresh_ = true;
                vdfPath_ = vdfPath;
                vdfMtime_ = vdfInfo.mtime;
                vdfSize_ = vdfInfo.size;
                if (!vdfError_.empty()) {
                    result.error = "libraryfolders-unreadable";
                    result.detail = vdfError_;
                    return result;
                }
                listed.insert(listed.end(), vdfPaths_.begin(), vdfPaths_.end());
            }
        } else if (vdfFresh_) {
            vdfFresh_ = false;
            vdfPaths_.clear();
            vdfError_.clear();
        }

        std::vector<std::string> libraries;
        std::set<std::string> seenLibraries;
        for (const std::string& rawPath : listed) {
            const std::string libRoot = normalizeWindowsPath(rawPath);
            if (libRoot.empty()) continue;
            const std::string key = lowerAscii(libRoot);
            if (!seenLibraries.insert(key).second) continue;
            if (isDirectory(steamAppsDir(libRoot))) libraries.push_back(libRoot);
            else result.missingLibraries.push_back(libRoot);
        }
        result.libraries = libraries;
        if (libraries.empty()) {
            result.error = "libraries-unavailable";
            return result;
        }

        std::set<std::string> activeManifests;
        std::set<std::string> seenAppIds;
        for (const std::string& libraryRoot : libraries) {
            const std::string appsDir = steamAppsDir(libraryRoot);
            std::vector<std::string> filenames;
            for (const std::string& name : listDirectory(appsDir)) {
                std::string appId;
                if (parseManifestFilename(name, appId)) filenames.push_back(name);
            }
            std::sort(filenames.begin(), filenames.end());
            for (const std::string& filename : filenames) {
                const std::string manifestPath = joinPath(appsDir, filename);
                activeManifests.insert(manifestPath);
                const FileInfo info = fileInfo(manifestPath);
                if (!info.exists || info.isDirectory) continue;
                auto found = manifestCache_.find(manifestPath);
                const bool fresh = found != manifestCache_.end() && found->second.mtime == info.mtime && found->second.size == info.size;
                if (!fresh) {
                    ManifestCacheEntry entry;
                    entry.mtime = info.mtime;
                    entry.size = info.size;
                    try {
                        std::string text;
                        std::string readError;
                        if (!readTextFile(manifestPath, text, &readError)) throw std::runtime_error(readError.empty() ? "unreadable" : readError);
                        entry.game = parseManifest(text, filename, libraryRoot, manifestPath);
                        entry.ok = true;
                    } catch (const std::exception& err) {
                        entry.ok = false;
                        entry.error = manifestPath + ": " + err.what();
                    }
                    manifestCache_[manifestPath] = std::move(entry);
                    found = manifestCache_.find(manifestPath);
                }
                if (found->second.ok) {
                    if (seenAppIds.insert(found->second.game.appId).second) result.games.push_back(found->second.game);
                } else if (!found->second.error.empty()) {
                    result.manifestErrors.push_back(found->second.error);
                }
            }
        }
        for (auto it = manifestCache_.begin(); it != manifestCache_.end();) {
            if (activeManifests.count(it->first) == 0) it = manifestCache_.erase(it);
            else ++it;
        }
        appendShortcuts(root, seenAppIds, result);
        applyLocalizedNames(result.games, root);
        if (result.games.empty()) result.error = "no-games";
        return result;
    }

    std::map<std::string, ManifestCacheEntry> manifestCache_;
    std::map<std::string, ShortcutFileCache> shortcutCache_;
    std::map<std::string, AppInfoShardCache> appInfoCache_;
    std::map<std::string, std::string> iconCache_;
    std::set<std::string> logged_;
    std::string rootCache_;
    std::uint64_t rootCheckedAt_ = 0;
    bool rootChecked_ = false;
    bool vdfFresh_ = false;
    std::string vdfPath_;
    std::uint64_t vdfMtime_ = 0;
    std::uint64_t vdfSize_ = 0;
    std::string vdfError_;
    std::vector<std::string> vdfPaths_;
};

#include "games_engine.h"

} // namespace steamgames

int main()
{
    steamgames::GamesPlugin plugin;
    return plugin.serve();
}
