# Steam 游戏启动器 · `winshun-steam`

Win顺（WinShun）插件：搜索并启动本机已安装的 Steam 游戏，使用每个游戏自己的本地图标；游戏名跟随本机 Steam 显示语言，中文名和英文原名都能搜，Enter 打开 Steam 游戏链接。

- 项目名：`winshun-steam`
- 插件 ID：`linnkzzz.steam`
- 版本：`0.1.0`
- 作者：`linnkzzz`
- 仓库：<https://github.com/linnkzzz/winshun-steam>
- 许可：MIT（见 [LICENSE](LICENSE)）
- 最低 Win顺 版本：`0.25.0`（结果行使用 `file:` / `ph:` 图标）
- 运行时：Windows x64 的 `steam-games.exe`（C++17，单文件约 556 KB，**不需要 Node.js、Python 或 PowerShell**）

插件 ID 为 `linnkzzz.steam`：前缀 `linnkzzz` 与 GitHub 账号一致，后缀 `steam` 是插件名；项目/仓库名为 `winshun-steam`，界面显示名仍为“Steam 游戏启动器”。插件库要求 ID 写成“作者.名字”，`winshun.` 开头保留给官方插件。

查询只读取本机 Steam 安装信息、游戏清单、appinfo 缓存和游戏图标，不会启动任何程序、不写文件、不修改剪贴板、不改 Win顺 数据或开始菜单。只有用户在结果行上按 Enter（或通过显式 `action`）时才会打开 `steam://rungameid/<AppID>`。

## 功能

- **默认搜索直接找游戏**：在 Win顺 的「全部」里输入 `cs2`、`730`、`鬼谷`、`黄金矿工`、`rdr2`、`red dead` 等（2 个字符以上），匹配的已安装 Steam 游戏会以最多 3 行、带匹配分数的插件结果混排在「全部」里。
- **按本机 Steam 显示语言展示名称**：例如本机 Steam 使用简体中文时，AppID `4815320` 显示为 `黄金矿工:派对狂欢`；搜索 `黄金矿工` 或英文原名 `gold miner` 都能找到它，结果标题和复制文本始终是本地化名称。
- **游戏自己的图标**：结果行优先取游戏主程序 exe 的 Windows 图标；`rdr2` 行显示 RDR2 的红黑游戏图标，按 Enter 打开 `steam://rungameid/1174180`。
- **精简的启动器副标题**：正常游戏行只显示 `AppID <id>`，不显示文件大小和 Steam 库目录；安装不完整时额外显示“安装未完成 / installation incomplete”。
- 输入 `steam ` 或 `游戏 ` 进入关键字模式，列出全部已安装的 Steam 游戏并保留完整的空状态/错误提示。
- 按本地化游戏名、英文原名、AppID、首字母缩写搜索：`steam cs2`、`steam 730`、`steam rdr2`、`steam red dead`、`steam hl2`、`steam 鬼谷`、`steam 黄金矿工`、`steam gold miner`。
- 多词按 AND 组合；忽略大小写、全角/半角差异和标点（Unicode NFKC + 不区分语言的大小写归并）。
- 每行 `copy` 为当前显示的游戏名（本地化名优先）；每行带 `favorite: true`，可以右键加入收藏夹。
- 支持 Steam 多库（`libraryfolders.vdf` + 各库 `steamapps/appmanifest_*.acf`），新旧两种 VDF 库格式都能读取；缺失的库（例如未挂载的盘）跳过并记日志，不会伪造结果。
- 空输入、无匹配、Steam 不存在、Steam 安装不完整、清单损坏/不可读、无已安装游戏等情况都有明确的单行提示（`valid: false`，不可 Enter 启动）。
- 界面文案跟随 `initialize` 的 `locale`：`zh*` 使用中文，其他使用英文。

## 本地化名称与 Steam 语言

游戏名称优先使用 Steam 客户端本地缓存的 appinfo，而不是 `appmanifest_*.acf` 里的英文 `name`：

