#pragma once

// Multi-launcher index and Win32 discovery. Included by main.cpp inside the
// steamgames namespace, after the shared file/VDF/Steam helpers.

// ---------------------------------------------------------------------------
// Small generic helpers

static std::string envOr(const char* name, const std::string& fallback = {})
{
    const std::string value = trimAscii(winshun::env(name));
    return value.empty() ? fallback : value;
}

static std::string envPath(const char* name, const std::string& fallback = {})
{
    const std::string value = envOr(name);
    return value.empty() ? fallback : normalizeWindowsPath(value);
}

static std::string fileIconSpec(const std::string& path)
{
    if (path.empty()) return {};
    const std::string normalized = normalizeWindowsPath(path);
    return isFile(normalized) ? "file:" + normalized : std::string();
}

static void addAlias(Game& game, const std::string& raw, std::size_t limit = 16)
{
    const std::string alias = sanitizeName(raw);
    if (alias.empty() || game.aliases.size() >= limit) return;
    const std::string key = compactText(alias);
    if (key.empty()) return;
    if (key == compactText(game.name)) return;
    for (const std::string& existing : game.aliases) {
        if (compactText(existing) == key) return;
    }
    game.aliases.push_back(alias);
}

static std::string fileNameWithoutExtension(const std::string& path)
{
    std::string name = pathBasename(path);
    if (endsWithLowerAscii(name, ".exe") && name.size() > 4) name.resize(name.size() - 4);
    return name;
}

static void addPathAliases(Game& game, const std::string& executablePath, const std::string& installDir)
{
    if (!executablePath.empty()) addAlias(game, fileNameWithoutExtension(executablePath));
    if (!installDir.empty()) addAlias(game, pathBasename(installDir));
}

static Game makeGame(const std::string& source, const std::string& appId, const std::string& name,
    const std::string& launchUrl, const std::string& installDir, const std::string& iconPath = {})
{
    Game game;
    game.source = source;
    game.appId = trimAscii(appId);
    game.name = sanitizeName(name);
    game.manifestName = game.name;
    game.launchUrl = trimAscii(launchUrl);
    game.installDir = normalizeWindowsPath(installDir);
    game.iconSpec = fileIconSpec(iconPath);
    if (!game.appId.empty() && !game.name.empty()) return game;
    return {};
}

static std::string uniqueExeIcon(Game& game, const std::string& preferredExe = {})
{
    const std::string preferred = fileIconSpec(preferredExe);
    if (!preferred.empty()) return preferred;
    if (game.installDir.empty()) return {};
    const ExecutableChoice executable = findGameExecutable(game.installDir, game);
    return executable.found ? fileIconSpec(executable.path) : std::string();
}

static std::string jsonString(const Json& object, const char* key)
{
    const Json& value = object[key];
    return value.isString() ? sanitizeName(value.toString()) : std::string();
}

static std::string jsonRawString(const Json& object, const char* key)
{
    const Json& value = object[key];
    return value.isString() ? value.toString() : std::string();
}

static bool jsonTrue(const Json& object, const char* key)
{
    return object[key].isBool() && object[key].toBool();
}

static std::size_t findAsciiCI(const std::string& haystack, const std::string& needle, std::size_t from = 0)
{
    if (needle.empty() || haystack.size() < needle.size() || from > haystack.size() - needle.size()) return std::string::npos;
    for (std::size_t i = from; i + needle.size() <= haystack.size(); ++i) {
        bool equal = true;
        for (std::size_t j = 0; j < needle.size(); ++j) {
            const unsigned char a = static_cast<unsigned char>(haystack[i + j]);
            const unsigned char b = static_cast<unsigned char>(needle[j]);
            const char al = (a >= 'A' && a <= 'Z') ? static_cast<char>(a - 'A' + 'a') : static_cast<char>(a);
            const char bl = (b >= 'A' && b <= 'Z') ? static_cast<char>(b - 'A' + 'a') : static_cast<char>(b);
            if (al != bl) {
                equal = false;
                break;
            }
        }
        if (equal) return i;
    }
    return std::string::npos;
}

static std::string xmlDecodeText(const std::string& input)
{
    std::string out;
    out.reserve(input.size());
    for (std::size_t i = 0; i < input.size();) {
        if (input[i] != '&') {
            out.push_back(input[i++]);
            continue;
        }
        const std::size_t semi = input.find(';', i + 1);
        if (semi == std::string::npos || semi - i > 16) {
            out.push_back(input[i++]);
            continue;
        }
        const std::string entity = input.substr(i + 1, semi - i - 1);
        std::uint32_t cp = 0;
        bool numeric = false;
        if (startsWith(entity, "#x") || startsWith(entity, "#X")) {
            try {
                cp = static_cast<std::uint32_t>(std::stoul(entity.substr(2), nullptr, 16));
                numeric = true;
            } catch (...) {
            }
        } else if (!entity.empty() && entity[0] == '#') {
            try {
                cp = static_cast<std::uint32_t>(std::stoul(entity.substr(1), nullptr, 10));
                numeric = true;
            } catch (...) {
            }
        }
        if (numeric && cp > 0 && cp <= 0x10FFFF) {
            if (cp <= 0x7F) out.push_back(static_cast<char>(cp));
            else if (cp <= 0x7FF) {
                out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
                out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
            } else if (cp <= 0xFFFF) {
                out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
                out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
                out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
            } else {
                out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
                out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
                out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
                out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
            }
        } else if (entity == "amp") out.push_back('&');
        else if (entity == "lt") out.push_back('<');
        else if (entity == "gt") out.push_back('>');
        else if (entity == "quot") out.push_back('"');
        else if (entity == "apos") out.push_back('\'');
        else out.append(input, i, semi - i + 1);
        i = semi + 1;
    }
    return out;
}

static std::string xmlOpenTag(const std::string& xml, const std::string& tag)
{
    const std::string needle = "<" + tag;
    for (std::size_t from = 0;;) {
        const std::size_t at = findAsciiCI(xml, needle, from);
        if (at == std::string::npos) return {};
        const std::size_t after = at + needle.size();
        if (after < xml.size()) {
            const char c = xml[after];
            if (c != '>' && c != '/' && c != ' ' && c != '\t' && c != '\r' && c != '\n') {
                from = after;
                continue;
            }
        }
        char quote = 0;
        for (std::size_t i = after; i < xml.size(); ++i) {
            const char c = xml[i];
            if (quote) {
                if (c == quote) quote = 0;
            } else if (c == '"' || c == '\'') {
                quote = c;
            } else if (c == '>') {
                return xml.substr(at, i - at + 1);
            }
        }
        return {};
    }
}

static std::string xmlAttribute(const std::string& tagMarkup, const std::string& name)
{
    if (tagMarkup.empty()) return {};
    for (std::size_t i = 1; i + name.size() + 2 < tagMarkup.size();) {
        const std::size_t at = findAsciiCI(tagMarkup, name, i);
        if (at == std::string::npos) return {};
        const std::size_t keyEnd = at + name.size();
        const bool boundary = (at == 0 || tagMarkup[at - 1] == ' ' || tagMarkup[at - 1] == '\t'
            || tagMarkup[at - 1] == '\r' || tagMarkup[at - 1] == '\n');
        if (!boundary || keyEnd >= tagMarkup.size() || tagMarkup[keyEnd] != '=') {
            i = at + 1;
            continue;
        }
        std::size_t valueAt = keyEnd + 1;
        while (valueAt < tagMarkup.size() && (tagMarkup[valueAt] == ' ' || tagMarkup[valueAt] == '\t')) ++valueAt;
        if (valueAt >= tagMarkup.size()) return {};
        const char quote = tagMarkup[valueAt];
        if (quote != '"' && quote != '\'') return {};
        const std::size_t end = tagMarkup.find(quote, valueAt + 1);
        if (end == std::string::npos) return {};
        return xmlDecodeText(tagMarkup.substr(valueAt + 1, end - valueAt - 1));
    }
    return {};
}

static std::string xmlTagText(const std::string& xml, const std::string& tag, std::size_t from = 0)
{
    const std::size_t at = findAsciiCI(xml, "<" + tag, from);
    if (at == std::string::npos) return {};
    const std::size_t openEnd = xml.find('>', at);
    if (openEnd == std::string::npos) return {};
    const std::size_t close = findAsciiCI(xml, "</" + tag, openEnd + 1);
    if (close == std::string::npos) return {};
    return trimAscii(xmlDecodeText(xml.substr(openEnd + 1, close - openEnd - 1)));
}

static std::vector<std::string> xmlTagTexts(const std::string& xml, const std::string& tag)
{
    std::vector<std::string> values;
    std::size_t from = 0;
    for (;;) {
        const std::size_t at = findAsciiCI(xml, "<" + tag, from);
        if (at == std::string::npos) break;
        const std::size_t openEnd = xml.find('>', at);
        if (openEnd == std::string::npos) break;
        const std::size_t close = findAsciiCI(xml, "</" + tag, openEnd + 1);
        if (close == std::string::npos) break;
        values.push_back(trimAscii(xmlDecodeText(xml.substr(openEnd + 1, close - openEnd - 1))));
        from = close + tag.size() + 3;
        if (values.size() >= 32) break;
    }
    return values;
}

struct ScanSourceResult {
    bool ok = false;
    std::vector<Game> games;
    std::string error;
};

struct ScanContext {
    const std::atomic_bool* canceled = nullptr;
    std::string programData;
    std::string programFiles;
    std::string programFilesX86;
    std::string appData;
    std::string localAppData;
    std::string userProfile;
    std::vector<std::string> fixedDrives;
};

static bool scanCanceled(const ScanContext& context)
{
    return context.canceled && context.canceled->load();
}

static std::vector<std::string> fixedDrives()
{
    std::vector<std::string> drives;
    wchar_t buffer[512] = {};
    const DWORD length = ::GetLogicalDriveStringsW(static_cast<DWORD>(sizeof buffer / sizeof buffer[0]), buffer);
    for (DWORD i = 0; i < length;) {
        const std::wstring drive(&buffer[i]);
        if (!drive.empty() && ::GetDriveTypeW(drive.c_str()) == DRIVE_FIXED) drives.push_back(winshun::utf8(drive));
        i += static_cast<DWORD>(drive.size()) + 1;
    }
    return drives;
}

static ScanContext makeScanContext(const std::atomic_bool* canceled)
{
    ScanContext context;
    context.canceled = canceled;
    context.programData = envPath("GAMES_PROGRAM_DATA", envPath("ProgramData", "C:\\ProgramData"));
    context.programFiles = envPath("GAMES_PROGRAM_FILES", envPath("ProgramFiles", "C:\\Program Files"));
    context.programFilesX86 = envPath("GAMES_PROGRAM_FILES_X86", envPath("ProgramFiles(x86)", "C:\\Program Files (x86)"));
    context.appData = envPath("GAMES_APPDATA", envPath("APPDATA"));
    context.localAppData = envPath("GAMES_LOCAL_APPDATA", envPath("LOCALAPPDATA"));
    context.userProfile = envPath("GAMES_USERPROFILE", envPath("USERPROFILE"));
    if (trimAscii(winshun::env("GAMES_DISABLE_FIXED_DRIVES")).empty()) context.fixedDrives = fixedDrives();
    return context;
}

