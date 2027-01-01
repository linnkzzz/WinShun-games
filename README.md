# Win顺插件 · 多平台游戏启动器

在 Win顺 中搜索并启动本机已安装的游戏，覆盖 Steam、Epic、GOG、Ubisoft Connect、EA、Battle.net、Xbox 和 itch.io。插件在后台建立紧凑索引，查询只读内存；游戏再多也不会在输入时扫描磁盘。

## 支持平台

- **运行环境**：Windows 10/11 x64，Win顺 0.25.0 及以上。
- **游戏启动器**：Steam、Epic Games、GOG、Ubisoft Connect、EA、Battle.net、Xbox、itch.io。
- **插件标识**：`linnkzzz.games`；关键字 `游戏`、`game`。

各平台的本地数据来源和启动方式见下表；不确定的行为参考 Wox.Plugin.Games，再按 Win顺 的权限和动作模型实现。

## 它解决什么问题

- **一个入口搜所有平台**：结果副标题标明来源，例如 `Steam · AppID 730`、`Battle.net · AppID hsb`。
- **切换游戏不必切换启动器**：Enter 交给 Win顺 打开对应协议或程序；Steam 非 Steam 快捷方式继续由 Steam 启动。
- **查询路径短**：`query` 只读取后台已建好的只读快照，不枚举目录、不读注册表、不解析清单，也不计算图标。
- **模糊搜索**：支持游戏名局部匹配、AppID、首字母缩写（如 `cs2`、`rdr2`）和单词前缀。
- **多语言名称**：Steam 显示名跟随 Steam 客户端语言，同时把本地 `appinfo` 中可用的其他语言名作为搜索别名；其他平台会索引启动器提供的名称、可执行文件名和安装目录名。离线能搜到哪些语言名称，取决于启动器在本机留下的元数据。
- **低内存**：常驻进程只保留结果记录和预计算搜索键；清单、XML、完整 Steam appinfo 分片在扫描后释放。图标只保存 `file:` 路径，由 Win顺 提取和缓存，插件不加载图片。
- **不拖慢输入**：首次扫描在后台线程进行；扫描期间继续用旧快照回答，完成后通知 Win顺 刷新当前列表。没有后台扫描时不再轮询磁盘。

## 查询和刷新

在 Win顺 的「全部」直接输入游戏名、AppID、首字母缩写或本地化名称即可出现建议；设置项 `defaultSearch` 关闭后仍可使用关键字：

- `游戏 `、`game ` 进入完整列表或按名称筛选；
- 在关键字后输入 `刷新`、`重新扫描`、`refresh` 或 `rescan`，触发一次后台重建；
- 插件启动时自动建立第一份索引，发现游戏后每 5 分钟兜底刷新；未发现游戏时每 60 秒重试；
- 修改游戏清单后，下一次查询仍使用旧快照，直到定时刷新、手动刷新或重新启动插件。

首次查询如果索引还没完成，关键字模式显示“正在建立游戏索引”，默认搜索保持安静。索引完成后插件发送 `winshun/refresh`，结果会自动出现，不需要重新输入。

## 各启动器的数据来源

| 启动器 | 发现方式 | 启动目标 |
|---|---|---|
| Steam | 注册表定位客户端，读取 `libraryfolders.vdf`、`appmanifest_*.acf`、`shortcuts.vdf` 和 `appcache/appinfo` | `steam://rungameid/<AppID>` |
| Epic | `ProgramData\Epic\EpicGamesLauncher\Data\Manifests\*.item` | `com.epicgames.launcher://apps/...` |
| GOG | 32/64 位注册表 `GOG.com\Games` | 存在的游戏 exe，否则 `goggalaxy://launchGame/<ID>` |
| Ubisoft Connect | 两套注册表 `Installs`；图标来自 `Ubisoft Game Launcher` 配置和旧版注册表映射 | `uplay://launch/<ID>` |
| EA | EA/Origin 注册表系列、Uninstall 项、安装目录、`__Installer\installerdata.xml` 和 Offer ID | `origin2://game/launch?offerIds=...`，无 Offer ID 时用 exe |
| Battle.net | `ProgramData\Battle.net\Agent\aggregate.json`，失败时回退 Uninstall 注册表及产品映射 | 客户端 `Battle.net.exe --exec=launch <code>`；找不到客户端时回退协议 |
| Xbox | 各固定盘 `XboxGames`、`GamingServices` 注册表、当前用户 AppModel 包注册信息和 `MicrosoftGame.config` | 已注册包 `shell:AppsFolder\<AUMID>`，否则存在的游戏 exe |
| itch.io | 只读查询 `AppData\itch\db\butler.db` 的 `caves` / `games`，读取安装目录的 `.itch.toml` | `itch://caves/<ID>/launch` |