1. **名称来源**：`<Steam>\appcache\appinfo\appinfo_XX.vdf`（当前 Steam 客户端的 v42 分片格式）。每个 AppID 只落在其中一个分片里；插件读取该分片的 `common.name_localized.<Steam 语言>`，没有对应语言时使用同一分片里的 `common.name`。
2. **Steam 显示语言**：先读 `HKCU\Software\Valve\Steam\Language`，读不到时再读 `HKCU\Software\Valve\Steam\steamglobal\Language`，都没有时使用 `english`。这是 Steam 客户端的显示语言，与 Win顺 的界面语言 `locale` 无关；例如 Win顺 是中文界面、Steam 是英文时，游戏名仍按 Steam 的英文显示。
3. **回退顺序**：appinfo 中的对应语言名 → appinfo 的 `common.name` → `appmanifest_*.acf` 的英文 `name`。appinfo 不存在、无法读取、不是受支持的 v42 分片，或没有这个 AppID 时，插件保留清单名，不影响搜索与启动。
4. **只做精确语言匹配**：Steam 是 `schinese` 时只采用 `schinese`，不会用 `sc_schinese` 或 `tchinese` 代替。因此 `Counter-Strike 2`、`Dota 2` 这类 appinfo 只提供 `sc_schinese` 的条目会回退为英文，与 Steam 普通库中显示的名称保持一致。
5. **英文原名仍是搜索别名**：搜索时同时匹配本地化显示名和 `appmanifest` 的英文原名，每个词取两边较高的分数；显示标题、`copy` 文本和排序使用本地化名。这样中文用户可以搜 `黄金矿工`，习惯英文名的用户仍可搜 `gold miner`、`rdr2`、`cs2`。图标的主程序 exe 匹配仍以英文清单名、安装目录名为依据。

本地化名按分片文件的 mtime/size 缓存在进程内存中；Steam 更新 appinfo 后，下一次查询会重新读取对应分片。测试和便携环境可用环境变量 `STEAM_GAMES_LANGUAGE` 覆盖 Steam 语言检测（例如 `schinese`、`tchinese`、`english`），不设置时使用上述注册表值。

### 直接搜索开关

插件设置里有一个 `bool` 项：

| 键 | 类型 | 默认值 | 说明 |
| --- | --- | --- | --- |
| `defaultSearch` | `bool` | `true` | 是否在 Win顺 的「全部」里把插件结果混入默认搜索。关闭后 `push` / `regex` 查询直接返回空数组，不读取 Steam 数据；`steam ` / `游戏 ` 关键字搜索、图标、收藏和 `launch` 动作都不受影响。 |

设置由 Win顺 保存并合并，修改后下一次查询立即生效，无需重启进程；不需要额外权限。

## 置顶效果与 Win顺 的排序

Win顺 的结果合并有固定优先级：运行中的窗口、最近打开的项目、收藏项，以及名称完全匹配的应用，会排在插件 `push` 行之前；插件协议不能覆盖这些行。

实际效果：

- 没有最近同名文件/运行窗口时，插件游戏行就在最上面。例如 `rdr2` 的第一行是 `Red Dead Redemption 2`（插件行 `winshun-plugin:linnkzzz.steam/games/steam-1174180`，带 `RDR2.exe` 游戏图标），后面才是 `RDR2.exe`、`PlayRDR2.exe` 文件行。
- 如果最近打开过 `cs2.exe` 或游戏正在运行，Win顺 会把“正在运行的 Counter-Strike 2”窗口或最近的 `cs2.exe` 放在插件行之前；要把某一行固定在顶部，请在游戏行上右键“加入收藏夹”。
- 插件不会把游戏注册成开始菜单快捷方式：那条路径指向 `steam.exe`，在 Win顺 里只是“Steam 启动器应用”，图标、副标题和收藏都归属启动器，并不是某个 Steam 游戏。

## 游戏图标的来源

图标查找完全在本地、只读，按以下顺序：