static const std::vector<std::pair<std::string, std::string>>& sourceTable()
{
    static const std::vector<std::pair<std::string, std::string>> sources = {
        {"steam", "Steam"},
        {"epic", "Epic"},
        {"gog", "GOG"},
        {"ubisoft", "Ubisoft Connect"},
        {"ea", "EA"},
        {"battlenet", "Battle.net"},
        {"xbox", "Xbox"},
        {"itch", "itch.io"},
    };
    return sources;
}

static std::string sourceLabel(const std::string& source)
{
    for (const auto& [id, label] : sourceTable()) {
        if (id == source) return label;
    }
    return source;
}

static std::string sourceFallbackIcon(const std::string& source)
{
    if (source == "steam") return "ph:steam-logo";
    return "ph:game-controller";
}

static std::vector<std::string> enabledSources()
{
    std::vector<std::string> enabled;
    const std::string overrideList = lowerAscii(envOr("GAMES_SOURCES"));
    if (!overrideList.empty()) {
        for (const std::string& raw : splitSpaces(replaceAll(overrideList, ",", " "))) {
            for (const auto& [id, label] : sourceTable()) {
                (void)label;
                if (id == raw) enabled.push_back(id);
            }
        }
        if (!enabled.empty()) return enabled;
    }
    for (const auto& [id, label] : sourceTable()) {
        (void)label;
        enabled.push_back(id);
    }
    return enabled;
}

// ---------------------------------------------------------------------------
// Game source adapters

static ScanSourceResult scanSteamSource(const ScanContext& context)
{
    ScanSourceResult result;
    try {
        SteamService steam;
        LoadResult loaded = steam.load();
        if (scanCanceled(context)) return result;
        result.ok = loaded.error != "libraryfolders-unreadable" && loaded.error != "libraries-unavailable";
        if (!result.ok) result.error = loaded.error;
        if (!loaded.error.empty() && loaded.error != "no-games") {
            winshun::debug("[games] steam: " + loaded.error + (loaded.detail.empty() ? "" : " (" + loaded.detail + ")"));
        }
        if (loaded.error == "no-games" || loaded.error == "steam-not-found" || loaded.error == "steamapps-missing") {
            loaded.games.clear();
        }
        result.games.reserve(loaded.games.size());
        for (Game game : loaded.games) {
            if (scanCanceled(context)) break;
            game.source = "steam";
            game.launchUrl = steamLaunchUrl(game.appId);
            game.launchPath.clear();
            game.launchArgs.clear();
            try {
                game.iconSpec = steam.iconFor(game);
            } catch (const std::exception& error) {
                winshun::debug(std::string("[games] steam icon failed: ") + error.what());
                game.iconSpec.clear();
            }
            addPathAliases(game, game.shortcut ? game.executablePath : std::string(), game.installDir);
            result.games.push_back(std::move(game));
        }
    } catch (const std::exception& error) {
        result.ok = false;
        result.error = error.what();
        winshun::debug(std::string("[games] steam scan failed: ") + error.what());
    }
    return result;
}

static ScanSourceResult scanEpicSource(const ScanContext& context)
{
    ScanSourceResult result;
    result.ok = true;
    const std::string dir = envPath("EPIC_GAMES_MANIFESTS",
        joinPath(joinPath(joinPath(joinPath(context.programData, "Epic"), "EpicGamesLauncher"), "Data"), "Manifests"));
    std::vector<std::string> names = listDirectory(dir);
    if (names.empty()) return result;
    for (const std::string& fileName : names) {
        if (scanCanceled(context)) break;
        if (!endsWithLowerAscii(fileName, ".item")) continue;
        const std::string path = joinPath(dir, fileName);
        std::string text;
        if (!readTextFile(path, text)) continue;
        const auto parsed = Json::parse(text);
        if (!parsed || !parsed->isObject()) continue;
        const Json& data = *parsed;
        if (jsonTrue(data, "bIsIncompleteInstall")) continue;
        const std::string name = jsonString(data, "DisplayName");
        const std::string appName = jsonString(data, "AppName");
        const std::string catalogNamespace = jsonString(data, "CatalogNamespace");
        const std::string catalogItemId = jsonString(data, "CatalogItemId");
        const std::string installDir = normalizeWindowsPath(jsonRawString(data, "InstallLocation"));
        if (name.empty() || appName.empty() || catalogNamespace.empty() || catalogItemId.empty()) continue;
        const Json& categories = data["AppCategories"];
        if (categories.isArray() && !categories.toArray().empty()) {
            bool gameCategory = false;
            for (const Json& category : categories.toArray()) {
                if (category.isString() && lowerAscii(category.toString()) == "games") gameCategory = true;
            }
            if (!gameCategory) continue;
        }
        const std::string executable = normalizeWindowsPath(jsonRawString(data, "LaunchExecutable"));
        const std::string exePath = (!executable.empty() && !installDir.empty()) ? joinPath(installDir, executable) : std::string();
        Game game = makeGame("epic", appName, name,
            "com.epicgames.launcher://apps/" + catalogNamespace + "%3A" + catalogItemId + "%3A" + appName
                + "?action=launch&silent=true",
            installDir, exePath);
        if (game.appId.empty()) continue;
        if (!isFile(exePath)) game.iconSpec = uniqueExeIcon(game);
        addAlias(game, executable);
        addPathAliases(game, exePath, installDir);
        game.manifestPath = path;
        result.games.push_back(std::move(game));
    }
    return result;
}

static ScanSourceResult scanGogSource(const ScanContext& context)
{
    ScanSourceResult result;
    result.ok = true;
    std::vector<RegistryEntry> entries;
    for (const wchar_t* key : {L"SOFTWARE\\WOW6432Node\\GOG.com\\Games", L"SOFTWARE\\GOG.com\\Games"}) {
        std::vector<RegistryEntry> found = registryTree(HKEY_LOCAL_MACHINE, key, context.canceled);
        entries.insert(entries.end(), std::make_move_iterator(found.begin()), std::make_move_iterator(found.end()));
    }
    for (const RegistryEntry& entry : entries) {
        if (scanCanceled(context)) break;
        const std::string appId = pathBasename(replaceAll(entry.path, "/", "\\"));
        if (!allDigits(appId)) continue;
        if (!trimAscii(regValueCI(entry, {"dependsOn"})).empty()) continue;
        const std::string name = regValueCI(entry, {"gameName"});
        const std::string installDir = normalizeWindowsPath(regValueCI(entry, {"path"}));
        if (name.empty() || installDir.empty()) continue;
        std::string exe = regValueCI(entry, {"exe"});
        if (!exe.empty() && !isAbsoluteWindowsPath(exe)) exe = joinPath(installDir, exe);
        exe = normalizeWindowsPath(exe);
        Game game = makeGame("gog", appId, name, "goggalaxy://launchGame/" + appId, installDir, exe);
        if (!isFile(exe)) game.iconSpec = uniqueExeIcon(game);
        if (isFile(exe)) {
            game.launchPath = exe;
            game.launchUrl.clear();
        }
        game.shortcut = false;
        addAlias(game, fileNameWithoutExtension(exe));
        addPathAliases(game, exe, installDir);
        game.discoveryPath = entry.path;
        result.games.push_back(std::move(game));
    }
    return result;
}

static std::map<std::string, std::string> ubisoftIconsFromConfigurations(const std::string& text,
    const std::map<std::string, std::string>& legacyIds)
{
    std::map<std::string, std::string> icons;
    const std::string marker = "version: 2.0";
    std::size_t start = 0;
    while (start < text.size()) {
        std::size_t end = text.find(marker, start);
        if (end == std::string::npos) end = text.size();
        const std::string chunk = text.substr(start, end - start);
        start = end == text.size() ? text.size() : end + marker.size();
        if (chunk.empty()) continue;

        std::set<std::string> ids;
        for (std::size_t at = 0;;) {
            const std::size_t found = chunk.find("Installs\\", at);
            if (found == std::string::npos) break;
            std::size_t cursor = found + 9;
            const std::size_t digitsStart = cursor;
            while (cursor < chunk.size() && chunk[cursor] >= '0' && chunk[cursor] <= '9') ++cursor;
            if (cursor > digitsStart && chunk.compare(cursor, std::string("\\InstallDir").size(), "\\InstallDir") == 0) {
                ids.insert(chunk.substr(digitsStart, cursor - digitsStart));
            }
            at = std::max(found + 1, cursor);
        }
        if (ids.empty()) {
            for (std::size_t at = 0;;) {
                const std::size_t found = findAsciiCI(chunk, "register:", at);
                if (found == std::string::npos) break;
                at = found + 9;
                const std::size_t lineEnd = chunk.find_first_of("\r\n", at);
                const std::string reference = lowerAscii(trimAscii(chunk.substr(at, lineEnd == std::string::npos ? std::string::npos : lineEnd - at)));
                auto legacy = legacyIds.find(reference);
                if (legacy != legacyIds.end() && !legacy->second.empty()) ids.insert(legacy->second);
            }
        }
        if (ids.size() != 1) continue;

        std::string iconFile;
        for (std::size_t at = 0;;) {
            const std::size_t found = findAsciiCI(chunk, "icon_image:", at);
            if (found == std::string::npos) break;
            const std::size_t lineEnd = chunk.find_first_of("\r\n", found);
            std::string value = trimAscii(chunk.substr(found + 11, lineEnd == std::string::npos ? std::string::npos : lineEnd - found - 11));
            if (value.size() >= 2 && ((value.front() == '"' && value.back() == '"') || (value.front() == '\'' && value.back() == '\''))) {
                value = value.substr(1, value.size() - 2);
            }
            if (endsWithLowerAscii(value, ".ico") || endsWithLowerAscii(value, ".png") || endsWithLowerAscii(value, ".jpg")
                || endsWithLowerAscii(value, ".jpeg")) {
                iconFile = pathBasename(value);
                break;
            }
            at = found + 11;
        }
        if (!iconFile.empty()) icons[*ids.begin()] = iconFile;
    }
    return icons;
}