不确定的启动器细节以 Wox.Plugin.Games 的扫描方式为参考，但全部改成 Win32/native 实现：注册表用 `RegEnumKeyEx`，固定盘用 `GetLogicalDriveStringsW`，Xbox 的已注册包从当前用户 AppModel 注册信息读取，不加载 Shell 组件，也不启动 `reg.exe`、PowerShell 或 cmd。itch 的 SQLite 使用系统按需加载的 `winsqlite3.dll`，扫描结束即释放，不进入查询路径，也不需要额外运行库。

## 资源与限制

- 运行时只有一个静态链接的 C++17 exe，无 Node.js、Python、SQLite 服务或 PowerShell 常驻。
- 后台扫描一次只处理一个来源，使用低优先级后台线程；查询不会等待锁以外的扫描工作。
- 游戏记录只保留搜索、启动和图标必需字段；本地化别名去重并限制每个游戏的数量，避免异常清单无限放大内存。
- 不申请联网、界面、剪贴板、管理员或写文件权限，清单仍只有 `processes`、`files:read`。
- Xbox 的商店游戏由当前用户 AppModel 包注册信息和 `MicrosoftGame.config` 识别；无法读取包的正常权限账户不会显示这些包。
- Battle.net 和 EA 的冷启动等待策略没有直接照搬 Wox 的 45–60 秒长等待，因为 Win顺 的单个动作有 10 秒上限；当前先使用宿主可执行的目标，实际客户端版本差异需按机器验证。
- EA 与 Steam 同时安装同一游戏时会显示为两个来源，因为两者的启动方式不同。
- itch.io 需要系统有 `winsqlite3.dll`（Windows 10/11 通常自带）；缺失时只跳过 itch，来源失败不会影响其他平台。
- **0.4.0 更名说明**：插件 ID 从 `linnkzzz.steam` 改为 `linnkzzz.games`，可执行文件从 `steam-games.exe` 改为 `winshun-games.exe`。这是新的插件身份，旧插件的设置、权限确认和收藏不会迁移；升级时先卸载旧插件，再安装 0.4.0 并重新确认权限。新来源使用各自的稳定前缀。

## 构建与测试

```powershell
npm run build      # 生成 winshun-games.exe
npm test           # 离线夹具 + 本机真实 Steam 集成测试
```

构建需要 Zig 0.15.2；测试需要 Node.js 22.5+（用 `node:sqlite` 生成 itch.io 夹具）。脚本不会下载编译器。测试使用 Node 驱动协议并等待后台索引日志；覆盖 Steam 的本地化、快捷方式与刷新，7 个非 Steam 来源的发现/别名/图标/启动，以及“查询不重新扫描、显式刷新才更新快照”。真实 Steam 测试只在本机有可用 Steam 库时运行。

发布包由 `python scripts/package.py` 生成，只包含运行时文件、图标和说明文件。

图标由 `scripts/make_icon.py` 基于 `assets/gamepad-source.png` 生成，需要 Pillow 和 NumPy。

## 调试

插件日志以 `[games]` 开头，包含每个来源耗时、失败回退和索引总数。例如：

```text
[games] steam: 40 rows in 77 ms
[games] epic: 1 rows in 5 ms
[games] indexed 48 games in 285 ms
```

测试或排障可用环境变量覆盖数据位置，不影响正常用户：`GAMES_SOURCES`（逗号分隔来源）、`STEAM_GAMES_ROOT`、`STEAM_GAMES_LANGUAGE`、`GAMES_PROGRAM_DATA`、`GAMES_PROGRAM_FILES`、`GAMES_PROGRAM_FILES_X86`、`GAMES_APPDATA`、`GAMES_LOCAL_APPDATA`、`XBOX_GAMES_ROOT`、`GAMES_REGISTRY_FIXTURE`、`GAMES_DISABLE_FIXED_DRIVES`、`GAMES_REFRESH_SECONDS`。

## 许可证

[MIT](LICENSE)

`winshun.h` 取自 Win顺 官方仓库的 C++ 插件 SDK（MIT）。