1. 从 `appmanifest_*.acf` 的 `installdir` 和所属库得到 `steamapps\common\<installdir>`；
2. 在安装目录（最多向下 3 层，跳过 `_commonredist`、`EasyAntiCheat`、DirectX 等目录）查找 `.exe`；
3. 跳过卸载程序、安装器、崩溃处理器、反作弊启动器等 helper（如 `UnityCrashHandler64.exe`、`unins*.exe`、`GoldMinerGuard.exe`、`start_protected_game.exe`、`vconsole2.exe` 不会误胜出）；
4. 按“文件名与游戏名/安装目录名/首字母的匹配程度 → 目录层级 → 文件大小”打分选择主程序：例如 `cs2.exe` 胜过 `vconsole2.exe`，`RDR2.exe` 胜过 `PlayRDR2.exe`，`hl2.exe` 胜过 `bin\elementviewer.exe`；
5. 把 `file:<exe 路径>` 作为结果行 `icon` 交给 Win顺；没有可用 exe 时回退为 `ph:steam-logo`。

查找结果按 AppID/清单路径/安装目录缓存在进程内存中，只在该游戏第一次出现在结果里时扫描一次，不会在每次击键时重新扫描或加载重资源。图标路径不写盘，也不使用网络或 Steam Web API。

## 安装与启用

只需要 Windows 10/11 x64 和 Win顺 0.25.0+；插件自带编译好的 `steam-games.exe`，用户机器不需要安装编译器或脚本运行时。

方式一（Win顺 设置 → 插件 → 已安装，选择本文件夹安装后打开开关）。

方式二（先在 Win顺 设置 → AI 助手 打开命令行连接）：

```powershell
ws plugin install .\winshun-steam
ws plugin enable linnkzzz.steam
```

新装的插件默认关闭；首次打开时 Win顺 会列出并请你确认本插件声明的权限：

| 权限 | 本插件为什么需要 |
| --- | --- |
| `processes` | 按 Enter 时由 Win顺 打开 `steam://rungameid/<AppID>`（非网页链接，需要该权限才能交给系统打开） |
| `files:read` | 读取 `libraryfolders.vdf`、各库的 `appmanifest_*.acf`、Steam 的 `appcache\appinfo\appinfo_*.vdf`，以及游戏安装目录中的 exe 以取得本地图标 |

本插件**不申请** `files:write`、`elevated`、`network` / `network:listen`、`ui`、`clipboard:*`、`notifications` 等其他权限，不写文件、不联网、不改开始菜单、不改 Win顺 设置或收藏文件。安装所有插件都需要用户确认权限；这是 Win顺 的安装流程。

## 发布到插件库

社区包只要包含 `.exe` 或 `.dll`，插件库就会自动把条目记成 `review: "unreviewed-native"`，客户端显示“未审核的原生插件”。这是插件库的收录类别，不是 `plugin.json` 的字段，作者不能自行标记成 `reviewed` 或 `official`，后续版本也不能移除这个标记；安装和每次更新都需要用户单独确认。

因此，当前的社区 C++ 原生包**无法在保留 exe 的前提下去掉这个标记**。只有两条路可以避免它：

- 发布不带 exe/dll 的脚本包，由维护者按普通脚本插件流程审核；这会失去 C++ 常驻的低内存优势，也需要用户安装对应的脚本运行时，不推荐。
- 成为 Win顺 官方原生插件，由主仓库官方入口白名单发布；这不是社区投稿流程，不能靠改 `plugin.json` 或写 `winshun.` 开头获得。

投稿时还需要公开源码仓库、许可证、对应的源码标签/提交、构建说明，以及 `minWinShun >= 0.22.0`。审核状态表示维护者是否读过该版本代码，不等于安全认证；`sha256` 只证明下载完整。

## 使用

### 默认搜索（直接输入，无需关键字）

设置项 `defaultSearch` 默认开启。在 Win顺 的「全部」范围直接输入：