static ScanSourceResult scanUbisoftSource(const ScanContext& context)
{
    ScanSourceResult result;
    result.ok = true;
    std::vector<RegistryEntry> entries;
    for (const wchar_t* key : {L"SOFTWARE\\WOW6432Node\\Ubisoft\\Launcher\\Installs", L"SOFTWARE\\Ubisoft\\Launcher\\Installs"}) {
        std::vector<RegistryEntry> found = registryTree(HKEY_LOCAL_MACHINE, key, context.canceled);
        entries.insert(entries.end(), std::make_move_iterator(found.begin()), std::make_move_iterator(found.end()));
    }

    std::set<std::string> seen;
    for (const RegistryEntry& entry : entries) {
        if (scanCanceled(context)) break;
        const std::string appId = pathBasename(replaceAll(entry.path, "/", "\\"));
        if (!allDigits(appId) || !seen.insert(appId).second) continue;
        const std::string installDir = normalizeWindowsPath(regValueCI(entry, {"InstallDir"}));
        if (installDir.empty()) continue;
        const std::string name = pathBasename(installDir);
        Game game = makeGame("ubisoft", appId, name, "uplay://launch/" + appId, installDir);
        if (game.appId.empty()) continue;
        game.discoveryPath = entry.path;
        addPathAliases(game, {}, installDir);
        result.games.push_back(std::move(game));
    }
    if (result.games.empty()) return result;

    std::string local = context.localAppData;
    if (local.empty() && endsWithLowerAscii(context.appData, "\\roaming")) local = pathDirname(context.appData);
    const std::string configPath = joinPath(joinPath(joinPath(joinPath(local, "Ubisoft Game Launcher"), "cache"),
        "configuration"), "configurations");
    std::string config;
    std::map<std::string, std::string> legacyIds;
    std::map<std::string, std::string> icons;
    if (readTextFile(configPath, config)) icons = ubisoftIconsFromConfigurations(config, legacyIds);

    bool needsLegacyIcons = false;
    for (const Game& game : result.games) {
        if (icons.find(game.appId) == icons.end()) needsLegacyIcons = true;
    }
    if (needsLegacyIcons) {
        std::map<std::string, std::string> byInstallDir;
        for (const Game& game : result.games) byInstallDir[lowerAscii(game.installDir)] = game.appId;
        for (const wchar_t* key : {L"SOFTWARE\\WOW6432Node\\Ubisoft", L"SOFTWARE\\Ubisoft"}) {
            for (const RegistryEntry& entry : registryTree(HKEY_LOCAL_MACHINE, key, context.canceled)) {
                for (const auto& [valueName, value] : entry.values) {
                    const std::string lowerName = lowerAscii(valueName);
                    if (lowerName != "installdir" && lowerName != "installlocation" && lowerName != "install path") continue;
                    const std::string installDir = normalizeWindowsPath(value);
                    auto id = byInstallDir.find(lowerAscii(installDir));
                    if (id == byInstallDir.end()) continue;
                    std::string reference = lowerAscii(entry.path + "\\" + valueName);
                    if (startsWith(reference, "hklm\\")) reference = "hkey_local_machine\\" + reference.substr(5);
                    const std::string alias = replaceAll(reference, "\\software\\wow6432node\\", "\\software\\");
                    for (const std::string& keyName : {reference, alias}) {
                        auto existing = legacyIds.find(keyName);
                        if (existing != legacyIds.end() && existing->second != id->second) existing->second.clear();
                        else legacyIds[keyName] = id->second;
                    }
                }
            }
        }
        if (!legacyIds.empty()) icons = ubisoftIconsFromConfigurations(config, legacyIds);
    }

    std::string dataDir;
    for (const wchar_t* key : {L"SOFTWARE\\WOW6432Node\\Ubisoft\\Launcher", L"SOFTWARE\\Ubisoft\\Launcher"}) {
        std::string launcherDir;
        if (registryValue(HKEY_LOCAL_MACHINE, key, L"InstallDir", launcherDir)) {
            dataDir = joinPath(normalizeWindowsPath(launcherDir), "data");
            break;
        }
    }
    for (Game& game : result.games) {
        auto icon = icons.find(game.appId);
        if (icon != icons.end() && !dataDir.empty()) {
            const std::string cached = joinPath(dataDir, icon->second);
            if (isFile(cached)) {
                game.iconSpec = "file:" + cached;
                continue;
            }
        }
        game.iconSpec = uniqueExeIcon(game);
    }
    return result;
}

struct BattleNetProduct {
    const char* installId;
    const char* code;
    const char* name;
    const char* launchCode;
};

static const std::vector<BattleNetProduct>& battleNetProducts()
{
    static const std::vector<BattleNetProduct> products = {
        {"wow", "WoW", "World of Warcraft", nullptr},
        {"wow_classic", "WoW_wow_classic", "World of Warcraft Classic", nullptr},
        {"wow_classic_era", "WoW_wow_classic_era", "World of Warcraft Classic Era", nullptr},
        {"pro", "Pro", "Overwatch", nullptr},
        {"s1", "S1", "StarCraft", nullptr},
        {"s2", "S2", "StarCraft II", nullptr},
        {"d3", "D3", "Diablo III", nullptr},
        {"d3cn", "D3CN", "Diablo III", nullptr},
        {"hsb", "hsb", "Hearthstone", "WTCG"},
        {"hs", "hsb", "Hearthstone", "WTCG"},
        {"hero", "Hero", "Heroes of the Storm", nullptr},
        {"fenris", "Fen", "Diablo IV", nullptr},
        {"osi", "OSI", "Diablo II: Resurrected", nullptr},
        {"w1", "W1", "Warcraft: Orcs & Humans", nullptr},
        {"w1r", "W1R", "Warcraft I: Remastered", nullptr},
        {"w2bn", "W2BN", "Warcraft II: Battle.net Edition", nullptr},
        {"w2r", "W2R", "Warcraft II: Remastered", nullptr},
        {"w3", "W3", "Warcraft III", nullptr},
        {"gryphon", "GRY", "Warcraft Rumble", nullptr},
        {"viper", "VIPR", "Call of Duty: Black Ops 4", nullptr},
        {"odin", "ODIN", "Call of Duty: Modern Warfare", nullptr},
        {"lazarus", "LAZR", "Call of Duty: Modern Warfare 2 Campaign Remastered", nullptr},
        {"zeus", "ZEUS", "Call of Duty: Black Ops Cold War", nullptr},
        {"auks", "AUKS", "Call of Duty: Modern Warfare II", nullptr},
        {"codhq", "CODHQ", "Call of Duty HQ", nullptr},
        {"rtro", "RTRO", "Blizzard Arcade Collection", nullptr},
        {"wlby", "WLBY", "Crash Bandicoot 4", nullptr},
        {"fore", "FORE", "Call of Duty: Vanguard", nullptr},
        {"anbs", "ANBS", "Diablo Immortal", nullptr},
        {"dst2", "DST2", "Destiny 2", nullptr},
    };
    return products;
}

static const BattleNetProduct* findBattleNetProduct(const std::string& value)
{
    const std::string wanted = lowerAscii(value);
    for (const BattleNetProduct& product : battleNetProducts()) {
        if (lowerAscii(product.installId) == wanted || lowerAscii(product.code) == wanted) return &product;
    }
    return nullptr;
}

static std::string findBattleNetClient(const ScanContext& context)
{
    for (const std::string& base : {context.programFilesX86, context.programFiles}) {
        if (base.empty()) continue;
        const std::string candidate = joinPath(joinPath(base, "Battle.net"), "Battle.net.exe");
        if (isFile(candidate)) return candidate;
    }
    return {};
}

static std::string eaDisplayIconPath(std::string value);

static void applyBattleNetLaunch(Game& game, const std::string& clientExe, const std::string& launchCode,
    const std::string& protocol)
{
    if (!clientExe.empty()) {
        game.launchPath = clientExe;
        game.launchArgs = "--exec=launch " + launchCode;
        game.launchUrl.clear();
    } else {
        game.launchPath.clear();
        game.launchUrl = !protocol.empty() ? protocol : "battlenet://game/" + game.appId;
    }
}

static ScanSourceResult scanBattleNetSource(const ScanContext& context)
{
    ScanSourceResult result;
    result.ok = true;
    const std::string clientExe = findBattleNetClient(context);
    const std::string catalog = joinPath(joinPath(joinPath(context.programData, "Battle.net"), "Agent"), "aggregate.json");
    std::string text;
    if (readTextFile(catalog, text)) {
        const auto parsed = Json::parse(text);
        if (parsed && parsed->isObject() && (*parsed)["installed"].isArray()) {
            for (const Json& item : (*parsed)["installed"].toArray()) {
                if (scanCanceled(context)) break;
                if (!item.isObject()) continue;
                const std::string name = jsonString(item, "name");
                const std::string appId = jsonString(item, "product_id");
                if (name.empty() || appId.empty() || lowerAscii(appId) == "battle.net") continue;
                std::string icon = normalizeWindowsPath(jsonRawString(item, "icon_path"));
                const BattleNetProduct* known = findBattleNetProduct(appId);
                const std::string launchCode = known ? (known->launchCode ? known->launchCode : known->code) : appId;
                const std::string protocol = trimAscii(jsonRawString(item, "launch_uri"));
                Game game = makeGame("battlenet", appId, name, "", icon.empty() ? std::string() : pathDirname(icon), icon);
                if (game.appId.empty()) continue;
                applyBattleNetLaunch(game, clientExe, launchCode, protocol);
                if (known) addAlias(game, known->name);
                if (!isFile(icon)) {
                    game.iconSpec = uniqueExeIcon(game);
                }
                game.discoveryPath = catalog;
                addPathAliases(game, icon, game.installDir);
                result.games.push_back(std::move(game));
            }
            if (!result.games.empty()) return result;
        }
    }

    std::vector<RegistryEntry> entries;
    for (const wchar_t* key : {L"SOFTWARE\\WOW6432Node\\Microsoft\\Windows\\CurrentVersion\\Uninstall",
             L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall"}) {
        std::vector<RegistryEntry> found = registryTree(HKEY_LOCAL_MACHINE, key, context.canceled);
        entries.insert(entries.end(), std::make_move_iterator(found.begin()), std::make_move_iterator(found.end()));
    }
    std::set<std::string> seen;
    for (const RegistryEntry& entry : entries) {
        if (scanCanceled(context)) break;
        const std::string uninstall = regValueCI(entry, {"UninstallString"});
        std::size_t marker = findAsciiCI(uninstall, "--uid=");
        if (marker == std::string::npos) continue;
        marker += 6;
        std::size_t end = marker;
        while (end < uninstall.size() && uninstall[end] != ' ' && uninstall[end] != '"' && uninstall[end] != '\t') ++end;
        const std::string uid = lowerAscii(uninstall.substr(marker, end - marker));
        if (uid.empty() || uid.rfind("battle.net", 0) == 0) continue;
        const std::string displayName = regValueCI(entry, {"DisplayName"});
        if (displayName.empty() || endsWithLowerAscii(displayName, "test") || endsWithLowerAscii(displayName, "beta")) continue;
        const std::string internal = lowerAscii(uid.substr(0, uid.find('_')));
        const BattleNetProduct* known = findBattleNetProduct(uid);
        if (!known) known = findBattleNetProduct(internal);
        const std::string appId = known ? known->code : internal;
        if (appId.empty() || !seen.insert(lowerAscii(appId)).second) continue;
        const std::string launchCode = known ? (known->launchCode ? known->launchCode : known->code) : appId;
        const std::string installDir = normalizeWindowsPath(regValueCI(entry, {"InstallLocation"}));
        const std::string icon = normalizeWindowsPath(eaDisplayIconPath(regValueCI(entry, {"DisplayIcon"})));
        Game game = makeGame("battlenet", appId, displayName, "", installDir, icon);
        if (game.appId.empty()) continue;
        applyBattleNetLaunch(game, clientExe, launchCode, {});
        if (known) addAlias(game, known->name);
        if (!isFile(icon)) game.iconSpec = uniqueExeIcon(game);
        game.discoveryPath = entry.path;
        addPathAliases(game, icon, installDir);
        result.games.push_back(std::move(game));
    }
    return result;
}

static bool eaSkipName(const std::string& value)
{
    const std::string lower = lowerAscii(trimAscii(value));
    return lower == "ea desktop" || lower == "ea core" || lower == "ea app" || lower == "origin" || lower == "eacore";
}

static bool eaHelperExecutable(const std::string& file)
{
    const std::string name = lowerAscii(pathBasename(file));
    return name.find("unins") != std::string::npos || name.find("crash") != std::string::npos
        || name.find("redist") != std::string::npos || name.find("setup") != std::string::npos
        || name.find("anticheat") != std::string::npos || name.find("touchup") != std::string::npos
        || name.find("cleanup") != std::string::npos || name.find("eacore") != std::string::npos;
}

static std::string eaDisplayIconPath(std::string value)
{
    value = trimAscii(value);
    if (value.size() >= 2 && value.front() == '"' && value.back() == '"') value = trimAscii(value.substr(1, value.size() - 2));
    const std::size_t comma = value.rfind(',');
    if (comma != std::string::npos && allDigits(trimAscii(value.substr(comma + 1)))) value = trimAscii(value.substr(0, comma));
    if (value.size() >= 2 && value.front() == '"' && value.back() == '"') value = trimAscii(value.substr(1, value.size() - 2));
    return value;
}

static std::string urlEncodeComponent(const std::string& value)
{
    static const char* hex = "0123456789ABCDEF";
    std::string out;
    for (const unsigned char c : value) {
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')
            || c == '-' || c == '_' || c == '.' || c == '!' || c == '~' || c == '*' || c == '\'' || c == '(' || c == ')') {
            out.push_back(static_cast<char>(c));
        } else {
            out.push_back('%');
            out.push_back(hex[(c >> 4) & 0x0F]);
            out.push_back(hex[c & 0x0F]);
        }
    }
    return out;
}

