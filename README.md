# Win顺插件Steam游戏启动器

在 Win顺 中搜索并启动本机已安装的 Steam 游戏，以及通过 Steam 添加的非 Steam 快捷方式。Steam 游戏名跟随本机 Steam 显示语言，中文名和英文原名都能搜；使用游戏自己的图标，按 Enter 启动。

![在 Win顺 中搜索 rdr2 的结果](assets/search-preview.png)

## 内存占用

常驻内存约 **4.7 MiB**，私有内存约 **1.0 MiB**，空闲 8 秒后基本不变。运行时只有一个静态链接的 C++17 exe（约 579 KB），不驻留 Node.js、Python 或 PowerShell。

## 功能

- **直接搜，快速启动**：在 Win顺 的「全部」输入 `rdr2`、`730`、`cs2`、`鬼谷`、`黄金矿工` 等即可，匹配的游戏或快捷方式会直接出现在结果中。
- **显示本机 Steam 的名字**：按 Steam 的显示语言读取本地化名称，缺少时回退英文；中文名和英文原名都能搜。
- **每个游戏自己的图标**：使用游戏主程序的 Windows 图标，找不到时回退内置 Steam 图标。
- **支持非 Steam 快捷方式**：通过 Steam 的“添加非 Steam 游戏”加入的快捷方式会一起出现，仍由 Steam 启动；支持快捷方式自定义图标。
- **结果干净**：Steam 游戏行只显示名称和 `AppID <id>`，快捷方式行显示“非 Steam 快捷方式”；不堆叠文件大小或库路径。
- **自动识别多个 Steam 库**：读取本机所有 Steam 游戏库，缺失的库会跳过，不影响其他游戏。
- **只读查找**：搜索不会启动游戏，按 Enter 才交给 Steam 启动。

## 快速使用

在 Win顺 的「全部」直接输入游戏名、AppID 或首字母，例如 `rdr2`、`730`、`cs2`、`鬼谷`、`黄金矿工`。非 Steam 快捷方式按名称搜索。支持英文原名（如 `red dead`、`gold miner`）和多词搜索。按 Enter 启动；右键可以加入收藏夹。

输入 `steam ` 或 `游戏 ` 可以查看全部已安装游戏和快捷方式，并在关键字模式下搜索。设置项 `defaultSearch` 默认开启；关闭后，直接搜索不再显示游戏，但仍可使用 `steam ` / `游戏 ` 关键字。

## 安装

需要 Windows 10/11 x64 和 Win顺 0.25.0+。普通用户从 [Releases](https://github.com/linnkzzz/WinShun-steam/releases) 下载 `.wsplugin` 文件（已包含 exe、`plugin.json` 和说明文件），在 Win顺 设置 → 插件 → 已安装 → 从压缩包安装；不需要单独下载 exe。源码安装可选择本文件夹，或打开命令行连接后运行：

```powershell
ws plugin install .\WinShun-steam
```

首次打开时按 Win顺 提示确认权限。插件只申请：

- `processes`：按 Enter 时打开 Steam 游戏链接。
- `files:read`：读取 Steam 游戏清单、非 Steam 快捷方式、本地化名称和游戏图标。

不申请联网、写文件、管理员、界面或剪贴板权限。

## 构建与测试

```powershell
npm run build      # 生成 steam-games.exe
npm test           # 运行完整测试
```

构建需要 Zig 0.15.2 和 Node.js 18+。`npm run build` 会复用本机安装的 Zig，不会下载编译器；测试使用 Node.js 驱动，插件运行时不需要 Node.js。

发布包由 `python scripts/package.py` 生成，只包含运行文件、图标和说明文件，并使用压缩存储。

`npm test` 中的夹具测试可离线运行，不依赖本机安装的游戏；真实 Steam 测试只在本机 Steam 可用时运行，会自动选取最近运行的 3 款游戏，检查 AppID 搜索、名称搜索、图标和启动链接。

## 失败与空状态

默认搜索遇到失败或无匹配时返回空结果，不会影响其他搜索结果；关键字模式会显示明确的单行提示。损坏的清单会跳过并写入日志，查询不会崩溃；无法启动的行按 Enter 时会在底栏说明原因。

## 已知限制

- Steam 游戏只列出存在 Steam 清单的已安装条目；家庭共享中未安装的游戏、云游戏不会出现。
- 非 Steam 游戏支持的范围是通过 Steam 添加且未隐藏的快捷方式；完全不在 Steam 中的游戏（Epic、GOG、独立安装等）不会扫描。
- 名称依赖 Steam 本地 appinfo 缓存；只使用当前显示语言的精确匹配，缺少时回退英文，不会用其他语言代填。
- Win顺 会优先展示运行中的窗口、最近打开的项目、收藏项和完全匹配的应用；要固定置顶，请把游戏加入收藏夹。

## 版本更新

- **0.2.4**（[源码](https://github.com/linnkzzz/WinShun-steam/tree/v0.2.4)）：真实 Steam 集成测试改为自动抽取最近运行的 3 款游戏做检查，不再硬编码特定游戏；README 同步说明。
- **0.2.3**（[源码](https://github.com/linnkzzz/WinShun-steam/tree/v0.2.3)）：插件图标改用带左侧把手的 Steam 活塞图案，按插件库配色重新上色，并提供浅色/深色版本。
- **0.2.2**（[源码](https://github.com/linnkzzz/WinShun-steam/tree/v0.2.2)）：更新为更清晰的 Steam 活塞轮廓图标，提供浅色/深色版本；README 前部加入 rdr2 搜索演示图。
- **0.2.1**（[源码](https://github.com/linnkzzz/WinShun-steam/tree/v0.2.1)）：精简并压缩发布包；加载系统 `Normaliz.dll` 时只从系统目录读取；README 补充版本源码链接。
- **0.2.0**（[源码](https://github.com/linnkzzz/WinShun-steam/tree/v0.2.0)）：新增 Steam 库中的非 Steam 快捷方式支持，可按名称搜索、显示图标并通过 Steam 启动。
- **0.1.0**（[源码](https://github.com/linnkzzz/WinShun-steam/tree/v0.1.0)）：首次发布；支持搜索和启动本机已安装的 Steam 游戏，显示本地化名称、游戏图标和精简的 AppID 副标题。

## 许可证

[MIT](LICENSE)

`winshun.h` 取自 Win顺 官方仓库的 C++ 插件 SDK（MIT）。