| 直接输入 | 默认搜索里出现的游戏行 |
| --- | --- |
| `cs2` | `Counter-Strike 2`（首字母缩写精确，分数 94） |
| `730` | `Counter-Strike 2`（AppID 精确，分数 100） |
| `1468` | AppID 前缀（3 位以上数字才会触发，分数 64） |
| `鬼谷` / `八荒` | `鬼谷八荒`（标题前缀 88 / 中文子串 58） |
| `黄金矿工` / `gold miner` | `黄金矿工:派对狂欢`（中文标题前缀 88 / 英文别名多词匹配 72） |
| `rdr2` / `red dead` | `Red Dead Redemption 2`（94 / 72） |
| `half` / `hl2` | `Half-Life 2`（88 / 94） |
| `counter strike 2` | `Counter-Strike 2`（整串去标点后完全一致，96） |
| `st`、`tri`、`zzz` | 不把 Counter-Strike 2 等弱相关游戏推上来（`st` 只可能匹配首词以 st 开头的条目） |

- 清单里的 `triggers: [{ "push": { "minLength": 2, "maxItems": 3 } }]`：Win顺 在「全部」里每输入 2–64 个字符都会把整段输入作为 `trigger: "push"` 的查询发给插件，插件最多返回 3 行，每行带 0–100 的 `score`，由 Win顺 和应用、文件一起混排。
- 关闭 `defaultSearch` 后，所有默认搜索 `push` / `regex` 查询都返回空数组，不读取 Steam 数据；输入 `steam cs2` 或 `steam ` 仍会进入关键字模式。
- **默认搜索只返回真正的游戏行**，绝不返回 `status:*` 提示行：没有匹配、输入太短/只有标点、没装 Steam、Steam 清单损坏、还没装游戏等情况一律返回空列表，不影响其他搜索结果。
- **弱匹配会被忽略**：默认搜索只接受完整标题、标题/紧凑标题/首字母缩写的前缀、单词前缀（拉丁词 3 个字符以上，或整词如 `V`、`2`）、中文/日文/韩文 2 字以上的子串、4 个字符以上的英文子串，以及 3 位以上纯数字的 AppID 前缀；关键字模式仍保留宽松子串匹配。
- 在默认搜索的游戏行上按 **Enter** 与关键字模式完全一样走 `launch` 动作并重新校验已安装，然后打开 Steam 游戏链接；搜索本身不会启动任何程序。
- 游戏行都带稳定的 `id`（如 `steam-1174180`）和 `favorite: true`，可以右键加入收藏夹。
- 关键字优先：输入以 `steam ` 或 `游戏 ` 开头时由关键字命令接管，不会同时触发默认搜索。
- **必须位于「全部」标签**：Win顺 只在该范围派发 `push`。在「文件」「文件夹」「内容」「应用」里直接输入游戏名不会问插件；输入 `steam ` / `游戏 ` 加搜索词会临时转到「全部」执行关键字查询。

### 关键字模式（完整列表与状态提示）

在 Win顺 搜索框输入关键字 `steam` 或 `游戏`，后面跟搜索词：

| 输入 | 结果 |
| --- | --- |
| `steam `（空输入） | 列出全部已安装条目（按名称排序；最多 200 条，默认 100 条） |
| `steam cs2` | 首字母缩写：`Counter-Strike 2`（AppID 730） |
| `steam 730` | AppID 精确匹配；AppID 前缀也能匹配 |
| `steam rdr2` / `steam red dead` | 名称或缩写：`Red Dead Redemption 2` |
| `steam hl2` | `Half-Life 2` |
| `steam 鬼谷` | 中文名子串匹配（`鬼谷八荒`） |
| `steam 黄金矿工` / `steam gold miner` | 中文名或英文别名匹配（`黄金矿工:派对狂欢`） |
| `游戏 cs2` | 使用另一个关键字 `游戏`，行为相同 |
| `steam zzz` | 单行 `status:no-match` 提示，含已搜索条目数 |

在游戏行上按 **Enter**（动作 `launch`）启动游戏；无效行（`valid: false`）不能启动。结果行不声明 `open` 字段，Enter 会走插件 `action`，插件再次校验该 AppID 当前仍在本机已安装清单中，然后返回 `effects`：`open`（`steam://rungameid/<AppID>`）和 `hide`（收起 Win顺 窗口）。

### 匹配规则