static std::string resolveEaPath(const std::string& raw, const std::string& installDir);

static std::string eaLaunchUrl(const std::vector<std::string>& offerIds)
{
    if (offerIds.empty()) return {};
    std::string url = "origin2://game/launch?offerIds=";
    for (std::size_t i = 0; i < offerIds.size(); ++i) {
        if (i) url.push_back(',');
        url += urlEncodeComponent(offerIds[i]);
    }
    return url;
}

static ScanSourceResult scanEaSource(const ScanContext& context)
{
    ScanSourceResult result;
    result.ok = true;
    std::map<std::string, Game> gamesByDir;
    std::vector<std::string> order;

    auto addRegistry = [&](const std::string& rawInstallDir, const std::string& name, const std::string& appId,
        const std::string& displayIcon, const std::vector<std::string>& offerIds) {
        std::string installDir = normalizeWindowsPath(rawInstallDir);
        if (installDir.empty() || !isAbsoluteWindowsPath(installDir)) return;
        const std::string key = lowerAscii(installDir);
        auto existing = gamesByDir.find(key);
        if (existing != gamesByDir.end()) {
            const std::string candidate = resolveEaPath(displayIcon, installDir);
            if (!candidate.empty() && !eaHelperExecutable(candidate) && isFile(candidate)) existing->second.iconSpec = "file:" + candidate;
            return;
        }
        Game game = makeGame("ea", appId, name.empty() ? pathBasename(installDir) : name, "", installDir);
        if (game.appId.empty()) return;
        game.offerIds = offerIds;
        game.launchUrl = eaLaunchUrl(offerIds);
        game.iconRaw = displayIcon;
        game.iconSpec = fileIconSpec(resolveEaPath(displayIcon, installDir));
        game.launchPath = game.launchUrl.empty() ? resolveEaPath(displayIcon, installDir) : std::string();
        if (!game.launchPath.empty() && game.launchPath == installDir) game.launchPath.clear();
        order.push_back(key);
        gamesByDir[key] = std::move(game);
    };

    for (const char* family : {"EA Games", "Origin Games", "EA SPORTS", "Electronic Arts"}) {
        for (const char* prefix : {"SOFTWARE\\WOW6432Node\\", "SOFTWARE\\"}) {
            const std::string full = std::string(prefix) + family;
            const std::wstring wide = winshun::wide(full);
            for (const RegistryEntry& entry : registryTree(HKEY_LOCAL_MACHINE, wide.c_str(), context.canceled)) {
                if (scanCanceled(context)) break;
                const std::string leaf = pathBasename(replaceAll(entry.path, "/", "\\"));
                if (leaf.empty() || eaSkipName(leaf)) continue;
                std::string installDir = normalizeWindowsPath(regValueCI(entry, {"Install Dir", "InstallDir", "InstallPath", "InstallLocation"}));
                if (installDir.empty() || !isAbsoluteWindowsPath(installDir)) continue;
                const std::string displayName = regValueCI(entry, {"DisplayName"});
                std::vector<std::string> offerIds;
                if (allDigits(leaf) && lowerAscii(entry.path).find("\\origin games\\") != std::string::npos) offerIds.push_back(leaf);
                addRegistry(installDir, displayName.empty() ? leaf : displayName, leaf,
                    regValueCI(entry, {"DisplayIcon"}), offerIds);
            }
        }
    }

    for (const char* key : {"SOFTWARE\\WOW6432Node\\Microsoft\\Windows\\CurrentVersion\\Uninstall",
             "SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall"}) {
        const std::wstring wide = winshun::wide(key);
        for (const RegistryEntry& entry : registryTree(HKEY_LOCAL_MACHINE, wide.c_str(), context.canceled)) {
            if (scanCanceled(context)) break;
            const std::string publisher = regValueCI(entry, {"Publisher"});
            const std::string publisherLower = lowerAscii(publisher);
            if (!(startsWith(publisherLower, "electronic arts") || publisherLower == "ea" || startsWith(publisherLower, "ea ")
                    || startsWith(publisherLower, "ea\t"))) continue;
            const std::string displayName = regValueCI(entry, {"DisplayName"});
            if (eaSkipName(displayName)) continue;
            const std::string leaf = pathBasename(replaceAll(entry.path, "/", "\\"));
            if (leaf.empty() || eaSkipName(leaf)) continue;
            std::string installDir = normalizeWindowsPath(regValueCI(entry, {"Install Dir", "InstallDir", "InstallPath", "InstallLocation"}));
            if (installDir.empty() || !isAbsoluteWindowsPath(installDir)) continue;
            std::vector<std::string> offerIds;
            if (allDigits(leaf) && lowerAscii(entry.path).find("\\origin games\\") != std::string::npos) offerIds.push_back(leaf);
            addRegistry(installDir, displayName, leaf, regValueCI(entry, {"DisplayIcon"}), offerIds);
        }
    }

    auto addDirectory = [&](const std::string& rawDir, const Game* fallback) {
        const std::string installDir = normalizeWindowsPath(rawDir);
        if (installDir.empty() || !isDirectory(installDir)) return;
        const std::string key = lowerAscii(installDir);
        Game existingCopy;
        const Game* existing = nullptr;
        auto foundExisting = gamesByDir.find(key);
        if (foundExisting != gamesByDir.end()) {
            existingCopy = foundExisting->second;
            existing = &existingCopy;
        }
        if (!fallback) fallback = existing;
        const std::string manifestPath = joinPath(joinPath(installDir, "__Installer"), "installerdata.xml");
        std::string xml;
        Game parsed;
        bool hasParsed = false;
        if (readTextFile(manifestPath, xml)) {
            const std::string title = xmlTagText(xml, "gameTitle");
            std::vector<std::string> allOfferIds = xmlTagTexts(xml, "contentID");
            std::vector<std::string> offerIds;
            for (const std::string& id : allOfferIds) {
                if (!id.empty() && std::find(offerIds.begin(), offerIds.end(), id) == offerIds.end()) offerIds.push_back(id);
            }
            std::string runtime = xml;
            const std::string runtimeOpen = xmlOpenTag(xml, "runtime");
            if (!runtimeOpen.empty()) {
                const std::size_t start = xml.find(runtimeOpen);
                const std::size_t close = findAsciiCI(xml, "</runtime", start);
                if (start != std::string::npos && close != std::string::npos) runtime = xml.substr(start, close - start);
            }
            const std::string runtimeFile = xmlTagText(runtime, "filePath");
            if (!title.empty()) {
                parsed = makeGame("ea", !offerIds.empty() ? offerIds.front() : pathBasename(installDir), title, "", installDir);
                parsed.offerIds = offerIds;
                parsed.iconRaw = runtimeFile;
                if (!offerIds.empty()) parsed.launchUrl = eaLaunchUrl(offerIds);
                parsed.discoveryPath = manifestPath;
                hasParsed = true;
            }
        }
        if (!hasParsed && !fallback) return;
        Game game = hasParsed ? std::move(parsed) : *fallback;
        if (hasParsed && fallback) {
            game.appId = fallback->appId;
            if (game.offerIds.empty()) game.offerIds = fallback->offerIds;
        }
        game.source = "ea";
        game.installDir = installDir;
        game.discoveryPath = hasParsed ? manifestPath : fallback->discoveryPath;
        game.launchPath.clear();
        const std::string manifestExe = resolveEaPath(game.iconRaw, installDir);
        const std::string fallbackIcon = fallback ? resolveEaPath(fallback->iconRaw, installDir) : std::string();
        std::vector<std::string> candidates;
        if (!manifestExe.empty()) candidates.push_back(manifestExe);
        if (!fallbackIcon.empty() && fallbackIcon != manifestExe) candidates.push_back(fallbackIcon);
        std::string iconExe;
        std::string launchExe;
        for (const std::string& candidate : candidates) {
            if (!isFile(candidate)) continue;
            if (launchExe.empty() && endsWithLowerAscii(candidate, ".exe")) launchExe = candidate;
            if (iconExe.empty() && !eaHelperExecutable(candidate)) iconExe = candidate;
        }
        if (game.offerIds.empty()) {
            game.launchUrl.clear();
            game.launchPath = launchExe;
        } else {
            game.launchUrl = eaLaunchUrl(game.offerIds);
        }
        if (!iconExe.empty() && !eaHelperExecutable(iconExe)) game.iconSpec = "file:" + iconExe;
        else game.iconSpec = uniqueExeIcon(game, launchExe);
        if (game.iconSpec.empty() && !candidates.empty() && isFile(candidates.front())) game.iconSpec = "file:" + candidates.front();
        addPathAliases(game, iconExe.empty() ? launchExe : iconExe, installDir);
        if (foundExisting == gamesByDir.end()) order.push_back(key);
        gamesByDir[key] = std::move(game);
    };

    std::vector<std::string> registryDirs;
    for (const auto& [key, game] : gamesByDir) {
        (void)key;
        registryDirs.push_back(game.installDir);
    }
    for (const std::string& dir : registryDirs) {
        if (scanCanceled(context)) break;
        addDirectory(dir, nullptr);
    }

    std::vector<std::string> roots;
    roots.push_back(joinPath(context.programFiles, "EA Games"));
    roots.push_back(joinPath(context.programFilesX86, "Origin Games"));
    for (const std::string& drive : context.fixedDrives) {
        roots.push_back(joinPath(drive, "EA Games"));
        roots.push_back(joinPath(drive, "Origin Games"));
    }
    std::set<std::string> seenRoots;
    for (const std::string& root : roots) {
        if (!seenRoots.insert(lowerAscii(root)).second) continue;
        for (const std::string& folder : listDirectory(root)) {
            if (scanCanceled(context)) break;
            const std::string dir = joinPath(root, folder);
            if (!isDirectory(dir)) continue;
            addDirectory(dir, nullptr);
        }
    }

    // Registry rows win over an empty directory-only row and are re-read to
    // resolve the executable token before the final merge.
    for (const std::string& key : order) {
        auto found = gamesByDir.find(key);
        if (found == gamesByDir.end()) continue;
        Game& game = found->second;
        if (game.launchUrl.empty() && game.launchPath.empty() && !game.iconRaw.empty()) {
            const std::string exe = resolveEaPath(game.iconRaw, game.installDir);
            if (isFile(exe) && endsWithLowerAscii(exe, ".exe")) game.launchPath = exe;
        }
        result.games.push_back(game);
    }
    return result;
}