1. 输入先做 Unicode NFKC 归一化、转小写、合并空白，并按空格拆成多个词；每个词都必须命中（AND）。
2. 每个词按以下方式打分，取整条查询得分最高的结果：AppID 精确（最高）→ 名称完全一致 → 去标点紧凑名称一致 → 首字母缩写一致 → 名称/紧凑名称/缩写前缀 → 单词前缀 → 名称/紧凑名称/缩写子串 → AppID 前缀。
3. 首字母缩写取每个以空白或标点分隔的单词（含中文片段）的首字符，例如 `Counter-Strike 2` → `cs2`、`Red Dead Redemption 2` → `rdr2`、`Half-Life 2` → `hl2`、`It Takes Two` → `itt`。
4. 空输入按名称排序（Windows `CompareStringEx`，中文界面 `zh-CN`、英文 `en-US`，数字按数值排序），同名再按 AppID 排序，结果稳定。
5. 默认搜索的 `score`（0–100）按整条查询里最弱的一个词换算：AppID 精确 100、名称完全一致 99、紧凑名称一致 96、首字母缩写一致 94、名称前缀 88、紧凑名称前缀 80、缩写前缀 78、单词前缀 72、AppID 前缀（3 位以上数字）64、名称子串 58、紧凑名称子串 52、缩写子串 46；多词查询若整串去标点后与紧凑名称或缩写一致，取更高档（如 `counter strike 2` → 96）。结果先按总分从高到低，再按名称排序。

游戏有本地化名和英文原名时，每个词在两套名称上分别计算上述匹配分数，取较高值后再参与 AND、总分和最弱词换算；显示、复制和排序使用本地化名。

## 依赖

**运行插件只需要：**

- Windows 10/11 x64；
- Win顺 0.25.0+；
- Steam 客户端（可选；没有安装 Steam 时插件仍可用：默认搜索不出现 Steam 行，关键字模式显示“找不到 Steam”提示行）。

`steam-games.exe` 为静态链接的 x64 可执行文件，不依赖 Node.js、Python、PowerShell、VC 运行库或任何外部 DLL。插件在内存中缓存 Steam 清单、appinfo 分片中的本地化名称、解析后的游戏条目和图标路径。

**仅开发/构建/测试时需要：**

- C++17 编译器；本项目用 Zig 0.15.2 以 `x86_64-windows-gnu` 目标编译（Zig 自带 Clang + MinGW 头文件和静态运行时，不需要安装 Visual Studio）；
- Node.js 18+（仅用于运行构建脚本和 `npm test` 的测试驱动，不参与插件运行）。

## 构建

`winshun.h` 是 Win顺 官方 C++ SDK（单头文件、MIT），已经随源码放在仓库根目录。

```powershell
npm run build
```

`scripts/build.js` 只负责调用编译器，不会联网下载工具：依次使用 `ZIG` 环境变量、`%LOCALAPPDATA%\Programs\Zig\zig.exe`、`PATH` 里的 `zig`。本机把 Zig 0.15.2 固定在 `%LOCALAPPDATA%\Programs\Zig\zig.exe`，后续构建直接复用，不再落到临时目录。

等价的直接命令：

```powershell
zig c++ -target x86_64-windows-gnu -std=c++17 -O2 -s -static -I. -o steam-games.exe src/main.cpp
```

编译产物直接放在插件根目录，和 `plugin.json` 同级。不要把 Zig 工具链放进插件包；`src/` 和 `winshun.h` 才是插件源码。也可以改用 MSVC 或其他 C++17 编译器，只要生成 x64 Windows 可执行文件即可（`winshun.h` 只依赖 Win32 和 C++17 标准库）。

## Steam 发现顺序

1. 环境变量 `STEAM_GAMES_ROOT`（仅供测试/便携安装使用；设置后**只**认这个路径，不再查注册表或默认目录，路径无效就报告“找不到 Steam”）。
2. 注册表（Win32 `RegGetValueW` 只读）：
   - `HKCU\Software\Valve\Steam` 的 `SteamPath`、`SteamExe`
   - `HKLM\SOFTWARE\WOW6432Node\Valve\Steam` 的 `InstallPath`
   - `HKLM\SOFTWARE\Valve\Steam` 的 `InstallPath`