static std::string resolveEaPath(const std::string& raw, const std::string& installDir)
{
    std::string text = trimAscii(xmlDecodeText(raw));
    if (text.empty()) return {};
    for (std::size_t at = 0;;) {
        const std::size_t open = text.find('[', at);
        if (open == std::string::npos) break;
        const std::size_t close = text.find(']', open + 1);
        if (close == std::string::npos) return {};
        const std::string token = text.substr(open + 1, close - open - 1);
        std::string replacement;
        if (equalsLowerAscii(token, "INSTALLDIR")) {
            replacement = installDir;
        } else if (startsWithLowerAscii(token, "HKEY_LOCAL_MACHINE\\") || startsWithLowerAscii(token, "HKEY_CURRENT_USER\\")
            || startsWithLowerAscii(token, "HKLM\\") || startsWithLowerAscii(token, "HKCU\\")) {
            replacement = registryValueSpec(token);
            if (replacement.empty()) replacement = installDir;
        } else {
            return {};
        }
        if (!replacement.empty() && replacement.back() != '\\') replacement.push_back('\\');
        text.replace(open, close - open + 1, replacement);
        at = open + replacement.size();
    }
    if (text.find('[') != std::string::npos || text.find(']') != std::string::npos) return {};
    std::string path = normalizeWindowsPath(text);
    if (path.empty()) return {};
    if (!isAbsoluteWindowsPath(path)) {
        if (installDir.empty() || !isAbsoluteWindowsPath(installDir)) return {};
        path = normalizeWindowsPath(joinPath(installDir, path));
    }
    return std::filesystem::path(winshun::wide(path)).extension().empty() ? std::string() : path;
}

struct SqliteApi {
    struct sqlite3;
    struct sqlite3_stmt;
    using Open = int (*)(const char*, sqlite3**, int, const char*);
    using Prepare = int (*)(sqlite3*, const char*, int, sqlite3_stmt**, const char**);
    using Step = int (*)(sqlite3_stmt*);
    using Finalize = int (*)(sqlite3_stmt*);
    using Close = int (*)(sqlite3*);
    using ColumnText = const unsigned char* (*)(sqlite3_stmt*, int);
    using ColumnInt64 = long long (*)(sqlite3_stmt*, int);
    HMODULE module = nullptr;
    Open open = nullptr;
    Prepare prepare = nullptr;
    Step step = nullptr;
    Finalize finalize = nullptr;
    Close close = nullptr;
    ColumnText columnText = nullptr;
    ColumnInt64 columnInt64 = nullptr;

    bool load()
    {
        module = ::LoadLibraryExW(L"winsqlite3.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!module) return false;
        open = reinterpret_cast<Open>(::GetProcAddress(module, "sqlite3_open_v2"));
        prepare = reinterpret_cast<Prepare>(::GetProcAddress(module, "sqlite3_prepare_v2"));
        step = reinterpret_cast<Step>(::GetProcAddress(module, "sqlite3_step"));
        finalize = reinterpret_cast<Finalize>(::GetProcAddress(module, "sqlite3_finalize"));
        close = reinterpret_cast<Close>(::GetProcAddress(module, "sqlite3_close"));
        columnText = reinterpret_cast<ColumnText>(::GetProcAddress(module, "sqlite3_column_text"));
        columnInt64 = reinterpret_cast<ColumnInt64>(::GetProcAddress(module, "sqlite3_column_int64"));
        if (!open || !prepare || !step || !finalize || !close || !columnText) unload();
        return module != nullptr;
    }

    void unload()
    {
        if (module) ::FreeLibrary(module);
        module = nullptr;
        open = nullptr;
        prepare = nullptr;
        step = nullptr;
        finalize = nullptr;
        close = nullptr;
        columnText = nullptr;
        columnInt64 = nullptr;
    }
    ~SqliteApi() { unload(); }
};

static std::string itchExecutable(const std::string& toml)
{
    const std::size_t actions = findAsciiCI(toml, "[[actions]]");
    if (actions == std::string::npos) return {};
    for (std::size_t lineStart = actions + 11; lineStart < toml.size();) {
        const std::size_t lineEnd = toml.find_first_of("\r\n", lineStart);
        const std::size_t end = lineEnd == std::string::npos ? toml.size() : lineEnd;
        std::string line = trimAscii(toml.substr(lineStart, end - lineStart));
        if (startsWith(line, "[[")) break;
        if (startsWithLowerAscii(line, "path") && line.size() > 4) {
            std::size_t at = 4;
            while (at < line.size() && (line[at] == ' ' || line[at] == '\t')) ++at;
            if (at < line.size() && line[at] == '=') {
                ++at;
                while (at < line.size() && (line[at] == ' ' || line[at] == '\t')) ++at;
                if (at < line.size() && line[at] == '"') {
                    const std::size_t quote = line.find('"', at + 1);
                    if (quote != std::string::npos) return trimAscii(line.substr(at + 1, quote - at - 1));
                }
            }
        }
        lineStart = lineEnd == std::string::npos ? toml.size() : lineEnd + 1;
    }
    return {};
}

static ScanSourceResult scanItchSource(const ScanContext& context)
{
    ScanSourceResult result;
    result.ok = true;
    const std::string dbPath = joinPath(joinPath(joinPath(context.appData, "itch"), "db"), "butler.db");
    if (!isFile(dbPath)) return result;
    SqliteApi sqlite;
    if (!sqlite.load()) {
        winshun::debug("[games] itch: system winsqlite3.dll is unavailable");
        return result;
    }
    SqliteApi::sqlite3* db = nullptr;
    SqliteApi::sqlite3_stmt* statement = nullptr;
    if (sqlite.open(dbPath.c_str(), &db, 1, nullptr) != 0 || !db) {
        if (db) sqlite.close(db);
        return result;
    }
    static const char* sql = "select caves.id as caveId, caves.install_folder_path as installDir, games.title as title "
                             "from caves join games on games.id = caves.game_id";
    if (sqlite.prepare(db, sql, -1, &statement, nullptr) != 0 || !statement) {
        sqlite.close(db);
        return result;
    }
    for (;;) {
        if (scanCanceled(context)) break;
        const int step = sqlite.step(statement);
        if (step != 100) break;
        const unsigned char* caveIdText = sqlite.columnText(statement, 0);
        const unsigned char* installText = sqlite.columnText(statement, 1);
        const unsigned char* titleText = sqlite.columnText(statement, 2);
        const std::string caveId = caveIdText ? trimAscii(reinterpret_cast<const char*>(caveIdText)) : std::string();
        const std::string installDir = normalizeWindowsPath(installText ? reinterpret_cast<const char*>(installText) : "");
        const std::string title = sanitizeName(titleText ? reinterpret_cast<const char*>(titleText) : "");
        if (caveId.empty() || installDir.empty() || title.empty()) continue;
        std::string exeName;
        std::string toml;
        if (readTextFile(joinPath(installDir, ".itch.toml"), toml)) exeName = itchExecutable(toml);
        const std::string exePath = exeName.empty() ? std::string() : joinPath(installDir, exeName);
        Game game = makeGame("itch", caveId, title, "itch://caves/" + urlEncodeComponent(caveId) + "/launch",
            installDir, exePath);
        if (game.appId.empty()) continue;
        if (!isFile(exePath)) game.iconSpec = uniqueExeIcon(game);
        game.discoveryPath = dbPath;
        addPathAliases(game, exePath, installDir);
        result.games.push_back(std::move(game));
    }
    sqlite.finalize(statement);
    sqlite.close(db);
    return result;
}

struct XboxApp {
    std::string packageName;
    std::string family;
    std::string installDir;
};

static std::vector<XboxApp> enumeratePackagedApps()
{
    std::vector<XboxApp> apps;
    const std::wstring key = L"Software\\Classes\\Local Settings\\Software\\Microsoft\\Windows\\CurrentVersion\\AppModel\\Repository\\Packages";
    for (const RegistryEntry& entry : registryTree(HKEY_CURRENT_USER, key.c_str())) {
        const std::string fullName = pathBasename(entry.path);
        const std::size_t first = fullName.find('_');
        const std::size_t last = fullName.rfind('_');
        if (first == std::string::npos || last == std::string::npos || first == last) continue;
        const std::string installDir = normalizeWindowsPath(regValueCI(entry, {"PackageRootFolder"}));
        if (installDir.empty() || !isDirectory(installDir)) continue;
        XboxApp app;
        app.packageName = fullName.substr(0, first);
        app.family = app.packageName + "_" + fullName.substr(last + 1);
        app.installDir = installDir;
        apps.push_back(std::move(app));
    }
    return apps;
}

static std::vector<std::string> xboxIconCandidates(const std::string& xml, const std::string& installDir)
{
    static const char* scales[] = {"scale-200", "scale-400", "scale-150", "scale-125", "scale-100", ""};
    static const char* sizes[] = {"256", "64", "48", "44", "32", "24", "16"};
    const std::string visuals = xmlOpenTag(xml, "ShellVisuals");
    const std::string executable = xmlOpenTag(xml, "Executable");
    std::vector<std::string> logos = {
        xmlAttribute(executable, "OverrideSquare44x44Logo"),
        xmlAttribute(visuals, "Square44x44Logo"),
        xmlAttribute(executable, "OverrideLogo"),
        xmlAttribute(visuals, "Square150x150Logo"),
        xmlAttribute(visuals, "StoreLogo"),
    };
    std::set<std::string> seen;
    std::vector<std::string> files;
    for (const std::string& logo : logos) {
        if (logo.empty()) continue;
        const std::string normalized = replaceAll(logo, "/", "\\");
        const std::filesystem::path base(winshun::wide(normalized));
        const std::wstring dir = base.parent_path().wstring();
        const std::wstring stem = base.stem().wstring();
        const std::wstring extension = base.extension().wstring();
        auto add = [&](const std::wstring& fileName) {
            std::filesystem::path full;
            if (isAbsoluteWindowsPath(normalized)) full = base.parent_path() / fileName;
            else full = std::filesystem::path(winshun::wide(installDir)) / std::filesystem::path(dir) / fileName;
            const std::string candidate = normalizeWindowsPath(winshun::utf8(full.wstring()));
            if (!candidate.empty() && seen.insert(lowerAscii(candidate)).second) files.push_back(candidate);
        };
        for (const char* size : sizes) {
            for (const char* scale : scales) {
                std::wstring fileName = stem + L".targetsize-" + winshun::wide(size);
                if (*scale) fileName += L"." + winshun::wide(scale);
                fileName += extension;
                add(fileName);
            }
        }
        for (const char* scale : scales) {
            std::wstring fileName = stem;
            if (*scale) fileName += L"." + winshun::wide(scale);
            fileName += extension;
            add(fileName);
        }
        if (!isAbsoluteWindowsPath(normalized)) {
            const std::string direct = normalizeWindowsPath(joinPath(installDir, normalized));
            if (!direct.empty() && seen.insert(lowerAscii(direct)).second) files.push_back(direct);
        }
    }
    return files;
}

static ScanSourceResult scanXboxSource(const ScanContext& context)
{
    ScanSourceResult result;
    result.ok = true;
    std::vector<XboxApp> apps = enumeratePackagedApps();
    std::vector<std::string> roots;
    const std::string overrideRoot = envOr("XBOX_GAMES_ROOT");
    if (!overrideRoot.empty()) {
        roots.push_back(normalizeWindowsPath(overrideRoot));
    } else {
        roots.push_back("C:\\XboxGames");
        for (const std::string& drive : context.fixedDrives) roots.push_back(joinPath(drive, "XboxGames"));
        const std::wstring gamingServices = L"SOFTWARE\\Microsoft\\GamingServices";
        for (const RegistryEntry& entry : registryTree(HKEY_LOCAL_MACHINE, gamingServices.c_str(), context.canceled)) {
            for (const auto& [name, value] : entry.values) {
                (void)name;
                if (value.size() >= 3 && ((value[0] >= 'A' && value[0] <= 'Z') || (value[0] >= 'a' && value[0] <= 'z'))
                    && value[1] == ':' && (value[2] == '\\' || value[2] == '/')) {
                    roots.push_back(normalizeWindowsPath(value));
                }
            }
        }
    }
    std::set<std::string> seenRoots;
    std::vector<std::string> candidates;
    for (const std::string& root : roots) {
        if (!seenRoots.insert(lowerAscii(root)).second || !isDirectory(root)) continue;
        for (const std::string& name : listDirectory(root)) {
            if (scanCanceled(context)) break;
            const std::string folder = joinPath(root, name);
            if (!isDirectory(folder)) continue;
            candidates.push_back(joinPath(folder, "Content"));
            candidates.push_back(folder);
        }
    }
    for (const XboxApp& app : apps) {
        if (!app.installDir.empty()) candidates.push_back(app.installDir);
    }
    std::set<std::string> seenCandidates;
    std::set<std::string> seenGames;
    for (const std::string& rawFolder : candidates) {
        if (scanCanceled(context)) break;
        const std::string folder = normalizeWindowsPath(rawFolder);
        if (folder.empty() || !seenCandidates.insert(lowerAscii(folder)).second) continue;
        const std::string config = joinPath(folder, "MicrosoftGame.config");
        if (!isFile(config)) continue;
        std::string xml;
        if (!readTextFile(config, xml)) continue;
        const std::string visuals = xmlOpenTag(xml, "ShellVisuals");
        const std::string executableTag = xmlOpenTag(xml, "Executable");
        const std::string identity = xmlAttribute(xmlOpenTag(xml, "Identity"), "Name");
        std::string name = xmlAttribute(visuals, "DefaultDisplayName");
        const std::string exeName = xmlAttribute(executableTag, "Name");
        const std::string exeId = xmlAttribute(executableTag, "Id");
        if (identity.empty()) continue;
        if (name.empty()) name = identity;
        const XboxApp* registered = nullptr;
        int familyCount = 0;
        for (const XboxApp& app : apps) {
            if (!startsWithLowerAscii(app.family, lowerAscii(identity) + "_")) continue;
            ++familyCount;
            if (!registered && equalsLowerAscii(app.packageName, identity)) registered = &app;
        }
        if (!registered && familyCount == 1 && !exeId.empty()) {
            for (const XboxApp& app : apps) {
                if (startsWithLowerAscii(app.family, lowerAscii(identity) + "_")) {
                    registered = &app;
                    break;
                }
            }
        }
        const std::string exePath = exeName.empty() ? std::string() : normalizeWindowsPath(joinPath(folder, exeName));
        Game game = makeGame("xbox", identity, name, "", folder);
        if (game.appId.empty()) continue;
        if (registered && !exeId.empty()) game.launchUrl = "shell:AppsFolder\\" + registered->family + "!" + exeId;
        else if (isFile(exePath) && endsWithLowerAscii(exePath, ".exe")) game.launchPath = exePath;
        if (!game.launchUrl.empty()) game.launchPath.clear();
        std::string icon;
        for (const std::string& candidate : xboxIconCandidates(xml, folder)) {
            if (isFile(candidate)) {
                icon = candidate;
                break;
            }
        }
        if (icon.empty() && isFile(exePath)) icon = exePath;
        game.iconSpec = fileIconSpec(icon);
        game.discoveryPath = config;
        addPathAliases(game, exePath, folder);
        if (seenGames.insert(identity).second) result.games.push_back(std::move(game));
    }
    return result;
}

// ---------------------------------------------------------------------------
// Search records and immutable snapshots

struct GameRecord {
    std::string id;
    std::string source;
    std::string appId;
    std::string name;
    std::string launchUrl;
    std::string launchPath;
    std::string launchArgs;
    std::string installDir;
    std::string libraryRoot;
    std::string iconSpec;
    bool shortcut = false;
    bool incomplete = false;
    std::vector<TextParts> keys;
};

static int compareNames(const std::string& a, const std::string& b, bool chinese)
{
    const std::wstring wa = winshun::wide(a);
    const std::wstring wb = winshun::wide(b);
    const int result = ::CompareStringEx(chinese ? L"zh-CN" : L"en-US", NORM_IGNORECASE | SORT_DIGITSASNUMBERS,
        wa.data(), static_cast<int>(wa.size()), wb.data(), static_cast<int>(wb.size()), nullptr, nullptr, 0);
    if (result == CSTR_LESS_THAN) return -1;
    if (result == CSTR_GREATER_THAN) return 1;
    if (result == CSTR_EQUAL) return 0;
    const int ordinal = ::CompareStringOrdinal(wa.data(), static_cast<int>(wa.size()), wb.data(), static_cast<int>(wb.size()), TRUE);
    if (ordinal == CSTR_LESS_THAN) return -1;
    if (ordinal == CSTR_GREATER_THAN) return 1;
    return 0;
}

static std::unique_ptr<GameRecord> makeRecord(const Game& game)
{
    if (trimAscii(game.appId).empty() || sanitizeName(game.name).empty()) return nullptr;
    if (trimAscii(game.launchUrl).empty() && trimAscii(game.launchPath).empty()) return nullptr;
    auto record = std::make_unique<GameRecord>();
    record->source = game.source;
    record->appId = trimAscii(game.appId);
    record->id = (game.source == "steam" ? "steam-" : game.source + "-") + record->appId;
    record->name = sanitizeName(game.name);
    record->launchUrl = trimAscii(game.launchUrl);
    record->launchPath = normalizeWindowsPath(game.launchPath);
    record->launchArgs = trimAscii(game.launchArgs);
    record->installDir = normalizeWindowsPath(game.installDir);
    record->libraryRoot = normalizeWindowsPath(game.libraryRoot);
    record->iconSpec = game.iconSpec;
    record->shortcut = game.shortcut;
    record->incomplete = game.incomplete;

    std::vector<std::string> rawNames;
    rawNames.push_back(record->name);
    if (!game.manifestName.empty()) rawNames.push_back(game.manifestName);
    for (const std::string& alias : game.aliases) rawNames.push_back(alias);
    std::set<std::string> seen;
    for (const std::string& raw : rawNames) {
        if (record->keys.size() >= 16) break;
        const std::string name = sanitizeName(raw);
        if (name.empty()) continue;
        TextParts parts = analyzeText(name);
        if (parts.compact.empty() || !seen.insert(parts.compact).second) continue;
        record->keys.push_back(std::move(parts));
    }
    if (record->keys.empty()) return nullptr;
    return record;
}

struct Snapshot {
    std::vector<GameRecord> games;
    std::unordered_map<std::string, std::size_t> byId;
    std::unordered_map<std::string, std::size_t> bySourceApp;
    std::map<std::string, int> counts;
    std::vector<std::string> scannedSources;
    std::uint64_t generation = 0;
};

static std::string sourceAppKey(const std::string& source, const std::string& appId)
{
    return lowerAscii(source) + "\x1f" + lowerAscii(trimAscii(appId));
}

static std::shared_ptr<Snapshot> buildSnapshot(std::vector<GameRecord> games, std::uint64_t generation)
{
    auto snapshot = std::make_shared<Snapshot>();
    snapshot->generation = generation;
    snapshot->games = std::move(games);
    std::sort(snapshot->games.begin(), snapshot->games.end(), [](const GameRecord& a, const GameRecord& b) {
        const int byName = compareNames(a.name, b.name, false);
        if (byName != 0) return byName < 0;
        return a.id < b.id;
    });
    snapshot->games.erase(std::unique(snapshot->games.begin(), snapshot->games.end(),
        [](const GameRecord& a, const GameRecord& b) { return a.id == b.id; }), snapshot->games.end());
    for (std::size_t i = 0; i < snapshot->games.size(); ++i) {
        const GameRecord& game = snapshot->games[i];
        snapshot->byId[game.id] = i;
        snapshot->bySourceApp[sourceAppKey(game.source, game.appId)] = i;
        snapshot->counts[game.source] += 1;
    }
    return snapshot;
}

static std::string refreshIntervalOverride()
{
    return envOr("GAMES_REFRESH_SECONDS");
}

static std::chrono::seconds refreshDelayFor(const Snapshot& snapshot)
{
    const std::string overrideSeconds = refreshIntervalOverride();
    if (!overrideSeconds.empty()) {
        try {
            const long long seconds = std::stoll(overrideSeconds);
            if (seconds > 0) return std::chrono::seconds(std::min<long long>(seconds, 86400));
        } catch (...) {
        }
    }
    return snapshot.games.empty() ? std::chrono::seconds(60) : std::chrono::seconds(300);
}

static ScanSourceResult scanSource(const std::string& source, const ScanContext& context)
{
    if (source == "steam") return scanSteamSource(context);
    if (source == "epic") return scanEpicSource(context);
    if (source == "gog") return scanGogSource(context);
    if (source == "ubisoft") return scanUbisoftSource(context);
    if (source == "ea") return scanEaSource(context);
    if (source == "battlenet") return scanBattleNetSource(context);
    if (source == "xbox") return scanXboxSource(context);
    if (source == "itch") return scanItchSource(context);
    return {};
}

static std::shared_ptr<Snapshot> buildNextSnapshot(const ScanContext& context, const Snapshot* previous,
    std::uint64_t generation, std::chrono::milliseconds& duration)
{
    const auto started = std::chrono::steady_clock::now();
    std::vector<GameRecord> nextGames;
    std::vector<std::string> scannedSources;
    std::map<std::string, int> perSource;
    const std::vector<std::string> enabled = enabledSources();
    for (const std::string& source : enabled) {
        if (scanCanceled(context)) return {};
        const auto sourceStarted = std::chrono::steady_clock::now();
        ScanSourceResult found;
        try {
            found = scanSource(source, context);
        } catch (const std::exception& error) {
            found.ok = false;
            found.error = error.what();
        }
        scannedSources.push_back(source);
        if (!found.ok) {
            winshun::debug("[games] source failed: " + source + " (" + found.error + ")");
            int retained = 0;
            if (previous) {
                const auto old = previous->counts.find(source);
                if (old != previous->counts.end()) retained = old->second;
                for (const GameRecord& oldGame : previous->games) {
                    if (oldGame.source == source) nextGames.push_back(oldGame);
                }
            }
            winshun::debug("[games] " + source + ": retained " + std::to_string(retained) + " previous rows");
            continue;
        }
        std::set<std::string> seenIds;
        int added = 0;
        for (const Game& raw : found.games) {
            if (scanCanceled(context)) return {};
            std::unique_ptr<GameRecord> record = makeRecord(raw);
            if (!record) continue;
            // The same source can encounter an installation through several
            // registry keys. Keep one row per stable launcher ID.
            if (!seenIds.insert(record->id).second) continue;
            nextGames.push_back(std::move(*record));
            ++added;
        }
        perSource[source] = added;
        const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - sourceStarted).count();
        winshun::debug("[games] " + source + ": " + std::to_string(added) + " rows in " + std::to_string(ms) + " ms");
    }
    if (scanCanceled(context)) return {};
    auto snapshot = buildSnapshot(std::move(nextGames), generation);
    snapshot->scannedSources = std::move(scannedSources);
    duration = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - started);
    return snapshot;
}