3. 默认目录：`%ProgramFiles(x86)%\Steam`、`%ProgramFiles%\Steam`，以及系统盘下的同名目录。

随后读取 `<Steam>\steamapps\libraryfolders.vdf` 得到全部游戏库；没有该文件时只扫描主库。每个库扫描 `steamapps\appmanifest_*.acf`，解析 `appid`、`name`、`StateFlags`、`installdir` 等字段（`appid` 缺失时用文件名里的数字；`StateFlags` 缺少 `4` 位时标注“安装未完成”）。结果按清单文件的 mtime/size 缓存在内存中，Steam 安装或卸载游戏后无需重启插件即可看到变化；缺失的库和损坏的清单会被跳过并在 `stderr`（Win顺 的 `plugins.log`）记录一次。

随后插件按每个已安装 AppID 找到对应的 `appcache\appinfo\appinfo_XX.vdf` 分片，读取 `common.name` 与 `common.name_localized.<Steam 语言>`，并按注册表中的 Steam 显示语言选择名称。appinfo 读取或解析失败会回退到清单名，并在日志中记录一次。

## 数据与隐私（数据位置）

- **安装位置**：插件通过 Win顺 安装到 `%LOCALAPPDATA%\WinShun\plugins\linnkzzz.steam`（交付文件夹本身不包含数据、日志或依赖缓存）。
- **数据位置**：插件自身**不保存任何数据**——不创建、不读取、不依赖 `WS_DATA_DIR` / `<id>.data`，不写开始菜单、不写配置、不使用缓存文件；内存缓存（清单、appinfo 本地化名称、VDF 路径和游戏图标路径）随进程退出消失。
- **日志位置**：插件只写 `stderr`，由 Win顺 收集到 `%LOCALAPPDATA%\WinShun\plugins.log`。
- **不使用密钥**，不联网，不发通知。
- 只读访问：上述注册表键（含 Steam 的 `Language` 值）、`libraryfolders.vdf`、各库的 `appmanifest_*.acf`、`appcache\appinfo\appinfo_*.vdf`，以及游戏安装目录内的 exe 文件信息。
- `stdout` 只输出 UTF-8 的 JSON-RPC 2.0 协议消息（每行一条，同步写入）；诊断日志只写 `stderr`，不包含游戏库之外的任何用户数据。

## 失败与空状态

**默认搜索（`trigger: "push"` / `"regex"`）**：任何失败或空结果都返回空数组 `[]`——没有匹配、空输入、输入不是字符串、Steam 不存在、清单损坏、没有游戏、内部错误都不会在默认搜索里插入提示行，也不会报错崩溃；错误仍按需记入 `stderr`。游戏目录缺失或 exe 找不到时，只把该行图标回退为 `ph:steam-logo`，标题、AppID 和启动动作不受影响。

关键字模式（`trigger: "keyword"`，含 AI 工具调用）才返回下表的单行提示：

| `id` | 含义 |
| --- | --- |
| `status:steam-not-found` | 注册表、默认目录（或无效的 `STEAM_GAMES_ROOT`）都找不到 Steam |
| `status:steamapps-missing` | 找到 Steam 目录但缺少 `steamapps`，提示先启动一次 Steam |
| `status:libraryfolders-unreadable` | `libraryfolders.vdf` 损坏或无法读取（副标题含错误原因） |
| `status:libraries-unavailable` | 库列表里没有可用库（兜底提示） |
| `status:no-games` | 扫描了可用库但没有可用清单；有损坏清单时会说明数量并指向 `plugins.log` |
| `status:no-match` | 有已安装游戏，但查询没有匹配（副标题含已搜索条目数和示例） |
| `status:invalid-query` | `command` 不是 `games`；不读取 Steam 数据 |
| `status:load-error` | 未预期的内部错误（副标题含简短原因，完整堆栈写 `stderr`） |

`action` 遇到不支持的 action、缺少有效 AppID、AppID 不在当前已安装清单中，或 Steam 数据加载失败时，不会返回 `open`，而是返回 `keep` + `notify`，用当前语言说明原因（例如“无法启动：AppID 424242 当前不在已安装的 Steam 游戏中。”）。

其他边界行为：

- 查询是同步只读的；`cancel` 通知被接受，宿主按 `queryId` 丢弃过期结果。
- 损坏的 `appmanifest_*.acf` 不会让整次查询失败，只跳过该条目并记录日志。
- 默认搜索的查询（`push`）只在 Win顺 的「全部」范围派发，输入长度 2–64 个字符；「文件」「文件夹」「内容」「应用」范围里不会出现 Steam 建议行。
- 宿主收到的 `stdout` 中任何一行都是完整 JSON；协议层对未知方法和畸形 JSON 有容错，`shutdown` 请求会回应后以退出码 0 结束。
- 设置项只有 `defaultSearch`（bool，默认 `true`）。

## 给 AI 助手 / `ws` 命令行使用（可选）

清单里带有 `"ai": {"expose": true}`。在 Win顺 设置 → AI 助手 打开对应开关后：

- `plugin_linnkzzz_steam_games`：只读查询工具，参数 `query`（关键字后的搜索词，可为空）和 `limit`（默认 50，最大 200），返回 `items`（`id`、`title`、`subtitle`、`copy`、`icon`）和 `returned`。这一路径由 Win顺 通过真实插件宿主调用 `initialize` / `query`。
- `plugin_linnkzzz_steam_games_run`：在“允许 AI 执行插件动作”打开后可用；用同样的 `query` 加 `item_id`（如 `steam-730`）执行 `launch`。Win顺 会重新查询并只对有效游戏行发送 `action`，插件校验 AppID 已安装后才请求打开 Steam 链接；对提示行或已不存在的行宿主/插件都会拒绝，不会启动任何东西。

不需要这两个能力时，在 Win顺 设置里关闭“AI 可以使用插件”即可，插件本身仍可通过关键字正常使用。卡片上的 AI 标记来自清单里的 `ai.expose`，不是权限，也不代表联网。

## 开发与测试

```powershell
npm run build      # 复用已安装的 Zig，生成 steam-games.exe；不会下载编译器
npm test           # 运行 C++ 可执行文件驱动的协议与真实 Steam 测试
npm run test:unit  # 仅隔离夹具，不依赖本机 Steam
npm run test:real  # 仅真实 Steam 集成测试（没有 Steam 时自动跳过）
```

测试使用 Node.js 作为测试驱动，直接启动 `steam-games.exe` 并走真实 stdin/stdout JSON-RPC。项目源码只包含 C++ 插件和这套测试驱动：

- `test/plugin.test.js`：清单约束（C++ exe、权限最小化、`defaultSearch` 默认开启、`push` 触发器、`memoryMB <= 64`），协议往返（初始化、关键字、默认搜索、分数、NFKC/大小写、游戏图标、设置开关、action 校验、语言状态行、错误状态、清单变更、畸形 JSON、shutdown）。测试会验证正常副标题严格为 `AppID <id>`、不完整条目追加“安装未完成”；夹具还会生成合成 appinfo v42 分片并设置 `STEAM_GAMES_LANGUAGE=schinese`，验证中文标题、中文搜索、英文别名搜索、繁体/语言回退和显示语言覆盖。
- `test/real-steam.test.js`：本机安装 Steam 时，通过编译后的插件验证真实清单、真实游戏图标（RDR2、鬼谷八荒、CS2）、`rdr2` push 行和 `steam://` 动作；并验证 `4815320` 显示 `黄金矿工:派对狂欢`，`黄金矿工` 与 `gold miner` 都能命中且标题保持本地化名；所有真实游戏行的副标题只包含 AppID（以及可选的安装状态）。没有 Steam 时自动跳过。
- `test/plugin-process.js` / `test/helpers.js`：启动被测 exe 的 JSON-RPC 客户端和临时 Steam 夹具。
- `scripts/build.js`：定位本机固定的 Zig 并调用编译器，不联网、不下载。

真实 Win顺 验证：