// ---------------------------------------------------------------------------
// Pre-normalized matching. Query time never touches the filesystem.

static int scoreToken(const TextParts& prepared, const std::string& appId, const std::string& token)
{
    int score = 0;
    const auto raise = [&score](int value) { if (value > score) score = value; };
    const std::string foldedAppId = compactText(appId);
    if (!foldedAppId.empty() && token == foldedAppId) raise(140);
    if (token == prepared.normalized) raise(120);
    if (token == prepared.compact) raise(112);
    if (!prepared.initials.empty() && token == prepared.initials) raise(106);
    if (startsWith(prepared.normalized, token)) raise(92);
    if (startsWith(prepared.compact, token)) raise(86);
    if (!prepared.initials.empty() && startsWith(prepared.initials, token)) raise(84);
    for (const std::string& word : prepared.words) {
        if (startsWith(word, token)) {
            raise(80);
            break;
        }
    }
    if (contains(prepared.normalized, token)) raise(70);
    if (contains(prepared.compact, token)) raise(64);
    if (!prepared.initials.empty() && contains(prepared.initials, token)) raise(58);
    if (!foldedAppId.empty() && startsWith(foldedAppId, token)) raise(48);
    return score;
}

static bool inlineTokenRelevant(const TextParts& prepared, const std::string& token, int tokenScore)
{
    const std::string compact = compactText(token);
    const std::size_t length = codepointCount(compact);
    if (length == 0) return false;
    if (tokenScore >= 84) return true;
    if (tokenScore >= 80) {
        if (std::find(prepared.words.begin(), prepared.words.end(), token) != prepared.words.end()) return true;
        return containsCjk(token) ? length >= 2 : length >= 3;
    }
    if (tokenScore >= 48) {
        if (allDigits(token)) return token.size() >= 3;
        return containsCjk(token) ? length >= 2 : length >= 4;
    }
    return false;
}

static int hostScoreFor(int tokenScore)
{
    if (tokenScore >= 140) return 100;
    if (tokenScore >= 120) return 99;
    if (tokenScore >= 112) return 96;
    if (tokenScore >= 106) return 94;
    if (tokenScore >= 92) return 88;
    if (tokenScore >= 86) return 80;
    if (tokenScore >= 84) return 78;
    if (tokenScore >= 80) return 72;
    if (tokenScore >= 70) return 58;
    if (tokenScore >= 64) return 52;
    if (tokenScore >= 58) return 46;
    if (tokenScore >= 48) return 64;
    return 50;
}

static int normalizeLimit(int limit, int fallback = 100)
{
    if (limit <= 0) return fallback;
    return std::min(200, std::max(1, limit));
}

struct RankedRecord {
    const GameRecord* game = nullptr;
    int score = 0;
    int itemScore = 0;
};

static std::vector<RankedRecord> rankRecords(const std::vector<GameRecord>& games, const std::string& text,
    bool inlineSearch, bool chinese, std::size_t cap = 0)
{
    const std::string normalized = normalizeText(text);
    const std::vector<std::string> tokens = splitSpaces(normalized);
    std::vector<RankedRecord> ranked;
    if (tokens.empty()) return ranked;
    const std::string compactQuery = compactText(normalized);
    if (inlineSearch && codepointCount(compactQuery) < 2) return ranked;
    for (const GameRecord& game : games) {
        int score = 0;
        int weakest = std::numeric_limits<int>::max();
        bool matches = true;
        for (const std::string& token : tokens) {
            int bestTokenScore = 0;
            for (const TextParts& key : game.keys) {
                const int tokenScore = scoreToken(key, game.appId, token);
                if (tokenScore <= 0) continue;
                if (inlineSearch && !inlineTokenRelevant(key, token, tokenScore)) continue;
                if (tokenScore > bestTokenScore) bestTokenScore = tokenScore;
            }
            if (bestTokenScore <= 0) {
                matches = false;
                break;
            }
            score += bestTokenScore;
            weakest = std::min(weakest, bestTokenScore);
        }
        if (!matches) continue;
        int itemScore = 0;
        if (inlineSearch) {
            bool exact = false;
            bool initials = false;
            for (const TextParts& key : game.keys) {
                if (!compactQuery.empty() && compactQuery == key.compact) exact = true;
                if (!compactQuery.empty() && !key.initials.empty() && compactQuery == key.initials) initials = true;
            }
            if (exact) weakest = std::max(weakest, 112);
            else if (initials) weakest = std::max(weakest, 106);
            itemScore = hostScoreFor(weakest);
        }
        ranked.push_back({&game, score, itemScore});
    }
    const auto less = [chinese](const RankedRecord& a, const RankedRecord& b) {
        if (a.score != b.score) return a.score > b.score;
        const int byName = compareNames(a.game->name, b.game->name, chinese);
        if (byName != 0) return byName < 0;
        return a.game->id < b.game->id;
    };
    if (cap > 0 && ranked.size() > cap) {
        std::partial_sort(ranked.begin(), ranked.begin() + static_cast<std::ptrdiff_t>(cap), ranked.end(), less);
        ranked.resize(cap);
    } else {
        std::sort(ranked.begin(), ranked.end(), less);
    }
    return ranked;
}

static std::vector<const GameRecord*> listRecords(const std::vector<GameRecord>& games, int limit, bool chinese)
{
    std::vector<const GameRecord*> rows;
    rows.reserve(games.size());
    for (const GameRecord& game : games) rows.push_back(&game);
    const auto less = [chinese](const GameRecord* a, const GameRecord* b) {
        const int byName = compareNames(a->name, b->name, chinese);
        if (byName != 0) return byName < 0;
        return a->id < b->id;
    };
    const std::size_t cap = static_cast<std::size_t>(normalizeLimit(limit));
    if (rows.size() > cap) {
        std::partial_sort(rows.begin(), rows.begin() + static_cast<std::ptrdiff_t>(cap), rows.end(), less);
        rows.resize(cap);
    } else {
        std::sort(rows.begin(), rows.end(), less);
    }
    return rows;
}

static std::vector<RankedRecord> suggestRecords(const std::vector<GameRecord>& games, const std::string& text,
    int limit, bool chinese)
{
    const std::size_t cap = static_cast<std::size_t>(std::min(normalizeLimit(limit, 3), 3));
    return rankRecords(games, text, true, chinese, cap);
}

static std::vector<const GameRecord*> searchRecords(const std::vector<GameRecord>& games, const std::string& text,
    int limit, bool chinese)
{
    const std::size_t cap = static_cast<std::size_t>(normalizeLimit(limit));
    std::vector<const GameRecord*> rows;
    const std::string normalized = normalizeText(text);
    if (normalized.empty()) return listRecords(games, limit, chinese);
    for (const RankedRecord& entry : rankRecords(games, text, false, chinese, cap)) {
        if (rows.size() >= cap) break;
        rows.push_back(entry.game);
    }
    return rows;
}

static bool isRefreshText(const std::string& text)
{
    const std::string folded = lowerAscii(trimAscii(normalizeText(text)));
    return folded == "刷新" || folded == "重新扫描" || folded == "重扫" || folded == "refresh" || folded == "rescan";
}

// ---------------------------------------------------------------------------
// Result rows and actions

static Item statusItem(const std::string& lang, const std::string& id, const std::string& titleKey,
    const std::string& subtitleKey, const std::map<std::string, std::string>& vars = {},
    const std::string& icon = "ph:warning-circle")
{
    const std::string title = formatMessage(lang, titleKey, vars);
    Item item("status:" + id, title, formatMessage(lang, subtitleKey, vars));
    item.withIcon(icon).withCopy(title).invalid();
    return item;
}

static std::string recordSubtitle(const GameRecord& game, const std::string& lang)
{
    std::vector<std::string> parts;
    if (game.shortcut) {
        parts.push_back(sourceLabel(game.source));
        parts.push_back(formatMessage(lang, "shortcut"));
    } else {
        parts.push_back(sourceLabel(game.source));
        if (!game.appId.empty()) parts.push_back("AppID " + game.appId);
    }
    if (game.incomplete) parts.push_back(formatMessage(lang, "incomplete"));
    std::string subtitle;
    for (std::size_t i = 0; i < parts.size(); ++i) {
        if (i) subtitle += " \u00B7 ";
        subtitle += parts[i];
    }
    return subtitle;
}