- 在 Win顺 0.99.36 上用 `--query` / `--dump` 实测：`rdr2` 第 1 行是 `winshun-plugin:linnkzzz.steam/games/steam-1174180`，后面才是 `RDR2.exe`、`PlayRDR2.exe` 文件行；`鬼谷` 第 1 行是插件行。
- `defaultSearch` 开关：`true` 时默认搜索出插件行；设为 `false` 后 `rdr2` 默认搜索只剩文件行、插件不读取 Steam 数据；同一设置下 `steam rdr2` 关键字仍返回插件行；恢复 `true` 后重新出现。
- 0.1.0 已安装到 Win顺 0.99.36：版本 `0.1.0`、状态 `on / running`、权限仍为 `processes`、`files:read`。通过安装版插件的真实 Steam 查询，`rdr2`、`cs2`、`鬼谷`、`黄金矿工` 的游戏行副标题严格为 `AppID 1174180`、`AppID 730`、`AppID 1468810`、`AppID 4815320`，不包含大小和库路径；`steam 4815320` 和 `steam 黄金矿工` 返回标题 `黄金矿工:派对狂欢`，`gold miner` 英文别名命中且标题仍为中文；Win顺 仍将对应插件行排在最前，图标和 `steam://` 启动链接保持不变。

## 内存

当前 0.1.0 在 Win顺 0.99.36 中实测，工作集约 **4.7 MiB**，私有内存约 **1.0 MiB**，空闲 8 秒后数值基本不变。插件由 Win顺 直接启动一个静态链接的 C++ exe，不常驻 Node/V8、Python 或 PowerShell 运行时。

`runtime.memoryMB` 作业上限为 64，这是上限，不是实际占用；实际常驻内存远低于它。

## 已知限制

- 只列出存在 `appmanifest_*.acf` 的已安装条目；Steam 家庭共享中未安装的游戏、云游戏、非 Steam 游戏不会出现。
- 本地化名依赖 Steam 本地 appinfo v42 缓存；Steam 尚未缓存该游戏、缓存文件被删除，或 appinfo 中缺少与当前 Steam 语言完全一致的键时，会回退为 appinfo 的 `common.name` 或清单英文名。插件不会用网络补全名称。
- 游戏大小和 Steam 库目录不作为界面信息展示；库路径仍保留在结果行的 `data.library` 中，供 AI 或调试使用，不参与启动。`SizeOnDisk` 不读取。
- `StateFlags` 不含 `4`（已安装完整）的条目仍会列出，并在副标题标注“安装未完成 / installation incomplete”。
- 通过 `STEAM_GAMES_ROOT` 覆盖时只认该目录；需要恢复自动发现时请删除该环境变量。
- 图标来自游戏安装目录内主程序的 Windows 图标；Steam 图标缓存、网页图标不参与，避免引入网络访问或在代码仓库里分发受版权保护的图标文件。
- 个别游戏如果主程序 exe 放在不常见的位置、没有图标资源，或安装目录不可读，会回退为 `ph:steam-logo`；这不会影响搜索和启动。
- Win顺 始终优先展示运行中的窗口、最近打开的项目、收藏项和名称完全匹配的应用；插件 `push` 行无法越过这些行。要固定置顶，请把游戏行加入收藏夹。
- `push` 只在 Win顺 的「全部」标签派发；其他标签不会向插件发送默认搜索查询，这是 Win顺 的宿主规则。
- 插件可执行文件为社区原生 exe，发布到插件库时会按“未审核的原生插件”收录，用户安装和更新时需要额外确认；社区作者无法在保留 exe 的情况下移除该标记。
- 查询全部使用同步文件读取；Steam 安装数量特别大、磁盘特别慢或某个 appinfo 分片特别大时，首次查询会稍慢，之后的清单和 appinfo 分片读取由 mtime/size 缓存复用。

## 许可证

[MIT](LICENSE)

`winshun.h` 取自 Win顺 官方仓库的 C++ 插件 SDK（Win顺 项目 MIT 许可），仅作为头文件随源码编译，不单独分发运行时。