static Item recordToItem(const GameRecord& game, const std::string& lang)
{
    Item item(game.id, game.name, recordSubtitle(game, lang));
    JsonObject data {{"id", game.id}, {"source", game.source}, {"appId", game.appId}};
    if (game.source == "steam") {
        data["steamUrl"] = game.launchUrl;
        if (!game.libraryRoot.empty()) data["library"] = game.libraryRoot;
        if (game.shortcut) data["shortcut"] = true;
    }
    item.withIcon(game.iconSpec.empty() ? sourceFallbackIcon(game.source) : game.iconSpec)
        .withCopy(game.name)
        .favoritable()
        .withData(Json(std::move(data)));
    return item;
}

struct ItemIdentity {
    std::string source;
    std::string appId;
    std::string id;
};

static std::string jsonScalarText(const Json& value)
{
    if (value.isString()) return value.toString();
    if (value.isNumber()) return std::to_string(value.toInt());
    return {};
}

static bool knownSource(const std::string& source)
{
    for (const auto& [id, label] : sourceTable()) {
        (void)label;
        if (id == source) return true;
    }
    return false;
}

static std::string recordIdFor(const std::string& source, const std::string& appId)
{
    return (source == "steam" ? "steam-" : source + "-") + trimAscii(appId);
}

static ItemIdentity identityFromItem(const Json& item)
{
    ItemIdentity identity;
    if (!item.isObject()) return identity;
    const Json& data = item["data"];
    if (data.isObject()) {
        identity.source = lowerAscii(trimAscii(jsonScalarText(data["source"])));
        identity.appId = trimAscii(jsonScalarText(data["appId"]));
        if (identity.appId.empty()) identity.appId = trimAscii(jsonScalarText(data["appid"]));
        if (identity.source.empty() && (data["steamUrl"].isString() || data["shortcut"].isBool())) identity.source = "steam";
        const std::string dataId = trimAscii(jsonScalarText(data["id"]));
        if (!dataId.empty()) identity.id = dataId;
    }
    std::string itemId = item["id"].isString() ? trimAscii(item["id"].toString()) : std::string();
    if (!startsWith(itemId, "status:")) {
        for (const auto& [source, label] : sourceTable()) {
            (void)label;
            const std::string prefix = source + "-";
            if (startsWith(itemId, prefix)) {
                if (identity.source.empty()) identity.source = source;
                if (identity.appId.empty()) identity.appId = itemId.substr(prefix.size());
                break;
            }
        }
        if (identity.id.empty()) identity.id = itemId;
    }
    if (identity.source.empty() && !identity.appId.empty()) identity.source = "steam";
    if (identity.id.empty() && !identity.source.empty() && !identity.appId.empty()) identity.id = recordIdFor(identity.source, identity.appId);
    if (!identity.id.empty() && (identity.source.empty() || identity.appId.empty())) {
        for (const auto& [source, label] : sourceTable()) {
            (void)label;
            const std::string prefix = source + "-";
            if (startsWith(identity.id, prefix)) {
                identity.source = source;
                identity.appId = identity.id.substr(prefix.size());
                break;
            }
        }
    }
    if (!knownSource(identity.source)) return {};
    return identity;
}

static const GameRecord* findRecord(const Snapshot& snapshot, const ItemIdentity& identity)
{
    if (!identity.source.empty() && !identity.appId.empty()) {
        auto byApp = snapshot.bySourceApp.find(sourceAppKey(identity.source, identity.appId));
        if (byApp != snapshot.bySourceApp.end()) return &snapshot.games[byApp->second];
    }
    if (!identity.id.empty()) {
        auto byId = snapshot.byId.find(identity.id);
        if (byId != snapshot.byId.end()) return &snapshot.games[byId->second];
    }
    return nullptr;
}

class GamesPlugin : public winshun::Plugin {
public:
    GamesPlugin() = default;
    ~GamesPlugin() override { stopWorker(); }

    std::string name() const override
    {
        return pickLocale(locale()) == "zh" ? "游戏启动器" : "Game Launcher";
    }

    void initialized() override
    {
        winshun::debug("[games] initialized (locale=" + locale() + ")");
        startWorker();
    }

protected:
    Items query(const winshun::Query& q) override
    {
        const std::string lang = pickLocale(locale());
        const bool chinese = lang == "zh";
        const bool defaultSearch = q.trigger == "push" || q.trigger == "regex";
        if (!q.command.empty() && q.command != "games") {
            return defaultSearch ? Items {} : Items {invalidQueryItem(lang)};
        }
        if (defaultSearch && !settings()["defaultSearch"].toBool(true)) return {};

        if (!defaultSearch && isRefreshText(q.text)) {
            requestScan();
            return Items {statusItem(lang, "refreshing", "refreshingTitle", "refreshingSubtitle", {}, "ph:arrows-clockwise")};
        }

        const std::shared_ptr<const Snapshot> snapshot = currentSnapshot();
        if (defaultSearch) {
            if (!snapshot || snapshot->games.empty()) return {};
            try {
                Items items;
                for (const RankedRecord& entry : suggestRecords(snapshot->games, q.text, q.limit, chinese)) {
                    Item item = recordToItem(*entry.game, lang);
                    item.withScore(entry.itemScore);
                    items.push_back(std::move(item));
                }
                return items;
            } catch (const std::exception& error) {
                winshun::debug(std::string("[games] query failed: ") + error.what());
                return {};
            }
        }

        if (!snapshot) {
            return Items {statusItem(lang, "indexing", "loadingTitle", "loadingSubtitle", {}, "ph:hourglass")};
        }
        if (snapshot->games.empty()) {
            return Items {statusItem(lang, "no-games", "noGamesTitle", "noGamesSubtitle",
                {{"sources", std::to_string(snapshot->scannedSources.size())}}, "ph:info")};
        }
        try {
            const std::string trimmed = trimAscii(q.text);
            if (normalizeText(trimmed).empty()) {
                Items items;
                for (const GameRecord* game : listRecords(snapshot->games, q.limit, chinese)) {
                    items.push_back(recordToItem(*game, lang));
                }
                return items;
            }
            const std::vector<const GameRecord*> matched = searchRecords(snapshot->games, trimmed, q.limit, chinese);
            if (matched.empty()) {
                return Items {statusItem(lang, "no-match", "noMatchTitle", "noMatchSubtitle",
                    {{"query", toOneLine(trimmed, 60)}, {"count", std::to_string(snapshot->games.size())}},
                    "ph:magnifying-glass")};
            }
            Items items;
            items.reserve(matched.size());
            for (const GameRecord* game : matched) items.push_back(recordToItem(*game, lang));
            return items;
        } catch (const std::exception& error) {
            winshun::debug(std::string("[games] query failed: ") + error.what());
            return Items {internalErrorItem(error.what(), lang)};
        }
    }

    winshun::Effects action(const winshun::ActionRequest& request) override
    {
        const std::string lang = pickLocale(locale());
        const auto notify = [](const std::string& text) {
            return winshun::Effects {winshun::effect::keep(), winshun::effect::notify(text)};
        };
        if (request.action != "launch" && request.action != "default") {
            return notify(formatMessage(lang, "actionUnknown"));
        }
        const ItemIdentity identity = identityFromItem(request.item);
        if (identity.source.empty() || identity.appId.empty() || identity.id.empty()) {
            return notify(formatMessage(lang, "actionInvalid"));
        }
        std::shared_ptr<const Snapshot> snapshot = currentSnapshot();
        if (!snapshot) snapshot = waitForSnapshot(std::chrono::milliseconds(800));
        if (!snapshot) return notify(formatMessage(lang, "actionLoading"));
        const GameRecord* game = findRecord(*snapshot, identity);
        if (!game) {
            return notify(formatMessage(lang, "actionNotInstalled", {{"appId", identity.appId}, {"id", identity.id}}));
        }
        if (game->launchPath.empty() && game->launchUrl.empty()) {
            return notify(formatMessage(lang, "actionTargetMissing", {{"name", game->name}}));
        }
        Json open;
        if (!game->launchPath.empty()) {
            if (!isFile(game->launchPath)) {
                return notify(formatMessage(lang, "actionTargetMissing", {{"name", game->name}}));
            }
            Json::Object object {{"type", "open"}, {"path", game->launchPath}};
            if (!game->launchArgs.empty()) object["args"] = game->launchArgs;
            open = Json(std::move(object));
        } else {
            open = winshun::effect::openUrl(game->launchUrl);
        }
        return winshun::Effects {std::move(open), winshun::effect::hide()};
    }

    void shuttingDown() override { stopWorker(); }

private:
    static Item invalidQueryItem(const std::string& lang)
    {
        return statusItem(lang, "invalid-query", "invalidQueryTitle", "invalidQuerySubtitle");
    }

    static Item internalErrorItem(const std::string& detail, const std::string& lang)
    {
        return statusItem(lang, "load-error", "internalErrorTitle", "internalErrorSubtitle",
            {{"detail", toOneLine(detail, 140)}});
    }

    std::shared_ptr<const Snapshot> currentSnapshot() const
    {
        std::lock_guard<std::mutex> lock(mutex_);
        return snapshot_;
    }

    std::shared_ptr<const Snapshot> waitForSnapshot(std::chrono::milliseconds timeout)
    {
        std::unique_lock<std::mutex> lock(mutex_);
        wake_.wait_for(lock, timeout, [this] { return snapshot_ != nullptr || stop_; });
        return snapshot_;
    }

    void requestScan()
    {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            scanRequested_ = true;
        }
        wake_.notify_one();
    }

    void startWorker()
    {
        if (worker_.joinable()) return;
        stop_ = false;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            scanRequested_ = true;
        }
        worker_ = std::thread([this] { workerLoop(); });
    }

    void stopWorker()
    {
        if (!worker_.joinable()) return;
        stop_ = true;
        wake_.notify_all();
        if (worker_.get_id() != std::this_thread::get_id()) worker_.join();
    }

    void workerLoop()
    {
        ::SetThreadPriority(::GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
        std::shared_ptr<const Snapshot> previous;
        std::uint64_t generation = 0;
        auto delay = std::chrono::seconds(0);
        for (;;) {
            {
                std::unique_lock<std::mutex> lock(mutex_);
                if (stop_) break;
                if (!scanRequested_) {
                    wake_.wait_for(lock, delay, [this] { return stop_ || scanRequested_; });
                }
                if (stop_) break;
                scanRequested_ = false;
            }
            const ScanContext context = makeScanContext(&stop_);
            std::chrono::milliseconds duration(0);
            std::shared_ptr<Snapshot> next = buildNextSnapshot(context, previous.get(), ++generation, duration);
            if (!next || stop_) break;
            {
                std::lock_guard<std::mutex> lock(mutex_);
                snapshot_ = next;
            }
            previous = next;
            wake_.notify_all();
            winshun::debug("[games] indexed " + std::to_string(next->games.size()) + " games in "
                + std::to_string(duration.count()) + " ms");
            refresh();
            delay = refreshDelayFor(*next);
        }
    }

    mutable std::mutex mutex_;
    std::condition_variable wake_;
    std::shared_ptr<const Snapshot> snapshot_;
    std::thread worker_;
    std::atomic_bool stop_ {false};
    bool scanRequested_ = false;
};
